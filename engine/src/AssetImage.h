#pragma once

// A picture that is part of a game's art, decoded with stb_image: plain as the
// pack ships it, or cooked into an exported game (kke/CookedFile.h, only this
// build can read it). Reading it here also keeps the project's isolation and
// records the file for the export (KKE_ASSET_TRACE). Never stbi_load() an art
// file directly: in an export it is cooked and stays white, and a picture only
// opened that way is left out of the export.

#include "kke/CookedFile.h"

#include <stb_image.h>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// As stbi_load(): the pixels (free them with stbi_image_free), nullptr when the file can't be read.
inline stbi_uc* loadAssetImage(const std::string& path, int* width, int* height, int* channels, int wanted) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes) || bytes.empty()) return nullptr;
    return stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, channels, wanted);
}

} // namespace kke
