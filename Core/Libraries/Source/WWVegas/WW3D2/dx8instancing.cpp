/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "dx8instancing.h"
#include "dx8wrapper.h"
#include "dx8caps.h"
#include "dx8fvf.h"
#include "dx8polygonrenderer.h"
#include "dx8renderer.h"
#include "dx8rendererdebugger.h"
#include "dx8vertexbuffer.h"
#include "dx8vertexshading.h"
#include "foliage.h"
#include "lightenvironment.h"
#include "mesh.h"
#include "meshmdl.h"
#include "vertmaterial.h"
#include "shader.h"
#include "matpass.h"
#include "ww3d.h"
#include "sortingrenderer.h"
#include <algorithm>
#include <stddef.h>
#include <stdlib.h>
#include <vector>

DX8InstancingClass::PassType DX8InstancingClass::Pass = DX8InstancingClass::PASS_NONE;
IDirect3DVertexShader9 * DX8InstancingClass::PassShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::MainShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::WorldPositionShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::PassFoliageShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::FoliageShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::FoliageWorldPositionShader = nullptr;
IDirect3DVertexShader9 * DX8InstancingClass::SpikeVertexShader = nullptr;
DWORD DX8InstancingClass::SpikePixelShader = 0;
const MaterialPassClass * DX8InstancingClass::InstancedPasses[3] = { nullptr, nullptr, nullptr };
bool DX8InstancingClass::FullCoverage = false;

void DX8InstancingClass::Set_Full_Coverage(bool enabled)
{
	FullCoverage = enabled;
}

int DX8InstancingClass::Get_Min_Group_Size()
{
	return (FullCoverage && Pass == PASS_LIT) ? 1 : 2;
}

void DX8InstancingClass::Set_Foliage_Shaders(IDirect3DVertexShader9 * shader, IDirect3DVertexShader9 * world_position_shader)
{
	FoliageShader = shader;
	FoliageWorldPositionShader = world_position_shader;
}

bool DX8InstancingClass::Draws_Foliage(MeshClass * mesh)
{
	return PassFoliageShader != nullptr && mesh->Peek_Model()->Peek_Foliage() != nullptr;
}

void DX8InstancingClass::Set_World_Position_Shader(IDirect3DVertexShader9 * shader)
{
	WorldPositionShader = shader;
}

bool DX8InstancingClass::Has_World_Position_Shader()
{
	return WorldPositionShader != nullptr;
}

bool DX8InstancingClass::Is_Vertex_Shader_Material_Pass(const MaterialPassClass * pass)
{
	if (pass == nullptr)
	{
		return false;
	}
	const MaterialPassClass * key = pass->Peek_Vertex_Shading_Key();
	return key == InstancedPasses[0] || key == InstancedPasses[1] || key == InstancedPasses[2];
}

// The instance data carries the world matrix and a tint, so camera-facing, skinned, overridden
// and point-lit meshes draw alone.
bool DX8InstancingClass::Allows_Mesh(MeshClass * mesh)
{
	// Glows cast nothing, so a building that lost power casts as before.
	if (Pass != PASS_SHADOW_DEPTH && mesh->Is_Emission_Disabled())
	{
		return false;
	}

	MeshModelClass * model = mesh->Peek_Model();
	if (model->Get_Flag(MeshModelClass::ALIGNED) || model->Get_Flag(MeshModelClass::ORIENTED) || model->Get_Flag(MeshModelClass::SKIN))
	{
		return false;
	}
	if (model->Get_Flag(MeshGeometryClass::SORT) && WW3D::Is_Sorting_Enabled())
	{
		return false;
	}
	if (mesh->Get_Alpha_Override() != 1.0f || (mesh->Get_User_Data() && *(int *)mesh->Get_User_Data() == RenderObjClass::USER_DATA_MATERIAL_OVERRIDE))
	{
		return false;
	}
	if (DX8RendererDebugger::Is_Enabled())
	{
		return false;
	}
	if (Pass == PASS_LIT)
	{
		// Later passes of a multi-pass model and per-mesh pass overrides stay fixed function, and
		// a pass testing depth EQUAL must follow its base pass down the same path.
		if (model->Get_Pass_Count() != 1 || mesh->Has_Material_Pass_Override())
		{
			return false;
		}
		if (mesh->Get_Lighting_Environment() == nullptr)
		{
			return false;
		}
#if defined(GENONLINE)
		// A dimmed emissive goes through the fixed function material, which scales it per mesh.
		if (mesh->Get_Lighting_Environment()->Get_Emissive_Scale() != 1.0f)
		{
			return false;
		}
#endif
	}
	return Pass == PASS_SHADOW_DEPTH || !DX8VertexShadingClass::Has_Point_Light(mesh->Get_Lighting_Environment());
}

#if defined(BUILD_WITH_D3D9)

// Bisects instancing faults without a rebuild. CONTRA_INSTANCING=0 draws every mesh on its own,
// 1 instances only the shadow depth pass, and 2 adds the main scene's meshes without material passes.
enum { INSTANCING_OFF = 0, INSTANCING_SHADOW_DEPTH = 1, INSTANCING_BASE = 2, INSTANCING_FULL = 3 };

static int Get_Instancing_Mode()
{
	const char *value = getenv("CONTRA_INSTANCING");
	return (value != nullptr) ? atoi(value) : INSTANCING_FULL;
}

static const int InstancingMode = Get_Instancing_Mode();

// CONTRA_SOLIDCASTERS=0 draws solid shadow casters by texture as the main scene does.
static bool Get_Solid_Casters_Allowed()
{
	const char *value = getenv("CONTRA_SOLIDCASTERS");
	return value == nullptr || atoi(value) != 0;
}

static const bool SolidCastersAllowed = Get_Solid_Casters_Allowed();

// World rows 0-2, then the lighting that differs from the group's, plus opaque white for
// meshes without vertex colours.
struct InstanceRecord
{
	float		World[3][4];
	float		Ambient[3];
	DWORD		White;
	float		DiffuseOffset[3];
	float		Unused;
	float		Wind[4];
};

enum
{
	INSTANCE_BUFFER_COUNT = DX8InstancingClass::MAX_INSTANCES,
	MAX_DECLARATIONS = 32,
	MAX_DECLARATION_ELEMENTS = 14,
};

struct DeclarationEntry
{
	unsigned								FVF;
	bool									Foliage;
	IDirect3DVertexDeclaration9 *	Declaration;
};

// The leaves' flex takes a third stream, and an offset into the first.
static bool Supports_Flex_Stream()
{
	const D3DCAPS8 & dx8caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps();
	return dx8caps.MaxStreams >= 3 && (dx8caps.DevCaps2 & D3DDEVCAPS2_STREAMOFFSET) != 0;
}

static IDirect3DVertexBuffer9 *	InstanceBuffer = nullptr;
static int								Rejections[DX8InstancingClass::REJECT_COUNT];
static unsigned						InstanceBufferUsed = 0;
static DeclarationEntry				Declarations[MAX_DECLARATIONS];
static int								DeclarationCount = 0;

static void Add_Element(D3DVERTEXELEMENT9 * elements, int & count, WORD stream, WORD offset, BYTE type, BYTE usage, BYTE usage_index)
{
	D3DVERTEXELEMENT9 & element = elements[count++];
	element.Stream = stream;
	element.Offset = offset;
	element.Type = type;
	element.Method = D3DDECLMETHOD_DEFAULT;
	element.Usage = usage;
	element.UsageIndex = usage_index;
}

// Stream 0 is the container's vertex buffer as it is. Inputs its format lacks read from the instance stream.
static IDirect3DVertexDeclaration9 * Get_Declaration(unsigned fvf, bool foliage)
{
	for (int i=0;i<DeclarationCount;++i)
	{
		if (Declarations[i].FVF == fvf && Declarations[i].Foliage == foliage)
		{
			return Declarations[i].Declaration;
		}
	}
	if (DeclarationCount == MAX_DECLARATIONS)
	{
		return nullptr;
	}

	const FVFInfoClass info(fvf);
	const unsigned tex_count = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
	const WORD ambient_offset = (WORD)offsetof(InstanceRecord, Ambient);
	const WORD diffuse_offset = (WORD)offsetof(InstanceRecord, DiffuseOffset);

	D3DVERTEXELEMENT9 elements[MAX_DECLARATION_ELEMENTS];
	int count = 0;

	Add_Element(elements, count, 0, (WORD)info.Get_Location_Offset(), D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0);
	if (fvf & D3DFVF_NORMAL)
	{
		Add_Element(elements, count, 0, (WORD)info.Get_Normal_Offset(), D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0);
	}
	if (fvf & D3DFVF_DIFFUSE)
	{
		Add_Element(elements, count, 0, (WORD)info.Get_Diffuse_Offset(), D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0);
	}
	if (tex_count >= 1)
	{
		Add_Element(elements, count, 0, (WORD)info.Get_Tex_Offset(0), D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0);
		Add_Element(elements, count, 0, (WORD)info.Get_Tex_Offset(tex_count >= 2 ? 1 : 0), D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1);
	}

	Add_Element(elements, count, 1, 0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 4);
	Add_Element(elements, count, 1, 16, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 5);
	Add_Element(elements, count, 1, 32, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 6);
	Add_Element(elements, count, 1, ambient_offset, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_TEXCOORD, 7);
	Add_Element(elements, count, 1, diffuse_offset, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_TEXCOORD, 3);

	// Only meshes that ignore these inputs qualify without them, so any value will do.
	if (!(fvf & D3DFVF_NORMAL))
	{
		Add_Element(elements, count, 1, diffuse_offset, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0);
	}
	if (tex_count == 0)
	{
		Add_Element(elements, count, 1, ambient_offset, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0);
		Add_Element(elements, count, 1, ambient_offset, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1);
	}
	if (!(fvf & D3DFVF_DIFFUSE))
	{
		Add_Element(elements, count, 1, (WORD)offsetof(InstanceRecord, White), D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0);
	}

	if (foliage)
	{
		Add_Element(elements, count, 1, (WORD)offsetof(InstanceRecord, Wind), D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 8);
		Add_Element(elements, count, 2, 0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 2);
	}

	const D3DVERTEXELEMENT9 end = D3DDECL_END();
	elements[count++] = end;
	WWASSERT(count <= MAX_DECLARATION_ELEMENTS);

	IDirect3DVertexDeclaration9 * declaration = nullptr;
	if (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateVertexDeclaration(elements, &declaration)))
	{
		return nullptr;
	}
	Declarations[DeclarationCount].FVF = fvf;
	Declarations[DeclarationCount].Foliage = foliage;
	Declarations[DeclarationCount].Declaration = declaration;
	DeclarationCount++;
	return declaration;
}

// Hands out room for count records, starting over with a discarded buffer when the ring is full.
static InstanceRecord * Lock_Instances(int count, unsigned & offset)
{
	if (InstanceBuffer == nullptr)
	{
		if (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateVertexBuffer(INSTANCE_BUFFER_COUNT * sizeof(InstanceRecord),
			D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &InstanceBuffer, nullptr)))
		{
			InstanceBuffer = nullptr;
			return nullptr;
		}
		InstanceBufferUsed = INSTANCE_BUFFER_COUNT;
	}

	DWORD flags = D3DLOCK_NOOVERWRITE;
	if (InstanceBufferUsed + count > INSTANCE_BUFFER_COUNT)
	{
		flags = D3DLOCK_DISCARD;
		InstanceBufferUsed = 0;
	}

	offset = InstanceBufferUsed * sizeof(InstanceRecord);
	void * data = nullptr;
	if (FAILED(InstanceBuffer->Lock(offset, count * sizeof(InstanceRecord), &data, flags)))
	{
		return nullptr;
	}
	InstanceBufferUsed += count;
	return static_cast<InstanceRecord *>(data);
}

static void Set_Instance(InstanceRecord & record, const Matrix3D & world, const Vector3 & ambient, const Vector3 & diffuse_offset)
{
	for (int row=0;row<3;++row)
	{
		record.World[row][0] = world[row].X;
		record.World[row][1] = world[row].Y;
		record.World[row][2] = world[row].Z;
		record.World[row][3] = world[row].W;
	}
	record.Ambient[0] = ambient.X;
	record.Ambient[1] = ambient.Y;
	record.Ambient[2] = ambient.Z;
	record.White = 0xffffffff;
	record.DiffuseOffset[0] = diffuse_offset.X;
	record.DiffuseOffset[1] = diffuse_offset.Y;
	record.DiffuseOffset[2] = diffuse_offset.Z;
	record.Unused = 0.0f;
}

// Writes each group's world matrices, and with lit set, what its lighting adds to the group's first mesh.
static bool Write_Instances(MeshClass * const * meshes, const int * counts, int group_count, bool lit, unsigned & offset)
{
	int total = 0;
	for (int group=0;group<group_count;++group)
	{
		total += counts[group];
	}
	InstanceRecord * records = (total <= INSTANCE_BUFFER_COUNT) ? Lock_Instances(total, offset) : nullptr;
	if (records == nullptr)
	{
		return false;
	}

	int first = 0;
	for (int group=0;group<group_count;++group)
	{
		LightEnvironmentClass * reference = lit ? meshes[first]->Get_Lighting_Environment() : nullptr;
		for (int i=first;i<first+counts[group];++i)
		{
			Vector3 ambient(0.0f, 0.0f, 0.0f);
			Vector3 diffuse_offset(0.0f, 0.0f, 0.0f);
			if (reference != nullptr)
			{
				LightEnvironmentClass * environment = meshes[i]->Get_Lighting_Environment();
				ambient = environment->Get_Equivalent_Ambient();
				if (environment->Get_Light_Count() > 0)
				{
					diffuse_offset = environment->Get_Light_Diffuse(0) - reference->Get_Light_Diffuse(0);
				}
			}
			Set_Instance(records[i], meshes[i]->Get_Transform(), ambient, diffuse_offset);
			const Vector4 & wind = meshes[i]->Get_Foliage_Wind();
			records[i].Wind[0] = wind.X;
			records[i].Wind[1] = wind.Y;
			records[i].Wind[2] = wind.Z;
			records[i].Wind[3] = wind.W;
		}
		first += counts[group];
	}
	InstanceBuffer->Unlock();
	return true;
}

// Issues one draw per group. Lit groups take their first mesh's lights, and a material pass installs each group's own
// textures and may split the group into several draws.
static void Draw_Instances(IDirect3DVertexDeclaration9 * declaration, IDirect3DVertexShader9 * shader, IDirect3DVertexDeclaration9 * foliage_declaration,
	IDirect3DVertexShader9 * foliage_shader, DX8PolygonRendererClass * const * renderers,
	const int * counts, int group_count, MeshClass * const * meshes, unsigned offset, const MaterialPassClass * pass,
	IDirect3DVertexShader9 * spike_shader, DWORD spike_pixel_shader)
{
	const bool lit = (pass == nullptr && DX8InstancingClass::Get_Pass() == DX8InstancingClass::PASS_LIT);
	const bool spike = (pass != nullptr && spike_pixel_shader != 0);
	IDirect3DVertexShader9 * rigid_shader = (spike && spike_shader != nullptr) ? spike_shader : shader;
	bool foliage_bound = false;
	DX8Wrapper::Begin_Instanced_Drawing(declaration, rigid_shader);
	int first = 0;
	for (int group=0;group<group_count;++group)
	{
		DX8PolygonRendererClass * renderer = renderers[group];
		if (lit)
		{
			Vector4 lights[DX8VertexShadingClass::MAX_LIGHTS * 2];
			DX8VertexShadingClass::Get_Light_Constants(meshes[first]->Get_Lighting_Environment(), lights);
			DX8Wrapper::Set_Vertex_Shader_Constant(DX8VertexShadingClass::CONSTANT_LIGHT_DIRECTION, lights, DX8VertexShadingClass::MAX_LIGHTS * 2);
		}
		const FoliageClass * foliage = (foliage_shader != nullptr) ? meshes[first]->Peek_Model()->Peek_Foliage() : nullptr;
		if ((foliage != nullptr) != foliage_bound)
		{
			foliage_bound = !foliage_bound;
			DX8Wrapper::End_Instanced_Drawing();
			DX8Wrapper::Begin_Instanced_Drawing(foliage_bound ? foliage_declaration : declaration, foliage_bound ? foliage_shader : rigid_shader);
		}
		DX8Wrapper::Set_Index_Buffer_Index_Offset(meshes[first]->Get_Base_Vertex_Offset());
		if (foliage != nullptr)
		{
			DX8Wrapper::Set_Instanced_Flex(foliage->Peek_Vertex_Buffer(), meshes[first]->Get_Base_Vertex_Offset() + renderer->Get_Vertex_Offset());
		}
		for (int drawn = 0; drawn < counts[group];)
		{
			const int count = (pass != nullptr) ? pass->Install_Instance_Materials(renderer, &meshes[first + drawn], counts[group] - drawn) : counts[group];
			WWASSERT(count > 0);
			if (spike)
			{
				DX8Wrapper::Set_Additional_Pass_Callback(nullptr);
				DX8Wrapper::Set_Pixel_Shader(spike_pixel_shader);
			}
			DX8Wrapper::Draw_Instanced_Triangles(
				renderer->Get_Index_Offset(),
				renderer->Get_Index_Count() / 3,
				renderer->Get_Min_Vertex_Index(),
				renderer->Get_Vertex_Index_Range(),
				InstanceBuffer,
				offset + (first + drawn) * sizeof(InstanceRecord),
				sizeof(InstanceRecord),
				count);
			drawn += count;
		}
		first += counts[group];
	}
	DX8Wrapper::End_Instanced_Drawing();
}

// Instancing needs shader model 3 hardware doing the vertex work, even though the shaders are vs_2_0.
bool DX8InstancingClass::Is_Supported()
{
	if (InstancingMode == INSTANCING_OFF)
	{
		return false;
	}
	const DX8Caps * caps = DX8Wrapper::Get_Current_Caps();
	const D3DCAPS8 & dx8caps = caps->Get_DX8_Caps();
	if (caps->Get_Vertex_Shader_Major_Version() < 3 || dx8caps.MaxStreams < 2 || !(dx8caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT))
	{
		return false;
	}
	return DX8Wrapper::Is_Hardware_Vertex_Processing();
}

void DX8InstancingClass::Set_Main_Shader(IDirect3DVertexShader9 * shader)
{
	MainShader = shader;
}

void DX8InstancingClass::Set_Depth_Spike(IDirect3DVertexShader9 * vertex_shader, DWORD pixel_shader)
{
	SpikeVertexShader = vertex_shader;
	SpikePixelShader = pixel_shader;
}

void DX8InstancingClass::Set_Instanced_Material_Passes(const MaterialPassClass * first, const MaterialPassClass * second, const MaterialPassClass * third)
{
	InstancedPasses[0] = first;
	InstancedPasses[1] = second;
	InstancedPasses[2] = third;
}

bool DX8InstancingClass::Is_Instanced_Material_Pass(const MaterialPassClass * pass)
{
	if (InstancingMode < INSTANCING_FULL || MainShader == nullptr)
	{
		return false;
	}
	return Is_Vertex_Shader_Material_Pass(pass);
}

void DX8InstancingClass::Begin_Shadow_Depth_Pass(IDirect3DVertexShader9 * shader, IDirect3DVertexShader9 * foliage_shader)
{
	if (shader == nullptr || InstancingMode < INSTANCING_SHADOW_DEPTH || !Is_Supported())
	{
		return;
	}
	Pass = PASS_SHADOW_DEPTH;
	PassShader = shader;
	PassFoliageShader = Supports_Flex_Stream() ? foliage_shader : nullptr;
}

void DX8InstancingClass::Begin_Lit_Pass()
{
	if (MainShader == nullptr || InstancingMode < INSTANCING_BASE || !Is_Supported())
	{
		return;
	}
	Pass = PASS_LIT;
	PassShader = MainShader;

	// A pass that cannot bend the leaves would miss the depth its base pass left.
	// The depth spike's shaders only draw rigid meshes, so it holds the leaves still.
	const bool complete = SpikePixelShader == 0 && FoliageShader != nullptr && (WorldPositionShader == nullptr || FoliageWorldPositionShader != nullptr);
	PassFoliageShader = (complete && Supports_Flex_Stream()) ? FoliageShader : nullptr;
}

void DX8InstancingClass::End_Pass()
{
	Pass = PASS_NONE;
	PassShader = nullptr;
	PassFoliageShader = nullptr;
}

bool DX8InstancingClass::Allows_Category(const ShaderClass & shader, VertexMaterialClass * material, unsigned fvf, bool second_stage_textured)
{
	return DX8VertexShadingClass::Allows_Category((DX8VertexShadingClass::PassType)Pass, shader, material, fvf, second_stage_textured);
}

// Scene lights reach every object alike except for a tint added to each light and to the ambient.
bool DX8InstancingClass::Can_Share_Group(MeshClass * reference, MeshClass * mesh)
{
	if (Pass != PASS_LIT)
	{
		return true;
	}
	LightEnvironmentClass * a = reference->Get_Lighting_Environment();
	LightEnvironmentClass * b = mesh->Get_Lighting_Environment();
	const int light_count = a->Get_Light_Count();
	if (b->Get_Light_Count() != light_count)
	{
		return false;
	}
	if (light_count == 0)
	{
		return true;
	}
	const Vector3 offset = b->Get_Light_Diffuse(0) - a->Get_Light_Diffuse(0);
	for (int i=0;i<light_count;++i)
	{
		const Vector3 difference = b->Get_Light_Diffuse(i) - a->Get_Light_Diffuse(i) - offset;
		if (!(a->Get_Light_Direction(i) == b->Get_Light_Direction(i)) || difference.Length2() > 1.0e-8f)
		{
			return false;
		}
	}
	return true;
}

bool DX8InstancingClass::Draw_Groups(DX8PolygonRendererClass * const * renderers, const int * counts, int group_count, MeshClass * const * meshes, VertexMaterialClass * material, unsigned fvf)
{
	if (Pass == PASS_NONE || group_count == 0)
	{
		return false;
	}
	IDirect3DVertexDeclaration9 * declaration = Get_Declaration(fvf, false);
	IDirect3DVertexDeclaration9 * foliage_declaration = (PassFoliageShader != nullptr) ? Get_Declaration(fvf, true) : nullptr;
	IDirect3DVertexShader9 * foliage_shader = (foliage_declaration != nullptr) ? PassFoliageShader : nullptr;
	if (declaration == nullptr)
	{
		Rejections[REJECT_RESOURCE]++;
		return false;
	}

	// Pending changes reach the device here, so the state read back below is the state in use.
	DX8Wrapper::Apply_Render_State_Changes();

	Vector4 fog;
	if (Pass == PASS_LIT)
	{
		if (DX8VertexShadingClass::Are_Clip_Planes_Enabled())
		{
			Rejections[REJECT_CLIP_PLANE]++;
			return false;
		}
		if (!DX8VertexShadingClass::Get_Fog_Constant(fog))
		{
			Rejections[REJECT_FOG]++;
			return false;
		}
	}

	unsigned offset = 0;
	if (!Write_Instances(meshes, counts, group_count, Pass == PASS_LIT, offset))
	{
		Rejections[REJECT_RESOURCE]++;
		return false;
	}

	Vector4 constants[DX8VertexShadingClass::CONSTANT_COUNT];
	DX8VertexShadingClass::Get_View_Constants(constants);
	DX8VertexShadingClass::Get_Material_Constants((DX8VertexShadingClass::PassType)Pass, material, fvf, fog, constants);
	if (Pass == PASS_LIT)
	{
		// The registers between fog and the stages were never filled, and the lights go per group.
		DX8Wrapper::Set_Vertex_Shader_Constant(0, constants, DX8VertexShadingClass::CONSTANT_FOG + 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(DX8VertexShadingClass::CONSTANT_STAGE_SOURCE, &constants[DX8VertexShadingClass::CONSTANT_STAGE_SOURCE],
			DX8VertexShadingClass::CONSTANT_COUNT - DX8VertexShadingClass::CONSTANT_STAGE_SOURCE);
	}
	else
	{
		DX8Wrapper::Set_Vertex_Shader_Constant(0, constants, DX8VertexShadingClass::CONSTANT_DIFFUSE_ALPHA + 1);
	}

	Draw_Instances(declaration, PassShader, foliage_declaration, foliage_shader, renderers, counts, group_count, meshes, offset, nullptr, nullptr, 0);
	return true;
}

bool DX8InstancingClass::Draw_Material_Pass_Groups(const MaterialPassClass * pass, DX8PolygonRendererClass * const * renderers, const int * counts, int group_count, MeshClass * const * meshes, unsigned fvf)
{
	if (Pass != PASS_LIT || group_count == 0)
	{
		return false;
	}
	IDirect3DVertexDeclaration9 * declaration = Get_Declaration(fvf, false);
	IDirect3DVertexDeclaration9 * foliage_declaration = (PassFoliageShader != nullptr) ? Get_Declaration(fvf, true) : nullptr;
	IDirect3DVertexShader9 * foliage_shader = (foliage_declaration != nullptr) ? PassFoliageShader : nullptr;
	if (declaration == nullptr)
	{
		Rejections[REJECT_RESOURCE]++;
		return false;
	}

	DX8Wrapper::Apply_Render_State_Changes();

	unsigned offset = 0;
	if (!Write_Instances(meshes, counts, group_count, false, offset))
	{
		Rejections[REJECT_RESOURCE]++;
		return false;
	}
	DX8VertexShadingClass::Set_Material_Pass_Constants();

	// A fixed-function pass such as the shroud's draws unlit, taking the vertex colour or white. Shader passes ignore it.
	const Vector4 unlit(0.0f, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(DX8VertexShadingClass::CONSTANT_COLOR_SOURCE, &unlit, 1);

	IDirect3DVertexShader9 * shader = (pass->Wants_World_Position() && WorldPositionShader != nullptr) ? WorldPositionShader : MainShader;
	IDirect3DVertexShader9 * bending_shader = (shader == MainShader) ? foliage_shader : FoliageWorldPositionShader;
	Draw_Instances(declaration, shader, foliage_declaration, (foliage_shader != nullptr) ? bending_shader : nullptr, renderers, counts, group_count, meshes, offset, pass, SpikeVertexShader, SpikePixelShader);
	return true;
}

bool DX8InstancingClass::Is_Solid_Caster(MeshClass * mesh)
{
	if (!SolidCastersAllowed || Pass != PASS_SHADOW_DEPTH || DX8TextureCategoryClass::Is_Force_Multiply() || DX8RendererDebugger::Is_Enabled())
	{
		return false;
	}
	if (mesh->Is_Disruption_Only() || mesh->Has_Decals() || Draws_Foliage(mesh) || mesh->Get_Base_Vertex_Offset() != 0 ||
		(mesh->Get_Shader_Effects() & SoftParticleHookClass::EFFECT_MIRROR) != 0)
	{
		return false;
	}
	MeshModelClass * model = mesh->Peek_Model();
	if (model->Get_Flag(MeshModelClass::ALIGNED) || model->Get_Flag(MeshModelClass::ORIENTED) || model->Get_Flag(MeshModelClass::SKIN))
	{
		return false;
	}

	// Every pass draws the same triangles, so a solid first pass leaves the later ones nothing to add.
	bool solid = false;
	DX8PolygonRendererListIterator it(&model->Get_Polygon_Renderer_List());
	for (;!it.Is_Done();it.Next())
	{
		DX8PolygonRendererClass * renderer = it.Peek_Obj();
		if (renderer->Get_Pass() != 0)
		{
			continue;
		}
		DX8TextureCategoryClass * category = renderer->Get_Texture_Category();
		const ShaderClass shader = category->Get_Shader();
		if (renderer->Is_Strip() || shader.Uses_Alpha() || !DX8MeshRendererClass::Casts_Shadow(shader) || category->Get_Container()->Is_Sorting())
		{
			return false;
		}
		solid = true;
	}
	return solid;
}

struct SolidCasterGroup
{
	MeshModelClass *				Model;
	DX8FVFCategoryContainer *	Container;
	int								Head;		// first caster, the others following through the next list
	int								Count;
	int								First;	// first instance record
};

static bool Solid_Group_Container_Less(const SolidCasterGroup & a, const SolidCasterGroup & b)
{
	return a.Container < b.Container;
}

static void Draw_Solid_Range(unsigned start, unsigned index_count, unsigned min_vertex, unsigned end_vertex, unsigned offset, int count)
{
	DX8Wrapper::Draw_Instanced_Triangles(start, index_count / 3, min_vertex, end_vertex - min_vertex, InstanceBuffer, offset, sizeof(InstanceRecord), count);
	DX8MeshRendererClass::Record_Instanced_Group(count);
}

// The pieces of a model that differ only by texture usually lie next to each other in the index buffer, and then draw as one.
static void Draw_Solid_Group(const SolidCasterGroup & group, unsigned offset)
{
	unsigned start = 0;
	unsigned index_count = 0;
	unsigned min_vertex = 0;
	unsigned end_vertex = 0;
	DX8PolygonRendererListIterator it(&group.Model->Get_Polygon_Renderer_List());
	for (;!it.Is_Done();it.Next())
	{
		DX8PolygonRendererClass * renderer = it.Peek_Obj();
		if (renderer->Get_Pass() != 0)
		{
			continue;
		}
		const unsigned renderer_min = renderer->Get_Min_Vertex_Index();
		const unsigned renderer_end = renderer_min + renderer->Get_Vertex_Index_Range();
		if (index_count != 0 && renderer->Get_Index_Offset() == start + index_count)
		{
			index_count += renderer->Get_Index_Count();
			min_vertex = std::min(min_vertex, renderer_min);
			end_vertex = std::max(end_vertex, renderer_end);
			continue;
		}
		if (index_count != 0)
		{
			Draw_Solid_Range(start, index_count, min_vertex, end_vertex, offset, group.Count);
		}
		start = renderer->Get_Index_Offset();
		index_count = renderer->Get_Index_Count();
		min_vertex = renderer_min;
		end_vertex = renderer_end;
	}
	Draw_Solid_Range(start, index_count, min_vertex, end_vertex, offset, group.Count);
}

bool DX8InstancingClass::Draw_Solid_Casters(const DX8SolidCasterStruct * casters, int count)
{
	static std::vector<SolidCasterGroup> groups;
	static std::vector<int> next;

	if (Pass != PASS_SHADOW_DEPTH || count == 0)
	{
		return false;
	}

	groups.clear();
	next.resize(count);
	for (int i=0;i<count;++i)
	{
		// A model remembers its last group, which is stale unless the group names the model back.
		MeshModelClass * model = casters[i].Model;
		unsigned index = model->Get_Caster_Group();
		if (index >= groups.size() || groups[index].Model != model)
		{
			index = (unsigned)groups.size();
			model->Set_Caster_Group(index);
			SolidCasterGroup group;
			group.Model = model;
			group.Container = model->Get_Polygon_Renderer_List().Peek_Head()->Get_Texture_Category()->Get_Container();
			group.Head = -1;
			group.Count = 0;
			group.First = 0;
			groups.push_back(group);
		}
		next[i] = groups[index].Head;
		groups[index].Head = i;
		groups[index].Count++;
	}
	std::sort(groups.begin(), groups.end(), Solid_Group_Container_Less);

	for (size_t group=0;group<groups.size();++group)
	{
		if ((group == 0 || groups[group].Container != groups[group - 1].Container) && Get_Declaration(groups[group].Container->Get_FVF(), false) == nullptr)
		{
			Rejections[REJECT_RESOURCE]++;
			return false;
		}
	}

	unsigned offset = 0;
	InstanceRecord * record = (count <= INSTANCE_BUFFER_COUNT) ? Lock_Instances(count, offset) : nullptr;
	if (record == nullptr)
	{
		Rejections[REJECT_RESOURCE]++;
		return false;
	}
	const Vector3 zero(0.0f, 0.0f, 0.0f);
	int first = 0;
	for (size_t group=0;group<groups.size();++group)
	{
		groups[group].First = first;
		first += groups[group].Count;
		for (int i=groups[group].Head;i>=0;i=next[i])
		{
			Set_Instance(*record, casters[i].World, zero, zero);
			++record;
		}
	}
	InstanceBuffer->Unlock();

	for (int stage=0;stage<MeshMatDescClass::MAX_TEX_STAGES;++stage)
	{
		DX8Wrapper::Set_Texture(stage, nullptr);
	}
	DX8Wrapper::Set_Material(nullptr);
	DX8Wrapper::Set_Shader(ShaderClass::_PresetOpaqueSolidShader);
	DX8Wrapper::Apply_Render_State_Changes();

	Vector4 constants[DX8VertexShadingClass::CONSTANT_COUNT];
	DX8VertexShadingClass::Get_View_Constants(constants);
	constants[DX8VertexShadingClass::CONSTANT_DIFFUSE_ALPHA].Set(1.0f, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(0, constants, DX8VertexShadingClass::CONSTANT_DIFFUSE_ALPHA + 1);

	for (size_t group=0;group<groups.size();++group)
	{
		if (group == 0 || groups[group].Container != groups[group - 1].Container)
		{
			if (group != 0)
			{
				DX8Wrapper::End_Instanced_Drawing();
			}
			groups[group].Container->Bind_Static_Buffers();
			DX8Wrapper::Set_Index_Buffer_Index_Offset(0);
			DX8Wrapper::Begin_Instanced_Drawing(Get_Declaration(groups[group].Container->Get_FVF(), false), PassShader);
		}
		Draw_Solid_Group(groups[group], offset + groups[group].First * sizeof(InstanceRecord));
	}
	DX8Wrapper::End_Instanced_Drawing();
	return true;
}

void DX8InstancingClass::Take_Rejections(int * counts)
{
	for (int i=0;i<REJECT_COUNT;++i)
	{
		counts[i] = Rejections[i];
		Rejections[i] = 0;
	}
}

void DX8InstancingClass::Add_Rejections(RejectionType type, int count)
{
	Rejections[type] += count;
}

void DX8InstancingClass::Release_Resources()
{
	if (InstanceBuffer != nullptr)
	{
		InstanceBuffer->Release();
		InstanceBuffer = nullptr;
	}
}

void DX8InstancingClass::Shutdown()
{
	Release_Resources();
	for (int i=0;i<DeclarationCount;++i)
	{
		Declarations[i].Declaration->Release();
	}
	DeclarationCount = 0;
	End_Pass();
}

#else

void DX8InstancingClass::Shutdown() {}
void DX8InstancingClass::Release_Resources() {}
void DX8InstancingClass::Take_Rejections(int * counts)
{
	for (int i=0;i<REJECT_COUNT;++i)
	{
		counts[i] = 0;
	}
}
void DX8InstancingClass::Add_Rejections(RejectionType type, int count) {}
void DX8InstancingClass::Set_Main_Shader(IDirect3DVertexShader9 * shader) {}
void DX8InstancingClass::Set_Depth_Spike(IDirect3DVertexShader9 * vertex_shader, DWORD pixel_shader) {}
void DX8InstancingClass::Set_Instanced_Material_Passes(const MaterialPassClass * first, const MaterialPassClass * second, const MaterialPassClass * third) {}
bool DX8InstancingClass::Is_Instanced_Material_Pass(const MaterialPassClass * pass) { return false; }
bool DX8InstancingClass::Draw_Material_Pass_Groups(const MaterialPassClass * pass, DX8PolygonRendererClass * const * renderers, const int * counts, int group_count, MeshClass * const * meshes, unsigned fvf) { return false; }
void DX8InstancingClass::Begin_Shadow_Depth_Pass(IDirect3DVertexShader9 * shader, IDirect3DVertexShader9 * foliage_shader) {}
void DX8InstancingClass::Begin_Lit_Pass() {}
void DX8InstancingClass::End_Pass() {}
bool DX8InstancingClass::Is_Supported() { return false; }
bool DX8InstancingClass::Allows_Category(const ShaderClass & shader, VertexMaterialClass * material, unsigned fvf, bool second_stage_textured) { return false; }
bool DX8InstancingClass::Can_Share_Group(MeshClass * reference, MeshClass * mesh) { return true; }
bool DX8InstancingClass::Draw_Groups(DX8PolygonRendererClass * const * renderers, const int * counts, int group_count, MeshClass * const * meshes, VertexMaterialClass * material, unsigned fvf) { return false; }
bool DX8InstancingClass::Is_Solid_Caster(MeshClass * mesh) { return false; }
bool DX8InstancingClass::Draw_Solid_Casters(const DX8SolidCasterStruct * casters, int count) { return false; }

#endif
