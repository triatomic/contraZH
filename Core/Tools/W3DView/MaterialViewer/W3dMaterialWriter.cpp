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

#include "../StdAfx.h"
#include "W3dMaterialWriter.h"

#include "W3dChunkTree.h"
#include "W3dMaterialParser.h"
#include "W3dMaterialStructure.h"

#include "WW3D2/w3d_file.h"

#include <cstdio>
#include <cstring>

namespace W3dMaterialViewer
{

// File > Backup File Before Change. Default on (a one-time <file>.bak is made
// before the first save overwrites the original).
static bool g_BackupBeforeSave = true;

void Set_Backup_Before_Save(bool enabled) { g_BackupBeforeSave = enabled; }
bool Get_Backup_Before_Save() { return g_BackupBeforeSave; }

namespace
{

// Reads the payload into the struct, lets `apply` edit it, writes it back.
// Skips (returns false) when the payload is shorter than the struct; extra
// payload bytes beyond the struct are preserved.
template<typename T, typename ApplyFn>
bool Patch_Struct(ChunkNode &node, ApplyFn apply)
{
	if (node.data.size() < sizeof(T) || !node.children.empty()) {
		return false;
	}
	T value;
	memcpy(&value, node.data.data(), sizeof(T));
	apply(value);
	memcpy(node.data.data(), &value, sizeof(T));
	return true;
}

void Set_String_Payload(ChunkNode &node, const std::string &text)
{
	node.children.clear();
	node.data.assign(text.begin(), text.end());
	node.data.push_back('\0');
}

ChunkNode Make_Data_Chunk(uint32_t id, const void *data, size_t size)
{
	ChunkNode node;
	node.id = id;
	if (size > 0) {
		node.data.assign((const uint8_t *)data, (const uint8_t *)data + size);
	}
	return node;
}

ChunkNode Make_Wrapper_Chunk(uint32_t id)
{
	ChunkNode node;
	node.id = id;
	node.hasSubChunks = true;
	return node;
}

ChunkNode Make_Id_Chunk(uint32_t id, int value)
{
	const uint32_t stored = (uint32_t)value;
	return Make_Data_Chunk(id, &stored, sizeof(stored));
}

ChunkNode Make_String_Chunk(uint32_t id, const std::string &text)
{
	return Make_Data_Chunk(id, text.c_str(), text.size() + 1);
}

std::vector<size_t> Find_Children(const ChunkNode &parent, uint32_t id)
{
	std::vector<size_t> found;
	for (size_t i = 0; i < parent.children.size(); i++) {
		if (parent.children[i].id == id) {
			found.push_back(i);
		}
	}
	return found;
}

void Apply_Texture_Info(W3dTextureInfoStruct &info, const TextureData &texture)
{
	info.Attributes = texture.attributes;
	info.AnimType = texture.animType;
	info.FrameCount = texture.frameCount;
	info.FrameRate = texture.frameRate;
}

void Apply_Vertex_Material(ChunkNode &node, const VertexMaterialData &material)
{
	ChunkNode *info = FindChild(node, W3D_CHUNK_VERTEX_MATERIAL_INFO);
	if (info != nullptr) {
		Patch_Struct<W3dVertexMaterialStruct>(*info, [&](W3dVertexMaterialStruct &value) {
			value.Attributes = material.attributes;
			value.Ambient.Set(material.ambient[0], material.ambient[1], material.ambient[2]);
			value.Diffuse.Set(material.diffuse[0], material.diffuse[1], material.diffuse[2]);
			value.Specular.Set(material.specular[0], material.specular[1], material.specular[2]);
			value.Emissive.Set(material.emissive[0], material.emissive[1], material.emissive[2]);
			value.Shininess = material.shininess;
			value.Opacity = material.opacity;
			value.Translucency = material.translucency;
		});
	}

	// Mapper args: replace in place when the chunk exists; append the chunk
	// when args were added to a material that had none.
	const struct { uint32_t id; const std::string *text; } args[] = {
		{ W3D_CHUNK_VERTEX_MAPPER_ARGS0, &material.mapperArgs0 },
		{ W3D_CHUNK_VERTEX_MAPPER_ARGS1, &material.mapperArgs1 },
	};
	for (const auto &arg : args) {
		ChunkNode *chunk = FindChild(node, arg.id);
		if (chunk != nullptr) {
			Set_String_Payload(*chunk, *arg.text);
		} else if (!arg.text->empty()) {
			ChunkNode added;
			added.id = arg.id;
			node.children.push_back(added);
			Set_String_Payload(node.children.back(), *arg.text);
		}
	}
}

void Apply_Texture(ChunkNode &node, const TextureData &texture)
{
	ChunkNode *name = FindChild(node, W3D_CHUNK_TEXTURE_NAME);
	if (name != nullptr && !texture.name.empty()) {
		Set_String_Payload(*name, texture.name);
	}

	ChunkNode *info = FindChild(node, W3D_CHUNK_TEXTURE_INFO);
	if (info != nullptr && !texture.hasInfo && info->data.size() >= sizeof(W3dTextureInfoStruct)) {
		// Only a slot that was given to a new texture gets here
		node.children.erase(node.children.begin() + (info - &node.children[0]));
	} else if (info != nullptr) {
		Patch_Struct<W3dTextureInfoStruct>(*info, [&](W3dTextureInfoStruct &value) {
			Apply_Texture_Info(value, texture);
		});
	} else if (texture.hasInfo) {
		// The chunk is optional; the editor materializes it when texture
		// settings are first changed.
		W3dTextureInfoStruct value;
		memset(&value, 0, sizeof(value));
		Apply_Texture_Info(value, texture);
		ChunkNode added;
		added.id = W3D_CHUNK_TEXTURE_INFO;
		added.data.resize(sizeof(value));
		memcpy(added.data.data(), &value, sizeof(value));
		node.children.push_back(std::move(added));
	}
}

// Applies indexed sub-chunks of `parent` (e.g. VERTEX_MATERIAL entries inside
// VERTEX_MATERIALS) against the matching document vector.
template<typename T, typename ApplyFn>
void Apply_Wrapped_List(ChunkNode &parent, uint32_t entry_id, const std::vector<T> &entries, ApplyFn apply)
{
	size_t index = 0;
	for (ChunkNode &child : parent.children) {
		if (child.id == entry_id && index < entries.size()) {
			apply(child, entries[index]);
			index++;
		}
	}
}

// The name check guards against writing into the wrong mesh when the orders differ.
bool Check_Mesh_Name(ChunkNode &mesh_node, const MeshMaterialData &mesh, std::string &errorMessage)
{
	ChunkNode *header = FindChild(mesh_node, W3D_CHUNK_MESH_HEADER3);
	if (header == nullptr || header->data.size() < sizeof(W3dMeshHeader3Struct)) {
		errorMessage = "Mesh '" + mesh.meshName + "' has no readable header.";
		return false;
	}

	W3dMeshHeader3Struct value;
	memcpy(&value, header->data.data(), sizeof(value));
	value.MeshName[W3D_NAME_LEN - 1] = '\0';
	value.ContainerName[W3D_NAME_LEN - 1] = '\0';
	std::string name = value.ContainerName;
	if (!name.empty()) {
		name += ".";
	}
	name += value.MeshName;
	if (!Same_Name(name, mesh.loadedName)) {
		errorMessage = "Mesh order mismatch: expected '" + mesh.loadedName + "', found '" + name + "'.";
		return false;
	}
	return true;
}

//////////////////////////////////////////////////////////////////////////////
//	Structure: passes, texture stages and the tables they index
//////////////////////////////////////////////////////////////////////////////

// Finds a table chunk, or adds it ahead of the passes that index it.
ChunkNode *Ensure_Table(ChunkNode &mesh_node, uint32_t id, bool wrapper)
{
	ChunkNode *table = FindChild(mesh_node, id);
	if (table != nullptr) {
		return table;
	}
	const std::vector<size_t> passes = Find_Children(mesh_node, W3D_CHUNK_MATERIAL_PASS);
	if (passes.empty()) {
		return nullptr;
	}
	mesh_node.children.insert(mesh_node.children.begin() + passes.front(),
		wrapper ? Make_Wrapper_Chunk(id) : Make_Data_Chunk(id, nullptr, 0));
	return &mesh_node.children[passes.front()];
}

// Gives `table` exactly `count` entries, cutting from the end or adding there.
template<typename MakeFn>
void Resize_Entries(ChunkNode &table, uint32_t entry_id, size_t count, MakeFn make)
{
	std::vector<size_t> entries = Find_Children(table, entry_id);
	while (entries.size() > count) {
		table.children.erase(table.children.begin() + entries.back());
		entries.pop_back();
	}
	while (entries.size() < count) {
		table.children.push_back(make(entries.size()));
		entries.push_back(table.children.size() - 1);
	}
}

// Texture coordinates for a new stage: the pass's own when it has some, else the first in the mesh.
const ChunkNode *Find_Texcoords(const ChunkNode &mesh_node, size_t preferred_pass)
{
	std::vector<size_t> passes = Find_Children(mesh_node, W3D_CHUNK_MATERIAL_PASS);
	passes.insert(passes.begin(), preferred_pass);
	for (size_t pass : passes) {
		for (const ChunkNode &stage : mesh_node.children[pass].children) {
			if (stage.id != W3D_CHUNK_TEXTURE_STAGE) {
				continue;
			}
			for (const ChunkNode &chunk : stage.children) {
				if (chunk.id == W3D_CHUNK_STAGE_TEXCOORDS && !chunk.data.empty()) {
					return &chunk;
				}
			}
		}
	}
	return nullptr;
}

bool Sync_Mesh_Structure(ChunkNode &mesh_node, const MeshMaterialData &mesh, std::string &errorMessage)
{
	const std::string where = "Mesh '" + mesh.meshName + "'";

	ChunkNode *info = FindChild(mesh_node, W3D_CHUNK_MATERIAL_INFO);
	if (info == nullptr || info->data.size() < sizeof(W3dMaterialInfoStruct)
			|| Find_Children(mesh_node, W3D_CHUNK_MATERIAL_PASS).empty()) {
		errorMessage = where + " has no material passes to build on.";
		return false;
	}

	ChunkNode *shaders = Ensure_Table(mesh_node, W3D_CHUNK_SHADERS, false);
	if (!shaders->children.empty()) {
		errorMessage = where + " has a shader table this editor cannot rebuild.";
		return false;
	}
	const size_t old_shaders = shaders->data.size() / sizeof(W3dShaderStruct);
	shaders->data.resize(mesh.shaders.size() * sizeof(W3dShaderStruct));
	for (size_t i = old_shaders; i < mesh.shaders.size(); i++) {
		W3dShaderStruct value;
		memset(&value, 0, sizeof(value));
		W3d_Shader_Reset(&value);
		memcpy(shaders->data.data() + i * sizeof(value), &value, sizeof(value));
	}

	ChunkNode *materials = Ensure_Table(mesh_node, W3D_CHUNK_VERTEX_MATERIALS, true);
	if (!materials->data.empty()) {
		errorMessage = where + " has a vertex material table this editor cannot rebuild.";
		return false;
	}
	Resize_Entries(*materials, W3D_CHUNK_VERTEX_MATERIAL, mesh.vertexMaterials.size(), [&](size_t index) {
		W3dVertexMaterialStruct value;
		memset(&value, 0, sizeof(value));
		ChunkNode node = Make_Wrapper_Chunk(W3D_CHUNK_VERTEX_MATERIAL);
		node.children.push_back(Make_String_Chunk(W3D_CHUNK_VERTEX_MATERIAL_NAME, mesh.vertexMaterials[index].name));
		node.children.push_back(Make_Data_Chunk(W3D_CHUNK_VERTEX_MATERIAL_INFO, &value, sizeof(value)));
		return node;
	});

	if (mesh.textures.empty()) {
		// The exporter leaves the table out when a mesh has no textures
		const std::vector<size_t> tables = Find_Children(mesh_node, W3D_CHUNK_TEXTURES);
		if (!tables.empty()) {
			mesh_node.children.erase(mesh_node.children.begin() + tables.front());
		}
	} else {
		ChunkNode *textures = Ensure_Table(mesh_node, W3D_CHUNK_TEXTURES, true);
		if (!textures->data.empty()) {
			errorMessage = where + " has a texture table this editor cannot rebuild.";
			return false;
		}
		Resize_Entries(*textures, W3D_CHUNK_TEXTURE, mesh.textures.size(), [&](size_t index) {
			ChunkNode node = Make_Wrapper_Chunk(W3D_CHUNK_TEXTURE);
			node.children.push_back(Make_String_Chunk(W3D_CHUNK_TEXTURE_NAME, mesh.textures[index].name));
			return node;
		});
	}

	std::vector<size_t> passes = Find_Children(mesh_node, W3D_CHUNK_MATERIAL_PASS);
	while (passes.size() > mesh.passes.size()) {
		mesh_node.children.erase(mesh_node.children.begin() + passes.back());
		passes.pop_back();
	}
	while (passes.size() < mesh.passes.size()) {
		const PassData &pass = mesh.passes[passes.size()];
		ChunkNode node = Make_Wrapper_Chunk(W3D_CHUNK_MATERIAL_PASS);
		node.children.push_back(Make_Id_Chunk(W3D_CHUNK_VERTEX_MATERIAL_IDS, pass.vertexMaterialIndex));
		node.children.push_back(Make_Id_Chunk(W3D_CHUNK_SHADER_IDS, pass.shaderIndex));
		const size_t position = passes.back() + 1;
		mesh_node.children.insert(mesh_node.children.begin() + position, node);
		passes.push_back(position);
	}

	for (size_t i = 0; i < passes.size(); i++) {
		const PassData &pass = mesh.passes[i];
		if (!mesh_node.children[passes[i]].data.empty()
				|| (pass.stageTextureIndex[0] < 0 && pass.stageTextureIndex[1] >= 0)) {
			errorMessage = where + " has a pass this editor cannot rebuild.";
			return false;
		}
		size_t wanted = 0;
		while (wanted < MAX_PASS_STAGES && pass.stageTextureIndex[wanted] >= 0) {
			wanted++;
		}

		std::vector<size_t> stages = Find_Children(mesh_node.children[passes[i]], W3D_CHUNK_TEXTURE_STAGE);
		while (stages.size() < wanted) {
			const ChunkNode *texcoords = Find_Texcoords(mesh_node, passes[i]);
			if (texcoords == nullptr) {
				errorMessage = where + " has no texture coordinates for a new texture stage.";
				return false;
			}
			ChunkNode node = Make_Wrapper_Chunk(W3D_CHUNK_TEXTURE_STAGE);
			node.children.push_back(Make_Id_Chunk(W3D_CHUNK_TEXTURE_IDS, pass.stageTextureIndex[stages.size()]));
			node.children.push_back(*texcoords);
			ChunkNode &pass_node = mesh_node.children[passes[i]];
			pass_node.children.push_back(node);
			stages.push_back(pass_node.children.size() - 1);
		}
	}

	// Stages go only after every new one has borrowed its texture coordinates
	for (size_t i = 0; i < passes.size(); i++) {
		const PassData &pass = mesh.passes[i];
		size_t wanted = 0;
		while (wanted < MAX_PASS_STAGES && pass.stageTextureIndex[wanted] >= 0) {
			wanted++;
		}

		std::vector<size_t> stages = Find_Children(mesh_node.children[passes[i]], W3D_CHUNK_TEXTURE_STAGE);
		while (stages.size() > wanted) {
			ChunkNode &pass_node = mesh_node.children[passes[i]];
			pass_node.children.erase(pass_node.children.begin() + stages.back());
			stages.pop_back();
		}

		// A stage that stays keeps its chunk, so point a lone texture id at the table slot it has now
		for (size_t stage = 0; stage < wanted; stage++) {
			ChunkNode &stage_node = mesh_node.children[passes[i]].children[stages[stage]];
			ChunkNode *ids = FindChild(stage_node, W3D_CHUNK_TEXTURE_IDS);
			if (ids != nullptr && ids->data.size() == sizeof(uint32_t)) {
				*ids = Make_Id_Chunk(W3D_CHUNK_TEXTURE_IDS, pass.stageTextureIndex[stage]);
			}
		}
	}

	info = FindChild(mesh_node, W3D_CHUNK_MATERIAL_INFO);
	Patch_Struct<W3dMaterialInfoStruct>(*info, [&](W3dMaterialInfoStruct &value) {
		value.PassCount = (uint32)mesh.passes.size();
		value.VertexMaterialCount = (uint32)mesh.vertexMaterials.size();
		value.ShaderCount = (uint32)mesh.shaders.size();
		value.TextureCount = (uint32)mesh.textures.size();
	});
	return true;
}

bool Apply_Mesh(ChunkNode &mesh_node, const MeshMaterialData &mesh, std::string &errorMessage)
{
	if (!Check_Mesh_Name(mesh_node, mesh, errorMessage)) {
		return false;
	}
	if (mesh.meshName != mesh.loadedName) {
		Patch_Struct<W3dMeshHeader3Struct>(*FindChild(mesh_node, W3D_CHUNK_MESH_HEADER3), [&](W3dMeshHeader3Struct &value) {
			const size_t start = (value.ContainerName[0] != '\0') ? Short_Name_Start(mesh.meshName) : 0;
			memset(value.MeshName, 0, sizeof(value.MeshName));
			strncpy(value.MeshName, mesh.meshName.c_str() + start, sizeof(value.MeshName) - 1);
		});
	}

	// Prelit meshes keep several material variants in wrapper chunks; editing
	// only one variant would desync them, so they are read-only in v1.
	if (mesh.prelit) {
		return true;
	}

	if (Mesh_Layout(mesh) != mesh.loadedLayout && !Sync_Mesh_Structure(mesh_node, mesh, errorMessage)) {
		return false;
	}

	ChunkNode *header = FindChild(mesh_node, W3D_CHUNK_MESH_HEADER3);
	Patch_Struct<W3dMeshHeader3Struct>(*header, [&](W3dMeshHeader3Struct &value) {
		value.SortLevel = mesh.sortLevel;
	});

	// Surface type is stored per triangle; the editor exposes one value for
	// the whole mesh (matching the Max exporter), so stamp every triangle.
	ChunkNode *triangles = FindChild(mesh_node, W3D_CHUNK_TRIANGLES);
	if (triangles != nullptr && triangles->children.empty()) {
		size_t count = triangles->data.size() / sizeof(W3dTriStruct);
		for (size_t i = 0; i < count; i++) {
			W3dTriStruct tri;
			memcpy(&tri, triangles->data.data() + i * sizeof(tri), sizeof(tri));
			tri.Attributes = mesh.surfaceType;
			memcpy(triangles->data.data() + i * sizeof(tri), &tri, sizeof(tri));
		}
	}

	ChunkNode *shaders = FindChild(mesh_node, W3D_CHUNK_SHADERS);
	if (shaders != nullptr && shaders->children.empty()) {
		size_t count = shaders->data.size() / sizeof(W3dShaderStruct);
		for (size_t i = 0; i < count && i < mesh.shaders.size(); i++) {
			const ShaderData &shader = mesh.shaders[i];
			W3dShaderStruct value;
			memcpy(&value, shaders->data.data() + i * sizeof(value), sizeof(value));
			// Obsolete members (ColorMask, FogFunc, ShaderPreset, pad) are
			// deliberately left as found.
			value.DepthCompare = shader.depthCompare;
			value.DepthMask = shader.depthMask;
			value.DestBlend = shader.destBlend;
			value.PriGradient = shader.priGradient;
			value.SecGradient = shader.secGradient;
			value.SrcBlend = shader.srcBlend;
			value.Texturing = shader.texturing;
			value.DetailColorFunc = shader.detailColorFunc;
			value.DetailAlphaFunc = shader.detailAlphaFunc;
			value.AlphaTest = shader.alphaTest;
			value.PostDetailColorFunc = shader.postDetailColorFunc;
			value.PostDetailAlphaFunc = shader.postDetailAlphaFunc;
			memcpy(shaders->data.data() + i * sizeof(value), &value, sizeof(value));
		}
	}

	ChunkNode *materials = FindChild(mesh_node, W3D_CHUNK_VERTEX_MATERIALS);
	if (materials != nullptr) {
		Apply_Wrapped_List(*materials, W3D_CHUNK_VERTEX_MATERIAL, mesh.vertexMaterials,
			[](ChunkNode &child, const VertexMaterialData &material) {
				Apply_Vertex_Material(child, material);
			});
	}

	ChunkNode *textures = FindChild(mesh_node, W3D_CHUNK_TEXTURES);
	if (textures != nullptr) {
		Apply_Wrapped_List(*textures, W3D_CHUNK_TEXTURE, mesh.textures,
			[](ChunkNode &child, const TextureData &texture) {
				Apply_Texture(child, texture);
			});
	}

	return true;
}

// Drops the deleted meshes from every HLod and gives the renamed ones their new name there.
bool Update_Mesh_References(std::vector<ChunkNode> &roots, const MaterialDocument &document, std::string &errorMessage)
{
	bool changed = false;
	for (const MeshMaterialData &mesh : document.meshes) {
		changed = changed || mesh.deleted || mesh.meshName != mesh.loadedName;
	}
	if (!changed) {
		return true;
	}

	for (ChunkNode &root : roots) {
		if (root.id == W3D_CHUNK_HMODEL || root.id == W3D_CHUNK_COLLECTION
				|| (root.id == W3D_CHUNK_HLOD && root.children.empty())) {
			errorMessage = "The file lists its meshes in a form this editor cannot rewrite, so no mesh in it can be deleted or renamed.";
			return false;
		}
		if (root.id != W3D_CHUNK_HLOD) {
			continue;
		}

		for (ChunkNode &array : root.children) {
			if (array.id != W3D_CHUNK_HLOD_LOD_ARRAY && array.id != W3D_CHUNK_HLOD_AGGREGATE_ARRAY
					&& array.id != W3D_CHUNK_HLOD_PROXY_ARRAY) {
				continue;
			}

			uint32 removed = 0;
			for (size_t i = 0; i < array.children.size(); ) {
				ChunkNode &entry = array.children[i];
				bool matches = false;
				if (entry.id == W3D_CHUNK_HLOD_SUB_OBJECT && entry.data.size() >= sizeof(W3dHLodSubObjectStruct)) {
					W3dHLodSubObjectStruct value;
					memcpy(&value, entry.data.data(), sizeof(value));
					value.Name[sizeof(value.Name) - 1] = '\0';
					for (const MeshMaterialData &mesh : document.meshes) {
						if (!Same_Name(mesh.loadedName, value.Name)) {
							continue;
						}
						matches = mesh.deleted;
						if (!mesh.deleted && mesh.meshName != mesh.loadedName) {
							memset(value.Name, 0, sizeof(value.Name));
							strncpy(value.Name, mesh.meshName.c_str(), sizeof(value.Name) - 1);
							memcpy(entry.data.data(), &value, sizeof(value));
						}
						break;
					}
				}
				if (matches) {
					array.children.erase(array.children.begin() + i);
					removed++;
				} else {
					i++;
				}
			}

			ChunkNode *header = FindChild(array, W3D_CHUNK_HLOD_SUB_OBJECT_ARRAY_HEADER);
			if (removed > 0 && header != nullptr) {
				Patch_Struct<W3dHLodArrayHeaderStruct>(*header, [&](W3dHLodArrayHeaderStruct &value) {
					value.ModelCount = (value.ModelCount > removed) ? value.ModelCount - removed : 0;
				});
			}
		}
	}
	return true;
}

// `on_disk` is the file as it parses now. A layout the document did not load means another program rewrote the file.
bool Apply_Document(std::vector<ChunkNode> &roots, const MaterialDocument &document,
	const MaterialDocument &on_disk, std::string &errorMessage)
{
	bool stale = on_disk.meshes.size() != document.meshes.size();
	for (size_t i = 0; !stale && i < document.meshes.size(); i++) {
		stale = on_disk.meshes[i].loadedLayout != document.meshes[i].loadedLayout
			|| !Same_Name(on_disk.meshes[i].loadedName, document.meshes[i].loadedName);
	}
	if (stale) {
		errorMessage = "The file changed on disk after it was loaded. Revert to load it again.";
		return false;
	}
	if (Live_Mesh_Count(document) == 0) {
		errorMessage = "A model needs at least one mesh.";
		return false;
	}

	size_t mesh_index = 0;
	for (size_t i = 0; i < roots.size(); ) {
		if (roots[i].id != W3D_CHUNK_MESH) {
			i++;
			continue;
		}
		if (mesh_index >= document.meshes.size()) {
			errorMessage = "The file contains more meshes than the loaded document.";
			return false;
		}

		const MeshMaterialData &mesh = document.meshes[mesh_index];
		if (mesh.deleted) {
			if (!Check_Mesh_Name(roots[i], mesh, errorMessage)) {
				return false;
			}
			roots.erase(roots.begin() + i);
		} else {
			if (!Apply_Mesh(roots[i], mesh, errorMessage)) {
				return false;
			}
			i++;
		}
		mesh_index++;
	}

	if (mesh_index != document.meshes.size()) {
		errorMessage = "The file contains fewer meshes than the loaded document.";
		return false;
	}

	return Update_Mesh_References(roots, document, errorMessage);
}

//////////////////////////////////////////////////////////////////////////////
//	Post-write validation: the saved bytes must parse back to the document
//////////////////////////////////////////////////////////////////////////////

bool Materials_Match(const VertexMaterialData &a, const VertexMaterialData &b)
{
	return a.attributes == b.attributes
		&& memcmp(a.ambient, b.ambient, sizeof(a.ambient)) == 0
		&& memcmp(a.diffuse, b.diffuse, sizeof(a.diffuse)) == 0
		&& memcmp(a.specular, b.specular, sizeof(a.specular)) == 0
		&& memcmp(a.emissive, b.emissive, sizeof(a.emissive)) == 0
		&& a.shininess == b.shininess
		&& a.opacity == b.opacity
		&& a.translucency == b.translucency
		&& a.mapperArgs0 == b.mapperArgs0
		&& a.mapperArgs1 == b.mapperArgs1;
}

bool Shaders_Match(const ShaderData &a, const ShaderData &b)
{
	return a.depthCompare == b.depthCompare
		&& a.depthMask == b.depthMask
		&& a.destBlend == b.destBlend
		&& a.priGradient == b.priGradient
		&& a.secGradient == b.secGradient
		&& a.srcBlend == b.srcBlend
		&& a.texturing == b.texturing
		&& a.detailColorFunc == b.detailColorFunc
		&& a.detailAlphaFunc == b.detailAlphaFunc
		&& a.alphaTest == b.alphaTest
		&& a.postDetailColorFunc == b.postDetailColorFunc
		&& a.postDetailAlphaFunc == b.postDetailAlphaFunc;
}

bool Textures_Match(const TextureData &a, const TextureData &b)
{
	if (a.name != b.name || a.hasInfo != b.hasInfo) {
		return false;
	}
	if (a.hasInfo &&
			(a.attributes != b.attributes || a.animType != b.animType ||
			 a.frameCount != b.frameCount || a.frameRate != b.frameRate)) {
		return false;
	}
	return true;
}

bool Documents_Match(const MaterialDocument &edited, const MaterialDocument &reparsed, std::string *mismatch = nullptr)
{
	auto note = [&](const std::string &why) { if (mismatch != nullptr) *mismatch = why; };

	if ((size_t)Live_Mesh_Count(edited) != reparsed.meshes.size()) {
		note("mesh count " + std::to_string(Live_Mesh_Count(edited)) + " vs reparsed "
			+ std::to_string(reparsed.meshes.size()));
		return false;
	}

	size_t m = 0;
	for (const MeshMaterialData &a : edited.meshes) {
		if (a.deleted) {
			continue;
		}
		const MeshMaterialData &b = reparsed.meshes[m];
		m++;

		if (a.prelit) {
			// Untouched by the writer; nothing to verify.
			continue;
		}

		if (_stricmp(a.meshName.c_str(), b.meshName.c_str()) != 0) {
			note("mesh[" + std::to_string(m) + "] name '" + a.meshName + "' vs '" + b.meshName + "'");
			return false;
		}
		if (a.surfaceType != b.surfaceType || a.sortLevel != b.sortLevel
				|| a.vertexMaterials.size() != b.vertexMaterials.size()
				|| a.shaders.size() != b.shaders.size()
				|| a.textures.size() != b.textures.size()) {
			char buf[256];
			_snprintf(buf, sizeof(buf), "mesh '%s': surf %u/%u sort %d/%d vmat %zu/%zu shader %zu/%zu tex %zu/%zu",
				a.meshName.c_str(), a.surfaceType, b.surfaceType, a.sortLevel, b.sortLevel,
				a.vertexMaterials.size(), b.vertexMaterials.size(), a.shaders.size(), b.shaders.size(),
				a.textures.size(), b.textures.size());
			note(buf);
			return false;
		}
		if (a.passes.size() != b.passes.size()) {
			note("mesh '" + a.meshName + "' pass count differs");
			return false;
		}
		for (size_t i = 0; i < a.passes.size(); i++) {
			if (a.passes[i].vertexMaterialIndex != b.passes[i].vertexMaterialIndex
					|| a.passes[i].shaderIndex != b.passes[i].shaderIndex
					|| a.passes[i].stageTextureIndex[0] != b.passes[i].stageTextureIndex[0]
					|| a.passes[i].stageTextureIndex[1] != b.passes[i].stageTextureIndex[1]) {
				note("mesh '" + a.meshName + "' pass " + std::to_string(i) + " differs");
				return false;
			}
		}
		for (size_t i = 0; i < a.vertexMaterials.size(); i++) {
			if (!Materials_Match(a.vertexMaterials[i], b.vertexMaterials[i])) {
				note("mesh '" + a.meshName + "' vertex material " + std::to_string(i) + " differs");
				return false;
			}
		}
		for (size_t i = 0; i < a.shaders.size(); i++) {
			if (!Shaders_Match(a.shaders[i], b.shaders[i])) {
				note("mesh '" + a.meshName + "' shader " + std::to_string(i) + " differs");
				return false;
			}
		}
		for (size_t i = 0; i < a.textures.size(); i++) {
			if (!Textures_Match(a.textures[i], b.textures[i])) {
				note("mesh '" + a.meshName + "' texture " + std::to_string(i)
					+ " differs (edited '" + a.textures[i].name + "' hasInfo " + (a.textures[i].hasInfo ? "1" : "0")
					+ " vs reparsed '" + b.textures[i].name + "' hasInfo " + (b.textures[i].hasInfo ? "1" : "0") + ")");
				return false;
			}
		}
	}

	return true;
}

bool Write_File_Bytes(const char *path, const std::vector<uint8_t> &bytes)
{
	FILE *file = fopen(path, "wb");
	if (file == nullptr) {
		return false;
	}
	bool ok = (fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size());
	if (fclose(file) != 0) {
		ok = false;
	}
	return ok;
}

} // namespace

bool BuildEditedFile(const MaterialDocument &document, std::vector<uint8_t> &edited, std::string &errorMessage)
{
	const std::string &path = document.resolvedDiskPath;
	if (path.empty()) {
		errorMessage = "The file's on-disk location is unknown; it cannot be saved.";
		return false;
	}

	// Integrity gate: refuse to touch a file we cannot reproduce exactly.
	std::vector<uint8_t> original;
	if (!ReadFileBytes(path.c_str(), original) || original.empty()) {
		errorMessage = "The file could not be read.";
		return false;
	}
	std::vector<ChunkNode> roots;
	if (!LoadChunkTree(original, roots)) {
		errorMessage = "The file's chunk structure is malformed.";
		return false;
	}
	{
		std::vector<uint8_t> rewritten;
		WriteChunkTree(roots, rewritten);
		if (rewritten.size() != original.size() ||
				memcmp(rewritten.data(), original.data(), original.size()) != 0) {
			errorMessage = "The file uses a chunk layout this editor cannot reproduce exactly; saving is disabled to avoid corrupting it.";
			return false;
		}
	}

	MaterialDocument on_disk;
	if (!ParseMaterialDocument(path.c_str(), on_disk)) {
		errorMessage = "The file could not be read.";
		return false;
	}
	if (!Apply_Document(roots, document, on_disk, errorMessage)) {
		return false;
	}

	WriteChunkTree(roots, edited);
	return true;
}

bool SaveMaterialDocument(const MaterialDocument &document, std::string &errorMessage)
{
	const std::string &path = document.resolvedDiskPath;
	std::vector<uint8_t> edited;
	if (!BuildEditedFile(document, edited, errorMessage)) {
		return false;
	}

	// Stage to a temp file next to the original, then verify the temp parses
	// back to exactly the edited document before the original is replaced.
	std::string tmp_path = path + ".tmp";
	if (!Write_File_Bytes(tmp_path.c_str(), edited)) {
		remove(tmp_path.c_str());
		errorMessage = "The temporary file could not be written (is the folder writable?).";
		return false;
	}

	{
		MaterialDocument reparsed;
		std::string mismatch;
		if (!ParseMaterialDocument(tmp_path.c_str(), reparsed)
				|| !Documents_Match(document, reparsed, &mismatch)) {
			remove(tmp_path.c_str());
			errorMessage = "Validation failed: the written file did not parse back to the edited values";
			if (!mismatch.empty()) {
				errorMessage += " [" + mismatch + "]";
			}
			errorMessage += ". The original file was not modified.";
			return false;
		}
	}

	// One-time pristine backup; later saves keep the original .bak. Skipped when
	// File > Backup File Before Change is turned off.
	if (g_BackupBeforeSave) {
		std::string bak_path = path + ".bak";
		if (::GetFileAttributesA(bak_path.c_str()) == INVALID_FILE_ATTRIBUTES) {
			::CopyFileA(path.c_str(), bak_path.c_str(), TRUE);
		}
	}

	if (!::ReplaceFileA(path.c_str(), tmp_path.c_str(), nullptr, 0, nullptr, nullptr)) {
		if (!::MoveFileExA(tmp_path.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
			remove(tmp_path.c_str());
			errorMessage = "The edited file could not replace the original (is it read-only or in use?).";
			return false;
		}
	}

	return true;
}

} // namespace W3dMaterialViewer
