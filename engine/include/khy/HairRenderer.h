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
class HairRenderer {
public:
    explicit HairRenderer(Application& app);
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
    float detail() const { return m_detail; }
    // 0..1 (HairStyle::volume, set with RigidWorld::setHairVolume): the
    // drawn hairs rise off the scalp and fan out from their guides towards
    // the tips, up to twice as wide, so the hair looks fuller (the guides
    // are pushed apart too). HairStrands::setVolume.
    void setVolume(float volume) { m_strands.setVolume(volume); }
    float volume() const { return m_strands.volume(); }
    void draw(const RenderContext& ctx);
    void drawShadow(const ShadowRenderContext& ctx, const glm::vec3& towardsLight);
    static constexpr float kMinShadowTexels = 8.0f; // shadowWorthDrawing's least width in texels
    // PF6: whether hair inside this sphere is worth drawing into a sun shadow tile (lightViewProj, an
    // orthographic cascade of tileResolution texels): false when the light can't see it, or when it spans
    // fewer than kMinShadowTexels texels there (the head's own mesh already casts that blob). drawShadow
    // uses it per cascade, so far cascades usually skip hair.
    static bool shadowWorthDrawing(const glm::mat4& lightViewProj, uint32_t tileResolution, const glm::vec3& centre, float radius);
    static constexpr float kFullShadowTexels = 96.0f; // shadowStride: from this width in texels every strand casts
    // PF6 shadow LOD: draw every k-th strand (k = 1, 2, 4 or 8) into a sun cascade where the hair spans fewer than
    // kFullShadowTexels, 1/2, 1/4 of it; the shader widens the ribbons by sqrt(k). KHY_HAIR_SHADOW_LOD=0 draws all.
    static uint32_t shadowStride(const glm::mat4& lightViewProj, uint32_t tileResolution, float radius);
    // Strands drawShadow() put into shadow tiles since the last reset (tests, the PF6 sheet).
    uint64_t shadowStrandsDrawn() const { return m_shadowStrands; }
    // Shadow tiles drawShadow() drew and skipped since the last reset (tests, the PF6 sheet).
    uint32_t shadowTilesDrawn() const { return m_shadowDrawn; }
    uint32_t shadowTilesSkipped() const { return m_shadowSkipped; }
    size_t hairs() const { return m_strands.hairs(); }
    // Hairs the last draw() drew: fewer than hairs() when the head is small
    // on screen (level of detail, docs/HAIR.md).
    size_t drawnHairs() const;
    const HairStrands& strands() const { return m_strands; }

private:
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
    void prepare(uint32_t frame);
    uint32_t vertexCount() const;
    void chooseDetail(float pixel, const glm::vec3& camera);
    [[nodiscard]] bool ready() const;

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
};

} // namespace khy
