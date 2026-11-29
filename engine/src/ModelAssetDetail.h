#pragma once

// Shared by the two model loaders (ModelAsset.cpp for FBX/OBJ through
// ufbx, GltfAsset.cpp for glTF 2.0 through cgltf). Not a public header.

#include "khy/ModelAsset.h"

#include <filesystem>
#include <string>
#include <vector>

namespace khy::detail {

// The folders searched for a model's textures: its own folder, then a
// "Textures" folder (any case, and its sub-folders) next to it or up to 4
// folders up, stopping at the project (game.json) or its assets folder,
// then options.textureSearchPaths.
std::vector<std::filesystem::path> textureSearchDirs(const std::string& modelPath, const ModelLoadOptions& options);

// `fileName` (any slash style; only its last part counts) in one of
// `dirs`, case-insensitively, else the same name as .png/.tga/.jpg/
// .jpeg/.bmp, else (task 202b) an image renamed since: its words all in
// the wanted name or the other way round, the same last word ("mask"),
// three or more shared (PT_Medieval_Weapons_Texture_01_mask finds
// PT_Weapons_Texture_01_mask). Empty when none is found.
std::string findTextureFile(const std::string& fileName, const std::vector<std::filesystem::path>& dirs);

// The file at a path as a model file writes it (any slash style; relative ones
// beside the model), when it is there and inside the model's own folders: its
// project (game.json) or assets folder, up to 5 up, else the folder above its
// own, and options.textureSearchPaths. A path into the project's assets/ that
// isn't there is also looked for under the shared runtime assets/ (where a
// download keeps them). Empty otherwise: a path to another folder on this
// machine is never followed.
std::string writtenTexture(const std::string& modelPath, const std::string& written, const ModelLoadOptions& options);

// The options' texture rules for a material whose own albedo map is
// `ownTexture` ("" = it names none) and resolved to mat.albedoTexture
// ("" = not found): textureOverride, assetTexture, textureForMaterial,
// fallbackTexture.
void applyTextureOptions(ModelMaterial& mat, bool namesTexture, const ModelLoadOptions& options);

// Bounds (rest pose for skinned meshes) and options.clipsInPlace.
void finishModel(ModelData& model, const ModelLoadOptions& options);

// glTF 2.0 (.gltf with its .bin and images, or one .glb). GltfAsset.cpp.
ModelData loadGltfModel(const std::string& path, const ModelLoadOptions& options);

} // namespace khy::detail
