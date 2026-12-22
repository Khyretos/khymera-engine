#include "khy/Parse.h"
#include "khy/HairRenderer.h"

#include "khy/Application.h"
#include "ShaderFile.h"
#include "khy/Picking.h"
#include "khy/ShadowMap.h"
#include "khy/SphereImpostors.h"
#include "khy/Window.h"
#include "khy/rhi/Device.h"

#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <tuple>

namespace khy {

namespace {

// engine/shaders/hair_common.glsl's HairGpu (std430).
struct HairGpu {
    uint32_t guide, other, phaseBits, other2;
    glm::vec4 offset; // xyz, w = both blends (packUnorm2x16 bits)
    glm::vec4 color;  // rgb tint, a = length
    glm::vec4 coil;   // x = turns, y = phase, z = radius scale (plaits: rope.x), w = rope.y
};
static_assert(sizeof(HairGpu) == 64);

// engine/shaders/hair_common.glsl's Frame, before the guide points.
struct FrameHeader {
    glm::mat4 head;
    glm::vec4 counts, shape, rootColor, tipColor, look, coil, headSphere;
    glm::vec4 lift; // x = off the scalp (m), y = coils keep at least this share pulled straight, z = 1: waves in one plane
};
static_assert(sizeof(FrameHeader) == 192);

struct ShadowPush {
    glm::mat4 lightViewProj;
    glm::vec4 lightDir; // xyz towards the light, w = strand step
    glm::vec4 lod;      // x = point step, y = width scale
};

// hair.vert's push constants (G895): x = the strands' width share as the cards take over (1 = as before).
struct StrandPush {
    glm::vec4 fade;
};

// hair_card.vert / hair_card.frag's push constants (G895).
struct CardPush {
    glm::vec4 card;  // x = width (m), y = segments per card, z = variants in the atlas, w = mip levels
    glm::vec4 mixes; // x = cards (0 none .. 1 all their coverage), y = shell (0 cards .. 1 solid), z = coverage cut, w = guides
};
static_assert(sizeof(CardPush) == 32);

} // namespace

struct HairRenderer::Shared {
    std::unique_ptr<rhi::BindGroupLayout> group; // made by the RHI device (R1d)
    std::unique_ptr<Pipeline> pipeline, shadowPipeline;
    std::unique_ptr<rhi::ComputePipeline> points; // hair_points.comp
    // G895: the cards' two textures (set 3), and the card pipeline (hair_card.vert, hair_card.frag).
    std::unique_ptr<rhi::BindGroupLayout> cardGroup;
    std::unique_ptr<Pipeline> cardPipeline;
    explicit Shared(Application& app) {
        // The hairs, the frame (header, guides, frames), the built points.
        rhi::BindingLayout b[3];
        for (uint32_t i = 0; i < 3; ++i) b[i] = { i, rhi::BindingType::StorageBuffer, rhi::kVertex | rhi::kFragment | rhi::kCompute };
        group = app.gpu().createBindGroupLayout(b);
        const auto shader = app.gpu().createShaderModule(loadSpirv("shaders/hair_points.comp.spv"));
        const rhi::BindGroupLayout* layouts[] = { group.get() };
        points = app.gpu().createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(uint32_t), .constants = {} });
        PipelineConfig c;
        c.useVertexInput = false;       // hair.vert builds every vertex from the buffers
        c.cullMode = rhi::CullMode::None; // ribbons face the camera, either winding
        c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), group.get() };
        c.pushConstantRange = { rhi::kVertex, 0, sizeof(StrandPush) };
        pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/hair.vert.spv", "shaders/hair.frag.spv", c);
        const rhi::BindingLayout cardBindings[2] = { { 0, rhi::BindingType::Texture, rhi::kFragment }, { 1, rhi::BindingType::Texture, rhi::kFragment } };
        cardGroup = app.gpu().createBindGroupLayout(cardBindings);
        PipelineConfig k;
        k.useVertexInput = false;        // hair_card.vert builds every vertex from the guide points
        k.cullMode = rhi::CullMode::None; // a card is seen from both sides
        k.fullRateShading = true;        // it cuts by coverage (sample mask or discard)
        k.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), group.get(), cardGroup.get() };
        k.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(CardPush) };
        cardPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/hair_card.vert.spv", "shaders/hair_card.frag.spv", k);
        PipelineConfig s = ShadowMap::casterConfig();
        s.useVertexInput = false;
        s.cullMode = rhi::CullMode::None;
        s.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPush) };
        s.bindGroupLayouts = { group.get() };
        shadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/hair_shadow.vert.spv", "shaders/shadow.frag.spv", s);
    }
    ~Shared() = default;
    Shared(const Shared&) = delete;
    Shared& operator=(const Shared&) = delete;
};

HairRenderer::HairRenderer(Application& app) : m_app(app) {
    // The GL tier (and browsers) has no compute shaders, which build the strands' points: there the CPU builds the same
    // hairs as ribbons and draws them as a lit mesh (drawGl, G820: jiggle_demo was bald on GL).
    if (app.glTier()) {
        m_glMesh = std::make_unique<DynamicMeshRenderer>(app);
        return;
    }
    {
        static std::mutex lock;
        static std::map<std::tuple<Application*, uint64_t, uint64_t>, std::weak_ptr<Shared>> cache;
        const std::lock_guard<std::mutex> hold(lock);
        std::weak_ptr<Shared>& slot = cache[{ &app, app.scenePass().handle, app.shadowPass().handle }];
        m_shared = slot.lock();
        if (!m_shared) {
            m_shared = std::make_shared<Shared>(app);
            slot = m_shared;
        }
    }
    for (FrameData& f : m_frames) {
        f.set = m_app.gpu().createBindGroup(*m_shared->group);
        f.cardSet = m_app.gpu().createBindGroup(*m_shared->cardGroup);
    }
    // KHY_HAIR_CARDS=0 (A/B runs): strands at every size, as before G895.
    if (const char* v = std::getenv("KHY_HAIR_CARDS"); v && v[0] == '0') m_cardsOff = true;
    m_appLodSeen = app.hairDrawLodVersion();
    applyLod(app.hairDrawLod()); // nothing is built yet: no bake
}

HairRenderer::~HairRenderer() {
    for (FrameData& frame : m_frames) {
        frame.buffer.reset();
        if (frame.set.handle) m_app.gpu().releaseBindGroup(frame.set);
        if (frame.cardSet.handle) m_app.gpu().releaseBindGroup(frame.cardSet);
    }
    m_hairBuffer.reset();
    m_points.reset();
    m_cardSurface.reset();
    m_cardFlow.reset();
}

void HairRenderer::build(const HairDesc& desc) {
    m_strands.build(desc);
    std::vector<HairGpu> gpu;
    gpu.reserve(m_strands.hairs());
    for (const HairStrands::Hair& h : m_strands.list()) {
        HairGpu g{};
        g.guide = h.guide;
        g.other = h.other;
        std::memcpy(&g.phaseBits, &h.phase, sizeof(float));
        g.other2 = h.other2;
        const uint32_t blends = glm::packUnorm2x16(glm::vec2(h.blend, h.blend2));
        float blendBits = 0.0f;
        std::memcpy(&blendBits, &blends, sizeof(float));
        g.offset = glm::vec4(h.offset, blendBits);
        g.color = glm::vec4(h.color, h.length);
        g.coil = glm::vec4(h.coilTurns, h.coilPhase, desc.style.plait > 0 ? h.rope.x : h.coilScale, h.rope.y);
        gpu.push_back(g);
    }
    if (!m_shared) { // the GL tier: drawGl() builds the ribbons from the next guides
        m_glGuides.clear();
        m_glDirty = true;
        return;
    }
    if (gpu.empty()) gpu.push_back(HairGpu{}); // a buffer can't be empty
    // The old buffer may still be read by a frame in flight: the renderer
    // frees it once those frames are done.
    if (m_hairBuffer) m_app.renderer().retire(std::move(m_hairBuffer));
    m_hairBuffer = m_app.gpu().createBuffer({ gpu.size() * sizeof(HairGpu), rhi::kStorageBuffer, rhi::Memory::Device }, gpu.data());
    // Every hair's points, built each frame by compute() (16 bytes a point).
    if (m_points) m_app.renderer().retire(std::move(m_points));
    const size_t points = std::max<size_t>(gpu.size() * size_t(std::max(m_strands.pointsPerHair(), 2)), 1);
    m_points = m_app.gpu().createBuffer({ points * 16, rhi::kStorageBuffer, rhi::Memory::Device });
    m_built = false;
    for (FrameData& f : m_frames) f.bound = false;
    ++m_version;
    m_desc = desc;
    bakeCards();
}

void HairRenderer::bakeCards() {
    // G895: the cards, baked from this groom at its rest pose (a few ms on the CPU, once per build or bake change).
    m_cards = {};
    m_cardSegments = 0;
    if (m_lod.enabled && m_desc.style.plait <= 0 && m_strands.hairs() > 0) { // plaits keep their strands (a card can't show the weave)
        const std::vector<glm::vec3> rest = hairRestPose(m_desc);
        const float spacing = hairGuideSpacing(rest, m_strands.strandVertices());
        const float width = std::max(m_lod.cardWidth, 0.25f) * (spacing > 0.0f ? spacing : 0.02f);
        m_cards = bakeHairCards(m_strands, rest, m_desc.bindPose, m_bake, width);
        if (!m_cards.surface.empty()) m_cardSegments = uint32_t(std::max(m_strands.strandVertices() - 2, 1)) * 2u;
    }
    uploadCards();
}

void HairRenderer::uploadCards() {
    if (!m_shared) return;
    if (m_cardSurface) m_app.renderer().retire(std::move(m_cardSurface));
    if (m_cardFlow) m_app.renderer().retire(std::move(m_cardFlow));
    if (m_cards.surface.empty()) return;
    rhi::TextureDesc d;
    d.width = uint32_t(m_cards.width * m_cards.variants);
    d.height = uint32_t(m_cards.height);
    d.levels = uint32_t(m_cards.levels);
    d.format = rhi::TextureFormat::RGBA8; // data, not colour
    d.wrap = rhi::Wrap::Clamp;
    m_cardSurface = m_app.gpu().createTexture(d, m_cards.surface.data());
    m_cardFlow = m_app.gpu().createTexture(d, m_cards.flow.data());
    ++m_cardsVersion;
}

void HairRenderer::applyLod(const HairDrawLod& lod) {
    HairDrawLod next = lod;
    if (m_cardsOff) next.enabled = false;
    next.cardsBelow = std::max(next.cardsBelow, 0.0f);
    next.shellBelow = std::clamp(next.shellBelow, 0.0f, next.cardsBelow);
    next.fade = std::clamp(next.fade, 0.0f, 1.0f);
    next.cardWidth = std::clamp(next.cardWidth, 0.25f, 8.0f);
    next.cardCut = std::clamp(next.cardCut, 0.02f, 0.98f);
    const bool rebake = next.enabled != m_lod.enabled || next.cardWidth != m_lod.cardWidth;
    m_lod = next;
    if (rebake && m_shared && m_hairBuffer) bakeCards(); // before the first build() there is nothing to bake
}

void HairRenderer::setDrawLod(const HairDrawLod& lod) {
    m_ownLod = true;
    applyLod(lod);
}

void HairRenderer::useAppDrawLod() {
    m_ownLod = false;
    m_appLodSeen = m_app.hairDrawLodVersion();
    applyLod(m_app.hairDrawLod());
}

void HairRenderer::setCardBake(const HairCardBake& bake) {
    m_bake = bake;
    m_bake.width = std::clamp(m_bake.width, 4, 256);
    m_bake.height = std::clamp(m_bake.height, 8, 1024);
    m_bake.variants = std::clamp(m_bake.variants, 1, 16);
    if (m_shared && m_hairBuffer) bakeCards();
}

void HairRenderer::update(const std::vector<glm::vec3>& guides, const glm::mat4& head) {
    // G895: the editor (or a game) changed the app-wide far-away settings: take them, baking before this frame draws.
    if (!m_ownLod && m_app.hairDrawLodVersion() != m_appLodSeen) {
        m_appLodSeen = m_app.hairDrawLodVersion();
        applyLod(m_app.hairDrawLod());
    }
    const HairStyle& st = m_strands.style();
    const size_t headerFloats = sizeof(FrameHeader) / sizeof(float);
    m_frameBytes.resize(headerFloats + guides.size() * 8); // the points, then their frames
    FrameHeader h;
    h.head = glm::mat4(glm::mat3(head));
    h.counts = glm::vec4(float(m_strands.pointsPerHair()), float(m_strands.strandVertices()), st.hairWidth, 0.0f);
    // Volume: the clump turned below zero, so the tips spread wider than the roots
    // (hair_common.glsl: offset x (1 - clump s)), and the hair lifted off the scalp.
    h.shape = glm::vec4(m_strands.drawnClump(), st.frizz, std::max(st.hairWidth * 3.0f, 0.004f), float(std::clamp(st.plait, 0, 3)));
    h.rootColor = glm::vec4(st.rootColor, 1.0f);
    h.tipColor = glm::vec4(st.tipColor, st.shine);
    h.look = glm::vec4(st.shift, 0.35f, float(m_stride), std::sqrt(float(m_stride)));
    h.headSphere = m_strands.headSphere(head);
    h.lift = glm::vec4(m_strands.drawnLift(), std::clamp(st.coilHold, 0.0f, 1.0f), st.helix ? 0.0f : 1.0f, 0.0f);
    const bool coils = st.plait > 0 || st.coil > 0.0f;
    h.coil = glm::vec4(st.plait > 0 ? st.plaitRadius : (st.coil > 0.0f ? st.coilRadius : 0.0f), st.zigzag,
                       1.0f / (1.0f - std::clamp(st.shrinkage, 0.0f, 0.9f)), float(guides.size()));
    std::memcpy(m_frameBytes.data(), &h, sizeof(h));
    // What draw() needs to judge how big the hair is on screen.
    glm::vec3 lo(1e30f), hi(-1e30f);
    float length = 0.0f;
    const size_t strand = size_t(std::max(m_strands.strandVertices(), 1));
    for (size_t i = 0; i < guides.size(); ++i) {
        lo = glm::min(lo, guides[i]);
        hi = glm::max(hi, guides[i]);
        if (i % strand != 0) length += glm::distance(guides[i], guides[i - 1]);
    }
    m_centre = guides.empty() ? glm::vec3(0.0f) : 0.5f * (lo + hi);
    m_radius = guides.empty() ? 0.0f : 0.5f * glm::distance(lo, hi);
    const size_t strands = guides.size() / strand; // whole strands of `strand` points
    m_strandLength = strands == 0 ? 0.0f : length / static_cast<float>(strands);
    float* p = m_frameBytes.data() + headerFloats;
    for (const glm::vec3& g : guides) {
        *p++ = g.x;
        *p++ = g.y;
        *p++ = g.z;
        *p++ = 1.0f;
    }
    // Which way the coils turn and how far they are pulled out.
    if (coils) m_strands.frames(guides, head, m_guideFrames);
    else m_guideFrames.assign(guides.size(), glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    std::memcpy(p, m_guideFrames.data(), m_guideFrames.size() * sizeof(glm::vec4));
    ++m_version;
    if (m_glMesh) { // the GL tier: drawGl() builds the ribbons from these
        m_glGuides = guides;
        m_glHead = head;
        m_glDirty = true;
    }
}

void HairRenderer::prepare(uint32_t frame) {
    FrameData& f = m_frames[frame];
    const size_t bytes = m_frameBytes.size() * sizeof(float);
    if (f.capacity < bytes) {
        f.capacity = bytes * 3 / 2 + 1024;
        f.buffer = m_app.gpu().createBuffer({ f.capacity, rhi::kStorageBuffer, rhi::Memory::Upload });
        f.bound = false;
        f.version = 0;
    }
    if (f.version != m_version) {
        f.buffer->upload(m_frameBytes.data(), bytes);
        f.version = m_version;
    }
    if (!f.bound) {
        const rhi::BindingWrite w[3] = { { .binding = 0, .buffer = m_hairBuffer->ref() },
                                         { .binding = 1, .buffer = f.buffer->ref() },
                                         { .binding = 2, .buffer = m_points->ref() } };
        m_app.gpu().writeBindGroup(f.set, *m_shared->group, w);
        f.bound = true;
    }
}

uint32_t HairRenderer::vertexCount() const {
    const int pts = m_strands.pointsPerHair();
    return pts < 2 ? 0u : uint32_t(drawnHairs()) * uint32_t(pts - 1) * 6u;
}

size_t HairRenderer::drawnHairs() const {
    return (m_strands.hairs() + m_stride - 1) / m_stride;
}

// Level of detail: far away, a head's hairs are ribbons a pixel wide
// piled dozens deep, and drawing them all costs vertex work nobody sees.
// Draw every stride-th hair instead (hairs are stored guide by guide, so
// every guide keeps its share), each wider by the stride's square root so
// the hair stays as full. Close up the stride is 1.
void HairRenderer::chooseDetail(float pixel, const glm::vec3& camera) {
    constexpr float kLayers = 24.0f; // how deep hairs may pile up before some are left out
    const float perPixel = pixel * std::max(glm::distance(camera, m_centre) - m_radius, 0.05f); // metres a pixel spans at the hair
    const float wide = std::max(m_strands.style().hairWidth, 0.75f * perPixel);
    const float area = 3.14159265f * std::max(m_radius * m_radius, 1e-6f);
    const float layers = float(m_strands.hairs()) * wide * m_strandLength / area;
    const uint32_t most = uint32_t(std::max<size_t>(m_strands.hairs() / std::max<size_t>(m_strands.guides(), 1), 1)); // every guide keeps one
    // setDetail: at most that share of the hairs, at any distance.
    const uint32_t least = uint32_t(std::lround(1.0f / std::clamp(m_detail, 0.05f, 1.0f)));
    const uint32_t stride = std::clamp(std::max(uint32_t(layers / kLayers), least), 1u, most);
    if (stride == m_stride) return;
    m_stride = stride;
    FrameHeader* h = reinterpret_cast<FrameHeader*>(m_frameBytes.data());
    h->look.z = float(m_stride);
    h->look.w = std::sqrt(float(m_stride));
    ++m_version;
}

void HairRenderer::compute(rhi::CommandList& list) {
    if (!m_hairBuffer || m_frameBytes.empty() || vertexCount() == 0) return;
    // G895: the strands are not drawn at this size (cards or the shell instead): their points are not needed.
    if (m_mix.strands <= 0.0f && m_cardSegments > 0 && m_cardSurface) {
        m_built = false;
        return;
    }
    // The level of detail as the last draw saw the camera (it has to be
    // settled before the points are built).
    if (m_lastPixel > 0.0f) {
        if (reinterpret_cast<const FrameHeader*>(m_frameBytes.data())->counts.w != m_lastPixel) {
            reinterpret_cast<FrameHeader*>(m_frameBytes.data())->counts.w = m_lastPixel;
            ++m_version;
        }
        chooseDetail(m_lastPixel, m_lastCamera);
    }
    const uint32_t frame = m_app.renderer().currentFrameIndex();
    prepare(frame);
    // After the last frame's passes read the points (on this queue, in
    // order), before this frame's do.
    list.barrier(rhi::kVertexRead, rhi::kComputeRead);
    list.bindComputePipeline(*m_shared->points);
    list.bindComputeGroups(*m_shared->points, 0, { &m_frames[frame].set, 1 });
    const uint32_t total = uint32_t(drawnHairs()) * uint32_t(m_strands.pointsPerHair());
    list.pushComputeConstants(*m_shared->points, 0, sizeof(total), &total);
    list.dispatch((total + 63) / 64, 1, 1);
    list.barrier(rhi::kComputeWrite, rhi::kVertexRead);
    m_built = true;
    m_builtStride = m_stride;
}

void HairRenderer::setDetail(float detail) { m_detail = std::clamp(detail, 0.05f, 1.0f); }

float HairRenderer::screenPixels(float pixel, const glm::vec3& camera) const {
    const float distance = std::max(glm::distance(camera, m_centre), 0.05f);
    return 2.0f * (m_radius + 0.5f * m_strandLength) / (std::max(pixel, 1e-7f) * distance);
}

void HairRenderer::draw(const RenderContext& ctx) {
    if (!m_shared) {
        drawGl(ctx);
        return;
    }
    // A pixel's size one metre from the camera, for the shader's minimum
    // width and the level of detail (compute() uses it next frame).
    const glm::uvec2 e = m_app.renderer().renderSize();
    m_lastPixel = 2.0f / (std::max(std::fabs(ctx.proj[1][1]), 1e-4f) * float(std::max(e.y, 1u)));
    m_lastCamera = ctx.cameraPos;
    // G895: which levels this size draws (compute() goes by it next frame too). Without baked cards, strands only.
    m_screenPixels = screenPixels(m_lastPixel, ctx.cameraPos);
    const bool cards = m_cardSegments > 0 && m_cardSurface && m_cardFlow;
    m_mix = cards ? hairLodMix(m_lod, m_screenPixels) : HairLodMix{};
    if (m_mix.cards > 0.0f) drawCards(ctx);
    if (m_mix.strands <= 0.0f || !ready()) return;
    prepare(ctx.frameIndex);
    m_shared->pipeline->bind(*ctx.list);
    const rhi::BindGroup groups[] = { ctx.lightingGroup, ctx.shadowMapGroup, m_frames[ctx.frameIndex].set };
    ctx.list->bindGroups(*m_shared->pipeline, 0, groups);
    const StrandPush push{ glm::vec4(m_mix.strands, 0.0f, 0.0f, 0.0f) };
    ctx.list->pushConstants(*m_shared->pipeline, rhi::kVertex, 0, sizeof(push), &push);
    ctx.list->draw(vertexCount(), 1, 0, 0);
}

void HairRenderer::glRibbonLook(std::vector<Vertex>& vertices, const glm::vec3& camera) {
    for (Vertex& v : vertices) {
        const glm::vec3 t = v.normal;
        const glm::vec3 view = camera - v.position;
        glm::vec3 facing = view - t * glm::dot(view, t);
        const float fl = glm::length(facing);
        facing = fl > 1e-9f ? facing / fl : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 across = glm::cross(t, facing);
        const float al = glm::length(across);
        across = al > 1e-9f ? across / al : glm::vec3(0.0f);
        v.normal = glm::normalize(facing * 0.7f + across * (0.7f * std::clamp(v.uv.x, -1.0f, 1.0f)));
        const float s = std::clamp(v.uv.y, 0.0f, 1.0f);
        const float k = std::clamp(s / 0.7f, 0.0f, 1.0f);
        const float occlusion = 0.45f + 0.55f * (k * k * (3.0f - 2.0f * k)); // smoothstep(0, 0.7, s)
        v.color *= std::pow(occlusion, 1.0f / 2.2f);                       // the colours are sRGB
        v.uv = glm::vec2(0.0f);
    }
}

void HairRenderer::drawGl(const RenderContext& ctx) {
    if (!m_glMesh || m_glGuides.empty() || m_strands.hairs() == 0) return;
    // Rebuilt when the guides moved or the camera did (the ribbons face it).
    if (m_glDirty || ctx.cameraPos != m_glCamera || m_glVertices.empty()) {
        int width = 0, height = 0;
        m_app.window().getFramebufferSize(width, height);
        const float pixel = 2.0f / (std::max(std::fabs(ctx.proj[1][1]), 1e-4f) * float(std::max(height, 1)));
        m_strands.ribbons(m_glGuides, m_glHead, ctx.cameraPos, pixel, m_glVertices, m_glIndices);
        glRibbonLook(m_glVertices, ctx.cameraPos);
        m_glMesh->upload(m_glVertices, m_glIndices);
        m_glCamera = ctx.cameraPos;
        m_glDirty = false;
    }
    m_glMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.55f);
}

void HairRenderer::drawCards(const RenderContext& ctx) {
    if (m_frameBytes.empty() || !m_hairBuffer) return;
    const size_t guides = m_strands.guides();
    if (guides == 0) return;
    prepare(ctx.frameIndex);
    FrameData& f = m_frames[ctx.frameIndex];
    if (f.cardsWritten != m_cardsVersion) {
        const rhi::BindingWrite w[2] = { { .binding = 0, .texture = m_cardSurface->ref() }, { .binding = 1, .texture = m_cardFlow->ref() } };
        m_app.gpu().writeBindGroup(f.cardSet, *m_shared->cardGroup, w);
        f.cardsWritten = m_cardsVersion;
    }
    m_shared->cardPipeline->bind(*ctx.list);
    const rhi::BindGroup groups[] = { ctx.lightingGroup, ctx.shadowMapGroup, f.set, f.cardSet };
    ctx.list->bindGroups(*m_shared->cardPipeline, 0, groups);
    const CardPush push{ glm::vec4(m_cards.cardWidth, float(m_cardSegments), float(m_cards.variants), float(m_cards.levels)),
                         glm::vec4(m_mix.cards, m_mix.shell, m_lod.cardCut, float(guides)) };
    ctx.list->pushConstants(*m_shared->cardPipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(push), &push);
    ctx.list->draw(uint32_t(guides) * m_cardSegments * 6u, 1, 0, 0);
}

bool HairRenderer::ready() const {
    // Only points compute() built this frame's way (never on the first
    // frame: nothing is built yet).
    return m_hairBuffer && !m_frameBytes.empty() && vertexCount() > 0 && m_built && m_builtStride == m_stride;
}

bool HairRenderer::shadowWorthDrawing(const glm::mat4& lightViewProj, uint32_t tileResolution, const glm::vec3& centre, float radius) {
    const glm::vec3 r(radius);
    if (!Frustum::fromViewProj(lightViewProj).intersectsAabb(centre - r, centre + r)) return false;
    // KHY_SHADOW_MIN_TEXELS=0 (A/B runs, as ModelModule's): every hair casts in every cascade.
    static const bool all = [] {
        const char* v = std::getenv("KHY_SHADOW_MIN_TEXELS");
        return v && khy::toDouble(v) <= 0.0;
    }();
    return all || 2.0f * radius * ShadowMap::texelsPerMetre(lightViewProj, tileResolution) >= kMinShadowTexels;
}

namespace {
// The largest power of two at most x, within 1 .. most.
uint32_t powerOfTwoAtMost(float x, uint32_t most) {
    uint32_t k = 1;
    while (k < most && float(k * 2) <= x) k *= 2;
    return k;
}
} // namespace

HairRenderer::ShadowLod HairRenderer::shadowLod(const ShadowLodInput& in, int detail) {
    ShadowLod lod;
    if (detail <= 0 || in.texelsPerMetre <= 0.0f || in.ribbonWidth <= 0.0f) return lod;
    detail = std::min(detail, 2);
    // Coverage: ribbons under a texel wide, k of them as one k times wider (at most a texel).
    const float wide = in.ribbonWidth * in.texelsPerMetre;
    const uint32_t cover = powerOfTwoAtMost(1.0f / wide, 32u);
    // Density: the ribbons' area over the hair's shadow (its bounding disc, so never more than it is); past
    // kShadowDensity layers deep, every k-th is enough. Widening above keeps the density as it was.
    float density = 0.0f;
    if (in.boundRadius > 0.0f)
        density = float(in.hairs) * in.strandLength * in.ribbonWidth / (3.14159265f * in.boundRadius * in.boundRadius);
    const uint32_t thin = powerOfTwoAtMost(density / kShadowDensity[detail], 64u / cover);
    lod.strandStep = cover * thin;
    lod.widthScale = float(cover);
    // Along the strand: segments at least a texel long (two for Fast), keeping two segments or more.
    const int segments = std::max(in.points - 1, 1);
    const float segmentTexels = in.strandLength / float(segments) * in.texelsPerMetre;
    if (segmentTexels > 0.0f) {
        const float want = detail == 2 ? 2.0f : 1.0f;
        lod.pointStep = powerOfTwoAtMost(want / segmentTexels, 8u);
        while (lod.pointStep > 1 && (segments + int(lod.pointStep) - 1) / int(lod.pointStep) < 2) lod.pointStep /= 2;
    }
    // A joined coil or plait: the straight chord alone is thinner than the hair it stands for. A plait (turns not
    // known) casts its whole width. A coil casts as much as the joined part of the helix did: its length over the
    // chord, at most the coil's width (the whole width made a solid band: Fast 7% darker on the coiled heads).
    if (lod.pointStep > 1 && in.coilRadius > 0.0f) {
        const float whole = 2.0f * in.coilRadius / in.ribbonWidth;
        float keep = whole;
        if (in.coilTurns > 0.0f) {
            const float turn = 1.0f / in.coilTurns;                       // m of hair per turn
            const float around = 2.0f * 3.14159265f * in.coilRadius;
            const float pitch = std::sqrt(std::max(turn * turn - around * around, 0.0f)); // m along the axis per turn
            const float arc = in.strandLength / float(segments) * float(lod.pointStep);
            const float angle = 2.0f * 3.14159265f * arc / turn;
            const float across = 2.0f * in.coilRadius * std::sin(0.5f * std::fmod(angle, 2.0f * 3.14159265f));
            const float along = pitch * arc / turn;
            const float chord = std::sqrt(across * across + along * along);
            keep = chord > 0.0f ? std::min(float(cover) * arc / chord, whole) : whole;
        }
        lod.widthScale = std::max(lod.widthScale, keep);
    }
    return lod;
}

void HairRenderer::drawShadow(const ShadowRenderContext& ctx, const glm::vec3& towardsLight) {
    // G895: only the strands cast; once cards stand in for them the head is small, and its own mesh casts that blob.
    if (!ready() || m_mix.strands <= 0.0f) return;
    // PF6: sun cascades only (a point light's faces are perspective); radius + strand length covers the
    // volume's fan-out at the tips.
    if (ctx.pointLight < 0 && !shadowWorthDrawing(ctx.lightViewProj, m_app.shadowMap().tileResolution(), m_centre, m_radius + m_strandLength)) {
        ++m_shadowSkipped;
        return;
    }
    ++m_shadowDrawn;
    // PF6: shadow LOD (shadowLod), sun cascades only: a point light's faces are perspective.
    const int points = std::max(m_strands.pointsPerHair(), 2);
    const size_t hairs = drawnHairs();
    ShadowLod lod;
    if (ctx.pointLight < 0) {
        // KHY_HAIR_SHADOW_LOD=0/1/2 (A/B runs): Full, Balanced or Fast whatever the setting says.
        static const int forced = [] {
            const char* v = std::getenv("KHY_HAIR_SHADOW_LOD");
            return v && *v ? std::clamp(khy::toInt(v), 0, 2) : -1;
        }();
        const HairStyle& st = m_strands.style();
        ShadowLodInput in;
        in.texelsPerMetre = ShadowMap::texelsPerMetre(ctx.lightViewProj, m_app.shadowMap().tileResolution());
        // hair_shadow.vert: shape.z x look.w, tapering to 0.4 at the tip (0.7 on average).
        in.ribbonWidth = std::max(st.hairWidth * 3.0f, 0.004f) * std::sqrt(float(m_stride)) * 0.7f;
        in.strandLength = m_strandLength;
        in.points = points;
        in.hairs = hairs;
        in.boundRadius = m_radius + m_strandLength;
        in.coilRadius = st.plait > 0 ? st.plaitRadius : (st.coil > 0.0f ? st.coilRadius : 0.0f);
        in.coilTurns = st.plait > 0 ? 0.0f : st.coil;
        lod = shadowLod(in, forced >= 0 ? forced : m_app.hairShadowDetail());
    }
    const uint32_t segments = (uint32_t(points - 1) + lod.pointStep - 1) / lod.pointStep;
    const uint32_t perHair = segments * 6u;
    const uint32_t drawn = std::max<uint32_t>(1u, uint32_t(hairs) / lod.strandStep);
    m_shadowStrands += drawn;
    const ShadowSplit split(m_app, ctx, "hair");
    if (ctx.pointLight < 0) m_app.countHairShadow(drawn, uint64_t(drawn) * segments, uint64_t(hairs) * uint64_t(points - 1));
    prepare(ctx.frameIndex);
    m_shared->shadowPipeline->bind(*ctx.list);
    ctx.list->bindGroups(*m_shared->shadowPipeline, 0, { &m_frames[ctx.frameIndex].set, 1 });
    ShadowPush pc{ ctx.lightViewProj, glm::vec4(glm::normalize(towardsLight), float(lod.strandStep)), glm::vec4(float(lod.pointStep), lod.widthScale, 0.0f, 0.0f) };
    ctx.list->pushConstants(*m_shared->shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
    ctx.list->draw(drawn * perHair, 1, 0, 0);
}

} // namespace khy
