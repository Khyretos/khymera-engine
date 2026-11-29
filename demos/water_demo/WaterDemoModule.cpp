#include "WaterDemoModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/EditorWatch.h"
#include "khy/Log.h"
#include "khy/Mesh.h"
#include "khy/Profiler.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/RigidBodyModule.h"


#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <typeindex>

namespace khy_water {

namespace {

// The tank's inside: 3 x 1.5 m of floor, walls 1.1 m high. The water's own
// box goes higher (an invisible lid at 2 m) so a splash can rise over the
// walls' tops and fall back in.
const glm::vec3 kTankMin(-1.5f, 0.0f, -0.75f), kTankMax(1.5f, 1.1f, 0.75f);
constexpr float kWaterTop = 2.0f;
constexpr float kWall = 0.1f;
constexpr float kPaddleRest = 1.43f; // the paddle's centre (x) against the right wall
constexpr float kStroke = 0.8f;      // seconds a wave's push takes

float rand01(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

void appendBox(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& color) {
    // Six faces, four corners each, wound counter-clockwise from outside.
    const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        // Two axes across the face; u x w = f, so the corners below go
        // counter-clockwise seen from outside (the front face).
        const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(f, u);
        const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
        const uint32_t base = static_cast<uint32_t>(v.size());
        const glm::vec2 corner[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
        for (const glm::vec2& k : corner) {
            const glm::vec3 p = c + h * (f + u * k.x + w * k.y);
            v.push_back(khy::Vertex{ p, color, f, glm::vec2(0.0f) });
        }
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
}

} // namespace

std::vector<khy::ModuleDependency> WaterDemoModule::dependencies() const {
    return {
        { std::type_index(typeid(khy::RigidBodyModule)), true, "the crates and the paddle are Jolt bodies; they step before the water" },
    };
}

void WaterDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_bodies = app.getModule<khy::RigidBodyModule>();
    m_pool = std::make_unique<khy::TaskPool>(app.resourceBudget().workerThreads);
    // On a GPU with a queue for it (not a software one: KHY_MPM_GPU=1
    // forces it, =0 keeps it on the CPU).
    m_gpu = khy::MpmWaterGpu::create(app.gpu());
    // The GPU's water a step behind, so the frame doesn't wait for it
    // (KHY_MPM_GPU_PIPELINE=0: wait every step, as before).
    if (const char* e = std::getenv("KHY_MPM_GPU_PIPELINE")) m_pipelined = std::string(e) != "0";
    if (m_gpu) m_gpu->setPipelined(m_pipelined);
    // KHY_WATER_CELL=metres: the water's grid spacing. 4 cm on a GPU
    // (the dam: ~150,000 particles), 7 cm on the CPU (~28,000). 3.5 cm took
    // 27 ms a step on an RX 9070 XT (over the 16.7 ms frame), 4 cm 11 ms. At 5 cm a wave in the ice scene's hand-deep pool
    // was gone within two sloshes (the grid smooths everything under ~3
    // cells away, which reads as goo); at 3.5 cm it runs on as at 2.5 cm
    // (tests/test_mpm_water.cpp, AWaveInAShallowPoolKeepsRunning).
    m_cell = m_gpu ? 0.04f : 0.07f;
    // Stiffer water bounces less (a dropped block rebounds 29% of its fall at 12 m/s, 20% at 40): the GPU has the room for twice the substeps.
    m_stiffness = m_gpu ? 24.0f : 12.0f;
    if (const char* e = std::getenv("KHY_WATER_CELL")) m_cell = std::clamp(static_cast<float>(khy::toDouble(e)), 0.02f, 0.2f);
    m_cellCm = m_cell * 100.0f;
    if (const char* e = std::getenv("KHY_WATER_FILTER")) m_narrowRange = std::string(e) != "bilateral";
    if (const char* e = std::getenv("KHY_WATER_SOFT")) m_softThickness = std::string(e) != "0";
    if (const char* e = std::getenv("KHY_WATER_SPRAY")) {
        m_sprayDrops = std::string(e) != "0";
        m_sprayTestOnly = std::string(e) == "test"; // timing: run the test, draw no drops (they stay in the surface)
        m_sprayBalls = std::string(e) == "balls";   // the look before task 140: every lone particle a lit ball
    }
    if (const char* e = std::getenv("KHY_MPM_GPU_CHECK")) m_check = khy::toInt(e) != 0;
    if (const char* e = std::getenv("KHY_WATER_HASH")) m_logHash = khy::toInt(e) != 0;
    if (const char* e = std::getenv("KHY_WATER_CULL")) m_cullInside = std::string(e) != "0";
    if (const char* e = std::getenv("KHY_WATER_SCENE")) m_ice = std::string(e) == "ice";
    defineInput();
    m_surface = std::make_unique<khy::FluidSurfaceRenderer>(app);
    khy::FluidSurfaceRenderer::Settings& s = m_surface->settings();
    s.clearWater = true;
    // Real water takes out about 0.45 red, 0.09 green, 0.06 blue a metre:
    // a hand of it is nearly clear. Twice that here, so a 30 cm tank still
    // shows a hint of blue-green; it was 2.0 / 0.55 / 0.35 with a bright deep
    // colour, which read as milky, like slime ("Murk" in the panel).
    s.absorption = glm::vec3(0.9f, 0.2f, 0.12f);
    s.deepColor = glm::vec3(0.012f, 0.05f, 0.065f);
    // Ice (the ice scene): an opaque surface of its own, pale and frosted;
    // the water in front still refracts it.
    m_iceSurface = std::make_unique<khy::FluidSurfaceRenderer>(app);
    applySurfaceSettings();
    m_spheres = std::make_unique<khy::SphereImpostorRenderer>(app);
    m_spray = std::make_unique<khy::FluidSprayRenderer>(app);
    // Look checks (task 140b): KHY_WATER_SPRAY_OPACITY / _MIST / _SIZE / _STRETCH set the spray's sliders from the start, so a run can sweep them.
    for (const auto& [name, field] : { std::pair<const char*, float*>{ "KHY_WATER_SPRAY_OPACITY", &m_spray->settings().opacity },
                                       { "KHY_WATER_SPRAY_MIST", &m_spray->settings().mist },
                                       { "KHY_WATER_SPRAY_SIZE", &m_spray->settings().size },
                                       { "KHY_WATER_SPRAY_STRETCH", &m_spray->settings().stretch } })
        if (const char* e = std::getenv(name)) *field = std::max(0.0f, static_cast<float>(khy::toDouble(e)));
    m_tank = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_cube = std::make_unique<khy::DynamicMeshRenderer>(app);
    // What the editor's scene tree calls them.
    khy::editor::watch::name(m_surface.get(), "Water");
    khy::editor::watch::name(m_iceSurface.get(), "Ice");
    khy::editor::watch::name(m_spheres.get(), "Particles (debug view)");
    khy::editor::watch::name(m_tank.get(), "Tank");
    khy::editor::watch::name(m_cube.get(), "Floating boxes");
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    appendBox(v, idx, glm::vec3(-0.5f), glm::vec3(0.5f), glm::vec3(1.0f));
    m_cube->upload(v, idx);
    buildTank();
    m_ice ? resetIce() : reset();
    buildPanel();
}

// The tank: floor, back and side walls (the front is left open to look
// in, but holds the water and the crates all the same), and the ground
// round it. Static Jolt boxes under the drawn ones, for the crates.
void WaterDemoModule::buildTank() {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 tile(0.8f, 0.84f, 0.86f), stone(0.42f, 0.4f, 0.37f), ground(0.3f, 0.36f, 0.24f);
    auto wall = [&](const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& color, bool drawn) {
        if (drawn) appendBox(v, idx, lo, hi, color);
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = (hi - lo) * 0.5f;
        d.position = (lo + hi) * 0.5f;
        d.friction = 0.5f;
        m_bodies->world().add(d);
    };
    const glm::vec3 lo = kTankMin, hi = kTankMax;
    wall(glm::vec3(lo.x - kWall, -kWall, lo.z - kWall), glm::vec3(hi.x + kWall, 0.0f, hi.z + kWall), tile, true);                 // floor
    wall(glm::vec3(lo.x - kWall, 0.0f, lo.z - kWall), glm::vec3(hi.x + kWall, hi.y, lo.z), tile, true);                          // back
    wall(glm::vec3(lo.x - kWall, 0.0f, lo.z), glm::vec3(lo.x, hi.y, hi.z), stone, true);                                         // left
    wall(glm::vec3(hi.x, 0.0f, lo.z), glm::vec3(hi.x + kWall, hi.y, hi.z), stone, true);                                         // right
    wall(glm::vec3(lo.x - kWall, 0.0f, hi.z), glm::vec3(hi.x + kWall, kWaterTop, hi.z + kWall), stone, false);                   // front (open)
    wall(glm::vec3(lo.x - kWall, hi.y, lo.z - kWall), glm::vec3(hi.x + kWall, kWaterTop, lo.z), stone, false);                   // over the back,
    wall(glm::vec3(lo.x - kWall, hi.y, lo.z), glm::vec3(lo.x, kWaterTop, hi.z), stone, false);                                   // and the sides:
    wall(glm::vec3(hi.x, hi.y, lo.z), glm::vec3(hi.x + kWall, kWaterTop, hi.z), stone, false);                                   // the water's lid
    appendBox(v, idx, glm::vec3(-8.0f, -0.3f, -8.0f), glm::vec3(8.0f, -kWall, 8.0f), ground);
    m_tank->upload(v, idx);
}

void WaterDemoModule::applySurfaceSettings() {
    const khy::FluidSurfaceRenderer::Filter filter =
        m_narrowRange ? khy::FluidSurfaceRenderer::Filter::NarrowRange : khy::FluidSurfaceRenderer::Filter::Bilateral;
    if (m_surface) {
        khy::FluidSurfaceRenderer::Settings& s = m_surface->settings();
        s.filter = filter;
        s.softThickness = m_softThickness;
        s.particleVolume = m_cell * m_cell * m_cell / 8.0f;
        s.blurWorldRadius = m_cell * m_smoothing;
        s.depthFalloff = m_cell * 1.5f;
        s.blurIterations = m_narrowRange ? 3 : 2;
    }
    if (m_iceSurface) {
        // Ice keeps the bilateral filter (the look Kees OK'd): a narrow
        // range on its steep blocky faces drew vertical streaks.
        khy::FluidSurfaceRenderer::Settings& ice = m_iceSurface->settings();
        ice.filter = khy::FluidSurfaceRenderer::Filter::Bilateral;
        ice.blurWorldRadius = m_cell * m_iceSmoothing;
        ice.depthFalloff = m_cell * 0.8f;
        ice.blurIterations = 1;
    }
}

void WaterDemoModule::applyDetail() {
    m_cell = std::clamp(m_cellCm, 2.0f, 10.0f) * 0.01f;
    applySurfaceSettings();
    m_ice ? resetIce() : reset();
}

void WaterDemoModule::clearCrates() {
    for (const Crate& c : m_crates) m_bodies->world().remove(c.body);
    m_crates.clear();
    if (m_paddle != khy::RigidWorld::kNoBody) m_bodies->world().remove(m_paddle);
    m_paddle = khy::RigidWorld::kNoBody;
}

void WaterDemoModule::reset() {
    clearCrates();
    khy::MpmWater::Params p;
    p.boundsMin = kTankMin;
    p.boundsMax = glm::vec3(kTankMax.x, kWaterTop, kTankMax.z);
    p.cellSize = m_cell;
    p.viscosity = m_viscosity;
    p.soundSpeed = m_stiffness;
    p.tension = m_cohesion;
    m_water = std::make_unique<khy::MpmWater>(p);
    m_water->setTaskPool(m_pool.get());
    m_water->setGpu(m_gpu);
    // The dam: a metre of water 0.8 m deep against the left wall.
    m_water->fill(glm::vec3(kTankMin.x, 0.0f, kTankMin.z), glm::vec3(-0.5f, 0.8f, kTankMax.z));
    // The paddle: a kinematic board at the right wall (makeWave pushes it).
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Kinematic;
    d.halfExtents = glm::vec3(0.04f, 0.45f, kTankMax.z - 0.02f);
    d.position = glm::vec3(kPaddleRest, 0.5f, 0.0f);
    m_paddle = m_bodies->world().add(d);
    m_waveTime = -1.0f;
    // Three wooden crates in the dry half, waiting for the wave.
    for (int i = 0; i < 3; ++i) dropCrate(false);
    m_steps = 0;
}

namespace {
// A ring (torus) as a closed triangle mesh: what MpmWater::fillMesh fills.
void ringMesh(float major, float minor, std::vector<glm::vec3>& v, std::vector<uint32_t>& idx) {
    constexpr int kAround = 32, kTube = 12;
    for (int i = 0; i < kAround; ++i)
        for (int j = 0; j < kTube; ++j) {
            const float a = 6.2831853f * float(i) / kAround, b = 6.2831853f * float(j) / kTube;
            const float r = major + minor * std::cos(b);
            v.emplace_back(r * std::cos(a), minor * std::sin(b), r * std::sin(a));
        }
    for (int i = 0; i < kAround; ++i)
        for (int j = 0; j < kTube; ++j) {
            const uint32_t a = uint32_t(i * kTube + j), b = uint32_t(((i + 1) % kAround) * kTube + j);
            const uint32_t c = uint32_t(((i + 1) % kAround) * kTube + (j + 1) % kTube), d = uint32_t(i * kTube + (j + 1) % kTube);
            idx.insert(idx.end(), { a, b, c, a, c, d });
        }
}
} // namespace

void WaterDemoModule::resetIce() {
    clearCrates();
    khy::MpmWater::Params p;
    p.boundsMin = kTankMin;
    p.boundsMax = glm::vec3(kTankMax.x, kWaterTop, kTankMax.z);
    p.cellSize = m_cell;
    p.viscosity = m_viscosity;
    p.soundSpeed = m_stiffness;
    p.tension = m_cohesion;
    p.thermal = true;
    p.ambientTemperature = 20.0f;
    p.ambientRate = 0.02f; // the room, slowly
    p.thermalDiffusivity = khy::MpmWater::Params{}.thermalDiffusivity * m_meltSpeed;
    m_water = std::make_unique<khy::MpmWater>(p);
    m_water->setTaskPool(m_pool.get());
    m_water->setGpu(m_gpu); // melting and freezing run on the GPU too (G12)
    // Warm water a hand deep over the floor.
    m_water->fill(glm::vec3(kTankMin.x, 0.0f, kTankMin.z), glm::vec3(kTankMax.x, 0.12f, kTankMax.z), glm::vec3(0.0f),
                  khy::MpmWater::Spawn{ 35.0f, false });
    // A freezer under the left third, a hot plate under the right third.
    if (m_freezer) m_water->heatZones().push_back(khy::MpmHeatZone{ glm::vec3(kTankMin.x, -1.0f, kTankMin.z), glm::vec3(-0.6f, 0.4f, kTankMax.z), -30.0f, 0.6f });
    if (m_hotPlate) m_water->heatZones().push_back(khy::MpmHeatZone{ glm::vec3(0.6f, -1.0f, kTankMin.z), glm::vec3(kTankMax.x, 0.06f, kTankMax.z), 90.0f, 0.8f });
    // The paddle stays: it pushes slush and ice too.
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Kinematic;
    d.halfExtents = glm::vec3(0.04f, 0.45f, kTankMax.z - 0.02f);
    d.position = glm::vec3(kPaddleRest, 0.5f, 0.0f);
    m_paddle = m_bodies->world().add(d);
    m_waveTime = -1.0f;
    dropIce();
    m_steps = 0;
}

void WaterDemoModule::dropIce() {
    if (!m_water || !m_water->params().thermal) return;
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    ringMesh(0.22f, 0.09f, v, idx);
    const glm::vec3 at(-0.2f + rand01(m_rng) * 0.6f, 0.6f, -0.2f + rand01(m_rng) * 0.4f);
    const glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), at), rand01(m_rng) * 1.2f, glm::vec3(1.0f, 0.0f, 0.3f));
    m_water->fillMesh(v, idx, place, khy::MpmWater::Spawn{ -15.0f, true });
}

void WaterDemoModule::dropCrate(bool stone) {
    if (m_crates.size() >= 24) return; // MpmWater::kMaxBodies is far off; the scene just gets busy
    const float size = stone ? 0.2f : 0.18f + rand01(m_rng) * 0.12f;
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.halfExtents = glm::vec3(size * 0.5f, size * 0.5f, size * 0.5f * (stone ? 1.0f : 1.4f));
    d.position = glm::vec3(-0.2f + rand01(m_rng) * 1.3f, 1.4f + rand01(m_rng) * 0.3f, -0.4f + rand01(m_rng) * 0.8f);
    d.rotation = glm::angleAxis(rand01(m_rng) * 6.2831853f, glm::normalize(glm::vec3(rand01(m_rng), 1.0f, rand01(m_rng))));
    // Pine is about half as dense as water, granite two and a half times.
    d.density = stone ? 2500.0f : 450.0f + rand01(m_rng) * 200.0f;
    d.friction = 0.5f;
    d.restitution = 0.05f;
    const glm::vec3 color = stone ? glm::vec3(0.45f, 0.45f, 0.47f) : glm::mix(glm::vec3(0.62f, 0.42f, 0.22f), glm::vec3(0.8f, 0.6f, 0.34f), rand01(m_rng));
    m_crates.push_back({ m_bodies->world().add(d), d.halfExtents, color });
}

void WaterDemoModule::makeWave() {
    if (m_waveTime < 0.0f) m_waveTime = 0.0f;
}

void WaterDemoModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    const float dt = ctx.fixedDt;
    khy::RigidWorld& world = m_bodies->world();
    // The paddle: out and back in one smooth stroke (a kinematic body's
    // velocity is what the water feels).
    float x = kPaddleRest;
    if (m_waveTime >= 0.0f) {
        m_waveTime += dt;
        if (m_waveTime >= kStroke) m_waveTime = -1.0f;
        else x = kPaddleRest - 0.35f * std::sin(3.14159265f * m_waveTime / kStroke);
    }
    world.moveKinematic(m_paddle, glm::vec3(x, 0.5f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), dt);

    m_link.pull(world, *m_water);
    const khy::Stopwatch sw;
    // KHY_MPM_GPU_CHECK=1: every 120th step on both, compared.
    if (m_check && m_steps % 120 == 60) {
        m_lastCheck = m_water->checkGpuStep(dt);
        if (m_lastCheck.done)
            khy::log::get("MpmWaterGpu")->info("check: {} particles, GPU and CPU {:.5f} m apart at most ({:.6f} m on average), {:.4f} C apart at most, "
                                               "{} solid on one and liquid on the other; GPU {:.2f} ms, CPU {:.2f} ms",
                                               m_lastCheck.particles, m_lastCheck.maxDifference, m_lastCheck.meanDifference, m_lastCheck.maxTemperatureDifference,
                                               m_lastCheck.phaseMismatches, m_lastCheck.gpuMs, m_lastCheck.cpuMs);
    } else {
        m_water->step(dt);
    }
    const double ms = sw.ms();
    m_stepMs = m_steps == 0 ? ms : m_stepMs * 0.9 + ms * 0.1;
    m_link.push(world, *m_water);

    if (++m_steps % 300 == 0) {
        const khy::MpmWater::Stats& st = m_water->stats();
        khy::log::get("WaterDemo")->info("water: {} particles, {:.2f} ms a step ({} substeps) on the {}; {} bodies in it; fastest {:.2f} m/s; {} GPU steps, {} late",
                                         m_water->size(), m_stepMs, st.substeps, st.gpuSteps > 0 ? "GPU" : "CPU",
                                         m_water->bodies().size(), st.maxSpeed, st.gpuSteps, st.gpuLate);
        {
            // Where the crates are (the pipelined GPU step once lost one out of the water).
            std::string where;
            for (const Crate& c : m_crates) {
                const glm::vec3 p = glm::vec3(m_bodies->world().transform(c.body)[3]);
                char b[64];
                std::snprintf(b, sizeof(b), " (%.2f %.2f %.2f)", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
                where += b;
            }
            khy::log::get("WaterDemo")->info("crates:{}", where);
        }
        if (m_sprayDrops && m_smoothSurface)
            khy::log::get("WaterDemo")->info("spray: {} drops, the test {:.2f} ms a frame (CPU); {} particles buried (left out of the surface's depth)",
                                             m_sprayCount, m_sprayMs, m_insideCount);
        if (m_logHash) {
            // KHY_WATER_HASH=1: a fingerprint of every particle's position,
            // to show two ways of stepping (KHY_MPM_GPU_SORT=0 and 1) give
            // the same water to the last bit (FNV-1a over the floats' bytes).
            uint32_t hash = 2166136261u;
            const std::vector<glm::vec3>& xs = m_water->positions();
            const auto* bytes = reinterpret_cast<const unsigned char*>(xs.data());
            for (size_t i = 0; i < xs.size() * sizeof(glm::vec3); ++i) hash = (hash ^ bytes[i]) * 16777619u;
            khy::log::get("WaterDemo")->info("water hash at step {}: {:08x}", m_steps, hash);
        }
        if (m_water->params().thermal) {
            float lo = 1e9f, hi = -1e9f;
            for (float t : m_water->temperatures()) {
                lo = std::min(lo, t);
                hi = std::max(hi, t);
            }
            khy::log::get("WaterDemo")->info("ice: {} of {} particles frozen, {:.1f} to {:.1f} C", m_water->solidCount(), m_water->size(), lo, hi);
        }
    }
}

void WaterDemoModule::update(const khy::UpdateContext&) {}

void WaterDemoModule::prepass(const khy::PrepassContext& ctx) {
    if (ctx.sceneCovered) return;
    const std::vector<glm::vec3>& x = m_water->positions();
    const std::vector<glm::vec3>& v = m_water->velocities();
    auto foam = [&](size_t i) {
        // Fast water is breaking up: white (a dam break's front runs at
        // 2 to 3 m/s; spray and a wave's crest faster).
        const float s = glm::length(v[i]);
        return std::clamp((s - 2.5f) / 2.5f, 0.0f, 1.0f);
    };
    // The ice scene: frozen particles are drawn as ice (one frosted surface,
    // or pale balls), the rest as water.
    const bool thermal = m_water->params().thermal;
    const std::vector<uint8_t>& solid = m_water->solids();
    m_iceScratch.clear();
    m_iceSurfaceScratch.clear();
    if (thermal && m_smoothSurface && m_iceAsSurface) {
        // A particle part-way melted (slush) is drawn a touch greyer and glassier.
        const std::vector<float>& melt = m_water->meltFractions();
        for (size_t i = 0; i < x.size(); ++i)
            if (solid[i]) m_iceSurfaceScratch.push_back({ x[i], m_cell * 0.62f, glm::mix(glm::vec3(0.86f, 0.93f, 1.0f), glm::vec3(0.62f, 0.78f, 0.88f), melt[i]), 0.0f, 0.0f });
        m_iceSurface->prepass(ctx, m_iceSurfaceScratch);
    } else if (thermal)
        for (size_t i = 0; i < x.size(); ++i)
            if (solid[i]) {
                khy::SphereImpostorRenderer::Sphere s;
                s.center = x[i];
                s.radius = m_cell * 0.42f;
                s.color = glm::vec3(0.8f, 0.9f, 1.0f);
                s.glow = 0.0f;
                s.roughness = 0.25f;
                m_iceScratch.push_back(s);
            }
    if (m_smoothSurface) {
        m_surfaceScratch.clear();
        const float r = m_cell * 0.55f;
        // Spray: a particle with little water around it (a drop flung off a
        // splash) is drawn as a small bright drop, not as part of the
        // surface: in the surface each one became a see-through glass ball
        // standing on the water (Kees: "transparent balls"). The diffuse
        // particles of Ihmsen et al. 2012, in their simplest form.
        m_sprayCount = 0;
        m_drops.clear();
        if (m_sprayDrops || m_cullInside) countNeighbours(x);
        // Split over the threads in fixed runs (PF2: 150k particles cost
        // the frame ~1 ms on one thread): first what each particle is and
        // how many surface particles each run has, then each run writes
        // its own part of the list. Same list, same order as one thread.
        // Particles buried inside the water (inside(), "Draw the water's
        // inside" off) go after the rest: the surface's depth pass leaves
        // them out, its thickness pass still counts them.
        // kFilm (task 140): a lone particle that hardly moves is not spray but
        // a thin film of water left on the floor or a wall: part of the
        // surface, drawn bigger so the film's sparse particles join up.
        enum Kind : uint8_t { kSkip, kSurface, kDrop, kSprayInSurface, kInside, kFilm };
        // Slow and lying on the floor or against a wall: a drop at the top
        // of its flight is slow too, but in the air, and stays spray. So
        // does a drop left on its own on a wall (under a cell's worth of
        // water round it): drawn bigger in the surface it was a white bead,
        // as a spray drop it is a faint glint.
        const float minSpeed2 = m_sprayMinSpeed * m_sprayMinSpeed;
        const float film = 1.5f * m_cell;
        auto onTankSide = [&](const glm::vec3& p) {
            return p.y - kTankMin.y < film || p.x - kTankMin.x < film || kTankMax.x - p.x < film || p.z - kTankMin.z < film ||
                   kTankMax.z - p.z < film;
        };
        const size_t n = x.size();
        const size_t runs = (n + kRun - 1) / kRun;
        m_kind.resize(n);
        m_runStart.assign(runs + 1, 0);
        m_runInside.assign(runs + 1, 0);
        m_pool->run(runs, [&](size_t run) {
            const size_t begin = run * kRun, end = std::min(n, begin + kRun);
            uint32_t surface = 0, inside = 0;
            for (size_t i = begin; i < end; ++i) {
                uint8_t kind = kSkip;
                if (!thermal || !solid[i]) {
                    const bool spray = m_sprayDrops && isSpray(i);
                    kind = !spray ? (m_cullInside && isInside(i) ? kInside : kSurface) : m_sprayTestOnly ? kSprayInSurface : kDrop;
                    if (kind == kDrop && !m_sprayBalls && glm::dot(v[i], v[i]) < minSpeed2 && onTankSide(x[i]) &&
                        m_cellOf[i] != UINT32_MAX && m_counts[m_cellOf[i]] >= kFilmCount)
                        kind = kFilm;
                }
                m_kind[i] = kind;
                surface += kind == kSurface || kind == kSprayInSurface || kind == kFilm ? 1u : 0u;
                inside += kind == kInside ? 1u : 0u;
            }
            m_runStart[run + 1] = surface;
            m_runInside[run + 1] = inside;
        });
        for (size_t run = 0; run < runs; ++run) {
            m_runStart[run + 1] += m_runStart[run];
            m_runInside[run + 1] += m_runInside[run];
        }
        const size_t outer = m_runStart[runs];
        for (size_t i = 0; i < n; ++i) {
            if (m_kind[i] == kSprayInSurface) ++m_sprayCount;
            if (m_kind[i] != kDrop) continue;
            ++m_sprayCount;
            if (!m_sprayBalls) {
                // A soft streak along its flight (khy::FluidSprayRenderer): the
                // lonelier, the clearer it reads as a drop on its own.
                const uint32_t c = m_cellOf[i];
                const float alone = c == UINT32_MAX ? 1.0f : 1.0f - static_cast<float>(m_counts[c]) / 24.0f;
                m_drops.push_back({ x[i], v[i], m_cell * 0.3f, 0.6f + 0.4f * alone });
                continue;
            }
            khy::SphereImpostorRenderer::Sphere d;
            d.center = x[i];
            d.radius = m_cell * 0.2f;
            d.color = glm::vec3(0.85f, 0.92f, 0.97f);
            d.glow = 0.0f;
            d.roughness = 0.15f;
            m_iceScratch.push_back(d);
        }
        m_surfaceScratch.resize(outer + m_runInside[runs]);
        m_pool->run(runs, [&](size_t run) {
            const size_t begin = run * kRun, end = std::min(n, begin + kRun);
            size_t out = m_runStart[run], in = outer + m_runInside[run];
            for (size_t i = begin; i < end; ++i) {
                if (m_kind[i] == kSkip || m_kind[i] == kDrop) continue;
                khy::FluidSurfaceRenderer::Particle q{ x[i], m_kind[i] == kFilm ? r * m_filmSpread : r, glm::vec3(0.55f, 0.75f, 0.85f), 0.0f, foam(i) };
                if (thermal && m_heatTint) {
                    // Room temperature (20 C) stays clear; 50 C is fully red, -10 C fully blue.
                    const float t = m_water->temperatures()[i] - 20.0f;
                    q.color = t > 0.0f ? glm::vec3(1.0f, 0.45f, 0.3f) : glm::vec3(0.4f, 0.65f, 1.0f);
                    q.glow = m_heatTintStrength * std::clamp(std::abs(t) / 30.0f, 0.0f, 1.0f);
                }
                m_surfaceScratch[m_kind[i] == kInside ? in++ : out++] = q;
            }
        });
        m_insideCount = m_runInside[runs];
        m_surface->prepass(ctx, m_surfaceScratch, outer);
    } else {
        // Raw particles, coloured by speed: still blue to fast white.
        m_sphereScratch.resize(x.size());
        for (size_t i = 0; i < x.size(); ++i) {
            khy::SphereImpostorRenderer::Sphere& s = m_sphereScratch[i];
            s.center = x[i];
            s.radius = m_cell * 0.25f;
            s.color = glm::mix(glm::vec3(0.1f, 0.3f, 0.7f), glm::vec3(0.95f), foam(i));
            if (thermal) // by temperature: blue cold, red hot
                s.color = glm::mix(glm::vec3(0.2f, 0.4f, 1.0f), glm::vec3(1.0f, 0.25f, 0.1f),
                                   std::clamp((m_water->temperatures()[i] + 10.0f) / 80.0f, 0.0f, 1.0f));
            s.glow = 0.0f;
            s.roughness = 0.3f;
        }
    }
}

void WaterDemoModule::countNeighbours(const std::vector<glm::vec3>& x) {
    // Particles per cell on a fixed grid over the water's box, then each
    // cell's 3x3x3 sum (three box passes along x, y, z): a particle's
    // neighbourhood in O(1). Flat indices and no per-cell bounds math: the
    // first version (glm clamps per lookup, a box fitted to the particles
    // each frame) cost the Radeon PC ~9 ms a frame at 150k particles.
    const auto t0 = std::chrono::steady_clock::now();
    const glm::vec3 lo(kTankMin.x, kTankMin.y, kTankMin.z), hi(kTankMax.x, kWaterTop, kTankMax.z);
    const float inv = 1.0f / m_cell;
    const glm::ivec3 dims = glm::ivec3(glm::ceil((hi - lo) * inv)) + 1;
    const size_t sx = 1, sy = static_cast<size_t>(dims.x), sz = sy * static_cast<size_t>(dims.y);
    const size_t n = sz * static_cast<size_t>(dims.z);
    m_counts.assign(n, 0);
    m_cellOf.resize(x.size());
    // Each particle's cell, over the threads (the counting after it is a
    // plain loop of adds).
    khy::TaskPool::forRanges(m_pool.get(), x.size(), kRun, [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            const glm::vec3 g = (x[i] - lo) * inv;
            if (!(g.x >= 0.0f && g.y >= 0.0f && g.z >= 0.0f && g.x < float(dims.x) && g.y < float(dims.y) && g.z < float(dims.z))) {
                m_cellOf[i] = UINT32_MAX; // outside the box (or not a number): spray
                continue;
            }
            m_cellOf[i] = static_cast<uint32_t>(static_cast<size_t>(g.x) * sx + static_cast<size_t>(g.y) * sy + static_cast<size_t>(g.z) * sz);
        }
    });
    // Only the rows up to the highest particle (+1): the box is 2 m tall,
    // the water mostly a hand deep.
    int top = 0;
    for (const uint32_t c : m_cellOf) {
        if (c == UINT32_MAX) continue;
        if (m_counts[c] < 65535) ++m_counts[c];
        top = std::max(top, static_cast<int>((c / sy) % static_cast<size_t>(dims.y)));
    }
    const int nx = dims.x, ny = std::min(dims.y, top + 2), nz = dims.z;
    m_countTmp.resize(n);
    for (int axis = 0; axis < 3; ++axis) {
        std::swap(m_countTmp, m_counts); // last pass's sums are this pass's input
        const uint16_t* src = m_countTmp.data();
        uint16_t* dst = m_counts.data();
        const size_t st = axis == 0 ? sx : axis == 1 ? sy : sz;
        const int count = axis == 0 ? nx : axis == 1 ? ny : nz;
        // A layer of z a task: each writes only its own layer.
        m_pool->run(static_cast<size_t>(nz), [&, src, dst, st, count](size_t layer) {
            const int z = static_cast<int>(layer);
            for (int y = 0; y < ny; ++y) {
                const size_t row = static_cast<size_t>(z) * sz + static_cast<size_t>(y) * sy;
                for (int xx = 0; xx < nx; ++xx) {
                    const size_t c = row + static_cast<size_t>(xx);
                    const int along = axis == 0 ? xx : axis == 1 ? y : z;
                    unsigned sum = src[c];
                    if (along > 0) sum += src[c - st];
                    if (along + 1 < count) sum += src[c + st];
                    dst[c] = static_cast<uint16_t>(std::min(sum, 65535u));
                }
            }
        });
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_sprayMs = m_sprayMs * 0.95 + ms * 0.05;
}

bool WaterDemoModule::isInside(size_t i) const {
    // Buried: its whole 3x3x3 neighbourhood is full of water (a cell holds
    // 8, so 216 at rest; kInsideCount leaves room for a few missing), so
    // the particles around it hide it from every side, and none of its
    // neighbours' cells is outside the tank (those count 0).
    const uint32_t c = m_cellOf[i];
    return c != UINT32_MAX && m_counts[c] >= kInsideCount;
}

bool WaterDemoModule::isSpray(size_t i) const {
    // A cell of water holds 8 particles, so a full 3x3x3 neighbourhood 216;
    // fewer than 24 (three cells' worth) is a drop or a thin spray.
    const uint32_t c = m_cellOf[i];
    return c == UINT32_MAX || m_counts[c] < 24;
}

void WaterDemoModule::render(const khy::RenderContext& ctx) {
    m_tank->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    const khy::RigidWorld& world = m_bodies->world();
    for (const Crate& c : m_crates) m_cube->draw(ctx, glm::scale(world.transform(c.body), c.halfExtents * 2.0f), 0.0f, 0.75f);
    // The paddle, dark wood.
    const glm::mat4 paddle = glm::scale(world.transform(m_paddle), glm::vec3(0.08f, 0.9f, (kTankMax.z - 0.02f) * 2.0f));
    m_cube->draw(ctx, paddle, 0.0f, 0.7f);
    if (!m_smoothSurface) m_spheres->draw(ctx, m_sphereScratch);
    else {
        if (!m_iceSurfaceScratch.empty()) m_iceSurface->draw(ctx);
        if (!m_iceScratch.empty()) m_spheres->draw(ctx, m_iceScratch); // ice balls and spray drops
    }
}

void WaterDemoModule::renderTranslucent(const khy::RenderContext& ctx) {
    if (!m_smoothSurface) return;
    m_surface->drawWater(ctx);
    m_spray->draw(ctx, m_drops); // after the water: spray flies in front of it
}

void WaterDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_tank->drawShadow(ctx);
    const khy::RigidWorld& world = m_bodies->world();
    for (const Crate& c : m_crates) m_cube->drawShadow(ctx, glm::scale(world.transform(c.body), c.halfExtents * 2.0f));
}

void WaterDemoModule::defineInput() {
    // The controls every demo shares (khy/DemoControls.h): WASD / left stick
    // move the view, right stick or a right-drag turns it, and the demo's
    // actions sit on the shared buttons with the bar saying which is which.
    auto* c = m_app->getModule<khy::DemoControlsModule>();
    if (!c) return;
    c->onPress("fire", "make a wave", [this] { makeWave(); });
    c->onPress(khy::demo_controls::kUse, "drop a crate", [this] { dropCrate(false); });
    c->onPress("interact", "drop a stone block", [this] { dropCrate(true); });
    c->onPress(khy::demo_controls::kReset, "the dam breaks again", [this] { reset(); }, [this] { return !m_ice; });
    c->onPress(khy::demo_controls::kReset, "start the ice again", [this] { resetIce(); }, [this] { return m_ice; });
    c->items("Water", { "Clear water", "Particles" }, [this] { return m_smoothSurface ? 0 : 1; }, [this](int i) { m_smoothSurface = i == 0; });
    c->relabel("fire", "Make a wave");
    c->relabel(khy::demo_controls::kUse, "Drop a crate");
    c->relabel("interact", "Drop a stone block");
    c->relabel(khy::demo_controls::kReset, "Start the scene again");
}

void WaterDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Water");
    s.text("{fire} wave  {use} crate  {interact} stone  {item.next} clear water / particles  {reset} the dam breaks again");
    s.button("Make a wave", [this] { makeWave(); });
    s.button("Drop a crate", [this] { dropCrate(false); });
    s.button("Drop a stone block", [this] { dropCrate(true); });
    s.button("Break the dam again", [this] {
        m_ice = false;
        reset();
    });
    s.button("Ice scene: melt and freeze", [this] {
        m_ice = true;
        resetIce();
    });
    s.button("Drop an ice ring", [this] { dropIce(); }).showIf([this] { return m_ice; });
    s.toggle("Freezer (left)", &m_freezer, [this] { resetIce(); }).showIf([this] { return m_ice; });
    s.toggle("Hot plate (right)", &m_hotPlate, [this] { resetIce(); }).showIf([this] { return m_ice; });
    s.slider("Melt speed", &m_meltSpeed, 0.5f, 8.0f, "%.1fx",
             [this] { if (m_water) m_water->setThermalDiffusivity(khy::MpmWater::Params{}.thermalDiffusivity * m_meltSpeed); }, 0.5f)
        .showIf([this] { return m_ice; });
    s.toggle("Heat tint (warm red, cold blue)", &m_heatTint).showIf([this] { return m_ice && m_smoothSurface; });
    s.slider("Heat tint strength", &m_heatTintStrength, 0.0f, 1.0f, "%.2f", {}, 0.05f)
        .showIf([this] { return m_ice && m_smoothSurface && m_heatTint; });
    s.text([this] {
        char buf[160];
        float lo = 1e9f, hi = -1e9f;
        for (float t : m_water->temperatures()) {
            lo = std::min(lo, t);
            hi = std::max(hi, t);
        }
        std::snprintf(buf, sizeof(buf), "%zu of %zu particles frozen; %.0f to %.0f C", m_water->solidCount(), m_water->size(),
                      static_cast<double>(lo), static_cast<double>(hi));
        return std::string(buf);
    }).showIf([this] { return m_ice; });
    // Smaller cells: finer water (waves and ripples last, thin layers flow)
    // for more particles and GPU time.
    s.toggle("GPU water runs alongside the frame (shown 1/60 s late)", &m_pipelined, [this] {
         if (m_gpu) m_gpu->setPipelined(m_pipelined);
     }).showIf([this] { return m_gpu != nullptr; });
    s.slider("Water detail (cell size; starts again)", &m_cellCm, 2.5f, 7.0f, "%.1f cm", [this] { applyDetail(); }, 0.5f);
    s.toggle("Narrow-range surface filter (off: the older bilateral one)", &m_narrowRange, [this] { applySurfaceSettings(); })
        .showIf([this] { return m_smoothSurface; });
    s.toggle("Soft water colour (off: a see-through ball a particle)", &m_softThickness, [this] { applySurfaceSettings(); })
        .showIf([this] { return m_smoothSurface; });
    s.toggle("Spray as drops (off: every particle part of the surface)", &m_sprayDrops).showIf([this] { return m_smoothSurface; });
    // Task 140: how the spray looks. Every number here is also FluidSprayRenderer::Settings for games,
    // and the player's "Splash spray" (graphics.waterSpray) scales the amount.
    auto spray = [this] { return m_smoothSurface && m_sprayDrops; };
    auto streaks = [this] { return m_smoothSurface && m_sprayDrops && !m_sprayBalls; };
    s.toggle("Spray as balls (the old look; off: soft streaks)", &m_sprayBalls).showIf(spray);
    s.slider("Spray amount", khy::DemoPanelModule::Ref<float>([this] { return &m_spray->settings().opacity; }), 0.0f, 1.0f, "%.2f", {}, 0.05f)
        .showIf(streaks);
    s.slider("Spray drop size", khy::DemoPanelModule::Ref<float>([this] { return &m_spray->settings().size; }), 0.3f, 2.5f, "%.2fx", {}, 0.05f)
        .showIf(streaks);
    s.slider("Spray streak (motion blur)", khy::DemoPanelModule::Ref<float>([this] { return &m_spray->settings().stretch; }), 0.0f, 0.06f,
             "%.3f s", {}, 0.005f)
        .showIf(streaks);
    s.slider("Spray mist (clear drops .. white)", khy::DemoPanelModule::Ref<float>([this] { return &m_spray->settings().mist; }), 0.0f, 1.0f,
             "%.2f", {}, 0.05f)
        .showIf(streaks);
    s.slider("Spray from (slower lone water is a film)", &m_sprayMinSpeed, 0.0f, 3.0f, "%.1f m/s", {}, 0.1f).showIf(streaks);
    s.slider("Thin film joins up", &m_filmSpread, 1.0f, 2.5f, "%.2fx", {}, 0.05f).showIf(streaks);
    s.toggle("Skip buried particles in the surface's depth (off: draw them all)", &m_cullInside).showIf([this] { return m_smoothSurface; });
    s.toggle("Clear water", &m_smoothSurface);
    s.toggle("Ice as a surface (off: a ball a particle)", &m_iceAsSurface).showIf([this] { return m_ice && m_smoothSurface; });
    s.slider("Ice smoothing", &m_iceSmoothing, 0.2f, 1.5f, "%.2f cells",
             [this] { applySurfaceSettings(); }, 0.05f)
        .showIf([this] { return m_ice && m_smoothSurface && m_iceAsSurface; });
    s.slider("Thickness (viscosity)", &m_viscosity, 0.0f, 0.02f, "%.3f m2/s", [this] { m_water->setViscosity(m_viscosity); }, 0.001f);
    s.slider("Stiffness (sound speed)", &m_stiffness, 8.0f, 40.0f, "%.0f m/s", [this] { m_water->setSoundSpeed(m_stiffness); }, 1.0f);
    s.slider("Cohesion (pull)", &m_cohesion, 0.0f, 0.03f, "%.3f", [this] { m_water->setTension(m_cohesion); }, 0.001f);
    s.slider("Surface smoothing", &m_smoothing, 0.3f, 2.0f, "%.2f cells",
             [this] { applySurfaceSettings(); }, 0.05f)
        .showIf([this] { return m_smoothSurface; });
    s.slider("Murk (red)", khy::DemoPanelModule::Ref<float>([this] { return m_surface ? &m_surface->settings().absorption.x : nullptr; }), 0.0f, 3.0f,
             "%.2f /m", {}, 0.05f)
        .showIf([this] { return m_smoothSurface; });
    s.slider("Refraction", khy::DemoPanelModule::Ref<float>([this] { return m_surface ? &m_surface->settings().refraction : nullptr; }), 0.0f, 0.1f, "%.3f",
             {}, 0.005f)
        .showIf([this] { return m_smoothSurface; });
    s.separator();
    s.text([this] {
        char buf[220];
        const khy::MpmWater::Stats& st = m_water->stats();
        std::snprintf(buf, sizeof(buf), "%zu particles, %.1f cm cells, on the %s: %.2f ms a step (%d substeps)", m_water->size(),
                      static_cast<double>(m_cell * 100.0f), m_water->onGpu() ? "GPU" : "CPU", m_stepMs, st.substeps);
        return std::string(buf);
    });
    s.text([this] {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%zu crates, %zu bodies in the water. Fastest water %.1f m/s", m_crates.size(), m_water->bodies().size(),
                      static_cast<double>(m_water->stats().maxSpeed));
        return std::string(buf);
    });
    s.text([this] {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "GPU check: %zu particles %.2f mm apart at most (GPU %.2f ms, CPU %.2f ms)", m_lastCheck.particles,
                      static_cast<double>(m_lastCheck.maxDifference * 1000.0f), m_lastCheck.gpuMs, m_lastCheck.cpuMs);
        return std::string(buf);
    }).showIf([this] { return m_lastCheck.done; });
    s.note("MLS-MPM water (Hu et al. 2018): particles on a grid, no neighbour search. Wooden crates float about half under; the stone one sinks. "
           "The front of the tank is open to look in, but holds the water.");
}

} // namespace khy_water
