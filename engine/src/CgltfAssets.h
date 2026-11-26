#pragma once

// cgltf's own file reading, replaced (GltfAsset.cpp): a glTF's buffers are read like all art (kke/CookedFile.h), so
// they are found in an exported game's sealed bundle too.

struct cgltf_options;

namespace kke::detail {

// Sets `options` to read every external file through cooked::readAssetFile.
void readGltfAsAssets(cgltf_options& options);

} // namespace kke::detail
