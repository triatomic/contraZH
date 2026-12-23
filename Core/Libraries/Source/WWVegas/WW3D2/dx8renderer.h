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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : ww3d                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/dx8renderer.h                          $*
 *                                                                                             *
 *              Original Author:: Jani Penttinen                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 29                                                          $*
 *                                                                                             *
 * 06/27/02 KM Changes to max texture stage caps																*
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WWLib/wwstring.h"
#include "WWLib/simplevec.h"
#include "WWLib/Vector.h"
#include "dx8list.h"
#include "WW3D2/shader.h"
#include "dx8wrapper.h"
#include "WW3D2/meshmatdesc.h"
#include <vector>

struct DX8SolidCasterStruct;
class RenderInfoClass;
class IndexBufferClass;
class VertexBufferClass;
class DX8RenderTypeArrayClass;
class MeshClass;
class MeshModelClass;
class DX8PolygonRendererClass;
class Vertex_Split_Table;
class DX8FVFCategoryContainer;
class DecalMeshClass;
class MaterialPassClass;
class MatPassTaskClass;
class PolyRenderTaskClass;
class TextureClass;
class VertexMaterialClass;
class CameraClass;

#define RECORD_RENDER(I,P) render_stats[I].count++; render_stats[I].polys+=P;

/**
** DX8TextureCategoryClass
** This class is used for each Material-Texture-Shader combination that is encountered during rendering.
** Each polygon_renderer that uses the same 'TextureCategory' will be linked to the 'TextureCategory' object.
** Then, all polygons will be rendered in 'TextureCategory' batches to reduce the number of stage changes
** (and most importantly, texture changes) that we cause in DX8.
*/
class DX8TextureCategoryClass : public MultiListObjectClass
{
	int												pass;
	TextureClass *									textures[MeshMatDescClass::MAX_TEX_STAGES];
	ShaderClass										shader;
	VertexMaterialClass *						material;
	DX8PolygonRendererList						PolygonRendererList;
	DX8FVFCategoryContainer*					container;

	PolyRenderTaskClass *						render_task_head;			// polygon renderers queued for rendering
	PolyRenderTaskClass *						bloom_task_head;			// additive tasks already drawn this frame, kept for the bloom replay
	static bool											m_gForceMultiply;  // Forces opaque materials to use the multiply blend - pseudo transparent effect.  jba.

	void									Render_Task(PolyRenderTaskClass * prt, VertexMaterialClass * vmaterial, const ShaderClass & theShader, ShaderClass theAlphaShader, bool replay);
	bool									Allows_Instancing() const;
	void									Render_Instanced_Groups(VertexMaterialClass * vmaterial, bool keep_for_bloom);

public:

	DX8TextureCategoryClass(DX8FVFCategoryContainer* container,TextureClass** textures, ShaderClass shd, VertexMaterialClass* mat,int pass);
	virtual ~DX8TextureCategoryClass() override;

	void									Add_Render_Task(DX8PolygonRendererClass * p_renderer,MeshClass * p_mesh);

	void									Render();
	bool									Anything_To_Render() { return (render_task_head != nullptr); }
	void									Clear_Render_List();

	bool									Is_Additive() const;
	bool									Is_Emissive_Glow() const;
	void									Render_Bloom();
	void									Clear_Bloom_List();

	TextureClass *						Peek_Texture(int stage)	{ return textures[stage]; }
	const VertexMaterialClass *	Peek_Material() { return material; }
	ShaderClass							Get_Shader() { return shader; }

	DX8PolygonRendererList&			Get_Polygon_Renderer_List() { return PolygonRendererList; }

	unsigned Add_Mesh(
		Vertex_Split_Table& split_buffer,
		unsigned vertex_offset,
		unsigned index_offset,
		IndexBufferClass* index_buffer,
		unsigned pass);
	void Log(bool only_visible);

	void Remove_Polygon_Renderer(DX8PolygonRendererClass* p_renderer);
	void Add_Polygon_Renderer(DX8PolygonRendererClass* p_renderer,DX8PolygonRendererClass* add_after_this=nullptr);


	DX8FVFCategoryContainer * Get_Container() { return container; }

	// Force multiply blend on all objects inserted from now on. (Doesn't affect the objects that are already in the lists)
	static void						SetForceMultiply(bool multiply) { m_gForceMultiply=multiply; }
	static bool						Is_Force_Multiply() { return m_gForceMultiply; }

};

// ----------------------------------------------------------------------------

/**
** DX8FVFCategoryContainer
*/

class DX8FVFCategoryContainer : public MultiListObjectClass
{
public:
	enum {
		MAX_PASSES=4
	};
protected:

	TextureCategoryList									texture_category_list[MAX_PASSES];
	TextureCategoryList									visible_texture_category_list[MAX_PASSES];

	MatPassTaskClass *									visible_matpass_head;
	MatPassTaskClass *									visible_matpass_tail;

	IndexBufferClass *									index_buffer;
	int														used_indices;
	unsigned													FVF;
	unsigned													passes;
	unsigned													uv_coordinate_channels;
	bool														sorting;
	bool														AnythingToRender;
	bool														AnyDelayedPassesToRender;

	void Generate_Texture_Categories(Vertex_Split_Table& split_table,unsigned vertex_offset);
	void Insert_To_Texture_Category(
		Vertex_Split_Table& split_table,
		TextureClass** textures,
		VertexMaterialClass* mat,
		ShaderClass shader,
		int pass,
		unsigned vertex_offset);

	bool Anything_To_Render()					{ return AnythingToRender; }
	bool Any_Delayed_Passes_To_Render()	{ return AnyDelayedPassesToRender; }

	void Render_Procedural_Material_Passes();
	void Render_Instanced_Material_Passes();
	void Render_Material_Pass_Window();

	DX8TextureCategoryClass* Find_Matching_Texture_Category(
		TextureClass* texture,
		unsigned pass,
		unsigned stage,
		DX8TextureCategoryClass* ref_category);

	DX8TextureCategoryClass* Find_Matching_Texture_Category(
		VertexMaterialClass* vmat,
		unsigned pass,
		DX8TextureCategoryClass* ref_category);

public:

	DX8FVFCategoryContainer(unsigned FVF,bool sorting);
	virtual ~DX8FVFCategoryContainer() override;

	static unsigned Define_FVF(MeshModelClass* mmc,bool enable_lighting);
	bool Is_Sorting() const { return sorting; }

	void Change_Polygon_Renderer_Texture(
		DX8PolygonRendererList& polygon_renderer_list,
		TextureClass* texture,
		TextureClass* new_texture,
		unsigned pass,
		unsigned stage);

	void Change_Polygon_Renderer_Material(
		DX8PolygonRendererList& polygon_renderer_list,
		VertexMaterialClass* vmat,
		VertexMaterialClass* new_vmat,
		unsigned pass);

	void Remove_Texture_Category(DX8TextureCategoryClass* tex_category);

	virtual void Render()=0;
	virtual void Add_Mesh(MeshModelClass* mmc)=0;
	virtual void Log(bool only_visible)=0;
	virtual bool Check_If_Mesh_Fits(MeshModelClass* mmc)=0;
	virtual bool Bind_Static_Buffers()=0;	// false when the vertices only exist during Render

	unsigned Get_FVF() const { return FVF; }

	void Add_Visible_Texture_Category(DX8TextureCategoryClass * tex_category,int pass)
	{
		WWASSERT(pass<MAX_PASSES);
		WWASSERT(tex_category != nullptr);
		WWASSERT(texture_category_list[pass].Contains(tex_category));
		visible_texture_category_list[pass].Add(tex_category);
		AnythingToRender=true;
	}

	/*
	** Material pass rendering.  The following two functions allow procedural material passes
	** to be applied to meshes in this FVF category.  In certain cases, the game will *only* render
	** the procedural pass and not the base materials for the mesh.  When this happens there can
	** be rendering errors unless these procedural passes are rendered after all of the meshes in
	** the scene.  The virtual method Add_Delayed_Material_Pass is used in this case.
	*/
	void Add_Visible_Material_Pass(MaterialPassClass * pass,MeshClass * mesh);
	virtual void Add_Delayed_Visible_Material_Pass(MaterialPassClass * pass, MeshClass * mesh) = 0;
	virtual void Render_Delayed_Procedural_Material_Passes() = 0;
};


/**
** DX8RigidFVFCategoryContainer
** This is an FVFCategoryContainer for rigid (non-skin) meshes
*/
class DX8RigidFVFCategoryContainer : public DX8FVFCategoryContainer
{
public:
	DX8RigidFVFCategoryContainer(unsigned FVF,bool sorting);
	virtual ~DX8RigidFVFCategoryContainer() override;

	virtual void Add_Mesh(MeshModelClass* mmc) override;
	virtual void Log(bool only_visible) override;
	virtual bool Check_If_Mesh_Fits(MeshModelClass* mmc) override;
	virtual bool Bind_Static_Buffers() override;
	// A sorting container's buffers only ever queue a draw for the end of the scene, so the bloom
	// replay copies the fragment into plain dynamic buffers and draws it while its target is bound.
	void Draw_Copied(DX8PolygonRendererClass* renderer, unsigned base_vertex_offset);

	virtual void Render() override;	// Generic render function

	/*
	** This method adds a material pass which must be rendered after all of the other rendering is complete.
	** This is needed whenever a mesh turns off its base passes and renders a translucent pass on its geometry.
	*/
	virtual void Add_Delayed_Visible_Material_Pass(MaterialPassClass * pass, MeshClass * mesh) override;
	virtual void Render_Delayed_Procedural_Material_Passes() override;

protected:


	VertexBufferClass *	vertex_buffer;
	int						used_vertices;

	MatPassTaskClass *	delayed_matpass_head;
	MatPassTaskClass *	delayed_matpass_tail;

};


/**
** DX8SkinFVFCategoryContainer
** This is an FVFCategoryContainer for skin meshes
*/
class DX8SkinFVFCategoryContainer: public DX8FVFCategoryContainer
{
public:
	DX8SkinFVFCategoryContainer(bool sorting);
	virtual ~DX8SkinFVFCategoryContainer() override;

	virtual void Render() override;
	virtual void Add_Mesh(MeshModelClass* mmc) override;
	virtual void Log(bool only_visible) override;
	virtual bool Check_If_Mesh_Fits(MeshModelClass* mmc) override;
	virtual bool Bind_Static_Buffers() override { return false; }

	void Add_Visible_Skin(MeshClass * mesh);

	/*
	** Since skins are already rendered after the rigid meshes, the Add_Delayed_Material_Pass function simply
	** routes into the Add_Visible_Material_Pass method and no extra overhead is added.
	*/
	virtual void Add_Delayed_Visible_Material_Pass(MaterialPassClass * pass, MeshClass * mesh) override { Add_Visible_Material_Pass(pass,mesh); }
	virtual void Render_Delayed_Procedural_Material_Passes() override { }

	// Drops a model's place in the skinned vertex buffer when it leaves the rendering system.
	static void Forget_Skinned_Model(MeshModelClass* mmc);

private:

	void Reset();
	void clearVisibleSkinList();

	// Skins that the vertex shader can deform draw first from the skinned vertex buffer, and leave
	// the visible list so the CPU deforms only the rest.
	bool Wants_Skinned_Vertices(MeshModelClass* mmc) const;
	void Add_Skinned_Vertices(MeshModelClass* mmc);
	void Release_Skinned_Vertices();
	bool Allows_Skinning(MeshClass * mesh, const MeshClass * const * pass_meshes, int pass_mesh_count);
	void Render_Skinned_Meshes();
	void Render_Skinned_Material_Passes();

	unsigned int								VisibleVertexCount;
	MeshClass *									VisibleSkinHead;
	MeshClass *									VisibleSkinTail;

	VertexBufferClass *						SkinnedVertexBuffer;
	int											UsedSkinnedVertices;

};



// Per-frame draw counts that measure how many draws hardware instancing could merge.
struct DX8InstancingStatsStruct
{
	enum { SCENE_MAIN, SCENE_SHADOW_DEPTH, SCENE_COUNT };
	enum { SIZE_CLASSES = 4, MAX_PASSES = 8 };

	// Whether each mesh's material pass drew batched in a window, and why it drew alone otherwise.
	enum
	{
		PASS_PATH_WINDOW,			// batched in a window
		PASS_PATH_NOT_LIT,			// outside the instanced main scene
		PASS_PATH_SORTING,			// a sorting container
		PASS_PATH_UNBOUND,			// a container without static buffers
		PASS_PATH_NOT_WINDOW_PASS,	// a pass instancing does not redraw, or culled per polygon
		PASS_PATH_OVERRIDE,			// a mesh with a material pass override
		PASS_PATH_SKIN,				// a skin mesh
		PASS_PATH_DELAYED,			// a pass held back for the delayed list
		PASS_PATH_COUNT
	};

	struct SceneStruct
	{
		int	RigidDraws;
		int	EligibleDraws[SIZE_CLASSES];	// grouped by how many share a polygon renderer: 1, 2-3, 4-15, 16+
		int	InstancedCalls;
		int	InstancedMeshes;
	};

	SceneStruct						Scenes[SCENE_COUNT];
	const MaterialPassClass *	Passes[MAX_PASSES];
	int								PassDraws[MAX_PASSES];
	int								OtherPassDraws;
	int								PassPaths[PASS_PATH_COUNT];
	int								PassWindows;	// windows drawn, each installing its passes once
};

/**
** DX8MeshRendererClass
** This object is controller for the entire DX8 mesh rendering system.  It organizes mesh
** fragments into groups based on FVF, texture, and material.  During rendering, a list of
** the visible mesh fragments is composed and rendered.  There is a global instance of this
** class called TheDX8MeshRenderer that should be used for all mesh rendering.
*/
class DX8MeshRendererClass
{
public:
	DX8MeshRendererClass();
	~DX8MeshRendererClass();

	void						Init();
	void						Shutdown();

	void						Flush();
	void						Clear_Pending_Delete_Lists();

	// While capture is on, Flush keeps every additive draw so Flush_Bloom can draw it again into the bloom target.
	static void				Enable_Bloom_Capture(bool enable) { bloom_capture=enable; }
	static bool				Is_Bloom_Capture_Enabled() { return bloom_capture; }
	// How brightly _emi glow masks replay into the bloom target, 0 for not at all.
	static void				Set_Bloom_Emissive_Intensity(float intensity) { bloom_emissive_intensity=intensity; }
	static float			Get_Bloom_Emissive_Intensity() { return bloom_emissive_intensity; }
	void						Add_Bloom_Category(DX8TextureCategoryClass* category);
	void						Flush_Bloom();
	void						Clear_Bloom_Lists();
	bool						Has_Bloom_Tasks() const { return bloom_categories.Count() > 0; }

	static void				Set_Stats_Scene(int scene) { stats_scene=scene; }
	static int				Get_Stats_Scene() { return stats_scene; }

	// False for the blend modes of glows and effects, which leave no depth in the shadow map.
	static bool				Casts_Shadow(const ShaderClass& shader);
	static void				Record_Rigid_Draw() { instancing_stats.Scenes[stats_scene].RigidDraws++; }
	static void				Record_Eligible_Group(int draws);
	static void				Record_Instanced_Group(int draws);
	static void				Record_Material_Pass(const MaterialPassClass* pass, int draws);
	static void				Record_Material_Pass_Path(int path) { instancing_stats.PassPaths[path]++; }
	static void				Record_Material_Pass_Window() { instancing_stats.PassWindows++; }
	static void				Take_Instancing_Stats(DX8InstancingStatsStruct& stats);

	void						Log_Statistics_String(bool only_visible);
	static void				Request_Log_Statistics();

	void						Register_Mesh_Type(MeshModelClass* mmc);
	void						Unregister_Mesh_Type(MeshModelClass* mmc);
	void						Set_Camera(CameraClass* cam) { camera=cam; }
	CameraClass *			Peek_Camera()	{ return camera; }
	void						Add_To_Render_List(DecalMeshClass * decalmesh);

	// Shadow casters that need no textures wait in a list of their own. Add returns false for a mesh that has to queue its pieces.
	bool						Add_Solid_Caster(MeshClass * mesh);
	void						Add_Solid_Casters(const std::vector<DX8SolidCasterStruct>& casters);
	void						Flush_Solid_Casters(RenderInfoClass& rinfo);

	// Enable or disable lighting on all objects inserted from now on. (Doesn't affect the objects that are already in the lists)
	void						Enable_Lighting(bool enable) { enable_lighting=enable; }

	// This should be called at the beginning of a game or menu or after a major modifications to the scene...
	void						Invalidate(bool shutdown=false);	// Added flag so it doesn't allocate more mem when shutting down. -MW

protected:

	void Render_Decal_Meshes();

	bool													enable_lighting;
	CameraClass *										camera;

	SimpleDynVecClass<FVFCategoryList *>		texture_category_container_lists_rigid;
	FVFCategoryList *									texture_category_container_list_skin;
	SimpleDynVecClass<DX8TextureCategoryClass *>	bloom_categories;		// categories holding kept additive tasks
	static bool											bloom_capture;
	static float										bloom_emissive_intensity;
	static int											stats_scene;
	static DX8InstancingStatsStruct				instancing_stats;

	DecalMeshClass *									visible_decal_meshes;


};

extern DX8MeshRendererClass TheDX8MeshRenderer;
