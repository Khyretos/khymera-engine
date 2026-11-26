#pragma once

#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace kke {

// Automatic levels of detail (ENG-F62, docs/LOD.md). A level is a simpler index list over the SAME vertices
// of a mesh part (kke::simplifyIndices only drops vertices from use, never moves or adds any), so it needs no
// vertex data of its own and works for static and skinned parts alike: every vertex left keeps its bone weights.
// Pure logic; kke::ModelModule uploads the levels and draws the one that suits each instance's size on screen.
//
// How far a level may deviate from the mesh is a fraction of the part's size (`errors`); how small an object must
// be on screen before that deviation shrinks to a pixel or so follows from it, so a level is used exactly when its
// difference can no longer be seen: error * height in pixels <= pixelTolerance.
struct LodSettings {
    std::vector<float> ratios{ 0.5f, 0.25f, 0.12f };    // triangles kept, of the full mesh, per level
    std::vector<float> errors{ 0.005f, 0.012f, 0.03f }; // the most each level may deviate, as a fraction of the part's size
    uint32_t minTriangles = 400;                        // a part with fewer gets no levels
    float minReduction = 0.25f;                         // a level must have at least this much fewer triangles than the one before
    float pixelTolerance = 1.0f;                        // how far a level's outline may be off on screen
    float referenceHeight = 1080.0f;                    // pixels: the screen height the thresholds are worked out for
    // Task 194b: flat-shaded parts that keep-the-seams simplification leaves whole get faceted levels
    // (kke::simplifyIndicesFaceted), unless more than the level's maxBadShare of its area would be lit more than its
    // facetedDegrees off its faces beyond the art's own smoothing (finer levels, seen bigger, are held to less).
    bool faceted = true;
    std::vector<float> maxBadShare{ 0.03f, 0.10f, 0.20f };
    std::vector<float> facetedDegrees{ 20.0f, 30.0f, 40.0f };
};

// One level of detail: its indices and how small it must be on screen to be used.
struct LodLevel {
    std::vector<uint32_t> indices; // into the part's vertices
    float ratio = 1.0f;            // triangles kept (what was achieved, of the full mesh)
    float error = 0.0f;            // the allowed deviation it was made with
    float switchBelow = 1.0f;      // used when the object is smaller than this fraction of the view's height
};

// The levels below the full mesh, coarser each time, with strictly falling switch sizes. Empty for a part under
// `minTriangles` or one that does not simplify.
std::vector<LodLevel> buildLodChain(const ModelMesh& mesh, const LodSettings& settings = {});

// Task 194b: the detail distance a scene with `copies` model copies uses. Copies at full detail grow with the
// distance squared, so above `busyCopies` the bias shrinks by sqrt(busyCopies / copies), but never below
// min(bias, 1) (the pre-194 default): a dungeon keeps bias 2, a town of 51k copies draws as at 1. busyCopies <= 0: bias.
float busySceneLodBias(float bias, size_t copies, int busyCopies);

// The fraction of the view's height an object with this bounding radius fills at this distance
// (tanHalfFov: tan of half the vertical field of view). Large when the camera is inside it.
float lodScreenHeight(float radius, float distance, float tanHalfFov);

// The level for an object that fills `screenHeight` of the view: 0 is the full mesh, n is the nth level of the
// chain. `switchBelow` are the chain's switch sizes (falling). `bias` > 1 keeps detail longer, < 1 drops it sooner.
// `hysteresis` (a fraction of each switch size, 0.15 = 15%) stops an object on the line from flickering between
// two levels: going coarser needs the size to fall that far below the line, going finer that far above it.
int selectLod(const std::vector<float>& switchBelow, float screenHeight, int current, float bias = 1.0f, float hysteresis = 0.15f);

// Cross-fades between levels (docs/LOD.md "Cross-fades"). When an object changes level it is drawn at both for a
// moment: the new level in a growing share of its pixels, the old one in the rest, chosen by a 4x4 ordered-dither
// pattern on the screen (no blending, so no sorting and both levels write depth). `t` runs 0 -> 1 over the fade.
// Every pixel is drawn by exactly one of the two levels at every moment, so nothing shows through and nothing is drawn
// twice. model.frag keeps a pixel when keep.x <= lodDitherThreshold(pixel) < keep.y.
//
// The share of pixels kept for the incoming level (in) or the outgoing one (!in) at time t.
glm::vec2 lodFadeKeep(float t, bool incoming);
// What a draw that is not fading keeps: every pixel.
inline glm::vec2 lodKeepAll() { return { 0.0f, 2.0f }; }
// The same keep range for a copy the camera's see-through never cuts (ModelModule::mayHide false: not on a see-through
// layer, a character, or what one holds). It rides in keep.y as +4 (a real keep.y is at most 2), so no shader's
// inputs change; model.frag and the depth prepass take the 4 off again (lodKeepSeeThrough in model_main.glsl).
inline glm::vec2 lodKeepNoCutout(glm::vec2 keep) { return { keep.x, keep.y + 4.0f }; }
// The pattern model.frag uses, at a pixel (window coordinates): 0..1 in 16 even steps (1/32 .. 31/32).
float lodDitherThreshold(int x, int y);
// t after `dt` more seconds of a fade lasting `seconds` (0 or less: done at once).
float advanceLodFade(float t, float dt, float seconds);
// selectLod's decision in a form the CPU and engine/shaders/gpu_cull.comp work out bit for bit the same
// (docs/OPTIMIZATION.md #58), so a picture with GPU culling on matches one with it off. No division or square
// root: "size < switch * (1 - hysteresis)" with size = r * bias / (d * tanHalf) becomes
// (r * bias)^2 < (switch * (1 - hysteresis) * tanHalf)^2 * d^2, and the squared limits are made once a frame
// (here, on the CPU). What is left are single multiplies, adds and compares, which IEEE and Vulkan both round
// exactly; LodChain.cpp is built with floating-point contraction off so no FMA changes the CPU's result.
struct LodLimits {
    static constexpr int kMax = 8;
    int levels = 0;                    // switch sizes used (at most kMax)
    float bias = 1.0f;                 // max(bias, 1e-3)
    std::array<float, kMax> coarser{}; // (switch * (1 - hysteresis) * tanHalf)^2: below it * d^2, one level coarser
    std::array<float, kMax> finer{};   // (switch * (1 + hysteresis) * tanHalf)^2: above it * d^2, one level finer
    // Sizes that do not depend on the distance (lodScreenHeight's 10 inside the object, 1 without a field of
    // view), already compared: bit i = that size is below coarser[i] / above finer[i].
    uint32_t insideCoarser = 0, insideFiner = 0;
    bool flat = false; // tanHalf <= 0: every object counts as filling the view (size 1)
};
// Works out when to switch levels of detail.
LodLimits lodLimits(const std::vector<float>& switchBelow, float tanHalfFov, float bias = 1.0f, float hysteresis = 0.15f);

// The level, as selectLod(switchBelow, lodScreenHeight(radius, |centre - eye|, tanHalf), current, bias, hysteresis)
// but exact (see above); `levels` caps it (a model's own count). gpu_cull.comp is the same steps.
int selectLodExact(const LodLimits& limits, const glm::vec3& centre, float radius, const glm::vec3& eye, int current, int levels);

// How many copies (spheres: centre, radius) sit at each level 0..levels seen from `eye`, each picked as
// selectLodExact from `last` (its level last time; empty: all 0). The editor's LOD panel counts this way
// (task 158-14), so its bars follow the camera that draws the view.
std::vector<size_t> countLodLevels(const LodLimits& limits, const std::vector<glm::vec4>& spheres, const glm::vec3& eye, int levels,
                                   const std::vector<int>& last = {});

// Which levels selectLodExact can pick, whatever their last level, for copies whose centres lie in the box
// lo..hi with radii rMin..rMax: bit i = level i (0..min(levels, limits.levels)). A level outside the mask is
// one no copy of them can be at, so its draw can be left out. Errs towards more levels, never fewer.
uint32_t lodLevelsPossible(const LodLimits& limits, const glm::vec3& lo, const glm::vec3& hi, float rMin, float rMax,
                           const glm::vec3& eye, int levels);

} // namespace kke
