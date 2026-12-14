/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 TheSuperHackers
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

// TheSuperHackers @feature W3DView material viewer.
// Copies the fields an edit changed on one mesh to other meshes. Batch Edit uses
// it across files, and the panel uses it across the meshes selected in one file.

#pragma once

#include "W3dMaterialData.h"

#include <cstring>
#include <string>
#include <vector>

namespace W3dMaterialViewer
{

// The material writer patches structs IN PLACE (fixed-size arrays); it never
// adds or removes textures / shaders / vertex materials / passes. So a batch
// copy is only safe when the two meshes have the SAME structure — identical
// counts of passes, vertex materials, shaders, and textures. Copying across a
// structural mismatch would write values the file can't represent, and the
// writer's post-write validation would (correctly) reject the whole file.
// State variants of the same model normally match; genuinely different meshes
// that merely share a sub-name do not, and are skipped rather than corrupted.
inline bool Mesh_Structures_Compatible(const MeshMaterialData &a,
	const MeshMaterialData &b)
{
	return a.prelit == b.prelit
		&& !a.prelit	// prelit meshes are read-only in the writer
		&& a.passCount == b.passCount
		&& a.vertexMaterials.size() == b.vertexMaterials.size()
		&& a.shaders.size() == b.shaders.size()
		&& a.textures.size() == b.textures.size()
		&& a.passes.size() == b.passes.size();
}

// The bits an edit changed, written over `target`. A changed field of several bits is copied whole.
inline uint32_t Merge_Bits(uint32_t base, uint32_t edited, uint32_t target, uint32_t field_a, uint32_t field_b)
{
	uint32_t changed = base ^ edited;
	if ((changed & field_a) != 0) {
		changed |= field_a;
	}
	if ((changed & field_b) != 0) {
		changed |= field_b;
	}
	return (target & ~changed) | (edited & changed);
}

// Records a changed field name into `changes` (deduped, since the same edit
// is diffed once per target file). Null skips reporting.
inline void Note_Change(std::vector<std::string> *changes, const char *field)
{
	if (changes == nullptr) {
		return;
	}
	for (const std::string &existing : *changes) {
		if (existing == field) {
			return;
		}
	}
	changes->push_back(field);
}

// Applies ONLY the shader fields that differ between `base` and `edited` onto
// `dst`. A field the user left alone stays whatever the target file has, so a
// mesh in another state file keeps its own unrelated shader settings. Records
// each changed field's friendly name into `changes`. Returns true if any
// field was changed.
inline bool Apply_Shader_Deltas(const ShaderData &base,
	const ShaderData &edited, ShaderData &dst,
	std::vector<std::string> *changes)
{
	bool changed = false;
	#define DELTA(field, label) if (edited.field != base.field) \
		{ dst.field = edited.field; changed = true; Note_Change(changes, label); }
	DELTA(depthCompare, "Depth Compare") DELTA(depthMask, "Depth Mask")
	DELTA(destBlend, "Dest Blend") DELTA(priGradient, "Primary Gradient")
	DELTA(secGradient, "Secondary Gradient") DELTA(srcBlend, "Src Blend")
	DELTA(texturing, "Texturing") DELTA(detailColorFunc, "Detail Color Func")
	DELTA(detailAlphaFunc, "Detail Alpha Func") DELTA(alphaTest, "Alpha Test")
	DELTA(postDetailColorFunc, "Post-Detail Color Func")
	DELTA(postDetailAlphaFunc, "Post-Detail Alpha Func")
	#undef DELTA
	return changed;
}

// Applies only the vertex-material fields the user changed (colours, opacity,
// shininess, attributes/mapping, mapper args). The material name is never
// touched.
inline bool Apply_VertexMaterial_Deltas(const VertexMaterialData &base,
	const VertexMaterialData &edited, VertexMaterialData &dst,
	std::vector<std::string> *changes)
{
	bool changed = false;
	#define DELTA(field, label) if (edited.field != base.field) \
		{ dst.field = edited.field; changed = true; Note_Change(changes, label); }
	if (edited.attributes != base.attributes) {
		// W3DVERTMAT_STAGE0_MAPPING_MASK and W3DVERTMAT_STAGE1_MAPPING_MASK
		dst.attributes = Merge_Bits(base.attributes, edited.attributes, dst.attributes, 0x00FF0000, 0x0000FF00);
		changed = true;
		Note_Change(changes, "Mapping / Attributes");
	}
	DELTA(shininess, "Shininess")
	DELTA(opacity, "Opacity") DELTA(translucency, "Translucency")
	DELTA(mapperArgs0, "Mapper Args (stage 0)") DELTA(mapperArgs1, "Mapper Args (stage 1)")
	#undef DELTA
	#define DELTA_RGB(field, label) if (::memcmp(edited.field, base.field, sizeof(edited.field)) != 0) \
		{ ::memcpy(dst.field, edited.field, sizeof(dst.field)); changed = true; Note_Change(changes, label); }
	DELTA_RGB(ambient, "Ambient Color") DELTA_RGB(diffuse, "Diffuse Color")
	DELTA_RGB(specular, "Specular Color") DELTA_RGB(emissive, "Emissive Color")
	#undef DELTA_RGB
	return changed;
}

// Applies only the texture SETTINGS the user changed (attributes incl. clamp
// bits, anim type, frame count/rate). The texture *name* (which file the mesh
// points at) is never touched, so each state variant keeps its own textures.
inline bool Apply_Texture_Deltas(const TextureData &base,
	const TextureData &edited, TextureData &dst,
	std::vector<std::string> *changes)
{
	bool changed = false;
	#define DELTA(field, label) if (edited.field != base.field) \
		{ dst.field = edited.field; changed = true; Note_Change(changes, label); }
	if (edited.attributes != base.attributes) {
		// W3DTEXTURE_HINT_MASK
		dst.attributes = (uint16_t)Merge_Bits(base.attributes, edited.attributes, dst.attributes, 0xFF00, 0);
		changed = true;
		Note_Change(changes, "Texture Settings (clamp / hint / LOD)");
	}
	DELTA(animType, "Anim Type")
	DELTA(frameCount, "Frame Count") DELTA(frameRate, "Frame Rate")
	#undef DELTA
	// Ensure a texture-info chunk exists to hold any changed settings.
	if (changed && edited.hasInfo) {
		dst.hasInfo = true;
	}
	return changed;
}

// Applies the user's edits (baseline vs edited) onto one structurally-matching
// target mesh, field by field, leaving unchanged fields as the target had
// them, and records the changed field names in `changes`. Returns true if
// anything was applied. Requires all three meshes to be structurally
// compatible (same pass/material/shader/texture counts) — the baseline and
// edited always are (same file); the target is checked by the caller via
// Mesh_Structures_Compatible.
inline bool Apply_Mesh_Deltas(const MeshMaterialData &base,
	const MeshMaterialData &edited,
	MeshMaterialData &dst,
	std::vector<std::string> *changes)
{
	bool changed = false;
	for (size_t i = 0; i < edited.shaders.size() && i < base.shaders.size()
			&& i < dst.shaders.size(); i++) {
		changed |= Apply_Shader_Deltas(base.shaders[i], edited.shaders[i], dst.shaders[i], changes);
	}
	for (size_t i = 0; i < edited.vertexMaterials.size() && i < base.vertexMaterials.size()
			&& i < dst.vertexMaterials.size(); i++) {
		changed |= Apply_VertexMaterial_Deltas(base.vertexMaterials[i],
			edited.vertexMaterials[i], dst.vertexMaterials[i], changes);
	}
	for (size_t i = 0; i < edited.textures.size() && i < base.textures.size()
			&& i < dst.textures.size(); i++) {
		changed |= Apply_Texture_Deltas(base.textures[i], edited.textures[i], dst.textures[i], changes);
	}
	return changed;
}

// True when an edit to one mesh lands on the same pass and stage of the other.
inline bool Mesh_Layouts_Match(const MeshMaterialData &a, const MeshMaterialData &b)
{
	if (!Mesh_Structures_Compatible(a, b)) {
		return false;
	}
	for (size_t i = 0; i < a.passes.size(); i++) {
		const PassData &pass_a = a.passes[i];
		const PassData &pass_b = b.passes[i];
		if (pass_a.vertexMaterialIndex != pass_b.vertexMaterialIndex
				|| pass_a.shaderIndex != pass_b.shaderIndex
				|| pass_a.stageTextureIndex[0] != pass_b.stageTextureIndex[0]
				|| pass_a.stageTextureIndex[1] != pass_b.stageTextureIndex[1]) {
			return false;
		}
	}
	return true;
}

// Apply_Mesh_Deltas plus the fields Batch Edit leaves to each file: the surface
// type, the sort level and the texture names.
inline bool Apply_Selection_Deltas(const MeshMaterialData &base, const MeshMaterialData &edited,
	MeshMaterialData &dst, std::vector<std::string> *changes)
{
	bool changed = Apply_Mesh_Deltas(base, edited, dst, changes);
	if (edited.surfaceType != base.surfaceType) {
		dst.surfaceType = edited.surfaceType;
		changed = true;
		Note_Change(changes, "Surface Type");
	}
	if (edited.sortLevel != base.sortLevel) {
		dst.sortLevel = edited.sortLevel;
		changed = true;
		Note_Change(changes, "Sort Level");
	}
	for (size_t i = 0; i < edited.textures.size() && i < base.textures.size()
			&& i < dst.textures.size(); i++) {
		const TextureData &texture = edited.textures[i];
		if (texture.name != base.textures[i].name) {
			dst.textures[i].name = texture.name;
			dst.textures[i].resolvedPath = texture.resolvedPath;
			dst.textures[i].previewWidth = texture.previewWidth;
			dst.textures[i].previewHeight = texture.previewHeight;
			dst.textures[i].previewPixels = texture.previewPixels;
			changed = true;
			Note_Change(changes, "Texture Name");
		}
	}
	return changed;
}

} // namespace W3dMaterialViewer
