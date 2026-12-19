#pragma once

#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// Impostors (ENG-F62, docs/LOD.md "Impostors"): the last level of detail of a
// far rigid model is one card showing a picture of it, taken beforehand from
// the direction the camera sees it from. `khy_impostor` takes the pictures
// offline (a CPU rasteriser here, so it runs anywhere, the same on every
// machine): frames x frames views over the upper half of a sphere around the
// model, laid out hemi-octahedrally (Ryan Brucks' scheme), each a square of
// colour + coverage and one of model-space normals. ModelModule draws the
// frame nearest the view, lit like the model, and cross-fades into it.
//
// A frame (i, j) of n looks along -impostorFrameDirection(i, j, n) at the
// model; on the card, x runs along impostorFrameBasis' right and y along up.
// engine/shaders/impostor_card.vert uses the same three functions.
struct ImpostorBakeOptions {
    int frames = 8;        // views per side (8 x 8 = 64)
    int frameSize = 128;   // pixels per side of one view
    int supersample = 2;   // samples per pixel per side (coverage and colour are averaged)
    int dilate = 4;        // pixels the colour is spread past the silhouette (no dark rims when filtered)
};

// A set of pictures of a model from many sides.
struct ImpostorAtlas {
    int frames = 0, frameSize = 0;
    glm::vec3 centre{ 0.0f }; // model space: the middle of the bounds
    float radius = 0.0f;      // model space: half the bounds' diagonal (each frame covers [-radius, radius])
    std::vector<uint8_t> albedo; // RGBA8, sRGB colour, alpha = coverage
    // RGBA8, model-space normal * 0.5 + 0.5; alpha 0 where not covered, else depth towards the camera (G894):
    // 1 + 254 * (depth / radius * 0.5 + 0.5), the nearest covered sample's (cards baked before say 255).
    std::vector<uint8_t> normal;
    // G109 (Kees 2026-11-26: the town's far trees "look good in shape but are untextured"): how many of the parts'
    // materials were baked with their picture, and how many with their plain colour only (no picture named, or not found).
    int texturedMaterials = 0, plainMaterials = 0;
    // G487: the share of the view's height under which the card takes over from the mesh (ModelModule's lodSwitch, times the
    // detail-distance bias), skipping mesh levels below it; 0: the engine's (after the last mesh level, setImpostorSize).
    float switchAt = 0.0f;
    // How many pictures there are.
    int size() const { return frames * frameSize; }
};

// The direction from the model towards the camera for frame (i, j), unit, y >= 0.
glm::vec3 impostorFrameDirection(int i, int j, int frames);
// The frame nearest a direction from the model towards the camera (model space; below the horizon counts as on it).
glm::ivec2 impostorFrameFor(const glm::vec3& towardsCamera, int frames);
// The card's axes for a view direction (unit): right and up, both at right angles to it and to each other.
void impostorFrameBasis(const glm::vec3& towardsCamera, glm::vec3& right, glm::vec3& up);
// G894: the three frames around a direction (from the model towards the camera) on the frame grid, and how much each
// counts (barycentric, summing to 1). impostor_card.vert blends them; at a frame's own direction that frame counts 1.
struct ImpostorBlend {
    glm::ivec2 frame[3];
    glm::vec3 weight{ 1.0f, 0.0f, 0.0f };
};
// The blend for a direction from the model towards the camera (model space), on a grid of `frames` per side.
ImpostorBlend impostorBlendFor(const glm::vec3& towardsCamera, int frames);

// The pictures of a model's rigid parts (skinned parts are left out: they move). Textures are read with stb_image
// from the materials' albedo paths; a material without one is its base colour.
ImpostorAtlas bakeImpostor(const ModelData& model, const ImpostorBakeOptions& options = {});

// <base>.impostor.png (colour), <base>.impostor_normal.png (normals) and <base>.impostor.json (frames, centre, radius).
[[nodiscard]] bool saveImpostor(const ImpostorAtlas& atlas, const std::filesystem::path& base, std::string* error = nullptr);

// The files of an impostor.
struct ImpostorFiles {
    std::filesystem::path albedo, normal;
    int frames = 0, frameSize = 0;
    glm::vec3 centre{ 0.0f };
    float radius = 0.0f;
    int texturedMaterials = -1; // ImpostorAtlas's, from the file (-1: a card baked before G109 does not say)
    bool depth = false;         // normal.a carries depth (G894); false for a card baked before
    float switchAt = 0.0f;      // ImpostorAtlas's (G487): 0 = the engine's switch
};
// G487: the switch sizes of a model with a card (ModelModule's lodSwitch: under switches[i] level i + 1 is drawn, the last is
// the card): the mesh levels' `levels`, then the card's. A card with its own size (`own` > 0, a baked house's) takes over
// there and every mesh level under that size is stepped over (selectLod passes equal sizes in one go); else the card comes
// after the last level, at `engineSize` (ModelModule::setImpostorSize) or 10% under that level's, whichever is smaller.
[[nodiscard]] std::vector<float> impostorSwitches(const std::vector<float>& levels, float engineSize, float own);
// The name a model's card files carry: `<Pack>__<stem>` for a model under a folder named synty (the folder after it is the pack), else the
// file's stem. 25 model names are in several packs (SM_Env_Bush_01 is in 8): by stem alone one pack's card was taken for another's (G464).
[[nodiscard]] std::string impostorName(const std::filesystem::path& modelFile);
// Whether a card was baked from this model: its centre and radius are the model's bounds'. A card kept under the plain stem from before
// impostorName, or copied by hand, can belong to another model of the same file name.
[[nodiscard]] bool impostorMatchesModel(const ImpostorFiles& card, const ModelData& model);
// The baked impostor of a model file: `<dir>/<impostorName>.impostor.json` (then the plain stem, for cards baked before) for each dir in order, then beside the model.
[[nodiscard]] std::optional<ImpostorFiles> findImpostor(const std::filesystem::path& modelFile, const std::vector<std::filesystem::path>& dirs);

} // namespace khy
