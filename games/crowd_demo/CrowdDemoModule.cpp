#include "CrowdDemoModule.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/ModelAsset.h"
#include "kke/Profiler.h"
#include "kke/SceneLoader.h"
#include "kke/TaskPool.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/OrbitCameraModule.h"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numeric>
#include <thread>
#include <typeindex>

namespace kke_crowd {

namespace fs = std::filesystem;

namespace {

constexpr std::array<uint32_t, 8> kPlaneCounts{ 1000, 10000, 50000, 100000, 250000, 500000, 1000000, 2000000 };
constexpr const char* kCityPacks[] = { "POLYGON_City_SourceFiles", "POLYGON_City" };
constexpr float kBudgetMs = 1000.0f / 60.0f;

float percentile(std::vector<float> v, float p) {
    if (v.empty()) return 0.0f;
    const size_t k = std::min(v.size() - 1, static_cast<size_t>(p * static_cast<float>(v.size() - 1) + 0.5f));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}
float mean(const std::vector<float>& v) { return v.empty() ? 0.0f : std::accumulate(v.begin(), v.end(), 0.0f) / static_cast<float>(v.size()); }

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), f, a, b, c, d);
    return buf;
}

std::string thousands(uint64_t n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

} // namespace

CrowdDemoModule::CrowdDemoModule() = default;
CrowdDemoModule::~CrowdDemoModule() = default;

std::vector<kke::ModuleDependency> CrowdDemoModule::dependencies() const {
    return { { std::type_index(typeid(kke::ModelModule)), true, "draws the town" },
             { std::type_index(typeid(kke::BigCrowdModule)), true, "draws the people" } };
}

// ---------------------------------------------------------------- assets and bodies

void CrowdDemoModule::findAssets() {
    const char* base = SDL_GetBasePath();
    m_packDir = kke::findAssetFolder("assets/synty", { "KKE_ASSETS_DIR", "KKE_SYNTY_DIR" }, base ? base : "");
    if (!m_packDir.empty()) m_catalog = kke::AssetCatalog::scan(m_packDir);
    const std::string animDir = kke::findAssetFolder("assets/animations", { "KKE_ANIMATIONS_DIR" }, base ? base : "");
    if (!animDir.empty()) m_ualFile = (fs::path(animDir) / "UAL1_Standard.fbx").string();
    m_city = !m_packDir.empty() && m_catalog.find("SM_Env_Road_01") && m_catalog.find("SK_Character_Male_Hoodie");
    kke::log::get(name())->info("POLYGON City {} (asset folder '{}'), animation library '{}'", m_city ? "found" : "NOT found", m_packDir, m_ualFile);
}

// Every POLYGON City person, baked once: three levels of detail, every clip the
// crowd plays, a card for the far ones. Without the pack: the animation
// library's own mannequin.
void CrowdDemoModule::bakeBodies() {
    auto log = kke::log::get(name());
    if (m_ualFile.empty() || !fs::exists(m_ualFile)) {
        log->error("no animation library (assets/animations/UAL1_Standard.fbx): no people");
        return;
    }
    const kke::ModelData ual = kke::loadModel(m_ualFile);
    std::vector<kke::ModelData> sources;
    std::vector<std::vector<std::string>> variants;
    if (m_city) {
        for (const kke::CatalogAsset& a : m_catalog.assets) {
            if (!a.skinned || a.name.rfind("SK_Character_", 0) != 0 || a.pack != "POLYGON_City_Characters") continue;
            kke::ModelLoadOptions o = kke::packLoadOptions(m_catalog, a);
            o.loadAnimations = false;
            try {
                sources.push_back(kke::loadModel(a.path, o));
            } catch (const std::exception& e) {
                log->warn("{}: {}", a.name, e.what());
                continue;
            }
            const kke::CatalogPack* pack = m_catalog.pack(a.pack);
            variants.push_back(pack ? pack->textureVariants : std::vector<std::string>{});
        }
    }
    if (sources.empty()) {
        log->info("no POLYGON City people: the mannequin of the animation library walks instead");
        sources.push_back(ual);
        variants.emplace_back();
    }
    // Baked in parallel: each body is its own work.
    std::vector<kke::CrowdBodyBake> bakes(sources.size());
    std::vector<std::string> errors(sources.size());
    {
        kke::TaskPool pool(std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 2));
        pool.run(sources.size(), [&](size_t i) {
            try {
                bakes[i] = kke::bakeCrowdBody(sources[i], ual);
            } catch (const std::exception& e) {
                errors[i] = e.what();
            }
        });
    }
    m_variants.clear();
    std::vector<kke::CrowdTown::BodyClips> clips;
    for (size_t i = 0; i < bakes.size(); ++i) {
        if (!errors[i].empty()) {
            log->warn("{}: not baked ({})", sources[i].sourcePath, errors[i]);
            continue;
        }
        bakes[i].name = fs::path(sources[i].sourcePath).stem().string();
        clips.push_back(kke::CrowdTown::clipsOf(bakes[i]));
        const int id = m_crowd->addBody(std::move(bakes[i]), variants[i]);
        if (id < 0) continue;
        m_variants.push_back(m_crowd->variantCounts()[static_cast<size_t>(id)]);
    }
    m_town.setBodyClips(std::move(clips));
    log->info("{} people baked, {} colour variants each", m_variants.size(), m_variants.empty() ? 0u : m_variants.front());
}

kke::ModelModule::ModelId CrowdDemoModule::modelFor(const std::string& model, bool optional) {
    auto it = m_modelIds.find(model);
    if (it != m_modelIds.end()) return it->second;
    kke::ModelModule::ModelId id = 0;
    const kke::CatalogAsset* a = nullptr;
    for (const char* pack : kCityPacks)
        if (!a) a = m_catalog.find(model, { pack });
    if (!a) a = m_catalog.find(model);
    if (a) {
        try {
            id = m_models->load(a->path, kke::packLoadOptions(m_catalog, *a));
        } catch (const std::exception& e) {
            kke::log::get(name())->warn("{}: {}", model, e.what());
        }
    } else if (optional) {
        kke::log::get(name())->info("{} is not in the asset folder (its stand-in is used)", model);
    } else {
        kke::log::get(name())->warn("{} is not in the asset folder", model);
    }
    m_modelIds[model] = id;
    return id;
}

// A flat checkerboard of `squares` x `squares` (two colours), `side` metres, its top at y.
void CrowdDemoModule::makeGround(float side, float y, float squares, glm::vec3 a, glm::vec3 b) {
    kke::ModelData d;
    d.materials.resize(2);
    d.materials[0].baseColor = a;
    d.materials[1].baseColor = b;
    d.materials[0].roughness = d.materials[1].roughness = 0.95f;
    d.meshes.resize(2);
    d.meshes[0].material = 0;
    d.meshes[1].material = 1;
    const int n = std::max(1, static_cast<int>(squares));
    const float s = side / static_cast<float>(n), h = side * 0.5f;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            kke::ModelMesh& m = d.meshes[static_cast<size_t>((i + j) & 1)];
            const uint32_t v = static_cast<uint32_t>(m.vertices.size());
            const float x0 = -h + static_cast<float>(i) * s, z0 = -h + static_cast<float>(j) * s;
            for (const glm::vec2& c : { glm::vec2(x0, z0), glm::vec2(x0 + s, z0), glm::vec2(x0 + s, z0 + s), glm::vec2(x0, z0 + s) }) {
                kke::ModelVertex mv;
                mv.position = glm::vec3(c.x, y, c.y);
                mv.normal = glm::vec3(0, 1, 0);
                mv.uv = glm::vec2(c.x, c.y) / s;
                m.vertices.push_back(mv);
            }
            // Counter-clockwise from above (ModelModule's front faces).
            for (uint32_t k : { 0u, 2u, 1u, 0u, 3u, 2u }) m.indices.push_back(v + k);
        }
    // One colour: no empty second part (a GPU buffer can't be empty).
    if (d.meshes[1].vertices.empty()) d.meshes.pop_back();
    d.boundsMin = glm::vec3(-h, y, -h);
    d.boundsMax = glm::vec3(h, y, h);
    const std::string key = "crowd_ground_" + std::to_string(static_cast<int>(side)) + "_" + std::to_string(n);
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key, true);
    m_instances.push_back(m_models->spawn(id));
}

// The walk lights' lenses: a small glowing box, one model red and one green
// (a model's glow is shared by its copies), both at every signal, one shown.
void CrowdDemoModule::makeSignals() {
    if (m_layout.signals.empty()) return;
    auto lens = [&](const char* key, glm::vec3 colour) {
        if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
        kke::ModelData d;
        d.materials.resize(1);
        d.materials[0].baseColor = colour * 0.3f;
        // Bright enough to glow, not so bright that the tone map bleaches red to peach.
        d.materials[0].emissive = colour * 2.0f;
        d.meshes.resize(1);
        kke::ModelMesh& m = d.meshes[0];
        // A panel 0.28 x 0.28, 1.6 cm thick, on the light box's face.
        const glm::vec3 h(0.14f, 0.14f, 0.008f);
        const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        for (const glm::vec3& f : n) {
            // Two axes across the face, so u x v = f (counter-clockwise seen from outside).
            const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
            const glm::vec3 v = glm::cross(f, u);
            const uint32_t base = static_cast<uint32_t>(m.vertices.size());
            for (const glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
                kke::ModelVertex mv;
                mv.position = (f + u * c.x + v * c.y) * h;
                mv.normal = f;
                m.vertices.push_back(mv);
            }
            for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + k);
        }
        d.boundsMin = -h;
        d.boundsMax = h;
        const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
        m_modelIds[key] = id;
        return id;
    };
    const kke::ModelModule::ModelId red = lens("crowd_signal_red", glm::vec3(1.0f, 0.02f, 0.0f));
    const kke::ModelModule::ModelId green = lens("crowd_signal_green", glm::vec3(0.05f, 1.0f, 0.25f));
    for (const TownSignal& sg : m_layout.signals) {
        const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), sg.pos), glm::radians(sg.yaw), glm::vec3(0, 1, 0));
        Signal s{ m_models->spawn(red, t), m_models->spawn(green, t), sg.group };
        m_instances.push_back(s.red);
        m_instances.push_back(s.green);
        m_signals.push_back(s);
    }
    m_signalGreen = -1;
}

// Each crossing's lens shows its light: green to walk, red to wait.
void CrowdDemoModule::updateSignals() {
    if (m_signals.empty()) return;
    const int green0 = m_town.lightGreen(0) ? 1 : 0;
    if (green0 == m_signalGreen) return;
    m_signalGreen = green0;
    for (const Signal& s : m_signals) {
        const bool go = m_town.lightGreen(s.group);
        m_models->setVisible(s.green, go);
        m_models->setVisible(s.red, !go);
    }
}

// ---------------------------------------------------------------- scenes

void CrowdDemoModule::clearScene() {
    for (kke::ModelModule::InstanceId i : m_instances)
        if (i) m_models->remove(i);
    m_instances.clear();
    m_signals.clear();
    m_signalGreen = -1;
    m_crowd->stop();
    m_town.clear();
    m_agents.clear();
}

void CrowdDemoModule::buildTown() {
    TownOptions o;
    m_layout = kke_crowd::buildTown(o);
    m_app->camera().farPlane = std::max(600.0f, m_layout.extent * 3.0f);
    // Beyond the town: a plain ground to the horizon.
    makeGround(m_layout.extent * 6.0f, -0.02f, 1.0f, glm::vec3(0.36f, 0.38f, 0.34f), glm::vec3(0.36f, 0.38f, 0.34f));
    if (m_city) {
        std::vector<float> tops(m_layout.pieces.size(), 0.0f);
        for (size_t k = 0; k < m_layout.pieces.size(); ++k) {
            TownPiece p = m_layout.pieces[k];
            kke::ModelModule::ModelId id = modelFor(p.model, !p.fallback.empty());
            if (!id && !p.fallback.empty()) {
                id = modelFor(p.fallback);
                p.scale = p.fallbackScale;
                p.pos.y += p.fallbackLift;
                p.fitHeight = 0.0f;
            }
            if (!id) continue;
            const kke::ModelData* d = m_models->model(id);
            if (!d) continue;
            // Placed by its bounds (Synty pivots vary): footprint centred on pos, bottom at pos.y.
            const glm::vec3 size = d->boundsMax - d->boundsMin;
            glm::vec3 scale(p.scale);
            if (p.fitHeight > 0.0f) scale = glm::vec3(p.fitHeight / std::max(size.y, 0.001f));
            if (p.stretch) scale = glm::vec3(5.0f / std::max(size.x, 0.01f), 1.0f, 5.0f / std::max(size.z, 0.01f));
            const glm::vec3 centre = (d->boundsMin + d->boundsMax) * 0.5f;
            glm::vec3 pos = p.pos;
            if (p.stackOn >= 0) pos.y = tops[static_cast<size_t>(p.stackOn)];
            tops[k] = pos.y + size.y * scale.y;
            glm::mat4 t = glm::translate(glm::mat4(1.0f), pos);
            t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
            t = glm::scale(t, scale);
            if (!p.keepPivot) t = glm::translate(t, glm::vec3(-centre.x, -d->boundsMin.y, -centre.z));
            m_instances.push_back(m_models->spawn(id, t));
        }
        makeSignals();
    } else {
        // No pack: the town's ground as a grey board (the people still walk its pavements).
        makeGround(m_layout.extent, 0.0f, m_layout.extent / 5.0f, glm::vec3(0.30f), glm::vec3(0.42f));
    }
    m_town.setMap(m_layout.map);
    m_town.setSpots(m_layout.spots);
    kke::log::get(name())->info("town: {:.0f} x {:.0f} m, {} pieces, {} pavement points, {} links, {} places to stop", m_layout.extent, m_layout.extent,
                                m_layout.pieces.size(), m_layout.map.nodes.size(), m_layout.map.links.size(), m_layout.spots.size());
    populateTown();
}

void CrowdDemoModule::populateTown() {
    if (m_variants.empty()) return;
    m_town.populate(static_cast<uint32_t>(std::max(0, m_townPeople)), m_variants, 1234);
    m_tickLeft = 0.0f;
    m_town.write(m_agents, 1.0f);
    m_crowd->setPeople(m_agents);
}

void CrowdDemoModule::buildPlane() {
    const uint32_t count = kPlaneCounts[static_cast<size_t>(std::clamp(m_planeChoice, 0, static_cast<int>(kPlaneCounts.size()) - 1))];
    kke::BigCrowdModule::Plane p;
    p.count = count;
    p.collide = m_collide;
    p.scenario = m_scenario;
    p.personalSpace = m_personalSpace;
    p.density = m_scenario == 1 ? 0.5f : 0.35f;
    const float side = std::sqrt(static_cast<float>(count) / p.density);
    m_app->camera().farPlane = std::max(600.0f, side * 2.5f);
    // A checkerboard of 20 m squares (scale at a glance), at most 200 a side.
    const float squares = std::min(200.0f, std::ceil(side * 1.2f / 20.0f));
    makeGround(side * 1.2f, 0.0f, squares, glm::vec3(0.40f, 0.42f, 0.40f), glm::vec3(0.50f, 0.51f, 0.48f));
    // Beyond it, 0.3 m lower: at 5 cm the far ground won the depth test over the checkerboard
    // in patches when seen from high up (the plane's far plane is kilometres away).
    makeGround(side * 8.0f, -0.3f, 1.0f, glm::vec3(0.33f, 0.36f, 0.31f), glm::vec3(0.33f, 0.36f, 0.31f));
    m_crowd->startPlane(p);
}

void CrowdDemoModule::startPlane() {
    clearScene();
    buildPlane();
}

void CrowdDemoModule::setScene(Scene scene) {
    m_scene = scene;
    m_sceneChoice = static_cast<int>(scene);
    clearScene();
    if (scene == Scene::Town) buildTown();
    else buildPlane();
    m_viewTime = 0.0f;
    m_frameMs.clear();
    m_gpuMs.clear();
}

// ---------------------------------------------------------------- set up and every frame

void CrowdDemoModule::init(kke::Application& app) {
    m_app = &app;
    m_models = app.getModule<kke::ModelModule>();
    m_crowd = app.getModule<kke::BigCrowdModule>();
    m_orbit = app.getModule<kke::OrbitCameraModule>();
    m_pool = std::make_unique<kke::TaskPool>(std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 2));
    findAssets();
    bakeBodies();
    if (const char* v = std::getenv("KKE_CROWD_PEOPLE"); v && *v) m_townPeople = std::max(0, std::atoi(v));
    if (const char* v = std::getenv("KKE_CROWD_PLANE"); v && *v) {
        const uint32_t want = static_cast<uint32_t>(std::max(0, std::atoi(v)));
        for (size_t i = 0; i < kPlaneCounts.size(); ++i)
            if (kPlaneCounts[i] <= want) m_planeChoice = static_cast<int>(i);
    }
    if (const char* v = std::getenv("KKE_CROWD_COLLIDE"); v && *v) m_collide = std::atoi(v) != 0;
    if (const char* v = std::getenv("KKE_CROWD_CROSS"); v && *v) m_scenario = std::atoi(v) != 0 ? 1 : 0;
    if (const char* v = std::getenv("KKE_CROWD_VIEW"); v && *v) {
        const std::string s = v;
        m_view = s == "street" ? View::Street : s == "plaza" ? View::Plaza : s == "free" ? View::Free : View::FlyOver;
    }
    // A run of every size: KKE_CROWD_BENCH=<file.csv> (docs/BIG_CROWDS.md, "Benchmark").
    if (const char* v = std::getenv("KKE_CROWD_BENCH"); v && *v) {
        m_benchFile = v;
        for (uint32_t n : { 1000u, 3000u, 6000u, 10000u, 20000u }) m_bench.push_back({ Scene::Town, n, true, 0 });
        for (uint32_t n : { 10000u, 100000u, 250000u, 500000u, 1000000u }) m_bench.push_back({ Scene::Plane, n, true, 0 });
        m_bench.push_back({ Scene::Plane, 1000000u, false, 0 });
        m_bench.push_back({ Scene::Plane, 250000u, true, 1 });
        m_bench.push_back({ Scene::Plane, 2000000u, false, 0 });
        if (std::FILE* f = std::fopen(m_benchFile.c_str(), "w")) {
            std::fputs("scene,people,collision,scenario,frames,avg_ms,p95_ms,max_ms,budget_share,gpu_ms,full,mid,low,cards,triangles_m,draw_calls,town_tick_ms\n", f);
            std::fclose(f);
        }
    }
    const char* scene = std::getenv("KKE_CROWD_SCENE");
    m_scene = scene && std::string(scene) == "plane" ? Scene::Plane : Scene::Town;
    if (!m_bench.empty()) {
        m_scene = m_bench.front().scene;
        if (m_scene == Scene::Town) m_townPeople = static_cast<int>(m_bench.front().people);
    }
    app.setCameraDirector([this](kke::Camera& camera, float dt) { return directCamera(camera, dt); });
    setScene(m_scene);
    buildPanel();
}

void CrowdDemoModule::shutdown() {
    if (m_app) m_app->setCameraDirector({});
    m_pool.reset();
}

void CrowdDemoModule::stepTown(float dt) {
    if (m_scene != Scene::Town || m_town.size() == 0) return;
    // A fixed 30 Hz tick, drawn between the last two (smooth at any frame rate).
    m_tickLeft += std::min(dt, 0.25f);
    int ticks = 0;
    // determinism: ok (measures the town's tick for the panel; nothing reads it)
    const auto start = std::chrono::steady_clock::now();
    while (m_tickLeft >= kTick && ticks < 4) {
        m_town.step(kTick, m_pool.get());
        m_tickLeft -= kTick;
        ++ticks;
    }
    if (ticks == 4) m_tickLeft = 0.0f; // too far behind: let it go
    if (ticks > 0) {
        // determinism: ok (measures the town's tick for the panel)
        const auto end = std::chrono::steady_clock::now();
        m_tickMs = std::chrono::duration<float, std::milli>(end - start).count() / static_cast<float>(ticks);
    }
    m_town.write(m_agents, std::clamp(m_tickLeft / kTick, 0.0f, 1.0f));
    m_crowd->setPeople(m_agents);
}

void CrowdDemoModule::measure(float /*dt*/) {
    const float frame = static_cast<float>(kke::Profiler::get().lastFrameMs());
    const float gpu = static_cast<float>(kke::Profiler::get().gpuFrameMs());
    constexpr size_t kKeep = 240;
    if (m_frameMs.size() < kKeep) {
        m_frameMs.push_back(frame);
        m_gpuMs.push_back(gpu);
    } else {
        m_frameMs[m_frameAt] = frame;
        m_gpuMs[m_frameAt] = gpu;
        m_frameAt = (m_frameAt + 1) % kKeep;
    }
}

void CrowdDemoModule::update(const kke::UpdateContext& ctx) {
    stepTown(ctx.dt);
    updateSignals();
    measure(ctx.dt);
    if (!m_bench.empty()) benchStep(ctx.dt);
}

// ---------------------------------------------------------------- the camera

void CrowdDemoModule::setView(View view) {
    if (view == View::Free && m_orbit) {
        // The free camera starts where the flight was.
        const kke::Camera& c = m_app->camera();
        const glm::vec3 d = c.target - c.position;
        const float dist = std::max(1.0f, glm::length(d));
        const glm::vec3 f = d / dist;
        m_orbit->setView(c.target, dist, std::asin(std::clamp(f.y, -1.0f, 1.0f)), std::atan2(f.x, f.z));
    }
    m_view = view;
    m_viewChoice = static_cast<int>(view);
    m_viewTime = 0.0f;
}

// The flights: over the town (round it, dipping between the rooftops and
// the sky), down a street at eye height, or high over the plane. Free: the
// orbit camera's (mouse, or a controller's sticks).
bool CrowdDemoModule::directCamera(kke::Camera& camera, float dt) {
    m_viewTime += dt;
    if (m_view == View::Free) return false;
    const float t = m_viewTime;
    if (m_scene == Scene::Town) {
        if (m_view == View::Plaza) {
            // Round the plaza, just over the heads: the busker, the hot dog queue, the tables.
            const float a = t * 0.06f;
            camera.position = m_layout.plaza + glm::vec3(std::sin(a) * 17.0f, 7.0f, std::cos(a) * 17.0f);
            camera.target = m_layout.plaza + glm::vec3(0.0f, 0.5f, 0.0f);
        } else if (m_view == View::Street && m_layout.streetPath.size() >= 2) {
            // Along the path at walking pace, looking ahead.
            const std::vector<glm::vec3>& p = m_layout.streetPath;
            float total = 0.0f;
            for (size_t i = 0; i + 1 < p.size(); ++i) total += glm::length(p[i + 1] - p[i]);
            float s = std::fmod(t * 2.2f, total);
            size_t i = 0;
            while (i + 2 < p.size() && s > glm::length(p[i + 1] - p[i])) {
                s -= glm::length(p[i + 1] - p[i]);
                ++i;
            }
            const glm::vec3 dir = glm::normalize(p[i + 1] - p[i]);
            camera.position = p[i] + dir * s;
            const glm::vec3 side(dir.z, 0.0f, -dir.x);
            camera.target = camera.position + dir * 10.0f + side * (2.5f * std::sin(t * 0.25f)) + glm::vec3(0, -0.4f, 0);
        } else {
            const float r = m_layout.extent * (0.42f + 0.12f * std::sin(t * 0.05f));
            const float a = t * 0.07f;
            const float h = 18.0f + 34.0f * (0.5f + 0.5f * std::sin(t * 0.11f));
            camera.position = glm::vec3(std::sin(a) * r, h, std::cos(a) * r);
            // Looks at the middle, drifting towards the plaza and back.
            camera.target = m_layout.plaza * (0.5f + 0.5f * std::sin(t * 0.09f)) + glm::vec3(0, 2.0f, 0);
        }
    } else {
        const float side = std::max(30.0f, m_crowd->planeSide());
        if (m_view == View::Street || m_view == View::Plaza) {
            // In the crowd: eye height, a slow circle round the middle.
            const float a = t * 0.05f;
            camera.position = glm::vec3(std::sin(a) * 15.0f, 1.7f, std::cos(a) * 15.0f);
            camera.target = camera.position + glm::vec3(std::cos(a), -0.08f, -std::sin(a)) * 10.0f;
        } else {
            const float a = t * 0.05f;
            // Round the crowd, from just over their heads to high above it.
            const float r = side * 0.38f + 15.0f;
            const float h = 6.0f + side * 0.05f * (1.0f + std::sin(t * 0.09f));
            camera.position = glm::vec3(std::sin(a) * r, h, std::cos(a) * r);
            camera.target = glm::vec3(0.0f, 0.0f, 0.0f);
        }
    }
    return true;
}

// ---------------------------------------------------------------- what it costs

std::string CrowdDemoModule::frameLine() const {
    const float avg = mean(m_frameMs), p95 = percentile(m_frameMs, 0.95f);
    std::vector<float> gpu;
    for (float g : m_gpuMs)
        if (g >= 0.0f) gpu.push_back(g);
    std::string s = fmt("Frame %.1f ms avg, %.1f ms p95 (%.0f%% of the 16.7 ms a 60 fps frame has)", avg, p95, 100.0 * avg / kBudgetMs);
    if (!gpu.empty()) s += fmt(", GPU %.1f ms", mean(gpu));
    if (m_scene == Scene::Town) s += fmt(", town tick %.2f ms", m_tickMs);
    return s;
}

std::string CrowdDemoModule::peopleLine() const {
    const kke::BigCrowdModule::Stats& st = m_crowd->stats();
    return thousands(st.people) + " people; in view: " + thousands(st.drawn[0]) + " full, " + thousands(st.drawn[1]) + " mid, " +
           thousands(st.drawn[2]) + " low, " + thousands(st.drawn[3]) + " cards; " + fmt("%.2f M triangles, %.0f draw calls", static_cast<double>(st.triangles) / 1e6, st.drawCalls);
}

void CrowdDemoModule::benchStep(float dt) {
    if (m_benchDone || m_benchAt >= m_bench.size()) return;
    constexpr float kWarm = 3.0f, kMeasure = 6.0f;
    m_benchClock += dt;
    if (m_benchClock > kWarm) {
        m_benchFrames.push_back(static_cast<float>(kke::Profiler::get().lastFrameMs()));
        const float g = static_cast<float>(kke::Profiler::get().gpuFrameMs());
        if (g >= 0.0f) m_benchGpu.push_back(g);
    }
    if (m_benchClock < kWarm + kMeasure) return;
    const BenchRun& r = m_bench[m_benchAt];
    const kke::BigCrowdModule::Stats& st = m_crowd->stats();
    const float avg = mean(m_benchFrames), p95 = percentile(m_benchFrames, 0.95f);
    const float mx = m_benchFrames.empty() ? 0.0f : *std::max_element(m_benchFrames.begin(), m_benchFrames.end());
    char row[512];
    std::snprintf(row, sizeof(row), "%s,%u,%d,%d,%zu,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%u,%.2f,%u,%.2f\n", r.scene == Scene::Town ? "town" : "plane", r.people,
                  r.collide ? 1 : 0, r.scenario, m_benchFrames.size(), avg, p95, mx, avg / kBudgetMs, mean(m_benchGpu), st.drawn[0], st.drawn[1], st.drawn[2],
                  st.drawn[3], static_cast<double>(st.triangles) / 1e6, st.drawCalls, r.scene == Scene::Town ? m_tickMs : 0.0f);
    if (std::FILE* f = std::fopen(m_benchFile.c_str(), "a")) {
        std::fputs(row, f);
        std::fclose(f);
    }
    kke::log::get(name())->info("bench {}", std::string(row, std::strlen(row) - 1));
    m_benchFrames.clear();
    m_benchGpu.clear();
    m_benchClock = 0.0f;
    if (++m_benchAt >= m_bench.size()) {
        m_benchDone = true;
        kke::log::get(name())->info("bench done: {}", m_benchFile);
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
        return;
    }
    const BenchRun& n = m_bench[m_benchAt];
    m_collide = n.collide;
    m_scenario = n.scenario;
    if (n.scene == Scene::Town) {
        m_townPeople = static_cast<int>(n.people);
        if (m_scene == Scene::Town) populateTown();
        else setScene(Scene::Town);
    } else {
        for (size_t i = 0; i < kPlaneCounts.size(); ++i)
            if (kPlaneCounts[i] == n.people) m_planeChoice = static_cast<int>(i);
        setScene(Scene::Plane);
    }
}

// ---------------------------------------------------------------- the panel

void CrowdDemoModule::buildPanel() {
    auto* panel = m_app->getModule<kke::DemoPanelModule>();
    if (!panel) return;
    // Videos and screenshots without it.
    if (const char* v = std::getenv("KKE_CROWD_PANEL"); v && std::atoi(v) == 0) panel->setVisible(false);
    auto town = [this] { return m_scene == Scene::Town; };
    auto plane = [this] { return m_scene == Scene::Plane; };
    kke::BigCrowdModule::Settings& cs = m_crowd->settings();
    kke::CrowdTownSettings& ts = m_town.settings();

    auto& top = panel->section("Crowds");
    m_sceneChoice = static_cast<int>(m_scene);
    m_viewChoice = static_cast<int>(m_view);
    top.choice("Scene", &m_sceneChoice, { "Town", "Plane (stress)" }, [this] { setScene(static_cast<Scene>(m_sceneChoice)); });
    top.choice("Camera", &m_viewChoice, { "Fly over", "Street level", "Plaza (town) / in the crowd", "Free (mouse)" }, [this] { setView(static_cast<View>(m_viewChoice)); });
    top.text([this] { return frameLine(); });
    top.text([this] { return peopleLine(); });
    top.note("Numbers are the last four seconds. 16.7 ms is the whole frame at 60 fps; under it, the frame holds 60.");

    auto& people = panel->section("Town");
    people.sectionIf(town);
    people.slider("People", &m_townPeople, 100, 30000, [this] { populateTown(); });
    people.slider("Keep apart", &ts.avoidance, 0.0f, 2.0f, "%.2f");
    people.slider("Personal space (m)", &ts.personalSpace, 0.3f, 1.0f, "%.2f");
    people.slider("Stop at places", &ts.stopChance, 0.0f, 1.0f, "%.2f");
    people.slider("Stop to chat", &ts.chatChance, 0.0f, 0.3f, "%.2f");
    people.slider("Crossing light (s)", &ts.lightSeconds, 6.0f, 40.0f, "%.0f");
    people.note("People walk the pavements, wait for green at the crossings, sit on benches, watch the busker, queue at the hot dog stand and stop to talk.");

    auto& stress = panel->section("Plane");
    stress.sectionIf(plane);
    stress.choice("People", &m_planeChoice, { "1,000", "10,000", "50,000", "100,000", "250,000", "500,000", "1,000,000", "2,000,000" }, [this] { startPlane(); });
    stress.toggle("Collision", &m_collide, [this] { startPlane(); });
    stress.choice("Scenario", &m_scenario, { "Everyone wanders", "Two crowds cross" }, [this] { startPlane(); });
    stress.slider("Personal space (m)", &m_personalSpace, 0.3f, 1.0f, "%.2f", [this] { startPlane(); });
    stress.note("The GPU moves everyone here (one compute pass); with collision, each person keeps out of the others' way through a grid of 1 m cells.");

    auto& look = panel->section("Look and cost");
    look.toggle("Levels of detail", &cs.levels);
    look.toggle("Far people as cards", &cs.cards);
    look.slider("Detail distance", &cs.lodBias, 0.25f, 4.0f, "x%.2f");
    look.choice("Shadows", &cs.shadows, { "None", "Nearest people", "Near and mid", "Everyone with a mesh" });
    look.slider("Shadow distance (m)", &cs.shadowDistance, 10.0f, 300.0f, "%.0f");
    look.slider("Draw distance (m)", &cs.drawDistance, 50.0f, 3000.0f, "%.0f");
    look.toggle("Motion vectors (FSR)", &cs.motionVectors);
    look.toggle("Show people", &cs.show);
    look.note("Defaults are the best look that holds 60 fps; lower Detail distance or Shadows to win back frames.");
}

} // namespace kke_crowd
