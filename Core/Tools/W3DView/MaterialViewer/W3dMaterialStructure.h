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
// Deletes and renames meshes, and adds or removes passes and texture stages in a document.

#pragma once

#include "W3dMaterialData.h"

#include <algorithm>
#include <string.h>
#include <string>
#include <vector>

namespace W3dMaterialViewer
{

// MeshMatDescClass::MAX_PASSES and MAX_TEX_STAGES
const int MAX_MESH_PASSES = 4;
const int MAX_PASS_STAGES = 2;

// W3D_NAME_LEN less its terminator
const int MAX_MESH_NAME = 15;

inline int Live_Mesh_Count(const MaterialDocument &document)
{
	int count = 0;
	for (const MeshMaterialData &mesh : document.meshes) {
		if (!mesh.deleted) {
			count++;
		}
	}
	return count;
}

inline bool Same_Name(const std::string &a, const std::string &b)
{
	return _stricmp(a.c_str(), b.c_str()) == 0;
}

// Where the mesh's own name starts in "Container.Mesh".
inline size_t Short_Name_Start(const std::string &full_name)
{
	const size_t dot = full_name.find('.');
	return (dot == std::string::npos) ? 0 : dot + 1;
}

// Why the mesh cannot take any new name, or null.
inline const char *Rename_Blocker(const MaterialDocument &document, int index)
{
	if (index < 0 || index >= (int)document.meshes.size() || document.meshes[index].deleted) {
		return "Select a mesh to rename it.";
	}
	if (!document.meshListEditable) {
		return "This file lists its meshes in an old format the editor cannot rewrite, so none can be renamed.";
	}
	const std::string &loaded = document.meshes[index].loadedName;
	if (Same_Name(loaded, document.topLevelName)) {
		return "This mesh is the whole model, and the game finds it by the file name, so it keeps its name.";
	}
	for (size_t i = 0; i < document.meshes.size(); i++) {
		if ((int)i != index && Same_Name(document.meshes[i].loadedName, loaded)) {
			return "Another mesh in the file has the same name, so the model's mesh list cannot tell them apart.";
		}
	}
	return nullptr;
}

// Why `short_name` does not suit the mesh, or null.
inline const char *New_Name_Problem(const MaterialDocument &document, int index, const std::string &short_name)
{
	if (short_name.empty()) {
		return "Enter a name.";
	}
	if ((int)short_name.size() > MAX_MESH_NAME) {
		return "A mesh name holds at most 15 characters.";
	}
	for (char c : short_name) {
		if (c < ' ' || c > '~' || c == '.') {
			return "Use plain letters, digits and signs, without a dot.";
		}
	}

	const std::string &current = document.meshes[index].meshName;
	const std::string wanted = current.substr(0, Short_Name_Start(current)) + short_name;
	for (size_t i = 0; i < document.meshes.size(); i++) {
		if ((int)i != index && !document.meshes[i].deleted && Same_Name(document.meshes[i].meshName, wanted)) {
			return "Another mesh already has this name.";
		}
	}
	for (const std::string &entry : document.subObjectNames) {
		bool is_mesh = false;
		for (const MeshMaterialData &mesh : document.meshes) {
			is_mesh = is_mesh || Same_Name(mesh.loadedName, entry);
		}
		if (!is_mesh && Same_Name(entry, wanted)) {
			return "Another object in the model already has this name.";
		}
	}
	return nullptr;
}

inline bool Rename_Mesh(MaterialDocument &document, int index, const std::string &short_name)
{
	if (Rename_Blocker(document, index) != nullptr || New_Name_Problem(document, index, short_name) != nullptr) {
		return false;
	}
	std::string &name = document.meshes[index].meshName;
	const std::string wanted = name.substr(0, Short_Name_Start(name)) + short_name;
	if (name == wanted) {
		return false;
	}
	name = wanted;
	return true;
}

// Two documents with one signature differ only in values the preview can stamp on a loaded model.
inline std::string Structure_Signature(const MaterialDocument &document)
{
	std::string signature;
	for (const MeshMaterialData &mesh : document.meshes) {
		if (mesh.deleted) {
			continue;
		}
		signature += mesh.meshName;
		signature += ':';
		for (const PassData &pass : mesh.passes) {
			signature += (pass.stageTextureIndex[0] >= 0) ? 'T' : '-';
			signature += (pass.stageTextureIndex[1] >= 0) ? 'T' : '-';
			signature += ',';
		}
		signature += ';';
	}
	return signature;
}

// The pass, stage and table layout of one mesh, which the writer rebuilds when it changes.
inline std::string Mesh_Layout(const MeshMaterialData &mesh)
{
	std::string layout = std::to_string(mesh.vertexMaterials.size()) + '/' + std::to_string(mesh.shaders.size())
		+ '/' + std::to_string(mesh.textures.size());
	for (const PassData &pass : mesh.passes) {
		layout += ';' + std::to_string(pass.stageTextureIndex[0]) + ',' + std::to_string(pass.stageTextureIndex[1]);
	}
	return layout;
}

// True when no stage but the given one holds texture coordinates. A negative stage means the whole pass.
inline bool Holds_Only_Texcoords(const MeshMaterialData &mesh, int pass_index, int stage)
{
	bool holds = false;
	for (size_t i = 0; i < mesh.passes.size(); i++) {
		for (int s = 0; s < MAX_PASS_STAGES; s++) {
			if (mesh.passes[i].stageUvSet[s] < 0) {
				continue;
			}
			if ((int)i != pass_index || (stage >= 0 && s != stage)) {
				return false;
			}
			holds = true;
		}
	}
	return holds;
}

inline bool Id_In_Use(const std::vector<int> &ids, int first, int id)
{
	return first == id || std::find(ids.begin(), ids.end(), id) != ids.end();
}

// Drops unused entries at the end of each table. One in the middle stays, since removing it renumbers stored ids.
inline void Trim_Unused_Tables(MeshMaterialData &mesh)
{
	for (;;) {
		bool material_used = mesh.vertexMaterials.empty();
		bool shader_used = mesh.shaders.empty();
		bool texture_used = mesh.textures.empty();
		for (const PassData &pass : mesh.passes) {
			material_used = material_used || Id_In_Use(pass.vertexMaterialIds,
				pass.vertexMaterialIndex, (int)mesh.vertexMaterials.size() - 1);
			shader_used = shader_used || Id_In_Use(pass.shaderIds,
				pass.shaderIndex, (int)mesh.shaders.size() - 1);
			for (int stage = 0; stage < MAX_PASS_STAGES; stage++) {
				texture_used = texture_used || Id_In_Use(pass.stageTextureIds[stage],
					pass.stageTextureIndex[stage], (int)mesh.textures.size() - 1);
			}
		}
		if (material_used && shader_used && texture_used) {
			return;
		}
		if (!material_used) {
			mesh.vertexMaterials.pop_back();
		}
		if (!shader_used) {
			mesh.shaders.pop_back();
		}
		if (!texture_used) {
			mesh.textures.pop_back();
		}
	}
}

inline bool Can_Add_Pass(const MeshMaterialData &mesh)
{
	return !mesh.prelit && !mesh.passes.empty() && (int)mesh.passes.size() < MAX_MESH_PASSES;
}

// The last pass stays while it holds the only texture coordinates, which a save could not bring back.
inline bool Can_Remove_Pass(const MeshMaterialData &mesh)
{
	return !mesh.prelit && mesh.passes.size() > 1
		&& !Holds_Only_Texcoords(mesh, (int)mesh.passes.size() - 1, -1);
}

// The new pass gets a vertex material and a shader of its own, with the exporter's defaults.
inline bool Add_Pass(MeshMaterialData &mesh)
{
	if (!Can_Add_Pass(mesh)) {
		return false;
	}

	VertexMaterialData material;
	const int last_material = mesh.passes.back().vertexMaterialIndex;
	if (last_material >= 0 && last_material < (int)mesh.vertexMaterials.size()) {
		material.name = mesh.vertexMaterials[last_material].name;
	}
	if (material.name.empty()) {
		material.name = "Material";
	}

	PassData pass;
	pass.vertexMaterialIndex = (int)mesh.vertexMaterials.size();
	pass.vertexMaterialIds.push_back(pass.vertexMaterialIndex);
	pass.shaderIndex = (int)mesh.shaders.size();
	pass.shaderIds.push_back(pass.shaderIndex);

	mesh.vertexMaterials.push_back(material);
	mesh.shaders.push_back(ShaderData());
	mesh.passes.push_back(pass);
	mesh.passCount = (int)mesh.passes.size();
	return true;
}

inline bool Remove_Last_Pass(MeshMaterialData &mesh)
{
	if (!Can_Remove_Pass(mesh)) {
		return false;
	}
	mesh.passes.pop_back();
	mesh.passCount = (int)mesh.passes.size();
	Trim_Unused_Tables(mesh);
	return true;
}

// Why the stage cannot be switched, or null. The file stores stages in order, so stage 1 needs stage 0.
inline const char *Stage_Switch_Blocker(const MeshMaterialData &mesh, int pass_index, int stage)
{
	if (mesh.prelit || pass_index < 0 || pass_index >= (int)mesh.passes.size()
			|| stage < 0 || stage >= MAX_PASS_STAGES) {
		return "This stage cannot be changed.";
	}
	const PassData &pass = mesh.passes[pass_index];
	if (pass.stageTextureIndex[stage] >= 0) {
		if (stage == 0 && pass.stageTextureIndex[1] >= 0) {
			return "Stage 1 needs stage 0. Switch stage 1 off first.";
		}
		if (pass.stageTextureIds[stage].size() > 1) {
			return "This stage holds a texture per face, which the editor leaves alone.";
		}
		if (Holds_Only_Texcoords(mesh, pass_index, stage)) {
			return "This stage holds the only texture coordinates of the mesh, and switching it off would lose them.";
		}
		return nullptr;
	}
	if (stage == 1 && pass.stageTextureIndex[0] < 0) {
		return "Stage 1 needs stage 0. Switch stage 0 on first.";
	}
	if (!mesh.hasTexCoords) {
		return "This mesh has no texture coordinates, so it cannot show a texture.";
	}
	return nullptr;
}

inline bool Shader_Shared(const MeshMaterialData &mesh, int pass_index)
{
	const int shader = mesh.passes[pass_index].shaderIndex;
	for (size_t i = 0; i < mesh.passes.size(); i++) {
		if ((int)i != pass_index && Id_In_Use(mesh.passes[i].shaderIds, mesh.passes[i].shaderIndex, shader)) {
			return true;
		}
	}
	return false;
}

// A stage switched on borrows the texture coordinates and the texture name of another stage.
inline bool Set_Stage_Enabled(MeshMaterialData &mesh, int pass_index, int stage, bool enabled)
{
	if (Stage_Switch_Blocker(mesh, pass_index, stage) != nullptr) {
		return false;
	}
	PassData &pass = mesh.passes[pass_index];
	if ((pass.stageTextureIndex[stage] >= 0) == enabled) {
		return false;
	}

	if (enabled) {
		TextureData texture;
		int uv_set = pass.stageUvSet[0];
		const TextureData *donor = (stage == 1 && pass.stageTextureIndex[0] < (int)mesh.textures.size())
			? &mesh.textures[pass.stageTextureIndex[0]] : nullptr;
		for (size_t i = 0; i < mesh.passes.size() && (donor == nullptr || uv_set < 0); i++) {
			for (int s = 0; s < MAX_PASS_STAGES; s++) {
				const int index = mesh.passes[i].stageTextureIndex[s];
				if (donor == nullptr && index >= 0 && index < (int)mesh.textures.size()) {
					donor = &mesh.textures[index];
				}
				if (uv_set < 0) {
					uv_set = mesh.passes[i].stageUvSet[s];
				}
			}
		}
		if (donor != nullptr) {
			texture.name = donor->name;
			texture.resolvedPath = donor->resolvedPath;
			texture.previewWidth = donor->previewWidth;
			texture.previewHeight = donor->previewHeight;
			texture.previewPixels = donor->previewPixels;
		}
		if (texture.name.empty()) {
			texture.name = "texture.tga";
		}

		pass.stageTextureIndex[stage] = (int)mesh.textures.size();
		pass.stageTextureIds[stage].assign(1, pass.stageTextureIndex[stage]);
		pass.stageUvSet[stage] = (uv_set >= 0) ? uv_set : 0;
		mesh.textures.push_back(texture);
	} else {
		pass.stageTextureIndex[stage] = -1;
		pass.stageTextureIds[stage].clear();
		pass.stageUvSet[stage] = -1;
		Trim_Unused_Tables(mesh);
	}

	// W3DSHADER_TEXTURING_ENABLE: the shader ignores the stage 0 texture without it
	const int shader = pass.shaderIndex;
	if (stage == 0 && shader >= 0 && shader < (int)mesh.shaders.size() && !Shader_Shared(mesh, pass_index)) {
		mesh.shaders[shader].texturing = enabled ? 1 : 0;
	}
	return true;
}

} // namespace W3dMaterialViewer
