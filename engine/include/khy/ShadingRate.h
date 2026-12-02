#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <string>

namespace khy {

// Variable-rate shading (ENG-F06, docs/RENDERING_PRINCIPLES.md §11): the 3D
// pass runs its fragment shaders once per 2x2 or 4x4 pixels where nobody
// will see the difference, and once per pixel everywhere else. Edges and
// depth stay per pixel (only the shading is shared), so it is not a lower
// render scale and nothing shimmers or relies on TAA. Two ways to choose,
// usable together:
//  - Foveated: full rate round where the player looks (the gaze point, the
//    middle of each view by default; an eye tracker or a headset can move
//    it), coarser towards the edges of each view. Split screen and both
//    headset eyes each get their own centre.
//  - Adaptive (content-adaptive): last frame's picture decides. Tiles where
//    neighbouring pixels barely differ (sky, fog, a plain wall, shadow)
//    shade coarser; detail, text and edges keep full rate.
// The GPU needs VK_KHR_fragment_shading_rate with a shading-rate image
// (RDNA 2 and newer, Turing and newer, Arc); elsewhere it is simply off.
enum class ShadingRateMode : uint8_t { Off, Foveated, Adaptive, Both };

// "off", "foveated", "adaptive", "both"; false (out untouched) for anything else.
bool shadingRateModeFromName(const std::string& name, ShadingRateMode& out);
const char* shadingRateModeName(ShadingRateMode mode);

// What a game asks for (Lua render.shadingRate) or the player picks.
struct ShadingRateParams {
    ShadingRateMode mode = ShadingRateMode::Off;
    // 0 .. 1: how much shading may be saved. 0 keeps full rate everywhere,
    // 0.5 is the default trade, 1 saves the most (more of each view coarse,
    // 4x4 in the far corners, flatter tiles count as flat).
    float strength = 0.5f;
    // Where the player looks inside each view, 0..1 from its top left.
    glm::vec2 gaze{ 0.5f, 0.5f };
};

// The player's setting (graphics.shadingRate, graphics.shadingRateStrength)
// over the game's request: "game" (the default) follows the game; "off"
// turns it off whatever the game asks; "foveated", "adaptive", "both" pick
// that mode instead. The player's strength scales the result (1 = as asked;
// with a mode of the player's own, it is the strength). The gaze is the
// game's.
ShadingRateParams effectiveShadingRate(const ShadingRateParams& game, const std::string& playerMode, float playerStrength);

namespace shadingrate {

// A shading-rate image texel: log2 of the fragment width in bits 2-3,
// log2 of the height in bits 0-1 (Vulkan's encoding).
constexpr uint8_t encode(uint32_t log2Width, uint32_t log2Height) { return static_cast<uint8_t>((log2Width << 2) | log2Height); }
constexpr uint32_t log2Width(uint8_t rate) { return (rate >> 2) & 3u; }
constexpr uint32_t log2Height(uint8_t rate) { return rate & 3u; }
constexpr uint8_t kFull = encode(0, 0);
constexpr uint8_t kHalf = encode(1, 1);    // 2x2
constexpr uint8_t kQuarter = encode(2, 2); // 4x4

// The foveated rings for `strength`, as distances from the gaze point in
// units of half the view's height: inside `full` every pixel is shaded,
// up to `half` 2x2, past it 2x2 or (when `quarter`) 4x4.
struct Fovea {
    float full = 1.0f;
    float half = 1.6f;
    bool quarter = false;
};
// The sharp centre of the picture for a strength.
Fovea fovea(float strength);
// Rate for a tile whose centre is `pixel` in a view at `viewOrigin` of
// `viewSize` pixels, the player looking at `gaze` (0..1) in that view.
uint8_t foveatedRate(glm::vec2 pixel, glm::vec2 viewOrigin, glm::vec2 viewSize, glm::vec2 gaze, float strength);

// Brightness as the adaptive mode compares it: scene light (linear, any
// size) squeezed into 0..1 and brought closer to what the eye sees.
float perceivedLuma(glm::vec3 light);
// Neighbouring pixels in a tile that differ by less than this (mean of
// perceivedLuma steps) may share a shading.
float adaptiveThreshold(float strength);
// Rate for a tile whose mean step between horizontal neighbours is
// `stepX` and between vertical ones `stepY`: each axis 2 under the
// threshold, 4 under a quarter of it (strength above 0.5 only).
uint8_t adaptiveRate(float stepX, float stepY, float strength);
// The mean steps of a `width` x `height` tile of perceivedLuma values (row major).
glm::vec2 tileSteps(const float* luma, uint32_t width, uint32_t height);

// The colour change across a tile that is an edge (a silhouette, a fold's
// rim, a highlight's border): the tile's two halves half of this apart, or
// two neighbouring 2 x 2 blocks of it this apart, keep it at full rate
// whatever its mean (Kees saw the silk's rim drawn in 8 x 8 blocks,
// 2026-12-02). Texture changes back and forth (grass, a weave): its halves
// and its blocks stay close, and it shades coarse as before. (A first try
// took the strongest single step: the grass of Crazy Brawl's field counted
// as edges everywhere, 46% of its tiles full rate instead of 2%.) After the
// edge test of Gears 5's tier 2 VRS (van Rhyn, "Moving Gears to Tier 2
// Variable Rate Shading", Microsoft DirectX blog, 2020).
float edgeStep();
// A block 2 or 4 wide repeats one colour, so on a ramp it shows a band 2 or
// 4 times the ramp's change a pixel (the silk's fold, white to red, in 8 px
// bands). An axis shades 2 (4) wide only while 2 (4) times the tile's
// colour gradient on it stays under this.
float blockStep();
// Each channel squeezed as perceivedLuma squeezes brightness: the shape
// looks at colour too (red silk on a grey floor is one brightness).
glm::vec3 perceivedColour(glm::vec3 light);
// The shape of a `width` x `height` tile of perceivedColour values (row
// major), in 2 x 2 blocks: x, y = its gradient a pixel across x and y (its
// halves' mean colours apart, strongest channel, over half the tile); z, w =
// the strongest step between neighbouring blocks across x and y.
glm::vec4 tileShape(const glm::vec3* colour, uint32_t width, uint32_t height);
// adaptiveRate, then full rate when the shape is an edge, and per axis no
// coarser than blockStep allows on its gradient.
uint8_t adaptiveRate(float stepX, float stepY, glm::vec4 shape, uint32_t width, uint32_t height, float strength);

// Both modes: per axis the coarser of the two.
uint8_t coarsest(uint8_t a, uint8_t b);

// Share of fragment-shader work left over a whole rate image (1 = all full
// rate, 0.25 = all 2x2): what the stats and the debug panel show.
float shadedFraction(const uint8_t* rates, size_t count);

} // namespace shadingrate

} // namespace khy
