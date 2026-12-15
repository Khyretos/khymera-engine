#pragma once

#include "khy/HairStrands.h"
#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/Renderer.h"
#include "khy/rhi/Device.h"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace khy {

class Application;
class DynamicMeshRenderer;

// Draws a head of hair on the GPU (docs/HAIR.md): each frame only the
// simulated guide strands are uploaded (RigidWorld::hairPositions, a few
// kilobytes); a compute pass (engine/shaders/hair_points.comp) builds every drawn
// hair's points around them once, and the vertex shaders (hair.vert,
// hair_shadow.vert) make each a camera-facing ribbon. hair.frag shades it
// as a round fibre with two highlights. It casts shadows too.
//
//   HairRenderer hair(app);
//   hair.build(desc);                                    // once, and when the style changes
//   world.hairPositions(id, guides);                     // every frame, after world.step
//   hair.update(guides, headMatrix);
//   hair.compute(ctx);                                   // in Module::onCompute()
//   hair.draw(ctx);  hair.drawShadow(shadowCtx);         // in render() / renderShadow()
//
// While a frame may still draw it, destroy it through renderer().retire()
// (as the cloth demo does when it changes scene).
//
// The GL tier has no compute shaders and no storage buffers (G820): there
// draw() builds the same hairs on the CPU (HairStrands::ribbons) from the
// guides update() was given, and draws them as a lit mesh
// (DynamicMeshRenderer), lit as a ribbon rather than a round fibre; no
// hair shadows there.
class HairRenderer {
public:
    explicit HairRenderer(Application& app); // shares its pipelines with the app's other heads; no pipelines on the GL tier (CPU ribbons, G820)
    ~HairRenderer();
    HairRenderer(const HairRenderer&) = delete;
    HairRenderer& operator=(const HairRenderer&) = delete;

    // Makes the hair from its description.
    void build(const HairDesc& desc);
    // Updates the guide strands and the head's place.
    void update(const std::vector<glm::vec3>& guides, const glm::mat4& head);
    // Builds the hairs' points for this frame (before any render pass:
    // Module::onCompute). Nothing is drawn until it has run once.
    void compute(rhi::CommandList& list);
    // The same, for a game's Module::onCompute.
    void compute(const ComputeContext& ctx) { compute(*ctx.list); }
    // At most this share of the hairs drawn (0.05 .. 1, default 1), each
    // wider so the hair stays as full: for slower GPUs and phones. Far
    // away heads draw fewer by themselves (level of detail).
    void setDetail(float detail);
    float detail() const { return m_detail; } // (see setDetail)
    // 0..1 (HairStyle::volume, set with RigidWorld::setHairVolume): the
    // drawn hairs rise off the scalp and fan out from their guides towards
    // the tips, up to twice as wide, so the hair looks fuller (the guides
    // are pushed apart too). HairStrands::setVolume.
    void setVolume(float volume) { m_strands.setVolume(volume); }
    float volume() const { return m_strands.volume(); } // (see setVolume)
    // Draws the hairs compute() built (nothing before it has run); fewer far away (level of detail).
    void draw(const RenderContext& ctx);
    // Draws them into a shadow map: per sun cascade only when worth it (shadowWorthDrawing), with shadowLod.
    void drawShadow(const ShadowRenderContext& ctx, const glm::vec3& towardsLight);
    static constexpr float kMinShadowTexels = 8.0f; // shadowWorthDrawing's least width in texels
    // PF6: whether hair inside this sphere is worth drawing into a sun shadow tile (lightViewProj, an
    // orthographic cascade of tileResolution texels): false when the light can't see it, or when it spans
    // fewer than kMinShadowTexels texels there (the head's own mesh already casts that blob). drawShadow
    // uses it per cascade, so far cascades usually skip hair.
    static bool shadowWorthDrawing(const glm::mat4& lightViewProj, uint32_t tileResolution, const glm::vec3& centre, float radius);
    // PF6 hair shadow LOD: what drawShadow draws into one sun cascade. Strand ribbons narrower than a shadow texel
    // only cast where they happen to cover a texel's centre, so k of them, w texels wide, darken k * w of the texels
    // they cross on average: every k-th strand drawn k times wider darkens the same share (coverage kept). Where
    // the hairs overlap more than ShadowLodTarget's density, more of them add nothing to a depth-only map: every
    // k-th strand is dropped (TressFX's shadow LOD share, chosen per cascade). Along a strand, segments shorter
    // than a texel are joined (every n-th point; coils and plaits keep their width).
    struct ShadowLodInput {
        float texelsPerMetre = 0.0f; // the cascade (ShadowMap::texelsPerMetre)
        float ribbonWidth = 0.004f;  // m: a drawn hair's shadow ribbon, mean along the strand
        float strandLength = 0.0f;   // m
        int points = 2;              // points per hair (follicle to tip)
        size_t hairs = 0;            // hairs drawn
        float boundRadius = 0.0f;    // m: the hair's bounding sphere (radius + strand length)
        float coilRadius = 0.0f;     // m: HairStyle::coilRadius or plaitRadius, 0 for straight hair
        float coilTurns = 0.0f;      // HairStyle::coil, turns per metre of hair (0: a plait, or not known)
    };
    // shadowLod's answer for one cascade.
    struct ShadowLod {
        uint32_t strandStep = 1; // every strandStep-th hair
        uint32_t pointStep = 1;  // every pointStep-th point along it
        float widthScale = 1.0f; // ribbons this much wider
    };
    // Graphics setting hairShadowDetail (Application::hairShadowDetail): 0 Full (every strand and point, as before
    // PF6), 1 Balanced, 2 Fast (half the density, segments two texels long; the default).
    static ShadowLod shadowLod(const ShadowLodInput& in, int detail);
    // The overlap density Balanced (1) and Fast (2) keep: a texel inside the hair is covered this many times over.
    static constexpr float kShadowDensity[3] = { 0.0f, 4.0f, 2.0f };
    // Strands drawShadow() put into shadow tiles since the last reset (tests, the PF6 sheet).
    uint64_t shadowStrandsDrawn() const { return m_shadowStrands; }
    // Shadow tiles drawShadow() drew and skipped since the last reset (tests, the PF6 sheet).
    uint32_t shadowTilesDrawn() const { return m_shadowDrawn; }
    uint32_t shadowTilesSkipped() const { return m_shadowSkipped; } // (see shadowTilesDrawn)
    size_t hairs() const { return m_strands.hairs(); }               // every hair the description makes
    // Hairs the last draw() drew: fewer than hairs() when the head is small
    // on screen (level of detail, docs/HAIR.md).
    size_t drawnHairs() const;
    const HairStrands& strands() const { return m_strands; } // the hairs' CPU side
    // The GL tier (G820): HairStrands::ribbons() vertices (normal = the hair's direction, uv = side -1..1, root 0..tip 1)
    // made ready for the lit mesh shader, which wants a surface normal and reads uv as glow: the normal turns across the
    // ribbon as a round fibre's would (hair.frag), faces `camera`, the roots darker as hair.frag's occlusion makes them
    // (colours are sRGB), the uv cleared.
    static void glRibbonLook(std::vector<Vertex>& vertices, const glm::vec3& camera);

private:
    // One frame in flight's buffer of points for the shaders, and its bind group.
    struct FrameData {
        std::unique_ptr<rhi::Buffer> buffer;
        size_t capacity = 0; // bytes
        uint64_t version = 0;
        rhi::BindGroup set{};
        bool bound = false;
    };
    // The descriptor set layout and pipelines, shared by every HairRenderer
    // of an application (compiling them per head took about 20 ms each).
    struct Shared;
    void prepare(uint32_t frame);                            // that frame's buffer: grown and filled when the hair changed
    uint32_t vertexCount() const;                            // what draw() draws: 6 per segment of each drawn hair
    void chooseDetail(float pixel, const glm::vec3& camera); // every n-th hair for how big the head is on screen and setDetail
    [[nodiscard]] bool ready() const;                        // compute() has built this frame's points at this detail
    void drawGl(const RenderContext& ctx); // the GL tier: ribbons built on the CPU (G820)

    Application& m_app;
    HairStrands m_strands;
    std::unique_ptr<rhi::Buffer> m_hairBuffer;
    std::unique_ptr<rhi::Buffer> m_points; // every hair's built points (hair_points.comp), one set shared by the frames
    bool m_built = false;             // compute() has run since build()
    uint32_t m_builtStride = 0;       // the level of detail it built
    float m_detail = 1.0f;
    float m_lastPixel = 0.0f;         // from the last draw(), for the next compute()
    glm::vec3 m_lastCamera{0.0f};
    std::vector<float> m_frameBytes; // header + guides, as uploaded
    std::vector<glm::vec4> m_guideFrames; // scratch: the guides' frames (HairStrands::frames)
    uint64_t m_version = 0;
    glm::vec3 m_centre{0.0f};      // the guides' bounds, from update()
    float m_radius = 0.0f;
    float m_strandLength = 0.0f;   // a guide's mean length
    uint32_t m_shadowDrawn = 0, m_shadowSkipped = 0;
    uint64_t m_shadowStrands = 0;
    uint32_t m_stride = 1;         // level of detail: every m_stride-th hair is drawn
    FrameData m_frames[Renderer::kMaxFramesInFlight];
    std::shared_ptr<Shared> m_shared;
    // The GL tier (G820): the guides and head from update(), the ribbons built from them, drawn as a mesh.
    std::unique_ptr<DynamicMeshRenderer> m_glMesh;
    std::vector<glm::vec3> m_glGuides;
    glm::mat4 m_glHead{1.0f};
    std::vector<Vertex> m_glVertices;
    std::vector<uint32_t> m_glIndices;
    glm::vec3 m_glCamera{0.0f};
    bool m_glDirty = false;
};

} // namespace khy
