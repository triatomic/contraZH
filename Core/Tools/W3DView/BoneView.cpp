/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

#include "StdAfx.h"
#include "BoneView.h"
#include "ViewportOverlay.h"

#include "WW3D2/camera.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/rendobj.h"

#include <algorithm>
#include <array>
#include <float.h>
#include <math.h>
#include <string.h>
#include <vector>

namespace
{

// Median distance of the pivots from their center that a bone size of 1 is made for
const float REFERENCE_SPREAD = 5.0F;

// Cosine between a bone's X axis and a child that continues the bone
const float CHILD_ALIGNMENT = 0.95F;

const float PICK_PIXELS = 8.0F;
const float OUTLINE_PIXELS = 1.3F;
const float CONTOUR_PIXELS = 2.4F;
const int TEXTURE_SIZE = 64;

const Vector3 COLOR_MAX_BONE(150, 176, 214);
const Vector3 COLOR_MAX_JOINT(255, 214, 92);
const Vector3 COLOR_LEFT(86, 132, 214);
const Vector3 COLOR_RIGHT(92, 178, 104);
const Vector3 COLOR_MIDDLE(214, 178, 92);
const Vector3 COLOR_SELECTED(255, 255, 255);
const Vector3 COLOR_SELECTED_JOINT(255, 120, 40);
const Vector3 COLOR_SELECTED_MESH(255, 140, 40);
const Vector3 COLOR_MARKER(232, 92, 200);
const Vector3 COLOR_LINK(190, 190, 190);
const Vector3 COLOR_AXES[3] = { Vector3(240, 70, 60), Vector3(80, 210, 80), Vector3(80, 130, 255) };

struct BonePivot
{
	Vector3	position;
	Vector3	axes[3];
	Vector3	direction;	// from the joint along the bone
	int		parent;
	int		target;		// child the bone ends at, or -1
	float		length;		// 0 for a pivot without a bone
	float		reach;		// how far the skin goes along the X axis
	int		child_count;
	bool		has_mesh;
	bool		has_skin;
	bool		is_end;		// another bone ends here
};

struct BoneLayout
{
	std::vector<BonePivot>	pivots;
	float							scale;
};

struct SolidVertex
{
	Vector3	position;
	DWORD		color;
};

struct MeshVertex
{
	Vector3	position;
	DWORD		color;
	float		u, v;
	int		pivot;
};

struct MeshPart
{
	std::vector<MeshVertex>	vertices;
	std::vector<WORD>			indices;
	const char					*name;		// without the "OBJECT." prefix
	bool							is_effect;
	bool							two_sided;
};

const DWORD SOLID_FVF = D3DFVF_XYZ | D3DFVF_DIFFUSE;

struct MeshDeviceVertex
{
	Vector3	position;
	DWORD		color;
	float		u, v;
};

const DWORD MESH_FVF = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

Vector3 Unit(const Vector3 &v)
{
	const float length = v.Length();
	return (length > 0.000001F) ? v * (1.0F / length) : Vector3(1.0F, 0.0F, 0.0F);
}

// Any two axes square to x, turned with hint so that a bone shows its roll
void Make_Frame(const Vector3 &x, const Vector3 &hint, Vector3 &y, Vector3 &z)
{
	Vector3 side = hint - x * Vector3::Dot_Product(hint, x);
	if (side.Length() < 0.1F)
	{
		const Vector3 other = (fabsf(x.Z) < 0.8F) ? Vector3(0.0F, 0.0F, 1.0F) : Vector3(1.0F, 0.0F, 0.0F);
		side = other - x * Vector3::Dot_Product(other, x);
	}
	y = Unit(side);
	Vector3::Cross_Product(x, y, &z);
}

DWORD Pack(const Vector3 &color, float alpha = 1.0F)
{
	const int r = (int)min(max(color.X, 0.0F), 255.0F);
	const int g = (int)min(max(color.Y, 0.0F), 255.0F);
	const int b = (int)min(max(color.Z, 0.0F), 255.0F);
	return D3DCOLOR_ARGB((int)(alpha * 255.0F + 0.5F), r, g, b);
}


//
// Meshes
//

bool Is_Named(const MeshPart &part, const std::vector<std::string> &names)
{
	for (size_t i = 0; i < names.size(); i++)
	{
		if (::lstrcmpiA(part.name, names[i].c_str()) == 0)
		{
			return true;
		}
	}
	return false;
}

// Headlight cones and muzzle flashes are effects, which would only cover what is behind them
bool Is_Effect_Mesh(MeshClass *mesh, MeshModelClass *model)
{
	if (::_strnicmp(BoneView::Get_Part_Name(mesh->Get_Name()), "HEADLIGHT", 9) == 0)
	{
		return true;
	}
	return model->Get_Polygon_Count() > 0 && model->Get_Shader(0, 0).Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE;
}

// Meshes that turn to the camera count as two-sided, because their faces are only turned as they are drawn
bool Is_Two_Sided(MeshModelClass *model)
{
	return model->Get_Flag(MeshGeometryClass::ALIGNED) || model->Get_Flag(MeshGeometryClass::ORIENTED) ||
		(model->Get_Polygon_Count() > 0 && model->Get_Shader(0, 0).Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE);
}

// owner is the pivot the mesh hangs on, or -1 where the skeleton has none for it. parts may be null.
void Collect_Mesh(MeshClass *mesh, int owner, bool own_skeleton, BoneLayout &layout, std::vector<MeshPart> *parts, const CameraClass *camera)
{
	MeshModelClass *model = mesh->Peek_Model();
	if (model == nullptr)
	{
		return;
	}

	const int pivot_count = (int)layout.pivots.size();
	const int vertex_count = model->Get_Vertex_Count();
	const bool skin = model->Get_Flag(MeshGeometryClass::SKIN) != 0 && mesh->Get_Container() != nullptr && mesh->Get_Container()->Get_HTree() != nullptr;
	const uint16 *links = (skin && own_skeleton) ? model->Get_Vertex_Bone_Links() : nullptr;

	if (links != nullptr)
	{
		// A skin stores each vertex in the space of its bone
		const Vector3 *source = model->Get_Vertex_Array();
		for (int i = 0; i < vertex_count; i++)
		{
			if (links[i] < pivot_count)
			{
				BonePivot &pivot = layout.pivots[links[i]];
				pivot.has_mesh = true;
				pivot.has_skin = true;
				pivot.reach = max(pivot.reach, source[i].X);
			}
		}
	}
	else if (owner >= 0 && owner < pivot_count)
	{
		layout.pivots[owner].has_mesh = true;
	}

	if (parts == nullptr || camera == nullptr || vertex_count <= 0 || !mesh->Is_Not_Hidden_At_All())
	{
		return;
	}

	std::vector<Vector3> positions(vertex_count);
	std::vector<Vector3> normals(vertex_count);
	if (skin)
	{
		mesh->Get_Deformed_Vertices(&positions[0], &normals[0]);
	}
	else
	{
		const Matrix3D &transform = mesh->Get_Transform();
		const Vector3 *source = model->Get_Vertex_Array();
		const Vector3 *source_normals = model->Get_Vertex_Normal_Array();
		for (int i = 0; i < vertex_count; i++)
		{
			Matrix3D::Transform_Vector(transform, source[i], &positions[i]);
			normals[i] = transform.Rotate_Vector(source_normals[i]);
		}
	}

	parts->push_back(MeshPart());
	MeshPart &part = parts->back();
	part.name = BoneView::Get_Part_Name(mesh->Get_Name());
	part.is_effect = Is_Effect_Mesh(mesh, model);
	part.two_sided = Is_Two_Sided(model);
	part.vertices.resize(vertex_count);

	// The texture is looked up by the normal as the camera sees it
	const Vector3 right = camera->Get_Transform().Get_X_Vector();
	const Vector3 up = camera->Get_Transform().Get_Y_Vector();
	for (int i = 0; i < vertex_count; i++)
	{
		const Vector3 normal = Unit(normals[i]);
		MeshVertex &vertex = part.vertices[i];
		vertex.position = positions[i];
		vertex.color = 0;
		vertex.u = 0.5F + 0.48F * Vector3::Dot_Product(normal, right);
		vertex.v = 0.5F - 0.48F * Vector3::Dot_Product(normal, up);
		vertex.pivot = (links != nullptr) ? links[i] : owner;
	}

	const TriIndex *polygons = model->Get_Polygon_Array();
	const int polygon_count = model->Get_Polygon_Count();
	part.indices.reserve(polygon_count * 3);
	for (int i = 0; i < polygon_count; i++)
	{
		part.indices.push_back(polygons[i].I);
		part.indices.push_back(polygons[i].J);
		part.indices.push_back(polygons[i].K);
	}
}

void Collect_Object(RenderObjClass *obj, int owner, bool top, BoneLayout &layout, std::vector<MeshPart> *parts, const CameraClass *camera)
{
	if (obj == nullptr)
	{
		return;
	}

	if (obj->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		// The top object holds its meshes directly, so their bone links are its own pivots
		Collect_Mesh((MeshClass *)obj, owner, top, layout, parts, camera);
		return;
	}

	if (obj->Class_ID() != RenderObjClass::CLASSID_HLOD)
	{
		return;
	}

	HLodClass *hlod = (HLodClass *)obj;
	const int level = hlod->Get_LOD_Level();
	if (level >= 0 && level < hlod->Get_Lod_Count())
	{
		for (int i = 0; i < hlod->Get_Lod_Model_Count(level); i++)
		{
			RenderObjClass *model = hlod->Peek_Lod_Model(level, i);
			const bool direct = top && model != nullptr && model->Class_ID() == RenderObjClass::CLASSID_MESH;
			Collect_Object(model, top ? hlod->Get_Lod_Model_Bone(level, i) : owner, direct, layout, parts, camera);
		}
	}
	for (int i = 0; i < hlod->Get_Additional_Model_Count(); i++)
	{
		RenderObjClass *model = hlod->Peek_Additional_Model(i);
		const bool direct = top && model != nullptr && model->Class_ID() == RenderObjClass::CLASSID_MESH;
		Collect_Object(model, top ? hlod->Get_Additional_Model_Bone(i) : owner, direct, layout, parts, camera);
	}
}


//
// Bone layout
//

// W3D stores pivots without lengths, so each bone runs to the child that continues it
void Build_Layout(RenderObjClass *obj, BoneLayout &layout, std::vector<MeshPart> *parts, const CameraClass *camera)
{
	const HTreeClass *htree = obj->Get_HTree();
	const int count = htree->Num_Pivots();
	layout.pivots.resize(count);

	std::vector<Matrix3D> rest(count);
	const Matrix3D identity(true);
	for (int i = 0; i < count; i++)
	{
		// Get_Bone_Transform brings the pose up to date
		const Matrix3D &transform = obj->Get_Bone_Transform(i);
		BonePivot &pivot = layout.pivots[i];
		pivot.position = transform.Get_Translation();
		pivot.axes[0] = Unit(transform.Get_X_Vector());
		pivot.axes[1] = Unit(transform.Get_Y_Vector());
		pivot.axes[2] = Unit(transform.Get_Z_Vector());
		pivot.direction = pivot.axes[0];
		pivot.parent = (i > 0) ? htree->Get_Parent_Index(i) : -1;
		pivot.target = -1;
		pivot.length = 0.0F;
		pivot.reach = 0.0F;
		pivot.child_count = 0;
		pivot.has_mesh = false;
		pivot.has_skin = false;
		pivot.is_end = false;

		if (i > 0)
		{
			layout.pivots[pivot.parent].child_count++;
		}

		htree->Simple_Evaluate_Pivot(i, identity, &rest[i]);
	}

	Collect_Object(obj, 0, true, layout, parts, camera);

	// The rest pose sets the size, so the bones do not pulse with the animation
	Vector3 rest_center(0.0F, 0.0F, 0.0F);
	for (int i = 1; i < count; i++)
	{
		rest_center += rest[i].Get_Translation() * (1.0F / (count - 1));
	}
	// The median, because some skeletons park a weapon pivot far from the body
	std::vector<float> distances;
	for (int i = 1; i < count; i++)
	{
		distances.push_back((rest[i].Get_Translation() - rest_center).Length());
	}
	std::nth_element(distances.begin(), distances.begin() + distances.size() / 2, distances.end());
	float spread = distances[distances.size() / 2];
	SphereClass sphere;
	obj->Get_Obj_Space_Bounding_Sphere(sphere);
	spread = max(spread, sphere.Radius * 0.25F);
	layout.scale = max(spread, 0.01F) / REFERENCE_SPREAD;

	const float shortest = 0.15F * layout.scale;
	float total_length = 0.0F;
	int bone_count = 0;

	for (int i = 1; i < count; i++)
	{
		BonePivot &pivot = layout.pivots[i];
		int best = -1;
		float best_length = shortest;
		int farthest = -1;
		float farthest_length = shortest;
		for (int child = i + 1; child < count; child++)
		{
			if (layout.pivots[child].parent != i)
			{
				continue;
			}
			const Vector3 offset = rest[child].Get_Translation() - rest[i].Get_Translation();
			const float length = offset.Length();
			if (length > farthest_length)
			{
				farthest = child;
				farthest_length = length;
			}
			if (length > best_length && Vector3::Dot_Product(offset, rest[i].Get_X_Vector()) > length * CHILD_ALIGNMENT)
			{
				best = child;
				best_length = length;
			}
		}

		// A foot points down its shin, so inside a limb any child will do
		if (best < 0 && pivot.has_skin && layout.pivots[pivot.parent].length > 0.0F)
		{
			best = farthest;
		}

		if (best >= 0)
		{
			const Vector3 offset = layout.pivots[best].position - pivot.position;
			pivot.length = offset.Length();
			if (pivot.length > shortest * 0.1F)
			{
				pivot.direction = Unit(offset);
				pivot.target = best;
				layout.pivots[best].is_end = true;
				total_length += pivot.length;
				bone_count++;
			}
			else
			{
				pivot.length = 0.0F;
			}
		}
	}

	// The head and the hands end where their skin does
	for (int i = 1; i < count; i++)
	{
		BonePivot &pivot = layout.pivots[i];
		const float parent_length = layout.pivots[pivot.parent].length;
		if (pivot.target < 0 && pivot.has_skin && parent_length > 0.0F && layout.pivots[pivot.parent].target == i)
		{
			pivot.length = max(min(pivot.reach, total_length / bone_count), parent_length * 0.3F);
		}
	}
}

// Root pivots on the ground would link to everything
bool Is_Root(const BoneLayout &layout, int index)
{
	const BonePivot &pivot = layout.pivots[index];
	return index == 0 || (pivot.parent == 0 && !pivot.has_mesh && pivot.length == 0.0F);
}

bool Is_Marker(const BonePivot &pivot)
{
	return !pivot.has_mesh && !pivot.is_end && pivot.child_count == 0;
}


//
// Solid shapes
//

// Collects lit triangles. Shapes are closed, so facing the camera decides between body and outline.
class SolidBatch
{
public:
	SolidBatch(const CameraClass &camera, float outline)
		: m_Eye(camera.Get_Transform().Get_Translation()),
		  m_Outline(outline)
	{
		const Matrix3D &transform = camera.Get_Transform();
		m_Key = Unit(transform.Get_Z_Vector() * 0.75F + transform.Get_Y_Vector() * 0.65F - transform.Get_X_Vector() * 0.45F);
	}

	struct Ring
	{
		float distance;
		float width;
	};

	// A square or round body along x, from the first ring to the last
	void Add_Body(const Vector3 &origin, const Vector3 &x, const Vector3 &hint, const Ring *rings, int ring_count, int sides, const Vector3 &color, bool outline = true)
	{
		Add_Body_Faces(origin, x, hint, rings, ring_count, sides, color, 0.0F);
		if (outline)
		{
			Add_Body_Faces(origin, x, hint, rings, ring_count, sides, color, m_Outline);
		}
	}

	void Add_Stick(const Vector3 &from, const Vector3 &to, float radius, const Vector3 &color, bool outline = true)
	{
		const Vector3 offset = to - from;
		const Ring rings[2] = { { 0.0F, radius }, { offset.Length(), radius } };
		Add_Body(from, Unit(offset), Vector3(0.3F, 0.5F, 0.81F), rings, 2, 6, color, outline);
	}

	void Add_Ball(const Vector3 &center, float radius, const Vector3 &color)
	{
		Add_Ball_Faces(center, radius, color, false);
		Add_Ball_Faces(center, radius + m_Outline, color, true);
	}

	const std::vector<SolidVertex> &Get_Vertices() const	{ return m_Vertices; }

private:
	DWORD Shade(const Vector3 &color, const Vector3 &normal) const
	{
		const float light = max(Vector3::Dot_Product(normal, m_Key), 0.0F);
		const float shine = 60.0F * powf(light, 24.0F);
		return Pack(color * (0.42F + 0.72F * light) + Vector3(shine, shine, shine));
	}

	void Add_Triangle(const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &outward, const Vector3 &color, bool outline)
	{
		if ((Vector3::Dot_Product(outward, m_Eye - a) < 0.0F) != outline)
		{
			return;
		}
		const DWORD packed = outline ? Pack(color * 0.22F) : Shade(color, outward);
		const SolidVertex vertices[3] = { { a, packed }, { b, packed }, { c, packed } };
		m_Vertices.insert(m_Vertices.end(), vertices, vertices + 3);
	}

	void Add_Body_Faces(const Vector3 &origin, const Vector3 &x, const Vector3 &hint, const Ring *rings, int ring_count, int sides, const Vector3 &color, float grow)
	{
		const int MAX_RINGS = 4;
		const int MAX_SIDES = 8;
		Vector3 points[MAX_RINGS][MAX_SIDES];
		Vector3 y, z;
		Make_Frame(x, hint, y, z);

		const float half_step = WWMATH_PI / sides;
		for (int ring = 0; ring < ring_count; ring++)
		{
			const float along = rings[ring].distance + ((ring == 0) ? -grow : (ring == ring_count - 1) ? grow : 0.0F);
			const float radius = (rings[ring].width + grow) / cosf(half_step);
			for (int side = 0; side < sides; side++)
			{
				const float angle = half_step * (2 * side + 1);
				points[ring][side] = origin + x * along + y * (cosf(angle) * radius) + z * (sinf(angle) * radius);
			}
		}

		const bool outline = grow > 0.0F;
		for (int ring = 0; ring + 1 < ring_count; ring++)
		{
			for (int side = 0; side < sides; side++)
			{
				const int next = (side + 1) % sides;
				const Vector3 &a = points[ring][side];
				const Vector3 &b = points[ring][next];
				const Vector3 &c = points[ring + 1][next];
				const Vector3 &d = points[ring + 1][side];
				Vector3 outward;
				Vector3::Cross_Product(c - a, d - b, &outward);
				outward = Unit(outward);
				Add_Triangle(a, b, c, outward, color, outline);
				Add_Triangle(a, c, d, outward, color, outline);
			}
		}
		for (int side = 1; side + 1 < sides; side++)
		{
			Add_Triangle(points[0][0], points[0][side], points[0][side + 1], -x, color, outline);
			Add_Triangle(points[ring_count - 1][0], points[ring_count - 1][side], points[ring_count - 1][side + 1], x, color, outline);
		}
	}

	void Add_Ball_Faces(const Vector3 &center, float radius, const Vector3 &color, bool outline)
	{
		const int STACKS = 8;
		const int SLICES = 14;
		Vector3 normals[STACKS + 1][SLICES + 1];
		for (int stack = 0; stack <= STACKS; stack++)
		{
			const float polar = WWMATH_PI * stack / STACKS;
			for (int slice = 0; slice <= SLICES; slice++)
			{
				const float around = 2.0F * WWMATH_PI * slice / SLICES;
				normals[stack][slice] = Vector3(sinf(polar) * cosf(around), sinf(polar) * sinf(around), cosf(polar));
			}
		}

		const DWORD dark = Pack(color * 0.22F);
		for (int stack = 0; stack < STACKS; stack++)
		{
			for (int slice = 0; slice < SLICES; slice++)
			{
				const Vector3 *corners[4] = { &normals[stack][slice], &normals[stack + 1][slice], &normals[stack + 1][slice + 1], &normals[stack][slice + 1] };
				const Vector3 middle = *corners[0] + *corners[1] + *corners[2] + *corners[3];
				if ((Vector3::Dot_Product(middle, m_Eye - (center + *corners[0] * radius)) < 0.0F) != outline)
				{
					continue;
				}

				const int order[6] = { 0, 1, 2, 0, 2, 3 };
				for (int i = 0; i < 6; i++)
				{
					const Vector3 &normal = *corners[order[i]];
					const SolidVertex vertex = { center + normal * radius, outline ? dark : Shade(color, normal) };
					m_Vertices.push_back(vertex);
				}
			}
		}
	}

	std::vector<SolidVertex>	m_Vertices;
	Vector3							m_Eye;
	Vector3							m_Key;
	float								m_Outline;
};

// Biped names carry the side as a word of its own
Vector3 Side_Color(const char *name)
{
	CString key(name);
	key.MakeUpper();
	if (key.Find(" L ") >= 0)
	{
		return COLOR_LEFT;
	}
	if (key.Find(" R ") >= 0)
	{
		return COLOR_RIGHT;
	}
	return COLOR_MIDDLE;
}

float Bone_Width(float length, float unit)
{
	return min(0.13F * length + 0.06F * unit, 0.36F * unit);
}

float Joint_Radius(BoneView::Look look, float unit)
{
	return ((look == BoneView::LOOK_BIPED) ? 0.2F : 0.15F) * unit;
}

void Add_Bone(SolidBatch &batch, const BonePivot &pivot, BoneView::Look look, float unit, const Vector3 &color)
{
	const float length = pivot.length;
	const float width = Bone_Width(length, unit);
	if (look == BoneView::LOOK_MAX_BONES)
	{
		const SolidBatch::Ring rings[3] = { { 0.0F, width * 0.03F }, { min(width * 1.1F, length * 0.3F), width }, { length, width * 0.16F } };
		batch.Add_Body(pivot.position, pivot.direction, pivot.axes[1], rings, 3, 4, color);
	}
	else if (look == BoneView::LOOK_BIPED)
	{
		const float gap = min(0.2F * unit, length * 0.22F);
		const SolidBatch::Ring rings[3] = { { gap, width * 0.75F }, { max(length * 0.3F, gap * 1.1F), width * 1.1F }, { length - gap, width * 0.6F } };
		batch.Add_Body(pivot.position, pivot.direction, pivot.axes[1], rings, 3, 4, color);
	}
	else
	{
		batch.Add_Stick(pivot.position, pivot.position + pivot.direction * length, 0.045F * unit, color);
	}
}

void Add_Marker(SolidBatch &batch, const BonePivot &pivot, float unit, const Vector3 &color)
{
	const float half = 0.17F * unit;
	for (int axis = 0; axis < 3; axis++)
	{
		const Vector3 &x = pivot.axes[axis];
		const Vector3 &y = pivot.axes[(axis + 1) % 3];
		const Vector3 &z = pivot.axes[(axis + 2) % 3];
		batch.Add_Stick(pivot.position - x * half * 1.9F, pivot.position + x * half * 1.9F, 0.026F * unit, color, false);
		for (int corner = 0; corner < 4; corner++)
		{
			const Vector3 edge = pivot.position + y * ((corner & 1) ? half : -half) + z * ((corner & 2) ? half : -half);
			batch.Add_Stick(edge - x * half, edge + x * half, 0.016F * unit, color, false);
		}
	}
}

void Add_Link(SolidBatch &batch, const Vector3 &from, const Vector3 &to, float unit)
{
	const Vector3 offset = to - from;
	const int dashes = min(max((int)(offset.Length() / (0.22F * unit)), 1), 100);
	for (int i = 0; i < dashes; i++)
	{
		batch.Add_Stick(from + offset * ((float)i / dashes), from + offset * ((i + 0.55F) / dashes), 0.02F * unit, COLOR_LINK, false);
	}
}

void Add_Skeleton(SolidBatch &batch, RenderObjClass *obj, const BoneLayout &layout, BoneView::Look look, float unit, int selected)
{
	for (int i = 1; i < (int)layout.pivots.size(); i++)
	{
		const BonePivot &pivot = layout.pivots[i];
		const bool is_selected = (i == selected);
		const Vector3 side = Side_Color(obj->Get_Bone_Name(i));

		if (pivot.length > 0.0F)
		{
			const Vector3 color = (look == BoneView::LOOK_MAX_BONES) ? COLOR_MAX_BONE : side;
			Add_Bone(batch, pivot, look, unit, is_selected ? COLOR_SELECTED : color);
		}

		if (Is_Marker(pivot))
		{
			Add_Marker(batch, pivot, unit, is_selected ? COLOR_SELECTED : COLOR_MARKER);
		}
		else
		{
			Vector3 color = side;
			if (look == BoneView::LOOK_MAX_BONES)
			{
				color = COLOR_MAX_JOINT;
			}
			else if (look == BoneView::LOOK_BIPED)
			{
				color = side * 0.55F + Vector3(100, 100, 100);
			}
			batch.Add_Ball(pivot.position, Joint_Radius(look, unit), is_selected ? COLOR_SELECTED_JOINT : color);
		}

		if (is_selected || (look == BoneView::LOOK_STICKS && pivot.length > 0.0F))
		{
			for (int axis = 0; axis < 3; axis++)
			{
				batch.Add_Stick(pivot.position, pivot.position + pivot.axes[axis] * ((is_selected ? 1.3F : 0.62F) * unit),
					(is_selected ? 0.04F : 0.026F) * unit, COLOR_AXES[axis], false);
			}
		}

		if (!Is_Root(layout, pivot.parent) && layout.pivots[pivot.parent].target != i)
		{
			Add_Link(batch, layout.pivots[pivot.parent].position, pivot.position, unit);
		}
	}
}


//
// Mesh drawing
//

// Maps the normal seen by the camera to a grey shade, or to a coverage that rises towards the rim
void Fill_Texture(BoneView::Look look, std::vector<DWORD> &pixels)
{
	pixels.resize(TEXTURE_SIZE * TEXTURE_SIZE);
	for (int y = 0; y < TEXTURE_SIZE; y++)
	{
		for (int x = 0; x < TEXTURE_SIZE; x++)
		{
			const float nx = ((x + 0.5F) / TEXTURE_SIZE - 0.5F) / 0.48F;
			const float ny = ((y + 0.5F) / TEXTURE_SIZE - 0.5F) / 0.48F;
			const float facing = sqrtf(max(1.0F - nx * nx - ny * ny, 0.0F));
			Vector3 shade(255, 255, 255);
			float alpha = 1.0F;
			if (look == BoneView::LOOK_MAX_BONES)
			{
				shade *= min(0.38F + 0.72F * facing, 1.0F);
			}
			else
			{
				alpha = 0.06F + 0.55F * powf(1.0F - facing, 2.6F);
			}
			pixels[y * TEXTURE_SIZE + x] = Pack(shade, alpha);
		}
	}
}

void Color_Mesh(std::vector<MeshPart> &parts, const Vector3 &color, float alpha, int selected, const std::vector<std::string> &selected_meshes, float selected_alpha)
{
	const DWORD normal = Pack(color, alpha);
	const DWORD highlight = Pack(COLOR_SELECTED_MESH, selected_alpha);
	for (size_t p = 0; p < parts.size(); p++)
	{
		const bool whole_mesh = Is_Named(parts[p], selected_meshes);
		for (size_t i = 0; i < parts[p].vertices.size(); i++)
		{
			MeshVertex &vertex = parts[p].vertices[i];
			vertex.color = (whole_mesh || (selected >= 0 && vertex.pivot == selected)) ? highlight : normal;
		}
	}
}

void Draw_Mesh(IDirect3DDevice8 *dev, const std::vector<MeshPart> &parts)
{
	Renderer::Set_Vertex_Format_Raw(MESH_FVF);
	std::vector<MeshDeviceVertex> vertices;
	for (size_t p = 0; p < parts.size(); p++)
	{
		const MeshPart &part = parts[p];
		if (part.indices.empty())
		{
			continue;
		}
		vertices.resize(part.vertices.size());
		for (size_t i = 0; i < vertices.size(); i++)
		{
			const MeshVertex &source = part.vertices[i];
			const MeshDeviceVertex vertex = { source.position, source.color, source.u, source.v };
			vertices[i] = vertex;
		}
		dev->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, (UINT)vertices.size(), (UINT)(part.indices.size() / 3),
			&part.indices[0], D3DFMT_INDEX16, &vertices[0], sizeof(MeshDeviceVertex));
	}
}

// Blends only the nearest surface, so the far side of the mesh does not show through the near one
void Draw_Mesh_Surface(IDirect3DDevice8 *dev, const std::vector<MeshPart> &parts)
{
	Renderer::Set_Render_State_Raw(D3DRS_ZWRITEENABLE, TRUE);
	Renderer::Set_Render_State_Raw(D3DRS_COLORWRITEENABLE, 0);
	Draw_Mesh(dev, parts);
	Renderer::Set_Render_State_Raw(D3DRS_ZWRITEENABLE, FALSE);
	Renderer::Set_Render_State_Raw(D3DRS_COLORWRITEENABLE, 0x0F);
	Draw_Mesh(dev, parts);
}

void Draw_Triangles(IDirect3DDevice8 *dev, const std::vector<SolidVertex> &vertices)
{
	// One call draws at most as many triangles as the oldest cards take
	const size_t batch = 3 * 20000;
	for (size_t first = 0; first < vertices.size(); first += batch)
	{
		const size_t count = min(batch, vertices.size() - first);
		dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(count / 3), &vertices[first], sizeof(SolidVertex));
	}
}

void Draw_Solid(IDirect3DDevice8 *dev, const SolidBatch &batch)
{
	Set_Overlay_Texture(dev, nullptr);
	Renderer::Set_Vertex_Format_Raw(SOLID_FVF);
	Renderer::Set_Render_State_Raw(D3DRS_ZWRITEENABLE, TRUE);
	Draw_Triangles(dev, batch.Get_Vertices());
}

// Coverage and shade both come from the texture times the vertex colour
void Set_Mesh_Texture(IDirect3DTexture8 *texture)
{
	Renderer::Bind_Texture_Raw(0, texture);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
}

float Distance_To_Segment(float px, float py, const Vector3 &a, const Vector3 &b)
{
	const float dx = b.X - a.X;
	const float dy = b.Y - a.Y;
	const float square = dx * dx + dy * dy;
	const float t = (square > 0.0F) ? min(max(((px - a.X) * dx + (py - a.Y) * dy) / square, 0.0F), 1.0F) : 0.0F;
	return hypotf(px - (a.X + dx * t), py - (a.Y + dy * t));
}

// Distance along the ray to the triangle, or -1. The back of a triangle counts only when two_sided is set.
float Ray_To_Triangle(const Vector3 &origin, const Vector3 &direction, const Vector3 &a, const Vector3 &b, const Vector3 &c, bool two_sided)
{
	const Vector3 ab = b - a;
	const Vector3 ac = c - a;
	Vector3 p;
	Vector3::Cross_Product(direction, ac, &p);
	const float determinant = Vector3::Dot_Product(ab, p);
	if (determinant == 0.0F || (determinant < 0.0F && !two_sided))
	{
		return -1.0F;
	}
	const Vector3 offset = origin - a;
	const float u = Vector3::Dot_Product(offset, p) / determinant;
	Vector3 q;
	Vector3::Cross_Product(offset, ab, &q);
	const float v = Vector3::Dot_Product(direction, q) / determinant;
	if (u < 0.0F || v < 0.0F || u + v > 1.0F)
	{
		return -1.0F;
	}
	return Vector3::Dot_Product(ac, q) / determinant;
}

void Collect_Meshes(RenderObjClass *obj, const CameraClass &camera, std::vector<MeshPart> &parts)
{
	if (BoneView::Can_Show(obj))
	{
		obj->Get_Bone_Transform(0);	// brings the pose up to date
	}
	BoneLayout layout;
	Collect_Object(obj, -1, true, layout, &parts, &camera);
}

struct MeshEdge
{
	int	from;
	int	to;
	bool	on_left;		// the side its face lies on, as the camera sees the edge

	bool operator<(const MeshEdge &that) const
	{
		return (from != that.from) ? from < that.from : to < that.to;
	}
};

// Numbers the vertices so that those at one place share a number, as a mesh splits them along its seams
void Weld_Vertices(const std::vector<MeshVertex> &vertices, std::vector<int> &welded)
{
	const int count = (int)vertices.size();
	Vector3 low = vertices[0].position;
	Vector3 high = low;
	for (int i = 1; i < count; i++)
	{
		low.Update_Min(vertices[i].position);
		high.Update_Max(vertices[i].position);
	}
	const float cell = max((high - low).Length() * 0.0005F, 0.000001F);

	std::vector<std::array<int, 4>> keys(count);
	for (int i = 0; i < count; i++)
	{
		const Vector3 place = (vertices[i].position - low) * (1.0F / cell);
		keys[i] = { (int)(place.X + 0.5F), (int)(place.Y + 0.5F), (int)(place.Z + 0.5F), i };
	}
	std::sort(keys.begin(), keys.end());

	welded.resize(count);
	int first = 0;
	for (int i = 0; i < count; i++)
	{
		if (!std::equal(keys[i].begin(), keys[i].begin() + 3, keys[first].begin()))
		{
			first = i;
		}
		welded[keys[i][3]] = keys[first][3];
	}
}

// An edge is on the contour when the camera sees all of its faces on one side of it. The direction of the
// faces does not matter, because fences and the like hold each face twice, once per side.
void Add_Contour(const MeshPart &part, const CameraClass &camera, float width, std::vector<SolidVertex> &lines)
{
	if (part.indices.empty())
	{
		return;
	}

	std::vector<int> welded;
	Weld_Vertices(part.vertices, welded);

	const Vector3 eye = camera.Get_Transform().Get_Translation();
	std::vector<MeshEdge> edges;
	edges.reserve(part.indices.size());
	for (size_t i = 0; i + 2 < part.indices.size(); i += 3)
	{
		const int corners[3] = { welded[part.indices[i]], welded[part.indices[i + 1]], welded[part.indices[i + 2]] };
		if (corners[0] == corners[1] || corners[1] == corners[2] || corners[2] == corners[0])
		{
			continue;
		}
		for (int side = 0; side < 3; side++)
		{
			const int from = min(corners[side], corners[(side + 1) % 3]);
			const int to = max(corners[side], corners[(side + 1) % 3]);
			Vector3 left;
			Vector3::Cross_Product(part.vertices[from].position - eye, part.vertices[to].position - eye, &left);
			const bool on_left = Vector3::Dot_Product(left, part.vertices[corners[(side + 2) % 3]].position - eye) > 0.0F;
			const MeshEdge edge = { from, to, on_left };
			edges.push_back(edge);
		}
	}
	std::sort(edges.begin(), edges.end());

	const DWORD color = Pack(COLOR_SELECTED_MESH);
	for (size_t first = 0; first < edges.size(); )
	{
		size_t last = first;
		bool one_side = true;
		while (last < edges.size() && edges[last].from == edges[first].from && edges[last].to == edges[first].to)
		{
			one_side &= (edges[last].on_left == edges[first].on_left);
			last++;
		}
		if (one_side)
		{
			// A little nearer than the mesh, so that its own faces do not cut into the line
			const Vector3 a = eye + (part.vertices[edges[first].from].position - eye) * 0.998F;
			const Vector3 b = eye + (part.vertices[edges[first].to].position - eye) * 0.998F;
			const Vector3 along = Unit(b - a) * (width * 0.5F);
			Vector3 across;
			Vector3::Cross_Product(along, eye - a, &across);
			across = Unit(across) * (width * 0.5F);
			const SolidVertex quad[4] = { { a - along - across, color }, { b + along - across, color }, { b + along + across, color }, { a - along + across, color } };
			const int order[6] = { 0, 1, 2, 0, 2, 3 };
			for (int i = 0; i < 6; i++)
			{
				lines.push_back(quad[order[i]]);
			}
		}
		first = last;
	}
}

// World size of a pixel at the distance of the object
float Pixel_Size(RenderObjClass *obj, const CameraClass &camera, int view_height)
{
	const float distance = (obj->Get_Bounding_Sphere().Center - camera.Get_Transform().Get_Translation()).Length();
	return 2.0F * distance * tanf(camera.Get_Vertical_FOV() * 0.5F) / view_height;
}

bool To_Pixels(const CameraClass &camera, const Vector3 &position, int width, int height, Vector3 &pixel)
{
	const CameraClass::ProjectionResType result = camera.Project(pixel, position);
	pixel.X = (pixel.X * 0.5F + 0.5F) * width;
	pixel.Y = (0.5F - pixel.Y * 0.5F) * height;
	return result != CameraClass::OUTSIDE_NEAR_CLIP && result != CameraClass::OUTSIDE_FAR_CLIP;
}

}	// namespace


bool BoneView::Can_Show(RenderObjClass *obj)
{
	const HTreeClass *htree = (obj != nullptr) ? obj->Get_HTree() : nullptr;
	return htree != nullptr && htree->Num_Pivots() > 1;
}


const char *BoneView::Get_Part_Name(const char *full_name)
{
	const char *dot = (full_name != nullptr) ? ::strchr(full_name, '.') : nullptr;
	return (dot != nullptr) ? dot + 1 : (full_name != nullptr) ? full_name : "";
}


int BoneView::Find_Pivot(RenderObjClass *obj, const char *name)
{
	if (!Can_Show(obj) || name == nullptr || name[0] == '\0')
	{
		return -1;
	}

	for (int i = 1; i < obj->Get_Num_Bones(); i++)
	{
		const char *bone_name = obj->Get_Bone_Name(i);
		if (bone_name != nullptr && ::lstrcmpiA(bone_name, name) == 0)
		{
			return i;
		}
	}
	return -1;
}


void BoneView::Render(RenderObjClass *obj, const CameraClass &camera, int view_height, Look look, float size, int selected, const std::vector<std::string> &selected_meshes)
{
	IDirect3DDevice8 *dev = DX8Wrapper::_Get_D3D_Device8();
	if (dev == nullptr || view_height <= 0 || !Can_Show(obj))
	{
		return;
	}

	BoneLayout layout;
	std::vector<MeshPart> parts;
	Build_Layout(obj, layout, &parts, &camera);
	for (size_t p = parts.size(); p-- > 0; )
	{
		if (parts[p].is_effect && !Is_Named(parts[p], selected_meshes))
		{
			parts.erase(parts.begin() + p);
		}
	}
	const float unit = layout.scale * size;

	// The outline keeps its width in pixels at any zoom
	SolidBatch batch(camera, Pixel_Size(obj, camera, view_height) * OUTLINE_PIXELS);
	Add_Skeleton(batch, obj, layout, look, unit, selected);

	std::vector<DWORD> pixels;
	Fill_Texture(look, pixels);
	IDirect3DTexture8 *texture = Create_Overlay_Texture(dev, TEXTURE_SIZE, TEXTURE_SIZE, &pixels[0]);
	if (texture == nullptr)
	{
		return;
	}

	const Matrix3D identity(true);
	Renderer::Set_Transform(RenderTransform_World, identity);
	OverlayStates saved;
	Begin_Overlay(dev, saved);
	Renderer::Set_Render_State_Raw(D3DRS_ZENABLE, D3DZB_TRUE);
	Renderer::Set_Render_State_Raw(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	Set_Mesh_Texture(texture);

	if (look == LOOK_MAX_BONES)
	{
		Color_Mesh(parts, Vector3(180, 180, 180), 0.42F, selected, selected_meshes, 0.6F);
		Draw_Mesh_Surface(dev, parts);
	}
	else if (look == LOOK_BIPED)
	{
		Color_Mesh(parts, Vector3(84, 158, 240), 1.0F, selected, selected_meshes, 1.0F);
		Draw_Mesh(dev, parts);
	}
	else
	{
		Color_Mesh(parts, Vector3(150, 150, 150), 0.5F, selected, selected_meshes, 1.0F);
		Draw_Mesh(dev, parts);
		Set_Overlay_Texture(dev, nullptr);
		Color_Mesh(parts, Vector3(150, 180, 200), 0.32F, selected, selected_meshes, 0.7F);
		Renderer::Set_Render_State_Raw(D3DRS_FILLMODE, D3DFILL_WIREFRAME);
		Draw_Mesh(dev, parts);
		Renderer::Set_Render_State_Raw(D3DRS_FILLMODE, D3DFILL_SOLID);
	}

	// The bones show through the mesh and the ground
	dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0F, 0);
	Draw_Solid(dev, batch);

	if (look == LOOK_MAX_BONES)
	{
		// A second thin coat puts the bones inside the glass
		Set_Mesh_Texture(texture);
		Color_Mesh(parts, Vector3(180, 180, 180), 0.2F, selected, selected_meshes, 0.3F);
		Draw_Mesh_Surface(dev, parts);
	}

	End_Overlay(dev, saved);
	texture->Release();
}


int BoneView::Pick(RenderObjClass *obj, const CameraClass &camera, POINT point, int view_width, int view_height, float size)
{
	if (!Can_Show(obj) || view_width <= 0 || view_height <= 0)
	{
		return -1;
	}

	BoneLayout layout;
	Build_Layout(obj, layout, nullptr, nullptr);

	const float px = (float)point.x;
	const float py = (float)point.y;
	const Vector3 right = camera.Get_Transform().Get_X_Vector();
	int best = -1;
	float best_distance = PICK_PIXELS;
	for (int i = 1; i < (int)layout.pivots.size(); i++)
	{
		const BonePivot &pivot = layout.pivots[i];
		Vector3 joint, side;
		if (!To_Pixels(camera, pivot.position, view_width, view_height, joint) ||
			 !To_Pixels(camera, pivot.position + right * layout.scale * size, view_width, view_height, side))
		{
			continue;
		}

		// A joint wins over the bones that meet in it
		const float unit = side.X - joint.X;
		float distance = hypotf(px - joint.X, py - joint.Y) - 0.2F * unit - 1.0F;
		Vector3 end;
		if (pivot.length > 0.0F && To_Pixels(camera, pivot.position + pivot.direction * pivot.length, view_width, view_height, end))
		{
			distance = min(distance, max(Distance_To_Segment(px, py, joint, end) - 0.25F * unit, 0.0F));
		}
		if (distance < best_distance)
		{
			best = i;
			best_distance = distance;
		}
	}
	return best;
}


std::vector<bool> BoneView::Find_Pivots_With_Mesh(RenderObjClass *obj)
{
	std::vector<bool> found;
	if (Can_Show(obj))
	{
		BoneLayout layout;
		Build_Layout(obj, layout, nullptr, nullptr);
		for (size_t i = 0; i < layout.pivots.size(); i++)
		{
			found.push_back(layout.pivots[i].has_mesh);
		}
	}
	return found;
}


CString BoneView::Pick_Mesh(RenderObjClass *obj, const CameraClass &camera, POINT point, int view_width, int view_height, bool both_sides)
{
	if (obj == nullptr || view_width <= 0 || view_height <= 0)
	{
		return CString();
	}

	std::vector<MeshPart> parts;
	Collect_Meshes(obj, camera, parts);

	const Vector2 view_point(2.0F * (point.x + 0.5F) / view_width - 1.0F, 1.0F - 2.0F * (point.y + 0.5F) / view_height);
	const Vector3 eye = camera.Get_Transform().Get_Translation();
	Vector3 target;
	camera.Un_Project(target, view_point);
	const Vector3 direction = Unit(target - eye);

	// An effect is picked only where nothing solid is behind it
	const char *best[2] = { nullptr, nullptr };
	float best_distance[2] = { FLT_MAX, FLT_MAX };
	for (size_t p = 0; p < parts.size(); p++)
	{
		const MeshPart &part = parts[p];
		const int tier = part.is_effect ? 1 : 0;
		for (size_t i = 0; i + 2 < part.indices.size(); i += 3)
		{
			const float distance = Ray_To_Triangle(eye, direction, part.vertices[part.indices[i]].position,
				part.vertices[part.indices[i + 1]].position, part.vertices[part.indices[i + 2]].position, both_sides || part.two_sided);
			if (distance > 0.0F && distance < best_distance[tier])
			{
				best[tier] = part.name;
				best_distance[tier] = distance;
			}
		}
	}
	return CString((best[0] != nullptr) ? best[0] : best[1]);
}


void BoneView::Render_Mesh_Outline(RenderObjClass *obj, const CameraClass &camera, int view_height, const std::vector<std::string> &names)
{
	IDirect3DDevice8 *dev = DX8Wrapper::_Get_D3D_Device8();
	if (dev == nullptr || obj == nullptr || view_height <= 0)
	{
		return;
	}

	std::vector<MeshPart> parts;
	Collect_Meshes(obj, camera, parts);
	const float width = Pixel_Size(obj, camera, view_height) * CONTOUR_PIXELS;
	std::vector<SolidVertex> lines;
	for (size_t p = 0; p < parts.size(); p++)
	{
		if (Is_Named(parts[p], names))
		{
			Add_Contour(parts[p], camera, width, lines);
		}
	}
	if (lines.empty())
	{
		return;
	}

	const Matrix3D identity(true);
	Renderer::Set_Transform(RenderTransform_World, identity);
	OverlayStates saved;
	Begin_Overlay(dev, saved);
	Set_Overlay_Texture(dev, nullptr);
	Renderer::Set_Vertex_Format_Raw(SOLID_FVF);
	Renderer::Set_Render_State_Raw(D3DRS_ZENABLE, D3DZB_TRUE);
	Draw_Triangles(dev, lines);

	const DWORD covered = Pack(COLOR_SELECTED_MESH, 0.3F);
	for (size_t i = 0; i < lines.size(); i++)
	{
		lines[i].color = covered;
	}
	Renderer::Set_Render_State_Raw(D3DRS_ZFUNC, D3DCMP_GREATER);
	Draw_Triangles(dev, lines);
	End_Overlay(dev, saved);
}
