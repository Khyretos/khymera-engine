#pragma once
// Learned from, written anew (nothing copied):
// - Reeves, Salesin, Cook 1987, "Rendering Antialiased Shadows with Depth Maps" (SIGGRAPH 1987): percentage-closer filtering.
// - Engel 2006, "Cascaded Shadow Maps" (ShaderX5, chapter 4.1) and Dimitrov 2007, "Cascaded Shadow Maps"
//   (NVIDIA white paper): the frustum split into cascades.

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

#include "khy/Pipeline.h"

namespace khy {

// A real, working single-directional-light shadow map — the first
// concrete piece of "shadows/PBR," the one item this project's own
// docs/HISTORY.md had flagged as genuinely unstarted since the multi-light
// Blinn-Phong lighting slice. Deliberately scoped narrow rather than
// generalized to every light and every object at once: this owns one
// depth-only render target, computed from the scene's key light only
// (lights[0] in khy::Lighting — see Application.h), and only objects
// that explicitly implement Module::renderShadow() actually cast one.
// A second ShadowMap holds point-light shadows: six faces per light that
// casts (pointFace, pointFaceViewProj; docs/GAPS.md ENG-G04). Each
// view's frustum is split into kCascades cascades, each drawn into its
// own tile of the map (see kCascades below). Soft edges are 3x3 PCF (pbr_common.glsl, computeShadow),
// which also picks the cascade.
//
// Standard shadow-mapping technique, nothing exotic: render the scene
// from the light's own point of view into a depth-only image, then in
// the main lighting pass, transform each fragment's world position
// into that same light-space and compare its depth against what's
// stored in the shadow map — if the fragment is meaningfully farther
// from the light than what the shadow map recorded at that spot,
// something else was closer to the light there, so this fragment is
// in shadow.
class ShadowMap {
public:
    virtual ~ShadowMap() = default; // each backend has its own

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Computes a light-space view-projection matrix for a directional
    // light, framed around a scene region (center + radius) rather than
    // the whole world — a directional light's shadow needs *some*
    // finite orthographic box, and this project doesn't have a real
    // scene-bounds system yet (see docs/HISTORY.md), so callers pass in a
    // reasonable, hand-picked region themselves (e.g. CubeModule passes
    // its own cube's position and a small radius covering it and the
    // ground beneath).
    //
    // With a shadowMapResolution, the centre is snapped to whole shadow
    // texels along the light's axes: a region that follows the camera
    // then slides in texel steps, so shadow edges stay put instead of
    // shimmering as the camera moves (docs/RENDERING_PRINCIPLES.md §5).
    static glm::mat4 computeLightViewProj(const glm::vec3& lightDirection, const glm::vec3& sceneCenter, float sceneRadius,
                                          uint32_t shadowMapResolution = 0);

    // Starting config for a shadow-caster pipeline: no culling (thin and
    // open meshes still cast), and slope-scaled depth bias so the lit
    // side of a surface doesn't shadow itself (acne) without the large
    // constant bias that detaches shadows from their casters.
    static PipelineConfig casterConfig();

    // Cascaded shadow maps: each view's frustum, out to the shadow distance,
    // is cut into this many slices, nearest first. Each slice gets its own
    // tile of the map, so near shadows get small texels and far ones still exist.
    static constexpr uint32_t kCascades = 4;

    // The whole map never grows past this many texels across: more tiles
    // (split screen) make each tile smaller instead.
    static constexpr uint32_t kMaxResolution = 4096;

    // The distance from the camera where slice i starts (i = kCascades: where
    // the last one ends, shadowDistance). The "practical" split, a blend of
    // even and logarithmic steps.
    static float cascadeSplit(uint32_t i, float nearPlane, float shadowDistance);

    // The smallest sphere around each slice of the view frustum (xyz = centre,
    // w = radius). The radius depends only on the lens, never on where the
    // camera looks, so texels keep their size as it turns.
    static std::array<glm::vec4, kCascades> cascadeSpheres(const glm::vec3& eye, const glm::vec3& forward, float tanHalfFovY, float aspect,
                                                           float nearPlane, float shadowDistance);

    // A near cascade as the far cascade's map scaled and shifted: its clip-space
    // xy = the far cascade's xy * scale (xy) + offset (zw), its depth the same.
    // The centre is snapped to the near cascade's own texels (resolution = one
    // tile), so it does not shimmer.
    static glm::vec4 cascadeScaleOffset(const glm::mat4& farViewProj, const glm::vec3& lightDirection, float farRadius,
                                        const glm::vec3& center, float radius, uint32_t resolution);

    // That cascade's light view-projection: scaleOffset applied after farViewProj.
    static glm::mat4 cascadeViewProj(const glm::mat4& farViewProj, const glm::vec4& scaleOffset);

    // PF6: shadow texels per metre in a sun cascade (orthographic lightViewProj, a tile of tileResolution
    // texels). Casters whose radius is under kMinCasterTexels of them are skipped in that cascade: their
    // shadow would be a speck under the filter's own width. KHY_SHADOW_MIN_TEXELS overrides it (0 = all cast).
    static float texelsPerMetre(const glm::mat4& lightViewProj, uint32_t tileResolution);
    static constexpr float kMinCasterTexels = 1.0f;

    // Point-light shadows: each shadow-casting point light gets a cube of
    // kPointFaces faces around it, each drawn into its own tile of a second
    // map (the point map): tile = slot * kPointFaces + face (Lighting::pointShadowSlots).
    static constexpr uint32_t kPointFaces = 6;
    // Texels each face's view reaches past its 90 degrees on every side, so the
    // normal offset and the 3x3 taps near a face's edge still read that face.
    static constexpr uint32_t kPointFaceMargin = 4;
    // Texels across one point-light face.
    static constexpr uint32_t kPointTileResolution = 512;
    // Point lights that cast shadows at once: the first this many get a slot (Lighting::pointShadowSlots).
    static constexpr uint32_t kMaxPointShadows = 4;

    // The face that sees direction toPoint from the light, by its largest axis:
    // 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z.
    static uint32_t pointFace(const glm::vec3& toPoint);

    // G837 step 2: the faces of a lamp's cube that a spot's cone (round `axis`, `outerDegrees` from it; khy/SpotLight.h) can
    // light, bit f for face f (pointFace's numbering): only those are drawn, so a lamp pointing straight down with a cone
    // under 43 degrees costs one face instead of six. kAllPointFaces for a light that is no spot (outerDegrees <= 0).
    static uint32_t spotFaces(const glm::vec3& axis, float outerDegrees);
    // Every face's bit: a point light's, or a spot's whose cone reaches all six.
    static constexpr uint32_t kAllPointFaces = (1u << kPointFaces) - 1u;
    // Degrees past the outer cone a face still counts as reached (the shaders' taps near the cone's edge).
    static constexpr float kSpotFaceSlackDegrees = 2.0f;

    // Face `face`'s view-projection for a point light at lightPos, depth 0..1 out to range,
    // kPointFaceMargin texels of a tileResolution tile wider than 90 degrees on each side.
    static glm::mat4 pointFaceViewProj(const glm::vec3& lightPos, uint32_t face, float range, uint32_t tileResolution);

    // Tiles across the map for `tiles` tiles: the smallest square grid that holds them.
    static uint32_t gridFor(uint32_t tiles);

    // Texels across one tile for `tiles` tiles when each may be `baseTile`:
    // baseTile, or smaller so the whole map stays within kMaxResolution.
    static uint32_t tileResolutionFor(uint32_t baseTile, uint32_t tiles);

    // One tile per cascade of each view (views x kCascades), in the
    // smallest square grid that holds them (gridFor); each tile is as
    // big as the constructor's resolution while the whole map stays
    // within kMaxResolution, smaller beyond that. Returns true when the
    // image was recreated, and then the descriptor set that samples it
    // must be written again.
    // (Each backend makes the image: engine/src/backends/render/vulkan/VulkanShadowMap.h.)
    virtual bool setTiles(uint32_t tiles) = 0;
    // The tile size the map grows to while it has room (EngineSettings'
    // shadowResolution). Takes effect at the next setTiles().
    void setBaseTileResolution(uint32_t texels) { m_baseTile = texels; }
    uint32_t tiles() const { return m_grid * m_grid; } // tiles in the map now
    // Where tile `tile` is in the map: x, y (top left) and width, height
    // in 0..1 texture coordinates.
    glm::vec4 tileRect(uint32_t tile) const;
    uint32_t resolution() const { return m_resolution; }   // the whole map, in texels
    uint32_t tileResolution() const { return m_tile; }     // one tile (one view's shadows)

protected:
    explicit ShadowMap(uint32_t resolution) : m_baseTile(resolution), m_tile(resolution), m_resolution(resolution) {} // a backend's: one tile of `resolution` texels to start

    uint32_t m_baseTile;   // texels across a tile when the map has room (the constructor's resolution)
    uint32_t m_tile;       // texels across one tile (one cascade of one view)
    uint32_t m_grid = 1;   // tiles across (ShadowMap::gridFor)
    uint32_t m_resolution; // texels across the whole map: m_tile * m_grid
};

} // namespace khy
