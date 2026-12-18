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
 *                     $Archive:: /Commando/Code/ww3d2/matpass.h                              $*
 *                                                                                             *
 *              Original Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 6                                                           $*
 *                                                                                             *
 * 06/27/02 KM Texture class abstraction																			*
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WW3D2/shader.h"

class TextureClass;
class VertexMaterialClass;
class MeshModelClass;
class MeshClass;
class OBBoxClass;
class DX8PolygonRendererClass;

/**
** MaterialPassClass
**
** This class wraps all of the data needed to describe an additional
** material pass for any object.  The motivation for this class is to
** implement certain types of special effects.  All data needed to
** apply the pass should be generated procedurally.  Typically a
** vertex processor will be used to generate any needed u-v's or vertex
** colors.  Alternatively, we could add the option to request to
** re-use the model's existing u-v's or vertex colors.
**
**
*/
class MaterialPassClass : public RefCountClass
{
public:

	MaterialPassClass();
	virtual ~MaterialPassClass() override;

	/// MW: Had to make this virtual so app can perform direct/custom D3D setup.
	virtual void	Install_Materials() const;
	virtual void	UnInstall_Materials() const { };	///< reset/cleanup D3D states
	/// Called before each polygon group of the mesh draws, so a pass can use that group's own textures.
	virtual void	Install_Polygon_Materials(DX8PolygonRendererClass * renderer, MeshClass * mesh = nullptr) const { }
	/// Installs what one instanced draw of the group's first meshes needs, and returns how many of them it takes.
	virtual int		Install_Instance_Materials(DX8PolygonRendererClass * renderer, MeshClass * const * meshes, int count) const
	{
		Install_Polygon_Materials(renderer, count == 1 ? meshes[0] : nullptr);
		return count;
	}
	/// The pass whose vertex processing this one shares, so copies of a whitelisted pass pass the same checks.
	virtual const MaterialPassClass *	Peek_Vertex_Shading_Key() const { return this; }
	/// Whether instanced draws of the pass need the vertex shader that also hands over the world position.
	virtual bool	Wants_World_Position() const { return false; }

	void							Set_Texture(TextureClass * Texture,int stage = 0);
	void							Set_Shader(ShaderClass shader);
	void							Set_Material(VertexMaterialClass * mat);

	TextureClass *				Get_Texture(int stage = 0) const;
	VertexMaterialClass *	Get_Material() const;

	TextureClass *				Peek_Texture(int stage = 0) const;
	ShaderClass					Peek_Shader()	const							{ return Shader; }
	VertexMaterialClass *	Peek_Material() const						{ return Material; }

	void							Set_Cull_Volume(OBBoxClass * volume)		{ CullVolume = volume; }
	OBBoxClass *				Get_Cull_Volume() const					{ return CullVolume; }

	void							Enable_On_Translucent_Meshes(bool onoff)	{ EnableOnTranslucentMeshes = onoff; }
	bool							Is_Enabled_On_Translucent_Meshes()		{ return EnableOnTranslucentMeshes; }

	/// A sorted mesh draws its base after the passes, so a pass that tests depth equal turns this off.
	void							Enable_On_Sorted_Meshes(bool onoff)			{ EnableOnSortedMeshes = onoff; }
	bool							Is_Enabled_On_Sorted_Meshes()				{ return EnableOnSortedMeshes; }

	static void					Enable_Per_Polygon_Culling(bool onoff)		{ EnablePerPolygonCulling = onoff; }
	static bool					Is_Per_Polygon_Culling_Enabled()		{ return EnablePerPolygonCulling; }

protected:

	enum { MAX_TEX_STAGES = 8 };

	TextureClass *				Texture[MAX_TEX_STAGES];
	ShaderClass					Shader;
	VertexMaterialClass *	Material;
	bool							EnableOnTranslucentMeshes;
	bool							EnableOnSortedMeshes;

	OBBoxClass *				CullVolume;
	static bool					EnablePerPolygonCulling;

};


inline TextureClass * MaterialPassClass::Peek_Texture(int stage) const
{
	WWASSERT(stage >= 0);
	WWASSERT(stage < MAX_TEX_STAGES);
	return Texture[stage];
}
