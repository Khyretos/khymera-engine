#include "MeltDemoModule.h"
#include "khy/Parse.h"
#include "khy/Isolation.h"

#include "khy/Application.h"
#include "khy/EditorWatch.h"
#include "khy/Log.h"
#include "khy/Mesh.h"
#include "khy/Profiler.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"


#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace khy_melt {

namespace {

constexpr uint8_t kLava = 0;
constexpr uint8_t kMelt = 1;
constexpr size_t kMaxParticles = 3000;   // the liquid budget (docs/OPTIMIZATION.md rule 5)
constexpr float kParticleRadius = 0.03f;
const glm::vec3 kSpout(0.0f, 1.5f, 0.0f);

// Values tuned by eye to "feel" right in a ~1 minute pour, not measured
// from real materials (relative melting points and behaviour are real).
// The built-in five, used when data/melt_presets.json is missing or broken (the file holds the same values).
const MeltDemoModule::BlockPreset kPresets[] = {
    { "Ice (melts to water)", 0.0f, -15.0f, 1.0f, 0.002f, 1.5f, { 0.78f, 0.9f, 1.0f }, { 0.25f, 0.5f, 0.85f },
      [] { khy::FluidMaterial m; m.viscosityHot = 0.01f; m.viscosityCold = 0.02f; m.hotTemperature = 100.0f; return m; }(), false, 0.0f, 920.0f, 4.0f, 1.0f },
    { "Wax (softens, re-hardens)", 60.0f, 20.0f, 1.0f, 0.004f, 1.0f, { 0.95f, 0.9f, 0.75f }, { 0.98f, 0.93f, 0.7f },
      [] { khy::FluidMaterial m; m.viscosityHot = 0.05f; m.viscosityCold = 0.15f; m.hotTemperature = 120.0f; m.solidifyTemperature = 45.0f; return m; }(), false, 15.0f, 900.0f, 20.0f, 0.8f },
    { "Chocolate", 35.0f, 18.0f, 1.0f, 0.006f, 1.0f, { 0.36f, 0.2f, 0.12f }, { 0.3f, 0.16f, 0.09f },
      [] { khy::FluidMaterial m; m.viscosityHot = 0.06f; m.viscosityCold = 0.15f; m.hotTemperature = 80.0f; m.solidifyTemperature = 25.0f; return m; }(), false, 8.0f, 1300.0f, 10.0f, 1.0f },
    // Aluminium keeps ~half its strength at 300 C and little near 660 C.
    { "Aluminium (glows, then melts)", 660.0f, 20.0f, 1.5f, 0.002f, 4.0f, { 0.78f, 0.8f, 0.84f }, { 0.85f, 0.86f, 0.9f },
      [] { khy::FluidMaterial m; m.viscosityHot = 0.02f; m.viscosityCold = 0.12f; m.hotTemperature = 900.0f; m.solidifyTemperature = 600.0f; return m; }(), true, 40.0f, 2700.0f, 400.0f, 8.0f },
    // Butter (G263: "butter melting in a pan"): melts early, runs thin and pools, sets again as it cools (like wax, softer).
    { "Butter (melts, pools, sets)", 32.0f, 18.0f, 1.0f, 0.005f, 1.0f, { 1.0f, 0.9f, 0.45f }, { 0.98f, 0.82f, 0.28f },
      [] { khy::FluidMaterial m; m.viscosityHot = 0.03f; m.viscosityCold = 0.2f; m.hotTemperature = 90.0f; m.solidifyTemperature = 20.0f; return m; }(), false, 10.0f, 960.0f, 15.0f, 0.7f },
};
// One block from the file: every field optional (a missing one keeps the default), the name required.
bool readPreset(const nlohmann::json& j, MeltDemoModule::BlockPreset& p) {
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string() || j["name"].get<std::string>().empty()) return false;
    auto num = [&](const nlohmann::json& o, const char* key, float& out) {
        if (o.contains(key) && o[key].is_number()) out = o[key].get<float>();
    };
    auto colour = [&](const char* key, glm::vec3& out) {
        if (!j.contains(key) || !j[key].is_array() || j[key].size() != 3) return;
        for (int i = 0; i < 3; ++i)
            if (j[key][size_t(i)].is_number()) out[i] = std::clamp(j[key][size_t(i)].get<float>(), 0.0f, 1.0f);
    };
    p.name = j["name"].get<std::string>();
    num(j, "meltingPoint", p.meltingPoint);
    num(j, "startTemperature", p.startTemperature);
    num(j, "heatCapacity", p.heatCapacity);
    num(j, "meltRate", p.meltRate);
    num(j, "conduction", p.conduction);
    colour("solidColor", p.solidColor);
    colour("liquidColor", p.liquidColor);
    if (j.contains("liquid") && j["liquid"].is_object()) {
        const nlohmann::json& l = j["liquid"];
        num(l, "viscosityHot", p.liquid.viscosityHot);
        num(l, "viscosityCold", p.liquid.viscosityCold);
        num(l, "hotTemperature", p.liquid.hotTemperature);
        num(l, "solidifyTemperature", p.liquid.solidifyTemperature);
    }
    if (j.contains("incandescent") && j["incandescent"].is_boolean()) p.incandescent = j["incandescent"].get<bool>();
    num(j, "softening", p.softening);
    num(j, "massDensity", p.massDensity);
    num(j, "weakening", p.weakening);
    num(j, "strength", p.strength);
    p.heatCapacity = std::max(0.01f, p.heatCapacity);
    p.massDensity = std::max(1.0f, p.massDensity);
    p.strength = std::max(0.0f, p.strength);
    return true;
}

float rand01(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

} // namespace

MeltDemoModule::~MeltDemoModule() {
    if (m_block) khy::editor::watch::removeMelt(m_block.get());
}

void MeltDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_pool = std::make_unique<khy::TaskPool>(app.resourceBudget().workerThreads);
    m_fluidGpu = khy::FluidGpu::create(app.gpu());
    defineInput();
    m_spheres = std::make_unique<khy::SphereImpostorRenderer>(app);
    m_surface = std::make_unique<khy::FluidSurfaceRenderer>(app);
    m_surface->settings().blurWorldRadius = kParticleRadius * 2.5f;
    m_surface->settings().depthFalloff = kParticleRadius * 2.0f;
    m_blockMesh = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_ground = std::make_unique<khy::DynamicMeshRenderer>(app);
    // What the editor's scene tree calls them.
    khy::editor::watch::name(m_surface.get(), "Molten liquid");
    khy::editor::watch::name(m_spheres.get(), "Hot drops");
    khy::editor::watch::name(m_blockMesh.get(), "Block");
    khy::editor::watch::name(m_ground.get(), "Ground");
    // Ground: a 6 m slab top at y = 0, dark stone.
    const glm::vec3 g(0.22f, 0.22f, 0.24f);
    const float s = 3.0f;
    std::vector<khy::Vertex> gv = { { { -s, 0, -s }, g, { 0, 1, 0 }, { 0, 0 } }, { { s, 0, -s }, g, { 0, 1, 0 }, { 0, 0 } },
                                    { { s, 0, s }, g, { 0, 1, 0 }, { 0, 0 } }, { { -s, 0, s }, g, { 0, 1, 0 }, { 0, 0 } } };
    m_ground->upload(gv, { 0, 2, 1, 0, 3, 2 });
    // KHY_MELT_PRESET=0..4 picks the starting block (screenshots, sharing).
    loadPresets();
    if (const char* e = std::getenv("KHY_MELT_PRESET")) m_preset = std::clamp(khy::toInt(e), 0, static_cast<int>(m_presets.size()) - 1);
    // KHY_MELT_FILL=N starts with N particles of lava already poured (the
    // budget grows to fit): for measuring big liquids, CPU against GPU.
    if (const char* e = std::getenv("KHY_MELT_FILL")) m_fill = static_cast<size_t>(std::clamp(khy::toInt(e), 0, 200000));
    // KHY_MELT_SHAPE=0..3: block, arch, table, cap on a stalk.
    if (const char* e = std::getenv("KHY_MELT_SHAPE")) m_shape = std::clamp(khy::toInt(e), 0, 3);
    // KHY_MELT_WEIGHT=0: the block doesn't carry its weight (side-by-side videos).
    if (const char* e = std::getenv("KHY_MELT_WEIGHT")) m_carriesWeight = khy::toInt(e) != 0;
    // KHY_MELT_BODIES=0: pieces fall a voxel at a time, as before (side-by-side videos).
    if (const char* e = std::getenv("KHY_MELT_BODIES")) m_rigidPieces = khy::toInt(e) != 0;
    reset();
    buildPanel();
}

// The blocks from data/melt_presets.json (KHY_MELT_PRESETS names another file): the game's project folder first (what
// the editor edits), else the copy beside the program. Missing or broken: the built-in five, and the log says why.
void MeltDemoModule::loadPresets() {
    namespace fs = std::filesystem;
    if (m_presetFile.empty()) {
        std::vector<fs::path> where;
        if (const char* e = std::getenv("KHY_MELT_PRESETS")) where.emplace_back(e);
        if (const char* e = std::getenv("KHY_PROJECT_DIR")) where.push_back(fs::path(e) / "data" / "melt_presets.json");
        where.emplace_back("games/melt_demo/data/melt_presets.json");
        for (const fs::path& f : where) {
            std::error_code ec;
            if (fs::exists(f, ec)) {
                m_presetFile = f.string();
                break;
            }
        }
    }
    std::vector<BlockPreset> read;
    std::string why = "no data/melt_presets.json";
    if (!m_presetFile.empty()) {
        std::error_code ec;
        m_presetStamp = fs::last_write_time(m_presetFile, ec);
        try {
            khy::isolation::ifstream in(m_presetFile, std::ios::binary);
            const nlohmann::json j = nlohmann::json::parse(in);
            if (j.contains("presets") && j["presets"].is_array())
                for (const nlohmann::json& e : j["presets"]) {
                    BlockPreset p = kPresets[0];
                    if (readPreset(e, p)) read.push_back(std::move(p));
                }
            why = read.empty() ? "no block with a name in \"presets\"" : "";
        } catch (const std::exception& ex) {
            why = ex.what();
        }
    }
    if (read.empty()) {
        if (!m_presetFile.empty() || m_presets.empty()) khy::log::get(name())->warn("melt blocks: {} ({}); the built-in five", why, m_presetFile);
        if (m_presets.empty()) m_presets.assign(std::begin(kPresets), std::end(kPresets));
    } else {
        khy::log::get(name())->info("melt blocks: {} from {}", read.size(), m_presetFile);
        m_presets = std::move(read);
    }
    m_preset = std::clamp(m_preset, 0, static_cast<int>(m_presets.size()) - 1);
}

void MeltDemoModule::reset() {
    const BlockPreset& p = preset();
#if KHY_ENABLE_JOLT
    // The pieces hold the old block and world: they go first.
    m_pieces.reset();
    m_world.reset();
#endif
    khy::ParticleFluid::Params fp;
    fp.radius = kParticleRadius;
    fp.boundsMin = glm::vec3(-2.8f, -1.0f, -2.8f);
    fp.boundsMax = glm::vec3(2.8f, 10.0f, 2.8f);
    fp.ambientTemperature = 20.0f;
    fp.coolingRate = 0.05f;       // slow cooling to air; the block is the big heat sink
    fp.heatDiffusion = 3.0f;
    fp.friction = 0.02f;          // liquids slide; high contact friction made piles stand with vertical walls
    fp.substeps = 2;              // a 1.5 m drop reaches ~6 m/s: 120 Hz keeps it from tunnelling
    m_fluid = std::make_unique<khy::ParticleFluid>(fp, std::max(kMaxParticles, m_fill));
    m_fluid->setTaskPool(m_pool.get());
    m_fluid->setNeighbourSearch(m_fluidGpu);
    khy::FluidMaterial lava;
    // XSPH factors stay small (<= ~0.15): large values average every
    // particle's velocity with its neighbours so hard that a whole blob
    // moves like one rigid body — a column of lava could never slump.
    lava.viscosityHot = 0.03f;
    lava.viscosityCold = 0.15f;
    lava.hotTemperature = 1200.0f;
    lava.solidifyTemperature = 550.0f; // crusts over below this
    m_fluid->setMaterial(kLava, lava);
    m_fluid->setMaterial(kMelt, p.liquid);

    // A 0.5 m block on the ground, 2.5 cm voxels (20^3 inside a 24^3 grid).
    const float cell = 0.025f;
    if (m_block) khy::editor::watch::removeMelt(m_block.get());
    m_block = std::make_unique<khy::MeltVolume>(glm::ivec3(24, 24, 24), glm::vec3(-0.3f, 0.0f, -0.3f), cell);
    khy::editor::watch::addMelt(m_block.get(), "block"); // the editor's "Soft and breakable"
    khy::MeltMaterial& mm = m_block->material();
    mm.meltingPoint = p.meltingPoint;
    mm.heatCapacity = p.heatCapacity;
    mm.meltRate = p.meltRate;
    mm.conduction = p.conduction;
    mm.liquidMaterial = kMelt;
    mm.liquidTemperature = p.meltingPoint + 2.0f;
    // Lava holds far more heat than its thin contact layer passes on; at
    // 1.0 every drop crusted on touch and sealed the block in a black shell.
    // Tuned headless in simulated time: ice ~60% left at 5 s, ~8% at 25 s.
    mm.liquidHeatCapacity = 3.0f;
    // Pieces that lose their footing fall (MeltVolume::collapse); soft
    // ones sag first.
    mm.softening = p.softening;
    // It carries its own weight: what stands on a part that melts thin comes down.
    mm.carriesWeight = m_carriesWeight;
    mm.massDensity = p.massDensity;
    mm.weakening = p.weakening;
    const khy::StressLimits toy = khy::MeltMaterial{}.strength;
    const float k = p.strength * m_strengthScale;
    mm.strength = { toy.compression * k, toy.tension * k, toy.shear * k };
    mm.brick = m_brick == 1 ? 3 : 2;
    // Where the lava lands: on top, or beside a cap so it pools round its stalk.
    m_spoutX = m_shape == 3 || m_shape == 1 ? 0.4f : 0.0f;
    switch (m_shape) {
    case 1: // an arch: a deck over a gap on two legs (lava pools round the right one)
        m_block->fillBox(glm::vec3(-0.25f, 0.0f, -0.1f), glm::vec3(0.25f, 0.5f, 0.1f), p.startTemperature);
        m_block->carveBox(glm::vec3(-0.15f, -0.1f, -0.2f), glm::vec3(0.15f, 0.3f, 0.2f));
        break;
    case 2: // a table: a slab on four legs
        m_block->fillBox(glm::vec3(-0.25f, 0.3f, -0.25f), glm::vec3(0.25f, 0.42f, 0.25f), p.startTemperature);
        for (float x : { -0.2f, 0.2f })
            for (float z : { -0.2f, 0.2f })
                m_block->fillBox(glm::vec3(x - 0.05f, 0.0f, z - 0.05f), glm::vec3(x + 0.05f, 0.3f, z + 0.05f), p.startTemperature);
        break;
    case 3: // a cap on a stalk
        m_block->fillBox(glm::vec3(-0.25f, 0.25f, -0.25f), glm::vec3(0.25f, 0.5f, 0.25f), p.startTemperature);
        m_block->fillBox(glm::vec3(-0.125f, 0.0f, -0.125f), glm::vec3(0.125f, 0.25f, 0.125f), p.startTemperature);
        break;
    default:
        m_block->fillBox(glm::vec3(-0.25f, 0.0f, -0.25f), glm::vec3(0.25f, 0.5f, 0.25f), p.startTemperature);
    }
    khy::MeltVolume* block = m_block.get();
#if KHY_ENABLE_JOLT
    if (m_rigidPieces) {
        // A world of its own: the ground, the standing block (a static
        // collider MeltPieces keeps) and the pieces that broke off.
        khy::RigidWorld::Settings ws;
        ws.threads = 1;
        m_world = std::make_unique<khy::RigidWorld>(ws);
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(3.0f, 0.5f, 3.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        g.friction = 0.8f;
        m_world->add(g);
        m_pieces = std::make_unique<khy::MeltPieces>(*m_world, *m_block);
        m_pieces->options.crumble = m_crumble;
        khy::MeltPieces* pieces = m_pieces.get();
        m_fluid->addCollider([pieces](const glm::vec3& pos, glm::vec3& n) { return pieces->signedDistance(pos, n); });
    } else
#endif
        m_fluid->addCollider([block](const glm::vec3& pos, glm::vec3& n) { return block->signedDistance(pos, n); });
    m_emitAccum = 0.0f;
    // A lava column beside the block, settling as it starts.
    const int side = static_cast<int>(std::ceil(std::cbrt(static_cast<double>(m_fill) / 2.0)));
    for (size_t i = 0; i < m_fill; ++i) {
        const int x = static_cast<int>(i % static_cast<size_t>(side)), z = static_cast<int>((i / static_cast<size_t>(side)) % static_cast<size_t>(side)), y = static_cast<int>(i / (size_t(side) * static_cast<size_t>(side)));
        const float d = kParticleRadius * 2.0f;
        m_fluid->add(glm::vec3(-2.6f + static_cast<float>(x) * d, d * 0.5f + static_cast<float>(y) * d, -2.6f + static_cast<float>(z) * d), glm::vec3(0.0f), m_lavaTemperature, kLava);
    }
}

void MeltDemoModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    const float dt = ctx.fixedDt;
    if (m_pouring) {
        m_emitAccum += m_pourRate * dt;
        while (m_emitAccum >= 1.0f) {
            m_emitAccum -= 1.0f;
            // A stream ~8 cm wide leaving the spout at 1.5 m/s.
            float a = rand01(m_rng) * 6.2831853f, r = std::sqrt(rand01(m_rng)) * 0.04f;
            glm::vec3 p = kSpout + glm::vec3(m_spoutX, 0.0f, 0.0f) + glm::vec3(std::cos(a) * r, rand01(m_rng) * 0.03f, std::sin(a) * r);
            if (!m_fluid->add(p, glm::vec3(0.0f, -1.5f, 0.0f), m_lavaTemperature, kLava)) break;
        }
    }
    khy::Stopwatch sw;
    m_fluid->step(dt);
    const double fluidMs = sw.lapMs();
    m_block->step(dt, *m_fluid);
    const double meltMs = sw.lapMs();
#if KHY_ENABLE_JOLT
    if (m_pieces) {
        m_pieces->step(dt, m_fluid.get());
        m_world->step(dt);
        m_pieces->contacts(m_world->takeContacts());
        m_piecesMs = std::max(sw.lapMs(), m_piecesMs * 0.98); // the recent worst
    }
#endif
    // Smoothed timings for the panel.
    m_fluidMs = m_fluidMs * 0.9 + fluidMs * 0.1;
    m_meltMs = m_meltMs * 0.9 + meltMs * 0.1;
    m_weightMs = std::max(m_block->weightStats().ms, m_weightMs * 0.98); // the recent worst
    // KHY_MELT_LOG=1: what the weight is doing, twice a second (for headless checks).
    static const bool logWeight = std::getenv("KHY_MELT_LOG") != nullptr;
    if (logWeight && ++m_steps % 30 == 0) {
        const khy::MeltVolume::WeightStats& w = m_block->weightStats();
        size_t pieces = 0, crumbled = 0, torn = 0;
#if KHY_ENABLE_JOLT
        if (m_pieces) {
            pieces = m_pieces->stats().pieces;
            crumbled = m_pieces->stats().crumbled;
            torn = m_pieces->stats().torn;
        }
#endif
        khy::log::get("MeltDemo")->info("t {:.1f} s: block {:.0f}%, falling {}, joints crushed {} broken {}, worst {:.0f}%{}, weight {:.2f} ms, melt {:.2f} ms, "
                                        "fluid {:.2f} ms; pieces {} (broke up {}, tore {}), {:.2f} ms",
                                        double(m_steps) / 60.0, double(m_block->solidFraction() * 100.0f), m_block->fallingVoxels(), w.crushed, w.broken,
                                        double(w.worst * 100.0f), w.worst > 10.0f ? " (a neck melted to a sliver: it gives)" : "", w.ms, m_meltMs, m_fluidMs, pieces, crumbled, torn, m_piecesMs);
    }
    // KHY_MELT_FILL: the numbers, every 300 steps (5 s).
    if (m_fill > 0 && (logWeight ? m_steps : ++m_steps) % 300 == 0) {
        const khy::ParticleFluid::SearchStats& st = m_fluid->searchStats();
        khy::log::get("MeltDemo")->info("liquid: {} particles, {:.2f} ms a step on {} thread(s); neighbours on the {} (GPU {:.3f} ms, CPU {:.3f} ms a search; "
                                        "{} GPU searches, {} declined)",
                                        m_fluid->size(), m_fluidMs, m_pool->workers(), m_fluidGpu && !st.onCpu && st.elsewhere ? "GPU" : "CPU", st.elsewhereMs, st.cpuMs,
                                        st.elsewhere, st.declined);
    }
    // KHY_FLUID_GPU_CHECK=1: how often the GPU's neighbours differed from the CPU's.
    if (m_fluidGpu && m_fluidGpu->checkAgainstCpu()) {
        const khy::ParticleFluid::SearchStats& st = m_fluid->searchStats();
        if (st.checks / 120 != m_loggedChecks / 120 || (m_loggedChecks == 0 && st.checks > 0))
            khy::log::get("FluidGpu")->info("check: {} of {} GPU searches differed from the CPU's ({} particles; GPU {:.3f} ms, CPU {:.3f} ms)", st.differed,
                                            st.checks, m_fluid->size(), st.elsewhereMs, st.cpuMs);
        m_loggedChecks = st.checks;
    }
}

void MeltDemoModule::update(const khy::UpdateContext& ctx) {
    // The blocks' file saved again (the editor's Code view): read it and start the block again.
    m_presetCheck += ctx.dt;
    if (m_presetCheck > 1.0f && !m_presetFile.empty()) {
        m_presetCheck = 0.0f;
        std::error_code ec;
        const auto stamp = std::filesystem::last_write_time(m_presetFile, ec);
        if (!ec && stamp != m_presetStamp) {
            loadPresets();
            reset();
        }
    }
    const BlockPreset& p = preset();
    auto upload = [&p](const khy::MeltVolume& vol, khy::DynamicMeshRenderer& mesh) {
        const auto& pos = vol.meshPositions();
        const auto& nrm = vol.meshNormals();
        const auto& glow = vol.meshGlow();
        std::vector<khy::Vertex> v(pos.size());
        for (size_t i = 0; i < pos.size(); ++i) {
            // Near melting: metal glows; everything else looks wet (tinted
            // toward its liquid colour).
            glm::vec3 color = p.incandescent ? p.solidColor : glm::mix(p.solidColor, p.liquidColor, glow[i] * 0.6f);
            v[i] = khy::Vertex{ pos[i], color, nrm[i], glm::vec2(p.incandescent ? glow[i] * 0.8f : 0.0f, 0.0f) };
        }
        mesh.upload(v, vol.meshIndices());
    };
    if (m_block->rebuildMesh()) {
        upload(*m_block, *m_blockMesh);
        m_meshTris = m_block->meshIndices().size() / 3;
    }
#if KHY_ENABLE_JOLT
    // Each piece in its own space (drawn where its body is).
    const size_t n = m_pieces ? m_pieces->count() : 0;
    while (m_pieceMeshes.size() < n) {
        m_pieceMeshes.push_back(std::make_unique<khy::DynamicMeshRenderer>(*m_app));
        m_pieceMeshOf.push_back(nullptr);
    }
    for (size_t i = 0; i < n; ++i) {
        khy::MeltVolume& vol = m_pieces->piece(i);
        if (vol.rebuildMesh() || m_pieceMeshOf[i] != &vol) {
            upload(vol, *m_pieceMeshes[i]);
            m_pieceMeshOf[i] = &vol;
        }
    }
#endif
}

void MeltDemoModule::render(const khy::RenderContext& ctx) {
    m_ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    const BlockPreset& p = preset();
    m_blockMesh->draw(ctx, glm::mat4(1.0f), p.incandescent ? 0.8f : 0.0f, p.incandescent ? 0.35f : 0.25f);
#if KHY_ENABLE_JOLT
    if (m_pieces)
        for (size_t i = 0; i < m_pieces->count() && i < m_pieceMeshes.size(); ++i)
            m_pieceMeshes[i]->draw(ctx, m_pieces->transform(i), p.incandescent ? 0.8f : 0.0f, p.incandescent ? 0.35f : 0.25f);
#endif

    if (m_smoothSurface) m_surface->draw(ctx);
    else m_spheres->draw(ctx, m_sphereScratch);
}

// Particle colours from material and temperature, shared by both drawing
// paths (smooth surface and raw spheres).
void MeltDemoModule::prepass(const khy::PrepassContext& ctx) {
    if (ctx.sceneCovered) return; // only feeds render()
    const BlockPreset& p = preset();
    const auto& pos = m_fluid->positions();
    const auto& temp = m_fluid->temperatures();
    const auto& mat = m_fluid->materials();
    m_sphereScratch.resize(pos.size());
    for (size_t i = 0; i < pos.size(); ++i) {
        khy::SphereImpostorRenderer::Sphere& s = m_sphereScratch[i];
        s.center = pos[i];
        s.radius = kParticleRadius * 1.25f; // a little overlap reads as one liquid, not marbles
        if (mat[i] == kLava) {
            // Glow only while molten (above the 550 C solid point); below
            // it the particle is rock and drawn as dark, rough crust.
            float heat = std::clamp((temp[i] - 550.0f) / 650.0f, 0.0f, 1.0f);
            s.color = glm::mix(glm::vec3(0.1f, 0.085f, 0.075f), glm::vec3(0.35f, 0.08f, 0.02f), std::min(1.0f, heat * 3.0f));
            s.glow = heat;
            s.roughness = heat > 0.0f ? 0.3f : 0.95f;
        } else {
            s.color = p.liquidColor;
            s.glow = p.incandescent ? std::clamp((temp[i] - 550.0f) / 500.0f, 0.0f, 1.0f) : 0.0f;
            s.roughness = 0.15f;
        }
    }
    if (!m_smoothSurface) return;
    m_surfaceScratch.resize(m_sphereScratch.size());
    for (size_t i = 0; i < m_sphereScratch.size(); ++i) {
        const auto& s = m_sphereScratch[i];
        m_surfaceScratch[i] = { s.center, kParticleRadius * 1.6f, s.color, s.glow };
    }
    m_surface->prepass(ctx, m_surfaceScratch);

}

void MeltDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_blockMesh->drawShadow(ctx);
#if KHY_ENABLE_JOLT
    if (m_pieces)
        for (size_t i = 0; i < m_pieces->count() && i < m_pieceMeshes.size(); ++i) m_pieceMeshes[i]->drawShadow(ctx, m_pieces->transform(i));
#endif
}

void MeltDemoModule::defineInput() {
    // The controls every demo shares (khy/DemoControls.h): R2 / a left
    // click pours, the d-pad or the number keys pick the block, LB/RB or
    // Tab its shape.
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    std::vector<std::string> names;
    names.reserve(m_presets.size());
    for (const BlockPreset& p : m_presets) names.push_back(p.name);
    c->items("Block", names, [this] { return m_preset; }, [this](int i) {
        m_preset = i;
        reset();
    });
    c->scenes({ "Block", "Arch", "Table", "Cap on a stalk" }, [this] { return m_shape; }, [this](int i) {
        m_shape = i;
        reset();
    });
    c->relabel(khy::demo_controls::kSceneNext, "Next shape");
    c->relabel(khy::demo_controls::kScenePrev, "Previous shape");
    c->onPress("fire", "pour lava on / off", [this] { m_pouring = !m_pouring; });
    c->onPress("interact", "smooth liquid surface on / off", [this] { m_smoothSurface = !m_smoothSurface; });
    c->onPress(khy::demo_controls::kReset, "start again", [this] { reset(); });
}

// The settings (RmlUi, khy::DemoPanelModule): a controller opens them with
// View, the keyboard with F3, the mouse just clicks.
void MeltDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Melt");
    s.text("{fire} pour  {item.next} next block  {scene.next} next shape  {interact} smooth surface  {reset} start again");
    std::vector<std::string> names;
    names.reserve(m_presets.size());
    for (const BlockPreset& p : m_presets) names.push_back(p.name);
    s.choice("Block", &m_preset, names, [this] { reset(); });
    s.choice("Shape", &m_shape, { "Block", "Arch", "Table", "Cap on a stalk" }, [this] { reset(); });
    s.toggle("Pour lava", &m_pouring);
    s.toggle("Smooth liquid surface", &m_smoothSurface);
    s.slider("Smoothing", khy::DemoPanelModule::Ref<float>([this] { return m_surface ? &m_surface->settings().blurWorldRadius : nullptr; }), 0.01f,
             0.2f, "%.2f m", {}, 0.01f)
        .showIf([this] { return m_smoothSurface; });
    s.slider("Pour at", &m_spoutX, -0.6f, 0.6f, "%.2f m", {}, 0.05f);
    s.slider("Pour rate", &m_pourRate, 30.0f, 400.0f, "%.0f drops/s", {}, 10.0f);
    s.slider("Lava temperature", &m_lavaTemperature, 800.0f, 1400.0f, "%.0f C", {}, 20.0f);
    s.button("Reset", [this] { reset(); });
    s.separator();
    s.text([this] {
        char buf[200];
        float solid = m_block->solidAmount();
#if KHY_ENABLE_JOLT
        if (m_pieces) solid += m_pieces->solidAmount();
#endif
        const float left = m_block->initialSolid() > 0.0f ? solid / m_block->initialSolid() : 0.0f;
        std::snprintf(buf, sizeof(buf), "Block left: %.0f%%%s. Liquid: %zu / %zu particles", static_cast<double>(left * 100.0f),
                      m_block->fallingVoxels() ? ", collapsing" : "", m_fluid->size(), m_fluid->capacity());
        return std::string(buf);
    });
    s.text("Liquid budget full: reset to pour again").showIf([this] { return m_fluid && m_fluid->size() >= m_fluid->capacity(); });
    s.text([this] {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Fluid %.2f ms, melt %.2f ms per step. Block surface: %zu triangles", m_fluidMs, m_meltMs, m_meshTris);
        return std::string(buf);
    });
    s.text([this] {
        char buf[200];
        const khy::ParticleFluid::SearchStats st = m_fluid ? m_fluid->searchStats() : khy::ParticleFluid::SearchStats{};
        if (!m_fluidGpu)
            std::snprintf(buf, sizeof(buf), "Liquid on %d thread(s); neighbours found on the CPU", m_pool ? m_pool->workers() : 1);
        else
            std::snprintf(buf, sizeof(buf), "Liquid on %d thread(s); neighbours on the %s (GPU %.2f ms, CPU %.2f ms a search)", m_pool ? m_pool->workers() : 1,
                          st.onCpu || st.elsewhere == 0 ? "CPU" : "GPU", st.elsewhereMs, st.cpuMs);
        return std::string(buf);
    });
    s.separator();
    s.text("Weight: the block carries itself down to the ground; hot joints get weaker, and what can't be carried comes down.");
    // Live: the block keeps melting as it was, only how it carries itself changes.
    auto applyWeight = [this] {
        const BlockPreset& p = preset();
        khy::MeltMaterial& mm = m_block->material();
        const khy::StressLimits toy = khy::MeltMaterial{}.strength;
        const float k = p.strength * m_strengthScale;
        mm.carriesWeight = m_carriesWeight;
        mm.strength = { toy.compression * k, toy.tension * k, toy.shear * k };
        mm.brick = m_brick == 1 ? 3 : 2;
        m_block->weightChanged();
    };
    s.toggle("Carries its weight", &m_carriesWeight, applyWeight);
    s.slider("Strength", &m_strengthScale, 0.1f, 4.0f, "x%.2f", applyWeight, 0.05f).showIf([this] { return m_carriesWeight; });
    s.choice("Joint size", &m_brick, { "5 cm (finer)", "7.5 cm (cheaper)" }, applyWeight).showIf([this] { return m_carriesWeight; });
    s.text([this] {
        char buf[320];
        const khy::MeltVolume::WeightStats& w = m_block->weightStats();
        // Past 10x it's a neck melted down to a voxel or two carrying what
        // stands on it (bending on a sliver): it gives this step.
        char worst[80];
        if (w.worst > 10.0f) std::snprintf(worst, sizeof(worst), "worst over 1000%% (a neck melted to a sliver: it gives)");
        else std::snprintf(worst, sizeof(worst), "worst at %.0f%% of what it holds", static_cast<double>(w.worst * 100.0f));
        std::snprintf(buf, sizeof(buf), "%zu pieces, %zu joints; %s. Crushed %zu, broke %zu. %.2f ms (of 16.7 ms a frame at 60 fps)", w.nodes, w.bonds, worst,
                      w.crushed, w.broken, m_weightMs);
        return std::string(buf);
    }).showIf([this] { return m_carriesWeight; });
#if KHY_ENABLE_JOLT
    s.separator();
    s.toggle("Pieces fall as bodies", &m_rigidPieces, [this] { reset(); });
    s.slider("Crumble", &m_crumble, 0.0f, 3.0f, "x%.1f", [this] {
        if (m_pieces) m_pieces->options.crumble = m_crumble;
    }, 0.1f).showIf([this] { return m_rigidPieces; });
    s.text([this] {
        char buf[200];
        const khy::MeltPieces::Stats st = m_pieces ? m_pieces->stats() : khy::MeltPieces::Stats{};
        std::snprintf(buf, sizeof(buf), "%zu pieces falling or lying; broke up %zu, tore %zu. %.2f ms (of 16.7 ms a frame at 60 fps)", st.pieces, st.crumbled, st.torn,
                      m_piecesMs);
        return std::string(buf);
    }).showIf([this] { return m_rigidPieces; });
#endif
    s.note("Lava crusts over below 550 C. Ice turns to water that chills the lava; wax and chocolate harden again as they cool; "
           "aluminium glows before it melts.");
}

} // namespace khy_melt
