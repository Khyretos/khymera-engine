#include "khy/ParticleEffects.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/GlFrame.h"
#include "khy/Log.h"
#include "ShaderFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace khy {

namespace {
// G832: smoke fades where a puff meets a wall or the ground (effect_smoke.frag, the behind image); KHY_SOFT_SMOKE=0
// turns that off in the shader and stops smoke wishing for the behind image (the hard edge again, for a before/after
// on one build).
bool softSmokeOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_SOFT_SMOKE");
        return !(v != nullptr && v[0] == '0');
    }();
    return on;
}
// G832 r3: a glow fades where its card meets the scene too (effect_glow.frag); KHY_SOFT_GLOW=0 turns it off in the
// shader and stops big glows wishing for the behind image. A glow this big (m at birth) wishes for it: a flash.
constexpr float kSoftGlowRadius = 0.3f;
bool softGlowOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_SOFT_GLOW");
        return !(v != nullptr && v[0] == '0');
    }();
    return on;
}
} // namespace

struct ParticleEffects::GpuSide {
    // One kind's GPU particles: the ring of slots, the CPU's copy of every
    // record, and per frame in flight its own buffer, written only while
    // that frame is recorded (its last use has finished), so no frame the
    // GPU is still drawing is ever written.
    struct GpuKind {
        GpuParticleRing ring;
        std::vector<GpuParticle> records;
        std::vector<uint32_t> pending[Renderer::kMaxFramesInFlight]; // slots this frame's buffer hasn't had yet
        std::unique_ptr<rhi::Buffer> buffers[Renderer::kMaxFramesInFlight];
        size_t bufferSlots[Renderer::kMaxFramesInFlight] = {};
        rhi::BindGroup sets[Renderer::kMaxFramesInFlight] = {};
        rhi::BufferRef setBuffers[Renderer::kMaxFramesInFlight][3] = {}; // what each set points at now (records, state, order)
        // ENG-F11: the stepped particles' state, one per slot, kept between frames.
        std::unique_ptr<rhi::Buffer> state;
        size_t stateSlots = 0;
        bool stepped = false; // any particle of this kind was stepped since the last clear()
        rhi::BindGroup stepSets[Renderer::kMaxFramesInFlight] = {};
        bool trails = false;  // any particle of this kind has a trail
        // ENG-F11: the back-to-front order (effect_sort.comp): (distance, slot) pairs, a power of two of them.
        std::unique_ptr<rhi::Buffer> pairs;
        size_t pairSlots = 0;
        bool sorted = false;  // this frame's draw follows the order
        rhi::BindGroup sortSets[Renderer::kMaxFramesInFlight] = {};
        // KHY_PARTICLE_SORT_CHECK=1: each frame's order read back and checked when that frame comes round again.
        std::unique_ptr<rhi::Buffer> checks[Renderer::kMaxFramesInFlight];
        uint32_t checkPairs[Renderer::kMaxFramesInFlight] = {};
        uint32_t checkSlots[Renderer::kMaxFramesInFlight] = {};
    };
    GpuKind m_gpu[kKindCount];
    // ENG-F11: the step's pipeline (single-sampled depth, multisampled), its sets' layout, its per-frame
    // uniforms, a one-slot state for kinds with none and a 1x1 depth for frames with none.
    std::unique_ptr<rhi::BindGroupLayout> m_stepSetLayout;
    std::unique_ptr<rhi::ComputePipeline> m_stepPipelines[2];
    std::unique_ptr<rhi::Buffer> m_stepFrames[Renderer::kMaxFramesInFlight];
    std::unique_ptr<rhi::Buffer> m_noState;
    std::unique_ptr<rhi::Texture> m_noDepth;
    std::unique_ptr<rhi::Sampler> m_nearest;
    std::unique_ptr<rhi::BindGroupLayout> m_sortSetLayout;
    std::unique_ptr<rhi::ComputePipeline> m_sortPipeline;
};

ParticleEffects::ParticleEffects(Application& app, size_t maxParticles) : m_app(app), m_sim(maxParticles), m_side(std::make_unique<GpuSide>()) {
    const char* cpu = std::getenv("KHY_PARTICLES_CPU");
    // The GL tier has no compute: every particle is the CPU's there (docs/plans/rhi.md R2).
    m_sim.setGpuBorn(!app.glTier() && (!cpu || std::strcmp(cpu, "0") == 0));
    const char* sort = std::getenv("KHY_PARTICLE_SORT");
    m_sortGpu = !app.glTier() && (!sort || std::strcmp(sort, "0") != 0);
    const char* check = std::getenv("KHY_PARTICLE_SORT_CHECK");
    m_sortCheck = check && std::strcmp(check, "1") == 0;
    m_app.addFrameCompute(this, [this](const ComputeContext& ctx) { step(*ctx.list); });
    // The editor's scene tree lists every pool, whoever made it (khy/EditorWatch.h).
    if constexpr (dev::kEnabled) editor::watch::addPool(this, &m_sim);
}

// One pipeline per kind, made the first time that kind is drawn (a game
// with only smoke and sparks never builds the others, nor needs their
// shaders). Smoke and flakes are see-through (premultiplied alpha);
// sparks, glows and rings are light added onto the image.
Pipeline& ParticleEffects::pipeline(Kind kind) {
    std::unique_ptr<Pipeline>& made = m_pipelines[static_cast<int>(kind)];
    if (made) return *made;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.depthWriteEnable = false; // see-through: tested against the scene, never hides what's behind
    config.blendEnable = true;
    config.customVertexBindings = { { 0, sizeof(GpuInstance), true } };
    config.customVertexAttributes = {
        { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, center)) },
        { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, color)) },
        { 2, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(GpuInstance, params)) },
        { 3, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, velocity)) },
        { 5, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(GpuInstance, extra)) },
    };
    config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout() };
    const bool light = kind == Kind::Spark || kind == Kind::Glow || kind == Kind::Ring;
    if (light) {
        config.customColorBlend = true; // light added onto the image
        config.srcColorBlendFactor = rhi::BlendFactor::One;
        // Task 203: glows write alpha 0 (pure light); a tongue of flame a little alpha, so a bright sky
        // behind it doesn't wash its colour out (effect_glow.frag).
        config.dstColorBlendFactor = kind == Kind::Glow ? rhi::BlendFactor::OneMinusSrcAlpha : rhi::BlendFactor::One;
    } else {
        config.premultipliedAlpha = true;
    }
    static const char* const kFragments[kKindCount] = { "shaders/effect_smoke.frag.spv", "shaders/effect_spark.frag.spv",
                                                         "shaders/effect_glow.frag.spv", "shaders/effect_flake.frag.spv",
                                                         "shaders/effect_ring.frag.spv" };
    const bool gl = m_app.glTier();
    if (kind == Kind::Smoke && !gl) config.fragmentConstants = { softSmokeOn() ? 1u : 0u }; // G832 r2 (GL: no fade there)
    if (kind == Kind::Glow && !gl) config.fragmentConstants = { softGlowOn() ? 1u : 0u };   // G832 r3
    made = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), tierShader(gl, "shaders/effect.vert.spv"),
                                      tierShader(gl, kFragments[static_cast<int>(kind)]), config);
    return *made;
}

// Like DynamicMeshRenderer: an owner that drops one mid-game hands it to
// renderer().retire(); at shutdown the device is idle first.
ParticleEffects::~ParticleEffects() {
    if constexpr (dev::kEnabled) editor::watch::removePool(this);
    m_app.removeFrameCompute(this);
    if (m_app.glTier()) return; // nothing of the GPU's was made there
    if (m_wantDepth) m_app.wantSceneDepth(this, false);
    if (m_wantBehind) m_app.wantSceneBehind(this, false);
    rhi::Device& gpu = m_app.gpu();
    if (m_side->m_stepSetLayout || m_side->m_sortSetLayout) gpu.waitIdle(); // the step's and sort's buffers and pipelines may still be in use
    for (const GpuSide::GpuKind& g : m_side->m_gpu)
        for (const rhi::BindGroup* sets : { g.sets, g.stepSets, g.sortSets })
            for (uint32_t f = 0; f < Renderer::kMaxFramesInFlight; ++f)
                if (sets[f]) gpu.releaseBindGroup(sets[f]);
}

void ParticleEffects::clear() {
    m_sim.clear();
    for (GpuSide::GpuKind& g : m_side->m_gpu) {
        g.ring.clear(); // every slot dead: drawn as nothing
        g.stepped = false;
        g.trails = false;
    }
}

size_t ParticleEffects::count() const {
    size_t n = m_sim.count();
    for (const GpuSide::GpuKind& g : m_side->m_gpu) n += g.ring.alive(m_sim.time());
    return n;
}

// The GPU particles born since the last frame, each into its kind's ring:
// recorded once here, then written into each frame's buffer once.
void ParticleEffects::takeBorn() {
    m_sim.takeBorn(m_born);
    for (const ParticleSim::Born& b : m_born) {
        const Particle& p = b.particle;
        GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(p.kind)];
        const uint32_t slot = g.ring.allocate(m_sim.time(), b.time + p.life);
        if (g.records.size() < g.ring.capacity()) g.records.resize(g.ring.capacity());
        const float kindExtra = p.kind == Kind::Flake ? static_cast<float>(p.shape) : (p.flat ? 1.0f : 0.0f);
        g.records[slot] = GpuParticle{ glm::vec4(p.position, b.time),
                                       glm::vec4(p.velocity, p.life),
                                       glm::vec4(p.color, p.opacity),
                                       glm::vec4(p.colorEnd, kindExtra),
                                       glm::vec4(p.drag, p.rise, p.growth, p.spin),
                                       glm::vec4(p.radius, p.kind == Kind::Ring ? p.thickness : p.stretch, p.flutter, p.floor),
                                       glm::vec4(p.angle, p.flipAngle, p.flip, p.seed),
                                       glm::vec4(p.origin, p.vortex),
                                       glm::vec4(p.attract, p.turbulence, p.turbulenceSize, 0.0f),
                                       glm::vec4(p.trail, p.trailWidth, 0.0f, 0.0f) };
        // ENG-F11: stepped each frame when its motion has no closed form; colliding with the last frame's depth.
        const bool stepped = p.attract != 0.0f || p.turbulence != 0.0f || p.collide;
        g.records[slot].step.w = (stepped ? 1.0f : 0.0f) + (p.collide ? 2.0f : 0.0f) + (p.trail > 0.0f ? 4.0f : 0.0f);
        g.stepped = g.stepped || stepped;
        g.trails = g.trails || p.trail > 0.0f;
        if (p.collide && !m_wantDepth) {
            m_wantDepth = true;
            m_app.wantSceneDepth(this, true);
        }
        for (std::vector<uint32_t>& pending : g.pending) pending.push_back(slot);
    }
}

Pipeline& ParticleEffects::gpuPipeline(Kind kind) {
    std::unique_ptr<Pipeline>& made = m_gpuPipelines[static_cast<int>(kind)];
    if (made) return *made;
    if (!m_gpuSetLayout) {
        // The records, the stepped particles' state and the back-to-front order (ENG-F11).
        const rhi::BindingLayout b[3] = { { 0, rhi::BindingType::StorageBuffer, rhi::kVertex },
                                          { 1, rhi::BindingType::StorageBuffer, rhi::kVertex },
                                          { 2, rhi::BindingType::StorageBuffer, rhi::kVertex } };
        m_gpuSetLayout = m_app.gpu().createBindGroupLayout(b);
    }
    // The CPU pipeline's state and fragment shader, with the GPU's vertex stage.
    PipelineConfig config;
    config.useVertexInput = false;
    config.cullMode = rhi::CullMode::None;
    config.depthWriteEnable = false;
    config.blendEnable = true;
    config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout(), m_gpuSetLayout.get() };
    config.pushConstantRange = { rhi::kVertex, 0, 2 * sizeof(glm::vec4) };
    if (kind == Kind::Spark || kind == Kind::Glow || kind == Kind::Ring) {
        config.customColorBlend = true;
        config.srcColorBlendFactor = rhi::BlendFactor::One;
        config.dstColorBlendFactor = kind == Kind::Glow ? rhi::BlendFactor::OneMinusSrcAlpha : rhi::BlendFactor::One; // as pipeline()
    } else {
        config.premultipliedAlpha = true;
    }
    static const char* const kFragments[kKindCount] = { "shaders/effect_smoke.frag.spv", "shaders/effect_spark.frag.spv",
                                                         "shaders/effect_glow.frag.spv", "shaders/effect_flake.frag.spv",
                                                         "shaders/effect_ring.frag.spv" };
    if (kind == Kind::Smoke) config.fragmentConstants = { softSmokeOn() ? 1u : 0u }; // G832 r2
    if (kind == Kind::Glow) config.fragmentConstants = { softGlowOn() ? 1u : 0u };   // G832 r3
    made = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), "shaders/effect_gpu.vert.spv",
                                      kFragments[static_cast<int>(kind)], config);
    return *made;
}

bool ParticleEffects::syncGpu(Kind kind, uint32_t f) {
    GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(kind)];
    if (g.ring.used() == 0) return false;
    std::vector<uint32_t>& pending = g.pending[f];
    if (g.bufferSlots[f] < g.ring.capacity()) {
        // A new (bigger) buffer for this frame, with every record in it.
        if (g.buffers[f]) m_app.renderer().retire(std::move(g.buffers[f]));
        g.bufferSlots[f] = g.ring.capacity();
        g.buffers[f] = m_app.gpu().createBuffer({ g.bufferSlots[f] * sizeof(GpuParticle), rhi::kStorageBuffer, rhi::Memory::Upload });
        g.buffers[f]->upload(g.records.data(), g.records.size() * sizeof(GpuParticle));
        pending.clear();
    } else if (!pending.empty()) {
        // Only what was born since this frame's buffer was last written, in runs of neighbouring slots.
        std::sort(pending.begin(), pending.end());
        pending.erase(std::unique(pending.begin(), pending.end()), pending.end());
        for (size_t i = 0; i < pending.size();) {
            size_t j = i + 1;
            while (j < pending.size() && pending[j] == pending[j - 1] + 1) ++j;
            g.buffers[f]->upload(&g.records[pending[i]], (j - i) * sizeof(GpuParticle), pending[i] * sizeof(GpuParticle));
            i = j;
        }
        pending.clear();
    }
    return true;
}

void ParticleEffects::drawGpu(const RenderContext& ctx, Kind kind) {
    if (m_app.glTier()) return; // none born there (the CPU has them all)
    const uint32_t f = ctx.frameIndex;
    if (!syncGpu(kind, f)) return;
    GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(kind)];
    Pipeline& pipe = gpuPipeline(kind);
    makeStandIns();
    if (!g.sets[f]) {
        g.sets[f] = m_app.gpu().createBindGroup(*m_gpuSetLayout);
        if (!g.sets[f]) return;
    }
    // This frame's records, the state and the order. Rewritten only when one of them is a new buffer: this
    // frame's last use of the set has finished (its fence), and no view of this frame has bound it yet (a new
    // buffer is made before the first view draws).
    const bool sorted = g.sorted && g.pairs;
    const rhi::BufferRef records = g.buffers[f]->ref(), state = (g.state ? g.state : m_side->m_noState)->ref(),
                         order = (sorted ? g.pairs : m_noOrder)->ref();
    if (g.setBuffers[f][0] != records || g.setBuffers[f][1] != state || g.setBuffers[f][2] != order) {
        const rhi::BindingWrite w[3] = { { .binding = 0, .buffer = records }, { .binding = 1, .buffer = state }, { .binding = 2, .buffer = order } };
        m_app.gpu().writeBindGroup(g.sets[f], *m_gpuSetLayout, w);
        g.setBuffers[f][0] = records;
        g.setBuffers[f][1] = state;
        g.setBuffers[f][2] = order;
    }
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, g.sets[f] };
    const glm::vec4 push[2] = { glm::vec4(m_sim.time(), m_sim.wind()), glm::vec4(static_cast<float>(kind), sorted ? 1.0f : 0.0f, 0.0f, 0.0f) };
    if (g.trails) {
        // ENG-F11: the trails first, under their particles.
        Pipeline& trails = trailPipeline(kind, true);
        trails.bind(*ctx.list);
        ctx.list->bindGroups(trails, 0, std::span<const rhi::BindGroup>(sets, 3));
        ctx.list->pushConstants(trails, rhi::kVertex, 0, sizeof(push), push);
        ctx.list->draw(6 * kTrailSegments, static_cast<uint32_t>(g.ring.used()), 0, 0);
    }
    pipe.bind(*ctx.list);
    ctx.list->bindGroups(pipe, 0, std::span<const rhi::BindGroup>(sets, 3));
    ctx.list->pushConstants(pipe, rhi::kVertex, 0, sizeof(push), push);
    ctx.list->draw(6, static_cast<uint32_t>(g.ring.used()), 0, 0); // one instance per slot; dead ones draw nothing
}

// ENG-F11: a trail's pipeline, for a kind's blending (light added, or see-through), on the CPU's
// pieces (vertex input) or the GPU's rings (set 2, as the particles).
Pipeline& ParticleEffects::trailPipeline(Kind kind, bool gpu) {
    const bool light = kind == Kind::Spark || kind == Kind::Glow || kind == Kind::Ring;
    std::unique_ptr<Pipeline>& made = (gpu ? m_trailGpuPipelines : m_trailPipelines)[light ? 0 : 1];
    if (made) return *made;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.depthWriteEnable = false;
    config.blendEnable = true;
    if (light) {
        config.customColorBlend = true;
        config.srcColorBlendFactor = rhi::BlendFactor::One;
        config.dstColorBlendFactor = rhi::BlendFactor::One;
    } else {
        config.premultipliedAlpha = true;
    }
    if (gpu) {
        gpuPipeline(kind); // makes the set layout
        config.useVertexInput = false;
        config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout(), m_gpuSetLayout.get() };
        config.pushConstantRange = { rhi::kVertex, 0, 2 * sizeof(glm::vec4) };
        made = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), "shaders/effect_trail_gpu.vert.spv",
                                          "shaders/effect_trail.frag.spv", config);
    } else {
        config.customVertexBindings = { { 0, sizeof(TrailPiece), true } };
        config.customVertexAttributes = {
            { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(TrailPiece, a)) },
            { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(TrailPiece, b)) },
            { 2, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(TrailPiece, dirA)) },
            { 3, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(TrailPiece, dirB)) },
            { 4, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(TrailPiece, colorA)) },
            { 5, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(TrailPiece, colorB)) },
            { 6, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(TrailPiece, widths)) },
        };
        config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout() };
        const bool gl = m_app.glTier();
        made = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), tierShader(gl, "shaders/effect_trail.vert.spv"),
                                          tierShader(gl, "shaders/effect_trail.frag.spv"), config);
    }
    return *made;
}

namespace {

// The step's per-frame uniforms (engine/shaders/effect_step.glsl's Frame).
struct StepFrame {
    glm::mat4 viewProj, invViewProj;
    glm::vec4 timeStep; // time, seconds since the last step, 1 when the depth is there
    glm::vec4 wind;
    glm::vec4 screen;   // the depth's size
};

} // namespace

// The one-slot state, the empty order and the 1x1 depth bound where there is none (never read then).
void ParticleEffects::makeStandIns() {
    rhi::Device& gpu = m_app.gpu();
    if (!m_side->m_noState) m_side->m_noState = gpu.createBuffer({ sizeof(GpuStepped), rhi::kStorageBuffer, rhi::Memory::Device });
    if (!m_noOrder) m_noOrder = gpu.createBuffer({ 2 * sizeof(uint32_t), rhi::kStorageBuffer, rhi::Memory::Device });
}

namespace {
rhi::ComputePipeline& stepPipelineFor(rhi::Device& gpu, const rhi::BindGroupLayout& layout, std::unique_ptr<rhi::ComputePipeline> (&made)[2], bool multisampled) {
    std::unique_ptr<rhi::ComputePipeline>& p = made[multisampled ? 1 : 0];
    if (p) return *p;
    const auto comp = gpu.createShaderModule(loadSpirv(multisampled ? "shaders/effect_step_ms.comp.spv" : "shaders/effect_step.comp.spv"));
    const rhi::BindGroupLayout* layouts[] = { &layout };
    p = gpu.createComputePipeline({ .shader = comp.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(glm::vec4), .constants = {} });
    if (!p) throw std::runtime_error("ParticleEffects: the particle step's compute pipeline could not be made");
    return *p;
}
} // namespace

// ENG-F11: before the 3D pass, every stepped particle moves one step (engine/shaders/effect_step.glsl), bouncing
// off the last frame's depth when it collides. Kinds with none are left alone; a game with none pays nothing.
void ParticleEffects::step(rhi::CommandList& list) {
    takeBorn();
    stepParticles(list);
    sortGpu(list);
}

void ParticleEffects::stepParticles(rhi::CommandList& list) {
    const float now = m_sim.time();
    const float dt = m_steppedAt < 0.0f ? 0.0f : std::max(0.0f, now - m_steppedAt);
    m_steppedAt = now;
    bool any = false;
    for (const GpuSide::GpuKind& g : m_side->m_gpu) any = any || (g.stepped && g.ring.used() > 0);
    if (!any) return;
    rhi::Device& gpu = m_app.gpu();
    const uint32_t f = m_app.renderer().currentFrameIndex();
    if (!m_side->m_stepSetLayout) {
        const rhi::BindingLayout b[4] = { { 0, rhi::BindingType::StorageBuffer, rhi::kCompute },
                                          { 1, rhi::BindingType::StorageBuffer, rhi::kCompute },
                                          { 2, rhi::BindingType::Texture, rhi::kCompute },
                                          { 3, rhi::BindingType::UniformBuffer, rhi::kCompute } };
        m_side->m_stepSetLayout = gpu.createBindGroupLayout(b);
        m_side->m_nearest = gpu.createSampler({ .nearest = true, .wrap = rhi::Wrap::Clamp });
        // A 1x1 stand-in bound while there is no depth (never read then).
        const uint16_t zero[4] = {};
        m_side->m_noDepth = gpu.createTexture({ .width = 1, .height = 1, .format = rhi::TextureFormat::RGBA16F, .wrap = rhi::Wrap::Clamp, .nearest = true }, zero);
        for (auto& frame : m_side->m_stepFrames) frame = gpu.createBuffer({ sizeof(StepFrame), rhi::kUniformBuffer, rhi::Memory::Upload });
    }
    makeStandIns();

    const Renderer::SceneDepth depth = m_wantDepth ? m_app.renderer().lastFrameDepth() : Renderer::SceneDepth{};
    const bool haveDepth = depth.texture.view != 0;
    StepFrame frame{};
    frame.viewProj = depth.viewProj;
    frame.invViewProj = glm::inverse(depth.viewProj);
    frame.timeStep = glm::vec4(now, dt, haveDepth ? 1.0f : 0.0f, 0.0f);
    frame.wind = glm::vec4(m_sim.wind(), 0.0f);
    frame.screen = glm::vec4(static_cast<float>(depth.size.x), static_cast<float>(depth.size.y), 0.0f, 0.0f);
    m_side->m_stepFrames[f]->upload(&frame, sizeof(frame));

    // Last frame's draws read the state and its step wrote it; a grown state is copied over first.
    list.barrier(rhi::kComputeWrite | rhi::kTransferWrite | rhi::kVertexRead, rhi::kComputeRead | rhi::kTransferRead | rhi::kTransferWriteNext);
    for (int k = 0; k < kKindCount; ++k) {
        GpuSide::GpuKind& g = m_side->m_gpu[k];
        if (!g.stepped || !syncGpu(static_cast<Kind>(k), f)) continue;
        if (g.stateSlots < g.ring.capacity()) {
            // A bigger state: every slot "born never" (-1), then the old one copied over.
            auto grown = gpu.createBuffer({ g.ring.capacity() * sizeof(GpuStepped), rhi::kStorageBuffer | rhi::kCopyTarget | rhi::kCopySource, rhi::Memory::Device });
            list.fillBuffer(grown->ref(), 0, grown->size() & ~uint64_t{ 3 }, 0xbf800000u); // -1.0f
            if (g.state) {
                list.barrier(rhi::kTransferWrite, rhi::kTransferWriteNext);
                list.copyBuffer(g.state->ref(), 0, grown->ref(), 0, g.stateSlots * sizeof(GpuStepped));
                m_app.renderer().retire(std::move(g.state));
            }
            list.barrier(rhi::kTransferWrite, rhi::kComputeRead);
            g.state = std::move(grown);
            g.stateSlots = g.ring.capacity();
        }
        if (!g.stepSets[f]) {
            g.stepSets[f] = gpu.createBindGroup(*m_side->m_stepSetLayout);
            if (!g.stepSets[f]) continue;
        }
        rhi::TextureRef image = haveDepth ? depth.texture : m_side->m_noDepth->ref();
        image.sampler = m_side->m_nearest->handle();
        const rhi::BindingWrite w[4] = { { .binding = 0, .buffer = g.buffers[f]->ref() },
                                         { .binding = 1, .buffer = g.state->ref() },
                                         { .binding = 2, .texture = image },
                                         { .binding = 3, .buffer = m_side->m_stepFrames[f]->ref() } };
        gpu.writeBindGroup(g.stepSets[f], *m_side->m_stepSetLayout, w);
        rhi::ComputePipeline& pipe = stepPipelineFor(gpu, *m_side->m_stepSetLayout, m_side->m_stepPipelines, haveDepth && depth.samples > 1);
        list.bindComputePipeline(pipe);
        list.bindComputeGroups(pipe, 0, { &g.stepSets[f], 1 });
        const glm::vec4 push(static_cast<float>(k), static_cast<float>(g.ring.used()), 0.0f, 0.0f);
        list.pushComputeConstants(pipe, 0, sizeof(push), &push);
        list.dispatch(static_cast<uint32_t>((g.ring.used() + 63) / 64), 1, 1);
    }
    // Stepped before this frame's draws read where each particle is.
    list.barrier(rhi::kComputeWrite, rhi::kVertexRead);
}

namespace {

// effect_sort.comp's push constants.
struct SortPush {
    glm::vec4 timeWind;
    glm::vec4 eyeKind;
    uint32_t mode, j, k, n;
    uint32_t used, pad0, pad1, pad2;
};
constexpr uint32_t kSortBlock = 512; // effect_sort.comp's kBlock
constexpr uint32_t kSortGroup = 256; // its local size

} // namespace

// ENG-F11: smoke and flakes on the GPU drawn back to front. A bitonic sort of (distance, slot) pairs
// (engine/shaders/effect_sort.comp): the keys, every block of 512 sorted in shared memory, then for each larger
// stage its steps across blocks one dispatch each and the rest inside blocks. 262,144 particles take
// 45 dispatches; nothing comes back to the CPU. The eye is the first view's of the last frame.
// KHY_PARTICLE_SORT_CHECK=1: the order this frame index sorted last time, read back once its fence
// has passed: every key no larger than the one before, each slot once. Logged every 120 checks.
void ParticleEffects::checkSort(Kind kind, uint32_t f) {
    GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(kind)];
    const uint32_t n = g.checkPairs[f];
    if (n == 0 || !g.checks[f]) return;
    g.checkPairs[f] = 0;
    std::vector<uint32_t> raw(static_cast<size_t>(n) * 2);
    g.checks[f]->download(raw.data(), raw.size() * sizeof(uint32_t));
    std::vector<uint8_t> seen(n, 0);
    bool ok = true;
    float before = 0.0f;
    for (uint32_t i = 0; i < n && ok; ++i) {
        float key;
        std::memcpy(&key, &raw[size_t{2} * i], sizeof(key));
        const uint32_t slot = raw[2 * i + 1];
        if (slot >= n || seen[slot] || (i > 0 && key > before)) ok = false;
        else seen[slot] = 1;
        before = key;
    }
    ++m_sortChecked;
    if (!ok) ++m_sortWrong;
    if (!ok || m_sortChecked % 120 == 0)
        log::get("ParticleEffects")->info("GPU sort check: {} of {} orders wrong ({} pairs last)", m_sortWrong, m_sortChecked, n);
}

void ParticleEffects::sortGpu(rhi::CommandList& list) {
    bool any = false;
    for (Kind kind : { Kind::Smoke, Kind::Flake }) {
        GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(kind)];
        g.sorted = false;
        any = any || (m_sortGpu && g.ring.used() > 1);
    }
    if (!any) return;
    rhi::Device& gpu = m_app.gpu();
    const uint32_t f = m_app.renderer().currentFrameIndex();
    if (!m_side->m_sortSetLayout) {
        const rhi::BindingLayout b[3] = { { 0, rhi::BindingType::StorageBuffer, rhi::kCompute },
                                          { 1, rhi::BindingType::StorageBuffer, rhi::kCompute },
                                          { 2, rhi::BindingType::StorageBuffer, rhi::kCompute } };
        m_side->m_sortSetLayout = gpu.createBindGroupLayout(b);
        const auto comp = gpu.createShaderModule(loadSpirv("shaders/effect_sort.comp.spv"));
        const rhi::BindGroupLayout* layouts[] = { m_side->m_sortSetLayout.get() };
        m_side->m_sortPipeline = gpu.createComputePipeline({ .shader = comp.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(SortPush), .constants = {} });
        if (!m_side->m_sortPipeline) throw std::runtime_error("ParticleEffects: the particle sort's compute pipeline could not be made");
    }
    makeStandIns();
    // The step wrote the state; last frame's draws read the order.
    list.barrier(rhi::kComputeWrite | rhi::kVertexRead, rhi::kComputeRead);
    rhi::ComputePipeline& sortPipe = *m_side->m_sortPipeline;
    list.bindComputePipeline(sortPipe);
    bool sortedAny = false;
    for (Kind kind : { Kind::Smoke, Kind::Flake }) {
        GpuSide::GpuKind& g = m_side->m_gpu[static_cast<int>(kind)];
        const size_t used = g.ring.used();
        if (m_sortCheck) checkSort(kind, f); // this frame index's last order, its fence passed
        if (used < 2 || !syncGpu(kind, f)) continue;
        uint32_t n = kSortBlock;
        while (n < used) n <<= 1;
        if (g.pairSlots < n) {
            if (g.pairs) m_app.renderer().retire(std::move(g.pairs));
            g.pairs = gpu.createBuffer({ static_cast<size_t>(n) * 2 * sizeof(uint32_t), rhi::kStorageBuffer | rhi::kCopySource, rhi::Memory::Device });
            g.pairSlots = n;
        }
        if (!g.sortSets[f]) {
            g.sortSets[f] = gpu.createBindGroup(*m_side->m_sortSetLayout);
            if (!g.sortSets[f]) continue;
        }
        const rhi::BindingWrite w[3] = { { .binding = 0, .buffer = g.buffers[f]->ref() },
                                         { .binding = 1, .buffer = (g.state ? g.state : m_side->m_noState)->ref() },
                                         { .binding = 2, .buffer = g.pairs->ref() } };
        gpu.writeBindGroup(g.sortSets[f], *m_side->m_sortSetLayout, w);
        list.bindComputeGroups(sortPipe, 0, { &g.sortSets[f], 1 });
        SortPush push{};
        push.timeWind = glm::vec4(m_sim.time(), m_sim.wind());
        push.eyeKind = glm::vec4(m_eye, static_cast<float>(kind));
        push.n = n;
        push.used = static_cast<uint32_t>(used);
        auto run = [&](uint32_t mode, uint32_t j, uint32_t k, uint32_t groups) {
            push.mode = mode;
            push.j = j;
            push.k = k;
            list.pushComputeConstants(sortPipe, 0, sizeof(push), &push);
            list.dispatch(groups, 1, 1);
            list.barrier(rhi::kComputeWrite, rhi::kComputeRead);
        };
        run(0, 0, 0, n / kSortGroup);             // the keys
        run(3, 0, 0, n / kSortBlock);             // every block sorted
        for (uint32_t k = 2 * kSortBlock; k <= n; k <<= 1) {
            for (uint32_t j = k / 2; j >= kSortBlock; j >>= 1) run(1, j, k, n / kSortGroup); // across blocks
            run(2, kSortBlock / 2, k, n / kSortBlock);                                          // the rest inside them
        }
        g.sorted = true;
        sortedAny = true;
        if (m_sortCheck) {
            std::unique_ptr<rhi::Buffer>& check = g.checks[f];
            if (!check || g.checkSlots[f] < n) {
                if (check) m_app.renderer().retire(std::move(check));
                g.checkSlots[f] = n;
                check = gpu.createBuffer({ static_cast<size_t>(n) * 2 * sizeof(uint32_t), rhi::kCopyTarget, rhi::Memory::Readback });
            }
            list.barrier(rhi::kComputeWrite, rhi::kTransferRead);
            list.copyBuffer(g.pairs->ref(), 0, check->ref(), 0, static_cast<size_t>(n) * 2 * sizeof(uint32_t));
            g.checkPairs[f] = n;
        }
    }
    if (sortedAny) list.barrier(rhi::kComputeWrite, rhi::kVertexRead);
}

void ParticleEffects::look(const Particle& p, glm::vec3& color, float& fade, float& radius) const {
    const float t = std::clamp(p.age / p.life, 0.0f, 1.0f);
    fade = 1.0f;
    color = p.color;
    radius = p.radius;
    switch (p.kind) {
    case Kind::Smoke: fade = std::min(1.0f, t * 8.0f) * (1.0f - t) * (1.0f - t); break; // in quickly, out slowly
    case Kind::Spark: fade = 1.0f - t * t; color *= 1.0f - 0.7f * t; break;               // cools
    case Kind::Glow: fade = std::min(1.0f, t * 12.0f) * (1.0f - t); break;
    case Kind::Flake: fade = 1.0f - std::max(0.0f, t - 0.75f) * 4.0f; break;             // solid, then gone in the last quarter
    case Kind::Ring: fade = (1.0f - t) * (1.0f - t); break;
    }
    if (p.colorEnd.x >= 0.0f) color = glm::mix(color, p.colorEnd, t) * (p.kind == Kind::Spark ? 1.0f - 0.7f * t : 1.0f);
    if (const ParticleSim::OverLife* c = m_sim.curve(p.curve)) {
        // The effect's own curves over life (ENG-G18) replace the kind's.
        radius *= ParticleSim::sample(c->size, t, 1.0f);
        color = ParticleSim::sample(c->color, t, color);
        if (!c->opacity.empty()) fade = ParticleSim::sample(c->opacity, t, 1.0f);
    }
}

// ENG-F11: the CPU particles' trails (where each was, newest first) and ribbons (a stream's particles,
// newest to oldest), as pieces between two points. Thinner and fainter toward the end; each point's
// direction is the line through its neighbours, so the pieces meet without a gap.
void ParticleEffects::buildTrails(std::vector<TrailPiece>& out, Kind kind) const {
    out.clear();
    const bool seeThrough = kind == Kind::Smoke || kind == Kind::Flake;
    const std::vector<Particle>& particles = m_sim.particles();
    auto dirAt = [](const glm::vec3& nearer, const glm::vec3& further, const glm::vec3& fallback) {
        const glm::vec3 d = nearer - further;
        const float l = glm::length(d);
        return l > 1e-6f ? d / l : fallback;
    };
    glm::vec3 points[Particle::kTrailPoints + 1];
    m_ribbonOrder.clear();
    for (uint32_t i = 0; i < particles.size(); ++i) {
        const Particle& p = particles[i];
        if (p.kind != kind) continue;
        if (p.ribbon) m_ribbonOrder.push_back(i);
        if (p.trail <= 0.0f || p.trailCount == 0) continue;
        glm::vec3 color;
        float fade = 1.0f, radius = p.radius;
        look(p, color, fade, radius);
        int count = 0;
        points[count++] = p.position;
        for (int k = 0; k < p.trailCount; ++k)
            if (glm::length(p.trailPoints[static_cast<size_t>(k)] - points[count - 1]) > 1e-4f) points[count++] = p.trailPoints[static_cast<size_t>(k)];
        if (count < 2) continue;
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const float last = static_cast<float>(count - 1);
        for (int k = 0; k + 1 < count; ++k) {
            const float ua = static_cast<float>(k) / last, ub = static_cast<float>(k + 1) / last;
            TrailPiece piece;
            piece.a = points[k];
            piece.b = points[k + 1];
            piece.dirA = dirAt(points[std::max(k - 1, 0)], points[k + 1], up);
            piece.dirB = dirAt(points[k], points[std::min(k + 2, count - 1)], up);
            const float alpha = p.opacity * fade;
            piece.colorA = glm::vec4(color, alpha * std::pow(1.0f - ua, 1.5f));
            piece.colorB = glm::vec4(color, alpha * std::pow(1.0f - ub, 1.5f));
            const float width = radius * p.trailWidth;
            piece.widths = glm::vec4(width * (1.0f - ua), width * (1.0f - ub), seeThrough ? 1.0f : 0.0f, 0.0f);
            out.push_back(piece);
        }
    }
    // Ribbons: each stream's particles, newest first, joined in order of birth.
    std::sort(m_ribbonOrder.begin(), m_ribbonOrder.end(), [&](uint32_t a, uint32_t b) {
        const Particle &pa = particles[a], &pb = particles[b];
        return pa.ribbon != pb.ribbon ? pa.ribbon < pb.ribbon : pa.born > pb.born;
    });
    for (size_t r = 0; r + 1 < m_ribbonOrder.size(); ++r) {
        const Particle& p = particles[m_ribbonOrder[r]];
        const Particle& q = particles[m_ribbonOrder[r + 1]];
        if (p.ribbon != q.ribbon) continue;
        const Particle& before = particles[m_ribbonOrder[r > 0 && particles[m_ribbonOrder[r - 1]].ribbon == p.ribbon ? r - 1 : r]];
        const bool hasAfter = r + 2 < m_ribbonOrder.size() && particles[m_ribbonOrder[r + 2]].ribbon == p.ribbon;
        const Particle& after = particles[m_ribbonOrder[hasAfter ? r + 2 : r + 1]];
        glm::vec3 ca, cb;
        float fa = 1.0f, fb = 1.0f, ra = p.radius, rb = q.radius;
        look(p, ca, fa, ra);
        look(q, cb, fb, rb);
        TrailPiece piece;
        piece.a = p.position;
        piece.b = q.position;
        piece.dirA = dirAt(before.position, q.position, glm::vec3(0.0f, 1.0f, 0.0f));
        piece.dirB = dirAt(p.position, after.position, piece.dirA);
        piece.colorA = glm::vec4(ca, p.opacity * fa);
        piece.colorB = glm::vec4(cb, q.opacity * fb);
        piece.widths = glm::vec4(ra * p.trailWidth, rb * q.trailWidth, seeThrough ? 1.0f : 0.0f, 0.0f);
        out.push_back(piece);
    }
}

void ParticleEffects::drawTrailBatch(const RenderContext& ctx, Kind kind, const std::vector<TrailPiece>& pieces, int slotIndex) {
    if (pieces.empty()) return;
    std::vector<Slot>& slots = m_trailSlots[ctx.frameIndex];
    if (slots.size() <= static_cast<size_t>(slotIndex)) slots.resize(static_cast<size_t>(slotIndex) + 1);
    Slot& slot = slots[static_cast<size_t>(slotIndex)];
    if (slot.capacity < pieces.size()) {
        if (slot.buffer) m_app.retire(std::move(slot.buffer));
        slot.capacity = std::max<size_t>(pieces.size() * 3 / 2, 256);
        slot.buffer = m_app.gpu().createBuffer({ slot.capacity * sizeof(TrailPiece), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    slot.buffer->upload(pieces.data(), pieces.size() * sizeof(TrailPiece));
    Pipeline& pipe = trailPipeline(kind, false);
    pipe.bind(*ctx.list);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup };
    ctx.list->bindGroups(pipe, 0, std::span<const rhi::BindGroup>(sets, 2));
    ctx.list->bindVertexBuffer(0, slot.buffer->ref(), 0);
    ctx.list->draw(6, static_cast<uint32_t>(pieces.size()), 0, 0);
}

void ParticleEffects::build(std::vector<GpuInstance>& out, Kind kind, const glm::vec3& eye) const {
    out.clear();
    m_order.clear();
    const std::vector<Particle>& particles = m_sim.particles();
    for (uint32_t i = 0; i < particles.size(); ++i)
        // A particle whose look (a pack's model or picture) is drawn as models is not drawn here too.
        if (particles[i].kind == kind && !(particles[i].look && m_sim.lookDrawn(particles[i].look))) m_order.push_back(i);
    if (kind == Kind::Smoke || kind == Kind::Flake) {
        // Back to front: nearer ones over further ones.
        std::sort(m_order.begin(), m_order.end(), [&](uint32_t a, uint32_t b) {
            const glm::vec3 da = particles[a].position - eye, db = particles[b].position - eye;
            return glm::dot(da, da) > glm::dot(db, db);
        });
    }
    out.reserve(m_order.size());
    for (uint32_t i : m_order) {
        const Particle& p = particles[i];
        glm::vec3 color;
        float fade = 1.0f, radius = p.radius;
        look(p, color, fade, radius);
        glm::vec2 extra(0.0f);
        if (kind == Kind::Flake) // a card turning over: edge-on (thin) to face-on and back
            extra = glm::vec2(std::max(0.08f, std::fabs(std::cos(p.flipAngle))), static_cast<float>(p.shape));
        else if (kind == Kind::Ring)
            extra = glm::vec2(p.flat ? -1.0f : -2.0f, p.thickness);
        const glm::vec4 params(radius, p.opacity * fade, p.angle, p.seed);
        glm::vec3 streak = ParticleSim::streakOf(p);
        if (kind == Kind::Glow && p.flame > 0.0f) flameInstance(p, streak, extra);
        out.push_back(GpuInstance{ p.position, color, params, streak, extra });
    }
}

// Task 203: effect_quad.glsl's flame card. extra = (-3 - edge, height / width); streak = (phase, noise,
// core): the phase starts at a point of the noise picked by the seed, so no two tongues flicker alike.
void ParticleEffects::flameInstance(const Particle& p, glm::vec3& streak, glm::vec2& extra) const {
    const FlameLook& f = m_flameLook;
    streak = glm::vec3(p.seed * 17.0f + p.age * f.flicker * 1.6f, f.noise, f.core);
    extra = glm::vec2(-3.0f - f.edge, std::max(1.0f, p.flame));
}

void ParticleEffects::setFlameLook(const FlameLook& look) {
    auto unit = [](float v, float fallback) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : fallback; };
    const FlameLook d;
    m_flameLook.noise = unit(look.noise, d.noise);
    m_flameLook.core = unit(look.core, d.core);
    m_flameLook.edge = unit(look.edge, d.edge);
    m_flameLook.haze = unit(look.haze, d.haze);
    m_flameLook.flicker = std::isfinite(look.flicker) ? std::clamp(look.flicker, 0.0f, 8.0f) : d.flicker;
    m_flameLook.hazeSize = std::isfinite(look.hazeSize) ? std::clamp(look.hazeSize, 1.0f, 4.0f) : d.hazeSize;
}

// Task 203: a haze card over each flame: wider and taller than it, lifted so most of it is above,
// as strong as the flame is bright now (it fades with it).
void ParticleEffects::buildHaze(std::vector<GpuInstance>& out) const {
    out.clear();
    const float strength = m_flameLook.haze * m_app.heatHaze();
    if (strength <= 0.0f) return;
    for (const Particle& p : m_sim.particles()) {
        if (p.kind != Kind::Glow || p.flame <= 0.0f) continue;
        glm::vec3 color;
        float fade = 1.0f, radius = p.radius;
        look(p, color, fade, radius);
        glm::vec3 streak;
        glm::vec2 extra;
        flameInstance(p, streak, extra);
        const float size = radius * m_flameLook.hazeSize;
        const glm::vec3 lift(0.0f, radius * extra.y * 0.7f, 0.0f);
        out.push_back(GpuInstance{ p.position + lift, glm::vec3(0.0f), glm::vec4(size, strength * std::min(1.0f, p.opacity * fade), 0.0f, p.seed),
                                   streak, glm::vec2(-3.0f, extra.y) });
    }
}

// The haze shows what is behind (see-through blending, like smoke), never writes depth.
Pipeline& ParticleEffects::hazePipeline() {
    if (m_hazePipeline) return *m_hazePipeline;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.depthWriteEnable = false;
    config.blendEnable = true;
    config.customVertexBindings = { { 0, sizeof(GpuInstance), true } };
    config.customVertexAttributes = {
        { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, center)) },
        { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, color)) },
        { 2, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(GpuInstance, params)) },
        { 3, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, velocity)) },
        { 5, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(GpuInstance, extra)) },
    };
    config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout() };
    config.customColorBlend = true; // straight alpha: the bent scene over the scene
    config.srcColorBlendFactor = rhi::BlendFactor::SrcAlpha;
    config.dstColorBlendFactor = rhi::BlendFactor::OneMinusSrcAlpha;
    m_hazePipeline = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), "shaders/effect.vert.spv", "shaders/effect_haze.frag.spv", config);
    return *m_hazePipeline;
}

void ParticleEffects::drawHaze(const RenderContext& ctx) {
    if (m_app.glTier()) return; // no behind image there
    // Asked for one frame ahead: the behind image is made (or not) before this frame's translucent pass.
    // Kept for a while after the last flame: the wish keeps the scene's depth readable, and switching
    // that remakes the scene images (a hitch each time a torch came into view and left it).
    // Wanted whenever there are flames, haze or not: the tongues read it too, to fade out softly where
    // they meet a surface (effect_glow.frag), or a fire's base ends in a hard line.
    buildHaze(m_hazeScratch);
    const float now = m_sim.time();
    // G832: smoke asks for it too, to fade where a puff meets a wall (effect_smoke.frag); KHY_SOFT_SMOKE=0: it doesn't,
    // and the smoke shader leaves the fade out even when flames have the image there (softSmokeOn).
    const bool softSmoke = softSmokeOn();
    const bool softGlow = softGlowOn();
    if (m_flamesDrawn > 0 || (softSmoke && m_smokeDrawn) || (softGlow && m_bigGlowDrawn)) m_lastFlameAt = now;
    const bool want = m_lastFlameAt >= 0.0f && now - m_lastFlameAt < kHazeKeep;
    if (want != m_wantBehind) {
        m_wantBehind = want;
        m_app.wantSceneBehind(this, want);
    }
    // G832 r2 (phone 45d549a92: before and after looked the same): the log says once whether the first smoke fades
    if (m_smokeDrawn && !m_smokeFadeSaid) {
        m_smokeFadeSaid = true;
        log::get("ParticleEffects")->info("soft smoke (G832): {}", !softSmoke ? "off (KHY_SOFT_SMOKE=0): hard edges at walls"
                                                                   : m_app.sceneBehindWanted() ? "on: puffs fade where they meet a wall or the ground"
                                                                                               : "off: the behind image was refused (a phone; KHY_BEHIND_PAUSE=1 allows it)");
    }
    if (m_bigGlowDrawn && !m_glowFadeSaid) {
        m_glowFadeSaid = true;
        log::get("ParticleEffects")->info("soft glow (G832 r3): {}", !softGlow ? "off (KHY_SOFT_GLOW=0): glows cut where they meet the ground"
                                                                 : m_app.sceneBehindWanted() ? "on: glows fade where they meet a wall or the ground"
                                                                                             : "off: the behind image was refused (a phone; KHY_BEHIND_PAUSE=1 allows it)");
    }
    if (m_wantBehind && !m_app.sceneBehindWanted()) return; // the app refused the behind image (a phone, G460): no haze to draw without it
    if (m_hazeScratch.empty() || ctx.viewIndex != 0) return; // one view only, as the behind image
    drawBatch(ctx, Kind::Glow, m_hazeScratch, kHazeSlot, &hazePipeline());
}

void ParticleEffects::drawBatch(const RenderContext& ctx, Kind kind, const std::vector<GpuInstance>& instances, int slotIndex, Pipeline* use) {
    if (instances.empty()) return;
    std::vector<Slot>& slots = m_slots[ctx.frameIndex];
    if (slots.size() <= static_cast<size_t>(slotIndex)) slots.resize(static_cast<size_t>(slotIndex) + 1);
    Slot& slot = slots[static_cast<size_t>(slotIndex)];
    if (slot.capacity < instances.size()) {
        if (slot.buffer) m_app.retire(std::move(slot.buffer));
        slot.capacity = std::max<size_t>(instances.size() * 3 / 2, 256);
        slot.buffer = m_app.gpu().createBuffer({ slot.capacity * sizeof(GpuInstance), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    slot.buffer->upload(instances.data(), instances.size() * sizeof(GpuInstance));
    Pipeline& pipe = use ? *use : pipeline(kind);
    pipe.bind(*ctx.list);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup };
    ctx.list->bindGroups(pipe, 0, std::span<const rhi::BindGroup>(sets, 2));
    ctx.list->bindVertexBuffer(0, slot.buffer->ref(), 0);
    ctx.list->draw(6, static_cast<uint32_t>(instances.size()), 0, 0); // six corners, one instance per particle
}

void ParticleEffects::draw(const RenderContext& ctx) {
    takeBorn(); // the first view of a frame takes them; the others find none
    const int view = static_cast<int>(ctx.viewIndex);
    // See-through ones first (each sorted back to front), then light; the
    // GPU's of each kind after the CPU's (sorted among themselves, ENG-F11).
    if (view == 0) m_eye = ctx.cameraPos; // the GPU sort's eye (next frame)
    // Task 203: the heat haze first, bending the scene behind the flames drawn over it.
    if (view == 0) {
        m_flamesDrawn = 0;
        m_smokeDrawn = false;
        m_bigGlowDrawn = false;
        for (const Particle& p : m_sim.particles()) {
            m_flamesDrawn += p.kind == Kind::Glow && p.flame > 0.0f ? 1 : 0;
            m_smokeDrawn = m_smokeDrawn || p.kind == Kind::Smoke;
            m_bigGlowDrawn = m_bigGlowDrawn || (p.kind == Kind::Glow && p.flame <= 0.0f && p.radius >= kSoftGlowRadius);
        }
        if (!m_smokeDrawn && m_side && !m_app.glTier()) m_smokeDrawn = m_side->m_gpu[static_cast<int>(Kind::Smoke)].ring.used() > 0;
    }
    drawHaze(ctx);
    for (Kind kind : { Kind::Flake, Kind::Smoke, Kind::Glow, Kind::Ring, Kind::Spark }) {
        if (m_sim.count() > 0) {
            buildTrails(m_trailScratch, kind); // ENG-F11: under their particles
            drawTrailBatch(ctx, kind, m_trailScratch, view * kKindCount + static_cast<int>(kind));
            build(m_scratch, kind, ctx.cameraPos);
            drawBatch(ctx, kind, m_scratch, view * kKindCount + static_cast<int>(kind));
        }
        drawGpu(ctx, kind);
    }
}

} // namespace khy
