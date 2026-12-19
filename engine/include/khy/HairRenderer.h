#pragma once

#include "khy/HairCards.h"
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
    // G895: the level-of-detail chain past the strands (khy/HairCards.h): cards, then a solid shell, as the hair gets
    // small on screen. On by default; HairDrawLod::enabled false (or KHY_HAIR_CARDS=0) draws strands at every size (as
    // before). Changing enabled or the card width bakes the cards again. Until called, the renderer follows the app's
    // Application::hairDrawLod (the editor's "Far away (all hair)"); once called, this head keeps its own.
    void setDrawLod(const HairDrawLod& lod);
    // Follow the app's Application::hairDrawLod again (undoes setDrawLod).
    void useAppDrawLod();
    // The chain's settings now.
    const HairDrawLod& drawLod() const { return m_lod; }
    // What the last draw() drew of each level (strands' width share, cards, shell).
    const HairLodMix& lodMix() const { return m_mix; }
    // The cards' bake (texture size, variants): bakes them again.
    void setCardBake(const HairCardBake& bake);
    // The cards' bake settings.
    const HairCardBake& cardBake() const { return m_bake; }
    // The last bake (tests, the editor's numbers): sizes, covered texels, the card width.
    const HairCardTextures& cards() const { return m_cards; }
    // The hair's height on screen (px) at the last draw(): what the chain goes by.
    float screenHeight() const { return m_screenPixels; }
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
        // G895: the cards' textures for this frame (set 3 of the card pipeline), and which bake they hold.
        rhi::BindGroup cardSet{};
        uint64_t cardsWritten = 0;
    };
    // The descriptor set layout and pipelines, shared by every HairRenderer
    // of an application (compiling them per head took about 20 ms each).
    struct Shared;
    void prepare(uint32_t frame);                            // that frame's buffer: grown and filled when the hair changed
    uint32_t vertexCount() const;                            // what draw() draws: 6 per segment of each drawn hair
    void chooseDetail(float pixel, const glm::vec3& camera); // every n-th hair for how big the head is on screen and setDetail
    [[nodiscard]] bool ready() const;                        // compute() has built this frame's points at this detail
    void drawGl(const RenderContext& ctx); // the GL tier: ribbons built on the CPU (G820)
    // G895: takes `lod` (clamped; KHY_HAIR_CARDS=0 keeps it off) and bakes again when that changes the cards.
    void applyLod(const HairDrawLod& lod);
    // G895: bakes the cards from m_desc (bakeHairCards) and uploads them.
    void bakeCards();
    // G895: the cards' textures from m_cards.
    void uploadCards();
    // G895: the hair's height on screen (px) seen from `camera`, `pixel` the size of a pixel 1 m away.
    float screenPixels(float pixel, const glm::vec3& camera) const;
    // G895: the cards (and the shell) for this frame's mix.
    void drawCards(const RenderContext& ctx);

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
    // G895: the far-away chain's settings in use (the app's, or this head's own after setDrawLod).
    HairDrawLod m_lod;
    // True once setDrawLod was called: the app's settings no longer apply to this head.
    bool m_ownLod = false;
    // The Application::hairDrawLodVersion last taken (update() checks it).
    uint64_t m_appLodSeen = 0;
    // KHY_HAIR_CARDS=0: the chain stays off whatever the settings say.
    bool m_cardsOff = false;
    // The cards' bake settings (setCardBake).
    HairCardBake m_bake;
    // What the last draw() drew of each level.
    HairLodMix m_mix;
    // The last bake, on the CPU.
    HairCardTextures m_cards;
    // The style as last built: what the cards are baked from.
    HairDesc m_desc;
    // The baked surface and flow textures on the GPU.
    std::unique_ptr<rhi::Texture> m_cardSurface, m_cardFlow;
    // Counts the bakes uploaded (FrameData::cardsWritten).
    uint64_t m_cardsVersion = 0;
    // The hair's height on screen at the last draw() (px).
    float m_screenPixels = 0.0f;
    // Segments per card (twice the guide's).
    uint32_t m_cardSegments = 0;
};

} // namespace khy
