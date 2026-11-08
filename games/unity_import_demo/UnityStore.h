#pragma once

#include <kke/ModelAsset.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

// The Unity Asset Store library (assets/unity-store/<pack>/, unpacked by
// tools/unity_store/unpack_unitypackage.py, never committed) as the Unity
// import demo sees it: which files are models and clips, which texture each
// material shows, which animals can roam, and the particle effects the
// converter wrote. Plain files and JSON only, no GPU: tested on its own
// (tests/test_unity_store.cpp).
namespace kke_unity {

struct StorePack {
    std::string name;              // the folder name ("Low Poly Animated Animals")
    std::filesystem::path dir;
    std::vector<std::string> models;     // every .fbx / .obj / .gltf / .glb, relative to dir, sorted
    std::vector<std::string> animations; // the models that hold clips by their name or folder (looksLikeAnimation)
    // kke-materials.json (tools/unity_store/unity_materials.py): material
    // name -> texture, and per model file the FBX's own material names.
    std::map<std::string, std::string> textureByMaterial;
    std::map<std::string, std::map<std::string, std::string>> textureByModel;
    // Per model file, per part (the prefab's renderer, named like the
    // FBX node): the texture that part shows ("parts" in kke-materials.json).
    std::map<std::string, std::map<std::string, std::string>> textureByPart;
    // Every folder of the pack that holds an image: where a texture an FBX
    // remembers by some artist's path ("3D Max/0_Steve/...") is looked for
    // by its file name.
    std::vector<std::filesystem::path> textureDirs;
    std::filesystem::path effects; // kke-effects.json, or empty
    std::filesystem::path report;  // kke-effects-report.json, or empty
};

// Every pack folder under `root` that holds a model or converted effects,
// sorted by name. Folders starting with "_" or "." are skipped.
std::vector<StorePack> scanStore(const std::filesystem::path& root);

// The texture a pack's own material files give `material` of the model
// `modelRelative` (absolute path), or "" when they name none that exists:
// the model's remap first (Unity's per-model "external objects"), then the
// material of that name anywhere in the pack, then what the pack's prefabs
// dress the whole model in ("*" in its remap).
std::string textureFor(const StorePack& pack, const std::string& modelRelative, const std::string& material);

// The texture the pack's prefab gives one part of a model (by the part's
// name), absolute, or "" when it names none.
std::string partTextureFor(const StorePack& pack, const std::string& modelRelative, const std::string& part);
// Unity's import scale for a model: its .meta's globalScale (polyperfect's
// boar, pig and buffalo are 10), 1 when there is none.
float unityImportScale(const std::filesystem::path& model);
// The whole model `factor` times as big: parts, skeleton, clips.
void scaleModel(kke::ModelData& model, float factor);
// An animal file often holds every look of the animal at once, where a
// Unity prefab shows one: six tusks (Fangs 001..006), five antlers, a
// grizzly and a wild bear body, horns on and off, a "Magic" glow shell.
// Drawn together they fight for the same place. Keeps the first of each
// such set of parts: parts that sit in the same place (their boxes at rest
// overlap mostly) and are named alike (the same name but for a number), or
// are both skinned bodies of about the same size, or a smaller part whose
// name is a word of the bigger one's ("Horns_Seperated" beside
// "cow-cattle-horns"). Returns the names of the parts dropped.
std::vector<std::string> dropAlternativeParts(kke::ModelData& model);
// A file that holds animation by how the pack names it: "Name@Clip.fbx",
// a folder or file name with "anim", "motion" or "mocap" in it.
bool looksLikeAnimation(const std::string& relativePath);

// An animal that can roam the wildlife field: its model (with a skeleton)
// and the files its clips come from (the model itself, or clip files made
// for the same skeleton).
struct AnimalSpec {
    std::string label;  // "Wolf (polyperfect)"
    std::string pack;
    std::filesystem::path model;
    std::vector<std::filesystem::path> clipFiles;  // loaded with it: the model's own, idle/walk/run/fly files
    std::vector<std::filesystem::path> moreClips;  // the rest, loaded when the animal is picked
};
// polyperfect style: <...>/Animals/<Animal>/*Animation*.fbx (mesh and
// clips in one file). MalberS style: <Animal>/Models/**.fbx beside
// <Animal>/Anims or <Animal>/Animations v2 (clips per file). Sea animals
// are left out (the field has no water), and so are people (a human
// clip pack has the same Models + Animations layout).
std::vector<AnimalSpec> findAnimals(const std::vector<StorePack>& packs);
bool livesInWater(const std::string& name);
bool isPeople(const std::string& name);

// Which clip to play for each thing an animal does, by name (-1: none).
struct ClipRoles {
    int idle = -1, walk = -1, run = -1, fly = -1;
};
ClipRoles pickClipRoles(const std::vector<std::string>& clipNames);

// The effects of one pack's kke-effects.json with every name (and every
// onDeath that refers to one) given `prefix`, so two packs' "explosion"s
// both stay. Effects with no layers are dropped, with the onDeath that
// named them.
nlohmann::json prefixEffects(const nlohmann::json& effects, const std::string& prefix);
// The effects a person picks from: not the "<effect>__<system>" ones that
// only play when another's particles die.
bool isSubEffect(const std::string& name);
// How one effect came over, from its kke-effects-report.json entry: one
// line per Unity particle system, then the converter's notes.
std::vector<std::string> translationLines(const nlohmann::json& reportEntry);

} // namespace kke_unity
