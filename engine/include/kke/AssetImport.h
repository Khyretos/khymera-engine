#pragma once

// Importing a file into a game (task 66, docs/EDITOR.md "Import"): a model, a texture or a sound from anywhere on the
// computer is copied into the game's own assets/ folder (the project layout: every asset a game uses lives in it),
// with the files it needs beside it: an .obj's .mtl and the images that names, a .gltf's .bin and images, an .fbx's
// textures folder. Pure file work, no GPU (tests/test_asset_import.cpp); the editor's Import button and dropping files
// on the window use it.

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace kke::assetimport {

// What kind of asset a file is, by its extension (kindOf): where it goes and what is copied with it.
enum class Kind { Model, Texture, Sound, Other };

// What a file is, by its extension (any case): .fbx .glb .gltf .obj .dae .3ds .ply models; .png .jpg .jpeg .tga .bmp
// .hdr .ktx2 .dds textures; .wav .ogg .mp3 .flac sounds.
Kind kindOf(const std::filesystem::path& file);
// Why the file's own bytes are not what its extension says (empty: they are, as far as the first bytes and, for text
// formats, a first look show): a broken picture, a text file named .fbx. Checked before anything is copied.
std::string contentProblem(const std::filesystem::path& file, Kind kind);
// "model", "texture", "sound", "file".
const char* kindName(Kind kind);
// The folder under the game where a kind goes: assets/models, assets/textures, assets/sounds, assets/other.
std::filesystem::path folderFor(Kind kind);

// The choices for one file.
struct Options {
    std::string name;       // the new file's name without its extension; empty: the source's own
    bool overwrite = false; // replace a file of that name already there; false: refuse (Plan::problem says so)
};

// What one import will do.
struct Plan {
    std::filesystem::path source;
    std::filesystem::path target; // the file in the game, <game>/assets/<kind>/<name><ext>
    Kind kind = Kind::Other;
    // Every file copied, the main one first: from -> to. Files beside it that the main one names (an .mtl, a .bin,
    // its images) keep their place relative to it, so the model still finds them.
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> copies;
    std::string problem; // why it can't be done (no such file, already there); empty: it can
    bool replaces = false; // the target is there and Options::overwrite said to replace it
};

// Works out the import of `source` into the game at `gameFolder` (nothing is written). A file of no kind the engine
// reads (Kind::Other) is refused.
Plan plan(const std::filesystem::path& source, const std::filesystem::path& gameFolder, const Options& options = {});

// Does it: makes the folders and copies every file. False with the reason in `why` (the files copied before the
// failure stay).
bool run(const Plan& plan, std::string* why = nullptr);

// The files a model names beside it, relative to its folder: an .obj's mtllib files and the images those name, a
// .gltf's buffers and images (not data: URIs), an .fbx's Textures/textures folder (every file in it). Only files that
// exist and stay inside the model's folder.
std::vector<std::filesystem::path> companions(const std::filesystem::path& model);

} // namespace kke::assetimport
