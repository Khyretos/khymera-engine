#pragma once
// Task 175b: a model from a Unity Asset Store pack by name, for models.load("unity:<pack>/<name>").
//
// The packs are unpacked without Unity (tools/unity_store/unpack_unitypackage.py) into
// assets/unity-store/<package name>/Assets/... and never committed (docs/ASSETS.md "Unity Asset
// Store packs"). A script names one the way it names a Synty asset: the pack, then the model's file
// name without its extension, in any folder of the pack ("unity:Low Poly Medieval Weapons/
// PT_Longsword"). Upper and lower case, spaces and underscores don't matter in the pack's name, and
// the folder may carry more words than the script gives ("Polytope Studio - Low Poly Medieval
// Weapons" is found by "Low Poly Medieval Weapons"). Its textures: the pack's khy-materials.json
// (tools/unity_store/unity_materials.py: which texture each Unity material shows), else the images'
// folders of the pack, searched by the file name the model remembers.
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Where a model of a Unity pack is: its file and pack.
struct UnityModelRef {
    std::filesystem::path file;                         // the model (.fbx, .obj, .gltf, .glb)
    std::filesystem::path pack;                         // its pack's folder
    std::vector<std::string> textureDirs;               // every folder of the pack with an image in it
    std::map<std::string, std::string> textureByMaterial; // material name -> image (absolute), from khy-materials.json
    float scale = 1.0f;                                 // the import scale its .meta asks for (globalScale), 1 without one
};

// `packAndName` = "<pack>/<model name>" (the text after "unity:"). Fills `out` and returns true when
// found; else false and `why` says what was missing (no pack folder of that name, no such model).
bool findUnityModel(const std::filesystem::path& storeRoot, const std::string& packAndName, UnityModelRef& out, std::string* why = nullptr);

// The import scale `<model>.meta` asks for (Unity's globalScale), 1 without one or for a silly value.
float unityImportScaleOf(const std::filesystem::path& model);

// Folder and file names compared the way findUnityModel does: lower case letters and digits only.
std::string unityKey(const std::string& s);

} // namespace khy
