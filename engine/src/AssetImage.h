#pragma once

// A picture that is part of a game's art, decoded with stb_image: plain as the
// pack ships it, or cooked into an exported game (khy/CookedFile.h, only this
// build can read it). Reading it here also keeps the project's isolation and
// records the file for the export (KHY_ASSET_TRACE). Never stbi_load() an art
// file directly: in an export it is cooked and stays white, and a picture only
// opened that way is left out of the export.

#include "khy/CookedFile.h"

#include <stb_image.h>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// As stbi_load(): the pixels (free them with stbi_image_free), nullptr when the file can't be read.
inline stbi_uc* loadAssetImage(const std::string& path, int* width, int* height, int* channels, int wanted) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes) || bytes.empty()) return nullptr;
    return stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, channels, wanted);
}

// As stbi_loadf(): floating-point pixels (a sky), nullptr when the file can't be read.
inline float* loadAssetImageHdr(const std::string& path, int* width, int* height, int* channels, int wanted) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes) || bytes.empty()) return nullptr;
    return stbi_loadf_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, channels, wanted);
}

// As stbi_load_16(): 16 bits a channel (a heightmap), nullptr when the file can't be read.
inline stbi_us* loadAssetImage16(const std::string& path, int* width, int* height, int* channels, int wanted) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes) || bytes.empty()) return nullptr;
    return stbi_load_16_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, channels, wanted);
}

// As stbi_info(): a picture's size, without decoding it.
inline bool assetImageInfo(const std::string& path, int* width, int* height, int* channels) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(path, bytes) || bytes.empty()) return false;
    return stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, channels) != 0;
}

} // namespace khy
