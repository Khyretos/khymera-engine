#pragma once

#include <khy/ModelAsset.h>
#include <nlohmann/json.hpp>

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The Unity Asset Store library (assets/unity-store/<pack>/, unpacked by
// tools/unity_store/unpack_unitypackage.py, never committed) as the Unity
// import demo sees it: which files are models and clips, which texture each
// material shows, which animals can roam, and the particle effects the
// converter wrote. Plain files and JSON only, no GPU: tested on its own
// (tests/test_unity_store.cpp).
namespace khy_unity {

struct StorePack {
    std::string name;              // the folder name ("Low Poly Animated Animals")
    std::filesystem::path dir;
    std::vector<std::string> models;     // every .fbx / .obj / .gltf / .glb, relative to dir, sorted
    std::vector<std::string> animations; // the models that hold clips by their name or folder (looksLikeAnimation)
    // khy-materials.json (tools/unity_store/unity_materials.py): material
    // name -> texture, and per model file the FBX's own material names.
    std::map<std::string, std::string> textureByMaterial;
    std::map<std::string, std::map<std::string, std::string>> textureByModel;
    // Per model file, per part (the prefab's renderer, named like the
    // FBX node): the texture that part shows ("parts" in khy-materials.json).
    std::map<std::string, std::map<std::string, std::string>> textureByPart;
    // Per model file: every prefab that dresses it ("looks" in
    // khy-materials.json), prefab name -> part name (or "*" for all) -> texture.
    std::map<std::string, std::map<std::string, std::map<std::string, std::string>>> looks;
    // Every .mat with a texture ("matFiles"): its path relative to dir -> texture.
    // How Unity's importer finds an FBX material: a .mat named like it.
    std::map<std::string, std::string> textureByMatFile;
    // What a texture's alpha means to the materials that show it ("alpha"):
    // "opaque" (Unity draws them whole), "cutout" or "blend"; absent = can't tell.
    std::map<std::string, std::string> alphaByTexture;
    // Clip titles a pack's index gives its files by name ("06_13" ->
    // "playground - climb, hang"): the CMU motion capture index.
    std::map<std::string, std::string> clipTitles;
    // Every folder of the pack that holds an image: where a texture an FBX
    // remembers by some artist's path ("3D Max/0_Steve/...") is looked for
    // by its file name.
    std::vector<std::filesystem::path> textureDirs;
    std::filesystem::path effects; // khy-effects.json, or empty
    std::filesystem::path report;  // khy-effects-report.json, or empty
};

// Every pack folder under `root` that holds a model or converted effects,
// sorted by name. Folders starting with "_" or "." are skipped, and so are
// packs the demo has nothing to show of (skippedPack).
bool skippedPack(const std::string& name);
// The texture a prefab look gives a part: its own, else the look's "*",
// absolute, or "" (then the usual rules).
std::string lookTexture(const StorePack& pack, const std::string& modelRelative, const std::string& look, const std::string& part);
// "06_13  playground - forward jumps" lines out of an index (plain or RTF).
std::map<std::string, std::string> readClipIndex(const std::filesystem::path& file);
std::vector<StorePack> scanStore(const std::filesystem::path& root);

// The texture a pack's own material files give `material` of the model
// `modelRelative` (absolute path), or "" when they name none that exists.
// In order, as Unity's importer would:
//  1. the model's remap (Unity's per-model "external objects");
//  2. the remap of another model in the same folder for the same material
//     name (polyperfect remaps SKM_Tiger_Rig.fbx's "tiger", and
//     SKM_Tiger_Animations.fbx beside it is the same tiger), unless a prefab
//     of its own dresses the model ("looks");
//  3. a .mat file named like the material, in a Materials folder next to the
//     model, then in each folder above it (Unity's "Recursive-Up" search);
//  4. a .mat of that name anywhere in the pack, the one nearest the model
//     (never a "Legacy" one for a model that isn't);
//  5. the material of that name by its m_Name (sidecars from before 137);
//  names compare as materialKey says;
//  6. what the pack's prefabs dress the whole model in ("*"), then
//     polyperfect's texture named like the animal.
// `why`, when given, gets which rule picked it (for the log).
std::string textureFor(const StorePack& pack, const std::string& modelRelative, const std::string& material, std::string* why = nullptr);

// How material names compare when a .mat is looked for by name: case,
// spaces, '-' and '_' ignored, and Maya's "pasted__" prefix dropped
// ("pasted__elephant skin", "Elephant_Skin" and "ElephantSkin" are one).
std::string materialKey(const std::string& name);
// What the pack's materials do with a texture's alpha (absolute path, as
// textureFor gives it): "opaque", "cutout", "blend", or "" (can't tell).
std::string alphaModeFor(const StorePack& pack, const std::string& texture);
// Every material of a model whose albedo this pack's materials draw Opaque
// gets ModelMaterial::opaque: its alpha (Unity keeps smoothness there) cuts
// no holes. Returns how many.
size_t markOpaqueMaterials(const StorePack& pack, khy::ModelData& model);

// The texture the pack's prefab gives one part of a model (by the part's
// name), absolute, or "" when it names none.
std::string partTextureFor(const StorePack& pack, const std::string& modelRelative, const std::string& part);
// Unity's import scale for a model: its .meta's globalScale (polyperfect's
// boar, pig and buffalo are 10), 1 when there is none.
float unityImportScale(const std::filesystem::path& model);
// The whole model `factor` times as big: parts, skeleton, clips.
void scaleModel(khy::ModelData& model, float factor);
// An animal file often holds every look of the animal at once, where a
// Unity prefab shows one: six tusks (Fangs 001..006), five antlers, a
// grizzly and a wild bear body, horns on and off. Drawn together they
// fight for the same place. A group is one such set: parts in the same
// place (their boxes at rest overlap mostly) named alike but for a number,
// or sharing a word and both skinned bodies of about one size, or a smaller
// part named by a word of the bigger ("Horns_Seperated" in
// "cow-cattle-horns"). Layers over the body on purpose (spots, stripes,
// mane, eyes) are never a look. The "Magic" glow shells are one optional
// group of their own. The first part of a group is its default.
struct PartGroup {
    std::string label;               // the first part's name, or "Magic glow"
    std::vector<std::string> parts;  // the looks, default first
    bool optional = false;           // shown or not (choice 1 = shown), not one of
};
std::vector<PartGroup> alternativeParts(const khy::ModelData& model);
// Drops every part a choice per group doesn't show (choice[g] = which
// part; an optional group's 1 = shown, 0 = hidden). Returns what went.
std::vector<std::string> showParts(khy::ModelData& model, const std::vector<PartGroup>& groups, const std::vector<int>& choice);
// The defaults: each group's first part, no glow. Returns what went.
std::vector<std::string> dropAlternativeParts(khy::ModelData& model);
// Triangles wound against the file's own normals (a face flipped while
// modelling) turned round. Only a face all three of whose corner normals
// point against it counts: smooth normals across a sharp crease (an ear,
// a trunk, a mouth) make one corner disagree with a face that is right,
// and turning those cut holes (task 137). A part mostly the wrong way is
// left alone. Returns how many were turned.
size_t turnFacesOut(khy::ModelData& model);
// A file that holds animation by how the pack names it: "Name@Clip.fbx",
// a folder or file name with "anim", "motion" or "mocap" in it.
bool looksLikeAnimation(const std::string& relativePath);

// An animal that can roam the wildlife field: its model (with a skeleton)
// and the files its clips come from (the model itself, or clip files made
// for the same skeleton).
// How a prefab's mesh (SKM_<Animal>_Rig.fbx) plays another file's clips
// (task 137d/137e):
//  - LikeUnity: as Unity does: each channel the clip keys, the rest the prefab's.
//  - ClipBinds: its skin rebound onto the clip file's binds, every bone where
//    the clip puts it (needs the clip file's mesh skinned where the prefab's is).
//  - Turns: the clip turns the bones, the prefab keeps its own bone lengths
//    (only the hips and what is above them move as the clip moves them): for
//    a clip file of another skeleton whose mesh can't lend its binds.
//  - ByBoneName: every bone where the clip puts it, on the prefab's binds.
enum class ClipWay { LikeUnity, ClipBinds, Turns, ByBoneName };
const char* clipWayName(ClipWay way);

struct AnimalSpec {
    std::string label;  // "Wolf (polyperfect)"
    std::string pack;
    std::filesystem::path model;
    std::vector<std::filesystem::path> clipFiles;  // loaded with it: the model's own, idle/walk/run/fly files
    std::vector<std::filesystem::path> moreClips;  // the rest, loaded when the animal is picked
    // polyperfect: the mesh the animal's prefab draws (SKM_Elephant_Rig.fbx)
    // is `model`, its clips come from the clip file beside it. The clip
    // file's own mesh can differ (the elephant's: other UVs, its texture
    // doesn't fit). If the clips don't fit the prefab's mesh (clipsFitMesh),
    // this file is the model instead. Empty: `model` is the clip file.
    std::filesystem::path clipFileModel;
    // How the prefab's mesh takes the clip file's clips (chooseClipBinding):
    // ByBoneName is the old way (also for MalberS clip files of one skeleton).
    ClipWay clipWay = ClipWay::ByBoneName;
    // With ClipWay::ClipBinds: its skin was rebound onto this clip file's binds.
    std::filesystem::path clipBindsFrom;
};
// polyperfect style: <...>/Animals/<Animal>/*Animation*.fbx (mesh and
// clips in one file). MalberS style: <Animal>/Models/**.fbx beside
// <Animal>/Anims or <Animal>/Animations v2 (clips per file). Sea animals
// are left out (the field has no water), and so are people (a human
// clip pack has the same Models + Animations layout).
std::vector<AnimalSpec> findAnimals(const std::vector<StorePack>& packs);
// Can `clips` (a clip file, its bones by name) drive `mesh`, as Unity
// drives a prefab's skin with another file's clips (task 137d)? Unity draws
// it whatever the binds say, so only a bone the skin hangs on that no clip
// can reach refuses (not in the clip file, and no parent that is). `note`
// says what differs: hanging bones that follow their parent, a clip file
// saved in another pose, the bone where the two binds differ most. `why`
// says which bone failed.
bool clipsFitMesh(const khy::ModelData& mesh, const khy::ModelData& clips, std::string* why = nullptr, std::string* note = nullptr);
// Adds `clips`' clips to `rig` as Unity plays another file's clips on a
// prefab: bone by bone by name, each channel (position, rotation, scale)
// the clip keys taken from the clip, every other one left at the prefab's
// own value. A channel that never leaves the clip file's still value counts
// as unkeyed (FBX has no "no curve"). A bone under another parent in the
// clip file takes its place in the clip's model space. Returns clips added.
// With `turnsOnly`, ClipWay::Turns: below the hips (the first bone where the
// skeleton branches, from the top) no bone takes the clip's place or scale,
// only its turn; so no bone of another length pulls the skin apart.
size_t appendClipsLikeUnity(khy::ModelData& rig, const khy::ModelData& clips, bool turnsOnly = false);
// The clips of `clips` onto `rig` the way `way` says (ClipBinds: the rig's
// binds must already be the clip file's, see prepareClipWay).
size_t appendClipsTheWay(ClipWay way, khy::ModelData& rig, const khy::ModelData& clips);
// What `way` needs done to the prefab's mesh first (ClipBinds: adoptClipBinds).
void prepareClipWay(ClipWay way, khy::ModelData& rig, const khy::ModelData& clips);
// Where frame `frame` of clip `clip` puts every vertex of `m`'s meshes
// (bone world * inverse bind, as the engine skins), mesh after mesh.
std::vector<glm::vec3> playedVertices(const khy::ModelData& m, size_t clip, size_t frame);
// The worst stretch of any edge of `m` at that frame: played length over
// bind length, over edges of at least 0.5% of the model's size (tinier
// ones are eyelids and teeth, where a ratio means nothing); 1 = none.
// `where` names the edge's bones and mesh part.
float playedStretch(const khy::ModelData& m, size_t clip, size_t frame, std::string* where = nullptr);
// `perClip` frames of every clip, spread from first to last: (clip, frame).
std::vector<std::pair<size_t, size_t>> sampleFrames(const khy::ModelData& m, size_t perClip);
// How far apart two models' meshes are at bind, bone by bone (the middle
// of what each bone carries, same bone names), as the median over bones
// in parts of `a`'s size: 0 = the same geometry in the same place.
// -1 when no bone carries skin in both (task 137e: the zebra's clip file
// has no skin on the prefab's bones; it read "inf% apart"). `shared`, if
// given, gets how many bones carry skin in both.
float bindGeometryApart(const khy::ModelData& a, const khy::ModelData& b, size_t* shared = nullptr);
// The same, played: both models at the same frame of their clips.
float playedApart(const khy::ModelData& a, const khy::ModelData& b, size_t clip, size_t frame);
// Rebinds `rig`'s skin onto `clips`' skeleton: each bone the clip file's
// skin binds takes that bind (a bone it doesn't, its nearest ancestor's
// change), for meshes that sit where the clip file's mesh does.
void adoptClipBinds(khy::ModelData& rig, const khy::ModelData& clips);
// How a prefab's mesh (`rig`) takes a clip file's clips, decided by trying
// the ways in turn on 8 frames of every clip and keeping the first that
// neither tears nor drifts (task 137e):
//  - tears: an edge stretches past x1.6 and past 1.25 times what the clip
//    file's own mesh does with the same clips (the pack's own stretch);
//  - drifts: per bone the middle of what it carries ends up over 9% of the
//    animal's size away from the clip file's own mesh (only measured when
//    both meshes sit at the same place at bind).
// Order: LikeUnity, ClipBinds (both meshes at the same place), Turns,
// ByBoneName. If none passes, the least bad (least tearing, then drift).
struct ClipBinding {
    ClipWay way = ClipWay::LikeUnity;
    bool sharesGeometry = false;
    size_t sharedBones = 0;       // bones carrying skin in both meshes
    float geometryApart = -1.0f;  // bindGeometryApart(rig, clips); -1 = no shared skin
    float reference = 1.0f;       // worst stretch of the clip file's own mesh
    float tearLimit = 1.6f;       // max(1.6, 1.25 * reference)
    // Per way (index = ClipWay): worst stretch and drift; -1 = not tried
    // (drift: or not measurable).
    std::array<float, 4> stretch{ -1.0f, -1.0f, -1.0f, -1.0f };
    std::array<float, 4> drift{ -1.0f, -1.0f, -1.0f, -1.0f };
    bool passes = true;           // the way picked neither tears nor drifts
    float unityStretch() const { return stretch[0]; } // test_unity_skin_bind reads both
    float clipBindStretch() const { return stretch[1]; }
    // "Unity's way x5.13 (tears), the clip file's binds not tried (no shared skin), turns x1.21: turns"
    std::string summary() const;
};
inline constexpr float kClipTearFloor = 1.6f, kClipTearRatio = 1.25f, kClipDriftLimit = 0.09f;
ClipBinding chooseClipBinding(const khy::ModelData& rig, const khy::ModelData& clips);
// How well `want` (KHY_UNITY_ANIMAL, any case) names the animal `label`:
// 2 = it starts the label ("deer" for "Deer (polyperfect)"), 1 = it starts
// a word inside it ("(malbers)"), 0 = not at all ("deer" in "Reindeer").
int animalNameRank(const std::string& label, const std::string& want);
bool livesInWater(const std::string& name);
bool isPeople(const std::string& name);

// Which clip to play for each thing an animal does, by name (-1: none).
struct ClipRoles {
    int idle = -1, walk = -1, run = -1, fly = -1;
};
ClipRoles pickClipRoles(const std::vector<std::string>& clipNames);

// The effects of one pack's khy-effects.json with every name (and every
// onDeath that refers to one) given `prefix`, so two packs' "explosion"s
// both stay. Effects with no layers are dropped, with the onDeath that
// named them.
nlohmann::json prefixEffects(const nlohmann::json& effects, const std::string& prefix);
// The effects a person picks from: not the "<effect>__<system>" ones that
// only play when another's particles die.
bool isSubEffect(const std::string& name);
// How one effect came over, from its khy-effects-report.json entry: one
// line per Unity particle system, then the converter's notes.
std::vector<std::string> translationLines(const nlohmann::json& reportEntry);

} // namespace khy_unity
