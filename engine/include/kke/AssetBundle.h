#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace kke::bundle {

// The sealed bundle (docs/COOKED_ART.md "One sealed bundle"): an exported
// game's art, animations and sounds in one file, kName, at the top of its
// runtime/ folder. Every entry is a cooked file (kke/CookedFile.h). Each file
// it holds stays behind as an empty file with the same name, so everything
// that finds art by name works unchanged; kke::cooked::readAssetFile() reads
// the contents from the bundle. A deterrent against lifting the art out with
// ordinary tools, not copy protection.

inline constexpr const char* kName = "assets.kkpack";

// True when a bundle keeps files of this kind: pictures, models, animations
// and sounds (and a pack's MaterialList_*.txt). A .bin counts when a .gltf
// lies beside it (its meshes).
bool takes(const std::filesystem::path& file);

// True when the file is held by a bundle in one of the folders above it.
bool contains(const std::string& path);

// The entry's bytes as stored: a cooked file. False (with `error`) when no
// bundle holds the file, or the bundle can't be read.
[[nodiscard]] bool read(const std::string& path, std::vector<uint8_t>& cooked, std::string* error = nullptr);

// What pack() put in a bundle, or verify() found there.
struct Packed {
    size_t files = 0;   // files now in the bundle
    uint64_t bytes = 0; // their size in it
};

// Packs every file takes() accepts under `root` into root/kName, cooking the
// plain ones, and leaves each as an empty file. Left as they are: manual/ (a
// web manual a browser opens) and assets/fonts/ (fonts that may be passed on).
// Fails, changing nothing, when a file can't be read, is cooked for another
// build, or `root` already has a bundle.
[[nodiscard]] bool pack(const std::filesystem::path& root, Packed& result, std::string* error = nullptr);

// Opens root's bundle and checks every entry: cooked for this build and
// whole. False (with `error`) otherwise.
[[nodiscard]] bool verify(const std::filesystem::path& root, Packed& result, std::string* error = nullptr);

} // namespace kke::bundle
