#pragma once

// Importing a file into a game (task 66, docs/EDITOR.md "Import"): any file from anywhere on the computer is copied
// into the game's own folder (the project layout: everything a game uses lives in it). Nothing is refused for its kind
// (Kees 2026-11-26: "import whatever they want ... anything that we can't read is just something generic"):
//  - models, pictures and sounds the engine reads go to assets/models, assets/textures, assets/sounds, with the files
//    a model needs beside it (an .obj's .mtl and the images that names, a .gltf's .bin and images, an .fbx's textures);
//  - pictures the engine does not draw itself but can read (.webp, .gif, .psd, .pnm, .pic) are copied and a .png made
//    beside them, which is what the game uses;
//  - text (notes, code, data: .md .txt .lua .cpp .py .json .yaml .gd ...) goes where the project layout keeps it
//    (docs/, scripts/, src/, ui/, assets/data, assets/text) and opens in the code editor;
//  - a video that is not AV1 in WebM is made into one by FFmpeg (the editor runs it: kke/Video.h convertToWebm);
//  - shaders, materials, fonts and videos get folders of their own;
//  - a .zip is unpacked into assets/<its name>/, one file at a time (any size, ZIP64 too);
//  - anything else (an .exe, a .blend) is copied into assets/other as a file the engine does not read.
// Pure file work, no GPU (tests/test_asset_import.cpp); the editor's Import button and dropping files on the window
// use it.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace kke::assetimport {

// What kind of file it is (kindOf): where it goes and what is done with it.
enum class Kind { Model, Texture, Sound, Video, Text, Shader, Material, Font, Archive, Other };

// What a file is, by its extension (any case): .fbx .glb .gltf .obj .dae .3ds .ply models; .png .jpg .jpeg .tga .bmp
// .hdr .ktx2 .dds and (made into a .png) .webp .gif .psd .pnm .ppm .pgm .pic textures, and pictures the engine can't
// read yet (.tif .tiff .exr .avif .heic .jxl .svg) as textures too; .wav .ogg .mp3 .flac sounds; .mp4 .webm .mkv .mov
// .avi .ogv .m4v videos; shaders (.glsl .vert .frag .comp .hlsl .wgsl .spv ...); materials (.mtl .mat .material
// .tres); fonts (.ttf .otf .woff .woff2); .zip archives; text by its extension (.md .txt .lua .cpp .h .py .json .yaml
// .gd ...) or, for an extension nobody named, by its bytes (no zero byte in its first 4 KB); else Other.
Kind kindOf(const std::filesystem::path& file);
// True when the engine reads this kind of file as it is (a model, a .png, an AV1 .webm): false for the pictures it makes
// a .png from, the pictures it can't read yet, other videos (FFmpeg makes them AV1 WebM on import) and Other.
bool engineReads(const std::filesystem::path& file);
// Why the file's own bytes are not what its extension says (empty: they are, as far as the first bytes and, for text
// formats, a first look show): a broken picture, a text file named .fbx. Checked before anything is copied.
std::string contentProblem(const std::filesystem::path& file, Kind kind);
// "model", "texture", "sound", "video", "text", "shader", "material", "font", "zip", "file".
const char* kindName(Kind kind);
// The folder under the game where a kind goes: assets/models, assets/textures, assets/sounds, assets/videos,
// assets/shaders, assets/materials, assets/fonts, assets/other; text by its extension (folderFor(file)); a zip into
// assets/<its name>.
std::filesystem::path folderFor(Kind kind);
// The folder for this file: as folderFor(kind), with text by extension: .md .txt .rst -> docs, .lua -> scripts,
// C and C++ -> src, .rml .rcss -> ui, .json .yaml .yml .toml .ini .cfg .csv .tsv .xml -> assets/data, else assets/text.
std::filesystem::path folderFor(const std::filesystem::path& file);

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
    std::string problem; // why it can't be done (no such file, already there, a broken picture); empty: it can
    std::string note;    // what to know about it, not a problem ("copied; the engine doesn't read .exe files")
    bool replaces = false; // the target is there and Options::overwrite said to replace it
    // A picture the engine does not draw itself: the .png made from it (target is this; the original is copied too).
    std::filesystem::path png;
    // A video the engine does not play as it is (anything but AV1 in WebM): the .webm FFmpeg makes from it on import
    // (target is this; the original is not copied, unless FFmpeg fails: then run() copies it and says why). Empty when
    // FFmpeg is not there: then the video is only copied.
    std::filesystem::path webm;
    // A .zip: the folder it is unpacked into (target is this), and how many files and bytes it holds.
    std::filesystem::path unpackInto;
    uint64_t zipFiles = 0, zipBytes = 0;
};

// Works out the import of `source` into the game at `gameFolder` (nothing is written). Every kind is accepted; a
// problem is only a missing file, a name already taken, a broken picture, model or sound, or a damaged zip.
Plan plan(const std::filesystem::path& source, const std::filesystem::path& gameFolder, const Options& options = {});

// Called while a zip unpacks: bytes written so far and in all. Return false to stop (the files written stay).
using Progress = std::function<bool(uint64_t done, uint64_t total)>;

// Does it: makes the folders, copies every file, makes the .png or the .webm (progress in milliseconds of video), unpacks the zip (one file at a time, never the whole
// zip in memory). False with the reason in `why` (the files written before the failure stay).
bool run(const Plan& plan, std::string* why = nullptr, const Progress& progress = {});

// Unpacks the .zip `zip` into `folder` (made when missing), file by file; a name that would leave the folder ("../x",
// "/etc/x") is refused. False with why.
bool unzip(const std::filesystem::path& zip, const std::filesystem::path& folder, std::string* why = nullptr, const Progress& progress = {});

// The files a model names beside it, relative to its folder: an .obj's mtllib files and the images those name, a
// .gltf's buffers and images (not data: URIs), an .fbx's Textures/textures folder (every file in it). Only files that
// exist and stay inside the model's folder.
std::vector<std::filesystem::path> companions(const std::filesystem::path& model);

} // namespace kke::assetimport
