#include "khy/Isolation.h"
#include "khy/Blueprint.h"
#include "khy/Parse.h"
#include "CrowdDemoModule.h"
#include "TownStream.h"
#include "TownWalk.h"
#include "TownValidate.h"
#include "khy/FramePacing.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Capabilities.h"
#include "khy/BenchRecorder.h"
#include "khy/BenchmarkReport.h"
#include "khy/Random.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/Platform.h"
#include "khy/Printf.h"
#include "khy/Profiler.h"
#include "khy/SaveSlots.h"
#include "khy/SceneLoader.h"
#include "khy/SphereImpostors.h"
#include "khy/ScriptClock.h"
#include "khy/TaskPool.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/DroneCameraModule.h"
#include "khy/modules/LoadingBarModule.h"
#include "khy/modules/InputModule.h"
#include "khy/InputEvent.h"
#include "khy/Picking.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/ScriptTerrain.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWeather.h"
#include "khy/Terrain.h"
#include "khy/Text.h"
#include "khy/storage/SqliteStore.h"

#include <cctype>
#include <sstream>
#include <memory>
#include <fstream>
#include "khy/UserData.h"
#include <lua.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <filesystem>
#include <future>
#include <numeric>
#include <optional>
#include <thread>
#include <typeindex>
#include <utility>
#include <vector>

namespace khy_crowd {

namespace fs = std::filesystem;

namespace {

constexpr std::array<uint32_t, 8> kPlaneCounts{ 1000, 10000, 50000, 100000, 250000, 500000, 1000000, 2000000 };
// The panel's weathers (weather.set names) and lights (assets/moods/).
constexpr std::array<const char*, 6> kWeathers{ "clear", "partly_cloudy", "overcast", "rain", "storm", "fog" };
constexpr std::array<const char*, 4> kLights{ "clear_day", "morning", "golden_hour", "sunset" };
// The moon's phase (khy::DayNight::moonPhase) for the panel's Moon row and KHY_MOON.
constexpr std::array<const char*, 4> kMoons{ "full", "half", "crescent", "new" };
constexpr std::array<float, 4> kMoonPhases{ 0.5f, 0.25f, 0.1f, 0.0f };
constexpr float kIslandPlain = -0.4f; // the island's plain under what is built (scripts/island.lua PLAIN)
constexpr const char* kCityPacks[] = { "POLYGON_City_SourceFiles", "POLYGON_City" };
constexpr float kBudgetMs = 1000.0f / 60.0f;
// The living town's clock: town seconds per real second (the panel's "Time speed").
constexpr std::array<float, 5> kLifeSpeeds{ 1.0f, 10.0f, 30.0f, 60.0f, 120.0f };

float percentile(std::vector<float> v, float p) {
    if (v.empty()) return 0.0f;
    const size_t k = std::min(v.size() - 1, static_cast<size_t>(std::lround(p * static_cast<float>(v.size() - 1))));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}
float mean(const std::vector<float>& v) { return v.empty() ? 0.0f : std::accumulate(v.begin(), v.end(), 0.0f) / static_cast<float>(v.size()); }


std::string thousands(uint64_t n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

} // namespace

// Task 217: the town is planned on a worker thread (with the model files it needs parsed there too),
// then built on the main thread a few milliseconds a frame, so the window, the title menu and the island
// keep running at full speed while it goes up (Kees 2026-11-15: a start that looks frozen gets cancelled).
// At the start the load screen covers the planning (its bar moves); KHY_TOWN_STREAM=0 builds it all at once.
struct CrowdDemoModule::TownBuild {
    enum class Phase : uint8_t { Plan, Setup, Pieces, Kit, Rest, Done };
    struct Plan {
        TownLayout layout;
        std::map<std::string, khy::ModelData> models; // asset path -> parsed on the worker
        double planMs = 0.0, parseMs = 0.0;
    };
    Phase phase = Phase::Plan;
    std::future<Plan> plan;
    std::map<std::string, khy::ModelData> models;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    size_t piece = 0, kit = 0;
    std::vector<glm::mat4> pieceAt;
    std::vector<float> tops;
    std::set<std::string> sizeChecked;
    int sizeOff = 0;
    // Task 217c: the walkers' routes (every pavement node's shortest way to every other, ~360 ms in the
    // cloud) made on a worker while the pieces and the buildings go up; the last steps one a frame.
    std::future<khy::CrowdTown::Prepared> routes;
    int rest = 0;
    // The frames it took (task 217b): each share and the whole frame round it, for the log at the end.
    std::chrono::steady_clock::time_point lastFrame{};
    double lastShareMs = 0.0, sharesMs = 0.0, worstFrameMs = 0.0, worstShareMs = 0.0;
    int frames = 0, worstFrameAt = 0;
    // How far along the whole build is, 0..1 (the bar).
    float fraction(const TownLayout& l) const {
        switch (phase) {
        case Phase::Plan: return 0.0f;
        case Phase::Setup: return 0.20f;
        case Phase::Pieces: return 0.25f + 0.40f * static_cast<float>(piece) / static_cast<float>(std::max<size_t>(1, l.pieces.size()));
        case Phase::Kit: return 0.65f + 0.30f * static_cast<float>(kit) / static_cast<float>(std::max<size_t>(1, l.kit.size()));
        case Phase::Rest: return 0.95f;
        case Phase::Done: return 1.0f;
        }
        return 1.0f;
    }
    const char* label() const {
        switch (phase) {
        case Phase::Plan: return "Planning the town";
        case Phase::Setup: return "Laying out the streets";
        case Phase::Pieces: return "Placing the furniture and street things";
        case Phase::Kit: return "Putting up the buildings";
        default: return "Bringing the town to life";
        }
    }
};

CrowdDemoModule::CrowdDemoModule() = default;
CrowdDemoModule::~CrowdDemoModule() = default;

std::vector<khy::ModuleDependency> CrowdDemoModule::dependencies() const {
    return { { std::type_index(typeid(khy::ModelModule)), true, "draws the town" },
             { std::type_index(typeid(khy::BigCrowdModule)), true, "draws the people" },
             { std::type_index(typeid(khy::ScriptModule)), false, "the island and the sky (scripts/island.lua)" } };
}

// ---------------------------------------------------------------- assets and bodies

void CrowdDemoModule::findAssets() {
    const char* base = khy::runtimeBasePath();
    m_packDir = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, base ? base : "");
    if (!m_packDir.empty()) m_catalog = khy::AssetCatalog::scan(m_packDir);
    const std::string animDir = khy::findAssetFolder("assets/animations", { "KHY_ANIMATIONS_DIR" }, base ? base : "");
    if (!animDir.empty()) m_ualFile = (fs::path(animDir) / "UAL1_Standard.fbx").string();
    m_city = !m_packDir.empty() && m_catalog.find("SM_Env_Road_01") && m_catalog.find("SK_Character_Male_Hoodie");
    // The wild edge's animals: the Unity Asset Store packs you unpacked (never in the repo). A game you send can't carry
    // those, so it (and a PC without them) draws Quaternius' CC0 farm animals from the packs folder instead
    // (data/wildlife_shipped.json). KHY_WILD_SOURCE=shipped picks them here too: the export records what a sent copy opens.
    m_unityDir = khy::findAssetFolder("assets/unity-store", { "KHY_UNITY_DIR" }, base ? base : "");
    {
        const char* source = std::getenv("KHY_WILD_SOURCE");
        const bool shipped = khy::isExportedGame() || m_unityDir.empty() || (source && std::string_view(source) == "shipped");
        std::error_code ec;
        const std::string data = (!khy::isExportedGame() && fs::is_directory(CROWD_DATA_SOURCE, ec)) ? CROWD_DATA_SOURCE : CROWD_DATA_INSTALLED;
        std::string error;
        if (!loadWildManifest(data + (shipped ? "/wildlife_shipped.json" : "/wildlife.json"), m_wildManifest, &error))
            khy::log::get(name())->warn("wildlife: {}", error);
        m_wildDir = m_wildManifest.assets == "synty" ? m_packDir : m_unityDir;
    }
    khy::log::get(name())->info("POLYGON City {} (asset folder '{}'), animation library '{}'", m_city ? "found" : "NOT found", m_packDir, m_ualFile);
}

// Every POLYGON City person, baked once: three levels of detail, every clip the
// crowd plays, a card for the far ones. Without the pack: the animation
// library's own mannequin.
void CrowdDemoModule::bakeBodies() {
    auto log = khy::log::get(name());
    if (m_ualFile.empty() || !fs::exists(m_ualFile)) {
        log->error("no animation library (assets/animations/UAL1_Standard.fbx): no people");
        return;
    }
    const khy::ModelData ual = khy::loadModel(m_ualFile);
    std::vector<khy::ModelData> sources;
    std::vector<std::vector<std::string>> variants;
    if (m_city) {
        for (const khy::CatalogAsset& a : m_catalog.assets) {
            if (!a.skinned || a.name.rfind("SK_Character_", 0) != 0 || a.pack != "POLYGON_City_Characters") continue;
            khy::ModelLoadOptions o = khy::packLoadOptions(m_catalog, a);
            o.loadAnimations = false;
            try {
                sources.push_back(khy::loadModel(a.path, o));
            } catch (const std::exception& e) {
                log->warn("{}: {}", a.name, e.what());
                continue;
            }
            const khy::CatalogPack* pack = m_catalog.pack(a.pack);
            variants.push_back(pack ? pack->textureVariants : std::vector<std::string>{});
        }
    }
    if (sources.empty()) {
        log->info("no POLYGON City people: the mannequin of the animation library walks instead");
        sources.push_back(ual);
        variants.emplace_back();
    }
    // Baked in parallel: each body is its own work.
    std::vector<khy::CrowdBodyBake> bakes(sources.size());
    std::vector<std::string> errors(sources.size());
    {
        khy::TaskPool pool(std::max(1, static_cast<int>(khy::platform::usableCpuCount()) - 2));
        pool.run(sources.size(), [&](size_t i) {
            try {
                bakes[i] = khy::bakeCrowdBody(sources[i], ual);
            } catch (const std::exception& e) {
                errors[i] = e.what();
            }
        });
    }
    m_variants.clear();
    std::vector<khy::CrowdTown::BodyClips> clips;
    for (size_t i = 0; i < bakes.size(); ++i) {
        if (!errors[i].empty()) {
            log->warn("{}: not baked ({})", sources[i].sourcePath, errors[i]);
            continue;
        }
        bakes[i].name = fs::path(sources[i].sourcePath).stem().string();
        clips.push_back(khy::CrowdTown::clipsOf(bakes[i]));
        const int id = m_crowd->addBody(std::move(bakes[i]), variants[i]);
        if (id < 0) continue;
        m_variants.push_back(m_crowd->variantCounts()[static_cast<size_t>(id)]);
    }
    m_town.setBodyClips(std::move(clips));
    log->info("{} people baked, {} colour variants each", m_variants.size(), m_variants.empty() ? 0u : m_variants.front());
}

// The edge's animals (data/wildlife.json), each species one body: its model,
// the clips from its clip files retargeted onto it, scaled to its height,
// its colour variants. A species whose files aren't here lives on unseen.
void CrowdDemoModule::bakeAnimals() {
    auto log = khy::log::get(name());
    const size_t n = m_wildManifest.species.size();
    m_wildKinds.assign(n, {});
    std::error_code found;
    const bool any = !m_wildDir.empty() && std::any_of(m_wildManifest.species.begin(), m_wildManifest.species.end(), [&](const WildSpeciesDef& d) {
        return fs::exists(fs::path(m_wildDir) / d.model, found);
    });
    if (!any) {
        log->info("wildlife: no animal models (the Unity packs in assets/unity-store, or assets/synty/Farm Animals Animated  by Quaternius): "
                  "the animals are simulated, not drawn");
        return;
    }
    std::vector<khy::CrowdBodyBake> bakes(n);
    std::vector<std::string> errors(n);
    std::vector<std::vector<std::string>> variants(n);
    std::vector<std::vector<std::string>> clipErrors(n);
    std::vector<std::vector<std::string>> takeNames(n); // every clip each species' files hold (for the log)
    std::vector<size_t> clipFiles(n, 0);
    // Each species' own model (mesh and bones) for its kills that go limp (LimpKills.h), when they can.
    const bool keepLimp = m_limp.mode != LimpKills::Mode::Off && m_ragdolls;
    std::vector<khy::ModelData> limpBodies(n);
    {
        khy::TaskPool pool(std::max(1, static_cast<int>(khy::platform::usableCpuCount()) - 2));
        pool.run(n, [&](size_t i) {
            const WildSpeciesDef& d = m_wildManifest.species[i];
            const std::string model = (fs::path(m_wildDir) / d.model).string();
            std::error_code ec;
            if (d.model.empty() || !fs::exists(model, ec)) {
                errors[i] = "no " + d.model;
                return;
            }
            try {
                khy::ModelData body = khy::loadModel(model);
                // One file an action (MalberS): each take named for its file when it has no clip list.
                // A clip file that won't load costs only its own clips, never the animal.
                std::vector<khy::ModelData> files;
                for (const std::string& pattern : d.clips)
                    for (const std::string& f : wildGlob(m_wildDir, pattern)) {
                        try {
                            files.push_back(loadWildClips(f));
                        } catch (const std::exception& e) {
                            clipErrors[i].push_back(fs::path(f).filename().string() + ": " + e.what());
                        }
                    }
                clipFiles[i] = files.size();
                std::vector<const khy::ModelData*> sources;
                sources.reserve(files.size());
                for (const khy::ModelData& f : files) sources.push_back(&f);
                const khy::ModelData full = sources.empty() ? body : khy::withClipsFrom(body, sources);
                khy::CrowdBakeOptions o;
                o.clipNames = d.actions;
                std::vector<std::string> takes;
                takes.reserve(full.animations.size());
                for (const khy::ModelAnimation& t : full.animations) takes.push_back(t.name);
                addLooseClipNames(o.clipNames, takes); // after the manifest's names: a pack's own walk/run names
                takeNames[i] = std::move(takes);
                o.speeds = d.speeds;
                o.height = d.height;
                bakes[i] = khy::bakeCrowdBody(full, full, o);
                bakes[i].name = d.id;
                if (keepLimp) limpBodies[i] = std::move(body);
                for (const std::string& t : d.textures) {
                    const std::string tex = (fs::path(m_wildDir) / t).string();
                    if (fs::exists(tex, ec)) variants[i].push_back(tex);
                }
            } catch (const std::exception& e) {
                errors[i] = e.what();
            }
        });
    }
    int drawn = 0;
    for (size_t i = 0; i < n; ++i) {
        Wildlife::Kind& k = m_wildKinds[i];
        k.id = m_wildManifest.species[i].id;
        for (const std::string& e : clipErrors[i]) log->warn("wildlife: {} clip file skipped ({})", k.id, e);
        if (!errors[i].empty()) {
            log->warn("wildlife: {} not drawn ({})", k.id, errors[i]);
            continue;
        }
        k.clips = bakes[i].clips;
        std::string have;
        for (size_t a = 0; a < khy::kCrowdActions; ++a)
            if (k.clips[a].frames > 0) have += std::string(have.empty() ? "" : ", ") + khy::crowdActionName(static_cast<khy::CrowdAction>(a));
        // A species that can't walk, run or idle stands still or slides: say what its files hold, so its names get fixed.
        for (khy::CrowdAction need : { khy::CrowdAction::Idle, khy::CrowdAction::Walk, khy::CrowdAction::Run })
            if (k.clips[static_cast<size_t>(need)].frames == 0) {
                std::string seen;
                for (size_t t = 0; t < takeNames[i].size() && t < 40; ++t) seen += (t ? ", " : "") + takeNames[i][t];
                log->warn("wildlife: {} has no {} clip ({} clips in its {} files: {})", k.id, khy::crowdActionName(need), takeNames[i].size(), clipFiles[i], seen);
            }
        const float height = bakes[i].height;
        const int id = m_crowd->addBody(std::move(bakes[i]), variants[i]);
        if (id < 0) {
            log->warn("wildlife: {} not drawn (the crowd has no room for its body)", k.id);
            continue;
        }
        k.body = id;
        k.layers = m_crowd->variantCounts()[static_cast<size_t>(id)];
        ++drawn;
        if (keepLimp && !limpBodies[i].bones.empty()) {
            const khy::ModelModule::ModelId limp = m_models->add(std::move(limpBodies[i]), "wildlife-limp/" + k.id);
            if (const khy::ModelData* d = m_models->model(limp)) m_limp.setModel(i, limp, *d, m_wildManifest.species[i].height);
        }
        log->info("wildlife: {} baked, {:.2f} m, {} colours, {} clip files, clips: {}", k.id, height, k.layers, clipFiles[i], have);
    }
    log->info("wildlife: {} of {} species drawn", drawn, n);
}

// Synty's wall pieces are one-sided sheets facing out: from inside a room the wall is not drawn (culled) and you
// see straight out (Kees 2026-11-21, task 218-13). Each wall mesh gets its triangles again facing the other way
// (khy::makeTwoSided leaves a mesh that already has its backs alone).
// The wall pieces by name (any case: "Wall", "InteriorWall", "partition") and any thin sheet whatever it is called: a
// partition or a wall panel that does not say "wall" was left one-sided before (218-13 again, the first fix matched
// the word "Wall" only). The result is logged once per piece, so a run's log shows which pieces got their backs.
static void wallsBothSides(khy::ModelData& d, const std::string& assetName) {
    std::string lower;
    for (char c : assetName) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    size_t before = 0, added = 0;
    for (const khy::ModelMesh& m : d.meshes) before += m.indices.size() / 3;
    if (lower.find("wall") != std::string::npos || lower.find("partition") != std::string::npos || lower.find("divider") != std::string::npos)
        for (khy::ModelMesh& m : d.meshes)
            if (!m.skinned && m.morphs.empty()) added += khy::makeTwoSided(m);
    added += khy::makeThinSheetsTwoSided(d);
    if (added) khy::log::get("CrowdDemo")->info("walls both sides: {} {} -> {} triangles", assetName, before, before + added);
}

khy::ModelModule::ModelId CrowdDemoModule::modelFor(const std::string& model, bool optional) {
    auto it = m_modelIds.find(model);
    if (it != m_modelIds.end()) return it->second;
    khy::ModelModule::ModelId id = 0;
    const khy::CatalogAsset* a = nullptr;
    if (model.find('/') != std::string::npos) a = m_catalog.findQualified(model); // "POLYGON_Coffee_Shop/SM_Prop_Table_01"
    for (const char* pack : kCityPacks)
        if (!a) a = m_catalog.find(model, { pack });
    if (!a && model.find('/') == std::string::npos) a = m_catalog.find(model);
    if (a && m_build) {
        // Parsed already on the town's worker (task 217): only the GPU part is left for this thread.
        if (auto pre = m_build->models.find(a->path); pre != m_build->models.end()) {
            id = m_models->find(a->path);
            if (!id) id = m_models->add(std::move(pre->second), a->path); // its walls were doubled on the worker
            m_build->models.erase(pre);
            m_modelIds[model] = id;
            return id;
        }
    }
    if (a) {
        try {
            if (!m_models->find(a->path)) {
                khy::ModelData d = khy::loadModel(a->path, khy::packLoadOptions(m_catalog, *a));
                wallsBothSides(d, a->name);
                id = m_models->add(std::move(d), a->path);
            } else {
                id = m_models->find(a->path);
            }
        } catch (const std::exception& e) {
            khy::log::get(name())->warn("{}: {}", model, e.what());
        }
    } else if (optional) {
        khy::log::get(name())->info("{} is not in the asset folder (its stand-in is used)", model);
    } else {
        khy::log::get(name())->warn("{} is not in the asset folder", model);
    }
    m_modelIds[model] = id;
    return id;
}

// A flat checkerboard of `squares` x `squares` (two colours), `side` metres, its top at y.
void CrowdDemoModule::makeGround(float side, float y, float squares, glm::vec3 a, glm::vec3 b) {
    khy::ModelData d;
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
            khy::ModelMesh& m = d.meshes[static_cast<size_t>((i + j) & 1)];
            const uint32_t v = static_cast<uint32_t>(m.vertices.size());
            const float x0 = -h + static_cast<float>(i) * s, z0 = -h + static_cast<float>(j) * s;
            for (const glm::vec2& c : { glm::vec2(x0, z0), glm::vec2(x0 + s, z0), glm::vec2(x0 + s, z0 + s), glm::vec2(x0, z0 + s) }) {
                khy::ModelVertex mv;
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
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key, true);
    m_instances.push_back(m_models->spawn(id));
}

// The walk lights' lenses: a small glowing box, one model red and one green
// (a model's glow is shared by its copies), both at every signal, one shown.
void CrowdDemoModule::makeSignals() {
    if (m_layout.signals.empty()) return;
    auto lens = [&](const char* key, glm::vec3 colour) {
        if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
        khy::ModelData d;
        d.materials.resize(1);
        d.materials[0].baseColor = colour * 0.3f;
        // Bright enough to glow, not so bright that the tone map bleaches red to peach.
        d.materials[0].emissive = colour * 2.0f;
        d.meshes.resize(1);
        khy::ModelMesh& m = d.meshes[0];
        // A panel 0.28 x 0.28, 1.6 cm thick, on the light box's face.
        const glm::vec3 h(0.14f, 0.14f, 0.008f);
        const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        for (const glm::vec3& f : n) {
            // Two axes across the face, so u x v = f (counter-clockwise seen from outside).
            const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
            const glm::vec3 v = glm::cross(f, u);
            const uint32_t base = static_cast<uint32_t>(m.vertices.size());
            for (const glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
                khy::ModelVertex mv;
                mv.position = (f + u * c.x + v * c.y) * h;
                mv.normal = f;
                m.vertices.push_back(mv);
            }
            for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + k);
        }
        d.boundsMin = -h;
        d.boundsMax = h;
        const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
        m_modelIds[key] = id;
        return id;
    };
    const khy::ModelModule::ModelId red = lens("crowd_signal_red", glm::vec3(1.0f, 0.02f, 0.0f));
    const khy::ModelModule::ModelId green = lens("crowd_signal_green", glm::vec3(0.05f, 1.0f, 0.25f));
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
    m_build.reset(); // a town still going up stops here
    for (khy::ModelModule::InstanceId i : m_instances)
        if (i) m_models->remove(i);
    m_instances.clear();
    m_signals.clear();
    m_signalGreen = -1;
    m_crowd->stop();
    m_town.clear();
    m_agents.clear();
    m_limp.clear();
    m_wild.clear();
    m_edgePlaced = false;
    m_poles.clear();
    m_wallsHide.clear();
    m_interior.clear();
    m_liftDoors.clear();
    m_liftCars.clear();
    m_glassTriangles = 0;
    m_glassVertices.clear();
    m_glassIndices.clear();
    m_kitPieces = 0;
    dropLamps();
    m_cottageRooms.clear();
}

// BUG 218-32: the editor wrote city-<seed>-b<unit>.json into the demo's source folder when it was there, so a run
// changed the checkout. It now writes to the user's folder (or KHY_TOWN_EDITS); the demo's own data/blueprints is only read.
std::string CrowdDemoModule::townEditsFolder() const {
    if (const char* v = std::getenv("KHY_TOWN_EDITS"); v && *v) return v;
    const std::string user = khy::userDataFolder("crowd_demo");
    return user.empty() ? std::string("crowd_demo_blueprints") : user + "blueprints";
}

std::string CrowdDemoModule::townShippedFolder() const {
    std::error_code ec;
    return ((!khy::isExportedGame() && fs::is_directory(CROWD_DATA_SOURCE, ec)) ? std::string(CROWD_DATA_SOURCE) : std::string(CROWD_DATA_INSTALLED)) + "/blueprints";
}

std::string CrowdDemoModule::townEditsReadFile(int unit) const {
    std::error_code ec;
    const std::string name = "city-" + std::to_string(m_layoutSeed) + "-b" + std::to_string(unit) + ".json";
    const fs::path mine = fs::path(townEditsFolder()) / name;
    if (fs::is_regular_file(mine, ec)) return mine.string();
    const fs::path shipped = fs::path(townShippedFolder()) / name;
    return fs::is_regular_file(shipped, ec) ? shipped.string() : mine.string();
}

std::string CrowdDemoModule::townEditsFile(int unit) const {
    const std::string seed = std::to_string(m_layoutSeed);
    return (fs::path(townEditsFolder()) / ("city-" + seed + "-b" + std::to_string(unit) + ".json")).string();
}

// A building's kept edits, read from its file the first time the editor asks (UI thread only: the build's own reads
// do not touch this).
const khy::blueprint::Edits& CrowdDemoModule::townEditsOf(int unit) const {
    auto it = m_townEdits.find(unit);
    if (it != m_townEdits.end()) return it->second;
    khy::blueprint::Edits edits;
    std::error_code ec;
    const fs::path file = townEditsReadFile(unit);
    if (fs::is_regular_file(file, ec)) {
        khy::isolation::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        std::string why;
        if (!khy::blueprint::editsFromJson(text.str(), edits, &why)) edits = {};
    }
    return m_townEdits.emplace(unit, std::move(edits)).first->second;
}

std::vector<khy::BlueprintBuilding> CrowdDemoModule::blueprintBuildings() const {
    std::vector<khy::BlueprintBuilding> out;
    out.reserve(m_layout.buildings.size());
    for (const TownBuilding& b : m_layout.buildings) {
        khy::BlueprintBuilding n;
        n.id = b.unit;
        n.name = "Building " + std::to_string(b.unit);
        n.origin = b.origin;
        n.yaw = b.yaw;
        n.doc = b.doc;
        n.edits = townEditsOf(b.unit);
        n.file = townEditsFile(b.unit);
        out.push_back(std::move(n));
    }
    return out;
}

bool CrowdDemoModule::blueprintWalk(int id, int storey, khy::BlueprintWalk& out) const {
    for (const TownStoreyWalk& w : m_layout.walks) {
        if (w.unit != id || w.storey != storey) continue;
        out.targets.clear();
        out.plan = walkPlanOf(w.plan, w.items, &out.targets);
        // The kit frame (kitToWorld: turned by yaw about the origin) as a matrix: local x, the floor's height, z.
        KitPlan frame;
        frame.origin = w.origin;
        frame.yaw = w.yaw;
        const glm::vec3 o = kitToWorld(frame, { 0.0f, w.floorY, 0.0f });
        out.toWorld = glm::mat4(glm::vec4(kitToWorld(frame, { 1.0f, w.floorY, 0.0f }) - o, 0.0f), glm::vec4(0.0f, 1.0f, 0.0f, 0.0f),
                                glm::vec4(kitToWorld(frame, { 0.0f, w.floorY, 1.0f }) - o, 0.0f), glm::vec4(o, 1.0f));
        return true;
    }
    return false;
}

bool CrowdDemoModule::setBlueprintEdits(int id, const khy::blueprint::Edits& edits, std::string* why) {
    const fs::path file = townEditsFile(id);
    std::error_code ec;
    if (edits.empty()) {
        // No edits left: drop the user's file. A shipped file for the building would apply again, so say "none" in a file of the user's.
        const bool shipped = fs::is_regular_file(townEditsReadFile(id), ec) && fs::path(townEditsReadFile(id)) != file;
        if (!shipped) {
            fs::remove(file, ec);
            m_townEdits.erase(id);
            return true;
        }
    }
    khy::isolation::makeFolders(file.parent_path(), ec);
    khy::isolation::ofstream out(file, std::ios::binary);
    if (!out) {
        if (why) *why = "cannot write " + file.string();
        return false;
    }
    out << khy::blueprint::editsToJson(edits);
    if (!out.good()) {
        if (why) *why = "writing " + file.string() + " failed";
        return false;
    }
    m_townEdits[id] = edits;
    return true;
}

bool CrowdDemoModule::rebuildBlueprintWorld(std::string* why) {
    if (m_scene != Scene::Town) {
        if (why) *why = "The town is not the scene now.";
        return false;
    }
    setScene(Scene::Town);
    return true;
}

void CrowdDemoModule::buildTown() {
    m_build.reset(); // a town still building: dropped (its worker finishes first)
    TownOptions o;
    if (const char* v = std::getenv("KHY_TOWN_FLATS"); v && *v) o.furnishFlats = khy::toInt(v) != 0;
    // A browser plans on one core, where 5 x 5 blocks took over a minute: 3 x 3 there. KHY_TOWN_BLOCKS=<n>: another size.
#ifdef __EMSCRIPTEN__
    o.blocks = 3;
#endif
    if (const char* v = std::getenv("KHY_TOWN_BLOCKS"); v && *v) o.blocks = std::clamp(khy::toInt(v), 1, 12);
    // Task 156b (TownGrammar.h): KHY_TOWN_VARIED=0 the old ring of alike shops, KHY_TOWN_SUBURB=0 no
    // suburb, KHY_TOWN_SEED=<n> another town (the same n, the same town).
    if (const char* v = std::getenv("KHY_TOWN_VARIED"); v && *v) o.varied = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_SUBURB"); v && *v) o.suburb = khy::toInt(v) != 0;
    // Task 206 (TownRegional.h): KHY_TOWN_REGION=dutch the suburb as rows of joined houses with yards, and bike paths beside the roads.
    if (const char* v = std::getenv("KHY_TOWN_REGION"); v && *v) o.region = v;
    // Task 156c (FloorPlan.h): KHY_TOWN_PLANS=0 one furnished room a storey instead of the floor plans.
    if (const char* v = std::getenv("KHY_TOWN_PLANS"); v && *v) o.plans = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_INTERIOR_FAR"); v && *v) m_interiorFar = static_cast<float>(khy::toDouble(v));
    if (const char* v = std::getenv("KHY_TOWN_SEAMLESS"); v && *v) m_dresser.seamless = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_DRESS"); v && *v) o.dress = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_SEED"); v && *v) o.seed = std::strtoull(v, nullptr, 10);
    // Task 158-9b (TownBlueprint.h): hand edits to a building's inside walls, laid over its plans every time the town is
    // made: data/blueprints/city-<seed>-b<unit>.json, one file for each building (its cells start at 0, 0, so a key names
    // a wall of that building only). KHY_TOWN_EDITS=<folder> reads them from another folder. A missing file is no edits;
    // a bad one is said once. The first version's one city-<seed>.json cannot say which building a key meant: it is ignored.
    {
        std::error_code ec;
        const std::string folder = townEditsFolder();
        const uint64_t seed = o.seed;
        m_layoutSeed = seed;
        m_townEdits.clear(); // the editor's copies are read from the files again (the build reads them on its own thread)
        if (const fs::path old = fs::path(folder) / ("city-" + std::to_string(seed) + ".json"); fs::is_regular_file(old, ec))
            khy::log::get(name())->warn("town: {} is the first version's edits file (its keys name no building) and is ignored; the editor writes city-{}-b<unit>.json", old.string(), seed);
        // Which buildings have an edits file is listed here, once, the user's own over the shipped one: the planner runs
        // on a worker, and in a browser every file question from there waits for the next frame (hundreds of buildings'
        // worth took the town most of a minute).
        std::map<std::string, fs::path> found;
        for (const fs::path& dir : { fs::path(townShippedFolder()), fs::path(folder) })
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
                if (const std::string file = it->path().filename().string(); file.rfind("city-" + std::to_string(seed) + "-b", 0) == 0) found[file] = it->path();
        o.editsFor = [this, movedFound = std::move(found), seed](int unit) -> std::shared_ptr<const khy::blueprint::Edits> {
            const auto it = movedFound.find("city-" + std::to_string(seed) + "-b" + std::to_string(unit) + ".json");
            if (it == movedFound.end()) return nullptr;
            const fs::path file = it->second;
            khy::isolation::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            auto edits = std::make_shared<khy::blueprint::Edits>();
            std::string why;
            if (!khy::blueprint::editsFromJson(text.str(), *edits, &why)) {
                khy::log::get(name())->warn("town: {} is not a blueprint edits file: {}", file.string(), why);
                return nullptr;
            }
            khy::log::get(name())->info("town: {} hand edits of building {} from {}", edits->removed.size() + edits->edges.size(), unit, file.string());
            return edits;
        };
    }
    // POLYGON Office's plaster and trim walls for four of the six styles (CrowdDemoTown.cpp; on by default,
    // checked on soucouyant): KHY_TOWN_OFFICE_WALLS=0 the Shops brick everywhere; KHY_TOWN_OFFICE_FLIP=1 turns them round.
    if (const char* v = std::getenv("KHY_TOWN_OFFICE_WALLS"); v && *v) m_dresser.officeWalls = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_OFFICE_FLIP"); v && *v) m_dresser.officeFlip = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_DISTRICT_KITS"); v && *v) m_dresser.districtKits = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_GLASS"); v && *v) m_glassOn = khy::toInt(v) != 0;
    // Task 156e (TownRules.h): KHY_TOWN_RULES=<file> each kind of generation's rules from a file
    // (demos/crowd_demo/rules/town_rules.json holds the defaults); a bad file keeps the defaults.
    if (const char* v = std::getenv("KHY_TOWN_RULES"); v && *v) {
        std::string error;
        khy_crowd::TownRules rules;
        if (khy_crowd::loadTownRules(v, rules, &error)) {
            o.rules = rules;
            khy::log::get(name())->info("town rules from {}", v);
        } else {
            khy::log::get(name())->error("town rules {}: {} (the defaults instead)", v, error);
        }
    }
    // Task 156j: the floor plans make room for the furniture's real size (TownRules.h fitMeasured): each
    // room rule's model as the town will draw it (from InteriorRules::pack first), measured by its bounds.
    if (m_city) {
        std::vector<std::string> notes;
        const int changed = o.rules.interiors.fitMeasured(
            [this, &o](const std::string& model, glm::vec3& size) {
                khy::ModelModule::ModelId id = 0;
                if (model.find('/') == std::string::npos && !o.rules.interiors.pack.empty()) {
                    const std::string qualified = o.rules.interiors.pack + "/" + model;
                    if (m_modelIds.count(qualified) || m_catalog.findQualified(qualified)) id = modelFor(qualified);
                }
                if (!id) id = modelFor(model, true);
                const khy::ModelData* d = id ? m_models->model(id) : nullptr;
                if (!d) return false;
                size = d->boundsMax - d->boundsMin;
                return true;
            },
            0.12f, &notes);
        for (const std::string& n : notes) khy::log::get(name())->info("furniture fitted to its model: {}", n);
        khy::log::get(name())->info("furniture fitted to its models: {} rules took their model's own size", changed);
    }
    // KHY_TOWN_STREAM=0: all at once. Off by default for benchmarks and recorded runs (their frames count from a whole town).
    const bool recorded = std::getenv("KHY_SHOTS") || std::getenv("KHY_FIXED_DT") || !m_bench.empty();
    if (const char* v = std::getenv("KHY_TOWN_STREAM"); v && *v) m_streamTown = khy::toInt(v) != 0;
    else m_streamTown = !recorded;
    if (const char* v = std::getenv("KHY_TOWN_BUDGET_MS"); v && *v) {
        m_townBudgetMs = std::clamp(khy::toDouble(v), 0.5, 100.0);
        m_townBudgetFixed = true;
    }
    m_build = std::make_unique<TownBuild>();
    // The worker: the plan, then every model file its pieces name, parsed (not the GPU part). It only reads the
    // catalog, which nothing changes while the demo runs.
    const khy::AssetCatalog* catalog = &m_catalog;
    const bool city = m_city;
    std::set<std::string> have;
    for (const auto& [key, id] : m_modelIds) have.insert(key);
    m_build->plan = std::async(std::launch::async, [o, catalog, city, have] {
        TownBuild::Plan out;
        const auto t0 = std::chrono::steady_clock::now();
        out.layout = khy_crowd::buildTown(o);
        const auto t1 = std::chrono::steady_clock::now();
        out.planMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        if (!city) return out;
        std::vector<const khy::CatalogAsset*> assets;
        std::set<std::string> seen;
        auto want = [&](const std::string& model) {
            if (model.empty() || have.count(model)) return;
            const khy::CatalogAsset* a = nullptr;
            if (model.find('/') != std::string::npos) a = catalog->findQualified(model);
            for (const char* pack : kCityPacks)
                if (!a) a = catalog->find(model, { pack });
            if (!a && model.find('/') == std::string::npos) a = catalog->find(model);
            if (a && seen.insert(a->path).second) assets.push_back(a);
        };
        for (const TownPiece& p : out.layout.pieces) {
            if (!p.preferPack.empty() && p.model.find('/') == std::string::npos) want(p.preferPack + "/" + p.model);
            want(p.model);
            want(p.fallback);
        }
        std::vector<khy::ModelData> parsed(assets.size());
        std::vector<char> ok(assets.size(), 0);
        khy::TaskPool pool(static_cast<int>(std::clamp(khy::platform::usableCpuCount() / 2u, 1u, 6u)));
        pool.run(assets.size(), [&](size_t i) {
            try {
                parsed[i] = khy::loadModel(assets[i]->path, khy::packLoadOptions(*catalog, *assets[i]));
                wallsBothSides(parsed[i], assets[i]->name);
                ok[i] = 1;
            } catch (const std::exception&) {
                ok[i] = 0; // modelFor() loads it again on the main thread and logs why
            }
        });
        for (size_t i = 0; i < assets.size(); ++i)
            if (ok[i]) out.models.emplace(assets[i]->path, std::move(parsed[i]));
        out.parseMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        return out;
    });
    // At the start the load screen is up: wait for the plan here, keeping its bar moving (and the window answering).
    if (m_app && m_app->loadScreenShown()) {
        while (m_build->plan.wait_for(std::chrono::milliseconds(8)) != std::future_status::ready) {
            const float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_build->started).count();
            m_app->reportLoading(0.6f * (1.0f - std::exp(-secs / 3.0f)), "Planning the town (on its own thread)");
        }
    }
    if (!m_streamTown) {
        m_build->plan.wait();
        townStep(1e9);
        return;
    }
    // Planned already (the start): set up now, under the load screen, so the island is made there too.
    if (m_build->plan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) townStep(0.0);
}

// One frame's share of the town: false once it is all built (m_build is gone then).
bool CrowdDemoModule::townStep(double budgetMs) {
    if (!m_build) return false;
    TownBuild& b = *m_build;
    const auto start = std::chrono::steady_clock::now();
    auto spent = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); };
    // Task 217c: a step that can't be cut up says how long it took when it is longer than a 30 fps frame,
    // so the log names what makes each long frame behind the load screen.
    auto timed = [&](const char* what, auto&& step) {
        const auto t0 = std::chrono::steady_clock::now();
        step();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 33.0) khy::log::get(name())->info("town step '{}' took {:.0f} ms in one frame", what, ms);
    };
    if (b.phase == TownBuild::Phase::Plan) {
        if (b.plan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
        TownBuild::Plan plan = b.plan.get();
        m_layout = std::move(plan.layout);
        b.models = std::move(plan.models);
        khy::log::get(name())->info("town planned on a worker in {:.0f} ms; {} model files parsed there in {:.0f} ms", plan.planMs, b.models.size(), plan.parseMs);
        {
            const khy_crowd::TownCheck& c = m_layout.check;
            khy::log::get(name())->info("town checks: {} buildings, {} shell problems, {} plan problems, {} plans drawn again, {} pieces of furniture left out", c.buildings,
                                        c.shellProblems, c.planProblems, c.plansRetried, c.furnitureDropped);
            khy::log::get(name())->info("town circulation: {} problems; {} buildings of 2+ storeys, {} stairs, {} lifts, {} halls and landings, {} corridors",
                                        c.circulationProblems, c.multiStorey, c.stairs, c.lifts, c.halls, c.corridors);
            khy::log::get(name())->info("town dressing: {} small things in rooms (WFC), {} on furniture, {} pictures, {} garden things; {} rooms the solver gave up on",
                                        c.clutterPlaced, c.topsPlaced, c.artHung, c.gardenItems, c.clutterFailed);
            for (const std::string& n : c.notes) khy::log::get(name())->warn("town check: {}", n);
        }
        b.phase = TownBuild::Phase::Setup;
    }
    if (b.phase == TownBuild::Phase::Setup) {
        m_planSpots.clear();
        m_app->camera().farPlane = std::max(600.0f, m_layout.extent * 3.0f);
        // Beyond the town: the island (its plain under the town), or a plain ground to the horizon.
        if (!m_island) makeGround(m_layout.extent * 6.0f, -0.02f, 1.0f, glm::vec3(0.36f, 0.38f, 0.34f), glm::vec3(0.36f, 0.38f, 0.34f));
        timed("edge", [&] { startEdge(); }); // the island digs the lake and grows the meadows it names
        timed("trails", [&] { addTrails(); });
        timed("island", [&] { islandFor(m_layout.extent * 0.5f * 1.4143f + 15.0f); });
        // What the follow camera keeps clear of.
        for (const TownPiece& p : m_layout.pieces) {
            const float r = p.model.find("Tree") != std::string::npos        ? 1.6f
                            : p.model.find("LightPole") != std::string::npos ? 0.35f
                            : p.model.find("Hydrant") != std::string::npos   ? 0.3f
                                                                              : 0.0f;
            if (r > 0.0f) m_poles.emplace_back(p.pos.x + p.nudge.x, p.pos.z + p.nudge.z, r);
        }
        std::vector<glm::mat4>& pieceAt = m_build->pieceAt; // where each piece went (the street lamps' bulbs)
        pieceAt.assign(m_layout.pieces.size(), glm::mat4(1.0f));
        for (size_t k = 0; k < m_layout.pieces.size(); ++k)
            pieceAt[k] = glm::rotate(glm::translate(glm::mat4(1.0f), m_layout.pieces[k].pos), glm::radians(m_layout.pieces[k].yaw), glm::vec3(0, 1, 0));
        m_pieceSpawned.assign(m_layout.pieces.size(), 0);
        b.tops.assign(m_layout.pieces.size(), 0.0f);
        // The pavements and the places to stop are final now (addTrails added the island's): their routes on a worker.
        b.routes = std::async(std::launch::async, [map = m_layout.map, spots = m_layout.spots]() mutable {
            return khy::CrowdTown::prepare(std::move(map), std::move(spots));
        });
        b.phase = m_city ? TownBuild::Phase::Pieces : TownBuild::Phase::Kit;
        m_dresser.stats.fromPack = m_dresser.stats.boxes = 0;
        if (!m_city) {
            // No pack: the town's ground as a grey board (the people still walk its pavements), the
            // buildings as plain boxes of the kit's sizes (rooms, windows and lights all the same).
            makeGround(m_layout.extent, 0.0f, m_layout.extent / 5.0f, glm::vec3(0.30f), glm::vec3(0.42f));
        }
    }
    while (b.phase == TownBuild::Phase::Pieces) {
        if (b.piece >= m_layout.pieces.size()) {
            if (!b.sizeChecked.empty())
                khy::log::get(name())->info("furniture sizes: {} models checked against their rules, {} off by more than 12 cm", b.sizeChecked.size(), b.sizeOff);
            b.phase = TownBuild::Phase::Kit;
            break;
        }
        const auto p0 = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
        spawnTownPiece(b.piece++);
        if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p0).count(); ms > 33.0)
            khy::log::get(name())->info("town step 'piece {} ({})' took {:.0f} ms in one frame", b.piece - 1, m_layout.pieces[b.piece - 1].model, ms);
        if (spent() > budgetMs) return true;
    }
    while (b.phase == TownBuild::Phase::Kit) {
        if (b.kit >= m_layout.kit.size()) {
            if (m_city) {
                // The shops and flats, wall by wall (TownKit.h).
                khy::log::get(name())->info("buildings: {} kit pieces, {} rooms ({} kinds from the packs, {} of them POLYGON Office walls; {} plain stand-ins)", m_kitPieces,
                                            m_layout.rooms.size(), m_dresser.stats.fromPack, m_dresser.stats.office, m_dresser.stats.boxes);
                khy::log::get(name())->info("buildings: Shops wall bricks (A_Wall materials): {} with their own image, {} in a plain brick colour (no image found)", m_dresser.stats.wallImages, m_dresser.stats.plainWalls);
                khy::log::get(name())->info("buildings: {} tiling surfaces mapped to run on over the joints (seamless {})", m_dresser.stats.seamlessSurfaces, m_dresser.seamless ? "on" : "off");
                timed("signals", [&] { makeSignals(); });
                timed("walls", [&] { applyWalls(); });
            } else {
                timed("walls", [&] { applyWalls(); });
            }
            b.phase = TownBuild::Phase::Rest;
            break;
        }
        // The shops and flats, wall by wall (TownKit.h), 32 at a time.
        const size_t end = std::min(m_layout.kit.size(), b.kit + 32);
        spawnKit(m_layout.kit, b.kit, end);
        b.kit = end;
        if (spent() > budgetMs) return true;
    }
    // The last steps, each its own frame when the share is small (task 217c: they were one 650 ms frame).
    while (b.phase == TownBuild::Phase::Rest) {
        switch (b.rest) {
        case 0: timed("lamps", [&] { makeLamps(m_build->pieceAt); }); break;
        case 1: timed("tour", [&] { makeTour(); }); break;
        case 2:
            // The routes from the worker; not ready yet: the next frame (all at once: wait for them).
            if (budgetMs < 1e8 && b.routes.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            timed("routes", [&] { m_town.use(b.routes.get()); });
            break;
        case 3:
            timed("town life", [&] {
                TownLife life = makeTownLife(m_layout, m_town, 11);
                addEdgeLife(life);
                m_life.setPlaces(std::move(life.places), std::move(life.jobs));
            });
            break;
        case 4:
            khy::log::get(name())->info("town: {:.0f} x {:.0f} m, {} pieces, {} pavement points, {} links, {} places to stop", m_layout.extent, m_layout.extent,
                                        m_layout.pieces.size(), m_layout.map.nodes.size(), m_layout.map.links.size(), m_layout.spots.size());
            timed("people", [&] { populateTown(); });
            break;
        default: {
            if (!m_island) timed("edge places", [&] { placeEdge(); }); // on the flat ground (with the island: once it stands, applyIsland)
            const float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - b.started).count();
            khy::log::get(name())->info("town built in {:.1f} s ({})", secs, m_streamTown ? "a little each frame" : "all at once");
            m_build.reset();
            return false;
        }
        }
        ++b.rest;
        if (spent() > budgetMs) return true;
    }
    return true;
}

// One of the layout's pieces into the world (townStep, a few a frame).
void CrowdDemoModule::spawnTownPiece(size_t k) {
    TownBuild& b = *m_build;
    std::vector<float>& tops = b.tops;
    std::set<std::string>& sizeChecked = b.sizeChecked;
    int& sizeOff = b.sizeOff;
    std::vector<glm::mat4>& pieceAt = b.pieceAt;
    TownPiece p = m_layout.pieces[k];
    // On a piece that isn't there (its pack missing): nothing to stand on (task 156d's tops).
    if (p.stackOn >= 0 && !m_pieceSpawned[static_cast<size_t>(p.stackOn)]) return;
    // A room's or garden's things from their own pack when it has them (task 156g: by bare name the
    // rugs and the stool came from POLYGON Dungeon, the drawers from Heist).
    khy::ModelModule::ModelId id = 0;
    if (!p.preferPack.empty() && p.model.find('/') == std::string::npos) {
        const std::string qualified = p.preferPack + "/" + p.model;
        if (m_modelIds.count(qualified) || m_catalog.findQualified(qualified)) id = modelFor(qualified);
    }
    if (!id) id = modelFor(p.model, !p.fallback.empty());
    if (!id && !p.fallback.empty()) {
        id = modelFor(p.fallback);
        p.scale = p.fallbackScale;
        p.pos.y += p.fallbackLift;
        p.fitHeight = 0.0f;
    }
    if (!id) return;
    const khy::ModelData* d = m_models->model(id);
    if (!d) return;
    m_pieceSpawned[k] = 1;
    // Placed by its bounds (Synty pivots vary): footprint centred on pos, bottom at pos.y.
    const glm::vec3 size = d->boundsMax - d->boundsMin;
    // A plan's furniture (task 156e): its model's own footprint against the one its rule planned
    // (TownRules.h), once a model; one that is bigger reaches past the wall it was set against,
    // one turned (its width along z) faces sideways.
    if (p.planSize.x > 0.0f && p.stretchTo.x <= 0.0f && sizeChecked.insert(p.model).second) {
        // As placed: its rule's ModelFit turned and scaled it (task 156g).
        const bool across = std::fabs(std::remainder(p.fitTurn, 180.0f)) > 45.0f;
        const glm::vec2 own = (across ? glm::vec2(size.z, size.x) : glm::vec2(size.x, size.z)) * p.fitScale;
        const glm::vec2 plan = p.planSize;
        const float straight = std::max(std::fabs(own.x - plan.x), std::fabs(own.y - plan.y));
        const float turned = std::max(std::fabs(own.x - plan.y), std::fabs(own.y - plan.x));
        if (straight > 0.12f) {
            ++sizeOff;
            khy::log::get(name())->warn("furniture size: {} ({}) is {:.2f} x {:.2f} m (width x depth, {:.2f} high), its rule says {:.2f} x {:.2f}{}", p.model,
                                        d->sourcePath, own.x, own.y, size.y * p.fitScale, plan.x, plan.y,
                                        turned + 0.05f < straight ? " (it fits turned: its front is not +z)" : "");
        }
    }
    glm::vec3 scale(p.scale);
    if (p.fitHeight > 0.0f) scale = glm::vec3(p.fitHeight / std::max(size.y, 0.001f));
    if (p.stretch) scale = glm::vec3(5.0f / std::max(size.x, 0.01f), 1.0f, 5.0f / std::max(size.z, 0.01f));
    if (p.stretchTo.x > 0.0f) {
        // Task 156j: a rug to its spot along each side (ModelFit::stretch), as thin as it was.
        const bool across = std::fabs(std::remainder(p.fitTurn, 180.0f)) > 45.0f;
        const glm::vec2 want = across ? glm::vec2(p.stretchTo.y, p.stretchTo.x) : p.stretchTo;
        scale = glm::vec3(want.x / std::max(size.x, 0.01f), 1.0f, want.y / std::max(size.z, 0.01f));
        scale.y = std::min(scale.x, scale.z);
    }
    const glm::vec3 centre = (d->boundsMin + d->boundsMax) * 0.5f;
    glm::vec3 pos = p.pos;
    if (p.stackOn >= 0) pos.y = tops[static_cast<size_t>(p.stackOn)];
    tops[k] = pos.y + size.y * scale.y;
    pos += p.nudge;
    glm::mat4 t = glm::translate(glm::mat4(1.0f), pos);
    t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
    t = glm::scale(t, scale);
    if (!p.keepPivot) t = glm::translate(t, glm::vec3(-centre.x, -d->boundsMin.y, -centre.z));
    pieceAt[k] = t;
    m_instances.push_back(m_models->spawn(id, t));
    // A flat's furniture and the shops' ceiling lights go with the walls in the walls-off view.
    const bool hidesWithWalls = hidesWithWallsOff(m_layout, p);
    if (hidesWithWalls) m_wallsHide.push_back(m_instances.back());
    if (p.interior) m_interior.push_back({ m_instances.back(), glm::vec2(pos.x, pos.z), hidesWithWalls, true });
}

void CrowdDemoModule::populateTown() {
    if (m_variants.empty()) return;
    // Without the town's life nobody is sent to the busker's pitch or behind the hot dog stand:
    // anyone may take them, and the audience and the queue gather as they used to.
    std::vector<khy::CrowdSpot> spots = m_layout.spots;
    if (!m_lifeOn)
        for (khy::CrowdSpot& sp : spots) {
            sp.staffOnly = false;
            sp.needs = -1;
        }
    m_town.setSpots(std::move(spots));
    m_town.populate(static_cast<uint32_t>(std::max(0, m_townPeople)), m_variants, 1234);
    if (m_lifeOn) startLife();
    else m_life.clear();
    m_tickLeft = 0.0f;
    m_town.write(m_agents, 1.0f);
    if (m_edgePlaced) m_wild.write(m_agents);
    m_crowd->setPeople(m_agents);
}

void CrowdDemoModule::buildPlane() {
    const uint32_t count = kPlaneCounts[static_cast<size_t>(std::clamp(m_planeChoice, 0, static_cast<int>(kPlaneCounts.size()) - 1))];
    khy::BigCrowdModule::Plane p;
    p.count = count;
    p.collide = m_collide;
    p.scenario = m_scenario;
    p.personalSpace = m_personalSpace;
    p.density = m_scenario == 1 ? 0.5f : 0.35f;
    const float side = std::sqrt(static_cast<float>(count) / p.density);
    m_app->camera().farPlane = std::max(600.0f, side * 2.5f);
    if (m_world) {
        buildWorld(side * 0.5f, p);
        m_app->camera().farPlane = std::max(m_app->camera().farPlane, m_worldLayout.extent * 3.0f);
    } else {
        // A checkerboard of 20 m squares (scale at a glance), at most 200 a side.
        const float squares = std::min(200.0f, std::ceil(side * 1.2f / 20.0f));
        makeGround(side * 1.2f, 0.0f, squares, glm::vec3(0.40f, 0.42f, 0.40f), glm::vec3(0.50f, 0.51f, 0.48f));
        m_worldLayout = WorldLayout{};
    }
    // Beyond it, 0.3 m lower: at 5 cm the far ground won the depth test over the checkerboard
    // in patches when seen from high up (the plane's far plane is kilometres away). Or the island,
    // its plain 0.4 m under everything built.
    if (!m_island) makeGround(side * 8.0f, -0.3f, 1.0f, glm::vec3(0.33f, 0.36f, 0.31f), glm::vec3(0.33f, 0.36f, 0.31f));
    islandFor((m_world ? m_worldLayout.extent : side * 0.6f) * 1.4143f + 15.0f);
    m_crowd->startPlane(p);
    buildDronePath();
}

// ---------------------------------------------------------------- the world round the plane

khy::ModelModule::ModelId CrowdDemoModule::modelForAsset(const khy::CatalogAsset& asset) {
    if (auto it = m_modelIds.find(asset.path); it != m_modelIds.end()) return it->second;
    khy::ModelModule::ModelId id = 0;
    try {
        id = m_models->load(asset.path, khy::packLoadOptions(m_catalog, asset));
    } catch (const std::exception& e) {
        khy::log::get(name())->warn("{} ({}): {}", asset.name, asset.pack, e.what());
    }
    m_modelIds[asset.path] = id;
    return id;
}

// Each role's models: candidates from the catalog in a fixed shuffled order, loaded until
// enough fit (the rest of a try that doesn't fit is unloaded again).
void CrowdDemoModule::chooseWorldModels() {
    if (m_worldChosen) return;
    m_worldChosen = true;
    auto log = khy::log::get(name());
    // determinism: ok (how long choosing took, for the log)
    const auto start = std::chrono::steady_clock::now();
    auto choose = [&](WorldRole role, const std::vector<std::string>& packs, size_t want, size_t tries, uint64_t seed) {
        std::vector<WorldModel> got;
        size_t tried = 0;
        for (const khy::CatalogAsset* a : worldCandidates(m_catalog, role, packs, seed)) {
            if (got.size() >= want || tried >= tries) break;
            ++tried;
            // Known: loaded before (by the town, the island's script or an earlier try), so never unloaded here.
            const bool known = m_modelIds.count(a->path) > 0 || m_models->find(a->path) != 0;
            const khy::ModelModule::ModelId id = modelForAsset(*a);
            const khy::ModelData* d = id ? m_models->model(id) : nullptr;
            if (!d) continue;
            glm::vec3 size = d->boundsMax - d->boundsMin;
            const float unit = worldUnitScale(role, size);
            size *= unit;
            if (!worldSizeFits(role, size)) {
                if (!known && m_models->unload(id)) m_modelIds.erase(a->path);
                continue;
            }
            // A building shows at least three sides with something on them (no kit piece's plain back and
            // sides, no facade with nothing behind it), its plainest turned to the fields behind.
            float turn = 0.0f;
            if (role == WorldRole::Building) {
                int plainest = 1;
                if (worldDetailedSides(worldSideDetail(*d), &plainest) < 3) {
                    if (!known && m_models->unload(id)) m_modelIds.erase(a->path);
                    continue;
                }
                turn = worldTurnFor(plainest);
                if (std::fabs(turn) == 90.0f) std::swap(size.x, size.z);
            }
            m_unitScale[id] = unit;
            got.push_back({ static_cast<int>(id), size, turn });
        }
        return got;
    };
    const auto& districts = worldDistricts();
    std::string summary;
    for (size_t k = 0; k < districts.size(); ++k) {
        m_worldModels.buildings[k] = choose(WorldRole::Building, districts[k].packs, 12, 80, 100 + k);
        m_worldModels.nature[k] = choose(WorldRole::Nature, districts[k].nature, 10, 35, 200 + k);
        // A district whose packs aren't installed: trees from any pack (its buildings fall back to the city's in layoutWorld).
        if (m_worldModels.nature[k].empty()) m_worldModels.nature[k] = choose(WorldRole::Nature, {}, 10, 35, 200 + k);
        summary += std::string(" ") + districts[k].name + " " + std::to_string(m_worldModels.buildings[k].size()) + " buildings, " +
                   std::to_string(m_worldModels.nature[k].size()) + " trees and rocks;";
    }
    m_worldModels.vehicles = choose(WorldRole::Vehicle, {}, 12, 50, 300);
    m_worldModels.lamps = choose(WorldRole::Lamp, {}, 3, 15, 301);
    m_worldModels.benches = choose(WorldRole::Bench, {}, 3, 15, 302);
    m_worldModels.bins = choose(WorldRole::Bin, {}, 3, 15, 303);
    m_worldModels.landmarks = choose(WorldRole::Landmark, {}, 16, 60, 304);
    // And trees standing in the square (the taller ones), a third of what stands there at most.
    for (const WorldModel& m : choose(WorldRole::Nature, {}, 12, 40, 305))
        if (m.size.y >= 4.0f && m.size.y <= 18.0f && m_worldModels.landmarks.size() < 24) m_worldModels.landmarks.push_back(m);
    // determinism: ok (log only)
    const float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    log->info("world:{} {} vehicles, {} lamps, {} benches, {} bins, {} things to stand in the crowd ({:.1f} s to choose)", summary,
              m_worldModels.vehicles.size(), m_worldModels.lamps.size(), m_worldModels.benches.size(), m_worldModels.bins.size(),
              m_worldModels.landmarks.size(), secs);
}

void CrowdDemoModule::makeStrips(const std::vector<WorldStrip>& strips) {
    if (strips.empty()) return;
    khy::ModelData d;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const WorldStrip& st : strips) {
        khy::ModelMaterial m;
        m.baseColor = st.colour;
        m.roughness = 0.95f;
        d.materials.push_back(m);
        khy::ModelMesh mesh;
        mesh.material = static_cast<uint32_t>(d.materials.size() - 1);
        for (const glm::vec2 c : { glm::vec2(st.min.x, st.min.y), glm::vec2(st.max.x, st.min.y), glm::vec2(st.max.x, st.max.y), glm::vec2(st.min.x, st.max.y) }) {
            khy::ModelVertex v;
            v.position = glm::vec3(c.x, st.y, c.y);
            v.normal = glm::vec3(0, 1, 0);
            v.uv = c / 10.0f;
            mesh.vertices.push_back(v);
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        for (uint32_t k : { 0u, 2u, 1u, 0u, 3u, 2u }) mesh.indices.push_back(k); // counter-clockwise from above
        d.meshes.push_back(std::move(mesh));
    }
    d.boundsMin = lo;
    d.boundsMax = hi;
    const std::string key = "crowd_world_ground_" + std::to_string(static_cast<int>(hi.x));
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key, true);
    m_instances.push_back(m_models->spawn(id));
}

void CrowdDemoModule::buildWorld(float halfSide, khy::BigCrowdModule::Plane& plane) {
    chooseWorldModels();
    m_worldModels.halfSide = halfSide;
    m_worldModels.seed = 21;
    m_worldLayout = layoutWorld(m_worldModels);
    std::vector<WorldStrip> strips;
    for (const WorldStrip& st : m_worldLayout.strips)
        if (!st.field || !m_island) strips.push_back(st); // on the island its own grass is the fields
    makeStrips(strips);
    for (const WorldPiece& piece : m_worldLayout.pieces) {
        const khy::ModelModule::ModelId id = static_cast<khy::ModelModule::ModelId>(piece.model);
        const khy::ModelData* d = m_models->model(id);
        if (!d) continue;
        const auto u = m_unitScale.find(id);
        const float scale = (u != m_unitScale.end() ? u->second : 1.0f) * piece.scale;
        const glm::vec3 centre = (d->boundsMin + d->boundsMax) * 0.5f;
        glm::vec3 at = piece.pos;
        if (piece.nature && m_island) at.y = kIslandPlain; // on the island's plain
        glm::mat4 t = glm::translate(glm::mat4(1.0f), at);
        t = glm::rotate(t, glm::radians(piece.yaw), glm::vec3(0, 1, 0));
        t = glm::scale(t, glm::vec3(scale));
        t = glm::translate(t, glm::vec3(-centre.x, -d->boundsMin.y, -centre.z));
        m_instances.push_back(m_models->spawn(id, t));
    }
    plane.obstacles = m_worldLayout.obstacles;
    khy::log::get(name())->info("world round {:.0f} m of crowd: {} pieces, {} things standing in the crowd, {:.0f} m to its edge",
                                halfSide * 2.0f, m_worldLayout.pieces.size(), m_worldLayout.obstacles.size(), m_worldLayout.extent);
}

// ---------------------------------------------------------------- the drone

// A closed loop: for each of a few things standing in the crowd, high over the ring road
// on its side, down past the middle distance, low over the heads round it, and up again.
// Never lower than the things it passes (plus 4 m) or the buildings it crosses.
void CrowdDemoModule::buildDronePath() {
    m_dronePath.clear();
    m_droneLen.clear();
    m_droneS = 0.0f;
    const float E = std::max(15.0f, m_crowd->planeSide() * 0.5f);
    const float high = std::clamp(E * 0.25f + 60.0f, 70.0f, 220.0f);
    const float ring = m_world ? E + 8.0f : E * 0.9f;
    khy::Rng rng(77);
    // The places to visit, round the middle by angle.
    std::vector<glm::vec3> spots; // x, z, radius
    spots.reserve(m_worldLayout.obstacles.size());
    for (const glm::vec3& o : m_worldLayout.obstacles) spots.push_back(o);
    if (spots.empty())
        for (int k = 0; k < 6; ++k) {
            const float a = static_cast<float>(k) * 1.047f;
            spots.emplace_back(std::cos(a) * E * 0.5f, std::sin(a) * E * 0.5f, 2.0f);
        }
    std::sort(spots.begin(), spots.end(), [](const glm::vec3& a, const glm::vec3& b) { return std::atan2(a.y, a.x) < std::atan2(b.y, b.x); });
    const size_t visits = std::min<size_t>(spots.size(), 7);
    std::vector<glm::vec3> way;
    for (size_t k = 0; k < visits; ++k) {
        const glm::vec3 o = spots[k * spots.size() / visits];
        const glm::vec2 c(o.x, o.y);
        glm::vec2 dir = glm::length(c) > 1.0f ? glm::normalize(c) : glm::vec2(1.0f, 0.0f);
        const glm::vec2 onRing = dir * ring / std::max(std::max(std::fabs(dir.x), std::fabs(dir.y)), 0.01f);
        const glm::vec2 away = glm::length(onRing - c) > 1.0f ? glm::normalize(onRing - c) : dir;
        const glm::vec2 across(-away.y, away.x);
        const float r = o.z + 8.0f, low = rng.range(2.8f, 4.0f);
        way.emplace_back(onRing.x, high * rng.range(0.7f, 1.0f), onRing.y);
        const glm::vec2 mid = glm::mix(onRing, c, 0.6f);
        way.emplace_back(mid.x, 28.0f, mid.y);
        const glm::vec2 a = c + away * r, b = c + across * r, e = c - away * r * 0.7f + across * r * 0.7f;
        way.emplace_back(a.x, low, a.y);
        way.emplace_back(b.x, low, b.y);
        way.emplace_back(e.x, low + 2.0f, e.y);
    }
    // Catmull-Rom through them, closed, 24 points a span.
    const size_t n = way.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 &p0 = way[(i + n - 1) % n], &p1 = way[i], &p2 = way[(i + 1) % n], &p3 = way[(i + 2) % n];
        for (int k = 0; k < 24; ++k) {
            const float t = static_cast<float>(k) / 24.0f, t2 = t * t, t3 = t2 * t;
            m_dronePath.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
        }
    }
    // Clearance: over the things in the crowd, and over the buildings.
    const std::vector<glm::vec3>& tall = m_worldLayout.landmarks;
    for (glm::vec3& p : m_dronePath) {
        p.y = std::max(p.y, 2.6f);
        for (size_t k = 0; k < tall.size() && k < m_worldLayout.obstacles.size(); ++k) {
            const glm::vec3& o = m_worldLayout.obstacles[k];
            if (glm::length(glm::vec2(p.x, p.z) - glm::vec2(o.x, o.y)) < o.z + 3.0f) p.y = std::max(p.y, tall[k].y + 4.0f);
        }
        if (m_world && std::max(std::fabs(p.x), std::fabs(p.z)) > E + 20.0f) p.y = std::max(p.y, 95.0f);
    }
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<glm::vec3> smooth = m_dronePath;
        for (size_t i = 0; i < smooth.size(); ++i)
            smooth[i].y = std::max(m_dronePath[i].y, (m_dronePath[(i + smooth.size() - 1) % smooth.size()].y + m_dronePath[i].y * 2.0f + m_dronePath[(i + 1) % smooth.size()].y) * 0.25f);
        m_dronePath = std::move(smooth);
    }
    float total = 0.0f;
    for (size_t i = 0; i < m_dronePath.size(); ++i) {
        m_droneLen.push_back(total);
        total += glm::length(m_dronePath[(i + 1) % m_dronePath.size()] - m_dronePath[i]);
    }
    m_droneLen.push_back(total);
}

bool CrowdDemoModule::droneCamera(khy::Camera& camera, float dt) {
    if (m_dronePath.size() < 4) return false;
    const float total = m_droneLen.back();
    auto at = [&](float s) {
        s = std::fmod(s, total);
        if (s < 0.0f) s += total;
        const size_t i = static_cast<size_t>(std::upper_bound(m_droneLen.begin(), m_droneLen.end(), s) - m_droneLen.begin()) - 1;
        const size_t j = (i + 1) % m_dronePath.size();
        const float span = std::max(m_droneLen[i + 1] - m_droneLen[i], 1e-4f);
        return glm::mix(m_dronePath[i], m_dronePath[j], (s - m_droneLen[i]) / span);
    };
    const glm::vec3 here = at(m_droneS);
    // Slow over the heads, fast high up: about 8 m/s low, 50 m/s at 200 m.
    m_droneS += (6.0f + here.y * 0.22f) * dt;
    const glm::vec3 pos = at(m_droneS);
    glm::vec3 ahead = at(m_droneS + 25.0f) - pos;
    ahead.y *= 0.5f;
    glm::vec3 dir = glm::length(ahead) > 1e-3f ? glm::normalize(ahead) : glm::vec3(0, 0, 1);
    // Looking round: a sweep side to side, wider low down; high up the look turns to the crowd.
    const float t = m_viewTime;
    const float lowness = std::clamp(1.0f - (pos.y - 3.0f) / 30.0f, 0.0f, 1.0f);
    const float yaw = glm::radians(50.0f * lowness * std::sin(t * 0.23f) + 20.0f * std::sin(t * 0.071f));
    dir = glm::vec3(dir.x * std::cos(yaw) - dir.z * std::sin(yaw), dir.y, dir.x * std::sin(yaw) + dir.z * std::cos(yaw));
    const float highness = std::clamp((pos.y - 20.0f) / 80.0f, 0.0f, 1.0f);
    const glm::vec3 toCrowd = glm::normalize(glm::vec3(pos.x * 0.4f, 0.0f, pos.z * 0.4f) - pos); // a point between here and the middle, on the ground
    dir = glm::normalize(glm::mix(dir, toCrowd, highness * 0.85f) + glm::vec3(0.0f, -0.08f * lowness, 0.0f));
    camera.position = pos;
    camera.target = pos + dir * 10.0f;
    return true;
}

void CrowdDemoModule::startPlane() {
    clearScene();
    buildPlane();
}

void CrowdDemoModule::setScene(Scene scene) {
    if (scene != m_scene) {
        // The drone flies the plane; the town has its own flights.
        if (scene == Scene::Plane && m_view == View::FlyOver) m_view = View::Drone;
        if (scene == Scene::Town && m_view == View::Drone) m_view = View::FlyOver;
        if (scene == Scene::Plane && (m_view == View::Follow || m_view == View::Shops)) m_view = View::Drone;
        m_viewChoice = static_cast<int>(m_view);
    }
    m_scene = scene;
    m_sceneChoice = static_cast<int>(scene);
    clearScene();
    if (scene == Scene::Town) buildTown();
    else buildPlane();
    m_viewTime = 0.0f;
    m_frameMs.clear();
    m_gpuMs.clear();
}

// ---------------------------------------------------------------- the island and the sky

void CrowdDemoModule::islandFor(float flat) {
    // In 50 m steps: scenes and crowd sizes that need about the same plain share one island, kept
    // instead of made again (1-4 s each time: erosion and some 20,000 trees).
    m_islandFlat = std::ceil(flat / 50.0f) * 50.0f;
    flat = m_islandFlat;
    // The plain a third of the way to the edge, 4 to 16 km across (1025 heights a side: 4 to 16 m apart).
    m_islandSize = m_island ? std::clamp(flat * 2.0f / 0.32f, 4000.0f, 16000.0f) : 0.0f;
    if (m_island) m_app->camera().farPlane = std::max(m_app->camera().farPlane, m_islandSize * 1.2f);
    m_islandPending = true;
    applyIsland();
}

void CrowdDemoModule::applyIsland() {
    if (!m_islandPending || !m_scripts || !m_scripts->hasVm() || m_scripts->vm().hookCount("CrowdIsland") == 0) return;
    m_islandPending = false;
    const glm::vec3 want(m_island ? 1.0f : 0.0f, m_islandFlat, m_islandSize);
    if (want == m_islandMade) return; // the one there already
    m_islandMade = want;
    m_benchSettle = true; // a long frame: not one to measure
    // determinism: ok (how long it took, for the log)
    const auto start = std::chrono::steady_clock::now();
    // After the start (Tab to the other scene): the island takes 1-4 s on this thread (the Lua build, erosion,
    // some 20,000 trees), so the load screen covers it instead of a frozen picture (task 217b). At the start
    // the start's own load screen is up already.
    const bool midGame = m_app && !m_app->loadScreenShown();
    if (midGame && m_island) m_app->showLoadScreen("Raising the island");
    // The wild ring for the town's island (nil: none).
    const bool edge = m_scene == Scene::Town && m_wildOn && !m_edge.meadows.empty();
    if (m_scripts->vm().hookCount("CrowdEdge") > 0)
        m_scripts->vm().callHookWith("CrowdEdge", [this, edge](lua_State* L) {
            if (!edge) {
                lua_pushnil(L);
                return 1;
            }
            auto circle = [L](float x, float z, float r) {
                lua_createtable(L, 3, 0);
                lua_pushnumber(L, static_cast<lua_Number>(x));
                lua_rawseti(L, -2, 1);
                lua_pushnumber(L, static_cast<lua_Number>(z));
                lua_rawseti(L, -2, 2);
                lua_pushnumber(L, static_cast<lua_Number>(r));
                lua_rawseti(L, -2, 3);
            };
            lua_createtable(L, 0, 3);
            circle(m_edge.lake.x, m_edge.lake.y, m_edge.lakeRadius);
            lua_setfield(L, -2, "lake");
            lua_createtable(L, static_cast<int>(m_edge.buildings.size()), 0);
            for (size_t i = 0; i < m_edge.buildings.size(); ++i) {
                circle(m_edge.buildings[i].pos.x, m_edge.buildings[i].pos.y, m_edge.buildings[i].radius);
                lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
            }
            lua_setfield(L, -2, "pads");
            lua_createtable(L, static_cast<int>(m_edge.meadows.size()), 0);
            for (size_t i = 0; i < m_edge.meadows.size(); ++i) {
                circle(m_edge.meadows[i].x, m_edge.meadows[i].y, m_edge.meadows[i].z);
                lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
            }
            lua_setfield(L, -2, "meadows");
            lua_createtable(L, static_cast<int>(m_trailPoints.size()), 0);
            for (size_t i = 0; i < m_trailPoints.size(); ++i) {
                circle(m_trailPoints[i].x, m_trailPoints[i].y, 1.4f);
                lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
            }
            lua_setfield(L, -2, "trail");
            return 1;
        });
    m_scripts->vm().callHook("CrowdIsland", m_island, static_cast<double>(m_islandFlat), static_cast<double>(m_islandSize), 7.0);
    if (m_island && m_scene == Scene::Town) placeEdge();
    if (midGame) m_app->hideLoadScreen();
    // determinism: ok (log only)
    const float secs = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    if (m_island)
        khy::log::get(name())->info("island: {:.1f} km across, a plain {:.0f} m round the middle ({:.1f} s to make)", m_islandSize / 1000.0f,
                                    m_islandFlat, secs);
}

void CrowdDemoModule::applySky() {
    if (!m_skyPending || !m_scripts || !m_scripts->hasVm() || m_scripts->vm().hookCount("CrowdSky") == 0) return;
    m_skyPending = false;
    m_clockOn = false; // a new mood: the town's clock lights the scene again on the next frame (applyClock)
    m_app->setMood(kLights[static_cast<size_t>(std::clamp(m_lightChoice, 0, static_cast<int>(kLights.size()) - 1))]);
    // The lights' moods bring a photo sky (Poly Haven HDRI) with its own clouds painted in: the engine's
    // clouds and weather draw over its own sky only, so with the photo the sky never changes. The engine sky
    // takes the photo's colours (the same analysis the photo sky gives fog and reflections), and its sun.
    khy::Sky& sky = m_app->lighting().sky;
    if (m_skyChoice == 0 && sky.kind == khy::Sky::Kind::Image) {
        std::string error;
        if (const auto photo = khy::SkyImage::cached(sky.image, &error)) {
            const khy::SkyImage::Analysis& a = photo->analysis();
            sky.zenith = a.zenith * sky.intensity;
            sky.horizon = a.horizon * sky.intensity;
            sky.ground = a.ground * sky.intensity;
        }
        sky.kind = khy::Sky::Kind::Gradient;
    }
    m_scripts->vm().callHook("CrowdSky", std::string(kWeathers[static_cast<size_t>(std::clamp(m_weatherChoice, 0, static_cast<int>(kWeathers.size()) - 1))]),
                             m_cloudChoice != 0 ? 1.0 : 0.0);
}

// ---------------------------------------------------------------- set up and every frame

void CrowdDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_models = app.getModule<khy::ModelModule>();
    m_crowd = app.getModule<khy::BigCrowdModule>();
    m_orbit = app.getModule<khy::OrbitCameraModule>();
    m_scripts = app.getModule<khy::ScriptModule>();
    m_bar = app.getModule<khy::LoadingBarModule>();
    m_ragdolls = khy::bestRagdollPhysics(app.findCapability<khy::IRagdollPhysics>());
    m_limp.mode = LimpKills::modeFromEnv();
    m_limpAll = m_limp.mode == LimpKills::Mode::All;
    // The Free view is the engine's drone camera (task 217): it climbs, glides and turns smoothly. Leaving it
    // (F4, Share, B) goes back to the flight over the town.
    m_drone = app.getModule<khy::DroneCameraModule>();
    if (m_drone) {
        m_drone->setGround([this](float x, float z, float& y) {
            y = groundAt(x, z);
            return true;
        });
        m_drone->onChange = [this](bool flying) {
            if (m_droneGuard) return;
            if (flying && m_view != View::Free) setView(View::Free);
            else if (!flying && m_view == View::Free) setView(View::FlyOver);
        };
    }
    m_pool = std::make_unique<khy::TaskPool>(std::max(1, static_cast<int>(khy::platform::usableCpuCount()) - 2));
    findAssets();
    bakeBodies();
    if (const char* v = std::getenv("KHY_WILD"); v && *v) m_wildOn = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_CROWD_WALLS"); v && *v) m_wallsOff = khy::toInt(v) == 0;
    if (const char* v = std::getenv("KHY_CROWD_FOLLOW"); v && std::string_view(v) == "inside") m_followInside = true;
    if (const char* v = std::getenv("KHY_WILD_KILL"); v && *v) m_wildKillAt = std::max(0.0f, static_cast<float>(khy::toDouble(v)));
    if (const char* v = std::getenv("KHY_OPTION_CROWD_AUTO_WALLS"); v && (std::string(v) == "off" || std::string(v) == "0")) m_autoWalls.enabled = false;
    // KHY_TOWN_LIGHTS=night|on|off: the town's lights (the panel's Lights row); KHY_TOWN_LIGHT_BRIGHT=<x>.
    if (const char* v = std::getenv("KHY_TOWN_LIGHTS"); v && *v) m_lampMode = std::string(v) == "on" ? 1 : std::string(v) == "off" ? 2 : 0;
    if (const char* v = std::getenv("KHY_TOWN_LIGHT_BRIGHT"); v && *v) m_lampBright = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 10.0f);
    // KHY_TOWN_LAMP_GLOW=<x>: the street lamps' lenses (0 = unlit glass).
    if (const char* v = std::getenv("KHY_TOWN_LAMP_GLOW"); v && *v) m_lampGlow = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 10.0f);
    // KHY_TOWN_LAMP_FADE=0: street lamps light their whole reach evenly, the pools before task 133f (to compare).
    if (const char* v = std::getenv("KHY_TOWN_LAMP_FADE"); v && *v) m_lampFade = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_WILD_DENSITY"); v && *v) m_wildDensity = std::clamp(khy::toInt(v), 0, 400);
    // KHY_OPTION_CROWD_CLICK_PROFILE=off: a click picks nobody (no profile cards, as before row 31b).
    if (const char* v = std::getenv("KHY_OPTION_CROWD_CLICK_PROFILE"); v && (std::string(v) == "off" || std::string(v) == "0")) m_clickProfiles = false;
    // KHY_CROWD_PROFILE=<n>: the n-th resident's card open from the start; a<n>: the n-th animal's (a film of the card).
    if (const char* v = std::getenv("KHY_CROWD_PROFILE"); v && *v) m_profileAtStart = v;
    // KHY_OPTION_WILD_WEATHER=off: the animals don't notice rain or storms (as before row 32).
    if (const char* v = std::getenv("KHY_OPTION_WILD_WEATHER"); v && (std::string(v) == "off" || std::string(v) == "0")) m_wild.settings().weather = false;
    // Off the town's square (the trails to the cottages and the farm) the walkers keep to the island's ground.
    m_town.setGround([this](float x, float z, float& y) {
        const float half = m_layout.extent * 0.5f + 1.0f;
        if (!m_island || (std::fabs(x) < half && std::fabs(z) < half)) return false;
        y = groundAt(x, z);
        return true;
    });
    if (m_wildOn) bakeAnimals();
    else m_wildKinds.assign(m_wildManifest.species.size(), {});
    m_wild.setKinds(m_wildKinds, m_wildManifest);
    m_watch.watch("Wild edge", m_wild.ai());
    if (const char* v = std::getenv("KHY_CROWD_PEOPLE"); v && *v) m_townPeople = std::max(0, khy::toInt(v));
    if (const char* v = std::getenv("KHY_CROWD_PLANE"); v && *v) {
        const uint32_t want = static_cast<uint32_t>(std::max(0, khy::toInt(v)));
        for (size_t i = 0; i < kPlaneCounts.size(); ++i)
            if (kPlaneCounts[i] <= want) m_planeChoice = static_cast<int>(i);
    }
    if (const char* v = std::getenv("KHY_CROWD_COLLIDE"); v && *v) m_collide = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_CROWD_CROSS"); v && *v) m_scenario = khy::toInt(v) != 0 ? 1 : 0;
    if (const char* v = std::getenv("KHY_CROWD_VIEW"); v && *v) {
        // "fly" is the flight over the town (it was the free camera, which stays where it starts: task 133d).
        const std::string s = v;
        m_view = s == "street" ? View::Street : s == "plaza" ? View::Plaza : s == "free" ? View::Free : s == "drone" ? View::Drone : s == "follow" ? View::Follow : s == "fly" || s == "flyover" ? View::FlyOver : s == "shops" ? View::Shops : s == "suburb" ? View::Suburb : s == "plans" ? View::Plans : s == "inside" ? View::Inside : s == "block" ? View::Block : s == "bench" ? View::Bench : View::FlyOver;
    } else if (const char* sc = std::getenv("KHY_CROWD_SCENE"); sc && std::string(sc) == "plane") {
        m_view = View::Drone;
    }
    if (const char* v = std::getenv("KHY_CROWD_WORLD"); v && *v) m_world = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_CROWD_ISLAND"); v && *v) m_island = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_CROWD_SWITCH"); v && *v) m_switchAt = khy::toInt(v);
    if (const char* v = std::getenv("KHY_CROWD_WEATHER"); v && *v)
        for (size_t i = 0; i < kWeathers.size(); ++i)
            if (std::string(v) == kWeathers[i]) m_weatherChoice = static_cast<int>(i);
    if (const char* v = std::getenv("KHY_CROWD_LIGHT"); v && *v)
        for (size_t i = 0; i < kLights.size(); ++i)
            if (std::string(v) == kLights[i]) m_lightChoice = static_cast<int>(i);
    if (const char* v = std::getenv("KHY_CROWD_CLOUDS"); v && *v) m_cloudChoice = khy::toInt(v) != 0 ? 1 : 0;
    // The living town (docs/LIVING_TOWN.md).
    if (const char* v = std::getenv("KHY_LIFE"); v && *v) m_lifeOn = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_LIFE_HOUR"); v && *v) m_startHour = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 23.99f);
    if (const char* v = std::getenv("KHY_LIFE_SPEED"); v && *v) {
        const float want = static_cast<float>(khy::toDouble(v));
        for (size_t i = 0; i < kLifeSpeeds.size(); ++i)
            if (kLifeSpeeds[i] <= want) m_speedChoice = static_cast<int>(i);
    }
    if (const char* v = std::getenv("KHY_LIFE_SKY"); v && *v) m_skyClock = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_MOON"); v && *v)
        for (size_t i = 0; i < kMoons.size(); ++i)
            if (std::string(v) == kMoons[i]) m_moonChoice = static_cast<int>(i);
    if (const char* v = std::getenv("KHY_MOON_LIGHT"); v && *v) m_moonLight = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 3.0f);
    if (const char* v = std::getenv("KHY_MOON_SKY"); v && *v) m_moonSky = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, 3.0f);
    if (const char* v = std::getenv("KHY_LAMP_SHADOWS"); v && *v) m_lampShadows = std::clamp(khy::toInt(v), 0, 4);
    if (const char* v = std::getenv("KHY_SHOP_SHADOWS"); v && *v) m_shopShadows = std::clamp(khy::toInt(v), 0, 4);
    if (const char* v = std::getenv("KHY_CROWD_POINT_SHADOWS"); v && *v && m_crowd) m_crowd->settings().pointShadows = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_TOWN_ROOM_CLIP"); v && *v) m_roomClip = khy::toInt(v) != 0;
    if (const char* v = std::getenv("KHY_LIFE_STATS"); v && *v) {
        m_lifeStatsFile = v;
        if (std::FILE* f = std::fopen(m_lifeStatsFile.c_str(), "w")) { // R7 allowed: the file KHY_LIFE_STATS names
            std::fputs("day,hour,asleep,at_home,at_work,lunch,shopping,out,on_the_way,indoors,outdoors\n", f);
            std::fclose(f);
        }
    }
    if (const char* v = std::getenv("KHY_CROWD_SKY"); v && *v) m_skyChoice = std::string(v) == "photo" ? 1 : 0;
    // A run of every size: KHY_CROWD_BENCH=<file.csv> (docs/BIG_CROWDS.md, "Benchmark").
    if (const char* v = std::getenv("KHY_CROWD_BENCH"); v && *v) {
        m_benchFile = v;
        for (uint32_t n : { 1000u, 3000u, 6000u, 10000u, 20000u }) m_bench.push_back({ Scene::Town, n, true, 0 });
        for (uint32_t n : { 10000u, 100000u, 250000u, 500000u, 1000000u }) m_bench.push_back({ Scene::Plane, n, true, 0 });
        m_bench.push_back({ Scene::Plane, 1000000u, false, 0 });
        m_bench.push_back({ Scene::Plane, 250000u, true, 1 });
        m_bench.push_back({ Scene::Plane, 2000000u, false, 0 });
        // KHY_CROWD_BENCH_SECONDS=<s>: each row measured that long (6 by default; 20 steadies the p95 and p99).
        if (const char* t = std::getenv("KHY_CROWD_BENCH_SECONDS"); t && *t) m_benchSeconds = std::clamp(static_cast<float>(khy::toDouble(t)), 1.0f, 600.0f);
        // KHY_CROWD_BENCH_TOWN=1: only the town at its 3,000 people (a night or light setting measured alone).
        if (const char* t = std::getenv("KHY_CROWD_BENCH_TOWN"); t && khy::toInt(t) != 0) m_bench = { { Scene::Town, 3000u, true, 0 } };
        if (std::FILE* f = std::fopen(m_benchFile.c_str(), "w")) { // R7 allowed: the file KHY_CROWD_BENCH names
            std::fputs("scene,people,collision,scenario,frames,avg_ms,p95_ms,max_ms,budget_share,gpu_ms,full,mid,low,cards,triangles_m,draw_calls,town_tick_ms,p99_ms,lights_on,lamp_shadows,missed_refreshes,shown_p95_ms,model_copies,model_full_tris_m,model_coarsest_tris_m,models_with_levels,models_kept_full,models_small,lod_bias_now\n", f);
            std::fclose(f);
        }
    }
    const char* scene = std::getenv("KHY_CROWD_SCENE");
    m_scene = scene && std::string(scene) == "plane" ? Scene::Plane : Scene::Town;
    if (!m_bench.empty()) {
        m_scene = m_bench.front().scene;
        if (m_scene == Scene::Town) m_townPeople = static_cast<int>(m_bench.front().people);
    }
    // Row 33, the benchmark for friends' PCs (README "Benchmark"; main.cpp's --benchmark sets KHY_CROWD_BENCHMARK=<seconds>): the
    // town and its wild edge at noon, the fixed flight (View::Bench), measured once both stand (friendsBenchStep).
    if (const char* v = std::getenv("KHY_CROWD_BENCHMARK"); v && *v && m_bench.empty()) {
        m_friendsSeconds = std::clamp(static_cast<float>(khy::toDouble(v)), 10.0f, 600.0f);
        m_scene = Scene::Town;
        m_view = View::Bench;
        if (!std::getenv("KHY_LIFE_HOUR")) m_startHour = 12.0f;
    }
    app.setCameraDirector([this](khy::Camera& camera, float dt) {
        const bool directed = directCamera(camera, dt);
        m_shotEye = camera.position; // where this frame is seen from (updateLampShadows, next frame)
        m_shotLook = camera.target;
        m_shotFov = camera.fovDegrees;
        m_shotUp = camera.up;
        m_shotEyeSet = true;
        return directed;
    });
    setScene(m_scene);
    if (m_view == View::Free && m_orbit) m_orbit->setControls(khy::OrbitCameraModule::Controls::Editor); // KHY_CROWD_VIEW=free
    if (m_view == View::Free && m_orbit) placeFreeCamera();
    buildPanel();
    // The controls every demo shares (khy/DemoControls.h): LB/RB or Tab
    // switch town and plane, the d-pad or the number keys pick the camera.
    if (auto* c = app.getModule<khy::DemoControlsModule>()) {
        c->scenes({ "Town", "Plane (stress)" }, [this] { return static_cast<int>(m_scene); }, [this](int i) { setScene(static_cast<Scene>(i)); });
        c->items("Camera", { "Fly over", "Street level", "Plaza / in the crowd", freeViewName(), "Drone (plane)", "Follow someone (town)", "Into the shops (town)", "The suburb (town)", "Floor plans (town)", "Inside: door, lobby, lift (town)", "A suburb block from above (town)", "Benchmark flight (town)" },
                 [this] { return static_cast<int>(m_view); }, [this](int i) { setView(static_cast<View>(i)); });
        c->note("Walk or turn ({move} or the right stick), or press {camera.drone}, and the drone camera takes over.", [this] { return m_drone && !m_drone->flying(); }); // no drone camera in an exported game: no hint
        // Videos and screenshots: KHY_CROWD_PANEL=0 hides the controls bar too (KHY_CONTROLS_BAR still wins).
        if (const char* v = std::getenv("KHY_CROWD_PANEL"); v && khy::toInt(v) == 0 && !std::getenv("KHY_CONTROLS_BAR"))
            c->setBar(khy::DemoControlsModule::Bar::Hidden);
    }
}

// The scripts are read in ScriptModule::afterInit: the island is made here, still under the load screen
// (its erosion moves the bar), instead of in the first frame behind the menu (3 s still, task 217).
void CrowdDemoModule::afterInit(khy::Application& app) {
    app.reportLoading(0.9f, "Raising the island");
    applySky();
    applyIsland();
}

void CrowdDemoModule::shutdown() {
    m_limp.clear(); // its ragdolls and copies, while the physics and the models are still there
    if (m_app) m_app->setCameraDirector({});
    m_pool.reset();
}

void CrowdDemoModule::cullInterior() {
    if (m_interior.empty() || m_frameNo % 8 != 0) return; // a person walks 0.15 m in 8 frames: no pop
    // Task 156k: from where the frame is seen (the camera director's eye). app.camera() stays where it
    // was while a director moves the view (the interior walk), so the walk's own building could be past
    // 70 m from it: its lift walls, doors and car were left out, an open empty shaft (PC run 2026-11-15
    // 21:20; the 156j lesson's m_shotEye gotcha, here for the culling).
    const glm::vec3 eye = m_shotEyeSet ? m_shotEye : m_app->camera().position;
    const float far2 = m_interiorFar * m_interiorFar;
    int hidden = 0;
    for (InteriorPiece& p : m_interior) {
        const glm::vec2 d = p.at - glm::vec2(eye.x, eye.z);
        const bool near = m_interiorFar <= 0.0f || glm::dot(d, d) < far2;
        const bool show = near && !(m_wallsOff && p.wallsHide);
        if (!near) ++hidden;
        if (show == p.shown) continue;
        p.shown = show;
        m_models->setVisible(p.id, show);
    }
    if (hidden != m_interiorHidden && (m_interiorHidden == 0 || hidden == 0 || std::abs(hidden - m_interiorHidden) > 200))
        khy::log::get(name())->info("interiors: {} of {} pieces past {} m left out", hidden, m_interior.size(), m_interiorFar);
    m_interiorHidden = hidden;
}

void CrowdDemoModule::stepTown(float dt) {
    if (m_scene != Scene::Town || m_town.size() == 0) return;
    // A fixed 30 Hz tick, drawn between the last two (smooth at any frame rate).
    m_tickLeft += std::min(dt, 0.25f);
    int ticks = 0;
    // determinism: ok (measures the town's tick for the panel; nothing reads it)
    const auto start = std::chrono::steady_clock::now();
    while (m_tickLeft >= kTick && ticks < 4) {
        if (m_lifeOn && m_life.size() > 0) m_life.step(kTick, m_town);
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
    stepWild(dt);
    if (m_edgePlaced) m_wild.write(m_agents);
    m_crowd->setPeople(m_agents);
}

void CrowdDemoModule::measure(float /*dt*/) {
    const float frame = static_cast<float>(khy::Profiler::get().lastFrameMs());
    const float gpu = static_cast<float>(khy::Profiler::get().gpuFrameMs());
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

void CrowdDemoModule::frameStart(const khy::UpdateContext& /*ctx*/) {
    // The town going up: a few milliseconds of it a frame, behind the title menu or under the player (task 217).
    if (!m_build) {
        if (m_bar && m_bar->shown()) m_bar->hide();
        return;
    }
    // The share: what a 60 fps frame has left after the rest of the last one (TownStream.h);
    // KHY_TOWN_BUDGET_MS fixes it instead.
    TownBuild& b = *m_build;
    const auto now = std::chrono::steady_clock::now();
    const double frameMs = b.frames > 0 ? std::chrono::duration<double, std::milli>(now - b.lastFrame).count() : 0.0;
    const double share = m_townBudgetFixed ? m_townBudgetMs : townShareMs(frameMs, b.lastShareMs);
    if (frameMs > b.worstFrameMs) b.worstFrameAt = b.frames; // which frame of the build (0: the first after the load screen)
    b.worstFrameMs = std::max(b.worstFrameMs, frameMs);
    const auto stepStart = std::chrono::steady_clock::now();
    const int framesSoFar = b.frames;
    const int worstFrameAt = b.worstFrameAt;
    const double worstFrame = b.worstFrameMs, sharesBefore = b.sharesMs, worstShareBefore = b.worstShareMs;
    const int phaseBefore = static_cast<int>(b.phase);
    const bool more = townStep(share);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - stepStart).count();
    if (took > 33.0) {
        static const char* kPhases[] = { "plan", "setup", "pieces", "kit", "rest", "done" };
        khy::log::get(name())->info("town share {:.0f} ms over its {:.1f} ms budget (phase {} to {})", took, share, kPhases[phaseBefore],
                                    m_build ? kPhases[static_cast<int>(m_build->phase)] : "done");
    }
    if (m_build) {
        m_build->lastFrame = now;
        m_build->lastShareMs = took;
        m_build->sharesMs += took;
        m_build->worstShareMs = std::max(m_build->worstShareMs, took);
        ++m_build->frames;
    } else {
        khy::log::get(name())->info("town streamed over {} frames: shares {:.1f} ms in all ({:.1f} ms a frame, longest {:.1f} ms), longest frame {:.1f} ms (frame {} of the build)",
                                    framesSoFar + 1, sharesBefore + took, (sharesBefore + took) / (framesSoFar + 1), std::max(worstShareBefore, took), worstFrame, worstFrameAt);
    }
    if (m_bar) {
        if (more && m_build) m_bar->show(m_build->label(), m_build->fraction(m_layout));
        else m_bar->hide();
    }
}

void CrowdDemoModule::update(const khy::UpdateContext& ctx) {
    if (!m_fpsApplied) {
        // On in this demo (after the settings have been read: the player can turn it off there).
        m_fpsApplied = true;
        m_app->setFpsCounter(m_fpsMode);
    }
    // KHY_CROWD_VIEW=free: the drone camera from the first frame (task 217).
    if (m_frameNo == 0 && m_view == View::Free && m_drone && !m_drone->flying() && !std::getenv("KHY_CROWD_FREE_EYE")) {
        m_view = View::FlyOver;
        setView(View::Free);
    }
    if (m_frameNo++ == m_switchAt) setScene(m_scene == Scene::Town ? Scene::Plane : Scene::Town);
    // A player who walks or turns takes the camera: the flights and the
    // fixed views hand over to the free camera from where they are.
    if (m_view != View::Free && m_orbit)
        if (auto* in = m_app->getModule<khy::InputModule>()) {
            const khy::InputMap& m = in->map(0);
            if (glm::length(m.axis2("move")) > 0.3f || glm::length(m.axis2("look.rate")) > 0.3f) setView(View::Free);
        }
    applySky();
    applyClock();
    applyIsland();
    stepTown(ctx.dt);
    // Row 31b: a click picks someone; their card follows the sim twice a second.
    if (m_clickPending) pickAt(m_clickAt);
    if (!m_profileAtStart.empty() && m_scene == Scene::Town) {
        const bool animal = m_profileAtStart[0] == 'a';
        const int n = khy::toInt(m_profileAtStart.c_str() + (animal ? 1 : 0));
        if (!animal && m_lifeOn && m_life.size() > 0) {
            m_picked = { Picked::Kind::Person, static_cast<size_t>(std::clamp(n, 0, static_cast<int>(m_life.size()) - 1)), 0 };
            m_profileAtStart.clear();
            refreshCard();
        } else if (animal && m_edgePlaced && m_wild.size() > 0) {
            m_picked = { Picked::Kind::Animal, 0, m_wild.animals()[static_cast<size_t>(std::clamp(n, 0, static_cast<int>(m_wild.size()) - 1))].id };
            m_profileAtStart.clear();
            refreshCard();
        }
    }
    m_cardClock -= ctx.dt;
    if (m_picked.kind != Picked::Kind::None && m_cardClock <= 0.0f) {
        m_cardClock = 0.5f;
        refreshCard();
    }
    updateLifts(ctx.dt);
    lifeStats();
    updateSignals();
    updateLamps(ctx.dt);
    updateLampShadows();
    cullInterior();
    measure(ctx.dt);
    if (!m_bench.empty()) benchStep(ctx.dt);
    if (m_friendsSeconds > 0.0f) friendsBenchStep(ctx.dt);
}

// ---------------------------------------------------------------- the camera

// Task 156i: KHY_CROWD_FREE_EYE=<x,y,z> and KHY_CROWD_FREE_LOOK=<x,y,z> (metres, the town's frame) put
// the free camera there, looking at that point, for close-ups (a wall's joints, a lift's door). The
// eye may also be "lift" or "stair": 2.2 m in front of the first lift door or stair in the town, at eye
// height, looking at it.
void CrowdDemoModule::placeFreeCamera() {
    auto vec3 = [](const char* text, glm::vec3& out) {
        if (!text || !*text) return false;
        float xyz[3] = {};
        if (khy::parseFloats(text, xyz, 3) != 3) return false;
        out = { xyz[0], xyz[1], xyz[2] };
        return true;
    };
    glm::vec3 eye(0.0f), look(0.0f);
    const char* eyeText = std::getenv("KHY_CROWD_FREE_EYE");
    bool haveEye = vec3(eyeText, eye), haveLook = vec3(std::getenv("KHY_CROWD_FREE_LOOK"), look);
    if (eyeText && (std::string(eyeText) == "lift" || std::string(eyeText) == "stair")) {
        const KitRole want = std::string(eyeText) == "lift" ? KitRole::ElevatorDoor : KitRole::Stair;
        for (const KitPiece& p : m_layout.kit) {
            if (p.role != want) continue;
            const float a = glm::radians(p.yaw);
            const glm::vec3 along(std::cos(a), 0.0f, -std::sin(a));
            glm::vec3 out(std::sin(a), 0.0f, std::cos(a));
            // A wall piece's pivot is the start of its run; a stair's the cell's corner (its middle 1.25 m in).
            const glm::vec3 mid = want == KitRole::Stair ? p.pos + glm::vec3(0.5f * kKitModule, 0.0f, 0.5f * kKitModule) : p.pos + along * (0.5f * kKitModule);
            // A lift's door seen from its landing, away from its car (task 156j: PC batch 22's still looked from the shaft).
            if (want == KitRole::ElevatorDoor)
                for (const KitPiece& car : m_layout.kit)
                    if (car.unit == p.unit && car.role == KitRole::ElevatorCar) {
                        const float ca = glm::radians(car.yaw);
                        const glm::vec3 centre = car.pos + glm::vec3(std::cos(ca) + std::sin(ca), 0.0f, -std::sin(ca) + std::cos(ca)) * (0.5f * kKitModule);
                        if (glm::dot(mid - centre, out) < 0.0f) out = -out;
                        break;
                    }
            look = mid + glm::vec3(0.0f, 1.2f, 0.0f);
            // Task 156k: 3.4 m out, past the doors' reach (updateLifts kNear 3 m), so they stand shut: at
            // 2.2 m they had slid open and the still showed an open shaft (PC run 2026-11-15 21:20).
            eye = mid + out * 3.4f + glm::vec3(0.0f, 1.6f, 0.0f);
            const WalkPlan walls = walkPlan(m_layout.kit, p.storey, glm::vec2(mid.x, mid.z), 8.0f, true, false);
            const glm::vec2 kept = walkKeepClear(walls, glm::vec2(eye.x, eye.z), 0.3f);
            eye.x = kept.x;
            eye.z = kept.y;
            haveEye = haveLook = true;
            break;
        }
    }
    // Task 156k: KHY_CROWD_FREE_EYE=glass, up close to an office lobby's glass from the street (the PC's
    // milky glass): 1.3 m out from its door, looking in across the glass at a slant.
    if (eyeText && std::string(eyeText) == "glass") {
        for (const KitPiece& p : m_layout.kit) {
            if (p.role != KitRole::ShopGlassDoor || p.storey != 0 || p.kit != static_cast<uint8_t>(FacadeKit::Office)) continue;
            const float a = glm::radians(p.yaw);
            const glm::vec3 along(std::cos(a), 0.0f, -std::sin(a)), out(std::sin(a), 0.0f, std::cos(a));
            const glm::vec3 mid = p.pos + along * (0.5f * kKitModule);
            eye = mid + out * 1.3f + along * 1.2f + glm::vec3(0.0f, 1.6f, 0.0f);
            look = mid - out * 2.5f - along * 0.8f + glm::vec3(0.0f, 1.3f, 0.0f);
            haveEye = haveLook = true;
            khy::log::get(name())->info("free camera: up close to the glass of unit {}'s lobby", p.unit);
            break;
        }
    }
    // Task 156k: KHY_CROWD_FREE_EYE=flat, a furnished Town flat (TEST-156k.md's flat-furniture.png): in a
    // flat's living room (else its bedroom), standing a couple of metres in front of the couch (the bed)
    // with nothing between, so the room's furniture fills the frame.
    if (eyeText && std::string(eyeText) == "flat") {
        bool found = false;
        for (const char* want : { "SM_Prop_Couch_01", "Bed_Double", "Bed_Single" }) {
            for (const TownPiece& p : m_layout.pieces) {
                if (found) break;
                if (p.room < 0 || p.model.find(want) == std::string::npos || p.model.find("POLYGON_Office") != std::string::npos) continue;
                const KitRoom& room = m_layout.rooms[static_cast<size_t>(p.room)];
                if (room.storey < 1) continue;
                const WalkPlan walls = walkPlan(m_layout.kit, room.storey, glm::vec2(p.pos.x, p.pos.z), 8.0f, true, false);
                const float a = glm::radians(p.yaw);
                const glm::vec2 front(std::sin(a), std::cos(a)), at(p.pos.x, p.pos.z);
                for (float dist : { 2.8f, 2.4f, 2.0f })
                    for (float turn : { 0.0f, 25.0f, -25.0f, 45.0f, -45.0f }) {
                        if (found) break;
                        const float t = glm::radians(turn);
                        const glm::vec2 dir(front.x * std::cos(t) + front.y * std::sin(t), -front.x * std::sin(t) + front.y * std::cos(t));
                        const glm::vec2 e2 = at + dir * dist;
                        const glm::vec3 e3(e2.x, p.pos.y + 1.55f, e2.y);
                        if (!insideRoom(room, glm::vec3(e2.x, room.mid.y + 0.5f, e2.y), 0.35f) || !walkClear(walls, e2, at + dir * 0.8f, 0.25f)) continue;
                        // Not in a doorway or against a wall: half a metre clear all round.
                        if (glm::length(walkKeepClear(walls, e2, 0.5f) - e2) > 1e-3f) continue;
                        eye = e3;
                        look = p.pos + glm::vec3(0.0f, 0.55f, 0.0f);
                        haveEye = haveLook = found = true;
                        khy::log::get(name())->info("free camera: a furnished flat, {} in unit {} storey {}", p.model, room.unit, room.storey);
                    }
            }
            if (found) break;
        }
        if (!found) khy::log::get(name())->warn("free camera: no furnished flat with room to stand in found");
    }
    if (!haveEye) return;
    if (!haveLook) look = eye + glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 d = look - eye;
    const float dist = std::max(0.5f, glm::length(d));
    const glm::vec3 f = d / dist;
    m_orbit->setView(look, dist, std::asin(std::clamp(f.y, -1.0f, 1.0f)), std::atan2(f.x, f.z));
    khy::log::get(name())->info("free camera at ({:.1f}, {:.1f}, {:.1f}) looking at ({:.1f}, {:.1f}, {:.1f})", eye.x, eye.y, eye.z, look.x, look.y, look.z);
}

// Task 156i: KHY_CROWD_VIEW=inside, the interior walk (TEST-156i.md): from the street in at the first
// office building's glass door that has a lift, across its lobby to the lift, up the shaft to the top
// storey and out onto its landing, then a slow look round; again from the start. At eye height, a walk
// at 1.3 m/s and the lift at 1.5 m/s. No office with a lift (KHY_TOWN_RULES without them): the street.
bool CrowdDemoModule::insideCamera(khy::Camera& camera) {
    if (!m_insideTried) {
        m_insideTried = true;
        auto mid = [](const KitPiece& p) {
            const float a = glm::radians(p.yaw);
            return p.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (0.5f * kKitModule);
        };
        auto out = [](const KitPiece& p) {
            const float a = glm::radians(p.yaw);
            return glm::vec3(std::sin(a), 0.0f, std::cos(a));
        };
        const glm::vec3 eyeUp(0.0f, 1.6f, 0.0f);
        for (const KitPiece& lift : m_layout.kit) {
            if (lift.role != KitRole::ElevatorDoor || lift.storey != 0 || lift.kit != static_cast<uint8_t>(FacadeKit::Office)) continue;
            const KitPiece* door = nullptr;
            const KitPiece* top = &lift;
            for (const KitPiece& p : m_layout.kit) {
                if (p.unit != lift.unit) continue;
                if (p.role == KitRole::ShopGlassDoor && p.storey == 0) door = &p;
                if (p.role == KitRole::ElevatorDoor && p.storey > top->storey) top = &p;
            }
            if (!door || top->storey == 0) continue;
            const glm::vec3 e = mid(*door), eo = out(*door), l0 = mid(lift), lt = mid(*top);
            // The lift door's landing side, away from its car (task 156j: a plan's wall may face either way).
            glm::vec3 lo = out(lift);
            for (const KitPiece& car : m_layout.kit)
                if (car.unit == lift.unit && car.role == KitRole::ElevatorCar) {
                    const float a = glm::radians(car.yaw);
                    const glm::vec3 centre = car.pos + glm::vec3(std::cos(a) + std::sin(a), 0.0f, -std::sin(a) + std::cos(a)) * (0.5f * kKitModule);
                    if (glm::dot(l0 - centre, lo) < 0.0f) lo = -lo;
                    break;
                }
            const float storey = kKitStorey;
            // Task 156j: waits while the lift's doors open (in front of them, 1 s), shut behind the rider
            // (3.4 s: they stay open 2 s after one steps in, then take 0.8 s) and open at the top (1.6 s).
            m_insidePath = { { e + eo * 5.0f + eyeUp, e + eyeUp, 0.0f, 0.0f },
                             { e - eo * 1.2f + eyeUp, l0 + eyeUp, 1.3f, 0.0f } };
            // Task 156k: across the lobby by its doorways, a body's width off every wall (TownWalk.h): the
            // straight line went through a wall's edge (PC run 2026-11-15 21:20).
            const glm::vec3 landing = l0 + lo * 1.4f;
            const glm::vec2 inDoor(e.x - eo.x * 1.2f, e.z - eo.z * 1.2f);
            const WalkPlan lobby = walkPlan(m_layout.kit, 0, inDoor, glm::length(glm::vec2(landing.x, landing.z) - inDoor) + 4.0f);
            const std::vector<glm::vec2> route = walkRoute(lobby, inDoor, glm::vec2(landing.x, landing.z), kWalkRadius);
            for (size_t r = 0; r + 1 < route.size(); ++r) {
                const glm::vec3 at(route[r].x, e.y, route[r].y), next(route[r + 1].x, e.y, route[r + 1].y);
                m_insidePath.push_back({ at + eyeUp, next + eyeUp, 1.3f, 0.0f });
            }
            m_insideGuard[0] = walkPlan(m_layout.kit, 0, inDoor, 30.0f, true, false);
            m_insideGuard[1] = walkPlan(m_layout.kit, top->storey, glm::vec2(lt.x, lt.z), 30.0f, true, false);
            m_insideGuardStorey = top->storey;
            khy::log::get(name())->info("inside walk: lobby route {} legs ({} walls, {} doorways near), {}", route.size(), lobby.walls.size(), lobby.doors.size(),
                                        route.size() > 1 ? "round the walls" : "straight");
            // Row 156 proof (BUILD, f6489df32): 1.2 m in front of the shut car doors, the whole ride (0.4-0.7 of the film) was
            // one blank wall. The rider now stands in the car's back corner and looks across at the far front corner: the
            // doors, a side wall and the floor show, so the ride reads as a lift. KHY_CROWD_LIFT_EYE=door: the old framing.
            const char* liftEye = std::getenv("KHY_CROWD_LIFT_EYE");
            const bool atDoor = liftEye && std::string_view(liftEye) == "door";
            const glm::vec3 side(lo.z, 0.0f, -lo.x);
            // Fix 2 (BUILD f6cf67b52): the car (TownDresser::kitLiftCar) is 1.9 m inside, its back wall 2.16 m and its
            // sides 0.91 m from the door's middle: 2.0 m back and 0.75 m over left the eye a hand off two walls. Now 1.75 m
            // back and 0.45 m over, looking 30 degrees off the doors, tipped down 15 degrees (the floor and handrail show).
            const glm::vec3 inCar = atDoor ? -lo * 1.2f : -lo * 1.75f + side * 0.45f;
            const glm::vec3 across = atDoor ? lo * 3.0f : lo * 3.0f - side * 1.8f;
            m_insideCarStop = atDoor ? 0 : m_insidePath.size() + 1; // the stop in the car (after the landing's)
            m_insideRideStop = m_insidePath.size() + 1;
            m_insideLiftUnit = lift.unit;
            m_insidePath.insert(m_insidePath.end(), {
                             { landing + eyeUp, l0 + eyeUp, 1.3f, 1.0f },
                             { l0 + inCar + eyeUp, l0 + across + eyeUp, 1.0f, 3.4f }, // in the car, turned to its door
                             { lt + inCar + eyeUp, lt + across + eyeUp, 1.5f, 1.6f }, // up the shaft, in the car
                             { lt + lo * 1.6f + eyeUp, lt + lo * 6.0f + eyeUp, 1.0f, 0.0f } });
            khy::log::get(name())->info("inside walk: in the car {}", atDoor ? "at its doors (KHY_CROWD_LIFT_EYE=door)" : "in its back corner, looking across to the doors");
            khy::log::get(name())->info("inside walk: unit {} lift up {} storeys ({:.0f} m); its door at ({:.1f}, {:.1f}, {:.1f}), landing side ({:.2f}, {:.2f})", lift.unit,
                                        top->storey, storey * static_cast<float>(top->storey), l0.x, l0.y, l0.z, lo.x, lo.z);
            break;
        }
    }
    if (m_insidePath.size() < 2) return false;
    // Where along the path, then 12 s looking round at the top, then again.
    // at[i]: when it reaches stop i; it leaves again `hold` seconds later.
    std::vector<float> at{ 0.0f };
    for (size_t i = 1; i < m_insidePath.size(); ++i)
        at.push_back(at.back() + m_insidePath[i - 1].hold + glm::length(m_insidePath[i].eye - m_insidePath[i - 1].eye) / m_insidePath[i].speed);
    constexpr float kLookRound = 12.0f;
    const float t = std::fmod(m_viewTime, at.back() + kLookRound);
    if (t >= at.back()) {
        const InsideStop& end = m_insidePath.back();
        const glm::vec3 f = end.look - end.eye;
        const float a = (t - at.back()) / kLookRound * glm::two_pi<float>();
        camera.position = end.eye;
        camera.target = end.eye + glm::vec3(f.x * std::cos(a) + f.z * std::sin(a), f.y, -f.x * std::sin(a) + f.z * std::cos(a));
        return true;
    }
    size_t i = 1;
    while (i + 1 < at.size() && t > at[i]) ++i;
    const float leave = at[i - 1] + m_insidePath[i - 1].hold;
    const float k = glm::clamp((t - leave) / std::max(1e-3f, at[i] - leave), 0.0f, 1.0f);
    const InsideStop &a = m_insidePath[i - 1], &b = m_insidePath[i];
    camera.position = glm::mix(a.eye, b.eye, k);
    // Task 156k: the look turns from one stop's way to the next one's, level with the eye: mixing the
    // two look points tipped it up 12 m in the first third of the ride, to the ceilings going by (PC run
    // 2026-11-15 21:20, "through a floor slab").
    auto way = [](const InsideStop& s) {
        const glm::vec3 d(s.look.x - s.eye.x, 0.0f, s.look.z - s.eye.z);
        const float len = glm::length(d);
        return len > 1e-3f ? d / len : glm::vec3(0.0f, 0.0f, 1.0f);
    };
    glm::vec3 look = glm::mix(way(a), way(b), glm::smoothstep(0.0f, 0.35f, k));
    if (glm::length(look) < 1e-3f) look = way(b);
    // Fix 4 (BUILD 94e57b298: at 16 s the eye was at 4.63 m, the car's top at 4.47) pinned the eye to the car's floor.
    // Fix 5 (BUILD r21 45d549a92: no "car leaves" line, the eye at 1.65 m from 13 to 29 s): updateLifts sends the car
    // to where the eye is (want = the eye's height less 1.6 m), so an eye pinned to the car never asked it to go, and
    // the two waited on each other. The path leads again on the ride; only on the way out, while the car is not up yet,
    // the eye waits in the car (at the path's top height, which keeps calling the car up).
    if (m_insideRideStop > 0 && i == m_insideRideStop + 2) {
        const LiftCar* car = nullptr;
        for (const LiftCar& c : m_liftCars)
            if (c.piece.unit == m_insideLiftUnit) car = &c;
        if (car && car->y < car->top - 0.05f) {
            camera.position = a.eye;
            look = way(a);
        }
    }
    // The last guard: a body's width off the walls on the storeys walked (not in the shaft, where the
    // car's own walls are the guard).
    const int storey = static_cast<int>(std::lround((camera.position.y - m_insidePath.front().eye.y) / kKitStorey));
    const bool walking = std::fabs(a.eye.y - b.eye.y) < 0.01f;
    if (walking && (storey == 0 || storey == m_insideGuardStorey)) {
        const glm::vec2 kept = walkKeepClear(m_insideGuard[storey == 0 ? 0 : 1], glm::vec2(camera.position.x, camera.position.z), kWalkRadius * 0.8f);
        camera.position.x = kept.x;
        camera.position.z = kept.y;
    }
    // Row 156 fix 3 (round 3, BUILD c4c650beb: fix 2 changed nothing on screen): once a second from stepping in to
    // stepping out, where the eye is against the car it should be in: the car's instance (as placed and drawn), its
    // height in the shaft, whether it is shown, its box in the world and its first material. KHY_CROWD_LIFT_LOG=0: none.
    if (m_insideCarStop > 0 && i >= m_insideCarStop && i <= m_insideCarStop + 2 && m_models) {
        static const bool liftLog = [] { const char* v = std::getenv("KHY_CROWD_LIFT_LOG"); return !(v && v[0] == '0'); }();
        const int second = static_cast<int>(t);
        if (liftLog && second != m_insideLogSecond) {
            m_insideLogSecond = second;
            const LiftCar* car = nullptr;
            float best = 1e9f;
            for (const LiftCar& c : m_liftCars) {
                const float d = glm::length(glm::vec2(c.piece.pos.x + 1.25f, c.piece.pos.z + 1.25f) - glm::vec2(camera.position.x, camera.position.z));
                if (d < best) { best = d; car = &c; }
            }
            if (!car) {
                khy::log::get(name())->info("inside walk {:.0f} s: eye ({:.2f}, {:.2f}, {:.2f}), no lift car in the town", t, camera.position.x,
                                            camera.position.y, camera.position.z);
            } else {
                glm::vec3 lo(0.0f), hi(0.0f);
                const bool boxed = m_models->instanceBounds(car->id, lo, hi);
                const khy::ModelData* data = m_models->model(m_models->instanceModel(car->id));
                const khy::ModelMaterial* mat = data && !data->materials.empty() ? &data->materials[0] : nullptr;
                const bool in = boxed && glm::all(glm::greaterThanEqual(camera.position, lo)) && glm::all(glm::lessThanEqual(camera.position, hi));
                khy::log::get(name())->info("inside walk {:.0f} s (stop {} of the car's {}): eye ({:.2f}, {:.2f}, {:.2f}) look ({:.2f}, {:.2f}, {:.2f}); "
                                            "car unit {} instance {} {} at {:.2f} m of {:.2f}, box ({:.2f}, {:.2f}, {:.2f})..({:.2f}, {:.2f}, {:.2f}){}, eye {} it; "
                                            "{} meshes, material 0 colour ({:.2f}, {:.2f}, {:.2f}) metallic {:.2f}",
                                            t, i, m_insideCarStop, camera.position.x, camera.position.y, camera.position.z, look.x, look.y, look.z,
                                            car->piece.unit, car->id, m_models->instanceVisible(car->id) ? "shown" : "HIDDEN", car->y, car->top,
                                            lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, boxed ? "" : " (no box)", in ? "inside" : "OUTSIDE",
                                            data ? data->meshes.size() : 0, mat ? mat->baseColor.r : 0.0f, mat ? mat->baseColor.g : 0.0f,
                                            mat ? mat->baseColor.b : 0.0f, mat ? mat->metallic : 0.0f);
            }
        }
    }
    // In the car (and up the shaft) the look tips down a little; stepping in, it tips as the car comes near.
    if (m_insideCarStop > 0) {
        const size_t carStop = m_insideCarStop;
        const float tip = i == carStop ? glm::smoothstep(0.5f, 1.0f, k)               // stepping in
                        : i == carStop + 1 ? 1.0f                                       // the doors shut, the ride
                        : i == carStop + 2 ? 1.0f - glm::smoothstep(0.0f, 0.5f, k)    // the doors open at the top, out
                                     : 0.0f;
        look = glm::normalize(look) + glm::vec3(0.0f, -0.27f * tip, 0.0f); // about 15 degrees
    }
    camera.target = camera.position + glm::normalize(look) * 3.0f;
    return true;
}

const char* CrowdDemoModule::freeViewName() const {
    // An exported game carries no drone camera: Free is the orbit camera there, flown with the same keys.
    return m_drone ? "Free: drone camera (F4)" : "Free camera";
}

void CrowdDemoModule::setView(View view) {
    // Row 31: the walls the Follow camera took off come back when the camera goes elsewhere (before the floor plans
    // note how the walls were).
    if (view != View::Follow && m_autoWalls.active()) {
        m_autoWalls.reset();
        m_wallsOff = false;
        applyWalls();
    }
    if (view == View::Free && m_orbit) {
        // The free camera starts where the flight was.
        const khy::Camera& c = m_app->camera();
        const glm::vec3 d = c.target - c.position;
        const float dist = std::max(1.0f, glm::length(d));
        const glm::vec3 f = d / dist;
        m_orbit->setView(c.target, dist, std::asin(std::clamp(f.y, -1.0f, 1.0f)), std::atan2(f.x, f.z));
    }
    // Free flies like the editor's camera with the shared demo controls: WASD or the left stick to move,
    // Space / A up and C / B down, Shift faster, right-drag or the right stick to look, middle-drag to
    // slide, the wheel to zoom.
    if (m_orbit) m_orbit->setControls(view == View::Free ? khy::OrbitCameraModule::Controls::Editor : khy::OrbitCameraModule::Controls::Viewer);
    // Task 217: Free is the drone camera, from where the last shot was (a close-up from KHY_CROWD_FREE_EYE keeps the orbit).
    if (m_drone && !std::getenv("KHY_CROWD_FREE_EYE")) {
        m_droneGuard = true;
        if (view == View::Free && !m_drone->flying()) {
            m_drone->setFlying(true);
            if (m_shotEyeSet && m_drone->flying()) {
                khy::Camera c = m_app->camera();
                c.position = m_shotEye;
                c.target = m_shotLook;
                c.fovDegrees = m_shotFov;
                m_drone->drone().placeAt(c);
            }
        } else if (view != View::Free && m_drone->flying()) {
            m_drone->setFlying(false);
        }
        m_droneGuard = false;
    }
    // Floor plans (task 156c): the walls off, so each building's rooms show from above; back as they were
    // when the camera leaves it (task 156e: left off, the town showed shops with no roofs, stairs with no
    // floor over them).
    if (view == View::Plans && m_view != View::Plans) {
        m_wallsBeforePlans = m_wallsOff;
        m_wallsOff = true;
        applyWalls();
    } else if (view != View::Plans && m_view == View::Plans && m_wallsOff != m_wallsBeforePlans) {
        m_wallsOff = m_wallsBeforePlans;
        applyWalls();
    }
    m_view = view;
    m_viewChoice = static_cast<int>(view);
    m_viewTime = 0.0f;
}

// The middles of the buildings with a stair (task 156c): a house (it has a gable roof), then a stair core, in turn.
bool CrowdDemoModule::planSpotsReady() {
    if (!m_planSpots.empty()) return true;
    std::map<int, std::pair<glm::vec3, int>> floors;
    std::set<int> stair, house;
    for (const KitPiece& p : m_layout.kit) {
        if (p.role == KitRole::Stair) stair.insert(p.unit);
        if (p.role == KitRole::GableRoof) house.insert(p.unit);
        if (p.role != KitRole::Floor || p.storey != 0) continue;
        auto& f = floors[p.unit];
        const float a = glm::radians(p.yaw); // the tile's middle: its corner plus half a module along its x and z
        f.first += p.pos + glm::vec3(std::cos(a) + std::sin(a), 0.0f, -std::sin(a) + std::cos(a)) * (0.5f * kKitModule);
        ++f.second;
    }
    std::vector<glm::vec3> houses, cores;
    for (const auto& [unit, f] : floors)
        if (stair.count(unit)) (house.count(unit) ? houses : cores).push_back(f.first / static_cast<float>(f.second));
    for (size_t i = 0; i < std::max(houses.size(), cores.size()); ++i) {
        if (i < houses.size()) m_planSpots.push_back(houses[i]);
        if (i < cores.size()) m_planSpots.push_back(cores[i]);
    }
    return !m_planSpots.empty();
}


// The flights: over the town (round it, dipping between the rooftops and
// the sky), down a street at eye height, or high over the plane. Free: the
// orbit camera's (mouse, or a controller's sticks).
bool CrowdDemoModule::directCamera(khy::Camera& camera, float dt) {
    m_viewTime += dt;
    if (m_view == View::Free) return false;
    if (m_view == View::Drone && m_scene == Scene::Plane) return droneCamera(camera, dt);
    if (m_view == View::Follow && m_scene == Scene::Town) {
        autoWalls(dt);
        return followCamera(camera, dt);
    }
    if (m_view == View::Bench && m_scene == Scene::Town && benchCamera(camera)) return true;
    if (m_view == View::Shops && m_scene == Scene::Town && tourCamera(camera)) return true;
    if (m_view == View::Inside && m_scene == Scene::Town && insideCamera(camera)) return true;
    const float t = m_viewTime;
    if (m_scene == Scene::Town) {
        if (m_view == View::Plaza) {
            // Round the plaza, just over the heads: the busker, the hot dog queue, the tables.
            const float a = t * 0.06f;
            camera.position = m_layout.plaza + glm::vec3(std::sin(a) * 17.0f, 7.0f, std::cos(a) * 17.0f);
            camera.target = m_layout.plaza + glm::vec3(0.0f, 0.5f, 0.0f);
        } else if (m_view == View::Block && m_layout.suburbBlockSide > 0.0f) {
            // One suburb block framed whole from the south, high enough to see the rows, the yards and the bike paths on its sides
            // (KHY_CROWD_VIEW=block; the same picture with KHY_TOWN_REGION=dutch and without it, to compare the two).
            const glm::vec3 c = m_layout.suburbBlock;
            const float side = m_layout.suburbBlockSide;
            camera.position = c + glm::vec3(0.0f, side * 0.95f, -side * 0.85f);
            camera.target = c + glm::vec3(0.0f, 0.0f, side * 0.05f);
        } else if (m_view == View::Plans && planSpotsReady()) {
            // From above, five seconds a building: a house, then the flats over a shop, in turn.
            if (!m_wallsOff && m_viewTime < 0.5f) { // KHY_CROWD_VIEW=plans starts here, not through setView
                m_wallsBeforePlans = false;
                m_wallsOff = true;
                applyWalls();
            }
            const glm::vec3 p = m_planSpots[static_cast<size_t>(t / 5.0f) % m_planSpots.size()];
            camera.position = p + glm::vec3(0.0f, 15.0f, 6.5f);
            camera.target = p;
            return true;
        } else if ((m_view == View::Street && m_layout.streetPath.size() >= 2) || (m_view == View::Suburb && m_layout.suburbPath.size() >= 2)) {
            // Along the path at walking pace, looking ahead (KHY_CROWD_VIEW=suburb: the suburb's streets, task 156b).
            const std::vector<glm::vec3>& p = m_view == View::Suburb ? m_layout.suburbPath : m_layout.streetPath;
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

// Row 33: the benchmark's flight, a minute that repeats, fixed by the town's layout and the wild edge (seed 7), so every PC
// draws the same frames: 15 s round the town over the rooftops, 15 s down a street at eye height, 15 s round the lake, 15 s
// from the farm back over the town. The cuts between the parts are the same on every PC too.
bool CrowdDemoModule::benchCamera(khy::Camera& camera) {
    const float u = std::fmod(m_viewTime, 60.0f);
    const float half = m_layout.extent * 0.5f;
    const glm::vec3 plaza = m_layout.plaza + glm::vec3(0.0f, 2.0f, 0.0f);
    // Where the lake and the farm are; without the wild edge, a point beyond each side of the town.
    const bool edge = m_edgePlaced && !m_edge.meadows.empty();
    const glm::vec3 lake = edge ? glm::vec3(m_edge.lake.x, 0.0f, m_edge.lake.y) : glm::vec3(half + 120.0f, 0.0f, 0.0f);
    const float lakeRing = (edge ? m_edge.lakeRadius : 42.0f) + 40.0f;
    const glm::vec3 farm = edge ? glm::vec3(m_edge.farm.x, 0.0f, m_edge.farm.y) : glm::vec3(-half - 120.0f, 0.0f, 0.0f);
    auto above = [this](glm::vec3 p, float height) {
        p.y = groundAt(p.x, p.z) + height;
        return p;
    };
    if (u < 15.0f) {
        // Half way round the town over the rooftops, looking at the plaza.
        const float a = u / 15.0f * glm::pi<float>();
        camera.position = above(glm::vec3(std::sin(a), 0.0f, std::cos(a)) * (m_layout.extent * 0.48f), 32.0f);
        camera.target = plaza;
    } else if (u < 30.0f && m_layout.streetPath.size() >= 2) {
        // Down the shopping street at eye height, 3 m/s, from its start.
        const std::vector<glm::vec3>& p = m_layout.streetPath;
        float s = (u - 15.0f) * 3.0f;
        size_t i = 0;
        while (i + 2 < p.size() && s > glm::length(p[i + 1] - p[i])) {
            s -= glm::length(p[i + 1] - p[i]);
            ++i;
        }
        const float len = std::max(0.01f, glm::length(p[i + 1] - p[i]));
        const glm::vec3 dir = (p[i + 1] - p[i]) / len;
        camera.position = p[i] + dir * std::min(s, len);
        camera.target = camera.position + dir * 10.0f + glm::vec3(0.0f, -0.4f, 0.0f);
    } else if (u < 45.0f) {
        // Out over the meadows: half way round the lake, low over the water.
        const float k = std::max(0.0f, u - 30.0f) / 15.0f;
        const glm::vec3 out = glm::length(glm::vec2(lake.x, lake.z)) > 1.0f ? glm::normalize(glm::vec3(lake.x, 0.0f, lake.z)) : glm::vec3(1.0f, 0.0f, 0.0f);
        const float a = std::atan2(-out.x, -out.z) + (k - 0.5f) * glm::pi<float>(); // starts on the town's side of the lake
        camera.position = above(lake + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * lakeRing, 22.0f);
        camera.target = above(lake, 0.0f);
    } else {
        // From over the farm back to high over the town, turning from the farm to the plaza.
        const float k = (u - 45.0f) / 15.0f;
        const float e = k * k * (3.0f - 2.0f * k);
        const glm::vec3 from = above(farm + glm::vec3(0.0f, 0.0f, 25.0f), 30.0f);
        const glm::vec3 to(0.0f, 60.0f, -m_layout.extent * 0.55f);
        camera.position = glm::mix(from, to, e);
        camera.target = glm::mix(above(farm, 0.0f), plaza, e);
    }
    return true;
}

// Row 33: once the town has gone up and its wild edge stands (or 30 s after the town, without it), one measured run of
// m_friendsSeconds after a 3 s warm-up, the flight from its start; the report goes in benchmark/ (BenchRecorder's own) and the
// log says frame ms avg, p95 and the 1% low against the 16.7 ms budget (BenchRecorder::budgetLine); then the demo quits.
void CrowdDemoModule::friendsBenchStep(float dt) {
    if (m_friendsStarted || !m_app || m_build || m_scene != Scene::Town) return;
    m_friendsWait += std::min(dt, 0.1f);
    if (m_wildOn && !m_edgePlaced && m_friendsWait < 30.0f) return;
    if (m_friendsWait < 2.0f) return; // a breath for the last pieces' first uploads
    khy::BenchOptions o;
    o.seconds = double(m_friendsSeconds);
    o.warmup = 3.0;
    o.name = "crowd_benchmark_" + khy::timestampForFileName();
    m_viewTime = 0.0f; // the flight from its start, with the warm-up
    m_friendsStarted = true;
    if (!m_app->startMeasure(o, /*quitWhenDone=*/true, [](const std::string& path, const std::string& summary) {
            khy::log::get("CrowdDemo")->info("crowd benchmark done: {}; report {}", summary, path.empty() ? std::string("not written") : path);
        })) {
        khy::log::get(name())->warn("crowd benchmark: another measurement is running (KHY_BENCHMARK?); the flight goes on unmeasured");
        return;
    }
    khy::log::get(name())->info("crowd benchmark: the town ({} people) and its wild edge ({}) stand; {:.0f} s measured after a 3 s warm-up, flight from its start",
                                m_townPeople, m_edgePlaced ? "placed" : "not there", static_cast<double>(m_friendsSeconds));
}

// ---------------------------------------------------------------- what it costs

std::string CrowdDemoModule::frameLine() const {
    const float avg = mean(m_frameMs), p95 = percentile(m_frameMs, 0.95f);
    std::vector<float> gpu;
    for (float g : m_gpuMs)
        if (g >= 0.0f) gpu.push_back(g);
    std::string s = khy::formatf("%.1f ms a frame (%.0f%% of 16.7), slowest 5%% %.1f ms", static_cast<double>(avg), 100.0 * static_cast<double>(avg) / static_cast<double>(kBudgetMs), static_cast<double>(p95));
    if (!gpu.empty()) s += khy::formatf(", GPU %.1f ms", static_cast<double>(mean(gpu)));
    if (m_scene == Scene::Town) s += khy::formatf(", town tick %.2f ms", static_cast<double>(m_tickMs));
    if (m_scene == Scene::Town && m_edgePlaced) s += khy::formatf(", wildlife %.2f ms", static_cast<double>(m_wildMs));
    return s;
}

std::string CrowdDemoModule::peopleLine() const {
    const khy::BigCrowdModule::Stats& st = m_crowd->stats();
    return thousands(st.people) + " people; in view: " + thousands(st.drawn[0]) + " full, " + thousands(st.drawn[1]) + " mid, " +
           thousands(st.drawn[2]) + " low, " + thousands(st.drawn[3]) + " cards; " + khy::formatf("%.2f M triangles, %u draw calls", static_cast<double>(st.triangles) / 1e6, st.drawCalls);
}

void CrowdDemoModule::benchStep(float dt) {
    if (m_benchDone || m_benchAt >= m_bench.size()) return;
    constexpr float kWarm = 3.0f;
    const float measureFor = m_benchSeconds;
    // The warm-up starts once the new scene is made: the frame that made it (the island, or the town or
    // plane itself) can last seconds, and its time step alone would have used the warm-up up.
    if (m_benchSettle) {
        m_benchSettle = false;
        m_benchClock = 0.0f;
        return;
    }
    m_benchClock += std::min(dt, 0.1f);
    if (m_benchClock > kWarm) {
        m_benchFrames.push_back(static_cast<float>(khy::Profiler::get().lastFrameMs()));
        const float g = static_cast<float>(khy::Profiler::get().gpuFrameMs());
        if (g >= 0.0f) m_benchGpu.push_back(g);
    }
    if (m_benchClock < kWarm + measureFor) return;
    const BenchRun& r = m_bench[m_benchAt];
    const khy::BigCrowdModule::Stats& st = m_crowd->stats();
    const float avg = mean(m_benchFrames), p95 = percentile(m_benchFrames, 0.95f);
    const float mx = m_benchFrames.empty() ? 0.0f : *std::max_element(m_benchFrames.begin(), m_benchFrames.end());
    char row[768];
    // p99: the 1% low (1000 / p99_ms frames a second); lights on and shadowed lamps say what the night drew.
    const float p99 = percentile(m_benchFrames, 0.99f);
    // Task 148d: under vsync the CPU's intervals swing early/late while the screen still gets a picture every
    // refresh (khy/FramePacing.h); missed_refreshes and shown_p95_ms say what the player saw. With vsync off
    // the refresh rate is not a limit and both follow the intervals.
    float refreshHz = 0.0f;
    if (m_app && (m_app->glTier() || m_app->renderer().vsync())) { // a browser paces its frames to the screen
        const int display = m_app->window().displayIndex();
        const std::vector<khy::Window::DisplayInfo> displays = m_app->window().displays();
        if (display >= 0 && static_cast<size_t>(display) < displays.size()) refreshHz = displays[static_cast<size_t>(display)].refreshRate;
    }
    const khy::FramePacing pacing = khy::framePacing(m_benchFrames, refreshHz);
    const khy::ModelModule::LodReport lod = m_models ? m_models->lodReport() : khy::ModelModule::LodReport{};
    std::snprintf(row, sizeof(row), "%s,%u,%d,%d,%zu,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%u,%.2f,%u,%.2f,%.2f,%d,%zu,%d,%.2f,%zu,%.3f,%.3f,%zu,%zu,%zu,%.2f\n", r.scene == Scene::Town ? "town" : "plane", r.people,
                  r.collide ? 1 : 0, r.scenario, m_benchFrames.size(), static_cast<double>(avg), static_cast<double>(p95), static_cast<double>(mx), static_cast<double>(avg / kBudgetMs), static_cast<double>(mean(m_benchGpu)), st.drawn[0], st.drawn[1], st.drawn[2],
                  st.drawn[3], static_cast<double>(st.triangles) / 1e6, st.drawCalls, r.scene == Scene::Town ? static_cast<double>(m_tickMs) : static_cast<double>(0.0f), static_cast<double>(p99), m_lampsLit, m_shadowSlots.size(), pacing.missed,
                  static_cast<double>(pacing.shownP95Ms), lod.copies, static_cast<double>(lod.fullTriangles) / 1e6,
                  static_cast<double>(lod.coarsestTriangles) / 1e6, lod.modelsWithLevels, lod.modelsKeptFull, lod.modelsSmall, static_cast<double>(lod.biasNow));
    // Task 194b round 2: the town's own models (the people's columns above are BigCrowdModule's).
    khy::log::get(name())->info("bench models: {} copies ({} with levels), {:.2f} M triangles at full detail, {:.2f} M at their coarsest level; {} models with levels, {} kept whole, {} too small for levels; detail distance now {:.2f}",
                                lod.copies, lod.copiesWithLevels, static_cast<double>(lod.fullTriangles) / 1e6, static_cast<double>(lod.coarsestTriangles) / 1e6, lod.modelsWithLevels,
                                lod.modelsKeptFull, lod.modelsSmall, static_cast<double>(lod.biasNow));
    if (std::FILE* f = std::fopen(m_benchFile.c_str(), "a")) { // R7 allowed: the file KHY_CROWD_BENCH names
        std::fputs(row, f);
        std::fclose(f);
    }
    khy::log::get(name())->info("bench {}", std::string(row, std::strlen(row) - 1));
    m_benchFrames.clear();
    m_benchGpu.clear();
    m_benchClock = 0.0f;
    if (++m_benchAt >= m_bench.size()) {
        m_benchDone = true;
        khy::log::get(name())->info("bench done: {}", m_benchFile);
        m_app->window().requestClose();
        return;
    }
    m_benchSettle = true;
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

// ---------------------------------------------------------------- the living town

void CrowdDemoModule::startLife() {
    m_life.settings().timeScale = kLifeSpeeds[static_cast<size_t>(std::clamp(m_speedChoice, 0, static_cast<int>(kLifeSpeeds.size()) - 1))];
    m_life.populate(m_town, 1234, 0, m_startHour);
    m_follow = -1;
    m_followEyeSet = false;
    m_lastStatsHour = -1;
    std::array<int, static_cast<size_t>(khy::LifeJob::Count)> jobs{};
    int outOfTown = 0;
    for (const khy::LifeResident& r : m_life.residents()) {
        ++jobs[static_cast<size_t>(r.job)];
        outOfTown += r.home >= 0 && m_life.places()[static_cast<size_t>(r.home)].kind == khy::LifePlaceKind::BusStop;
    }
    khy::log::get(name())->info("life: {} people, {} places, {} office workers, {} in shops and cafes, {} clerks, {} retired, {} work out of town, "
                                "{} live out of town; {}",
                                m_life.size(), m_life.places().size(), jobs[static_cast<size_t>(khy::LifeJob::OfficeWorker)],
                                jobs[static_cast<size_t>(khy::LifeJob::ShopAssistant)] + jobs[static_cast<size_t>(khy::LifeJob::Baker)] +
                                    jobs[static_cast<size_t>(khy::LifeJob::CafeStaff)] + jobs[static_cast<size_t>(khy::LifeJob::Shopkeeper)],
                                jobs[static_cast<size_t>(khy::LifeJob::Clerk)], jobs[static_cast<size_t>(khy::LifeJob::Retired)],
                                jobs[static_cast<size_t>(khy::LifeJob::OutOfTown)], outOfTown, m_life.clockText());
}

void CrowdDemoModule::applyClock() {
    if (!m_scripts || !m_scripts->hasVm() || m_scripts->vm().hookCount("CrowdClock") == 0) return;
    const bool want = m_scene == Scene::Town && m_lifeOn && m_skyClock && m_life.size() > 0;
    if (want != m_clockOn && !m_skyPending) {
        m_scripts->vm().callHook("CrowdClock", want, static_cast<double>(m_life.hour()));
        m_clockOn = want;
        if (!want) m_skyPending = true; // back to the Light row's choice
    }
    if (m_clockOn) {
        if (khy::ScriptClock* clock = m_scripts->clock()) clock->clock().hour = m_life.hour();
    }
    applyNight();
}

// The panel's moon rows into the day/night clock (read every frame by its lookAt).
void CrowdDemoModule::applyNight() {
    if (!m_scripts) return;
    khy::ScriptClock* clock = m_scripts->clock();
    if (!clock) return;
    khy::DayNight& d = clock->clock();
    d.moonPhase = kMoonPhases[static_cast<size_t>(std::clamp(m_moonChoice, 0, static_cast<int>(kMoonPhases.size()) - 1))];
    d.moonLight = m_moonLight;
    d.moonSky = m_moonSky;
}

void CrowdDemoModule::followNext() {
    const size_t n = std::min(m_life.size(), m_town.size());
    if (n == 0) {
        m_follow = -1;
        return;
    }
    // The next one out on the street, on the way somewhere if there is one (that's where the story is).
    const size_t start = m_follow < 0 ? 0 : static_cast<size_t>(m_follow) + 1;
    // KHY_CROWD_FOLLOW=inside (row 31 film): first someone walking to a furnished place (a shop, a home with its
    // furniture), so the walls come off by themselves when they get there.
    if (m_followInside) {
        const std::vector<khy::LifePlace>& places = m_life.places();
        for (size_t k = 0; k < n; ++k) {
            const size_t i = (start + k) % n;
            const khy::LifeResident& r = m_life.residents()[i];
            if (m_town.hidden(i) || r.where != khy::LifeResident::Where::Walking || r.heading < 0 || static_cast<size_t>(r.heading) >= places.size())
                continue;
            const khy::LifePlace& to = places[static_cast<size_t>(r.heading)];
            if (!to.interior) continue;
            m_follow = static_cast<int>(i);
            m_followEyeSet = false;
            m_followInsideFound = true;
            khy::log::get(name())->info("follow: resident {} walks into a furnished place ({}, {})", i, to.name, khy::lifePlaceKindName(to.kind));
            return;
        }
    }
    int fallback = -1;
    for (size_t k = 0; k < n; ++k) {
        const size_t i = (start + k) % n;
        if (m_town.hidden(i)) continue;
        if (m_life.residents()[i].where == khy::LifeResident::Where::Walking) {
            m_follow = static_cast<int>(i);
            m_followEyeSet = false;
            return;
        }
        if (fallback < 0) fallback = static_cast<int>(i);
    }
    m_follow = fallback >= 0 ? fallback : static_cast<int>(start % n);
    m_followEyeSet = false;
}

bool CrowdDemoModule::followCamera(khy::Camera& camera, float dt) {
    if (m_followAnimal >= 0) {
        // An animal: low behind it, closer for a small one.
        const std::vector<Wildlife::Animal>& all = m_wild.animals();
        const Wildlife::Animal* a = nullptr;
        for (const Wildlife::Animal& x : all)
            if (x.id == static_cast<uint32_t>(m_followAnimal)) a = &x;
        if (!a) {
            followNextAnimal(); // gone (eaten and cleared away): the next one
            return true;
        }
        const khy::ai::Agent* ag = m_wild.ai().agent(a->id);
        const float h = m_wildManifest.species[static_cast<size_t>(a->kind)].height;
        const glm::vec3 focus = a->drawn;
        const float yaw = ag ? glm::radians(ag->yaw) : 0.0f;
        glm::vec3 eye = focus - glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * (2.5f + 2.5f * h) + glm::vec3(0.0f, 0.8f + 1.3f * h, 0.0f);
        eye.y = std::max(eye.y, groundAt(eye.x, eye.z) + 0.6f); // never under a hill
        if (!m_followEyeSet) {
            m_followEye = eye;
            m_followEyeSet = true;
        }
        m_followEye = glm::mix(m_followEye, eye, 1.0f - std::exp(-dt * 2.0f));
        camera.position = m_followEye;
        camera.target = focus + glm::vec3(0.0f, 0.6f * h, 0.0f);
        return true;
    }
    if (!m_lifeOn || m_life.size() == 0) return false;
    if (m_follow < 0 || static_cast<size_t>(m_follow) >= m_life.size()) followNext();
    // KHY_CROWD_FOLLOW=inside: nobody was on the way into a furnished place when the camera started (row 31 at 12:00
    // followed someone on the plaza all the run): it looks again every 2 s, keeping the one it follows until someone is.
    if (m_followInside && !m_followInsideFound) {
        m_followRetry -= dt;
        if (m_followRetry <= 0.0f) {
            m_followRetry = 2.0f;
            const int keep = m_follow;
            const bool eyeSet = m_followEyeSet;
            followNext();
            if (!m_followInsideFound) {
                m_follow = keep;
                m_followEyeSet = eyeSet;
            }
        }
    }
    if (m_follow < 0 || static_cast<size_t>(m_follow) >= m_agents.size()) return false;
    const size_t i = static_cast<size_t>(m_follow);
    glm::vec3 focus = glm::vec3(m_agents[i].posYaw);
    glm::vec3 eye;
    if (m_town.hidden(i)) {
        // Indoors: the camera waits outside the door.
        const khy::LifeResident& r = m_life.residents()[i];
        const int place = r.at >= 0 ? r.at : r.heading;
        if (place >= 0) focus = m_town.map().nodes[m_life.places()[static_cast<size_t>(place)].node].pos;
        glm::vec3 away = m_followEyeSet ? m_followEye - focus : glm::vec3(0.0f, 0.0f, 1.0f);
        away.y = 0.0f;
        if (glm::length(away) < 0.1f) away = glm::vec3(0.0f, 0.0f, 1.0f);
        eye = focus + glm::normalize(away) * 9.0f + glm::vec3(0.0f, 5.0f, 0.0f);
    } else {
        const float yaw = m_agents[i].posYaw.w;
        eye = focus - glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * 5.5f + glm::vec3(0.0f, 3.2f, 0.0f);
    }
    eye = clearEye(focus, eye); // no lamp post or tree between the camera and them
    if (!m_followEyeSet) {
        m_followEye = eye;
        m_followEyeSet = true;
    }
    m_followEye = glm::mix(m_followEye, eye, 1.0f - std::exp(-dt * 2.0f));
    camera.position = m_followEye;
    camera.target = focus + glm::vec3(0.0f, 1.3f, 0.0f);
    return true;
}

// Row 31: is the one followed inside a furnished place (in sight at a bed, a seat or behind the counter, not hidden at
// the door)? Then the walls go off (khy::AutoSeeInside: after a moment, and back a moment after they are out).
void CrowdDemoModule::autoWalls(float dt) {
    bool inside = false;
    const bool following = m_followAnimal < 0 && m_lifeOn && m_follow >= 0 && static_cast<size_t>(m_follow) < m_life.size() &&
                           static_cast<size_t>(m_follow) < m_agents.size();
    if (following) {
        const size_t i = static_cast<size_t>(m_follow);
        const khy::LifeResident& r = m_life.residents()[i];
        const std::vector<khy::LifePlace>& places = m_life.places();
        inside = r.at >= 0 && static_cast<size_t>(r.at) < places.size() && places[static_cast<size_t>(r.at)].interior && !m_town.hidden(i);
    }
    const khy::AutoSeeInside::Change c = m_autoWalls.update(following, inside, m_wallsOff, dt);
    if (c.changed) {
        m_wallsOff = c.on;
        applyWalls();
        khy::log::get(name())->info("follow: walls {} by themselves (the one followed is {})", c.on ? "off" : "back", inside ? "inside" : "out");
    }
}

std::string CrowdDemoModule::lifeLine(size_t k) const {
    if (!m_lifeOn || m_follow < 0 || static_cast<size_t>(m_follow) >= m_life.size() || m_view != View::Follow) return {};
    const std::vector<std::string> card = m_life.describe(static_cast<size_t>(m_follow));
    if (k < card.size()) return card[k];
    if (k == card.size()) return "Today:";
    const std::vector<std::string> plan = m_life.planText(static_cast<size_t>(m_follow));
    const size_t p = k - card.size() - 1;
    return p < plan.size() ? plan[p] : std::string();
}

void CrowdDemoModule::lifeStats() {
    if (m_lifeStatsFile.empty() || !m_lifeOn || m_life.size() == 0 || m_scene != Scene::Town) return;
    const long hour = static_cast<long>(std::floor(m_life.minutes() / 60.0));
    if (hour == m_lastStatsHour) return;
    m_lastStatsHour = hour;
    const khy::LifeCensus c = m_life.census();
    auto d = [&](khy::LifeActivity a) { return c.doing[static_cast<size_t>(a)]; };
    if (std::FILE* f = std::fopen(m_lifeStatsFile.c_str(), "a")) { // R7 allowed: the file KHY_LIFE_STATS names
        std::fprintf(f, "%ld,%ld,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", hour / 24, hour % 24, d(khy::LifeActivity::Sleep), d(khy::LifeActivity::AtHome),
                     d(khy::LifeActivity::Work), d(khy::LifeActivity::Lunch), d(khy::LifeActivity::Shopping), d(khy::LifeActivity::Leisure), c.walking,
                     c.inside, c.outside);
        std::fclose(f);
    }
}

namespace {
// The demo's saves: a SQLite file in the player's folder (docs/SAVING.md).
std::string townSaveFile() {
    const std::string folder = khy::userDataFolder("crowd_demo");
    return folder.empty() ? "crowd_demo_town.sqlite" : folder + "town.sqlite";
}
} // namespace

void CrowdDemoModule::saveTown() {
    if (!m_lifeOn || m_life.size() == 0) return;
    std::string error;
    khy::storage::SqliteStore store;
    if (!store.open(townSaveFile(), &error)) {
        m_lifeMessage = "Not saved: " + error;
        return;
    }
    khy::SaveSlots slots(store, "crowd_demo");
    m_lifeMessage = slots.write("town", m_life.save(), m_life.clockText(), 0.0, &error) ? "Saved at " + m_life.clockText() : "Not saved: " + error;
    khy::log::get(name())->info("life: {}", m_lifeMessage);
}

void CrowdDemoModule::loadTown() {
    if (!m_lifeOn || m_life.size() == 0) return;
    std::string error;
    khy::storage::SqliteStore store;
    if (!store.open(townSaveFile(), &error)) {
        m_lifeMessage = "Nothing loaded: " + error;
        return;
    }
    khy::SaveSlots slots(store, "crowd_demo");
    const std::optional<khy::SaveFile> file = slots.read("town", &error);
    if (!file) m_lifeMessage = "Nothing saved yet";
    else if (!m_life.load(file->data, m_town, &error)) m_lifeMessage = "Not loaded: " + error;
    else m_lifeMessage = "Loaded: " + m_life.clockText();
    m_followEyeSet = false;
    khy::log::get(name())->info("life: {}", m_lifeMessage);
}

// ---------------------------------------------------------------- the wild edge

void CrowdDemoModule::startEdge() {
    m_edge = WildEdge{};
    m_edgePlaced = false;
    if (!m_wildOn || m_wildManifest.species.empty()) return;
    m_edge = makeWildEdge(m_wildManifest, m_layout.extent * 0.5f, 7);
}

void CrowdDemoModule::addTrails() {
    m_cottageDoors.clear();
    m_cottageRooms.clear();
    m_trailPoints.clear();
    m_paddockSpot = -1;
    if (m_edge.meadows.empty() || m_layout.map.nodes.empty()) return;
    khy::CrowdWalkMap& map = m_layout.map;
    const size_t townNodes = map.nodes.size();
    // From the pavement nearest the town's edge towards `to`, a node every 6 m.
    auto trail = [&](glm::vec2 to) {
        const float half = m_layout.extent * 0.5f;
        const glm::vec2 dir = glm::normalize(to);
        const glm::vec2 edge = dir * (half / std::max(std::fabs(dir.x), std::fabs(dir.y))); // where it leaves the town's square
        uint32_t from = 0;
        float best = 1e30f;
        for (size_t i = 0; i < townNodes; ++i) {
            const float d = glm::length(glm::vec2(map.nodes[i].pos.x, map.nodes[i].pos.z) - edge);
            if (d < best) {
                best = d;
                from = static_cast<uint32_t>(i);
            }
        }
        const glm::vec2 start(map.nodes[from].pos.x, map.nodes[from].pos.z);
        const int steps = std::max(1, static_cast<int>(glm::length(to - start) / 6.0f));
        uint32_t last = from;
        for (int k = 1; k <= steps; ++k) {
            const glm::vec2 p = glm::mix(start, to, static_cast<float>(k) / static_cast<float>(steps));
            const uint32_t n = map.addNode(glm::vec3(p.x, 0.0f, p.y), 1.6f); // its height follows the ground (CrowdTown::setGround)
            m_trailPoints.push_back(p);
            map.link(last, n);
            last = n;
        }
        return last;
    };
    for (const WildEdge::Cottage& c : m_edge.cottages) {
        const glm::vec2 out = glm::normalize(c.pos);
        m_cottageDoors.push_back(trail(c.pos - out * 8.0f)); // the door faces the town
        // Its beds, couch and chairs (their heights once the cottage stands on the island: placeEdge).
        CottageRoom room;
        room.room = cottageInterior();
        room.firstSpot = static_cast<int>(m_layout.spots.size());
        for (const RoomSpot& r : room.room.spots) m_layout.spots.push_back(roomCrowdSpot(r, glm::vec3(c.pos.x, 0.0f, c.pos.y), c.yaw));
        m_cottageRooms.push_back(std::move(room));
    }
    const glm::vec2 out = glm::normalize(m_edge.farm);
    m_farmYard = trail(m_edge.farm + out * 6.0f);
    // The paddock: where the farmers work, among the animals.
    const glm::vec2 gate = m_edge.paddock - out * 14.0f;
    const uint32_t g = map.addNode(glm::vec3(gate.x, 0.0f, gate.y), 1.6f);
    m_trailPoints.push_back(gate);
    map.link(m_farmYard, g);
    khy::CrowdSpot work;
    work.pos = glm::vec3(m_edge.paddock.x, 0.0f, m_edge.paddock.y);
    work.action = khy::CrowdAction::Idle;
    work.spread = 9.0f;
    work.capacity = 4;
    work.staffOnly = true;
    work.faceCentre = true;
    m_paddockSpot = static_cast<int>(m_layout.spots.size());
    m_layout.spots.push_back(work);
}

void CrowdDemoModule::addEdgeLife(TownLife& life) {
    if (m_cottageDoors.empty()) return;
    for (size_t i = 0; i < m_cottageDoors.size(); ++i) {
        khy::LifePlace home;
        home.name = std::string("Cottage ") + static_cast<char>('A' + static_cast<int>(i));
        home.kind = khy::LifePlaceKind::Home;
        home.node = m_cottageDoors[i];
        home.homes = 1;
        home.first = true;
        if (i < m_cottageRooms.size()) {
            const CottageRoom& room = m_cottageRooms[i];
            for (size_t k = 0; k < room.room.spots.size(); ++k)
                (room.room.spots[k].use == RoomSpot::Use::Bed ? home.beds : home.seats).push_back(room.firstSpot + static_cast<int>(k));
            home.interior = !room.room.spots.empty();
        }
        life.places.push_back(home);
    }
    khy::LifePlace farm;
    farm.name = "the farm";
    farm.kind = khy::LifePlaceKind::Farm;
    farm.node = m_farmYard;
    farm.opens = 5 * 60 + 30;
    farm.closes = 20 * 60;
    farm.outdoor = true;
    farm.post = m_paddockSpot;
    const uint32_t at = static_cast<uint32_t>(life.places.size());
    life.places.push_back(farm);
    // Early and every day: animals don't keep weekends.
    life.jobs.push_back({ at, khy::LifeJob::Farmer, 6 * 60, 14 * 60, 0x7F, 2 });
    life.jobs.push_back({ at, khy::LifeJob::Farmer, 11 * 60, 19 * 60, 0x7F, 2 });
}

void CrowdDemoModule::applyWalls() {
    // Walls off: the buildings' walls, ceilings, roofs and upper storeys (and the flats' furniture)
    // hidden, the ground floors left, so the shops and cottages show from above with their people.
    for (khy::ModelModule::InstanceId id : m_wallsHide) m_models->setVisible(id, !m_wallsOff);
    // The interiors' distance cull (cullInterior) takes it from here on its next pass.
    for (InteriorPiece& p : m_interior)
        if (p.wallsHide) p.shown = !m_wallsOff;
    if (m_wallsOff) khy::log::get(name())->info("walls off: {} pieces hidden", m_wallsHide.size());
}

float CrowdDemoModule::groundAt(float x, float z) const {
    if (!m_island || !m_scripts) return 0.0f;
    khy::ScriptTerrain* st = m_scripts->terrain();
    return st && st->terrain() ? st->terrain()->heightAt(x, z) : 0.0f;
}

float CrowdDemoModule::clockHour() const { return m_lifeOn && m_life.size() > 0 ? m_life.hour() : m_wildHour; }

void CrowdDemoModule::placeEdge() {
    if (!m_wildOn || m_edge.meadows.empty() || m_scene != Scene::Town) return;
    auto log = khy::log::get(name());
    // The farm (POLYGON Farm) and the cottages (the kit's).
    int built = 0, furnished = 0;
    // A piece by its bounds (as the town's): footprint's middle at pos, bottom at pos.y, turned yaw degrees, stretched by `size`.
    auto place = [this](const std::string& model, glm::vec3 pos, float yaw, glm::vec3 size = glm::vec3(1.0f)) -> khy::ModelModule::InstanceId {
        const khy::ModelModule::ModelId id = modelFor(model, true);
        const khy::ModelData* d = id ? m_models->model(id) : nullptr;
        if (!d) return 0;
        const glm::vec3 centre = (d->boundsMin + d->boundsMax) * 0.5f;
        glm::mat4 t = glm::translate(glm::mat4(1.0f), pos);
        t = glm::rotate(t, glm::radians(yaw), glm::vec3(0, 1, 0));
        t = glm::scale(t, size);
        t = glm::translate(t, glm::vec3(-centre.x, -d->boundsMin.y, -centre.z));
        m_instances.push_back(m_models->spawn(id, t));
        return m_instances.back();
    };
    for (const WildEdge::Building& b : m_edge.buildings) {
        if (!b.model.empty()) {
            // The farm's buildings (POLYGON Farm), each on the lowest ground under it: no corner in the air.
            float y = groundAt(b.pos.x, b.pos.y);
            for (int k = 0; k < 8; ++k) {
                const float a = static_cast<float>(k) * 0.785398f;
                y = std::min(y, groundAt(b.pos.x + std::sin(a) * b.radius * 0.7f, b.pos.y + std::cos(a) * b.radius * 0.7f));
            }
            if (place(b.model, glm::vec3(b.pos.x, y - 0.05f, b.pos.y), b.yaw)) ++built;
            continue;
        }
        // A cottage, built from the kit (TownKit.h): 7.5 x 5 m, one room, the door in the middle of
        // the front (towards the town), windows round it. Its floor on the highest ground under it, a
        // stone plinth down to the lowest, so no wall stands in the hill and no floor hangs in the air.
        size_t c = 0;
        while (c < m_edge.cottages.size() && glm::length(m_edge.cottages[c].pos - b.pos) > 0.01f) ++c;
        if (c >= m_edge.cottages.size()) continue;
        constexpr glm::vec2 kHalf(1.5f * kKitModule, 1.0f * kKitModule);
        float lo = 1e9f, hi = -1e9f;
        for (float u : { -1.0f, 0.0f, 1.0f })
            for (float v : { -1.0f, 0.0f, 1.0f }) {
                const float a = glm::radians(b.yaw);
                const glm::vec2 off(u * (kHalf.x + 0.3f), v * (kHalf.y + 0.3f));
                const glm::vec2 p = b.pos + glm::vec2(off.x * std::cos(a) + off.y * std::sin(a), -off.x * std::sin(a) + off.y * std::cos(a));
                const float g = groundAt(p.x, p.y);
                lo = std::min(lo, g);
                hi = std::max(hi, g);
            }
        KitPlan plan;
        plan.yaw = b.yaw;
        plan.cells = glm::ivec2(3, 2);
        plan.frontOnly = glm::ivec2(0, 1);
        plan.origin = glm::vec3(b.pos.x, hi + 0.15f, b.pos.y);
        plan.origin = kitToWorld(plan, glm::vec3(-kHalf.x, 0.0f, -kHalf.y)); // cell (0, 0)'s corner
        plan.origin.y = hi + 0.15f;
        KitUnit unit;
        unit.size = plan.cells;
        unit.use = KitUse::Cottage;
        unit.doorCell = 1;
        unit.look = static_cast<uint8_t>(c);
        plan.units.push_back(unit);
        const KitBuilt kit = buildKit(plan);
        spawnKit(kit.pieces);
        {
            // The plinth: a stone block under the floor, a little wider than the walls.
            const std::string key = "crowd_cottage_plinth";
            khy::ModelModule::ModelId id = 0;
            if (auto it = m_modelIds.find(key); it != m_modelIds.end()) id = it->second;
            else {
                khy::ModelData d;
                d.materials.resize(1);
                d.materials[0].baseColor = glm::vec3(0.47f, 0.45f, 0.42f);
                d.materials[0].roughness = 0.95f;
                d.meshes.resize(1);
                addBox(d.meshes[0], glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 1.0f, 0.5f));
                d.boundsMin = glm::vec3(-0.5f, 0.0f, -0.5f);
                d.boundsMax = glm::vec3(0.5f, 1.0f, 0.5f);
                id = m_models->add(std::move(d), key);
                m_modelIds[key] = id;
            }
            const float bottom = lo - 0.3f, top = plan.origin.y + 0.01f;
            glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(b.pos.x, bottom, b.pos.y));
            t = glm::rotate(t, glm::radians(b.yaw), glm::vec3(0, 1, 0));
            t = glm::scale(t, glm::vec3(kHalf.x * 2.0f + 0.3f, top - bottom, kHalf.y * 2.0f + 0.3f));
            m_instances.push_back(m_models->spawn(id, t));
        }
        ++built;
        if (c >= m_cottageRooms.size() || kit.rooms.empty()) continue;
        // Its furniture on its floor, its people's beds and seats where they are.
        const KitRoom& room = kit.rooms.front();
        const CottageRoom& cr = m_cottageRooms[c];
        const float yaw = roomYaw(room);
        for (const RoomPiece& r : cr.room.pieces) place(r.model, roomToWorld(room.mid, yaw, r.at, r.lift), yaw + r.turn);
        for (size_t k = 0; k < cr.room.spots.size(); ++k)
            m_town.moveSpot(cr.firstSpot + static_cast<int>(k), roomCrowdSpot(cr.room.spots[k], room.mid, yaw).pos);
        addCottageLamps(room);
        ++furnished;
    }
    applyWalls();
    m_wild.settings().density = static_cast<float>(m_wildDensity) / 100.0f;
    m_wild.setGround([this](float x, float z) { return groundAt(x, z); });
    khy::ScriptTerrain* st = m_island && m_scripts ? m_scripts->terrain() : nullptr;
    if (st && st->terrain())
        m_wild.setGrazing({ [st](float x, float z, float r, float bite) { return st->graze(x, z, r, bite); },
                            [st](float x, float z, float r) { return st->grassAt(x, z, r); } });
    else
        m_wild.setGrazing({});
    m_wild.populate(m_edge, 7, clockHour());
    m_edgePlaced = true;
    log->info("wild edge: {} buildings ({} furnished inside), {} animals, a lake {:.0f} m across, {} meadows", built, furnished, m_wild.size(),
              m_edge.lakeRadius * 2.0f, m_edge.meadows.size());
    if (const char* v = std::getenv("KHY_WILD_FOLLOW"); v && khy::toInt(v) != 0) {
        followNextAnimal();
        if (m_followAnimal >= 0) {
            for (const Wildlife::Animal& a : m_wild.animals())
                if (a.id == static_cast<uint32_t>(m_followAnimal))
                    log->info("KHY_WILD_FOLLOW: the camera follows a {} (animal {})", m_wild.kinds()[static_cast<size_t>(a.kind)].id, a.id);
            setView(View::Follow);
        } else {
            // Rows 30/32 films: with no animal drawn (their packs missing) it followed a person and said nothing.
            const size_t drawn = static_cast<size_t>(
                std::count_if(m_wild.kinds().begin(), m_wild.kinds().end(), [](const Wildlife::Kind& k) { return k.body >= 0; }));
            log->warn("KHY_WILD_FOLLOW: no animal to follow ({} animals, {} of {} kinds drawn; see 'wildlife: no animal models' above)",
                      m_wild.size(), drawn, m_wild.kinds().size());
        }
    }
    m_town.write(m_agents, 1.0f);
    m_wild.write(m_agents);
    m_crowd->setPeople(m_agents);
}

void CrowdDemoModule::stepWild(float dt) {
    if (!m_edgePlaced || m_scene != Scene::Town) return;
    const float step = std::min(dt, 0.1f);
    if (!(m_lifeOn && m_life.size() > 0)) m_wildHour = std::fmod(m_wildHour + step * 30.0f / 3600.0f, 24.0f);
    // The walkers out at the edge of town, as people the wild sees.
    m_nearEdge.clear();
    const float edge = m_layout.extent * 0.5f - 12.0f;
    for (size_t i = 0; i < m_town.size() && i < m_agents.size() && m_nearEdge.size() < 48; ++i) {
        const glm::vec3 p(m_agents[i].posYaw);
        if (!m_town.hidden(i) && std::max(std::fabs(p.x), std::fabs(p.z)) > edge) m_nearEdge.push_back(p);
    }
    // Rain and storms send them to shelter (row 32): the engine's weather, as the sky shows it.
    if (m_scripts && m_wild.settings().weather) {
        const khy::WeatherState& w = m_scripts->weather().weather().state();
        m_wild.setWeather(w.rainFall, w.lightning > 0.5f || w.windSpeed > 15.0f);
    }
    // determinism: ok (measures the wild's step for the panel)
    const auto start = std::chrono::steady_clock::now();
    m_wild.step(step, clockHour(), m_nearEdge);
    // KHY_WILD_KILL (row 30 film: 110 s brought no hunt): the followed animal, else the first one drawn, is killed once.
    if (m_wildKillAt >= 0.0f) {
        m_wildKillAt -= dt;
        if (m_wildKillAt <= 0.0f) {
            m_wildKillAt = -1.0f;
            const std::vector<Wildlife::Animal>& all = m_wild.animals();
            size_t target = all.size(); // none yet
            for (size_t i = 0; i < all.size() && target == all.size(); ++i)
                if (!all[i].dead && static_cast<int>(all[i].id) == m_followAnimal) target = i;
            for (size_t i = 0; i < all.size() && target == all.size(); ++i)
                if (!all[i].dead && !all[i].hidden && m_wild.kinds()[static_cast<size_t>(all[i].kind)].body >= 0) target = i;
            if (target < all.size()) {
                const uint32_t id = all[target].id;
                const std::string kind = m_wild.kinds()[static_cast<size_t>(all[target].kind)].id;
                if (m_wild.killForTest(target)) khy::log::get(name())->info("KHY_WILD_KILL: a {} (animal {}) killed for the film", kind, id);
            } else {
                khy::log::get(name())->warn("KHY_WILD_KILL: no animal to kill");
            }
        }
    }
    // determinism: ok (measures the wild's step for the panel)
    m_wildMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    // Kills with no death clip (or every kill, m_limpAll) go limp and are dragged by the neck (row 30).
    if (m_limp.mode != LimpKills::Mode::Off) m_limp.mode = m_limpAll ? LimpKills::Mode::All : LimpKills::Mode::NoDeathClip;
    m_limp.update(m_wild, *m_models, m_ragdolls, step);
    m_censusClock -= dt;
    if (m_censusClock <= 0.0f) { // the panel's count, twice a second
        m_censusClock = 0.5f;
        m_wildCensus = m_wild.census();
    }
}

void CrowdDemoModule::followNextAnimal() {
    const std::vector<Wildlife::Animal>& all = m_wild.animals();
    if (all.empty()) {
        m_followAnimal = -1;
        return;
    }
    // The next one after the last, awake and in sight (asleep in a burrow is a dull shot).
    size_t start = 0;
    for (size_t i = 0; i < all.size(); ++i)
        if (static_cast<int>(all[i].id) > m_followAnimal) {
            start = i;
            break;
        }
    int fallback = -1;
    for (size_t k = 0; k < all.size(); ++k) {
        const Wildlife::Animal& a = all[(start + k) % all.size()];
        if (a.dead || a.hidden) continue;
        if (m_wild.kinds()[static_cast<size_t>(a.kind)].body < 0) continue;
        const khy::ai::Agent* ag = m_wild.ai().agent(a.id);
        if (ag && ag->anim != "sleep") {
            m_followAnimal = static_cast<int>(a.id);
            m_followEyeSet = false;
            return;
        }
        if (fallback < 0) fallback = static_cast<int>(a.id);
    }
    m_followAnimal = fallback;
    m_followEyeSet = false;
}

std::string CrowdDemoModule::wildLine(size_t k) const {
    if (m_followAnimal < 0 || m_view != View::Follow) return {};
    const std::vector<Wildlife::Animal>& all = m_wild.animals();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].id == static_cast<uint32_t>(m_followAnimal)) {
            const std::vector<std::string> card = m_wild.describe(i);
            return k < card.size() ? card[k] : std::string();
        }
    return {};
}

// ---------------------------------------------------------------- who is this? (row 31b)

void CrowdDemoModule::onInput(const khy::InputEvent& e) {
    if (!m_clickProfiles || !m_app || e.window != 0 || e.button != khy::MouseButton::Left) return;
    if (e.type == khy::EventType::MouseDown) {
        // Not a click on a panel or a menu, and not while the mouse turns the camera.
        m_pressOk = !m_app->uiCapturesMouse() && !m_app->toolsCaptureMouse() && !m_app->window().mouseCaptured();
        m_pressAt = { e.x, e.y };
    } else if (e.type == khy::EventType::MouseUp && m_pressOk) {
        m_pressOk = false;
        if (glm::length(glm::vec2(e.x, e.y) - m_pressAt) < 6.0f) { // a click, not a drag of the camera
            m_clickAt = { e.x, e.y };
            m_clickPending = true;
        }
    }
}

void CrowdDemoModule::pickAt(const glm::vec2& at) {
    m_clickPending = false;
    if (m_scene != Scene::Town) return;
    // 31b round 3 (phone shadow desktop, 3d5a0283e): app.camera() stays parked while the camera director moves the view
    // (follow, drone, the flights), so the same point on screen met the same person at 54.4 m from every view, and a
    // deer was never hit. The ray goes from where the frame was seen, as cullInterior's eye does.
    // KHY_OPTION_CROWD_CLICK_SHOWN_VIEW=off: from app.camera(), as before.
    khy::Camera cam = m_app->camera();
    const char* parked = std::getenv("KHY_OPTION_CROWD_CLICK_SHOWN_VIEW");
    const bool shown = m_shotEyeSet && !(parked && (std::string(parked) == "off" || std::string(parked) == "0"));
    if (shown) {
        cam.position = m_shotEye;
        cam.target = m_shotLook;
        cam.fovDegrees = m_shotFov;
        cam.up = m_shotUp;
    }
    int w = 1, h = 1;
    m_app->window().size(w, h); // points, the mouse's space
    const glm::mat4 view = glm::lookAt(cam.position, cam.target, cam.up);
    const glm::mat4 proj = khy::engineProjection(cam.fovDegrees, static_cast<float>(w) / static_cast<float>(std::max(h, 1)), cam.nearPlane, cam.farPlane);
    const khy::Ray ray = khy::screenToRay(at, { static_cast<float>(w), static_cast<float>(h) }, view, proj);
    float best = 1e30f;
    Picked got;
    // 31b round 2 (phone shadow desktop, 5367be345: a click on a deer opened the card of someone at the plaza, out of
    // sight): the hills hide what is behind them, so nothing past where the ray meets the ground is picked, and an
    // animal is also picked by where it is on screen, not only by its box. KHY_OPTION_CROWD_CLICK_GROUND=off: as before.
    const char* old = std::getenv("KHY_OPTION_CROWD_CLICK_GROUND");
    const bool sight = !(old && (std::string(old) == "off" || std::string(old) == "0"));
    float ground = 1e30f;
    if (sight && m_island)
        for (int tStep = 0; 0.5f + float(tStep) * 0.5f < 800.0f; ++tStep) {
            const float t = 0.5f + float(tStep) * 0.5f;
            const glm::vec3 q = ray.origin + ray.direction * t;
            if (q.y < groundAt(q.x, q.z)) {
                ground = t;
                break;
            }
        }
    const float reach = ground + 1.0f; // feet on the ground still count
    // People: a box round each one drawn (indoors and out of sight: not there to click).
    if (m_lifeOn && m_life.size() > 0) {
        const size_t people = std::min({ m_town.size(), m_agents.size(), m_life.size() });
        for (size_t i = 0; i < people; ++i) {
            if (m_town.hidden(i)) continue;
            const glm::vec3 p(m_agents[i].posYaw);
            const float d = khy::rayAabb(ray, p - glm::vec3(0.35f, 0.0f, 0.35f), p + glm::vec3(0.35f, 1.85f, 0.35f));
            if (d >= 0.0f && d < best && d < reach) {
                best = d;
                got = { Picked::Kind::Person, i, 0 };
            }
        }
    }
    // Animals: a box their height (a young one smaller), as wide as tall for the long ones; or, with the ground on,
    // within a few points on screen of the middle of that box (the nearest wins, people included).
    const glm::mat4 toClip = proj * view;
    float nearestPx = 1e30f;
    uint32_t nearestId = 0;
    if (m_edgePlaced)
        for (const Wildlife::Animal& a : m_wild.animals()) {
            if (a.hidden || static_cast<size_t>(a.kind) >= m_wildManifest.species.size()) continue;
            const float tall = m_wildManifest.species[static_cast<size_t>(a.kind)].height * a.scale();
            const float r = std::max(0.3f, 0.6f * tall);
            float d = khy::rayAabb(ray, a.drawn - glm::vec3(r, 0.0f, r), a.drawn + glm::vec3(r, tall, r));
            if (sight) {
                const glm::vec3 mid = a.drawn + glm::vec3(0.0f, 0.5f * tall, 0.0f);
                const glm::vec4 c = toClip * glm::vec4(mid, 1.0f);
                const glm::vec4 top = toClip * glm::vec4(mid + glm::vec3(0.0f, 0.5f * tall, 0.0f), 1.0f);
                if (c.w > 0.1f && top.w > 0.1f) {
                    auto onScreen = [&](const glm::vec4& v) {
                        return glm::vec2((v.x / v.w * 0.5f + 0.5f) * static_cast<float>(w), (v.y / v.w * 0.5f + 0.5f) * static_cast<float>(h));
                    };
                    const glm::vec2 at2 = onScreen(c);
                    const float px = glm::length(at2 - at);
                    const float size = glm::length(onScreen(top) - at2);
                    const float away = glm::length(mid - ray.origin);
                    if (px < nearestPx) {
                        nearestPx = px;
                        nearestId = a.id;
                    }
                    if (d < 0.0f && px <= std::max(24.0f, 1.3f * size) && away < reach) d = away;
                }
            }
            if (d >= 0.0f && d < best && d < reach + r) {
                best = d;
                got = { Picked::Kind::Animal, 0, a.id };
            }
        }
    // One line a click, to see what it met when a pick looks wrong.
    khy::log::get(name())->info("click at {:.0f},{:.0f} of {}x{} from {} ({:.1f} {:.1f} {:.1f}): {} {} at {:.1f} m; ground at {} m; nearest animal on screen {} at {:.0f} pt",
                                at.x, at.y, w, h, shown ? "the shown view" : "app.camera()", cam.position.x, cam.position.y, cam.position.z, got.kind == Picked::Kind::Person ? "person" : got.kind == Picked::Kind::Animal ? "animal" : "nothing",
                                got.kind == Picked::Kind::Person ? got.person : got.animal, got.kind == Picked::Kind::None ? 0.0f : best,
                                ground < 1e29f ? khy::floatText(double(ground)) : std::string("-"), nearestId, nearestPx < 1e29f ? nearestPx : -1.0f);
    if (got.kind == Picked::Kind::None) return; // a click on nothing keeps the card (Close closes it)
    m_picked = got;
    refreshCard();
}

void CrowdDemoModule::refreshCard() {
    m_cardLines.clear();
    if (m_picked.kind == Picked::Kind::Person) {
        if (!m_lifeOn || m_picked.person >= m_life.size()) {
            m_picked = {};
            return;
        }
        m_cardLines = khy::lifeProfileLines(m_life.profile(m_picked.person));
    } else if (m_picked.kind == Picked::Kind::Animal) {
        const std::vector<Wildlife::Animal>& all = m_wild.animals();
        for (size_t i = 0; i < all.size(); ++i)
            if (all[i].id == m_picked.animal) m_cardLines = khy::lifeProfileLines(m_wild.profile(i));
        if (m_cardLines.empty()) m_picked = {}; // gone (eaten and cleared away)
    }
}

void CrowdDemoModule::followPicked() {
    if (m_picked.kind == Picked::Kind::Person) {
        m_followAnimal = -1;
        m_follow = static_cast<int>(m_picked.person);
        m_followEyeSet = false;
        setView(View::Follow);
    } else if (m_picked.kind == Picked::Kind::Animal) {
        m_followAnimal = static_cast<int>(m_picked.animal);
        m_followEyeSet = false;
        setView(View::Follow);
    }
}

glm::vec3 CrowdDemoModule::clearEye(const glm::vec3& focus, const glm::vec3& eye) const {
    const glm::vec2 f(focus.x, focus.z);
    const glm::vec2 off(eye.x - focus.x, eye.z - focus.z);
    const float reach = glm::length(off) + 2.0f;
    std::vector<glm::vec3> near;
    for (const glm::vec3& p : m_poles)
        if (glm::length(glm::vec2(p.x, p.y) - f) < reach + p.z) near.push_back(p);
    if (near.empty()) return eye;
    // How far along f -> f + o the first pole in the way stands (1 = none in the way).
    auto blocked = [&](glm::vec2 o) {
        float first = 1.0f;
        const float len2 = glm::dot(o, o);
        for (const glm::vec3& p : near) {
            const glm::vec2 c(p.x, p.y);
            const float t = std::clamp(glm::dot(c - f, o) / std::max(len2, 1e-4f), 0.0f, 1.0f);
            if (glm::length(f + o * t - c) < p.z + 0.4f && t > 0.08f) first = std::min(first, t);
        }
        return first;
    };
    // Swung a little each way, nearest first; else brought in short of the nearest pole.
    for (float deg : { 0.0f, 20.0f, -20.0f, 40.0f, -40.0f, 60.0f, -60.0f }) {
        const float a = glm::radians(deg);
        const glm::vec2 o(off.x * std::cos(a) - off.y * std::sin(a), off.x * std::sin(a) + off.y * std::cos(a));
        if (blocked(o) >= 1.0f) return { focus.x + o.x, eye.y, focus.z + o.y };
    }
    const float t = blocked(off);
    const float keep = std::max(1.5f / std::max(glm::length(off), 0.01f), t - 0.8f / std::max(glm::length(off), 0.01f));
    return { focus.x + off.x * keep, eye.y, focus.z + off.y * keep };
}

// ---------------------------------------------------------------- the panel

void CrowdDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    // Videos and screenshots without it.
    if (const char* v = std::getenv("KHY_CROWD_PANEL"); v && khy::toInt(v) == 0) panel->setVisible(false);
    auto town = [this] { return m_scene == Scene::Town; };
    auto plane = [this] { return m_scene == Scene::Plane; };
    khy::BigCrowdModule::Settings& cs = m_crowd->settings();
    khy::CrowdTownSettings& ts = m_town.settings();

    auto& top = panel->section("Crowds");
    m_sceneChoice = static_cast<int>(m_scene);
    m_viewChoice = static_cast<int>(m_view);
    top.choice("Scene", &m_sceneChoice, { "Town", "Plane (stress)" }, [this] { setScene(static_cast<Scene>(m_sceneChoice)); });
    top.choice("Camera", &m_viewChoice, { "Fly over", "Street level", "Plaza (town) / in the crowd", freeViewName(), "Drone (plane)", "Follow someone (town)",
                                                 "Into the shops (town)", "The suburb (town)", "Floor plans (town)", "Inside: door, lobby, lift (town)", "A suburb block from above (town)" },
               [this] { setView(static_cast<View>(m_viewChoice)); });
    top.choice("FPS on screen", &m_fpsMode, { "Off", "Frames a second", "With frame time" }, [this] { m_app->setFpsCounter(m_fpsMode); });
    top.text([this] { return frameLine(); });
    top.text([this] { return peopleLine(); });
    top.note("The big number top left is frames a second: green holds 60, amber 30, red under. The lines above are the last four seconds; 16.7 ms is a whole 60 fps frame.");

    auto& who = panel->section("Who is this?");
    who.sectionIf([this] { return m_scene == Scene::Town && m_clickProfiles; });
    who.text([this] { return m_picked.kind == Picked::Kind::None ? std::string("Click anyone in town, or an animal at the edge") : std::string(); });
    who.showIf([this] { return m_picked.kind == Picked::Kind::None; });
    for (size_t k = 0; k < 24; ++k) {
        who.text([this, k] { return k < m_cardLines.size() ? m_cardLines[k] : std::string(); });
        who.showIf([this, k] { return k < m_cardLines.size(); });
    }
    who.button("Follow them", [this] { followPicked(); });
    who.showIf([this] { return m_picked.kind != Picked::Kind::None; });
    who.button("Close", [this] {
        m_picked = {};
        m_cardLines.clear();
    });
    who.showIf([this] { return m_picked.kind != Picked::Kind::None; });
    who.note("A card from the living town as it is now: a person's age, home, job, what they're doing, their day and how they are; an animal's "
             "species, age, den, what it's doing, its day, its needs and mood. Portraits and talking to them come later.");

    auto& life = panel->section("Life");
    life.sectionIf([this] { return m_scene == Scene::Town; });
    life.toggle("Living town", &m_lifeOn, [this] { populateTown(); });
    life.text([this] { return m_lifeOn && m_life.size() > 0 ? m_life.clockText() : std::string("Off: people wander the pavements"); });
    life.choice("Time speed", &m_speedChoice, { "Real time", "x10", "x30 (a day in 48 minutes)", "x60", "x120" }, [this] {
        m_life.settings().timeScale = kLifeSpeeds[static_cast<size_t>(std::clamp(m_speedChoice, 0, static_cast<int>(kLifeSpeeds.size()) - 1))];
    });
    life.showIf([this] { return m_lifeOn; });
    life.toggle("Sky follows the clock", &m_skyClock);
    life.showIf([this] { return m_lifeOn; });
    for (const auto& [label, hour] : { std::pair<const char*, float>{ "Jump to 07:30 (off to work)", 7.5f }, { "Jump to 12:15 (lunch)", 12.25f },
                                       { "Jump to 17:15 (home time)", 17.25f }, { "Jump to 22:30 (night)", 22.5f } }) {
        const float h = hour;
        life.button(label, [this, h] {
            m_life.jumpTo(h, m_town);
            m_followEyeSet = false;
        });
        life.showIf([this] { return m_lifeOn; });
    }
    life.text([this] {
        if (!m_lifeOn || m_life.size() == 0) return std::string();
        const khy::LifeCensus c = m_life.census();
        auto d = [&](khy::LifeActivity a) { return thousands(c.doing[static_cast<size_t>(a)]); };
        return "Asleep " + d(khy::LifeActivity::Sleep) + ", at home " + d(khy::LifeActivity::AtHome) + ", at work " + d(khy::LifeActivity::Work) +
               ", lunch " + d(khy::LifeActivity::Lunch) + ", shopping " + d(khy::LifeActivity::Shopping) + ", out " + d(khy::LifeActivity::Leisure) +
               ", on the way " + thousands(c.walking);
    });
    life.showIf([this] { return m_lifeOn; });
    life.toggle("Walls off (see inside)", &m_wallsOff, [this] { applyWalls(); });
    life.note("Every shop, flat and cottage is built wall by wall from POLYGON Shops' pieces, with its rooms inside: people sleep in the beds, sit at the tables and work behind the counters. Walls off hides the walls, ceilings and upper floors, so the rooms show from above.");
    life.choice("Lights", &m_lampMode, { "At night", "Always on", "Off" }, [this] { m_lampsDirty = true; });
    life.slider("Light brightness", &m_lampBright, 0.2f, 3.0f, "%.1f", [this] { m_lampsDirty = true; });
    life.slider("Lamp glow", &m_lampGlow, 0.0f, 4.0f, "%.1f", [this] { m_lampsDirty = true; });
    life.toggle("Lamps fade with distance", &m_lampFade, [this] { m_lampsDirty = true; });
    life.text([this] { return m_lamps.empty() ? std::string() : std::to_string(m_lampsLit) + " of " + std::to_string(m_lamps.size()) + " lights on (street lamps, shops, flats)"; });
    life.choice("Lamp shadows", &m_lampShadows, { "Off", "Nearest lamp", "2 nearest", "3 nearest", "4 nearest" });
    life.choice("Shop shadows", &m_shopShadows, { "Off", "Nearest shop", "2 nearest", "3 nearest", "4 nearest" });
    life.toggle("Room lights stay in their rooms", &m_roomClip, [this] { m_lampsDirty = true; });
    life.choice("Moon", &m_moonChoice, { "Full", "Half", "Crescent", "New (starlight)" });
    life.slider("Moonlight", &m_moonLight, 0.0f, 3.0f, "%.2f");
    life.slider("Moonlit sky", &m_moonSky, 0.0f, 3.0f, "%.2f");
    life.note("At night the moon lights the town (blue, from high up) and its sky fills the shadows; both follow the moon's phase, and clouds (the Weather row) dim them: a clear night with a full moon is the brightest, an overcast one much darker. The nearest street lamps cast shadows too (six shadow passes each), and so do the nearest lit shops you can see into: the counter, the shelves and the staff throw shadows, and the window frames on the pavement. Lamps and shops share four shadowed lights, the nearest win. A shop's or a flat's light without shadows stays in its room (the toggle), so it never lights the room next door through the wall.");
    life.button("Follow someone (next)", [this] {
        m_followAnimal = -1;
        followNext();
        setView(View::Follow);
    });
    life.showIf([this] { return m_lifeOn; });
    for (size_t k = 0; k < 20; ++k) {
        life.text([this, k] { return lifeLine(k); });
        life.showIf([this, k] { return !lifeLine(k).empty(); });
    }
    life.button("Save the town", [this] { saveTown(); });
    life.showIf([this] { return m_lifeOn; });
    life.button("Load it back", [this] { loadTown(); });
    life.showIf([this] { return m_lifeOn; });
    life.text([this] { return m_lifeMessage; });
    life.showIf([this] { return !m_lifeMessage.empty(); });
    life.note("Everyone has a home, most a job with hours, and a plan for each day from who they are. Indoors they are a number, not drawn: "
              "the streets fill at the rush hours, the plaza at lunch, and empty at night.");

    auto& people = panel->section("Town");
    people.sectionIf(town);
    people.slider("People", &m_townPeople, 100, 30000, [this] { populateTown(); });
    people.slider("Keep apart", &ts.avoidance, 0.0f, 2.0f, "%.2f");
    people.slider("Personal space (m)", &ts.personalSpace, 0.3f, 1.0f, "%.2f");
    people.slider("Stop at places", &ts.stopChance, 0.0f, 1.0f, "%.2f");
    people.slider("Stop to chat", &ts.chatChance, 0.0f, 0.3f, "%.2f");
    people.slider("Crossing light (s)", &ts.lightSeconds, 6.0f, 40.0f, "%.0f");
    people.note("People walk the pavements, wait for green at the crossings, sit on benches, watch the busker, queue at the hot dog stand and stop to talk.");

    auto& wild = panel->section("Wild edge");
    wild.sectionIf(town);
    wild.toggle("Wildlife", &m_wildOn, [this] {
        if (m_wildOn && std::none_of(m_wildKinds.begin(), m_wildKinds.end(), [](const Wildlife::Kind& k) { return k.body >= 0; })) bakeAnimals();
        m_wild.setKinds(m_wildKinds, m_wildManifest);
        m_followAnimal = -1;
        setScene(m_scene);
    });
    wild.slider("Animals (%)", &m_wildDensity, 25, 300, [this] {
        if (!m_edgePlaced) return;
        m_wild.settings().density = static_cast<float>(m_wildDensity) / 100.0f;
        m_followAnimal = -1;
        m_wild.populate(m_edge, 7, clockHour());
    });
    wild.showIf([this] { return m_wildOn; });
    wild.toggle("Hunting", &m_wild.settings().hunting);
    wild.showIf([this] { return m_wildOn; });
    wild.toggle("Kills dragged home", &m_wild.settings().drag);
    wild.showIf([this] { return m_wildOn; });
    // Row 30: off, only the kills of species with no death clip go limp.
    wild.toggle("Every kill goes limp", &m_limpAll);
    wild.showIf([this] { return m_wildOn && m_ragdolls && m_limp.mode != LimpKills::Mode::Off; });
    wild.toggle("Births at dawn", &m_wild.settings().births);
    wild.showIf([this] { return m_wildOn; });
    wild.text([this] {
        if (!m_edgePlaced) return std::string(m_wildOn ? "The edge is made with the island" : "Off: the town alone");
        std::string s = khy::formatf("%.0f animals, ", static_cast<double>(m_wild.size())) + (m_lifeOn && m_life.size() > 0 ? m_life.clockText() : khy::formatf("%02.0f:%02.0f", double(std::floor(m_wildHour)), double(std::floor(std::fmod(m_wildHour, 1.0f) * 60.0f))));
        s += khy::formatf(", %.2f ms a frame; grass eaten %.0f tufts, %.0f meadows open", static_cast<double>(m_wildMs), static_cast<double>(m_wild.grassEaten()), static_cast<double>(m_wild.meadowsOpen()));
        if (m_limp.count()) s += khy::formatf("; %.0f kills limp", static_cast<double>(m_limp.count()));
        return s;
    });
    wild.button("Follow an animal (next)", [this] {
        followNextAnimal();
        setView(View::Follow);
    });
    wild.showIf([this] { return m_edgePlaced; });
    for (size_t k = 0; k < 8; ++k) {
        wild.text([this, k] { return wildLine(k); });
        wild.showIf([this, k] { return !wildLine(k).empty(); });
    }
    for (size_t k = 0; k < 18; ++k) {
        wild.text([this, k] {
            return m_edgePlaced && k < m_wildCensus.size() ? m_wildCensus[k] : std::string();
        });
        wild.showIf([this, k] { return m_edgePlaced && k < m_wildCensus.size(); });
    }
    wild.text([this] { return m_edgePlaced && !m_wild.chronicle().empty() ? std::string("Lately:") : std::string(); });
    wild.showIf([this] { return m_edgePlaced && !m_wild.chronicle().empty(); });
    for (size_t k = 0; k < 6; ++k) {
        wild.text([this, k] { return m_edgePlaced && k < m_wild.chronicle().size() ? m_wild.chronicle()[k] : std::string(); });
        wild.showIf([this, k] { return m_edgePlaced && k < m_wild.chronicle().size(); });
    }
    wild.note("Round the town: meadows, forest, a lake and a farm with cottages. Each animal has its day (asleep in its den at its hours), needs and "
              "feelings that outlast what caused them; wolves, foxes, bears and the cougar hunt and drag their kills home, grazers crop the grass "
              "(it grows back), rabbits and foxes go underground.");

    auto& stress = panel->section("Plane");
    stress.sectionIf(plane);
    stress.choice("People", &m_planeChoice, { "1,000", "10,000", "50,000", "100,000", "250,000", "500,000", "1,000,000", "2,000,000" }, [this] { startPlane(); });
    stress.toggle("World around it", &m_world, [this] { startPlane(); });
    stress.toggle("Collision", &m_collide, [this] { startPlane(); });
    stress.choice("Scenario", &m_scenario, { "Everyone wanders", "Two crowds cross" }, [this] { startPlane(); });
    stress.slider("Personal space (m)", &m_personalSpace, 0.3f, 1.0f, "%.2f", [this] { startPlane(); });
    stress.note("The GPU moves everyone here (one compute pass); with collision, each person keeps out of the others' way through a grid of 1 m cells.");

    auto& world = panel->section("Island and sky");
    world.toggle("Island", &m_island, [this] { setScene(m_scene); });
    world.choice("Weather", &m_weatherChoice, { "Clear", "Partly cloudy", "Overcast", "Rain", "Storm", "Fog" }, [this] {
        m_skyPending = true;
        applySky();
    });
    world.choice("Clouds", &m_cloudChoice, { "Flat layer", "3D (volumetric)" }, [this] {
        m_skyPending = true;
        applySky();
    });
    world.choice("Light", &m_lightChoice, { "Clear day", "Morning", "Golden hour", "Sunset" }, [this] {
        m_skyPending = true;
        applySky();
    });
    world.choice("Sky", &m_skyChoice, { "Engine (weather and clouds)", "Photo (fixed clouds)" }, [this] {
        m_skyPending = true;
        applySky();
    });
    world.note("Both scenes stand on an island: a plain for the town or the crowd, mountains round it, the sea beyond. Weather and clouds are the engine's (rain, wet streets, cloud shadows); players turn them down in Settings.");

    auto& look = panel->section("Look and cost");
    look.toggle("Levels of detail", &cs.levels);
    look.toggle("Far people as cards", &cs.cards);
    look.slider("Detail distance", &cs.lodBias, 0.25f, 4.0f, "x%.2f");
    look.choice("Shadows", &cs.shadows, { "None", "Nearest people", "Near and mid", "Everyone with a mesh" });
    look.slider("Shadow distance (m)", &cs.shadowDistance, 10.0f, 300.0f, "%.0f");
    look.toggle("People in lamp and shop shadows", &cs.pointShadows);
    // Task 148c: the town's own costs (ModelModule). The prepass is off until soucouyant measures it faster.
    if (m_models) {
        m_depthPrepass = m_models->depthPrepass();
        m_pointShadowCull = m_models->pointShadowCull();
        look.toggle("Depth prepass (town)", &m_depthPrepass, [this] { m_models->setDepthPrepass(m_depthPrepass); });
        look.toggle("Lamp shadows: nearby copies only", &m_pointShadowCull, [this] { m_models->setPointShadowCull(m_pointShadowCull); });
    }
    look.slider("Draw distance (m)", &cs.drawDistance, 50.0f, 3000.0f, "%.0f");
    look.toggle("Motion vectors (FSR)", &cs.motionVectors);
    look.toggle("Show people", &cs.show);
    look.note("Defaults are the best look that holds 60 fps; lower Detail distance or Shadows to win back frames.");
}

} // namespace khy_crowd
