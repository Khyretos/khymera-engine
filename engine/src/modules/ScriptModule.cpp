// Credit: see khy/Wfc.h.
#include "khy/Parse.h"
#include "khy/CameraFadeEase.h"
#include "khy/Text.h"
#include "khy/Profiler.h"
#include "khy/TexturePrefetch.h"
#include "khy/GameManifest.h"
#include "../AssetImage.h"
#include "khy/modules/ScriptModule.h"
#include "khy/DevConsole.h"
#include "khy/ScriptConsole.h"
#include "khy/Picking.h"
#include "khy/InputDevices.h"
#include "khy/HouseKit.h"
#include "khy/InputKeys.h"
#include "khy/modules/InteractionModule.h"
#include "khy/Capabilities.h"
#include "khy/RuntimeFolder.h"
#include "khy/LuaAux.h"

#include "khy/Application.h"
#include "khy/Ground.h"
#include "khy/GroundMist.h"
#include "khy/AnimEdits.h"
#include "khy/AnimPlayer.h"
#include "khy/ProceduralAnim.h"
#include "khy/DataFile.h"
#include "khy/MaterialLibrary.h"
#include "khy/ClothEdits.h"
#include "khy/HairEdits.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/Mood.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/Profiler.h"
#include "khy/Timers.h"
#include "khy/UiCheck.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include "khy/net/ScriptSpawns.h"
#include "khy/ScriptBodySpawn.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#include "khy/ScriptClock.h"
#include "khy/Hearing.h"
#include "khy/ScriptBreakables.h"
#include "khy/BreakableBake.h"
#include "khy/FellingWorld.h"
#include "khy/ScriptFelling.h"
#include <stb_image.h>
#include <chrono>
#include <cstdlib>
#include <map>
#include <numeric>
#include "khy/ScriptLevel.h"
#include "khy/ScriptTerrain.h"
#include "khy/Spline.h"
#include "khy/ScriptVoxels.h"
#include "khy/Terrain.h"
#include "khy/TerrainStream.h"
#include "khy/ScriptSight.h"
#include "khy/ScriptWater.h"
#include "khy/ScriptSurf.h"
#include "khy/ScriptTwoD.h"
#endif
#if KHY_ENABLE_NET
#include "khy/modules/NetModule.h"
#endif
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif

#include "khy/Gui.h"

#include <thread>
#include <cfloat>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <set>
#include <optional>
#include <utility>
#include <cctype>
#include <cstdlib>
#include <regex>
#include <span>
#include <unordered_set>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

// G610 (CB 8 bases on the HD 4600): a part of a module call timed like a module (profile.modules, the Performance
// panel), so a slow Scripts.update or Scripts.renderShadow says which part grew. Two clock reads.
struct PartTime {
    uint32_t id;
    double start;
    explicit PartTime(uint32_t zone) : id(zone), start(Profiler::get().nowUs()) {}
    ~PartTime() {
        Profiler& p = Profiler::get();
        p.addModuleTime(id, (p.nowUs() - start) / 1000.0);
    }
    PartTime(const PartTime&) = delete;
    PartTime& operator=(const PartTime&) = delete;
};

// A box round a vertex list (the bounds a shadow cascade is tested against).
template <class List>
auto boxOf(const List& list) {
    ScriptModule::MeshBox b;
    for (const auto& v : list) {
        b.lo = glm::min(b.lo, v.position);
        b.hi = glm::max(b.hi, v.position);
    }
    return b;
}

void appendBox(const glm::mat4& m, const glm::vec3& half, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::vec3 n[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    const glm::mat3 nm = glm::mat3(m);
    for (const glm::vec3& normal : n) {
        const glm::vec3 u = std::abs(normal.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(normal, u);
        const uint32_t base = uint32_t(v.size());
        const glm::vec3 c = color * (normal.y > 0.5f ? 1.0f : normal.y < -0.5f ? 0.6f : 0.85f);
        for (glm::vec2 k : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)}) {
            const glm::vec3 p = (normal + u * k.x + w * k.y) * half;
            v.push_back({glm::vec3(m * glm::vec4(p, 1.0f)), c, glm::normalize(nm * normal), glm::vec2(0.0f)});
        }
        const glm::vec3 a = v[base].position, b = v[base + 1].position, cc = v[base + 2].position;
        if (glm::dot(glm::cross(b - a, cc - a), nm * normal) >= 0.0f) idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        else idx.insert(idx.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    }
}

// 8 x 12 UV sphere: 96 quads, enough to read as round at game distances.
void appendSphere(const glm::mat4& m, float r, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const int rings = 8, segs = 12;
    const uint32_t base = uint32_t(v.size());
    const glm::mat3 nm = glm::mat3(m);
    for (int i = 0; i <= rings; ++i) {
        const float th = glm::pi<float>() * float(i) / rings;
        for (int j = 0; j <= segs; ++j) {
            const float ph = glm::two_pi<float>() * float(j) / segs;
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            // A darker band on one side so rolling is visible.
            const glm::vec3 c = color * (j < 2 ? 0.55f : 1.0f);
            v.push_back({glm::vec3(m * glm::vec4(n * r, 1.0f)), c, glm::normalize(nm * n), glm::vec2(0.0f)});
        }
    }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < segs; ++j) {
            const uint32_t a = base + uint32_t(i * (segs + 1) + j), b = a + uint32_t(segs + 1);
            idx.insert(idx.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
}

// A capsule along the body's up (physics.capsule), shaded like the sphere: a darker band shows it rolling.
void appendCapsule(const glm::mat4& m, float r, float h, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    std::vector<glm::vec3> pos, nrm;
    std::vector<uint32_t> tri;
    script_body::capsuleTriangles(r, h, pos, nrm, tri);
    const uint32_t base = uint32_t(v.size());
    const glm::mat3 nm = glm::mat3(m);
    for (size_t i = 0; i < pos.size(); ++i) {
        const glm::vec3 c = color * ((i % 13) < 2 ? 0.55f : 1.0f);
        v.push_back({ glm::vec3(m * glm::vec4(pos[i], 1.0f)), c, glm::normalize(nm * nrm[i]), glm::vec2(0.0f) });
    }
    for (uint32_t k : tri) idx.push_back(base + k);
}

// Flat faces from a triangle list in body space (a hull or a wedge), lit like the box: tops bright, bottoms dark.
void appendTriangles(const glm::mat4& m, const std::vector<glm::vec3>& tris, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::mat3 nm = glm::mat3(m);
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        const glm::vec3 n = glm::cross(tris[i + 1] - tris[i], tris[i + 2] - tris[i]);
        const float len = glm::length(n);
        if (len < 1e-12f) continue;
        const glm::vec3 local = n / len;
        const glm::vec3 c = color * (local.y > 0.5f ? 1.0f : local.y < -0.5f ? 0.6f : 0.85f);
        const glm::vec3 wn = glm::normalize(nm * local);
        const uint32_t base = uint32_t(v.size());
        for (int k = 0; k < 3; ++k) v.push_back({ glm::vec3(m * glm::vec4(tris[i + size_t(k)], 1.0f)), c, wn, glm::vec2(0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2 });
    }
}

void pushQuat(lua_State* L, const glm::quat& q) {
    lua_createtable(L, 0, 4);
    lua_pushnumber(L, lua_Number(q.x));
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, lua_Number(q.y));
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, lua_Number(q.z));
    lua_setfield(L, -2, "z");
    lua_pushnumber(L, lua_Number(q.w));
    lua_setfield(L, -2, "w");
}

} // namespace

#if KHY_ENABLE_JOLT
// What the scene draws for a script body (physics.* here, or the host's on a client): its shape, size and look.
ScriptModule::Body ScriptModule::drawnBody(uint32_t id, const std::string& source, const script_net::BodySpawn& s) {
    Body b{ id, source, uint8_t(s.shape), s.shape == script_net::BodySpawn::Shape::Box ? s.halfExtents : glm::vec3(s.radius), s.color };
    b.look = s.look;
    b.cloudy = s.cloudy;
    b.halfHeight = s.halfHeight;
    if (s.shape == script_net::BodySpawn::Shape::Hull) b.tris = convexHullTriangles(s.points, 1e-4f);
    return b;
}
#endif

ScriptModule::ScriptModule(std::string scriptsDir) : m_dir(std::move(scriptsDir)) { m_watch.watch("Scripts: ai", *m_ai); }
ScriptModule::~ScriptModule() = default;

// Things with a model part (and no zone, which is already a wire thing) can be wired: show, hide and toggle set the part's `visible`.
void ScriptModule::syncPartWires() {
    if (m_things.changes() == m_partWiresSeen) return;
    m_partWiresSeen = m_things.changes();
    parts::Store& store = m_things.store();
    std::set<std::string> now;
    for (const parts::ThingId id : store.with({ "model" })) {
        const parts::Thing* t = store.get(id);
        if (!t || t->name.empty() || store.hasPart(id, "zone")) continue;
        now.insert(t->name);
        if (m_partWireNames.count(t->name)) continue;
        auto setVisible = [this, id](int mode) { // 0 hide, 1 show, 2 toggle
            parts::Value cur;
            bool vis = true;
            if (m_things.store().getField(id, "model", "visible", cur))
                if (const bool* b = std::get_if<bool>(&cur)) vis = *b;
            m_things.store().setField(id, "model", "visible", mode == 2 ? !vis : mode == 1);
        };
        WireThing w;
        w.name = t->name;
        w.source = "things";
        m_wires.bus().addThing(std::move(w), { { "show", [setVisible](const std::string&) { setVisible(1); } },
                                               { "hide", [setVisible](const std::string&) { setVisible(0); } },
                                               { "toggle", [setVisible](const std::string&) { setVisible(2); } } });
    }
    for (const std::string& n : m_partWireNames)
        if (!now.count(n)) m_wires.bus().removeThing(n);
    m_partWireNames = std::move(now);
}

void ScriptModule::collectZoneSubjects(std::vector<ZoneSubject>& out) {
    if (m_playerFeet) out.push_back({ "player", 1, m_playerFeet() });
#if KHY_ENABLE_JOLT
    if (m_app)
        if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
            RigidWorld& w = rbm->world();
            std::set<RigidWorld::BodyId> given;
            for (const RigidWorld::BodyId id : w.activeBodies())
                if (given.insert(id).second) out.push_back({ "body", id, w.position(id) });
            // A body that went to sleep inside a zone is still inside it: keep it in the list while it exists.
            for (const auto& [kind, id] : m_zones.set().insideKeys())
                if (kind == "body" && !given.count(id) && w.exists(id)) out.push_back({ "body", id, w.position(id) });
        }
#endif
    if (m_crowd)
        for (const ai::Crowd::AgentId id : m_crowd->agents()) out.push_back({ "agent", uint32_t(id), m_crowd->position(id) });
}

void ScriptModule::log(const std::string& source, const std::string& text) {
    const std::string name = source.empty() ? "script" : std::filesystem::path(source).filename().string();
    m_console.push_back("[" + name + "] " + text);
    if (m_console.size() > 300) m_console.erase(m_console.begin());
    if (text.rfind("ERROR:", 0) == 0) {
        // "path:12: what went wrong" goes out as it is, so log readers (the
        // editor's Problems panel) see file:line first and can jump there.
        static const std::regex located(R"(^\S+:\d+: )");
        const std::string msg = text.substr(7);
        if (std::regex_search(msg, located)) log::get("Scripts")->error("{}", msg);
        else log::get("Scripts")->error("{}: {}", name, msg);
    }
    else log::get("Scripts")->info("{}: {}", name, text);
}

void ScriptModule::init(Application& app) {
    m_app = &app;
    m_mainThread = std::this_thread::get_id();
    // G420: lamps without shadows go to the clustered lights first under graphics.clusteredLamps (on by default since 20 Dec;
    // KHY_CLUSTERED_LAMPS=0/1 wins),
    // read when a lamp is placed. Never on the GL tier: it has no clusters (its many lights are folded into the key slots).
    m_lights.setClusterFirst([this] {
        if (!m_app || m_app->glTier()) return false;
        if (const char* v = std::getenv("KHY_CLUSTERED_LAMPS"); v && *v) return v[0] != '0';
        const EngineSettings* es = nullptr;
        if (auto* shell = m_app->getModule<GameShellModule>()) es = &shell->engineSettings();
        else if (auto* sm = m_app->getModule<SettingsModule>()) es = &sm->settings();
        return es ? es->graphics.clusteredLamps : EngineSettings{}.graphics.clusteredLamps; // no settings module: the default (on)
    });
    if (const char* d = dev::env("KHY_SCRIPTS_DIR"); d && *d) m_dir = d;
    // The asset packs are read on a worker thread while the rest starts up (a big pack cache takes seconds).
    startCatalogScan();
    // The player's HUD layout switches of this game (game.json "hud", docs/HUD_LAYOUT.md).
    if (auto* ui = app.getModule<UiModule>()) ui->useGameSettings(gameFolder());
    // A project run by another game's program (a Lua game from the launcher) starts with its own look, not that
    // program's: game.json "mood" (the starter kits say "studio" or "playful").
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) {
        const GameManifest manifest = currentProjectManifest(gameFolder());
        // Its own name on the window, not the program's ("Starter Game").
        if (!manifest.title.empty()) app.window().setTitle(manifest.title);
        // "none" (the Blank kit, Kees 2026-11-25): no mood and no lights it did not add, only a plain sun and an even light that shade it.
        if (manifest.mood == "none") app.clearMood();
        else if (!manifest.mood.empty()) {
            std::string why;
            if (!app.setMood(manifest.mood, &why)) log::get(name())->warn("game.json mood '{}' not used: {}", manifest.mood, why);
        }
    }
    // Fixed frame times (replays, bot duels, tests): background scene loads land on the same frame every run.
    if (const char* f = dev::env("KHY_FIXED_DT"); f && *f) deterministicLoads = true;
    // The game's own moods (<game>/moods) come before the engine's: the editor saves an edited mood there.
    setGameMoodFolder(std::filesystem::path(gameFolder()) / "moods");
    // The game's baked impostors (khy_impostor, docs/LOD.md "Impostors"): found by model file name.
    if (auto* models = app.getModule<ModelModule>()) models->addImpostorFolder(std::filesystem::path(gameFolder()) / "impostors");
    // The live editor's saved edits to placed models (developer builds; a shipped game has them baked in its scripts' files).
    if (std::string why; !m_placed.load(EditorOverrides::fileIn(editsDir()), &why)) log::get(name())->warn("editor edits not used: {}", why);
    else if (!m_placed.models.empty() || !m_placed.lights.empty())
        log::get(name())->info("editor edits from {}: {} placed model(s), {} light(s)", EditorOverrides::fileIn(editsDir()).string(), m_placed.models.size(), m_placed.lights.size());
    // The clip viewer's edits (khy/AnimEdits.h): trims, bone fixes and held joint limits, on every
    // player a game names with its clips (khy/LiveWatch.h) and every model's clips (ModelModule).
    {
        auto edits = std::make_shared<AnimEdits>();
        const std::filesystem::path file = AnimEdits::fileIn(editsDir());
        if (std::string why; !edits->load(file, &why))
            log::get(name())->warn("clip edits not used: {}", why);
        else if (!edits->clips.empty() || !edits->limits.empty()) {
            log::get(name())->info("clip edits from {}: {} clip(s), {} joint limit(s)", file.string(), edits->clips.size(), edits->limits.size());
            watch::setAnimEdits(std::move(edits));
        }
    }
    // Effects tuned in the editor and saved (khy/ParticleLibrary.h setEdits): on every library, the game's too.
    if (const std::filesystem::path file = ParticleLibrary::editsFileIn(m_dir); std::filesystem::exists(file)) {
        auto edits = std::make_shared<nlohmann::json>();
        if (std::string why; !datafile::loadPath(file, *edits, &why) || !edits->is_object())
            log::get(name())->warn("effect edits not used: {}", why.empty() ? file.string() + ": not a map of effects" : why);
        else {
            log::get(name())->info("effect edits from {}: {} effect(s)", file.string(), edits->size());
            ParticleLibrary::setEdits(std::move(edits));
        }
    }
    // The Cloth panel's edits (khy/ClothEdits.h): every cloth added with an edited name gets its tune.
    {
        const std::filesystem::path file = ClothEdits::fileIn(editsDir());
        if (std::string why; !watch::loadClothEdits(file.string(), &why))
            log::get(name())->warn("cloth edits not used: {}", why);
        else if (const auto& e = watch::clothEdits(); e && !e->cloths.empty())
            log::get(name())->info("cloth edits from {}: {} cloth(s)", file.string(), e->cloths.size());
    }
    // The Zones panel's edits (khy/Zones.h, zones.json): zones the editor made, and places for a script's by name.
    {
        const std::string file = m_dir + "/zones.json";
        ZoneEdits edits;
        if (std::string why; !edits.load(file, &why)) log::get(name())->warn("zone edits not used: {}", why);
        else {
            if (!edits.empty()) log::get(name())->info("zone edits from {}: {} added, {} changed", file, edits.added.size(), edits.changed.size());
            m_zones.setEdits(std::move(edits));
        }
    }
    // The Hair panel's edits (khy/HairEdits.h): every hair added with an edited name gets its tune.
    {
        const std::filesystem::path file = HairEdits::fileIn(editsDir());
        if (std::string why; !watch::loadHairEdits(file.string(), &why))
            log::get(name())->warn("hair edits not used: {}", why);
        else if (const auto& e = watch::hairEdits(); e && !e->hairs.empty())
            log::get(name())->info("hair edits from {}: {} hair(s)", file.string(), e->hairs.size());
    }
    {   // The wires of the scene (khy/Wires.h, wires.json)
        WireSet wires;
        if (std::string why; !wires.load(m_dir + "/wires.json", &why)) log::get(name())->warn("wires not used: {}", why);
        else if (!wires.empty()) log::get(name())->info("wires from {}/wires.json: {}", m_dir, wires.wires.size());
        if (m_placed.hasWires) { // the scene file's wires are the game's
            wires.wires = m_placed.wires;
            log::get(name())->info("wires from the scene file: {}", wires.wires.size());
        }
        m_wires.setWires(std::move(wires));
    }
    m_vm = std::make_unique<ScriptVM>();
    m_vm->printSink = [this](const std::string& src, const std::string& text) { log(src, text); };
    m_vm->onUnload = [this](const std::string& source) {
        releaseScript(source);
        if constexpr (dev::kEnabled) DevConsole::get().removeOwner("lua:" + source); // its console commands (console.command)
        for (auto it = m_signOwner.begin(); it != m_signOwner.end();) {
            if (it->second == source) {
                m_signs.remove(it->first);
                it = m_signOwner.erase(it);
            } else {
                ++it;
            }
        }
        if (m_terrain) m_terrain->release(source);
        if (m_voxels) m_voxels->release(source);
        if (m_water) m_water->release(source);
        if (m_sight) m_sight->release(source);
        if (m_rigidBreakables) m_rigidBreakables->release(source);
        if (m_felling) m_felling->release(source);
        if (m_twod) m_twod->release(source);
        if (m_clock) m_clock->release(source);
        m_behavior.release(source);
        m_fsm.release(source);
        m_timeline.release(source);
        m_process.release(source);
        m_zones.release(source);
        m_dormancy.release(source);
        m_wires.release(source);
        m_things.release(source);
        m_music.release(source);
        m_world.release(source);
        m_weather.release(source);
        m_wfc.release(source);
        m_gen.release(source);
        m_combat.release(source);
        m_ragdolls.release(source);
    };
    m_vm->onStopped = [this](const std::string& source) {
        for (ScriptFile& f : m_files)
            if (f.path == source) f.ok = false;
    };
    m_batch = std::make_unique<DynamicMeshRenderer>(app);
    m_batchSee = std::make_unique<DynamicMeshRenderer>(app);
    m_batchSeeShadow = std::make_unique<DynamicMeshRenderer>(app);
    m_glass = std::make_unique<DynamicMeshRenderer>(app);
    RigidWorld* world = nullptr;
    RigidWorld* breakWorld = nullptr; // breakable.*'s (below)
#if KHY_ENABLE_JOLT
    // breakable.*'s Jolt world. In a game with FEMFX RigidBodyModule init()s after this module (it waits for
    // PhysicsModule): ensureWorld makes it now, so breakable.structure, joints and save/load work there (G384).
    // terrain.* and voxel.* get it too (G389: their ground and trees had no Jolt bodies in such a game) unless game.json
    // says "physics": {"terrainCollision": false} (Game settings > Breaking); the terrain's ground is kept out of what
    // FEMFX sees (ScriptTerrain::notMirrored), so FEMFX pieces fall as they did either way.
    if (auto* rbm = app.getModule<RigidBodyModule>()) {
        const bool hadWorld = rbm->hasWorld();
        breakWorld = &rbm->ensureWorld(app);
        // The names in the Problems line of two things that start inside each other: a breakable by its model and the
        // script that made it, a script's body by its script line.
        m_bodyNamer = rbm->addBodyNamer([this](RigidWorld::BodyId body) -> std::string {
            if (m_rigidBreakables)
                if (const uint32_t of = uint32_t(m_rigidBreakables->rigid().ownerOf(body)); of != 0)
                    if (std::string d = m_rigidBreakables->describe(of); !d.empty()) return d;
            for (const Body& b : m_bodies)
                if (b.id == body) return "the body from " + b.source + (b.line > 0 ? ":" + std::to_string(b.line) : std::string());
            return {};
        });
        world = (hadWorld || currentProjectManifest(gameFolder()).terrainCollision) ? breakWorld : nullptr;
    }
#endif
    m_terrain = std::make_unique<ScriptTerrain>(&app, world);
    m_terrain->settingsOverride = &m_placed.terrain; // the editor's changes to its settings (the Terrain row; m_placed stays put)
    // terrain.create{image = ...}: next to the scripts, then in the game's folder.
    m_terrain->searchDirs.push_back(m_dir);
    // ...and the project's own folder and its assets/ (imported pictures: terrain.layer{texture = "synty/<Pack>/..."}).
    if (const std::filesystem::path up = std::filesystem::path(m_dir).parent_path(); !up.empty()) {
        m_terrain->searchDirs.push_back(up);
        m_terrain->searchDirs.push_back(up / "assets");
    }
    if (const char* base = khy::runtimeBasePath()) m_terrain->searchDirs.push_back(base);
#if KHY_ENABLE_NET
    if (auto* net = app.getModule<NetModule>()) m_authority = net->authority();
#endif
    // breakable.* (ENG-F34): rigid pieces on Jolt wherever there is a Jolt world; a game that also has FEMFX gets its
    // breakables beside them (bindBreakables: box/ball{femfx = true}, G384 option A). Bound before bindAll(), which
    // binds FEMFX's and serves both from one table.
    if (breakWorld) {
        m_rigidBreakables = std::make_unique<ScriptBreakables>(*breakWorld);
        m_rigidBreakables->bind(*m_vm);
        // G472/G615: loose pieces in their own spaces, each drawn with its matrix (no per-frame rebuild and upload while they move), on
        // every target now (600 awake pieces: meshes 9-11 ms -> 1.8-2.0 ms, QW 12 Dec); the phone is as before. KHY_PIECE_INSTANCES=0/1
        // overrides. Not with ray tracing (recordRayDraw wants the mesh in place): off while Reflections is khy or classic.
        {
            const std::string t = m_app->hardwareTarget().name;
            const khy::Reflections refl = m_app->reflections();
            bool on = t == "android" || t == "ios" || (refl != khy::Reflections::Khy && refl != khy::Reflections::Classic);
            if (const char* env = std::getenv("KHY_PIECE_INSTANCES"); env && *env) on = env[0] == '1';
            m_rigidBreakables->instancedPieces = on;
            if (on) log::get("scripts")->info("breakable pieces: drawn as pieces with their own matrices (G472)");
        }
        // G1019: how fast a damaged building gives way under its own weight (and G1029: which loose pieces the live-piece caps
        // may take), from the game's game.json "physics".
        {
            const GameManifest manifest = currentProjectManifest(gameFolder());
            if (manifest.weightBurst >= 1.0f) m_rigidBreakables->rigid().stressBurst = manifest.weightBurst;
            if (manifest.weightEarlyMargin >= 0.0f) m_rigidBreakables->rigid().stressEarlyMargin = manifest.weightEarlyMargin;
            if (manifest.debrisKeepSize >= 0.0f) m_rigidBreakables->rigid().debrisKeepSize = manifest.debrisKeepSize; // G1029
        }
        // The game's joint types: its joints.json, when it has one, on top of the standard seven.
        m_rigidBreakables->rigid().useJointTypes(&m_jointTypes);
        if (const std::filesystem::path jf = std::filesystem::path(gameFolder()) / "joints.json"; std::filesystem::exists(jf)) {
            std::string why;
            if (!m_jointTypes.loadJson(jf.string(), &why)) log::get("scripts")->warn("joints.json: {}", why);
        }
        // breakable.box{model=}: the model's triangles with the colour of its picture at each corner (a flat colour
        // where it has no picture), centred on its bounds. Made once for each model.
        // breakable.save writes into the project (the editor's own folder), breakable.load reads there, then the game's.
        m_rigidBreakables->writeFolder = [this] { return projectFolder(); };
        m_rigidBreakables->readFolder = [this] { return gameFolder(); };
        // G873: KHY_OPTION_PIECE_ALPHA_CUT=off: a leaf card's holes are not cut on pieces (before: solid squares)
        const bool cutOn = [] { const char* e = dev::env("KHY_OPTION_PIECE_ALPHA_CUT"); return !(e && std::string_view(e) == "off"); }();
        m_rigidBreakables->modelLook = [this, cutOn, models = app.getModule<ModelModule>(), cache = std::unordered_map<long long, std::shared_ptr<const BreakableLook>>()](long long id) mutable {
            if (auto it = cache.find(id); it != cache.end()) return it->second;
            const ModelData* data = models ? models->model(static_cast<ModelModule::ModelId>(id)) : nullptr;
            if (!data) return std::shared_ptr<const BreakableLook>();
            auto look = std::make_shared<BreakableLook>();
            look->asset = assetOfModel(static_cast<ModelModule::ModelId>(id));
            const glm::vec3 centre = (data->boundsMin + data->boundsMax) * 0.5f;
            look->size = data->boundsMax - data->boundsMin;
            look->centre = centre;
            std::unordered_map<uint32_t, std::vector<uint8_t>> pictures; // material -> RGBA
            std::unordered_map<uint32_t, glm::ivec2> sizes;
            for (const ModelMesh& m : data->meshes) {
                if (m.skinned || m.indices.size() < 3) continue;
                const uint32_t mat = std::min<uint32_t>(m.material, uint32_t(data->materials.size() ? data->materials.size() - 1 : 0));
                const ModelMaterial* material = data->materials.empty() ? nullptr : &data->materials[mat];
                if (material && !pictures.count(mat) && !material->albedoTexture.empty()) {
                    int w = 0, h = 0, n = 0;
                    if (stbi_uc* px = loadAssetImage(material->albedoTexture, &w, &h, &n, 4)) {
                        pictures[mat].assign(px, px + size_t(w) * size_t(h) * 4);
                        sizes[mat] = { w, h };
                        stbi_image_free(px);
                    }
                }
                const glm::vec3 base = material ? material->baseColor : glm::vec3(0.6f);
                // Textured pieces draw the picture itself (ScriptBreakables::textured): which one, and where on it.
                uint16_t textureAt = 0;
                if (pictures.count(mat)) {
                    size_t t = 0;
                    while (t < look->textures.size() && look->textures[t] != material->albedoTexture) ++t;
                    if (t == look->textures.size()) look->textures.push_back(material->albedoTexture);
                    textureAt = uint16_t(t + 1);
                    if (material->alphaTest && !material->opaque && cutOn) m_cutPictures.insert(material->albedoTexture); // G873: a leaf card's picture
                }
                const glm::vec3 tint = glm::pow(glm::clamp(base, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f));
                for (uint32_t i : m.indices) {
                    const ModelVertex& v = m.vertices[i];
                    Vertex x{};
                    x.position = v.position - centre;
                    x.normal = v.normal;
                    x.color = base;
                    if (auto pic = pictures.find(mat); pic != pictures.end()) {
                        const glm::ivec2 sz = sizes[mat];
                        const float u = v.uv.x - std::floor(v.uv.x), t = v.uv.y - std::floor(v.uv.y);
                        const int px = std::clamp(int(u * float(sz.x)), 0, sz.x - 1), py = std::clamp(int(t * float(sz.y)), 0, sz.y - 1);
                        const uint8_t* c = &pic->second[(size_t(py) * size_t(sz.x) + size_t(px)) * 4];
                        // sRGB bytes to the linear colour the soup draws with
                        x.color = base * glm::vec3(std::pow(float(c[0]) / 255.0f, 2.2f), std::pow(float(c[1]) / 255.0f, 2.2f), std::pow(float(c[2]) / 255.0f, 2.2f));
                    }
                    look->corners.push_back(x);
                    look->uv.push_back(v.uv);
                    if (look->corners.size() % 3 == 0) {
                        look->triangleTexture.push_back(textureAt);
                        look->triangleTint.push_back(tint);
                    }
                }
            }
            if (look->corners.empty()) return std::shared_ptr<const BreakableLook>();
            cache[id] = look;
            return std::shared_ptr<const BreakableLook>(look);
        };
        // A material's picture on its pieces (breakable.structure, box): drawn per bucket (m_pieces).
        m_rigidBreakables->textured = true;
        m_rigidBreakables->textureFound = [this, missing = std::unordered_set<std::string>()](const std::string& stored) mutable {
            if (auto it = m_pieceTextures.find(stored); it != m_pieceTextures.end()) return bool(it->second.handle);
            KHY_PROFILE_SCOPE("Breakables.textureLoad"); // first sight of a picture: read, decoded and sent to the GPU here
            const std::string file = resolveTexture(stored);
            const rhi::BindGroup group = file.empty() ? rhi::BindGroup{} : m_app->textureSet(file);
            if (!group.handle && missing.insert(stored).second)
                log::get(name())->warn("material texture {} not found: its pieces keep their colour", stored);
            m_pieceTextures[stored] = group;
            return bool(group.handle);
        };
        m_rigidBreakables->textureFile = [this](const std::string& stored) { return resolveTexture(stored); };
        // The editor's "Made of" section for a breakable's body: the material of most of its pieces.
        MaterialLibrary::shared().setBodyLookup([this](uint32_t body) {
            const std::vector<std::string> made = m_rigidBreakables ? m_rigidBreakables->materialsOfBody(body) : std::vector<std::string>();
            return made.empty() ? std::string() : made.front();
        });
#if KHY_ENABLE_JOLT
        // felling.* (task 180): trees cut where an axe hits them; their wood from the game's materials/, then the engine's.
        if (auto* models = app.getModule<ModelModule>()) {
            m_felling = std::make_unique<FellingWorld>(*breakWorld, *models);
            for (const std::filesystem::path& file : { std::filesystem::path(gameFolder()) / "materials" / "wood.pieces.json",
                                                        std::filesystem::path("assets") / "materials" / "wood.pieces.json" }) {
                std::string text, why;
                if (!datafile::readText(file, text)) continue;
                if (woodPiecesFromText(text, m_felling->pieces, &why)) break;
                log::get(name())->warn("{}: {} (the wood keeps the engine's defaults)", file.string(), why);
            }
            bindFelling(*m_vm, *m_felling);
        }
#endif
        bindRigidReplication();
    }
    bindAll();
    m_terrain->setModels(app.getModule<ModelModule>()); // terrain.scatter
    m_terrain->bind(*m_vm);
    // voxel.*: caves, overhangs and diggable ground (docs/VOXELS.md); ground = "terrain" meets the heightfield.
    m_voxels = std::make_unique<ScriptVoxels>(&app, world);
    m_voxels->setGround([this](float x, float z, float& h) {
        const Terrain* t = m_terrain ? m_terrain->terrain() : nullptr;
        if (!t || !t->contains(x, z)) return false;
        h = t->heightAt(x, z);
        return true;
    });
    // holes = true: the terrain gives way where a voxel world owns the ground; the chunks, scatter and collision follow.
    ScriptVoxels::TerrainHoles holes;
    holes.cut = [this](const glm::vec2& lo, const glm::vec2& hi, float radius, std::vector<uint32_t>& taken) -> uint64_t {
        Terrain* t = m_terrain ? m_terrain->terrain() : nullptr;
        if (!t) return 0;
        const Terrain::Rect r = t->cutArea(lo, hi, radius, taken);
        if (!r.empty()) m_terrain->edited(r);
        return m_terrain->made();
    };
    holes.fill = [this](uint64_t made, const std::vector<uint32_t>& samples) {
        Terrain* t = m_terrain ? m_terrain->terrain() : nullptr;
        if (!t || m_terrain->made() != made) return; // another terrain now: those samples aren't its
        const Terrain::Rect r = t->fillSamples(samples);
        if (!r.empty()) m_terrain->edited(r);
    };
    m_voxels->setTerrainHoles(std::move(holes));
    // The shared material table: a voxel material with `layer` is drawn like that terrain layer.
    ScriptVoxels::TerrainLayers layers;
    layers.index = [this](const std::string& name) { return m_terrain ? m_terrain->layerIndex(name) : -1; };
    layers.draw = [this](const RenderContext& ctx, DynamicMeshRenderer& mesh) { return m_terrain && m_terrain->drawVoxels(ctx, mesh); };
    m_voxels->setTerrainLayers(std::move(layers));
    m_voxels->bind(*m_vm);
    m_water = std::make_unique<ScriptWater>(&app);
    // Rivers and lakes know the ground under them (shore foam, shallows), and mark it wet
    // (no trees in the water, dark wet banks).
    m_water->setGround([this](const glm::vec2& xz, float& out) {
        Terrain* t = m_terrain ? m_terrain->terrain() : nullptr;
        if (!t || !t->contains(xz.x, xz.y)) return false;
        out = t->heightAt(xz.x, xz.y);
        return true;
    });
    m_water->setOnWater([this](const glm::vec2& lo, const glm::vec2& hi, float bank, const ScriptWater::Level& level) {
        if (m_terrain) m_terrain->waterAdded(lo, hi, bank, level);
    });
    m_water->bind(*m_vm);
    // sight.* (G597): foes the player's character can't see are faded out (eye rays on the physics world).
    m_sight = std::make_unique<ScriptSight>();
    m_sight->setRay([this](const glm::vec3& from, const glm::vec3& dir, float length) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) return length;
        const RigidWorld::RayHit h = rbm->world().raycast(from, dir, length);
        return h.hit ? h.distance : length;
    });
    m_sight->setOpacity([this](uint32_t instance, float opacity) {
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->setSightOpacity(instance, opacity);
    });
    m_sight->bind(*m_vm);
    // surf.* (G369): breakers from the session's shared clock, so every player has the same waves.
    m_surf = std::make_unique<ScriptSurf>(&app);
    m_surf->writeFolder = [this] { return projectFolder(); };
    m_surf->readFolder = [this] { return gameFolder(); };
    m_surf->clock = [&app] {
        if (auto* net = app.getModule<NetModule>()) return net->sharedTime();
        return app.replayTime();
    };
    m_surf->bind(*m_vm);
    // twod.* (ENG-F19): atlas images next to the scripts, then in the game's folder.
    m_twod = std::make_unique<ScriptTwoD>(&app);
    m_twod->searchDirs = m_terrain->searchDirs;
    m_twod->bind(*m_vm);
    // tune.* (gap G6): the game settings the Inspector edits, from tuning.json in the game's (project's) folder.
    m_tune = std::make_unique<ScriptTune>();
    {
        std::string folder = gameFolder();
        if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) folder = project;
        std::string why;
        const int n = loadTuneFile(*m_tune, folder, &why);
        if (n < 0) log::get(name())->warn("game settings not read: {}", why);
        else if (n > 0) log::get(name())->info("{} game setting(s) from {}/tuning.json", n, folder);
    }
    bindTune(*m_vm, *m_tune);
    m_scriptPanels = ScriptPanels{};  // a new VM (Restart): its scripts declare their panels again
    bindEditorPanels(*m_vm, m_scriptPanels); // editor.panel (G497): in a game run too, so the same script runs everywhere
    // data.* (19 Dec, game content in files): the game's data/ folder, in the same folder tuning.json is read from.
    m_gameData = std::make_unique<GameData>();
    {
        std::string folder = gameFolder();
        if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) folder = project;
        m_gameData->setFolder(folder);
    }
    m_dataScript = std::make_unique<ScriptGameData>(*m_gameData);
    m_dataScript->bind(*m_vm);
    // tune.data: game settings whose values live in a data file (written there, read back when it changes).
    m_tune->data = m_gameData.get();
    m_dataScript->onFile = [tune = m_tune.get()](const std::string& file, const nlohmann::json& doc) { tune->fromData(file, doc); };
    loadMaterialLooks();
    m_clock = std::make_unique<ScriptClock>(&app);
    m_clock->bind(*m_vm);
    // rules.* (issue #59): the game's rules, from game_rules.json next to the scripts or in the game's folder.
    m_rules = std::make_unique<ScriptRules>();
    bindGameRules(*m_vm, *m_rules);
    for (const std::string& folder : { m_dir, gameFolder() }) {
        std::string why;
        const int n = loadGameRulesFile(*m_rules, folder, &why);
        if (n < 0) log::get(name())->warn("game rules not used: {}", why);
        else if (n > 0) log::get(name())->info("{} game rule(s) from {}", n, folder);
    }
#if KHY_ENABLE_NET
    // The day/night clock in multiplayer (ENG-F82): clients take the host's.
    if (auto* net = app.getModule<NetModule>()) {
        net->addEventListener([this, net](const net::GameEventMsg& e) {
            ScriptClock::Sync s;
            if (e.kind == ScriptClock::kClockSyncEvent && !net->authority() && ScriptClock::decode(e.payload, s)) m_clock->applySync(s);
        });
        net->addPlayerListener([this, net](uint8_t id, bool joined) {
            if (joined && net->authority() && m_clock->active())
                net->sendEventTo(id, ScriptClock::kClockSyncEvent, ScriptClock::encode(m_clock->syncState()));
        });
    }
#endif
    m_behavior.bind(*m_vm);
    m_fsm.bind(*m_vm);
    // fsm.create("name") finds the State Machine panel's saves: <project>/animation, then <game>/animation
    m_fsm.machineFolders = [this] {
        std::vector<std::filesystem::path> folders;
        for (const std::string& f : { projectFolder(), gameFolder() })
            if (!f.empty() && std::find(folders.begin(), folders.end(), std::filesystem::path(f) / "animation") == folders.end())
                folders.push_back(std::filesystem::path(f) / "animation");
        return folders;
    };
    // A machine with a model plays each state's anim on it (the clip of that name). A layered machine (G158) plays on
    // the model's AnimPlayer: each state on its region's layer, with that layer's bone mask, weight and additive flag.
    m_fsm.playAnimation = [this, &app](uint64_t instance, const fsm::State& state, const fsm::AnimLayerSpec* layer) {
        auto* models = app.getModule<ModelModule>();
        if (!models) return;
        const auto inst = static_cast<ModelModule::InstanceId>(instance);
        const ModelData* d = models->model(models->instanceModel(inst));
        if (!d) return;
        // A clip the model doesn't have: said once per model and clip (it used to play nothing without a word).
        auto missing = [&] {
            static std::set<std::string> said;
            if (said.insert(d->sourcePath + "|" + state.anim).second)
                log::get(name())->warn("state machine state '{}': its anim '{}' is not a clip of {}", state.name, state.anim, d->sourcePath);
        };
        if (layer) {
            AnimPlayer* player = models->animPlayer(inst);
            if (!player) return;
            AnimLayer& l = player->layer(layer->index);
            if (layer->index > 0) l.mask = layer->mask.empty() ? std::vector<float>() : boneMask(*d, layer->mask);
            l.additive = layer->additive;
            if (state.anim.empty()) { // a state with nothing to play on this layer: the layer fades out (Arms: Empty)
                l.fadeTo(0.0f, state.fade);
                return;
            }
            AnimPlay how;
            how.layer = layer->index;
            how.fade = state.fade;
            how.loop = state.loop;
            how.speed = state.speed;
            if (!player->play(state.anim, how)) {
                missing();
                return;
            }
            l.fadeTo(layer->weight, state.fade);
            return;
        }
        for (size_t k = 0; k < d->animations.size(); ++k)
            if (d->animations[k].name == state.anim) {
                models->playAnimation(inst, int(k), state.loop, state.speed);
                return;
            }
        missing();
    };
    // A state that runs a behaviour tree (G158): the tree bt.define made, ticked while the state is active.
    m_fsm.startBehaviour = [this](const std::string& name, std::string& error) { return m_behavior.createDefined(name, error); };
    m_fsm.tickBehaviour = [this](int tree, float dt, std::string& error) { return m_behavior.tickTree(tree, dt, nullptr, error); };
    m_fsm.stopBehaviour = [this](int tree) { m_behavior.destroyTree(tree); };
    m_timeline.setFolder(m_dir);
    m_timeline.bind(*m_vm);
    m_zones.bind(*m_vm);
    m_dormancy.bind(*m_vm);
    m_wires.bind(*m_vm, m_zones);
    m_process.setFolder(gameFolder()); // process.gpmn.json sits next to game.json
    m_process.bind(*m_vm, m_zones); // after the wires: it listens to the zones as well
    m_things.bind(*m_vm);
    {   // What the parts make: lights from the light part, models from the model part (zones are made inside ScriptParts)
        ScriptParts::World w;
        w.zones = &m_zones;
        w.addLight = [this](const ScriptLights::Desc& d) { return m_lights.add(m_app->lighting(), "things", d); };
        w.setLight = [this](int slot, const ScriptLights::Desc& d) {
            if (slot < 0 || !m_lights.owns(slot, "things")) return;
            Light& l = m_app->lighting().at(slot);
            l.position = d.position;
            l.color = d.color;
            l.intensity = d.intensity;
            l.range = d.range;
        };
        w.removeLight = [this](int slot) {
            if (slot >= 0 && m_lights.owns(slot, "things")) m_lights.remove(m_app->lighting(), slot);
        };
        w.spawnModel = [this](const std::string& asset, const glm::mat4& at) -> uint32_t {
            auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
            if (!models) return 0;
            std::string why;
            const ModelModule::ModelId model = loadAsset(asset, &why);
            if (!model) {
                log::get(name())->warn("thing: model part: {}", why);
                return 0;
            }
            return models->spawn(model, at);
        };
        w.updateModel = [this](uint32_t inst, const glm::mat4& at, bool visible, const glm::vec3& tint) {
            if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) {
                models->setTransform(inst, at);
                models->setVisible(inst, visible);
                models->setTint(inst, tint);
            }
        };
        w.removeModel = [this](uint32_t inst) {
            if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->remove(inst);
        };
#if KHY_ENABLE_JOLT
        if (auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr) {
            w.addBody = [rbm](const ScriptParts::World::Body& b) -> uint32_t {
                RigidWorld::BodyDesc d;
                const glm::vec3 size = glm::max(b.size, glm::vec3(0.02f));
                if (b.shape == "sphere") {
                    d.shape = RigidWorld::Shape::Sphere;
                    d.radius = size.x;
                } else if (b.shape == "capsule") {
                    d.shape = RigidWorld::Shape::Capsule;
                    d.radius = size.x;
                    d.halfHeight = std::max(0.01f, size.y * 0.5f - size.x);
                } else {
                    d.halfExtents = size * 0.5f;
                }
                d.position = b.pos;
                d.rotation = glm::angleAxis(glm::radians(b.yawDegrees), glm::vec3(0, 1, 0));
                if (b.isStatic) d.motion = RigidWorld::Motion::Static;
                else d.mass = b.mass;
                const RigidWorld::BodyId id = rbm->world().add(d);
                return id == RigidWorld::kNoBody ? 0u : uint32_t(id) + 1u; // +1: 0 means no body here
            };
            w.moveBody = [rbm](uint32_t id, const ScriptParts::World::Body& b) {
                rbm->world().setTransform(RigidWorld::BodyId(id - 1u), b.pos, glm::angleAxis(glm::radians(b.yawDegrees), glm::vec3(0, 1, 0)));
            };
            w.removeBody = [rbm](uint32_t id) { rbm->world().remove(RigidWorld::BodyId(id - 1u)); };
        }
#endif
        m_things.attach(std::move(w));
        if (std::string why; !m_things.load(m_dir + "/things.json", &why)) log::get(name())->warn("things not loaded: {}", why);
        else if (m_things.store().size() > 0) log::get(name())->info("things from {}/things.json: {}", m_dir, m_things.store().size());
    }
    bindLevelLua(*m_vm, [this] { return gameFolder(); }, [this](const std::string& file) { // blockout.* (khy/ScriptLevel.h, docs/LEVEL.md)
        std::error_code ec;
        if (!m_levelsRead.count(file)) m_levelsRead[file] = std::filesystem::last_write_time(file, ec);
    });
    m_world.bind(*m_vm);
    m_world.setHlodHooks(
        [this](const std::string& file) -> uint32_t { // a far stand-in goes up where it was baked (its vertices are in world coordinates)
            auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
            if (!models) return 0;
            const ModelModule::ModelId id = loadAsset(file);
            return id ? models->spawn(id, glm::mat4(1.0f)) : 0;
        },
        [this](uint32_t instance) {
            if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->remove(instance);
        });
    m_weather.attach(&app.lighting());
    m_weather.setQuality(&app.weatherQuality());
    m_weather.setSkyQuality(&app.skyQuality());
    m_weather.wantsCloudVolume = [&app] { app.prepareVolumetricClouds(); };
    m_weather.precipitation = [this](const std::string& family, const std::string& effect, int count, const glm::vec3& position, float floor, float density) {
        WeatherStream& st = m_weatherStreams[family];
        ParticleLibrary& lib = fxLibrary();
        ParticleLibrary::Spot spot;
        spot.position = position;
        spot.floor = floor;
        spot.rate = density;
        if (st.effect != effect || static_cast<int>(st.ids.size()) != count) { // a different effect or amount: start over
            for (uint32_t id : st.ids) lib.stop(id);
            st.ids.clear();
            st.effect = effect;
            for (int i = 0; i < count; ++i)
                if (const ParticleLibrary::EmitterId id = lib.start(effect, spot)) st.ids.push_back(id);
        } else {
            for (uint32_t id : st.ids) lib.move(id, spot);
        }
    };
    m_weather.wind = [this](const glm::vec3& w) {
        m_fxWind = w;
        if (auto* models = m_app->getModule<ModelModule>()) models->setWind(w); // foliage sways with it (ENG-F79)
    };
    m_weather.bind(*m_vm);
    m_wfc.bind(*m_vm); // wfc.*: Wave Function Collapse (docs/WFC.md)
    m_gen.bind(*m_vm); // gen.*: world generators (docs/WORLD_GENERATORS.md)
    housekit::bindLua(*m_vm, [this] { return projectFolder(); }, [this] { return gameFolder(); }); // house.plan (khy/HouseKit.h, G433)
    bindSplineLua(*m_vm, [this] { return scenePathsFile(projectFolder(), m_placed.scene); }); // spline.* (khy/Spline.h, G781)
    // combat.*: melee fighters; weapons from the game's combat/ folder, then the engine's (assets/combat).
    m_combat.setFolders({ std::filesystem::path(gameFolder()) / "combat", std::filesystem::path("combat"), std::filesystem::path("assets") / "combat" });
    m_combat.bind(*m_vm, [this]() { return m_app ? m_app->getModule<ModelModule>() : nullptr; });
    // Task 202b: a wielded item's own grab point (the editor's Interactions) says where the hand holds it.
    m_combat.setGrabLookup([this](uint32_t item, glm::mat4& frame, float& radius) {
        const interact::Entry* e = interactionsOf(static_cast<ModelModule::InstanceId>(item));
        const interact::Shape* grab = e ? e->firstOf(interact::ShapeKind::Grab) : nullptr;
        if (!grab) return false;
        frame = grab->local();
        if (grab->halfSize.x > 0.0f) radius = grab->halfSize.x;
        return true;
    });
    // ragdoll.*: powered ragdolls (task 196) on whichever physics offers them (Jolt: RigidBodyModule).
    m_ragdolls.setFolders({ std::filesystem::path(gameFolder()) / "ragdoll", std::filesystem::path("ragdoll"), std::filesystem::path("assets") / "ragdoll" });
    m_ragdolls.bind(*m_vm, [this]() { return m_app ? m_app->getModule<ModelModule>() : nullptr; },
                    [this]() { return m_app ? bestRagdollPhysics(m_app->findCapability<IRagdollPhysics>()) : nullptr; });
    // Packs (ENG-G14): mods/ and dlc/ next to the scripts folder.
    m_mods.scan(std::filesystem::absolute(std::filesystem::path(m_dir)).parent_path());
}

namespace {
// G376: the first load's split (scripts started line): load screen frames between scripts, and runFile calls.
double g_startLoadFramesMs = 0.0, g_startRunMs = 0.0;
}

// The scripts run once every module has started up: the game's own modules
// add their Lua functions (player.*, view.*) in their init(), after this one's.
void ScriptModule::afterInit(Application& /*app*/) {
    noteDataFiles();
    const auto started = std::chrono::steady_clock::now();
    if (m_vm) m_vm->timeEngineCalls(true);
    scanFolder(false);
    if (m_vm) m_vm->timeEngineCalls(false);
    // KHY_PIECES_AHEAD=0 / KHY_TERRAIN_AHEAD=0: the old way (on the first frame), for a before/after on one build.
    const auto ahead = [](const char* name) { const char* v = std::getenv(name); return !(v && std::string(v) == "0"); };
    if (m_rigidBreakables && ahead("KHY_PIECES_AHEAD")) {
        // The pictures the pieces wear, behind the load screen too (PC n128 KD meteor: Breakables.textureLoad was 2.0 s
        // of the first frame): decoded on workers (khy/TexturePrefetch.h) while the looks are found, then sent to the
        // GPU here, from the far end of the list while the workers take the near end.
        std::vector<std::string> pictures = m_rigidBreakables->pictures();
        queuePiecePictures(true); // most were queued as their scripts ran: only the rest here
        m_rigidBreakables->prepareMeshes(); // the pieces' looks behind the load screen (G474)
        {
            KHY_PROFILE_SCOPE("Breakables.texturesAhead");
            if (m_rigidBreakables->textureFound)
                for (auto it = pictures.rbegin(); it != pictures.rend(); ++it) m_rigidBreakables->textureFound(*it);
        }
        log::get(name())->info("{} picture(s) of breakable pieces loaded behind the load screen", pictures.size());
    }
    // The terrain's first update (its look's shaders and pictures, every chunk's mesh) behind the load screen too, not
    // on the first frame played (G476: 1.47 s of KD's first frame on the PC).
    if (m_terrain && ahead("KHY_TERRAIN_AHEAD")) {
        KHY_PROFILE_SCOPE("Scripts.terrainFirstUpdate");
        m_terrain->update(0.0f, shownCamera().position);
    }
    log::get(name())->info("{} script(s) from '{}'", m_files.size(), m_dir);
    // G376: which scripts the start waits on (each one's own code plus the engine calls it makes while loading).
    if (m_vm) {
        std::vector<std::pair<double, std::string>> slow;
        for (const auto& [file, seconds] : m_vm->cpuTimes()) slow.emplace_back(seconds, file);
        std::sort(slow.begin(), slow.end(), std::greater<>());
        double sum = 0.0;
        for (const auto& [seconds, file] : slow) sum += seconds;
        std::string top;
        for (size_t i = 0; i < slow.size() && i < 10; ++i)
            top += fmt::format("{}{} {:.0f}", i ? ", " : "", std::filesystem::path(slow[i].second).filename().string(), slow[i].first * 1000.0);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        log::get(name())->info("scripts started in {:.0f} ms: running files {:.0f} ({:.0f} counted per script), load screen frames {:.0f}, "
                               "the rest {:.0f}; slowest (ms): {}",
                               ms, g_startRunMs, sum * 1000.0, g_startLoadFramesMs, ms - g_startRunMs - g_startLoadFramesMs, top);
        // ...and which engine calls inside those scripts the time goes to.
        std::string calls;
        double callSum = 0.0;
        const auto callTimes = m_vm->engineCallTimes();
        for (const auto& t : callTimes) callSum += t.seconds;
        for (size_t i = 0; i < callTimes.size() && i < 12; ++i)
            calls += fmt::format("{}{} {:.0f} ({}x)", i ? ", " : "", callTimes[i].name, callTimes[i].seconds * 1000.0, callTimes[i].calls);
        log::get(name())->info("scripts started: engine calls took {:.0f} ms; slowest (ms): {}", callSum * 1000.0, calls);
    }
}

void ScriptModule::noteDataFiles() {
    std::error_code ec;
    m_placedMtime = std::filesystem::last_write_time(EditorOverrides::fileIn(editsDir()), ec);
    m_thingsMtime = std::filesystem::last_write_time(m_dir + "/things.json", ec);
}

bool ScriptModule::saveThings(std::string* error) {
    const bool ok = m_things.save(m_dir + "/things.json", error);
    noteDataFiles();
    return ok;
}

// The scene file or things.json changed on disk (edited by hand, a merge, another tool): use what it holds now.
void ScriptModule::reloadChangedData() {
    watchPages();
    std::error_code ec;
    const auto things = std::filesystem::last_write_time(m_dir + "/things.json", ec);
    if (!ec && things != m_thingsMtime) {
        m_thingsMtime = things;
        std::string why;
        if (m_things.reloadFile(m_dir + "/things.json", &why)) log::get(name())->info("things.json reloaded: {} thing(s)", m_things.store().size());
        else log::get(name())->warn("things.json changed but not used: {}", why);
    }
    const auto placed = std::filesystem::last_write_time(EditorOverrides::fileIn(editsDir()), ec);
    if (!ec && placed != m_placedMtime) {
        m_placedMtime = placed;
        EditorOverrides fresh;
        std::string why;
        if (!fresh.load(EditorOverrides::fileIn(editsDir()), &why)) {
            log::get(name())->warn("scene file changed but not used: {}", why);
            return;
        }
        std::vector<std::string> before; // the editor-placed things that stood until now
        before.reserve(m_placed.added.size());
        for (const auto& [key, asset] : m_placed.added) before.push_back(key);
        // A scene is open: its things are in its own file, not this one, so they stay as they stand.
        if (!fresh.scene.empty() && fresh.scene == m_placed.scene) {
            // The file's own editor-placed things are the no-scene world's: aside, not in this scene.
            EditorOverrides noScene;
            takeEditorKeyed(fresh, noScene, true);
            m_noScene = std::move(noScene);
            for (const auto& [key, asset] : m_placed.added)
                if (isEditorKey(key)) fresh.added[key] = asset;
            for (const auto& [key, p] : m_placed.models)
                if (isEditorKey(key)) fresh.models[key] = p;
            for (auto [from, to] : { std::pair{ &m_placed.groups, &fresh.groups }, { &m_placed.names, &fresh.names }, { &m_placed.ids, &fresh.ids },
                                     { &m_placed.textures, &fresh.textures } })
                for (const auto& [key, v] : *from)
                    if (isEditorKey(key)) (*to)[key] = v;
            for (const auto& [key, v] : m_placed.paints)
                if (isEditorKey(key)) fresh.paints[key] = v;
            for (const std::string& key : m_placed.locked)
                if (isEditorKey(key)) fresh.locked.insert(key);
        } else {
            m_editorKeysNoScene = true; // the file's editor-placed things are the world's now
        }
        m_placed = std::move(fresh);
        if (m_placed.hasWires) {
            WireSet wires;
            wires.wires = m_placed.wires;
            m_wires.setWires(std::move(wires));
        }
        // The scripts put the placed models down again with the new edits.
        for (ScriptFile& f : m_files) f.ok = m_vm->reloadFile(f.path);
        // Things the file no longer has go, things it has now (a restored one) come: the History panel's Bring back and Put the project back.
        for (const std::string& key : before)
            if (!m_placed.added.count(key)) removeEditorModel(key);
        const std::map<std::string, std::string> added = m_placed.added;
        for (const auto& [key, asset] : added) {
            if (placedInstance(key)) continue;
            const auto at = m_placed.models.find(key);
            std::string addWhy;
            if (!addEditorModel(key, asset, at != m_placed.models.end() ? at->second : PlacedOverride{}, &addWhy))
                log::get(name())->warn("editor-placed model {} ({}) not placed: {}", key, asset, addWhy);
        }
        // A thing the file still has but with other edits (History's "Put back as it was" after a move) moves to them now.
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) {
            for (const auto& [key, p] : m_placed.models) {
                const ModelModule::InstanceId inst = placedInstance(key);
                if (!inst) continue;
                models->setTransform(inst, composePlacement(p));
                models->setTint(inst, p.tint);
                models->setVisible(inst, p.visible);
            }
        }
        log::get(name())->info("scene file reloaded: {} placed model(s), {} wire(s)", m_placed.models.size(), m_placed.wires.size());
    }
    // A data file a script loaded (data.load) changed: its table takes the new contents in place, then DataChanged(name).
    // The game decides what to rebuild (KD: a level restart for what its levels build from).
    if (m_dataScript)
        for (const std::string& changed : m_dataScript->sync()) log::get(name())->info("data/{} changed: its table is up to date", changed);
    // A level a script built from was saved (the editor's Level panel): the scripts build it again (Chaos Buddies gap 11).
    for (auto& [file, when] : m_levelsRead) {
        const auto now = std::filesystem::last_write_time(file, ec);
        if (ec || now == when) continue;
        when = now;
        for (ScriptFile& f : m_files) f.ok = m_vm->reloadFile(f.path);
        log::get(name())->info("level {} changed: the scripts built it again", std::filesystem::path(file).filename().string());
        break;
    }
}

void ScriptModule::scanFolder(bool reloadChanged) {
    std::error_code ec;
    if (reloadChanged && dev::kEnabled && m_vm) reloadChangedData();
    // name -> file: the game's scripts, then the mounted packs' (last wins).
    std::map<std::string, std::string> byName;
    if (std::filesystem::is_directory(m_dir, ec))
        for (const auto& e : std::filesystem::directory_iterator(m_dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".lua")
                byName[packs::Mount::normalize(e.path().filename().generic_string())] = e.path().generic_string();
    for (const std::string& key : m_mods.packFiles.list("scripts", ".lua"))
        if (key.find('/', 8) == std::string::npos) // scripts/x.lua only, as the game's folder
            byName[key.substr(8)] = m_mods.packFiles.resolve(key).generic_string();
    std::vector<std::string> found;
    for (const auto& [name, path] : byName)
        if (runsHere(path, m_authority)) found.push_back(path);
    if (found.empty() && !std::filesystem::is_directory(m_dir, ec)) {
        scanGraphs(reloadChanged);
        return;
    }
    std::sort(found.begin(), found.end());
    size_t done = 0;
    for (const std::string& path : found) {
        // The first load: a load screen frame between scripts, so the logo moves on (a game's scripts take seconds).
        if (!reloadChanged && m_app) {
            const auto frameFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
            m_app->reportLoading(static_cast<float>(done) / static_cast<float>(found.size()), "Scripts");
            g_startLoadFramesMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameFrom).count();
        }
        ++done;
        const auto mtime = std::filesystem::last_write_time(path, ec);
        auto it = std::find_if(m_files.begin(), m_files.end(), [&](const ScriptFile& f) { return f.path == path; });
        if (it == m_files.end()) {
            ScriptFile f{path, mtime, false};
            const auto runFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
            f.ok = m_vm->runFile(path);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - runFrom).count();
            if (!reloadChanged) g_startRunMs += ms;
            // A slow script at the start, named (load time work: which file the wait is in)
            if (ms >= 150.0)
                log::get(name())->info("{}: {:.0f} ms to load", std::filesystem::path(path).filename().string(), ms);
            m_files.push_back(f);
            checkScriptPages(path);
            if (reloadChanged) log(path, "loaded");
            else queuePiecePictures(false); // the breakables this script made: their pictures decode while the next scripts run
        } else if (dev::kEnabled && reloadChanged && mtime != it->mtime) {
            // Hot reload is a developer tool: a shipping build runs the
            // scripts it started with (khy/DevTools.h).
            it->mtime = mtime;
            it->ok = reloadKeepingStrokes(path);
            log(path, it->ok ? "reloaded" : "reload failed (see error above)");
            checkScriptPages(path);
        }
    }
    // Deleted files (or sv_ scripts once we're a client): unload them.
    for (auto it = m_files.begin(); it != m_files.end();) {
        if (std::find(found.begin(), found.end(), it->path) == found.end()) {
            m_vm->unload(it->path);
            log(it->path, "removed");
            it = m_files.erase(it);
        } else {
            ++it;
        }
    }
    scanGraphs(reloadChanged);
}

bool ScriptModule::applyMods(std::string* error) {
    m_mods.resolve();
    const bool saved = m_mods.save(error);
    scanFolder(true); // a pack turned on loads its scripts, one turned off unloads them
    return saved;
}

void ScriptModule::checkScriptPages(const std::string& scriptPath) {
    std::ifstream in(scriptPath, std::ios::binary);
    if (!in) return;
    std::stringstream ss;
    ss << in.rdbuf();
    const auto read = [this](const std::string& page) -> std::optional<std::string> {
        std::ifstream f(uiFile((std::filesystem::path(m_dir) / page).string()), std::ios::binary);
        if (!f) return std::nullopt;
        std::stringstream text;
        text << f.rdbuf();
        return text.str();
    };
    for (const uicheck::Finding& f : uicheck::ids(scriptPath, ss.str(), read)) log::get(name())->warn("{}", f.message());
}

void ScriptModule::checkPageBindings(const std::string& pagePath, const std::string& markup) {
    // A page a script loads gets no data model from the game: a binding in it never fills.
    for (const uicheck::Finding& f : uicheck::bindings(pagePath, markup)) log::get(name())->warn("{}", f.message());
}

void ScriptModule::watchPages() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return;
    namespace fs = std::filesystem;
    std::vector<std::string> seen;
    bool stylesChanged = false;
    std::vector<std::string> pagesChanged;
    auto mtimeOf = [](const fs::path& p, fs::file_time_type& out) {
        std::error_code ec;
        out = fs::last_write_time(p, ec);
        return !ec;
    };
    for (const Document& d : m_documents) {
        if (!d.doc) continue;
        const fs::path page = d.doc.source();
        std::error_code ec;
        const std::string key = fs::weakly_canonical(page, ec).generic_string();
        if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
        seen.push_back(key);
        fs::file_time_type now;
        if (!mtimeOf(page, now)) continue;
        if (auto it = m_pageMtimes.find(key); it == m_pageMtimes.end()) m_pageMtimes[key] = now;
        else if (it->second != now) {
            it->second = now;
            pagesChanged.push_back(page.generic_string());
        }
        std::ifstream in(page, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        for (const std::string& sheet : uicheck::styleSheetsOf(text.str())) {
            const fs::path file = fs::path(uiFile((page.parent_path() / sheet).string()));
            const std::string sk = fs::weakly_canonical(file, ec).generic_string();
            if (sk.empty() || std::find(seen.begin(), seen.end(), sk) != seen.end()) continue;
            seen.push_back(sk);
            fs::file_time_type sn;
            if (!mtimeOf(file, sn)) continue;
            if (auto it = m_pageMtimes.find(sk); it == m_pageMtimes.end()) m_pageMtimes[sk] = sn;
            else if (it->second != sn) {
                it->second = sn;
                stylesChanged = true;
                log(file.generic_string(), "style sheet saved: every page reads its styles again");
            }
        }
    }
    if (stylesChanged) ui->reloadStyleSheets();
    for (const std::string& page : pagesChanged) reloadScriptsShowing(page);
}

int ScriptModule::reloadScriptsShowing(const std::string& rmlFile) {
    std::error_code ec;
    const std::filesystem::path want = std::filesystem::weakly_canonical(rmlFile, ec);
    std::vector<std::string> sources;
    for (const Document& d : m_documents) {
        if (!d.doc) continue;
        std::error_code e2;
        if (std::filesystem::weakly_canonical(std::filesystem::path(d.doc.source()), e2) != want) continue;
        if (std::find(sources.begin(), sources.end(), d.source) == sources.end()) sources.push_back(d.source);
    }
    if (!sources.empty()) { // the watcher must not run them again for the same save
        std::filesystem::file_time_type now = std::filesystem::last_write_time(want, ec);
        if (!ec) m_pageMtimes[want.generic_string()] = now;
    }
    for (const std::string& src : sources) {
        const bool ok = m_vm->reloadFile(src);
        for (ScriptFile& f : m_files)
            if (f.path == src) f.ok = ok;
        log(src, ok ? "reloaded (its page " + std::filesystem::path(rmlFile).filename().string() + " was saved)" : "reload failed (see error above)");
    }
    return static_cast<int>(sources.size());
}

bool ScriptModule::reloadKeepingStrokes(const std::string& path) {
    const auto run = [&] { return m_vm->reloadFile(path); };
    return m_terrain && m_terrain->strokesOwner() == path ? m_terrain->remake(run) : run();
}

void ScriptModule::reloadAll() {
    if (m_dataScript) m_dataScript->forget(); // a new round reads its data files afresh (data.load)
    for (ScriptFile& f : m_files) f.ok = m_vm->reloadFile(f.path);
}

std::vector<ScriptModule::ScriptSummary> ScriptModule::scriptSummaries() const {
    std::vector<ScriptSummary> out;
    out.reserve(m_files.size());
    for (const ScriptFile& f : m_files) {
        ScriptSummary s;
        s.path = f.path;
        s.ok = f.ok;
        for (const ModelInstance& m : m_models) s.models += m.source == f.path ? 1u : 0u;
        for (const PlacedLight& l : m_placedLights) s.lights += l.source == f.path ? 1u : 0u;
        for (const Body& b : m_bodies) s.bodies += b.source == f.path ? 1u : 0u;
        for (const Sound& snd : m_sounds) s.sounds += snd.source == f.path ? 1u : 0u;
        s.emitters = m_fx.count(f.path);
        if (auto it = m_cpuMs.find(f.path); it != m_cpuMs.end()) s.cpuMs = it->second;
        out.push_back(std::move(s));
    }
    return out;
}

std::string ScriptModule::soundOwner(uint32_t voice) const {
    for (const Sound& snd : m_sounds)
        if (snd.voice == voice) return snd.source;
    return {};
}

void ScriptModule::bindOptions(ScriptVM& vm) {
    // khy.option(name) -> the text of KHY_OPTION_<NAME> or nil: a run's own switches for a game's
    // scripts (tests, benchmarks, comparisons; docs/TEST_HARNESS.md). Developer builds only.
    vm.registerFunction("khy", "option", [](lua_State* L) {
        std::string var = "KHY_OPTION_";
        for (const char* c = luaL_checkstring(L, 1); *c; ++c) {
            const unsigned char u = static_cast<unsigned char>(*c);
            if (!std::isalnum(u) && u != '_') return luaL_error(L, "khy.option: a name of letters, digits and _ please, got '%s'", lua_tostring(L, 1));
            var += static_cast<char>(std::toupper(u));
        }
        const char* v = dev::env(var.c_str());
        if (v && *v) lua_pushstring(L, v);
        else lua_pushnil(L);
        return 1;
    });
    // khy.proofRun() -> true in a test or filming run (dev::proofRun: a scenario, an input tape, shots, a quit frame,
    // KHY_SKIP_INTRO or KHY_OPTION_PROOF): a game skips its story intro then (G654, Kees 13 Dec: a wake-up intro teleported
    // him into other tests). Always false in shipping builds.
    vm.registerFunction("khy", "proofRun", [](lua_State* L) {
        lua_pushboolean(L, dev::proofRun() ? 1 : 0);
        return 1;
    });
}

// A game's rounds, for every game (Chaos Buddies' cb.restart, cb.match and cb.setup made the engine's; CB's own names
// stay as aliases, games/chaos_buddies/src/ChaosData.cpp).
void ScriptModule::bindGameData(ScriptVM& vm) {
    // khy.restart(): a new round; every script loads again at the start of the next frame
    vm.registerFunction("khy", "restart", [this](lua_State*) {
        requestRestart();
        return 0;
    });
    // khy.restarts() -> how many restarts so far (0 in the first round)
    vm.registerFunction("khy", "restarts", [this](lua_State* L) {
        lua_pushinteger(L, m_restarts);
        return 1;
    });
    // khy.keep(table) keeps a plain table across restarts; khy.keep() reads it back (an empty table before any)
    vm.registerFunction("khy", "keep", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            m_kept = ScriptVM::toJson(L, 1).dump();
            return 0;
        }
        const nlohmann::json j = m_kept.empty() ? nlohmann::json::object() : nlohmann::json::parse(m_kept, nullptr, false);
        ScriptVM::pushJson(L, j.is_object() ? j : nlohmann::json::object());
        return 1;
    });
}

// console.*: the developer console's Lua side (khy/ScriptConsole.h).
// console.* only in developer builds: a shipping game's scripts see console == nil (and the console's code is not in it,
// tools/ci/check_no_dev_tools.py).
void ScriptModule::bindConsole() {
    if constexpr (dev::kEnabled) bindDevConsole(*m_vm, DevConsole::get());
}

void ScriptModule::bindAll() {
    ScriptVM& vm = *m_vm;
    Application* app = m_app;

    vm.registerFunction("khy", "log", [this](lua_State* L) {
        std::string out;
        for (int i = 1; i <= lua_gettop(L); ++i) {
            if (i > 1) out += ' ';
            out += luaL_tolstring(L, i, nullptr);
            lua_pop(L, 1);
        }
        log(m_vm->currentSource(), out);
        return 0;
    });
    vm.registerFunction("khy", "time", [this](lua_State* L) { lua_pushnumber(L, m_time); return 1; });
    // khy.clockMs() -> wall-clock milliseconds (steady clock, any start), to time work inside one frame: khy.time stays
    // still inside a frame and scripts have no os.clock (row 163: a scene's stage times all read 0 ms).
    vm.registerFunction("khy", "clockMs", [](lua_State* L) {
        lua_pushnumber(L, std::chrono::duration<lua_Number, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count());
        return 1;
    });
    // khy.timeScale([scale]) -> the game's speed against the wall clock (1 normal, 0.25 slow motion); with a number it sets it (0.05..4).
    vm.registerFunction("khy", "timeScale", [app](lua_State* L) {
        if (app && lua_gettop(L) >= 1 && !lua_isnil(L, 1)) app->setTimeScale(std::clamp(static_cast<float>(luaL_checknumber(L, 1)), 0.05f, 4.0f));
        lua_pushnumber(L, app ? static_cast<lua_Number>(app->timeScale()) : 1.0);
        return 1;
    });
    vm.registerFunction("khy", "dt", [this](lua_State* L) { lua_pushnumber(L, static_cast<lua_Number>(m_dt)); return 1; });
    bindConsole();
    // khy.gameName() -> this game's own name: its game.json "title", else its folder's name. For headings and screens that
    // must say the player's game, not the program it runs in.
    vm.registerFunction("khy", "gameName", [this](lua_State* L) {
        std::string name = currentProjectManifest(gameFolder()).title;
        if (name.empty()) name = std::filesystem::path(projectFolder()).filename().string();
        lua_pushstring(L, name.c_str());
        return 1;
    });
    // khy.exported() -> true in a game made with File > Export Game, so a script keeps notes meant for the maker off a
    // player's screen.
    vm.registerFunction("khy", "exported", [](lua_State* L) {
        lua_pushboolean(L, isExportedGame() ? 1 : 0);
        return 1;
    });
    bindOptions(vm);
    bindGameData(vm);
    // khy.quit(): closes the game after this frame (the end of a tour, a test or a benchmark run that
    // has seen what it came for; task 165b). Developer builds only, as khy.option: a shipped game
    // quits from its menu.
    if constexpr (dev::kEnabled) {
        vm.registerFunction("khy", "quit", [app](lua_State*) {
            app->window().requestClose();
            return 0;
        });
    }

    bindCamera(); // camera.*: ScriptCamera.cpp
    bindImpact(); // impact.*: ScriptImpact.cpp
    bindNesting(); // nesting and scene cameras: ScriptNesting.cpp
    bindProfile(*m_vm); // profile.*: ScriptProfile.cpp
    bindLocale(); // loc.*, subtitles.*, accessibility.*: ScriptLocale.cpp
    bindSettings(); // settings.*: ScriptSettings.cpp

    // mood.*: the sky, sun, fog and look (khy/Mood.h, docs/MOODS.md).
    vm.registerFunction("mood", "set", [app](lua_State* L) {
        std::string error;
        if (app->setMood(luaL_checkstring(L, 1), &error)) {
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        lua_pushstring(L, error.c_str());
        return 2;
    });
    vm.registerFunction("mood", "current", [app](lua_State* L) { lua_pushstring(L, app->mood().name.c_str()); return 1; });
    vm.registerFunction("mood", "list", [](lua_State* L) {
        const std::vector<std::string> names = listMoods();
        lua_createtable(L, static_cast<int>(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });

    // light.*: lamps a script places, khy/ScriptLights.h: free slots of Lighting::lights after the sun, taken back when the script goes
    // light.point{...} and light.spot{...} (G837: light.point with a cone round dir; a light.point given outer is one too)
    auto placeLight = [this, app](lua_State* L, bool spot) -> int {
        luaL_checktype(L, 1, LUA_TTABLE);
        ScriptLights::Desc d;
        d.position = ScriptVM::fieldVec3(L, 1, "pos", d.position);
        d.direction = ScriptVM::fieldVec3(L, 1, "dir", d.direction);
        d.spotInner = ScriptVM::fieldNumber(L, 1, "inner", spot ? 25.0f : 0.0f);
        d.spotOuter = ScriptVM::fieldNumber(L, 1, "outer", spot ? 35.0f : 0.0f);
        d.color = ScriptVM::fieldVec3(L, 1, "color", d.color);
        d.intensity = ScriptVM::fieldNumber(L, 1, "intensity", d.intensity);
        d.range = ScriptVM::fieldNumber(L, 1, "range", d.range);
        d.shadows = ScriptVM::fieldBool(L, 1, "shadows", d.shadows);
        d.rays = ScriptVM::fieldBool(L, 1, "rays", d.rays);
        d.inverseSquare = ScriptVM::fieldBool(L, 1, "inverseSquare", d.inverseSquare);
        // Its stable key for the editor; an edit saved for it wins over the script's numbers.
        const std::string src = m_vm->currentSource();
        const std::string file = std::filesystem::path(src).filename().string();
        const std::string key = file + " light#" + std::to_string(++m_lightCount[src]);
        const glm::vec3 scriptAt = d.position; // G899: its bake key's place is the script's own, not an edit's
        if (auto edit = m_placed.lights.find(key); edit != m_placed.lights.end()) {
            d.position = edit->second.position;
            d.color = edit->second.color;
            d.intensity = edit->second.intensity;
            d.range = edit->second.range;
            if (edit->second.spotOuter > 0.0f) { // G837: a cone set in the editor
                d.direction = edit->second.travels;
                d.spotInner = edit->second.spotInner;
                d.spotOuter = edit->second.spotOuter;
            }
            if (edit->second.shadows) d.shadows = *edit->second.shadows; // G837 step 2: shadows set in the editor
        }
        const int slot = m_lights.add(app->lighting(), src, d);
        if (slot >= 0) {
            PlacedLight placed{ slot, src, key };
            placed.at = scriptAt;
            placed.group = ScriptVM::fieldString(L, 1, "group", ""); // filed with models of that group (models.spawn's group)
            // G899: moved into the scene (Move into Scene): the scene's light copy shines, this one keeps its slot, off
            placed.baked = !m_placed.bakedLights.empty() && m_placed.bakedLights.count(bakedLightKey(file, scriptAt)) != 0;
            m_placedLights.push_back(placed);
            if (auto edit = m_placed.lights.find(key); edit != m_placed.lights.end() && edit->second.shadows && slot < Lighting::kMaxLights)
                app->lighting().at(slot).shadowRange = edit->second.shadowRange; // the reach set with them
            if (auto edit = m_placed.lights.find(key); edit != m_placed.lights.end() && !edit->second.visible) app->lighting().at(slot).enabled = false;
            if (placed.baked) app->lighting().at(slot).enabled = false;
        }
        if (slot < 0) {
            lua_pushnil(L);
            lua_pushfstring(L, "all %d key lights are in use (a light without shadows can still be added: %d more)", Lighting::kMaxLights,
                            static_cast<int>(Lighting::kMaxManyLights));
            return 2;
        }
        lua_pushinteger(L, slot);
        return 1;
    };
    vm.registerFunction("light", "point", [placeLight](lua_State* L) { return placeLight(L, false); });
    vm.registerFunction("light", "spot", [placeLight](lua_State* L) { return placeLight(L, true); });
    auto ownLight = [this](lua_State* L, const char* what) -> int {
        const int slot = static_cast<int>(luaL_checkinteger(L, 1));
        if (!m_lights.owns(slot, m_vm->currentSource())) khy::luaError(L, "%s: %d is not a light this script placed", what, slot);
        return slot;
    };
    // G899: a light its script moves or changes is driven (Move into Scene leaves it); one moved into the scene stays off.
    auto driveLight = [this](int slot) -> const PlacedLight* {
        for (PlacedLight& p : m_placedLights)
            if (p.slot == slot) {
                p.driven = true;
                return &p;
            }
        return nullptr;
    };
    vm.registerFunction("light", "move", [app, ownLight, driveLight](lua_State* L) {
        const int slot = ownLight(L, "light.move");
        driveLight(slot);
        app->lighting().at(slot).position = ScriptVM::toVec3(L, 2);
        return 0;
    });
    vm.registerFunction("light", "set", [app, ownLight, driveLight](lua_State* L) {
        const int slot = ownLight(L, "light.set");
        const PlacedLight* placed = driveLight(slot);
        Light& l = app->lighting().at(slot);
        luaL_checktype(L, 2, LUA_TTABLE);
        l.color = ScriptVM::fieldVec3(L, 2, "color", l.color);
        l.intensity = ScriptVM::fieldNumber(L, 2, "intensity", l.intensity);
        l.range = ScriptVM::fieldNumber(L, 2, "range", l.range);
        l.castsShadows = ScriptVM::fieldBool(L, 2, "shadows", l.castsShadows);
        l.rayShadows = ScriptVM::fieldBool(L, 2, "rays", l.rayShadows);
        l.inverseSquare = ScriptVM::fieldBool(L, 2, "inverseSquare", l.inverseSquare);
        l.direction = ScriptVM::fieldVec3(L, 2, "dir", l.direction); // G837: a spot's cone (outer 0: a point light again)
        l.spotInner = ScriptVM::fieldNumber(L, 2, "inner", l.spotInner);
        l.spotOuter = ScriptVM::fieldNumber(L, 2, "outer", l.spotOuter);
        l.enabled = ScriptVM::fieldBool(L, 2, "on", l.enabled);
        if (placed && placed->baked) l.enabled = false; // its copy in the scene is the one that shines
        return 0;
    });
    vm.registerFunction("light", "remove", [this, app, ownLight](lua_State* L) {
        const int slot = ownLight(L, "light.remove");
        m_lights.remove(app->lighting(), slot);
        m_placedLights.erase(std::remove_if(m_placedLights.begin(), m_placedLights.end(), [slot](const PlacedLight& p) { return p.slot == slot; }), m_placedLights.end());
        return 0;
    });
    // light.flash{pos, color, intensity = 8, range = 12, seconds = 0.3} -> slot, or nil + why: a light that
    // flashes up and fades out by itself (an explosion, a muzzle, lightning); nothing to remove.
    vm.registerFunction("light", "flash", [this, app](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        ScriptLights::Desc d;
        d.position = ScriptVM::fieldVec3(L, 1, "pos", d.position);
        d.color = ScriptVM::fieldVec3(L, 1, "color", glm::vec3(1.0f, 0.85f, 0.6f));
        d.intensity = std::max(0.0f, ScriptVM::fieldNumber(L, 1, "intensity", 8.0f));
        d.range = std::max(0.1f, ScriptVM::fieldNumber(L, 1, "range", 12.0f));
        const float seconds = std::max(0.02f, ScriptVM::fieldNumber(L, 1, "seconds", 0.3f));
        const std::string src = m_vm->currentSource();
        const int slot = m_lights.add(app->lighting(), src, d);
        if (slot < 0) {
            lua_pushnil(L);
            lua_pushstring(L, "every light slot is in use");
            return 2;
        }
        m_flashes.push_back({ slot, src, d.intensity, seconds });
        lua_pushinteger(L, slot);
        return 1;
    });
    vm.registerFunction("light", "count", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(m_lights.count(m_vm->currentSource())));
        return 1;
    });

    // sign.*: signs in the world (khy/WorldSigns.h): a title and a line of text hanging at a point, facing the
    // camera, fading out with distance. sign.add{pos, title, text, reach = 18, icon, iconFont, style, overBody} -> id
    vm.registerFunction("sign", "add", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        size_t mine = 0;
        for (const auto& [id, owner] : m_signOwner) mine += owner == m_vm->currentSource();
        if (mine >= 64) return luaL_error(L, "sign.add: this script already has 64 signs");
        WorldSigns::Sign sign;
        sign.position = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        sign.title = ScriptVM::fieldString(L, 1, "title", "");
        sign.text = ScriptVM::fieldString(L, 1, "text", "");
        sign.reach = ScriptVM::fieldNumber(L, 1, "reach", 18.0f);
        sign.icon = ScriptVM::fieldString(L, 1, "icon", "");
        sign.iconFont = ScriptVM::fieldString(L, 1, "iconFont", "");
        sign.style = ScriptVM::fieldString(L, 1, "style", "");
        sign.overBody = ScriptVM::fieldBool(L, 1, "overBody", false);
        const uint32_t id = m_signs.add(std::move(sign));
        m_signOwner[id] = m_vm->currentSource();
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    auto ownSign = [this](lua_State* L, const char* what) -> uint32_t {
        const uint32_t id = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        auto it = m_signOwner.find(id);
        if (it == m_signOwner.end()) khy::luaError(L, "%s: %d is not a sign a script placed", what, int(id));
        return id;
    };
    // sign.text(id, title [, text]): what it says now
    vm.registerFunction("sign", "text", [this, ownSign](lua_State* L) {
        const uint32_t id = ownSign(L, "sign.text");
        m_signs.setText(id, luaL_checkstring(L, 2), luaL_optstring(L, 3, ""));
        return 0;
    });
    // sign.set(id, {title, text, icon, iconFont, style, reach, overBody}): changes only the fields given (CB G591: the rival's
    // skull marker changes its glyph with its mood)
    vm.registerFunction("sign", "set", [this, ownSign](lua_State* L) {
        const uint32_t id = ownSign(L, "sign.set");
        luaL_checktype(L, 2, LUA_TTABLE);
        WorldSigns::Sign* s = m_signs.edit(id);
        if (!s) return 0;
        s->title = ScriptVM::fieldString(L, 2, "title", s->title);
        s->text = ScriptVM::fieldString(L, 2, "text", s->text);
        s->icon = ScriptVM::fieldString(L, 2, "icon", s->icon);
        s->iconFont = ScriptVM::fieldString(L, 2, "iconFont", s->iconFont);
        s->style = ScriptVM::fieldString(L, 2, "style", s->style);
        s->overBody = ScriptVM::fieldBool(L, 2, "overBody", s->overBody);
        s->reach = std::clamp(ScriptVM::fieldNumber(L, 2, "reach", s->reach), 1.0f, 500.0f);
        return 0;
    });
    // sign.move(id, pos)
    vm.registerFunction("sign", "move", [this, ownSign](lua_State* L) {
        m_signs.move(ownSign(L, "sign.move"), ScriptVM::toVec3(L, 2));
        return 0;
    });
    // sign.remove(id)
    vm.registerFunction("sign", "remove", [this, ownSign](lua_State* L) {
        const uint32_t id = ownSign(L, "sign.remove");
        m_signs.remove(id);
        m_signOwner.erase(id);
        return 0;
    });
    // sign.clearTop([share]) -> share: a band at the top of the screen (0..0.5 of its height) signs fade out in, so
    // the game's top HUD stays readable (WorldSigns::setClearTop); 0 (the default) lets them go anywhere.
    vm.registerFunction("sign", "clearTop", [this](lua_State* L) {
        if (lua_isnumber(L, 1)) m_signs.setClearTop(float(lua_tonumber(L, 1)));
        lua_pushnumber(L, lua_Number(m_signs.clearTop()));
        return 1;
    });
    // sign.clearSides([left, right]) -> left, right: bands at the screen's left and right edges (0..0.4 of its width)
    // signs are pushed in past, so a HUD column there stays readable (WorldSigns::setClearSides); 0, 0 by default.
    vm.registerFunction("sign", "clearSides", [this](lua_State* L) {
        if (lua_isnumber(L, 1) || lua_isnumber(L, 2))
            m_signs.setClearSides(float(luaL_optnumber(L, 1, double(m_signs.clearLeft()))), float(luaL_optnumber(L, 2, double(m_signs.clearRight()))));
        lua_pushnumber(L, lua_Number(m_signs.clearLeft()));
        lua_pushnumber(L, lua_Number(m_signs.clearRight()));
        return 2;
    });
    // sign.clearBody(pos, height, radius): a body (the player) signs fade off where they would cover it
    // (WorldSigns::setClearBody); sign.clearBody() lets them go over it again. Call it as the body moves.
    vm.registerFunction("sign", "clearBody", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) m_signs.setClearBody(glm::vec3(0.0f), 0.0f, 0.0f);
        else m_signs.setClearBody(ScriptVM::toVec3(L, 1), float(luaL_optnumber(L, 2, 1.8)), float(luaL_optnumber(L, 3, 0.35)));
        return 0;
    });
    // sign.count() -> the signs this script placed
    vm.registerFunction("sign", "count", [this](lua_State* L) {
        lua_Integer n = 0;
        for (const auto& [id, owner] : m_signOwner) n += owner == m_vm->currentSource();
        lua_pushinteger(L, n);
        return 1;
    });

    // button.*: buttons in the world (khy/WorldButtons.h). Walk up to one
    // and press interact (E, Y on a controller): its `press` runs. The
    // prompt ("E Start target practice") shows while one is in reach.
    vm.registerFunction("button", "add", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const glm::vec3 pos = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        const float reach = ScriptVM::fieldNumber(L, 1, "reach", 2.2f);
        const std::string label = ScriptVM::fieldString(L, 1, "label", "Use");
        const std::string action = ScriptVM::fieldString(L, 1, "action", "interact");
        if (m_worldButtons.count(m_vm->currentSource()) >= 32) return luaL_error(L, "button.add: this script already has 32 buttons");
        lua_getfield(L, 1, "press");
        const int ref = lua_isfunction(L, -1) ? m_vm->ref(L, -1) : 0;
        lua_pop(L, 1);
        lua_pushinteger(L, m_worldButtons.add(m_vm->currentSource(), pos, reach, label, action, ref));
        return 1;
    });
    auto ownButton = [this](lua_State* L, const char* what) -> WorldButtons::Button& {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        WorldButtons::Button* b = m_worldButtons.find(id);
        if (!b || b->owner != m_vm->currentSource()) khy::luaError(L, "%s: %d is not a button this script placed", what, id);
        return *b;
    };
    vm.registerFunction("button", "label", [ownButton](lua_State* L) {
        ownButton(L, "button.label").label = luaL_checkstring(L, 2);
        return 0;
    });
    vm.registerFunction("button", "enabled", [ownButton](lua_State* L) {
        WorldButtons::Button& b = ownButton(L, "button.enabled");
        if (!lua_isnoneornil(L, 2)) b.enabled = lua_toboolean(L, 2) != 0;
        lua_pushboolean(L, b.enabled);
        return 1;
    });
    // button.prompt(id, on?) -> shown: whether the "E ..." line shows while it is in reach; off when the script
    // says it itself (callout.show). The button works the same.
    vm.registerFunction("button", "prompt", [ownButton](lua_State* L) {
        WorldButtons::Button& b = ownButton(L, "button.prompt");
        if (!lua_isnoneornil(L, 2)) b.prompt = lua_toboolean(L, 2) != 0;
        lua_pushboolean(L, b.prompt);
        return 1;
    });
    vm.registerFunction("button", "move", [ownButton](lua_State* L) {
        ownButton(L, "button.move").position = ScriptVM::toVec3(L, 2);
        return 0;
    });
    vm.registerFunction("button", "remove", [this, ownButton](lua_State* L) {
        WorldButtons::Button& b = ownButton(L, "button.remove");
        if (b.callback) m_vm->unref(b.callback);
        m_worldButtons.remove(b.id);
        return 0;
    });
    // The button in reach now (any script's), or nil.
    vm.registerFunction("button", "near", [this](lua_State* L) {
        if (m_buttonFocus) lua_pushinteger(L, m_buttonFocus);
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("button", "count", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(m_worldButtons.count(m_vm->currentSource())));
        return 1;
    });

    // decal.*: marks laid onto surfaces (ENG-F12, khy/Decals.h, docs/DECALS.md)
    vm.registerFunction("decal", "place", [this](lua_State* L) {
        Decal d;
        d.texture = decalTexturePath(luaL_checkstring(L, 1));
        d.position = ScriptVM::toVec3(L, 2);
        d.normal = ScriptVM::fieldVec3(L, 3, "normal", d.normal);
        d.size = ScriptVM::fieldNumber(L, 3, "size", d.size);
        d.depth = ScriptVM::fieldNumber(L, 3, "depth", d.depth);
        d.angle = ScriptVM::fieldNumber(L, 3, "angle", d.angle);
        d.color = ScriptVM::fieldVec3(L, 3, "color", d.color);
        d.opacity = ScriptVM::fieldNumber(L, 3, "opacity", d.opacity);
        d.roughness = ScriptVM::fieldNumber(L, 3, "roughness", d.roughness);
        d.life = ScriptVM::fieldNumber(L, 3, "life", d.life);
        d.fade = ScriptVM::fieldNumber(L, 3, "fade", d.fade);
        const DecalId id = m_app->placeDecal(d);
        if (!id) {
            lua_pushnil(L);
            if (m_app->glTier()) lua_pushstring(L, "decals need the Vulkan renderer (this one is OpenGL)");
            else lua_pushfstring(L, "no decal texture '%s' (a built-in, or assets/decals/<name>.png in the game's folder or the packs)", luaL_checkstring(L, 1));
            return 2;
        }
        lua_pushinteger(L, static_cast<lua_Integer>(id));
        return 1;
    });
    // decal.prepare(name, ...) -> how many are ready: the decal textures, and each named one's layer, made now
    // (while the game loads). Both are made on first use otherwise, each waiting for the GPU inside that frame:
    // the world builder's first fill was 53 ms with its first scorch mark (task 162f). Making a layer is what
    // placing its first decal does, so one is placed out of sight and taken away again.
    vm.registerFunction("decal", "prepare", [this](lua_State* L) {
        m_app->prepareDecals();
        int ready = 0;
        for (int i = 1, n = lua_gettop(L); i <= n; ++i) {
            Decal d;
            d.texture = decalTexturePath(luaL_checkstring(L, i));
            d.position = glm::vec3(0.0f, -1.0e6f, 0.0f);
            d.opacity = 0.0f;
            if (m_app->decalCount() >= DecalSet::kMax) break; // a full set would drop its oldest real decal for this
            if (const DecalId id = m_app->placeDecal(d)) {
                m_app->removeDecal(id);
                ++ready;
            }
        }
        lua_pushinteger(L, ready);
        return 1;
    });
    vm.registerFunction("decal", "remove", [this](lua_State* L) {
        lua_pushboolean(L, m_app->removeDecal(static_cast<DecalId>(luaL_checkinteger(L, 1))));
        return 1;
    });
    vm.registerFunction("decal", "clear", [this](lua_State*) {
        m_app->clearDecals();
        return 0;
    });
    vm.registerFunction("decal", "count", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(m_app->decalCount()));
        return 1;
    });
    vm.registerFunction("decal", "textures", [](lua_State* L) {
        const std::vector<std::string>& names = decalBuiltIns();
        lua_createtable(L, static_cast<int>(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });

    // fx.*: particle effects by name (khy/ParticleLibrary.h, docs/PARTICLE_EFFECTS.md), made on first use;
    // emitters a script starts stop when it goes (khy/ScriptFx.h)
    auto spotAt = [](lua_State* L, int pos, int opts) {
        ParticleLibrary::Spot s;
        s.position = ScriptVM::toVec3(L, pos);
        s.normal = ScriptVM::fieldVec3(L, opts, "normal", s.normal);
        s.velocity = ScriptVM::fieldVec3(L, opts, "velocity", s.velocity);
        s.scale = ScriptVM::fieldNumber(L, opts, "scale", s.scale);
        s.floor = ScriptVM::fieldNumber(L, opts, "floor", s.floor);
        return s;
    };
    auto unknown = [](lua_State* L, const char* name) {
        lua_pushnil(L);
        lua_pushfstring(L, "no effect named '%s' (fx.names() lists them)", name);
        return 2;
    };
    vm.registerFunction("fx", "play", [this, spotAt, unknown](lua_State* L) {
        const char* name = luaL_checkstring(L, 1);
        if (!fxLibrary().play(name, spotAt(L, 2, 3))) return unknown(L, name);
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("fx", "start", [this, spotAt, unknown](lua_State* L) {
        const char* name = luaL_checkstring(L, 1);
        const ParticleLibrary::EmitterId id = fxLibrary().start(name, spotAt(L, 2, 3));
        if (!id) return unknown(L, name);
        m_fx.track(id, m_vm->currentSource());
        lua_pushinteger(L, static_cast<lua_Integer>(id));
        return 1;
    });
    auto ownFx = [this](lua_State* L, const char* what) {
        const auto id = static_cast<ParticleLibrary::EmitterId>(luaL_checkinteger(L, 1));
        if (!m_fx.owns(id, m_vm->currentSource())) khy::luaError(L, "%s: %d is not an effect this script started", what, static_cast<int>(id));
        return id;
    };
    vm.registerFunction("fx", "move", [this, spotAt, ownFx](lua_State* L) {
        const ParticleLibrary::EmitterId id = ownFx(L, "fx.move");
        fxLibrary().move(id, spotAt(L, 2, 3));
        return 0;
    });
    vm.registerFunction("fx", "stop", [this, ownFx](lua_State* L) {
        const ParticleLibrary::EmitterId id = ownFx(L, "fx.stop");
        fxLibrary().stop(id);
        m_fx.forget(id);
        return 0;
    });
    vm.registerFunction("fx", "count", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(m_fx.count(m_vm->currentSource())));
        return 1;
    });
    // fx.prepare(name, ...) -> how many of them exist: the effects (their particle pool and the built-in
    // library) are made on the first fx.* call; this makes them now, while the game loads (task 162f).
    vm.registerFunction("fx", "prepare", [this](lua_State* L) {
        ParticleLibrary& lib = fxLibrary();
        int known = 0;
        for (int i = 1, n = lua_gettop(L); i <= n; ++i) known += lib.has(luaL_checkstring(L, i)) ? 1 : 0;
        lua_pushinteger(L, known);
        return 1;
    });
    vm.registerFunction("fx", "names", [this](lua_State* L) {
        const std::vector<std::string> names = fxLibrary().names();
        lua_createtable(L, static_cast<int>(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    vm.registerFunction("fx", "define", [this](lua_State* L) {
        const char* name = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        nlohmann::json effects = nlohmann::json::object();
        effects[name] = ScriptVM::toJson(L, 2);
        std::string error;
        if (!fxLibrary().add(effects, &error)) {
            lua_pushnil(L);
            lua_pushstring(L, error.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("fx", "wind", [this](lua_State* L) {
        m_fxWind = ScriptVM::toVec3(L, 1);
        return 0;
    });
    // fx.flames{ noise, core, edge, flicker, haze, hazeSize } -> the look now (task 203,
    // khy::ParticleEffects::FlameLook): every flame's look; fields left out keep their value.
    vm.registerFunction("fx", "flames", [this](lua_State* L) {
        fxLibrary();
        ParticleEffects::FlameLook look = m_fxEffects->flameLook();
        if (lua_istable(L, 1)) {
            look.noise = ScriptVM::fieldNumber(L, 1, "noise", look.noise);
            look.core = ScriptVM::fieldNumber(L, 1, "core", look.core);
            look.edge = ScriptVM::fieldNumber(L, 1, "edge", look.edge);
            look.flicker = ScriptVM::fieldNumber(L, 1, "flicker", look.flicker);
            look.haze = ScriptVM::fieldNumber(L, 1, "haze", look.haze);
            look.hazeSize = ScriptVM::fieldNumber(L, 1, "hazeSize", look.hazeSize);
            m_fxEffects->setFlameLook(look);
        }
        const ParticleEffects::FlameLook& now = m_fxEffects->flameLook();
        lua_createtable(L, 0, 6);
        const std::pair<const char*, float> fields[] = { { "noise", now.noise }, { "core", now.core }, { "edge", now.edge },
                                                         { "flicker", now.flicker }, { "haze", now.haze }, { "hazeSize", now.hazeSize } };
        for (const auto& [key, value] : fields) {
            lua_pushnumber(L, static_cast<lua_Number>(value));
            lua_setfield(L, -2, key);
        }
        return 1;
    });

    // input.*
    if (auto* in = app->getModule<InputModule>()) {
        vm.registerFunction("input", "define", [in](lua_State* L) {
            const std::string id = luaL_checkstring(L, 1);
            const std::string label = luaL_optstring(L, 2, id.c_str());
            InputMap& map = in->map(0);
            if (!map.action(id)) {
                map.defineAction({id, label, "Scripts", "game"});
                if (lua_isstring(L, 3)) {
                    const khy::Key sc = keyFromName(lua_tostring(L, 3));
                    if (sc == khy::Key::Unknown) return luaL_error(L, "input.define: unknown key name '%s'", lua_tostring(L, 3));
                    map.addBinding(InputModule::bind(id, InputModule::key(sc)));
                }
                // A controller button too ("a", "rb", "rt", "dpad_up"...), so
                // the action works on a pad and its prompt shows a pad glyph.
                if (lua_isstring(L, 4)) {
                    const std::string pad = lua_tostring(L, 4);
                    if (const int b = ButtonPrompts::padButtonFromName(pad); b >= 0)
                        map.addBinding(InputModule::bind(id, InputModule::pad(static_cast<khy::PadButton>(b))));
                    else if (const int a = ButtonPrompts::padAxisFromName(pad); a >= 0 && (a == khy::asInt(khy::PadAxis::LeftTrigger) || a == khy::asInt(khy::PadAxis::RightTrigger)))
                        map.addBinding(InputModule::bind(id, InputModule::padAxis(static_cast<khy::PadAxis>(a), 1)));
                    else
                        return luaL_error(L, "input.define: unknown controller button '%s' (a, b, x, y, lb, rb, lt, rt, start, back, ls, rs, dpad_up...)", pad.c_str());
                }
            }
            return 0;
        });
        // Asking about an action nobody defined never fires: say so once in Problems, with the input.define line to add.
        auto askedAbout = [this, in](lua_State* L, const char* function) {
            const std::string id = luaL_checkstring(L, 1);
            if (in->map(0).action(id) || !m_warnedActions.insert(id).second) return id;
            luaL_where(L, 1);
            const std::string where = lua_tostring(L, -1);
            lua_pop(L, 1);
            log::get(name())->warn("{}input.{}('{}'): no action '{}' is defined, so it never fires. Add input.define(\"{}\", \"{}\", \"Space\") to your script (the action, its label, a key name, and optionally a controller button).",
                                   where, function, id, id, id, id);
            return id;
        };
        // In a fixed tick (Tick), pressed is "went down since the last tick", not "went down this frame": a tick that runs less often
        // than the frames never misses a short press, and one that runs twice in a frame sees it once (G63).
        vm.registerFunction("input", "pressed", [this, in, askedAbout](lua_State* L) {
            const std::string id = askedAbout(L, "pressed");
            lua_pushboolean(L, m_inTick ? in->map(0).pressedInTick(id) : in->map(0).pressed(id));
            return 1;
        });
        vm.registerFunction("input", "held", [in, askedAbout](lua_State* L) { lua_pushboolean(L, in->map(0).held(askedAbout(L, "held"))); return 1; });
        // input.value(id, "pad"): how far the controller trigger / axis bound to it is pushed, 0..1, on its own (padDepth).
        vm.registerFunction("input", "value", [in, askedAbout](lua_State* L) {
            const auto& st = in->map(0).state(askedAbout(L, "value"));
            const char* from = luaL_optstring(L, 2, "");
            if (std::string_view(from) == "pad") lua_pushnumber(L, static_cast<lua_Number>(st.padDepth));
            else if (from[0] != '\0') khy::luaError(L, "input.value: '%s' is not a source (use \"pad\" or nothing)", from);
            else lua_pushnumber(L, static_cast<lua_Number>(st.value));
            return 1;
        });
        // input.axis(id) -> x, y: a two-way action (a stick: "move", "look") for player 1 (task 210: a door
        // held and pushed or pulled with the stick).
        vm.registerFunction("input", "axis", [in, askedAbout](lua_State* L) {
            // "raw": without the player's look speed and invert (a direction to point with, a ring menu's pick)
            const bool raw = lua_type(L, 2) == LUA_TSTRING && std::string_view(lua_tostring(L, 2)) == "raw";
            const std::string id = askedAbout(L, "axis");
            const glm::vec2 v = raw ? in->map(0).axis2Raw(id) : in->map(0).axis2(id);
            lua_pushnumber(L, static_cast<lua_Number>(v.x));
            lua_pushnumber(L, static_cast<lua_Number>(v.y));
            return 2;
        });
        // Button prompts (khy/ButtonPrompts.h): what the player is holding,
        // and pictures of the buttons to press on it.
        auto playerArg = [in](lua_State* L, int idx) {
            const int p = static_cast<int>(luaL_optinteger(L, idx, 1)) - 1;
            if (p < 0 || p >= in->players()) khy::luaError(L, "player %d: this game has %d local player(s)", p + 1, in->players());
            return p;
        };
        // Haptics (ENG-F48, docs/INPUT.md "Haptics").
        vm.registerFunction("input", "rumble", [in, playerArg](lua_State* L) {
            HapticPulse p;
            p.low = static_cast<float>(luaL_checknumber(L, 1));
            p.high = static_cast<float>(luaL_optnumber(L, 2, static_cast<lua_Number>(p.low)));
            p.seconds = static_cast<float>(luaL_optnumber(L, 3, 0.2));
            p.decay = 0.0f;
            in->haptics(playerArg(L, 4)).play(p);
            return 0;
        });
        vm.registerFunction("input", "rumbleTriggers", [in, playerArg](lua_State* L) {
            HapticPulse p;
            p.leftTrigger = static_cast<float>(luaL_checknumber(L, 1));
            p.rightTrigger = static_cast<float>(luaL_optnumber(L, 2, static_cast<lua_Number>(p.leftTrigger)));
            p.seconds = static_cast<float>(luaL_optnumber(L, 3, 0.2));
            p.decay = 0.0f;
            in->haptics(playerArg(L, 4)).play(p);
            return 0;
        });
        auto presetArg = [](lua_State* L, const char* fn, float strength) {
            const std::string name = luaL_checkstring(L, 1);
            HapticPulse p;
            if (!hapticPreset(name, strength, p)) {
                std::string names;
                for (const std::string& n : hapticPresetNames()) names += (names.empty() ? "" : ", ") + n;
                khy::luaError(L, "%s: unknown haptic '%s' (%s)", fn, name.c_str(), names.c_str());
            }
            return p;
        };
        // input.gesture(name, action): a tap, hold or swipe presses that action for a frame (ENG-F47)
        vm.registerFunction("input", "gesture", [in](lua_State* L) {
            const std::string gesture = luaL_checkstring(L, 1), action = luaL_checkstring(L, 2);
            if (!in->bindGesture(gesture, action))
                return luaL_error(L, "input.gesture: '%s' is not a gesture (tap, double_tap, long_press, swipe_up, swipe_down, swipe_left, swipe_right, two_finger_tap)",
                                  gesture.c_str());
            return 0;
        });
        // input.gestures() -> this frame's {kind=, x=, y=} (pixels), in order
        vm.registerFunction("input", "gestures", [in](lua_State* L) {
            const std::vector<TouchGesture>& gs = in->gestures();
            lua_createtable(L, static_cast<int>(gs.size()), 0);
            for (size_t i = 0; i < gs.size(); ++i) {
                lua_createtable(L, 0, 3);
                lua_pushstring(L, TouchGesture::name(gs[i].kind));
                lua_setfield(L, -2, "kind");
                lua_pushnumber(L, static_cast<lua_Number>(gs[i].pos.x));
                lua_setfield(L, -2, "x");
                lua_pushnumber(L, static_cast<lua_Number>(gs[i].pos.y));
                lua_setfield(L, -2, "y");
                lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
            }
            return 1;
        });
        vm.registerFunction("input", "haptic", [in, playerArg, presetArg](lua_State* L) {
            in->haptics(playerArg(L, 3)).play(presetArg(L, "input.haptic", static_cast<float>(luaL_optnumber(L, 2, 1.0))));
            return 0;
        });
        vm.registerFunction("input", "hapticLevel", [in, playerArg, presetArg](lua_State* L) {
            const HapticPulse shape = presetArg(L, "input.hapticLevel", 1.0f);
            in->haptics(playerArg(L, 3)).setLevel(luaL_checkstring(L, 1), static_cast<float>(luaL_checknumber(L, 2)), shape);
            return 0;
        });
        vm.registerFunction("input", "stopHaptics", [in, playerArg](lua_State* L) {
            in->haptics(playerArg(L, 1)).stop();
            return 0;
        });
        vm.registerFunction("input", "vibration", [in, playerArg](lua_State* L) {
            HapticMixer& h = in->haptics(playerArg(L, 2));
            if (lua_isnumber(L, 1)) h.setScale(static_cast<float>(lua_tonumber(L, 1)));
            lua_pushnumber(L, static_cast<lua_Number>(h.scale()));
            return 1;
        });
        // input.touchStick([n]) -> {x, up, r, reach} in the UI's dp, or nil: on-screen stick n's (0 the left one, 1 the
        // right) middle from the UI's left edge and up from its bottom, its radius, and how far from its middle it takes a
        // finger. A HUD lines its buttons up with the stick from this (CB phone HUD, Kees 2026-12-15: the stick is placed in
        // shares of the safe area's short side, the UI in dp of the whole screen's, and a phone's left inset moved both).
        vm.registerFunction("input", "touchStick", [app, in](lua_State* L) {
            const int which = static_cast<int>(luaL_optinteger(L, 1, 0));
            const auto* ui = app->getModule<UiModule>();
            const TouchControls& t = in->touch();
            if (!ui || ui->dpRatio() <= 0.0f) return 0;
            for (const TouchControl& c : t.layout()) {
                if (c.kind != TouchControl::Kind::Stick || c.stick != which) continue;
                const glm::vec2 at = t.centre(c) - ui->frameOrigin();
                const float dp = ui->dpRatio();
                lua_createtable(L, 0, 4);
                lua_pushnumber(L, static_cast<lua_Number>(at.x / dp));
                lua_setfield(L, -2, "x");
                lua_pushnumber(L, static_cast<lua_Number>((ui->contextSize().y - at.y) / dp));
                lua_setfield(L, -2, "up");
                lua_pushnumber(L, static_cast<lua_Number>(t.radius(c) / dp));
                lua_setfield(L, -2, "r");
                lua_pushnumber(L, static_cast<lua_Number>(t.reach(c) / dp));
                lua_setfield(L, -2, "reach");
                return 1;
            }
            return 0;
        });
        vm.registerFunction("input", "style", [in, playerArg](lua_State* L) {
            lua_pushstring(L, toString(in->promptStyle(playerArg(L, 1))));
            return 1;
        });
        vm.registerFunction("input", "glyph", [in, playerArg](lua_State* L) {
            const std::string name = luaL_checkstring(L, 1);
            int player = 0;
            PromptStyle style{};
            if (lua_type(L, 2) == LUA_TSTRING) {
                if (!promptStyleFromString(lua_tostring(L, 2), style)) return luaL_error(L, "input.glyph: unknown style '%s'", lua_tostring(L, 2));
            } else {
                player = playerArg(L, 2);
                style = in->promptStyle(player);
            }
            const InputMap& m = in->map(player);
            const ButtonPrompts& bp = in->prompts();
            const std::vector<ButtonPrompts::Glyph> g = m.action(name) ? bp.actionGlyphs(style, m, name) : bp.namedGlyphs(style, name);
            if (g.empty() || g.back().file.empty()) {
                lua_pushnil(L);
                lua_pushstring(L, g.empty() ? "nothing bound for this device" : g.back().text.c_str());
                return 2;
            }
            lua_pushstring(L, (bp.root() + "/" + g.back().file).c_str());
            return 1;
        });
        vm.registerFunction("input", "prompt", [in, playerArg](lua_State* L) {
            const std::string name = luaL_checkstring(L, 1);
            const std::string label = luaL_optstring(L, 2, "");
            lua_pushstring(L, in->promptRml(name, label, playerArg(L, 3)).c_str());
            return 1;
        });
        vm.registerFunction("input", "promptText", [in, playerArg](lua_State* L) {
            lua_pushstring(L, in->promptText(luaL_checkstring(L, 1), playerArg(L, 2)).c_str());
            return 1;
        });
        // input.offer(action, on): its touch button on the screen or off for now (nothing to set off: no button).
        vm.registerFunction("input", "offer", [in](lua_State* L) {
            const std::string action = luaL_checkstring(L, 1);
            if (lua_gettop(L) >= 2) in->touch().setOffered(action, lua_toboolean(L, 2) != 0);
            lua_pushboolean(L, in->touch().offered(action));
            return 1;
        });
    }

    // audio.*
    if (auto* audio = app->getModule<AudioModule>()) {
        vm.registerFunction("audio", "impact", [audio](lua_State* L) {
            const glm::vec3 p = ScriptVM::toVec3(L, 1);
            uint32_t mat = 0;
            if (lua_isnumber(L, 2)) mat = uint32_t(lua_tointeger(L, 2));
            else if (lua_isstring(L, 2)) {
                const std::string n = lua_tostring(L, 2);
                for (const auto& [id, m] : audio->materials().all())
                    if (m.name == n) mat = id;
            }
            audio->playImpact(p, mat, float(luaL_optnumber(L, 3, 0.7)));
            return 0;
        });
        // audio.impacts{byEnergy, quietJoules, fullJoules, pitchMass, pitchLow, pitchHigh, perMaterial, bodyCooldown,
        // threshold, maxPerFrame, pairCooldown, breakSounds, maxBreaks, impactVolume, crumbleVolume, glassVolume,
        // gunfireVolume, explosionVolume} -> the values now: how physics contacts sound (AudioModule::Settings:
        // by the blow's energy, a heavier body lower, a landing heap's budget). Any left out keep their value.
        vm.registerFunction("audio", "impacts", [audio](lua_State* L) {
            AudioModule::Settings& st = audio->settings;
            if (lua_istable(L, 1)) {
                lua_getfield(L, 1, "byEnergy");
                if (lua_isboolean(L, -1)) st.impactByEnergy = lua_toboolean(L, -1) != 0;
                lua_pop(L, 1);
                st.impactQuietJoules = std::clamp(ScriptVM::fieldNumber(L, 1, "quietJoules", st.impactQuietJoules), 0.0001f, 1e5f);
                st.impactFullJoules = std::clamp(ScriptVM::fieldNumber(L, 1, "fullJoules", st.impactFullJoules), st.impactQuietJoules * 1.01f, 1e7f);
                st.impactPitchMass = std::clamp(ScriptVM::fieldNumber(L, 1, "pitchMass", st.impactPitchMass), 0.001f, 1e5f);
                st.impactPitchLow = std::clamp(ScriptVM::fieldNumber(L, 1, "pitchLow", st.impactPitchLow), 0.25f, 1.0f);
                st.impactPitchHigh = std::clamp(ScriptVM::fieldNumber(L, 1, "pitchHigh", st.impactPitchHigh), 1.0f, 4.0f);
                st.impactsPerMaterial = std::clamp(int(ScriptVM::fieldNumber(L, 1, "perMaterial", float(st.impactsPerMaterial))), 0, 64);
                st.bodyCooldown = std::clamp(ScriptVM::fieldNumber(L, 1, "bodyCooldown", st.bodyCooldown), 0.0f, 5.0f);
                st.impactThreshold = std::clamp(ScriptVM::fieldNumber(L, 1, "threshold", st.impactThreshold), 0.0f, 50.0f);
                st.maxImpactsPerFrame = std::clamp(int(ScriptVM::fieldNumber(L, 1, "maxPerFrame", float(st.maxImpactsPerFrame))), 0, 64);
                st.pairCooldown = std::clamp(ScriptVM::fieldNumber(L, 1, "pairCooldown", st.pairCooldown), 0.0f, 5.0f);
                // Row 28: breakables' crumble/shatter sounds and the volume of each kind of destruction sound (0..2).
                lua_getfield(L, 1, "breakSounds");
                if (lua_isboolean(L, -1)) st.breakSounds = lua_toboolean(L, -1) != 0;
                lua_pop(L, 1);
                st.maxBreaksPerFrame = std::clamp(int(ScriptVM::fieldNumber(L, 1, "maxBreaks", float(st.maxBreaksPerFrame))), 0, 64);
                st.impactVolume = std::clamp(ScriptVM::fieldNumber(L, 1, "impactVolume", st.impactVolume), 0.0f, 2.0f);
                st.crumbleVolume = std::clamp(ScriptVM::fieldNumber(L, 1, "crumbleVolume", st.crumbleVolume), 0.0f, 2.0f);
                st.glassVolume = std::clamp(ScriptVM::fieldNumber(L, 1, "glassVolume", st.glassVolume), 0.0f, 2.0f);
                st.gunfireVolume = std::clamp(ScriptVM::fieldNumber(L, 1, "gunfireVolume", st.gunfireVolume), 0.0f, 2.0f);
                st.explosionVolume = std::clamp(ScriptVM::fieldNumber(L, 1, "explosionVolume", st.explosionVolume), 0.0f, 2.0f);
            }
            lua_newtable(L);
            auto put = [L](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
            lua_pushboolean(L, st.impactByEnergy);
            lua_setfield(L, -2, "byEnergy");
            put("quietJoules", double(st.impactQuietJoules)); put("fullJoules", double(st.impactFullJoules)); put("pitchMass", double(st.impactPitchMass));
            put("pitchLow", double(st.impactPitchLow)); put("pitchHigh", double(st.impactPitchHigh)); put("perMaterial", st.impactsPerMaterial);
            put("bodyCooldown", double(st.bodyCooldown)); put("threshold", double(st.impactThreshold)); put("maxPerFrame", st.maxImpactsPerFrame);
            put("pairCooldown", double(st.pairCooldown));
            lua_pushboolean(L, st.breakSounds);
            lua_setfield(L, -2, "breakSounds");
            put("maxBreaks", st.maxBreaksPerFrame); put("impactVolume", double(st.impactVolume)); put("crumbleVolume", double(st.crumbleVolume));
            put("glassVolume", double(st.glassVolume)); put("gunfireVolume", double(st.gunfireVolume)); put("explosionVolume", double(st.explosionVolume));
            return 1;
        });
        // audio.materials() -> { Stone = 1, Wood = 2, ... }
        vm.registerFunction("audio", "materials", [audio](lua_State* L) {
            lua_newtable(L);
            for (const auto& [id, m] : audio->materials().all()) {
                lua_pushinteger(L, lua_Integer(id));
                lua_setfield(L, -2, m.name.c_str());
            }
            return 1;
        });
    }

#if KHY_ENABLE_JOLT
    if (auto* rbm = app->getModule<RigidBodyModule>()) {
        // Light probe bakes (ENG-F15) bounce the colour of the boxes scripts build.
        app->setProbeAlbedoSource(this, [this](std::unordered_map<uint32_t, glm::vec3>& out) {
            for (const Body& b : m_bodies) out[b.id] = b.color;
        });
        // physics.box, sphere, capsule, wedge and hull (task G42, khy/ScriptBodySpawn.h): one reading of the options.
        auto spawn = [this, rbm](lua_State* L, script_body::Kind kind) {
            const std::string src = m_vm->currentSource();
            size_t mine = 0;
            for (const Body& b : m_bodies) mine += b.source == src;
            if (mine >= maxBodiesPerScript) return luaL_error(L, "physics: this script already has %d bodies (maxBodiesPerScript)", int(maxBodiesPerScript));
            script_net::BodySpawn s;
            script_body::read(L, 1, kind, s);
            // Collision layers by name or bit mask (game.json "collisionLayers"; physics.layer("Player") is the mask).
            s.layers = layerMaskField(L, 1, "layers", 1u);
            s.collidesWith = layerMaskField(L, 1, "collidesWith", defaultCollidesWith(s.layers)); // none named: the project's table
            const RigidWorld::BodyDesc d = script_body::toDesc(s);
            const RigidWorld::BodyId id = rbm->world().add(d);
            if (id == RigidWorld::kNoBody) return luaL_error(L, "physics: body limit reached");
            m_bodies.push_back(drawnBody(id, src, s));
            m_bodies.back().density = d.density;
            // The line that made it, for the editor's "Made by" and View source (lessons gap G40).
            lua_Debug ar{};
            if (lua_getstack(L, 1, &ar) && lua_getinfo(L, "l", &ar) && ar.currentline > 0) m_bodies.back().line = ar.currentline;
            // Kept for multiplayer: an sv_ script's body is built on every client (ScriptReplication.cpp).
            m_bodies.back().netDesc = script_net::encode(s);
            // A group (a court): only players who see that group are sent it (docs/NETWORKING.md "Groups").
            m_bodies.back().group = uint16_t(std::clamp(ScriptVM::fieldNumber(L, 1, "group", 0.0f), 0.0f, 65535.0f));
            // fadeGroup (G433c): met by the camera fade, every body of the group fades with it (a storey of a house).
            m_bodies.back().fadeGroup = s.fadeGroup;
            replicate(m_bodies.back());
            lua_pushinteger(L, lua_Integer(id));
            return 1;
        };
        // A body a script may write to: one a script spawned, or the body of a prefab copy (a cube from + Add, what
        // prefab.body(copy) gives): a Script component drives its own copy's body whatever made it (lessons gap G57).
        auto owned = [this](lua_State* L, int idx) -> uint32_t {
            const auto id = uint32_t(luaL_checkinteger(L, idx));
            for (const Body& b : m_bodies)
                if (b.id == id) return id;
            if (isPrefabBody(id)) return id;
            khy::luaError(L, "physics: %d is not a body spawned by a script or the body of a prefab copy", int(id));
            return 0;
        };
        // Only a script's own: physics.remove would take a prefab copy's body away from the copy that owns it.
        auto spawned = [this](lua_State* L, int idx) -> uint32_t {
            const auto id = uint32_t(luaL_checkinteger(L, idx));
            for (const Body& b : m_bodies)
                if (b.id == id) return id;
            if (isPrefabBody(id)) khy::luaError(L, "physics.remove: %d is a prefab copy's body: remove the copy (models.remove) and its body goes with it", int(id));
            khy::luaError(L, "physics: %d is not a body spawned by a script", int(id));
            return 0;
        };
        vm.registerFunction("physics", "box", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Box); });
        vm.registerFunction("physics", "sphere", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Sphere); });
        vm.registerFunction("physics", "capsule", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Capsule); });
        vm.registerFunction("physics", "wedge", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Wedge); });
        vm.registerFunction("physics", "hull", [spawn](lua_State* L) { return spawn(L, script_body::Kind::Hull); });
        // physics.ground{top, size | width/depth, center, viewDistance, gap, ...}: a static floor
        // whose top sits a little under `top`, so pieces placed at `top` don't fight it in depth
        // (khy/Ground.h, Kees's rule). The other physics.box fields pass through.
        vm.registerFunction("physics", "ground", [spawn](lua_State* L) {
            if (lua_isnoneornil(L, 1)) lua_newtable(L);
            luaL_checktype(L, 1, LUA_TTABLE);
            const float top = ScriptVM::fieldNumber(L, 1, "top", 0.0f);
            const float view = ScriptVM::fieldNumber(L, 1, "viewDistance", 0.0f);
            float gap = ScriptVM::fieldNumber(L, 1, "gap", -1.0f);
            if (gap < 0.0f) gap = groundGap(view);
            glm::vec3 size = ScriptVM::fieldVec3(L, 1, "size", glm::vec3(0.0f));
            if (size.x <= 0.0f) size.x = ScriptVM::fieldNumber(L, 1, "width", 200.0f);
            if (size.y <= 0.0f) size.y = 0.5f;
            if (size.z <= 0.0f) size.z = ScriptVM::fieldNumber(L, 1, "depth", size.x);
            const glm::vec3 centre = ScriptVM::fieldVec3(L, 1, "center", glm::vec3(0.0f));
            // A copy of the table with the box's own fields, so the caller's table stays as it was.
            lua_newtable(L);
            lua_pushnil(L);
            while (lua_next(L, 1) != 0) {
                lua_pushvalue(L, -2);
                lua_insert(L, -2);
                lua_settable(L, -4);
            }
            ScriptVM::pushVec3(L, glm::vec3(centre.x, top - gap - size.y * 0.5f, centre.z));
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, size);
            lua_setfield(L, -2, "size");
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, "static");
            lua_replace(L, 1);
            lua_settop(L, 1);
            return spawn(L, script_body::Kind::Box);
        });
        // Editing a level: see the invisible walls (on this machine only).
        vm.registerFunction("physics", "showHidden", [this](lua_State* L) {
            if (!lua_isnone(L, 1)) m_showHidden = lua_toboolean(L, 1);
            lua_pushboolean(L, m_showHidden);
            return 1;
        });
        vm.registerFunction("physics", "remove", [this, rbm, spawned](lua_State* L) {
            if (lua_istable(L, 1)) {
                // A list of bodies: one pass however many (taking a level down), not a search per body.
                std::unordered_set<uint32_t> mine;
                mine.reserve(m_bodies.size());
                for (const Body& b : m_bodies) mine.insert(b.id);
                std::unordered_set<uint32_t> gone;
                const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, 1));
                for (lua_Integer i = 1; i <= n; ++i) {
                    lua_rawgeti(L, 1, i);
                    const lua_Integer v = lua_tointeger(L, -1);
                    lua_pop(L, 1);
                    const auto id = static_cast<uint32_t>(v);
                    if (!mine.count(id)) return luaL_error(L, "physics.remove: item %d (%d) is not a body spawned by a script", int(i), int(v));
                    gone.insert(id);
                }
                std::vector<RigidWorld::BodyId> ids(gone.begin(), gone.end());
                for (const Body& b : m_bodies)
                    if (gone.count(b.id)) unreplicate(b.netId);
                rbm->world().remove(std::span<const RigidWorld::BodyId>(ids));
                m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return gone.count(b.id) != 0; }), m_bodies.end());
                return 0;
            }
            const uint32_t id = spawned(L, 1);
            for (const Body& b : m_bodies)
                if (b.id == id) unreplicate(b.netId);
            rbm->world().remove(id);
            m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return b.id == id; }), m_bodies.end());
            return 0;
        });
        // Reading works on any body (contacts report level bodies too); writing only on script bodies.
        vm.registerFunction("physics", "position", [rbm](lua_State* L) { ScriptVM::pushVec3(L, rbm->world().position(uint32_t(luaL_checkinteger(L, 1)))); return 1; });
        // physics.valid(body) -> true while the body is still in the world (a reload of the script that made it removes it).
        vm.registerFunction("physics", "valid", [rbm](lua_State* L) {
            lua_pushboolean(L, lua_isinteger(L, 1) && rbm->world().exists(uint32_t(lua_tointeger(L, 1))));
            return 1;
        });
        vm.registerFunction("physics", "velocity", [rbm](lua_State* L) { ScriptVM::pushVec3(L, rbm->world().velocity(uint32_t(luaL_checkinteger(L, 1)))); return 1; });
        // How a body is turned now: Vec(pitch, yaw, roll) in degrees, and the same as a quaternion {x, y, z, w}.
        vm.registerFunction("physics", "rotation", [rbm](lua_State* L) {
            const glm::quat q = rbm->world().rotation(uint32_t(luaL_checkinteger(L, 1)));
            ScriptVM::pushVec3(L, script_body::eulerDegrees(q));
            pushQuat(L, q);
            return 2;
        });
        // Turns one of this script's bodies: Vec(pitch, yaw, roll) in degrees, or a quaternion {x, y, z, w}. It stays where it is.
        vm.registerFunction("physics", "setRotation", [rbm, owned](lua_State* L) {
            const uint32_t id = owned(L, 1);
            rbm->world().setTransform(id, rbm->world().position(id), script_body::readTurn(L, 2));
            return 0;
        });
        // A teleport (a script's body or a prefab copy's): straight there, standing still.
        vm.registerFunction("physics", "setPosition", [rbm, owned](lua_State* L) {
            script_body::teleport(L, rbm->world(), owned(L, 1));
            return 0;
        });
        vm.registerFunction("physics", "setVelocity", [rbm, owned](lua_State* L) { rbm->world().setVelocity(owned(L, 1), ScriptVM::toVec3(L, 2)); return 0; });
        vm.registerFunction("physics", "impulse", [rbm, owned](lua_State* L) {
            const uint32_t id = owned(L, 1);
            rbm->world().addImpulse(id, ScriptVM::toVec3(L, 2), lua_istable(L, 3) ? ScriptVM::toVec3(L, 3) : rbm->world().position(id));
            return 0;
        });
        // physics.load(body, pieces [, {tip, jolt}]) -> taken, kg: loose pieces carried by one of this script's bodies as one
        // load (RigidWorld::loadBodies), a static body too (G444: a loader's bucket moved by physics.setPosition and
        // physics.setRotation; tilted past tip degrees it tips them out). pieces: carry.inside's list ({body = id}) or ids.
        vm.registerFunction("physics", "load", [rbm, owned](lua_State* L) {
            const uint32_t carrier = owned(L, 1);
            luaL_checktype(L, 2, LUA_TTABLE);
            std::vector<RigidWorld::BodyId> bodies;
            const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, 2));
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 2, i);
                if (lua_istable(L, -1)) { // a piece as carry.inside lists it
                    lua_getfield(L, -1, "body");
                    if (lua_isinteger(L, -1)) bodies.push_back(static_cast<RigidWorld::BodyId>(lua_tointeger(L, -1)));
                    lua_pop(L, 1);
                } else if (lua_isinteger(L, -1)) {
                    bodies.push_back(static_cast<RigidWorld::BodyId>(lua_tointeger(L, -1)));
                }
                lua_pop(L, 1);
            }
            RigidWorld::LoadOptions o;
            o.staticCarrier = true;
            if (lua_istable(L, 3)) {
                lua_getfield(L, 3, "tip");
                if (lua_isnumber(L, -1)) o.tipDegrees = std::clamp(static_cast<float>(lua_tonumber(L, -1)), 1.0f, 180.0f);
                lua_pop(L, 1);
                lua_getfield(L, 3, "jolt");
                if (lua_isnumber(L, -1)) o.joltMps2 = std::clamp(static_cast<float>(lua_tonumber(L, -1)), 0.0f, 1000.0f);
                lua_pop(L, 1);
            }
            RigidWorld& world = rbm->world();
            const size_t taken = world.loadBodies(carrier, bodies, o);
            lua_pushinteger(L, static_cast<lua_Integer>(taken));
            lua_pushnumber(L, static_cast<lua_Number>(world.loadOf(carrier).kg));
            return 2;
        });
        // physics.unload(body [, push]) -> n: the load goes loose again, moving as the body did (+ push, m/s)
        vm.registerFunction("physics", "unload", [rbm, owned](lua_State* L) {
            const uint32_t carrier = owned(L, 1);
            const glm::vec3 push = lua_istable(L, 2) ? ScriptVM::toVec3(L, 2) : glm::vec3(0.0f);
            lua_pushinteger(L, static_cast<lua_Integer>(rbm->world().unloadBodies(carrier, push).size()));
            return 1;
        });
        vm.registerFunction("physics", "raycast", [rbm](lua_State* L) {
            const RigidWorld::RayHit h = rbm->world().raycast(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2), float(luaL_optnumber(L, 3, 100.0)));
            if (!h.hit) { lua_pushnil(L); return 1; }
            lua_createtable(L, 0, 5);
            ScriptVM::pushVec3(L, h.point);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, h.normal);
            lua_setfield(L, -2, "normal");
            lua_pushnumber(L, static_cast<lua_Number>(h.distance));
            lua_setfield(L, -2, "distance");
            lua_pushinteger(L, lua_Integer(h.body));
            lua_setfield(L, -2, "body");
            lua_pushinteger(L, lua_Integer(h.material));
            lua_setfield(L, -2, "material");
            return 1;
        });
        vm.registerFunction("physics", "count", [this](lua_State* L) { lua_pushinteger(L, lua_Integer(m_bodies.size())); return 1; });
        // physics.world() -> bodies, awake: the whole physics world as the editor's Inspector reads it (Physics now: Bodies,
        // Awake), every body counted, taken-out ones too (G984 round 2: a proof run prints it instead of reading the screen).
        vm.registerFunction("physics", "world", [this](lua_State* L) {
            auto* rbmHere = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
            lua_pushinteger(L, rbmHere ? lua_Integer(rbmHere->world().bodyCount()) : 0);
            lua_pushinteger(L, rbmHere ? lua_Integer(rbmHere->world().activeBodyCount()) : 0);
            return 2;
        });
        // physics.setColor, setSize and setRadius (task 234, U4b): a body a script made changes colour, a box its size or a ball its
        // radius after it is made. An sv_ script's body tells the other players too (bodyLookChanged).
        vm.registerFunction("physics", "setColor", [this, owned](lua_State* L) {
            const uint32_t id = owned(L, 1);
            const glm::vec3 c = glm::clamp(ScriptVM::toVec3(L, 2), glm::vec3(0.0f), glm::vec3(1.0f));
            for (Body& b : m_bodies)
                if (b.id == id) {
                    b.color = c;
                    bodyLookChanged(b);
                }
            return 0;
        });
        vm.registerFunction("physics", "setSize", [this, rbm, owned](lua_State* L) {
            const uint32_t id = owned(L, 1);
            const glm::vec3 size = ScriptVM::toVec3(L, 2);
            if (!(size.x > 0.0f && size.y > 0.0f && size.z > 0.0f) || !std::isfinite(size.x + size.y + size.z))
                return luaL_error(L, "physics.setSize: the size needs a width, a height and a depth above 0");
            const glm::vec3 half = glm::max(size * 0.5f, glm::vec3(0.01f));
            const bool ok = rbm->world().setBoxHalfExtents(id, half);
            if (ok)
                for (Body& b : m_bodies)
                    if (b.id == id) {
                        b.half = half;
                        bodyLookChanged(b);
                    }
            lua_pushboolean(L, ok);
            return 1;
        });
        vm.registerFunction("physics", "setRadius", [this, rbm, owned](lua_State* L) {
            const uint32_t id = owned(L, 1);
            const float radius = static_cast<float>(luaL_checknumber(L, 2));
            if (!(radius > 0.0f) || !std::isfinite(radius)) return luaL_error(L, "physics.setRadius: the radius needs a number above 0");
            const float r = std::max(radius, 0.005f);
            const bool ok = rbm->world().setSphereRadius(id, r);
            if (ok)
                for (Body& b : m_bodies)
                    if (b.id == id) {
                        b.half = glm::vec3(r);
                        bodyLookChanged(b);
                    }
            lua_pushboolean(L, ok);
            return 1;
        });
        // character.*: a controller a script walks (task 234): the same capsule the players use, walking the level's
        // bodies, a loaded scene's collision included. The script says where to go each frame; the world steps it.
        {
            // Any script may use a character it has the id of (as with models and bodies): one script's code often moves
            // another's character, through shared functions. The spawner still owns it: a reload of that script takes it back.
            auto anyCharacter = [this](lua_State* L, int i) {
                const auto id = static_cast<uint32_t>(luaL_checkinteger(L, i));
                for (const Walker& w : m_walkers)
                    if (w.id == id) return id;
                luaL_error(L, "character: %d is not a character a script spawned", int(id));
                return id;
            };
            vm.registerFunction("character", "spawn", [this, rbm](lua_State* L) {
                const std::string src = m_vm->currentSource();
                size_t mine = 0;
                for (const Walker& w : m_walkers) mine += w.source == src;
                if (mine >= maxCharactersPerScript) return luaL_error(L, "character.spawn: this script already has %d characters (maxCharactersPerScript)", int(maxCharactersPerScript));
                const RigidWorld::CharacterDesc d = script_body::readCharacter(L, 1);
                const RigidWorld::CharacterId id = rbm->world().addCharacter(d);
                m_walkers.push_back({ id, src });
                lua_pushinteger(L, lua_Integer(id));
                return 1;
            });
            vm.registerFunction("character", "move", [this, rbm, anyCharacter](lua_State* L) {
                const uint32_t id = anyCharacter(L, 1);
                const RigidWorld::CharacterInput in = script_body::readCharacterInput(L, 2);
                rbm->world().setCharacterInput(id, in);
                for (Walker& w : m_walkers)
                    if (w.id == id) w.asks = glm::length(glm::vec2(in.move.x, in.move.z)) > 0.05f || in.jump;
                return 0;
            });
            // character.limbs(id, model): while it stands at its spot it gets that model's limb wraps (a hull per limb in the
            // pose it stands in), its capsule while it walks; nil or 0 turns it off (khy/CrowdShapes.h). {standSpeed,
            // leaveDistance} as a third argument. The model is its look: a model.spawn instance that walks with it.
            vm.registerFunction("character", "limbs", [this, rbm, anyCharacter](lua_State* L) {
                const uint32_t id = anyCharacter(L, 1);
                const uint32_t model = lua_isnoneornil(L, 2) ? 0u : static_cast<uint32_t>(std::max<lua_Integer>(luaL_checkinteger(L, 2), 0));
                StandShapeSettings set;
                if (lua_istable(L, 3)) {
                    set.standSpeed = std::clamp(ScriptVM::fieldNumber(L, 3, "standSpeed", set.standSpeed), 0.0f, 5.0f);
                    set.leaveDistance = std::clamp(ScriptVM::fieldNumber(L, 3, "leaveDistance", set.leaveDistance), 0.05f, 10.0f);
                }
                for (Walker& w : m_walkers)
                    if (w.id == id) {
                        if (!model && w.stand.wrapped()) rbm->world().setCharacterWraps(id, {});
                        w.limbsOf = model;
                        w.stand = StandShape(set);
                        w.stand.setWrapped(rbm->world().characterWrapped(id));
                    }
                return 0;
            });
            vm.registerFunction("character", "position", [rbm, anyCharacter](lua_State* L) { ScriptVM::pushVec3(L, rbm->world().characterPosition(anyCharacter(L, 1))); return 1; });
            // character.drawPosition(id): its feet between the last two physics steps, as the frame is drawn (the player's
            // body is drawn so too). A model put at character.position moves only on physics steps: on a screen faster than
            // them it stands still, then jumps (Kees 2026-12-06 n89: the rival's "after image").
            vm.registerFunction("character", "drawPosition", [this, rbm, anyCharacter](lua_State* L) {
                ScriptVM::pushVec3(L, rbm->world().characterDrawPosition(anyCharacter(L, 1), m_app->fixedAlpha()));
                return 1;
            });
            vm.registerFunction("character", "velocity", [rbm, anyCharacter](lua_State* L) { ScriptVM::pushVec3(L, rbm->world().characterVelocity(anyCharacter(L, 1))); return 1; });
            vm.registerFunction("character", "grounded", [rbm, anyCharacter](lua_State* L) { lua_pushboolean(L, rbm->world().characterOnGround(anyCharacter(L, 1))); return 1; });
            vm.registerFunction("character", "teleport", [rbm, anyCharacter](lua_State* L) {
                rbm->world().teleportCharacter(anyCharacter(L, 1), ScriptVM::toVec3(L, 2));
                return 0;
            });
            vm.registerFunction("character", "remove", [this, rbm, anyCharacter](lua_State* L) {
                const uint32_t id = anyCharacter(L, 1);
                rbm->world().removeCharacter(id);
                std::erase_if(m_walkers, [&](const Walker& w) { return w.id == id; });
                return 0;
            });
            vm.registerFunction("character", "valid", [this](lua_State* L) {
                const auto id = static_cast<uint32_t>(luaL_optinteger(L, 1, 0));
                lua_pushboolean(L, std::any_of(m_walkers.begin(), m_walkers.end(), [&](const Walker& w) { return w.id == id; }));
                return 1;
            });
            vm.registerFunction("character", "count", [this](lua_State* L) { lua_pushinteger(L, lua_Integer(m_walkers.size())); return 1; });
        }
        // physics.joint{type, a, b, pos, posB, axis, min, max, frequency,
        // damping, friction} -> joint, or nil + reason (docs/SCRIPTING.md
        // "Joints"). b left out: a is held to the world.
        vm.registerFunction("physics", "joint", [this, rbm, owned](lua_State* L) {
            luaL_checktype(L, 1, LUA_TTABLE);
            const std::string src = m_vm->currentSource();
            size_t mine = 0;
            for (const Joint& j : m_joints) mine += j.source == src && rbm->world().hasJoint(j.id);
            if (mine >= maxJointsPerScript) return luaL_error(L, "physics.joint: this script already has %d joints (maxJointsPerScript)", int(maxJointsPerScript));
            lua_getfield(L, 1, "type");
            const std::string type = lua_isstring(L, -1) ? lua_tostring(L, -1) : "ball";
            lua_pop(L, 1);
            RigidWorld::JointDesc d;
            bool rope = false;
            if (type == "fixed") d.type = RigidWorld::JointType::Fixed;
            else if (type == "ball") d.type = RigidWorld::JointType::Ball;
            else if (type == "hinge") d.type = RigidWorld::JointType::Hinge;
            else if (type == "slider") d.type = RigidWorld::JointType::Slider;
            else if (type == "spring") d.type = RigidWorld::JointType::Spring;
            else if (type == "rope") { d.type = RigidWorld::JointType::Spring; rope = true; }
            else return luaL_error(L, "physics.joint: type '%s' isn't one of fixed, ball, hinge, slider, spring, rope", type.c_str());
            auto body = [&](const char* field) -> RigidWorld::BodyId {
                lua_getfield(L, 1, field);
                const bool given = !lua_isnil(L, -1);
                lua_pop(L, 1);
                if (!given) return RigidWorld::kNoBody;
                lua_getfield(L, 1, field);
                const RigidWorld::BodyId id = owned(L, lua_gettop(L));
                lua_pop(L, 1);
                return id;
            };
            d.a = body("a");
            d.b = body("b");
            if (d.a == RigidWorld::kNoBody) return luaL_error(L, "physics.joint: needs a = a body (b is optional: left out, a is held to the world)");
            const glm::vec3 posA = rbm->world().position(d.a);
            const glm::vec3 posB = d.b == RigidWorld::kNoBody ? posA : rbm->world().position(d.b);
            d.anchor = ScriptVM::fieldVec3(L, 1, "pos", d.type == RigidWorld::JointType::Spring ? posA : (posA + posB) * 0.5f);
            d.anchorB = ScriptVM::fieldVec3(L, 1, "posB", posB);
            d.axis = ScriptVM::fieldVec3(L, 1, "axis", glm::vec3(0, 1, 0));
            lua_getfield(L, 1, "min");
            lua_getfield(L, 1, "max");
            const bool hasMin = lua_isnumber(L, -2), hasMax = lua_isnumber(L, -1);
            lua_pop(L, 2);
            const float length = glm::length(d.anchorB - d.anchor);
            d.limited = hasMin || hasMax || rope;
            d.min = ScriptVM::fieldNumber(L, 1, "min", rope ? 0.0f : d.type == RigidWorld::JointType::Spring ? length : -180.0f);
            d.max = ScriptVM::fieldNumber(L, 1, "max", d.type == RigidWorld::JointType::Spring ? length : 180.0f);
            if (d.type == RigidWorld::JointType::Slider && d.limited && !(hasMin && hasMax))
                return luaL_error(L, "physics.joint: a limited slider needs both min and max (metres along the axis)");
            d.frequency = ScriptVM::fieldNumber(L, 1, "frequency", d.type == RigidWorld::JointType::Spring && !rope ? 2.0f : 0.0f);
            d.damping = ScriptVM::fieldNumber(L, 1, "damping", 0.3f);
            d.friction = ScriptVM::fieldNumber(L, 1, "friction", 0.0f);
            const RigidWorld::JointId id = rbm->world().addJoint(d);
            if (!id) {
                lua_pushnil(L);
                lua_pushstring(L, "the joint couldn't be made (the same body twice, or a zero axis?)");
                return 2;
            }
            std::erase_if(m_joints, [&](const Joint& j) { return !rbm->world().hasJoint(j.id); }); // their bodies went
            m_joints.push_back({id, src});
            lua_pushinteger(L, lua_Integer(id));
            return 1;
        });
        auto ownedJoint = [this, rbm](lua_State* L, int idx, const char* what) -> uint32_t {
            const auto id = uint32_t(luaL_checkinteger(L, idx));
            for (const Joint& j : m_joints)
                if (j.id == id && rbm->world().hasJoint(id)) return id;
            khy::luaError(L, "%s: %d is not a joint (a script's, still there: removing a body removes its joints)", what, int(id));
            return 0;
        };
        // physics.motor(joint, "velocity" | "position" | "off" [, target, maxForce]):
        // hinge deg/s or degrees and N*m; slider m/s or metres and N.
        vm.registerFunction("physics", "motor", [rbm, ownedJoint](lua_State* L) {
            const uint32_t id = ownedJoint(L, 1, "physics.motor");
            const std::string mode = luaL_checkstring(L, 2);
            RigidWorld::JointMotor m = RigidWorld::JointMotor::Off;
            if (mode == "velocity") m = RigidWorld::JointMotor::Velocity;
            else if (mode == "position") m = RigidWorld::JointMotor::Position;
            else if (mode != "off") return luaL_error(L, "physics.motor: mode '%s' isn't velocity, position or off", mode.c_str());
            if (!rbm->world().setJointMotor(id, m, float(luaL_optnumber(L, 3, 0.0)), float(luaL_optnumber(L, 4, 0.0))))
                return luaL_error(L, "physics.motor: only hinges and sliders have a motor");
            return 0;
        });
        vm.registerFunction("physics", "jointValue", [rbm, ownedJoint](lua_State* L) {
            lua_pushnumber(L, static_cast<lua_Number>(rbm->world().jointValue(ownedJoint(L, 1, "physics.jointValue"))));
            return 1;
        });
        vm.registerFunction("physics", "removeJoint", [this, rbm](lua_State* L) {
            const auto id = uint32_t(luaL_checkinteger(L, 1));
            for (const Joint& j : m_joints)
                if (j.id == id) rbm->world().removeJoint(id);
            std::erase_if(m_joints, [&](const Joint& j) { return j.id == id; });
            return 0;
        });
    }
#endif
    bindModels();
    bindPrefabs();
    bindInteractions();
    bindSlots();
    bindVehicles();
    bindInteractables();
    bindGenPlace();
    // hearing.* and door.* (task 210, khy/Hearing.h, khy/Door.h): the straight way a noise takes is
    // the sound engine's own ray-traced path (walls by material, openings, edges) when there is one.
    hearing::bindLua(*m_vm, [this](const glm::vec3& from, const glm::vec3& to) {
        auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
        return audio ? audio->soundPath(to, from).transmission : 0.0f;
    });
    bindAnim();
    bindBreakables();
    bindCharge();
    bindUi();
    bindScenes();
    bindIds();
    bindNet();
    bindReplication();
    bindStore();
    bindAudio();
    bindNav();
    bindCrowd();
    bindWindow();
    bindCreatures();
    bindBasicPlay();
}

void ScriptModule::bindStore() {
    if (!m_sharedStore) {
        std::string game = storeGame;
#if KHY_ENABLE_NET
        if (game.empty())
            if (auto* net = m_app->getModule<NetModule>()) game = net->gameId();
#endif
        std::string url = storeUrl;
        if (const char* env = std::getenv("KHY_SCRIPT_STORE"); env && *env) url = env;
        m_store = std::make_unique<ScriptStore>(url, game);
    } else {
        m_store = std::make_unique<ScriptStore>(*m_sharedStore, storeGame);
    }
    m_store->bind(*m_vm);
}

void ScriptModule::fixedUpdate(const FixedUpdateContext& ctx) {
    if (m_twod) m_twod->fixedUpdate(ctx.fixedDt); // 2D bodies move before the scripts' Tick sees them
    m_inTick = true;
    m_vm->callHook("Tick", ctx.fixedDt, ctx.tickIndex);
    m_inTick = false;
    if (auto* in = m_app->getModule<InputModule>())
        for (int p = 0; p < in->players(); ++p) in->map(p).endTick(); // the presses this tick read are spent
}

#if KHY_ENABLE_JOLT
// character.limbs: a stander's limb wraps from its model's pose, a walker's capsule; a switch the world refuses (the new
// shape would touch someone) is asked again next frame (khy/CrowdShapes.h).
void ScriptModule::updateWalkerLimbs(RigidWorld& world) {
    ModelModule* models = nullptr;
    for (Walker& w : m_walkers) {
        if (!w.limbsOf) continue;
        const glm::vec3 feet = world.characterPosition(w.id);
        const bool want = w.stand.wantWraps(feet, world.characterVelocity(w.id), w.asks);
        if (want == w.stand.wrapped()) continue;
        if (!want) {
            if (world.setCharacterWraps(w.id, {})) w.stand.setWrapped(false);
            continue;
        }
        if (!models) models = m_app->getModule<ModelModule>();
        const ModelData* rig = models ? models->model(models->instanceModel(w.limbsOf)) : nullptr;
        if (!rig || !rig->isSkinned()) continue;
        const glm::mat4 toFeet = glm::translate(glm::mat4(1.0f), -feet) * models->transform(w.limbsOf);
        if (world.setCharacterWraps(w.id, limbWraps(*rig, models->boneWorld(w.limbsOf), toFeet))) w.stand.setWrapped(true);
    }
}
#endif

uint64_t ScriptModule::stateHash() const { return m_twod ? m_twod->stateHash() : 0; }

void ScriptModule::updateFlashes(float dt) {
    Lighting& lighting = m_app->lighting();
    for (size_t k = 0; k < m_flashes.size();) {
        Flash& f = m_flashes[k];
        f.age += dt;
        // Gone with its script (a reload), or burnt out.
        const bool mine = m_lights.owns(f.slot, f.source);
        if (!mine || f.age >= f.seconds) {
            if (mine) m_lights.remove(lighting, f.slot);
            m_flashes[k] = m_flashes.back();
            m_flashes.pop_back();
            continue;
        }
        const float left = 1.0f - f.age / f.seconds;
        lighting.at(f.slot).intensity = f.intensity * left * left; // bright at once, then quickly dim
        ++k;
    }
}

namespace {

// KHY_LUA_VECTOR_STATS=1 (row 114, dev builds): every 120 updates, how many Vec tables the engine handed Lua a frame and the
// Lua heap; =where adds the five Lua lines that were handed the most since the start. The 7 Dec measure (KD 104 a frame,
// <= 0.045 ms) parked the row until a game passes about 1000 a frame in steady play: this line says when.
void logVectorStats(const ScriptVM* vm) {
    static const int mode = [] {
        const char* e = dev::env("KHY_LUA_VECTOR_STATS");
        if (!e || !*e || std::string(e) == "0") return 0;
        if (std::string(e) == "where") {
            ScriptVM::countVectorSources(true);
            return 2;
        }
        return 1;
    }();
    if (mode == 0 || !vm) return;
    static int frames = 0;
    static uint64_t from = ScriptVM::vectorsMade();
    if (++frames < 120) return;
    const uint64_t now = ScriptVM::vectorsMade();
    std::string line = "lua vectors: " + std::to_string((now - from) / 120) + " a frame over the last 120 updates (" + std::to_string(now) +
                       " since the start), Lua heap " + std::to_string(vm->memoryUsed() / 1024) + " KB";
    if (mode == 2) {
        line += "; most from:";
        for (const auto& [where, n] : ScriptVM::vectorSources(5)) line += " " + where + " " + std::to_string(n) + ";";
    }
    log::get("Scripts")->info("{}", line);
    frames = 0;
    from = now;
}

// KHY_LUA_SLOW_MS=2 (dev builds): every update whose scripts took longer than that logs which scripts the time went to,
// so a one-frame Lua spike in a profile (Scripts.update) can be traced to its script (CB fps on heavy rubble).
struct SlowScriptFrame {
    const ScriptVM* vm = nullptr;
    double limitMs = 0.0;
    std::map<std::string, double> before;
    size_t memBefore = 0;
    std::chrono::steady_clock::time_point start;
    std::vector<std::pair<const char*, std::chrono::steady_clock::time_point>> marks;
    // The end of a part of the update: the log gives each part's time.
    void mark(const char* what) const {
        if (vm) const_cast<SlowScriptFrame*>(this)->marks.emplace_back(what, std::chrono::steady_clock::now());  // determinism: ok (KHY_LUA_SLOW_MS timing for the slow-script log only)
    }
    explicit SlowScriptFrame(const ScriptVM* v) {
        static const double limit = [] {
            const char* e = dev::env("KHY_LUA_SLOW_MS");
            return e && *e ? khy::toDouble(e) : 0.0;
        }();
        if (!v || limit <= 0.0) return;
        vm = v;
        limitMs = limit;
        before = v->cpuTimes();
        memBefore = v->memoryUsed();
        start = std::chrono::steady_clock::now();
    }
    ~SlowScriptFrame() {
        if (!vm) return;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (ms < limitMs) return;
        std::vector<std::pair<double, std::string>> per;
        for (const auto& [src, sec] : vm->cpuTimes()) {
            const auto b = before.find(src);
            const double d = (sec - (b == before.end() ? 0.0 : b->second)) * 1000.0;
            if (d >= 0.1) per.emplace_back(d, src);
        }
        std::sort(per.begin(), per.end(), std::greater<>());
        std::string list = " parts:";
        auto from = start;
        for (const auto& [what, at] : marks) {
            const double partMs = std::chrono::duration<double, std::milli>(at - from).count();
            if (partMs >= 0.5) list += " " + std::string(what) + " " + khy::floatText(double(std::lround(partMs * 10.0)) / 10.0).substr(0, 4) + " ms;";
            from = at;
        }
        if (!marks.empty()) {
            const double restMs = ms - std::chrono::duration<double, std::milli>(from - start).count();
            if (restMs >= 0.5) list += " rest " + khy::floatText(double(std::lround(restMs * 10.0)) / 10.0).substr(0, 4) + " ms;";
        }
        list += " scripts:";
        for (size_t k = 0; k < per.size() && k < 5; ++k) list += " " + per[k].second + " " + khy::floatText(double(std::lround(per[k].first * 100.0)) / 100.0).substr(0, 5) + " ms;";
        // The heap shrinking means a garbage collection step freed a lot this frame (counted in whatever script ran).
        const double kb = (double(vm->memoryUsed()) - double(memBefore)) / 1024.0;
        log::get("Scripts")->info("slow script frame: {:.2f} ms:{} Lua heap {:+.0f} KB (now {} KB)", ms, list, kb, vm->memoryUsed() / 1024);
    }
};

} // namespace

std::string ScriptModule::removedBodyKey(const glm::vec3& centre, const glm::vec3& halfExtents) {
    std::string key;
    for (const float v : { centre.x, centre.y, centre.z, halfExtents.x, halfExtents.y, halfExtents.z })
        key += std::to_string(std::lround(v * 100.0f)) + ",";
    return key;
}

std::set<uint32_t> ScriptModule::scriptStaticBodies(const RigidWorld& world, const std::set<uint32_t>& notTheScripts) {
    std::vector<RigidWorld::BodyBox> boxes;
    world.bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
    std::set<uint32_t> out;
    for (const RigidWorld::BodyBox& b : boxes)
        if (b.motion == RigidWorld::Motion::Static && !notTheScripts.count(b.id)) out.insert(b.id);
    return out;
}

void ScriptModule::takeOutRemovedBodies() {
    m_drawListsStale = true; // paused, frameStart draws the change (update() doesn't run)
#if KHY_ENABLE_JOLT
    if (m_rigidBreakables) m_rigidBreakables->setEdits(m_placed.removedBodies, m_placed.hiddenBodies, m_placed.movedBodies);
    auto* rbm = m_app->getModule<RigidBodyModule>();
    if (!rbm) return;
    std::vector<RigidWorld::BodyBox> boxes;
    rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
    // G984: a prefab copy's body is the scene's, not the scripts': a box moved into the scene stands where its script
    // original stood, so it has the original's key. Taken out with it, its copy made a new body the next frame, and this
    // took that out again every half second (the shadow desktop's count climbed 120 a second after Move into Scene).
    std::set<uint32_t> copies;
    for (const LivePrefab& live : m_livePrefabs)
        if (live.body != RigidWorld::kNoBody) copies.insert(live.body);
    const std::set<uint32_t> theirs = scriptStaticBodies(rbm->world(), copies);
    std::set<uint32_t> hidden;
    for (const RigidWorld::BodyBox& b : boxes) {
        if (!theirs.count(b.id)) continue;
        const auto known = m_bodyHome.find(b.id);
        const std::string key = known != m_bodyHome.end() ? known->second : removedBodyKey(b.center, b.halfExtents);
        if (const auto to = m_placed.movedBodies.find(key); to != m_placed.movedBodies.end()) {
            const auto& v = to->second;
            const glm::vec3 at(v[0], v[1], v[2]);
            const glm::quat turn(v[3], v[4], v[5], v[6]);
            m_bodyHome[b.id] = key;
            if (glm::distance(at, b.center) > 1e-3f || std::abs(glm::dot(turn, b.rotation)) < 0.99999f) rbm->world().setTransform(b.id, at, turn);
        }
        if (const auto to = m_placed.sizedBodies.find(key); to != m_placed.sizedBodies.end()) {
            const glm::vec3 half(to->second[0], to->second[1], to->second[2]);
            m_bodyHome[b.id] = key;
            if (glm::distance(half, b.halfExtents) > 1e-3f && rbm->world().setBoxHalfExtents(b.id, half))
                for (Body& drawn : m_bodies)
                    if (drawn.id == b.id) {
                        drawn.half = half;
                        bodyLookChanged(drawn);
                    }
        }
        if (m_placed.hiddenBodies.count(key)) {
            m_bodyHome[b.id] = key;
            hidden.insert(b.id);
        }
        if (m_placed.removedBodies.count(key) && rbm->world().setInWorld(b.id, false)) {
            m_bodyHome[b.id] = key;
            m_takenOut[key].push_back(b.id);
        }
    }
    m_hiddenBodyIds = std::move(hidden);
#endif
}

uint32_t ScriptModule::bodyBreakable(uint32_t body) const {
#if KHY_ENABLE_JOLT
    if (m_rigidBreakables) return uint32_t(m_rigidBreakables->rigid().ownerOf(body));
#endif
    return 0;
}

bool ScriptModule::bodyInvisible(uint32_t body) const {
    for (const Body& b : m_bodies)
        if (b.id == body) return b.look == script_net::BodySpawn::Hidden;
    return false;
}

std::string ScriptModule::bodyKey(uint32_t body) {
#if KHY_ENABLE_JOLT
    if (const auto known = m_bodyHome.find(body); known != m_bodyHome.end()) return known->second;
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
        std::vector<RigidWorld::BodyBox> boxes;
        rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes)
            if (b.id == body && b.motion == RigidWorld::Motion::Static) return m_bodyHome[body] = removedBodyKey(b.center, b.halfExtents);
    }
#endif
    return {};
}

void ScriptModule::setBodyHidden(const std::string& key, bool hidden) {
    if (hidden) m_placed.hiddenBodies.insert(key);
    else m_placed.hiddenBodies.erase(key);
    takeOutRemovedBodies();
}

void ScriptModule::setBreakableCut(bool on, float y) {
#if KHY_ENABLE_JOLT
    const float cut = on ? y : ScriptBreakables::kNoCut;
    if (m_rigidBreakables && m_rigidBreakables->cutAbove() != cut) {
        m_rigidBreakables->setCutAbove(cut);
        m_drawListsStale = true; // a paused editor draws it at once
    }
#else
    (void)on;
    (void)y;
#endif
}

void ScriptModule::moveBody(const std::string& key, uint32_t body, const glm::vec3& position, const glm::quat& rotation) {
#if KHY_ENABLE_JOLT
    m_placed.movedBodies[key] = { position.x, position.y, position.z, rotation.w, rotation.x, rotation.y, rotation.z };
    m_bodyHome[body] = key;
    m_drawListsStale = true;
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) rbm->world().setTransform(body, position, rotation);
#endif
}

std::vector<uint32_t> ScriptModule::addSceneWreck(const std::string& file, const std::string& original, std::string* why) {
#if KHY_ENABLE_JOLT
    if (!m_rigidBreakables) {
        if (why) *why = "this game has no breakables";
        return {};
    }
    removeSceneWreck(file); // never twice
    const std::string path = (std::filesystem::path(projectFolder()) / file).string();
    std::vector<uint32_t> ids = loadWreckFile(*m_rigidBreakables, path, nullptr, "scene", why);
    if (ids.empty()) return {};
    m_placed.sceneWrecks[file] = original;
    m_sceneWrecks[file] = ids;
    takeOutRemovedBodies(); // its own saved moves, hides and deletes (by its key) apply to it as to any breakable
    if (const uint32_t was = original.empty() ? 0 : m_rigidBreakables->idOfKey(original)) handOverBreakables({ was }, ids, original, true);
    return ids;
#else
    (void)file;
    (void)original;
    if (why) *why = "physics is off in this build";
    return {};
#endif
}

void ScriptModule::removeSceneWreck(const std::string& file) {
    std::string original;
    if (const auto was = m_placed.sceneWrecks.find(file); was != m_placed.sceneWrecks.end()) {
        original = was->second;
        m_placed.sceneWrecks.erase(was);
    }
    const auto at = m_sceneWrecks.find(file);
    if (at == m_sceneWrecks.end()) return;
#if KHY_ENABLE_JOLT
    if (m_rigidBreakables) {
        // Told before they go, while the copy's ids still name breakables.
        if (const uint32_t back = original.empty() ? 0 : m_rigidBreakables->idOfKey(original)) handOverBreakables(at->second, { back }, original, false);
        m_rigidBreakables->removeAtRest(at->second); // the hut it stood in sleeps on (G906: undo woke it)
    }
#endif
    m_sceneWrecks.erase(at);
    m_drawListsStale = true;
}

std::string ScriptModule::breakableName(uint32_t id) const {
    std::string source;
#if KHY_ENABLE_JOLT
    if (m_rigidBreakables) source = m_rigidBreakables->sourceOf(id);
#endif
    if (const size_t slash = source.find_last_of("/\\"); slash != std::string::npos) source = source.substr(slash + 1);
    return "Breakable " + std::to_string(id) + (source.empty() ? std::string() : " (" + source + ")");
}

void ScriptModule::handOverBreakables(const std::vector<uint32_t>& from, const std::vector<uint32_t>& to, const std::string& key, bool intoScene) {
    if (from.empty() || to.empty()) return;
    // In the Scene tree's names (G906 r3 on c4c650beb: after an undo the log named only the scene's copy, 51, while the
    // tree showed the breakable back as 47).
    if (intoScene) log::get(name())->info("{} is in the scene now, as {}", breakableName(from.front()), breakableName(to.front()));
    else log::get(name())->info("{} is back (the scene's copy {} went)", breakableName(to.front()), breakableName(from.front()));
    if (!m_vm) return;
    m_vm->callHookWith("BreakableHandover", [&](lua_State* L) {
        for (const std::vector<uint32_t>* ids : { &from, &to }) {
            lua_createtable(L, static_cast<int>(ids->size()), 0);
            int n = 0;
            for (const uint32_t id : *ids)
                if (id) {
                    lua_pushinteger(L, static_cast<lua_Integer>(id));
                    lua_rawseti(L, -2, ++n);
                }
        }
        lua_pushstring(L, key.c_str());
        return 3;
    });
}

void ScriptModule::setIsolated(bool on, const std::set<uint32_t>& bodies, const std::set<uint32_t>& breakables) {
    m_isolateOn = on;
    m_isolateBodies = on ? bodies : std::set<uint32_t>();
    m_drawListsStale = true; // paused, frameStart draws the change
#if KHY_ENABLE_JOLT
    if (m_rigidBreakables) m_rigidBreakables->setOnly(on, breakables);
#else
    (void)breakables;
#endif
}

bool ScriptModule::sizeBody(const std::string& key, uint32_t body, const glm::vec3& halfExtents) {
#if KHY_ENABLE_JOLT
    auto* rbm = m_app->getModule<RigidBodyModule>();
    const glm::vec3 half = glm::max(halfExtents, glm::vec3(0.01f));
    for (const Body& b : m_bodies)
        if (b.id == body && glm::distance(b.half, half) < 1e-4f) return true; // already that size (the handles moved it only)
    if (!rbm || !rbm->world().setBoxHalfExtents(body, half)) return false;
    m_placed.sizedBodies[key] = { half.x, half.y, half.z };
    m_bodyHome[body] = key;
    m_drawListsStale = true;
    for (Body& b : m_bodies)
        if (b.id == body) {
            b.half = half;
            bodyLookChanged(b);
        }
    return true;
#else
    (void)key;
    (void)body;
    (void)halfExtents;
    return false;
#endif
}

glm::vec3 ScriptModule::breakableShift(const std::string& key) const {
    const auto at = m_placed.movedBodies.find(key);
    return at == m_placed.movedBodies.end() ? glm::vec3(0.0f) : glm::vec3(at->second[0], at->second[1], at->second[2]);
}

void ScriptModule::shiftBreakable(const std::string& key, const glm::vec3& shift) {
#if KHY_ENABLE_JOLT
    // One piece (G943) back where it was made is not moved: its bonds come back with it (ScriptBreakables::setEdits).
    std::string home;
    uint32_t piece = 0;
    if (ScriptBreakables::splitPieceKey(key, home, piece) && glm::dot(shift, shift) < 1e-8f) {
        m_placed.movedBodies.erase(key);
        takeOutRemovedBodies();
        return;
    }
#endif
    m_placed.movedBodies[key] = { shift.x, shift.y, shift.z, 1.0f, 0.0f, 0.0f, 0.0f };
    takeOutRemovedBodies();
}

void ScriptModule::carryHiddenPieces(const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to) return;
    std::vector<std::string> carried;
    for (const std::string& key : m_placed.hiddenBodies)
        if (key.size() > from.size() + 1 && key.compare(0, from.size(), from) == 0 && key[from.size()] == '/')
            carried.push_back(to + key.substr(from.size()));
    if (carried.empty()) return;
    m_placed.hiddenBodies.insert(carried.begin(), carried.end());
    takeOutRemovedBodies();
}

bool ScriptModule::bodyUnseen(uint32_t body) const {
    for (const Body& b : m_bodies)
        if (b.id == body) return b.look == script_net::BodySpawn::Hidden && !m_showHidden;
    return false;
}

void ScriptModule::setBodyRemoved(const std::string& key, bool on) {
    if (on) {
        m_placed.removedBodies.insert(key);
        takeOutRemovedBodies();
        return;
    }
    m_placed.removedBodies.erase(key);
#if KHY_ENABLE_JOLT
    if (auto* rbm = m_app->getModule<RigidBodyModule>())
        for (const uint32_t id : m_takenOut[key]) rbm->world().setInWorld(id, true);
#endif
    m_takenOut.erase(key);
    takeOutRemovedBodies();
}

// What the script bodies and the breakables' pieces look like now, to the GPU: one mesh for the bodies, one bucket per
// changed group of pieces. update() runs it every frame; frameStart() runs it while the game is paused and an editor edit
// changed something (a body deleted, hidden or moved, a breakable deleted or moved): update() doesn't run then, and the
// old picture stayed (the real KD check, 19 Dec: a deleted road and a deleted sign kept showing). `mark` names the
// parts for the slow-frame log.
void ScriptModule::buildDrawLists(float dt, const std::function<void(const char*)>& mark) {
    // One mesh for every script body, rebuilt each frame (same approach as
    // khy_demo's crates: one draw instead of hundreds).
    static std::vector<Vertex> v, gv, sv, shv;
    static std::vector<uint32_t> idx, gidx, sidx, shidx;
    v.clear();
    idx.clear();
    gv.clear();
    gidx.clear();
    sv.clear();
    sidx.clear();
    shv.clear();
    shidx.clear();
    const bool fadedCast = m_app->lighting().seeThroughShadows;
    const uint32_t seeLayers = m_app->lighting().seeThroughLayers; // the camera's see-through: which layers it may hide
    // and, when the game asks for it, only what its camera's rays met (Lighting::seeThroughMetOnly), eased (Body::fade)
    easeSeeThrough(dt);
#if KHY_ENABLE_JOLT
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
        for (const Body& b : m_bodies) {
            if (b.look == script_net::BodySpawn::Hidden && !m_showHidden) continue;
            if (!rbm->world().exists(b.id) || m_hiddenBodyIds.count(b.id)) continue; // deleted or hidden in the editor
            if (m_isolateOn && !m_isolateBodies.count(b.id)) continue;               // the editor isolated something else
            const glm::mat4 t = rbm->world().transform(b.id);
            const bool glass = b.look != script_net::BodySpawn::Solid;
            // Shown hidden bodies: faint cyan glass, so they read as "not really there".
            const glm::vec3 color = b.look == script_net::BodySpawn::Hidden ? glm::vec3(0.3f, 0.9f, 1.0f) : b.color;
            const bool mayHide = !glass && seeLayers != 0u && (rbm->world().surface(b.id).layers & seeLayers) != 0u && (b.fade > 0.0f || b.fadeWhole > 0.0f);
            std::vector<Vertex>& vv = glass ? gv : mayHide ? sv : v;
            std::vector<uint32_t>& ii = glass ? gidx : mayHide ? sidx : idx;
            const size_t first = vv.size(), firstIndex = ii.size();
            switch (script_net::BodySpawn::Shape(b.shape)) {
            case script_net::BodySpawn::Shape::Sphere: appendSphere(t, b.half.x, color, vv, ii); break;
            case script_net::BodySpawn::Shape::Capsule: appendCapsule(t, b.half.x, b.halfHeight, color, vv, ii); break;
            case script_net::BodySpawn::Shape::Hull: appendTriangles(t, b.tris, color, vv, ii); break;
            case script_net::BodySpawn::Shape::Box: appendBox(t, b.half, color, vv, ii); break;
            }
            // The camera fade's shares of this body (camera_cutout.glsl cameraFadeShare, cameraFadeWhole; camera_fade::shareUv).
            if (mayHide)
                for (size_t i = first; i < vv.size(); ++i) vv[i].uv = camera_fade::shareUv(b.fade, b.fadeWhole);
            // Faded bodies stop casting once more than half faded, when the game says so (Lighting::seeThroughShadows).
            if (mayHide && !fadedCast && std::max(b.fade, b.fadeWhole) < 0.5f) {
                const uint32_t base = uint32_t(shv.size()), from = uint32_t(first);
                shv.insert(shv.end(), vv.begin() + std::ptrdiff_t(first), vv.end());
                for (size_t i = firstIndex; i < ii.size(); ++i) shidx.push_back(ii[i] - from + base);
            }
            // drawTranslucent: uv.x = how strongly the colour filters, uv.y = milkiness.
            if (glass)
                for (size_t i = first; i < vv.size(); ++i)
                    vv[i].uv = b.look == script_net::BodySpawn::Hidden ? glm::vec2(0.6f, 0.25f) : glm::vec2(0.4f, b.cloudy);
        }
        // Load bed sides a vehicle's art doesn't have (vehicle.spawn bedColor), riding with its body.
        for (const ScriptVehicle& sv0 : m_scriptVehicles) {
            if (sv0.shownWalls.empty() && sv0.ramp.length <= 0.0f) continue;
            const glm::mat4 t = vehicleDrawn(sv0); // (drawn with the body, between its ticks)
            const glm::mat4 gate = sv0.ramp.length > 0.0f ? t * sv0.ramp.gate(sv0.ramp.t) : t; // the tailgate folds onto the ramp
            const glm::mat4 tray = sv0.tray.tilt > 0.0f ? t * vehicleTrayTurn(sv0.tray.parts, sv0.tray.angle) : t; // turned up (vehicle.tip)
            for (const ScriptVehicle::ShownBox& w : sv0.shownWalls)
                appendBox((w.gate ? gate : w.tray ? tray : t) * glm::translate(glm::mat4(1.0f), w.center), w.halfExtents, w.color, v, idx);
            if (sv0.ramp.length > 0.0f) // its ramp (G490): under the deck, on its way, or down
                appendBox(t * sv0.ramp.board(sv0.ramp.t), glm::vec3(0.5f * sv0.ramp.width, 0.5f * sv0.ramp.thick, 0.5f * sv0.ramp.length), sv0.ramp.color, v, idx);
        }
    }
    if (m_rigidBreakables) {
        // Each bucket only when it changed (see m_pieces): the triangles are a soup, the indices just count up.
        mark("body mesh");
        static std::vector<ScriptBreakables::BucketChange> changed;
        // A bucket's renderer may still be drawn by a frame in flight: its buffers go once no frame reads them
        // (Application::retire). Freed here, under the GPU, they were b66's 10 vkDestroyBuffer "in use" errors
        // (dungeon spar, ScriptModule::update -> ~DynamicMeshRenderer).
        auto retirePiece = [this](PieceBucket& b) {
            if (b.mesh) m_app->retire(std::move(b.mesh));
        };
        if (m_rigidBreakables->meshBuckets(changed)) {
            for (auto& [key, b] : m_pieces) retirePiece(b);
            m_pieces.clear();
        }
        mark("breakable pieces moved into place");
        static std::vector<uint32_t> count, idxs;
        struct { uint32_t buckets = 0; uint64_t vertices = 0; } pieceStats; // this frame's uploads (KHY_PIECE_STATS)
        for (const ScriptBreakables::BucketChange& c : changed) {
            if (!c.verts || c.verts->empty()) {
                if (auto it = m_pieces.find(c.key); it != m_pieces.end()) {
                    retirePiece(it->second);
                    m_pieces.erase(it);
                }
                continue;
            }
            const std::vector<Vertex>& list = *c.verts;
            if (count.size() < list.size()) {
                const size_t was = count.size();
                count.resize(list.size());
                std::iota(count.begin() + std::ptrdiff_t(was), count.end(), uint32_t(was));
            }
            idxs.assign(count.begin(), count.begin() + std::ptrdiff_t(list.size()));
            PieceBucket& b = m_pieces[c.key];
            if (!b.mesh) b.mesh = std::make_unique<DynamicMeshRenderer>(*m_app);
            b.list = c.list;
            b.texture = c.texture;
            rhi::BindGroup picture{};
            if (c.texture)
                if (auto it = m_pieceTextures.find(m_rigidBreakables->texturePath(c.texture)); it != m_pieceTextures.end()) picture = it->second;
            b.mesh->setTexture(picture);
            // G873: only with its picture (cube.frag cuts; the untextured pipeline, glow.frag, knows no cut mark)
            b.cut = picture.handle && m_cutPictures.count(m_rigidBreakables->texturePath(c.texture)) != 0;
            b.indices = idxs.size();
            b.local = c.pieces != nullptr;
            if (b.local) {
                b.ranges.clear();
                for (const ScriptBreakables::PieceRange& r : *c.pieces) b.ranges.push_back({ r.item, r.chunk, r.first, r.count, r.centre, r.radius });
                b.box = MeshBox{}; // not in place: each piece is tested on its own (pieceDrawsOf)
            } else {
                b.ranges.clear();
                b.box = boxOf(list);
            }
            b.mesh->upload(list, idxs);
            ++pieceStats.buckets;
            pieceStats.vertices += list.size();
        }
        mark("breakable lists to the GPU");
        // G472 capture: KHY_PIECE_STATS=1 logs, every 60 frames, how many piece buckets were re-uploaded and how many vertices (bytes = x 48) went to
        // them a frame, and what is held in buckets now (the cost the instancing idea is about).
        static const bool wantStats = [] { const char* e = std::getenv("KHY_PIECE_STATS"); return e && e[0] == '1'; }();
        if (wantStats) {
            static uint32_t frames = 0;
            static uint64_t sumBuckets = 0, sumVertices = 0, maxVertices = 0;
            ++frames;
            sumBuckets += pieceStats.buckets;
            sumVertices += pieceStats.vertices;
            maxVertices = std::max<uint64_t>(maxVertices, pieceStats.vertices);
            if (frames % 60 == 0) {
                size_t held = 0, loose = 0, rest = 0, glass = 0, verts = 0;
                for (const auto& [key, pb] : m_pieces) {
                    (pb.list == 0 ? held : pb.list == 1 ? loose : pb.list == 2 ? glass : rest) += 1;
                    verts += pb.indices;
                }
                // G450: the live loose pieces against the cap (settings performance.maxLivePieces: 250 on the phone target), so a
                // proof run reads "live pieces <= cap" from the log.
                const RigidBreakables* rb = m_rigidBreakables ? &m_rigidBreakables->rigid() : nullptr;
                log::get("scripts")->info("piece stats: last 60 frames: {:.1f} buckets and {:.0f} vertices re-uploaded a frame (max {}); now {} buckets (held {}, loose {}, rest {}, glass {}), {} indices; "
                                          "live pieces {} of cap {}",
                                          double(sumBuckets) / 60.0, double(sumVertices) / 60.0, maxVertices, m_pieces.size(), held, loose, rest, glass, verts,
                                          rb ? rb->debrisCount() : size_t(0), rb ? rb->maxDebris : size_t(0));
                sumBuckets = sumVertices = maxVertices = 0;
            }
        }
    }
#endif
    m_batchIndices = idx.size();
    if (!idx.empty()) { m_batchBox = boxOf(v); m_batch->upload(v, idx); }
    m_batchSeeIndices = sidx.size();
    if (!sidx.empty()) { m_batchSeeBox = boxOf(sv); m_batchSee->upload(sv, sidx); }
    m_batchSeeShadowIndices = fadedCast ? 0 : shidx.size();
    if (m_batchSeeShadowIndices) { m_batchSeeShadowBox = boxOf(shv); m_batchSeeShadow->upload(shv, shidx); }
    m_glassIndices = gidx.size();
    if (!gidx.empty()) m_glass->upload(gv, gidx);
}

// While paused (the editor's pause) update() doesn't run: an edit's change is drawn here (buildDrawLists).
void ScriptModule::frameStart(const UpdateContext& ctx) {
    // The level's kept lightmaps (task 87) also while paused: the editor opens a scene paused, and update() does not run then.
    if (m_app && m_app->isPaused()) tickLightmaps(std::max(ctx.dt, 1.0f / 60.0f));
    // Paused, things placed or moved in the editor still stand in the physics where they are drawn: the overlap finder
    // and whatever lands on them see them (G924 on dbd4c24c8: a new copy's body came only on Play, a moved one's stayed).
    if (m_app && m_app->isPaused()) {
        holdPrefabBodiesPaused();
        syncAssetBodies(true);
    }
    if (!m_drawListsStale || !m_app || !m_app->isPaused()) return;
    m_drawListsStale = false;
    buildDrawLists(0.0f, [](const char*) {});
}

void ScriptModule::onInput(const InputEvent& event) {
    if (m_vm && event.type == EventType::WindowClosed && event.window != 0) m_vm->callHook("WindowClosed", event.window);
}

void ScriptModule::update(const UpdateContext& ctx) {
    if (m_restartWanted) { // khy.restart, asked last frame: never from inside the script that asked
        m_restartWanted = false;
        ++m_restarts;
        reloadAll();
    }
    const SlowScriptFrame slowFrame(m_vm.get());
    logVectorStats(m_vm.get());
    updateFlashes(ctx.dt);
    updateImpact(ctx.dt);
    updateVehicles(ctx.dt);
    updateHolds(); // G293: characters holding things (ScriptNesting.cpp)
    for (Document& d : m_documents)
        if (d.playerScale) applyDocumentScale(d); // the player may have moved "Menu and HUD size"
    m_dt = ctx.dt;
    m_time = static_cast<double>(ctx.totalTime);
    m_playClock += double(ctx.dt); // update() does not run while paused (spawnedInPlay)
    if (!m_inited) {
        m_inited = true;
        m_vm->callHook("Init");
    }
    if (!(m_placed.removedBodies.empty() && m_placed.hiddenBodies.empty() && m_placed.movedBodies.empty() && m_placed.sizedBodies.empty()) && (m_takeOutIn -= ctx.dt) <= 0.0f) {
        m_takeOutIn = 0.5f;
        takeOutRemovedBodies();
    }
    // The models placed in the editor (the level builder), once the game's own scripts have run.
    if (!m_addedPlaced) {
        m_addedPlaced = true;
        const std::map<std::string, std::string> added = m_placed.added;
        for (const auto& [key, asset] : added) {
            const auto at = m_placed.models.find(key);
            std::string why;
            if (!addEditorModel(key, asset, at != m_placed.models.end() ? at->second : PlacedOverride{}, &why))
                log::get(name())->warn("editor-placed model {} ({}) not placed: {}", key, asset, why);
        }
        if (!added.empty()) log::get(name())->info("{} model(s) placed in the editor", added.size());
        // Breakables moved into the scene (G906): their wreck files, put back after the scripts made the originals
        // (deleted by their keys).
        const std::map<std::string, std::string> wrecks = m_placed.sceneWrecks;
        for (const auto& [file, original] : wrecks) {
            std::string why;
            if (addSceneWreck(file, original, &why).empty()) log::get(name())->warn("scene breakable {} not put back: {}", file, why);
        }
        // The scene to start in (ScriptEditorScenes.cpp): the editor opens the one it had open; the game, game.json's
        // "startScene" (and the editor too when it had none open).
        const std::string start = currentProjectManifest(gameFolder()).startScene;
        const bool editor = dev::env("KHY_EDITOR") != nullptr;
        // The game itself starts only in game.json's scene: the one the editor last had open is the editor's, not the game's
        // (usability check 19 Dec: a scratch scene saved in the editor became where the game started).
        std::string first = editor && !m_placed.scene.empty() ? m_placed.scene : start;
        std::error_code ec;
        if (!first.empty() && !std::filesystem::exists(sceneFileOf(first), ec)) first = editor ? m_placed.scene : std::string();
        if (!editor && first.empty() && !m_placed.scene.empty()) m_placed.scene.clear(); // the game's own world, as the game has it
        if (!first.empty()) {
            std::string why;
            if (!openScene(first, &why)) log::get(name())->error("scene {} not opened: {}", first, why);
        } else {
            loadPathWater(); // the game's own world's streams (a scene's come with openScene)
        }
    }
    runSceneSwitch(); // scene.switch asked last frame
    tickLightmaps(ctx.dt); // the open scene's kept lightmaps (lightmaps/*.lightmap.json), once their copies stand
    if (!m_surfacesApplied) { // textures chosen in the editor for every copy of an asset: the game's C++ models too (task 158-7)
        m_surfacesApplied = true;
        applyAssetSurfaces();
    }
    updatePrefabs(ctx.dt); // prefab copies' parts follow them (ScriptPrefabs.cpp)
    updateInteractions(ctx.dt); // interactions.json changed on disk: read again (dev builds)
    updateProceduralSettings(ctx.dt); // editor_procedural.json to each new body
    updateObjectAnims(ctx.dt);  // things playing their own animations (interact.play)
    syncAssetBodies();          // "body" shapes: the colliders follow their copies (ScriptInteractions.cpp)
    // Polling for edits (hot reload) is compiled out of shipping builds, and off in an exported game (a play build:
    // the scan cost 6-9 ms a frame, 33 ms at worst, on the HD 4600 PC in CB's ring); the editor and dev runs keep it.
    // KHY_HOT_RELOAD=1 / 0 forces it on / off. A change of network role below still rescans.
    static const bool hotReload = [] {
        if (!dev::kEnabled) return false;
        if (const char* v = dev::env("KHY_HOT_RELOAD"); v && *v) return *v != '0';
        return !isExportedGame();
    }();
    bool rescan = hotReload && (m_scanTimer -= static_cast<double>(ctx.dt)) <= 0.0;
#if KHY_ENABLE_NET
    // Hosting, joining or leaving changes which scripts run here (sv_*).
    if (auto* net = m_app->getModule<NetModule>(); net && net->authority() != m_authority) {
        m_authority = net->authority();
        log("", m_authority ? "this game is the server now: loading sv_ scripts" : "joined a game: sv_ scripts run on the host");
        rescan = true;
    }
#endif
    syncNetRole();
    slowFrame.mark("checks");
    if (rescan) {
        static const uint32_t zone = Profiler::get().intern("Scripts.hotReloadScan");
        PartTime t(zone);
        m_scanTimer = 0.5; // hot reload: poll modification times twice a second
        scanFolder(true);
    }
    slowFrame.mark("hot reload scan");
    {
        static const uint32_t zone = Profiler::get().intern("Scripts.timers");
        PartTime t(zone);
        m_vm->updateTimers(m_time);
    }
    slowFrame.mark("timers");
    dispatchNet();
    dispatchClicks();
    checkBreaks();
    slowFrame.mark("net+clicks+breaks");
#if KHY_ENABLE_JOLT
    if (auto* rbm = m_app->getModule<RigidBodyModule>(); rbm && m_rigidBreakables) {
        KHY_PROFILE_SCOPE("Scripts.breakables"); // G467: a capture names the breakables' share of a long Scripts.update
        static const uint32_t zone = Profiler::get().intern("Scripts.breakables.update");
        PartTime t(zone);
        for (uint32_t id : m_rigidBreakables->update(ctx.dt, rbm->frameContacts())) m_vm->callHook("Break", int(id));
    }
    if (m_felling) m_felling->update(ctx.dt); // felling.*: falling tops drawn where they are, hinges tearing, TreeFall
    slowFrame.mark("breakables.update");
    // G450: the settings' cap on loose broken bits (0 = the engine default).
    if (m_rigidBreakables) {
        static const size_t defaultDebris = m_rigidBreakables->rigid().maxDebris; // the engine default, read before the first cap
        const EngineSettings* es = nullptr;
        if (auto* shell = m_app->getModule<GameShellModule>()) es = &shell->engineSettings();
        else if (auto* sm = m_app->getModule<SettingsModule>()) es = &sm->settings();
        const size_t cap = es && es->performance.maxLivePieces > 0.0f ? size_t(es->performance.maxLivePieces) : defaultDebris;
        m_rigidBreakables->rigid().maxDebris = cap;
        // G1029: the cap takes pieces out of view first: the camera shown (not the gameplay one the update may still hold).
        const Camera& cam = m_app->lastShownCamera();
        const glm::vec3 look = cam.target - cam.position;
        if (glm::dot(look, look) > 1e-8f) {
            // Half the screen's diagonal at a 2:1 aspect, so the corners of a wide screen count as in view.
            const float halfTan = std::tan(glm::radians(std::clamp(cam.fovDegrees, 10.0f, 170.0f)) * 0.5f);
            const float half = std::atan(halfTan * std::sqrt(1.0f + 4.0f));
            m_rigidBreakables->rigid().setTrimView(cam.position, glm::normalize(look), std::cos(std::min(half, 1.55f)));
        }
    }
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) updateWalkerLimbs(rbm->world());
    // Fast broken pieces meeting a character (RigidBreakables::DebrisHit): hook "DebrisHit" (hit) with
    // hit.character, hit.pos, hit.velocity, hit.speed, hit.mass, hit.energy (J), hit.breakable; and hook
    // "BreakableHit" (pos, velocity, hit) with the same hit, for a game that only wants where and how fast.
    if (m_rigidBreakables) {
        std::vector<RigidBreakables::DebrisHit> hits = m_rigidBreakables->rigid().takeDebrisHits();
        const bool debris = m_vm->hookCount("DebrisHit") > 0, breakableHit = m_vm->hookCount("BreakableHit") > 0;
        for (const RigidBreakables::DebrisHit& h : hits) {
            auto pushHit = [&h](lua_State* L) {
                lua_createtable(L, 0, 7);
                lua_pushinteger(L, lua_Integer(h.character));
                lua_setfield(L, -2, "character");
                ScriptVM::pushVec3(L, h.point);
                lua_setfield(L, -2, "pos");
                ScriptVM::pushVec3(L, h.velocity);
                lua_setfield(L, -2, "velocity");
                lua_pushnumber(L, static_cast<lua_Number>(glm::length(h.velocity)));
                lua_setfield(L, -2, "speed");
                lua_pushnumber(L, static_cast<lua_Number>(h.mass));
                lua_setfield(L, -2, "mass");
                lua_pushnumber(L, static_cast<lua_Number>(h.energy));
                lua_setfield(L, -2, "energy");
                lua_pushinteger(L, lua_Integer(h.object));
                lua_setfield(L, -2, "breakable");
            };
            if (debris)
                m_vm->callHookWith("DebrisHit", [&](lua_State* L) {
                    pushHit(L);
                    return 1;
                });
            if (breakableHit)
                m_vm->callHookWith("BreakableHit", [&](lua_State* L) {
                    ScriptVM::pushVec3(L, h.point);
                    ScriptVM::pushVec3(L, h.velocity);
                    pushHit(L);
                    return 3;
                });
        }
    }
    if (auto* rbm = m_app->getModule<RigidBodyModule>(); rbm && m_vm->hookCount("Contact") > 0) {
        int n = 0;
        for (const RigidWorld::Contact& c : rbm->frameContacts()) {
            if (n++ >= maxContactsPerFrame) break;
            m_vm->callHookWith("Contact", [&](lua_State* L) {
                lua_createtable(L, 0, 6);
                lua_pushinteger(L, lua_Integer(c.a));
                lua_setfield(L, -2, "a");
                lua_pushinteger(L, lua_Integer(c.b));
                lua_setfield(L, -2, "b");
                lua_pushnumber(L, static_cast<lua_Number>(c.speed));
                lua_setfield(L, -2, "speed");
                lua_pushinteger(L, lua_Integer(c.materialA));
                lua_setfield(L, -2, "materialA");
                lua_pushinteger(L, lua_Integer(c.materialB));
                lua_setfield(L, -2, "materialB");
                ScriptVM::pushVec3(L, c.point);
                lua_setfield(L, -2, "pos");
                return 1;
            });
        }
    }
#endif
    slowFrame.mark("debris+contact hooks");
    fireAnimHooks(); // anim.* players' events
    // Animation events (models.event) of the models scripts spawned.
    if (auto* models = m_app->getModule<ModelModule>(); models && !m_models.empty() && m_vm->hookCount("AnimEvent") > 0) {
        for (const ModelModule::ClipEventHit& hit : models->clipEvents()) {
            if (std::none_of(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == hit.instance; })) continue;
            const ModelData* d = models->model(models->instanceModel(hit.instance));
            m_vm->callHookWith("AnimEvent", [&](lua_State* L) {
                lua_createtable(L, 0, 3);
                lua_pushinteger(L, lua_Integer(hit.instance));
                lua_setfield(L, -2, "instance");
                lua_pushstring(L, d && hit.clip < int(d->animations.size()) ? d->animations[size_t(hit.clip)].name.c_str() : "");
                lua_setfield(L, -2, "clip");
                lua_pushstring(L, hit.name.c_str());
                lua_setfield(L, -2, "name");
                return 1;
            });
        }
    }
    if (auto* in = m_app->getModule<InputModule>(); in && in->promptSerial() != m_promptSerial) {
        // The player switched devices (or a game forced a style): prompts
        // built as markup need redoing. <prompt> elements redo themselves.
        m_promptSerial = in->promptSerial();
        m_vm->callHook("InputStyle", std::string(toString(in->promptStyle(0))));
    }
    if (m_cameraDone) {
        m_cameraDone = false;
        m_vm->callHook("CameraDone");
    }
    updateButtons();
    updateThings();
    slowFrame.mark("updates before Think");
    {
        KHY_PROFILE_SCOPE("Scripts.think");
        m_vm->callHook("Think", ctx.dt);
    }
    slowFrame.mark("Think");
    { KHY_PROFILE_SCOPE("Scripts.ragdolls"); m_ragdolls.update(ctx.dt); } // after Think: the scripts' hits and clips this frame drive the bodies
    pumpSceneLoads(); // scene.loadAsync's finished loads into the world, their functions called
    if (m_twod) m_twod->update(ctx.dt);
    { KHY_PROFILE_SCOPE("Scripts.water"); m_water->update(ctx.dt); }
    if (m_surf) m_surf->update(ctx.dt); // surfers (G371) on the shared clock's waves
    // The breaking waves' spray (G370): puffs off the lips and where they land, drawn by the scripts' particles.
    if (m_surf && m_surf->loaded() && m_app && m_surf->waves().spot().brk.spray > 0.0f) {
        m_surf->spray(ctx.dt, shownCamera().position, m_surfSpray);
        if (!m_surfSpray.empty()) {
            fxLibrary();
            for (const SurfSpray& p : m_surfSpray) m_fxEffects->smoke(p.position, p.velocity, glm::vec3(0.93f, 0.96f, 0.98f), p.radius, 1.4f, 0.5f);
        }
    }
    { KHY_PROFILE_SCOPE("Scripts.terrain"); m_terrain->update(ctx.dt, shownCamera().position); } // chunks for the camera shown (a cutscene's shot); collision after sculpting
    { KHY_PROFILE_SCOPE("Scripts.voxels"); m_voxels->update(ctx.dt); } // voxel chunks made on the workers: drawn and collided
    slowFrame.mark("ragdolls..voxels");
    scanNavDebris(ctx.dt); // nav.debris: resting rubble in and out of the navmesh (G543)
    {
        static const uint32_t zone = Profiler::get().intern("Scripts.sight");
        PartTime t(zone);
        if (m_sight) m_sight->update(ctx.dt); // sight.*: the checks due within the ray budget, the fades (G597)
    }
    {
        static const uint32_t zone = Profiler::get().intern("Scripts.nav.update");
        PartTime t(zone);
        if (m_nav && m_nav->dynamic()) m_nav->update(); // obstacles nav.obstacle and nav.debris added or removed: their tiles rebuilt
    }
    slowFrame.mark("nav.update");
    {
        static const uint32_t zone = Profiler::get().intern("Scripts.creatures");
        PartTime t(zone);
        stepCreatures(ctx.dt);
    }
    slowFrame.mark("creatures");
    {
        static const uint32_t zone = Profiler::get().intern("Scripts.crowd");
        PartTime t(zone);
        stepCrowd(ctx.dt);
    }
    slowFrame.mark("crowd");
    // The clouds drawn now (last frame's weather) dim the moonlit sky's glow (task 133b).
    m_clock->clock().cloudCover = m_app ? m_app->lighting().weather.clouds : 0.0f;
    m_clock->update(ctx.dt, *m_vm);                         // time of day: the sun, the sky, Dawn/Dusk/Hour hooks
    // G857 (2-PC run on 64bfb2a0a: on the client the day turned to night in about 40 s, though the showcase's day takes 15 minutes):
    // KHY_CLOCK_LOG=1 logs the clock every 5 s (hour, day length, running) on host and client, to see which side runs it fast.
    if (static const bool clockLog = std::getenv("KHY_CLOCK_LOG") && std::getenv("KHY_CLOCK_LOG")[0] == '1'; clockLog && m_clock->active() &&
        tickDown(m_clockLogIn, ctx.dt)) {
        const ScriptClock::Sync s = m_clock->syncState();
        log::get(name())->info("clock: hour {:.2f}, day length {:.0f} s, {}, frame dt {:.4f} s", double(s.hour), double(s.dayLength),
                               s.running ? "running" : "stopped", double(ctx.dt));
        m_clockLogIn = 5.0f;
    }
#if KHY_ENABLE_NET
    // A host sends its clock every few seconds while it runs (and once when it stops).
    if (auto* net = m_app->getModule<NetModule>(); net && net->role() == NetModule::Role::Host) {
        const bool on = m_clock->active();
        if ((on || m_clockWasSent) && (tickDown(m_clockSyncIn, ctx.dt) || on != m_clockWasSent)) {
            net->sendEvent(ScriptClock::kClockSyncEvent, ScriptClock::encode(m_clock->syncState()));
            m_clockSyncIn = 5.0f;
            m_clockWasSent = on;
        }
    }
#endif
    m_music.update(ctx.dt, *m_vm);                          // adaptive music: beats, bars, segments, stingers
    // What the player sees (a held or directed camera too, not only the game's own) is what streams in
    // and what the rain falls around.
    const glm::vec3 seen = shownCamera().position;
    m_world.update(ctx.dt, *m_vm, seen, shownCamera().target - seen);   // streamed worlds: cells load and unload around the foci
    m_weather.update(ctx.dt, *m_vm, seen, m_clock->active() ? m_clock->clock().hour : -1.0f); // weather: rain, snow, wind, light, lightning
    m_gen.update(*m_vm);                                    // world generator jobs that finished on the worker
    m_wfc.update(*m_vm);                                    // Wave Function Collapse jobs that finished on the worker
    m_timeline.update(ctx.dt, *m_vm);                       // timelines: events, bound values, spans, clips
    m_process.update(ctx.dt, *m_vm);                        // game process diagrams: timers, and what happened for the hooks
    if (m_zones.set().size() > 0 || m_zones.trackedCount() > 0) { // trigger areas: where the player, the bodies and the agents are now
        std::vector<ZoneSubject> subjects;
        collectZoneSubjects(subjects);
        m_zones.tracked(*m_vm, subjects);
        m_zones.update(ctx.dt, *m_vm, subjects);
    }
    if (m_dormancy.size() > 0) { // dormant buildings wake near the player (G430)
        std::vector<glm::vec3> viewers;
        // the same fallback as the world buttons: a game that gave no player position is seen by its camera's target
        if (m_playerFeet) viewers.push_back(m_playerFeet());
        else if (m_app) viewers.push_back(m_app->camera().target);
        m_dormancy.update(ctx.dt, *m_vm, viewers);
    }
    syncPartWires();
    m_wires.update(ctx.dt, *m_vm, m_zones);                // wires: delayed sends, zones as things
    m_fsm.update(ctx.dt);                                   // state machines (fsm.*) that step by themselves
    slowFrame.mark("clock..fsm");
    // Per-script CPU time this frame, smoothed for the panel.
    for (const auto& [source, total] : m_vm->cpuTimes()) {
        const double ms = (total - m_cpuLast[source]) * 1000.0;
        m_cpuLast[source] = total;
        double& shown = m_cpuMs[source];
        shown += (ms - shown) * 0.1;
    }

    buildDrawLists(ctx.dt, [&slowFrame](const char* what) { slowFrame.mark(what); });
    m_drawListsStale = false;
    // fx.*: emit for what scripts started this frame, then move every particle.
    if (m_fxLibrary) m_fxLibrary->update(ctx.dt, m_fxWind);
    if (m_fxEffects) syncFxLooks(); // particles drawn as a pack's models or pictures follow them
}

// The pictures of the breakables made so far, queued to be read, decoded and mip-mapped on workers (G474c: on the phone
// the 7 piece pictures added 4.9 s of load, decoded and mip-mapped on the main thread after the scripts). Called after
// each script of the first load; files already queued or taken are skipped. KHY_PIECES_AHEAD=0: not at all.
// KHY_PIECE_PICTURES_EARLY=0 (same-build before): as G474b, queued once the scripts ran and decoded only (the main thread
// makes the mips).
void ScriptModule::queuePiecePictures(bool scriptsDone) {
    if (!m_rigidBreakables || !m_rigidBreakables->textured) return;
    static const bool ahead = [] { const char* v = std::getenv("KHY_PIECES_AHEAD"); return !(v && std::string(v) == "0"); }();
    static const bool early = [] { const char* v = std::getenv("KHY_PIECE_PICTURES_EARLY"); return !(v && std::string(v) == "0"); }();
    if (!ahead || (!early && !scriptsDone)) return;
    const size_t items = m_rigidBreakables->itemCount();
    if (items < m_piecePicturesFrom) m_piecePicturesFrom = 0; // some were removed: look at them all again
    std::vector<std::string> files;
    for (const std::string& stored : m_rigidBreakables->pictures(m_piecePicturesFrom))
        if (!m_pieceTextures.count(stored) && m_piecePicturesQueued.insert(stored).second) files.push_back(resolveTexture(stored));
    m_piecePicturesFrom = items;
    if (files.empty()) return;
    if (early) texprefetch::queueWithMips(files, true);
    else texprefetch::queue(files);
}

// Each script body's camera-fade share (Body::fade) one step on: 1 when the camera's rays met it or a body of its
// fadeGroup this frame (or when the game fades by layer alone), else 0, reached over Lighting::seeThroughEase seconds.
void ScriptModule::easeSeeThrough(float dt) {
    const Lighting& lit = m_app->lighting();
    static std::vector<uint32_t> met, groups, forced;
    camera_fade::ease(m_bodies, lit.seeThroughBodies, lit.seeThroughMetOnly, dt, lit.seeThroughEase, met, groups, lit.seeThroughGroups, forced);
}

// A breakable's pieces the camera's see-through may hide: on its layers (Lighting::seeThroughLayers) and, when the
// game asks for it, met by its camera's rays this frame (Lighting::seeThroughMetOnly).
bool ScriptModule::seeThroughPieces(uint32_t breakable) const {
    const Lighting& lit = m_app->lighting();
    if (lit.seeThroughLayers == 0u || !m_rigidBreakables || (m_rigidBreakables->layersOf(breakable) & lit.seeThroughLayers) == 0u) return false;
    return !lit.seeThroughMetOnly ||
           std::find(lit.seeThroughObjects.begin(), lit.seeThroughObjects.end(), breakable) != lit.seeThroughObjects.end();
}

void ScriptModule::pieceDrawsOf(const PieceBucket& b, const Frustum* frustum, std::vector<DynamicMeshRenderer::PieceDraw>& out) const {
    out.clear();
    if (!m_rigidBreakables) return;
    for (const PieceBucket::Run& r : b.ranges) {
        const glm::mat4 m = m_rigidBreakables->pieceTransform(r.item, r.chunk);
        if (frustum) {
            const glm::vec3 c = glm::vec3(m * glm::vec4(r.centre, 1.0f));
            const float rad = r.radius * std::max({ glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])) });
            if (!frustum->intersectsAabb(c - glm::vec3(rad), c + glm::vec3(rad))) continue;
        }
        DynamicMeshRenderer::PieceDraw d;
        d.model = m;
        d.firstIndex = r.first;
        d.indexCount = r.count;
        out.push_back(d);
    }
}

void ScriptModule::render(const RenderContext& ctx) {
    // The camera's see-through may hide only what is on its layers (Lighting::seeThroughLayers): those draws carry
    // Lighting::kSeeThroughMark in their metallic (cube.frag takes it off). A breakable's pieces: the breakable's layers.
    // Only what the camera's frustum touches (a house's pieces behind you were all drawn, then clipped by the GPU).
    const Frustum view = Frustum::fromViewProj(ctx.proj * ctx.view);
    auto seen = [&view](const MeshBox& b) { return !b.valid() || view.intersectsAabb(b.lo, b.hi); };
    // KHY_SHADOW_SPLIT=1 (+ KHY_SCENE_SPLIT_PASSES=1 on a tile GPU): a GPU zone per part, "gpu: scene Scripts: <part>".
    auto part = [this](const char* name, auto&& draw) {
        const int z = m_app->beginSceneSplitNamed(std::string("scene Scripts: ") + name);
        draw();
        m_app->endSceneSplit(z);
    };
    part("bodies", [&] {
        if (m_batchIndices && seen(m_batchBox)) m_batch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.6f);
        if (m_batchSeeIndices && seen(m_batchSeeBox)) m_batchSee->draw(ctx, glm::mat4(1.0f), Lighting::kSeeThroughMark, 0.6f);
    });
    // G396: back faces of closed fracture pieces are culled (on by default since the phone A/B on 45d549a92: KD
    // town_wreck_walk, pieces pass 1.86-1.93 -> 1.47-1.50 ms, fps 33.6 -> 34.0, picture diff 0.02-0.03%). KHY_PIECE_CULL=0
    // turns it off for A/B runs. Front culling (the old mode 2, a winding check) is gone: the pieces wind the usual way, so
    // it drew their insides (the far house wall dark and flat in all three runs); any value but 0 is back culling.
    // See-through pieces are never culled: the cut wall shows their inside.
    static const int pieceCull = [] { const char* e = std::getenv("KHY_PIECE_CULL"); return e && *e && khy::toInt(e) == 0 ? 0 : 1; }();
    part("pieces", [&] {
        for (const auto& [key, b] : m_pieces) {
            if (b.list == 2 || !b.indices || !seen(b.box)) continue;
            const bool mayHide = seeThroughPieces(uint32_t(key >> 32));
            b.mesh->setFaceCull(mayHide ? 0 : pieceCull);
            const float marks = (mayHide ? Lighting::kSeeThroughMark : 0.0f) + (b.cut ? Lighting::kAlphaCutMark : 0.0f);
            if (b.local) { // G472
                pieceDrawsOf(b, &view, m_pieceDrawScratch);
                if (m_pieceDrawScratch.empty()) continue;
                b.mesh->usePieceDraws(&m_pieceDrawScratch);
                b.mesh->draw(ctx, glm::mat4(1.0f), marks, 0.6f);
                b.mesh->usePieceDraws(nullptr);
                continue;
            }
            b.mesh->draw(ctx, glm::mat4(1.0f), marks, 0.6f);
        }
    });
    part("terrain", [&] { m_terrain->render(ctx); });
    part("voxels", [&] { m_voxels->render(ctx); });
    part("water", [&] { m_water->render(ctx); });
    // The breaking waves ride the drawn sea's small waves (water.sea), when there is one.
    if (m_surf && m_surf->loaded()) {
        const OceanWaves* sea = nullptr;
        for (const auto& l : m_water->lakes())
            if (l->sea) sea = &l->waves;
        m_surf->render(ctx, sea, m_water->time());
    }
}

void ScriptModule::renderTranslucent(const RenderContext& ctx) {
    // The camera's see-through: the walls on its layers that it leaves partly there, blended over what is behind them
    // (cube.frag left those pixels out; DynamicMeshRenderer::drawSeeThroughFade).
    if (const uint32_t seeLayers = m_app->lighting().seeThroughLayers; seeLayers != 0u) {
        m_batchSee->prepareSeeThroughFade(); // from the fade's first frame on, not the first wall it meets (no hitch then)
        if (m_batchSeeIndices) m_batchSee->drawSeeThroughFade(ctx, glm::mat4(1.0f), Lighting::kSeeThroughMark, 0.6f);
        for (const auto& [key, b] : m_pieces) {
            if (b.list == 2 || !b.indices) continue;
            if (!seeThroughPieces(uint32_t(key >> 32))) continue;
            if (b.local) { // G472
                pieceDrawsOf(b, nullptr, m_pieceDrawScratch);
                if (m_pieceDrawScratch.empty()) continue;
                b.mesh->usePieceDraws(&m_pieceDrawScratch);
                b.mesh->drawSeeThroughFade(ctx, glm::mat4(1.0f), Lighting::kSeeThroughMark, 0.6f);
                b.mesh->usePieceDraws(nullptr);
                continue;
            }
            b.mesh->drawSeeThroughFade(ctx, glm::mat4(1.0f), Lighting::kSeeThroughMark, 0.6f);
        }
    }
    if (m_glassIndices) m_glass->drawTranslucent(ctx, glm::mat4(1.0f), 0.05f);
    for (const auto& [key, b] : m_pieces)
        if (b.list == 2 && b.indices) b.mesh->drawTranslucent(ctx, glm::mat4(1.0f), 0.05f);
    if (m_fxEffects) m_fxEffects->draw(ctx);
}

ParticleLibrary& ScriptModule::fxLibrary() {
    if (!m_fxLibrary) {
        m_fxEffects = std::make_unique<ParticleEffects>(*m_app, kFxParticles);
        m_fxLibrary = std::make_unique<ParticleLibrary>(*m_fxEffects);
#if KHY_ENABLE_JOLT
        // Layers with collide: true bounce off (and flakes settle on) the physics world.
        if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
            m_fxEffects->sim().setCollider([rbm](const glm::vec3& from, const glm::vec3& to, glm::vec3& hit, glm::vec3& normal) {
                const glm::vec3 d = to - from;
                const float len = glm::length(d);
                if (len < 1e-5f) return false;
                const RigidWorld::RayHit h = rbm->world().raycast(from, d / len, len);
                if (!h.hit) return false;
                hit = h.point;
                normal = h.normal;
                return true;
            });
        }
#endif
    }
    return *m_fxLibrary;
}

void ScriptModule::renderOverlay(const RenderContext& ctx) {
    if (m_twod && !m_app->glTier()) m_twod->render(ctx); // the 2D layer (ENG-F19), over the 3D view and under the UI
}

void ScriptModule::renderOverDisplay(const RenderContext& ctx) {
    if (m_twod) m_twod->render(ctx); // the GL tier's place for it: the same picture, before the UI
}

void ScriptModule::renderShadow(const ShadowRenderContext& ctx) {
    // Each cascade draws only the meshes whose box touches its light frustum (a far cascade used to draw every piece of every wall).
    const Frustum light = Frustum::fromViewProj(ctx.lightViewProj);
    auto seen = [&light](const MeshBox& b) { return !b.valid() || light.intersectsAabb(b.lo, b.hi); };
    static const uint32_t zoneBatches = Profiler::get().intern("Scripts.shadow.batches");
    static const uint32_t zonePieces = Profiler::get().intern("Scripts.shadow.pieces");
    static const uint32_t zoneGround = Profiler::get().intern("Scripts.shadow.terrain+voxels");
    std::optional<PartTime> part(std::in_place, zoneBatches);
    if (m_batchIndices && seen(m_batchBox)) m_batch->drawShadow(ctx, glm::mat4(1.0f));
    if (m_app->lighting().seeThroughShadows) {
        if (m_batchSeeIndices && seen(m_batchSeeBox)) m_batchSee->drawShadow(ctx, glm::mat4(1.0f));
    } else if (m_batchSeeShadowIndices && seen(m_batchSeeShadowBox)) {
        m_batchSeeShadow->drawShadow(ctx, glm::mat4(1.0f)); // the faded ones that are still less than half faded
    }
    part.reset();
    part.emplace(zonePieces);
    for (const auto& [key, b] : m_pieces) {
        if (b.list == 2 || !b.indices || !seen(b.box)) continue;
        if (b.local) { // G472: each piece the cascade touches, with its matrix
            pieceDrawsOf(b, &light, m_pieceDrawScratch);
            if (m_pieceDrawScratch.empty()) continue;
            b.mesh->usePieceDraws(&m_pieceDrawScratch);
            b.mesh->drawShadow(ctx, glm::mat4(1.0f));
            b.mesh->usePieceDraws(nullptr);
            continue;
        }
        b.mesh->drawShadow(ctx, glm::mat4(1.0f));
    }
    part.reset();
    part.emplace(zoneGround);
    m_terrain->renderShadow(ctx);
    m_voxels->renderShadow(ctx);
}

// A developer panel (the showcase's, the scripts') open over the middle of
// the screen hides the game's UI under it: ImGui draws after RmlUi. The
// world-button prompt is what the player must see to start or stop a
// game, so when a panel covers it, it is drawn again on top, in the same
// place, as text (task 166b: "E Start target practice" was behind the panel).
void ScriptModule::drawButtonOverPanels() {
    if (m_buttonShown.empty() || m_buttonPlain.empty() || !m_buttonDoc) return;
    const ui::Element t = m_buttonDoc.find("t");
    if (!t) return;
    const auto* ui = m_app->getModule<UiModule>();
    if (!ui) return;
    const ui::Box box = t.box(ui::Area::Border);
    const glm::vec2 at = box.at(), size = box.size();
    if (size.x <= 0.0f || size.y <= 0.0f) return;
    const glm::vec2 lo0 = ui->fromContext(glm::vec2(at.x, at.y)), hi0 = ui->fromContext(glm::vec2(at.x + size.x, at.y + size.y));
    if (!gui::hasContext()) return;
    const char* cover = nullptr;
    gui::dock::Window w;
    for (int i = 0; gui::dock::windowAt(i, w); ++i) {
        if (!w.wasActive || w.hidden || (w.flags & gui::WindowFlags::Tooltip)) continue;
        // A docked panel is a child of its dock node's host window, and the
        // host has no background of its own (task 166c: a panel docked from
        // imgui.ini covered the prompt and neither counted). Count docked
        // panels; skip other children, other see-through windows, and a
        // dock space over the whole view (the editor's: it covers all).
        const bool docked = w.dockActive;
        if (!docked && (w.flags & (gui::WindowFlags::ChildWindow | gui::WindowFlags::NoBackground))) continue;
        if (w.dockHost) continue;
        if (w.pos.x < hi0.x && lo0.x < w.pos.x + w.size.x && w.pos.y < hi0.y && lo0.y < w.pos.y + w.size.y) { // the rectangles overlap
            cover = w.name;
            break;
        }
    }
    if (!cover) {
        m_buttonCoveredBy.clear();
        return;
    }
    if (m_buttonCoveredBy != cover) {
        // Once per panel: says why the prompt is drawn twice (checks read it).
        m_buttonCoveredBy = cover;
        log::get(name())->info("world button prompt under the panel '{}': drawn on top", m_buttonCoveredBy);
    }
    gui::DrawList dl = gui::foregroundDrawList();
    const float fs = gui::fontSize() * 1.35f;
    const glm::vec2 text = gui::fontTextSize(gui::font(), fs, m_buttonPlain.c_str());
    const glm::vec2 mid((lo0.x + hi0.x) * 0.5f, (lo0.y + hi0.y) * 0.5f);
    const glm::vec2 pad(fs * 0.8f, fs * 0.35f);
    const glm::vec2 lo(mid.x - text.x * 0.5f - pad.x, mid.y - text.y * 0.5f - pad.y), hi(mid.x + text.x * 0.5f + pad.x, mid.y + text.y * 0.5f + pad.y);
    dl.addRectFilled(lo, hi, ui::srgb(16.0f / 255.0f, 19.0f / 255.0f, 30.0f / 255.0f, 236.0f / 255.0f), fs * 0.4f); // the RmlUi box's #10131ee0, as the screen shows it
    dl.addText(gui::font(), fs, glm::vec2(lo.x + pad.x, lo.y + pad.y), khy::ui::rgba(255, 255, 255, 255), m_buttonPlain.c_str());
}

// Every frame in dev builds, even with the Scripts panel hidden (task 166c:
// called from renderUi() it ran only while that panel was open, so the
// prompt was never drawn over the showcase's panel on soucouyant).
void ScriptModule::renderUiOverlay() { drawButtonOverPanels(); }

void ScriptModule::renderUi() {
    const float s = gui::fontSize() / 13.0f;
    gui::setNextWindowSize(glm::vec2(420 * s, 320 * s), gui::Cond::FirstUseEver);
    if (!gui::begin(ui::title(tb::Code, "Scripts (Lua)").c_str())) { gui::end(); return; }
    gui::text("Folder: %s   (edit a file and save: it reloads)", m_dir.c_str());
    gui::text("Memory %.1f KB, bodies %zu, models %zu, breakables %zu, UI %zu, errors %zu", double(m_vm->memoryUsed()) / 1024.0,
                m_bodies.size(), m_models.size(), m_breakables.size(), m_documents.size(), m_vm->errors().size());
    for (const ScriptFile& f : m_files) {
        const bool stopped = std::find(m_vm->stoppedScripts().begin(), m_vm->stoppedScripts().end(), f.path) != m_vm->stoppedScripts().end();
        gui::textColored(f.ok ? glm::vec4(0.5f, 1, 0.5f, 1) : glm::vec4(1, 0.4f, 0.4f, 1), "%s %s", stopped ? "STOP" : f.ok ? "OK  " : "ERR ", f.path.c_str());
        gui::sameLine();
        gui::textDisabled("%.2f ms", m_cpuMs[f.path]);
        gui::sameLine();
        gui::pushId(f.path.c_str());
        if (ui::iconButton(tb::Refresh, "reload", "Load this script again from its file. The console below says when it did.")) {
            for (ScriptFile& g : m_files)
                if (g.path == f.path) {
                    g.ok = m_vm->reloadFile(g.path);
                    // A line every time, so the click is seen to work (U3 sweep b47: no feedback).
                    const std::string said = "reloaded " + std::filesystem::path(g.path).filename().string() + (g.ok ? ": OK" : ": it has an error (red line above)");
                    m_console.push_back(said);
                    log::get(name())->info("{}", said);
                }
        }
        gui::popId();
    }
    if (ui::button(tb::Refresh, "Reload all", "Load every script again from its file. The console below says when it did.")) {
        reloadAll();
        size_t bad = 0;
        for (const ScriptFile& f : m_files) bad += f.ok ? 0u : 1u;
        const std::string said = "reloaded " + std::to_string(m_files.size()) + (m_files.size() == 1 ? " script" : " scripts") +
                                 (bad ? ", " + std::to_string(bad) + " with an error" : std::string(": all OK"));
        m_console.push_back(said);
        log::get(name())->info("{}", said);
    }
    gui::sameLine();
    if (ui::button(tb::Brush, "Clear console", "Empties the console text and forgets the script errors listed above it, so you start from a clean list when you try your fix. Does not stop any script.")) { m_console.clear(); m_vm->clearErrors(); }
    gui::sameLine();
    gui::checkbox("Show invisible bodies", &m_showHidden);
    ui::tip("Draw the physics bodies scripts made invisible.");
    gui::separator();
    const float footer = gui::frameHeightWithSpacing();
    gui::beginChild("console", glm::vec2(0, -footer), true);
    for (const std::string& line : m_console) {
        const bool err = line.find("ERROR:") != std::string::npos;
        if (err) gui::pushStyleColor(gui::StyleColor::Text, glm::vec4(1, 0.45f, 0.45f, 1));
        gui::textWrapped("%s", line.c_str());
        if (err) gui::popStyleColor();
    }
    if (gui::scrollY() >= gui::scrollMaxY() - 4) gui::setScrollHereY(1.0f);
    gui::endChild();
    // The console line runs in its own globals, or in one script's (to
    // look at or poke its state: print(score)).
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.3f);
    const bool targetOpen = gui::beginCombo("##target", std::filesystem::path(m_consoleTarget).filename().string().c_str());
    ui::tip("Where the console line runs: its own globals, or one script's (to look at or change its state).");
    if (targetOpen) {
        if (gui::selectable("console", m_consoleTarget == "console")) m_consoleTarget = "console";
        for (const ScriptFile& f : m_files)
            if (gui::selectable(std::filesystem::path(f.path).filename().string().c_str(), m_consoleTarget == f.path)) m_consoleTarget = f.path;
        gui::endCombo();
    }
    gui::sameLine();
    gui::setNextItemWidth(-1);
    // The Lua console: compiled out of shipping builds (khy/DevTools.h).
    if constexpr (dev::kEnabled) {
    const bool runIt = gui::inputTextWithHint("##lua", "Lua, e.g. print(camera.position())  (Enter runs)", m_consoleInput, sizeof(m_consoleInput),
                                                gui::InputTextFlags::EnterReturnsTrue);
    ui::tip("Type Lua and press Enter: it runs in the game now, and what it prints shows above.");
    if (runIt) {
        consoleRun(m_consoleInput);
        m_consoleInput[0] = 0;
        gui::setKeyboardFocusHere(-1);
    }
    }
    gui::end();
}

void ScriptModule::consoleRun(const std::string& line) {
    if (!m_vm) return;
    m_console.push_back("> " + line);
    m_vm->runString(line, m_consoleTarget);
}

// mist.ground(true): where the script's terrain is, the mist lies on it; elsewhere on its flat base.
std::function<float(float, float)> ScriptModule::mistGround() {
    return [this](float x, float z) {
        const GroundMist* mist = m_app ? m_app->groundMist() : nullptr;
        const float base = mist ? mist->settings().baseHeight : 0.0f;
        if (!m_terrain) return base;
        if (const Terrain* t = m_terrain->terrain()) return t->contains(x, z) ? t->heightAt(x, z) : base;
        float h = base;
        if (TerrainStream* stream = m_terrain->stream(); stream && stream->heightAt(x, z, h)) return h;
        return base;
    };
}

// button.*: which button is in reach, its prompt, and a press of its action.
void ScriptModule::updateButtons() {
    // sign.*: on the players' UI, seen from the camera drawn last frame (a camera.hold shot such as the CB lobby
    // room, not the gameplay camera far away: PC check 2026-12-01, friends' name signs never showed there)
    // Not over a menu that covers the game (KD phone n111: the foreman's name tag over the Pause menu).
    if (const auto* shell = m_app->getModule<GameShellModule>()) m_signs.setCovered(shell->coversGame());
    if (auto* ui = m_app->getModule<UiModule>()) m_signs.show(*ui, shownCamera());
    m_buttonFocus = 0;
    if (m_worldButtons.size() > 0) {
        const glm::vec3 feet = m_playerFeet ? m_playerFeet() : m_app->camera().target;
        m_buttonFocus = m_worldButtons.focus(feet);
    }
    // With the shared interaction system (task 208) a button is one of its
    // things: the same focus, prompt and press as everything else you can use.
    if (auto* im = m_app->getModule<InteractionModule>()) {
        const glm::vec3 feet = m_playerFeet ? m_playerFeet() : m_app->camera().target;
        for (const WorldButtons::Button& wb : m_worldButtons.all()) {
            if (!wb.enabled) continue;
            const glm::vec3 d = wb.position - feet;
            if (d.x * d.x + d.z * d.z > (wb.reach + 4.0f) * (wb.reach + 4.0f)) continue; // far: not offered
            Interactable t;
            t.owner = "button:" + wb.owner;
            t.world = glm::translate(glm::mat4(1.0f), wb.position);
            t.half = glm::vec3(0.05f);
            t.reach = wb.reach;
            t.above = t.below = wb.reach + 1.0f; // as WorldButtons::focus
            t.priority = 1;                      // a game's start / stop wins over the crates round it
            t.outline = false;                   // the script builds what it looks like; its box is unknown
            InteractAction a;
            a.id = "press";
            a.label = wb.label;
            a.input = wb.action;
            t.actions.push_back(std::move(a));
            const int id = wb.id;
            t.onAction = [this, id](const Interactable&, const InteractAction&) {
                const WorldButtons::Button* pb = m_worldButtons.find(id);
                if (!pb || !pb->callback) return;
                const int ref = pb->callback;
                const std::string owner = pb->owner;
                m_vm->callRef(ref, owner, [id](lua_State* L) {
                    lua_pushinteger(L, id);
                    return 1;
                });
            };
            im->things().offer(std::to_string(wb.id), std::move(t));
        }
        if (!m_buttonShown.empty()) m_buttonDoc.hide();
        m_buttonShown.clear();
        m_buttonPlain.clear();
        return;
    }
    const WorldButtons::Button* b = m_buttonFocus ? m_worldButtons.find(m_buttonFocus) : nullptr;
    // A menu open (the pause menu, a settings screen): no prompt, no press.
    auto* ui = m_app->getModule<UiModule>();
    const auto* shell = m_app->getModule<GameShellModule>();
    const bool menu = shell && shell->menuOpen();
    const bool line = b && !menu && b->prompt; // button.prompt(id, false): the game says it itself, the press still works
    std::string want;
    if (line) want = "<prompt action=\"" + b->action + "\" label=\"\"/> " + b->label;
    m_buttonPlain.clear();
    if (line) {
        if (auto* input = m_app->getModule<InputModule>()) {
            const std::vector<ButtonPrompts::Glyph> g = input->prompts().actionGlyphs(input->promptStyle(0), input->map(0), b->action);
            if (!g.empty() && !g.back().text.empty()) m_buttonPlain = g.back().text + "  ";
        }
        m_buttonPlain += b->label;
    }
    if (want != m_buttonShown && ui && ui->running()) {
        if (!m_buttonDoc) {
            // Low in the middle, clear of the controls bar and of a game's own
            // panel at the bottom (task 166b: the range's panel hid it at 22%):
            // the same place every game.
            static const char* kRml = R"(<rml><head><style>
body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
#p { position: absolute; left: 0; right: 0; bottom: 31%; text-align: center; }
#t { display: inline-block; padding: 7dp 16dp; background-color: #10131ee0; border-radius: 8dp; font-size: 19dp; color: #ffffff; }
</style></head><body><div id="p"><span id="t"></span></div></body></rml>)";
            m_buttonDoc = ui->loadText(kRml, (std::filesystem::path(m_dir) / "world_buttons.rml").generic_string());
        }
        if (m_buttonDoc) {
            m_buttonDoc.find("t").setMarkup(want);
            if (want.empty()) m_buttonDoc.hide();
            else m_buttonDoc.show(true);
        }
        m_buttonShown = want;
    }
    if (!b || menu || !b->callback) return;
    auto* in = m_app->getModule<InputModule>();
    if (!in || !in->map(0).pressed(b->action)) return;
    const int id = b->id, ref = b->callback;
    const std::string owner = b->owner;
    m_vm->callRef(ref, owner, [id](lua_State* L) {
        lua_pushinteger(L, id);
        return 1;
    });
}

void ScriptModule::shutdown() {
    if (m_vm && m_inited) m_vm->callHook("Shutdown");
    clearFxLooks();
    if constexpr (dev::kEnabled) {
        DevConsole::get().removeOwnersStartingWith("lua:"); // they call into this VM
        DevConsole::get().setFlagListener({});
    }
    m_loadJobs.reset(); // loads in flight finish or are skipped before what they read goes
    if (m_app) {
        releaseAll();
        m_signs.closePage();
        if (auto* ui = m_app->getModule<UiModule>()) ui->setPathResolver({});
        m_app->setCameraDirector({});
        m_app->setProbeAlbedoSource(this, {});
    }
    m_water.reset();
    m_surf.reset();
    unbindRigidReplication();
    dropAssetBodies();         // the "body" shapes' boxes, before the physics world goes
    if (m_rigidBreakables) MaterialLibrary::shared().setBodyLookup({});
    m_felling.reset();         // felling.*'s pieces and bodies, before the physics world (and the models) go
#if KHY_ENABLE_JOLT
    if (m_bodyNamer && m_app)
        if (auto* rbm = m_app->getModule<RigidBodyModule>()) rbm->removeBodyNamer(m_bodyNamer);
    m_bodyNamer = 0;
#endif
    m_rigidBreakables.reset(); // before the physics world goes
    m_buttonDoc.close();
    m_scoreDoc.close(); // the pickups' score line
    for (ui::Document& d : m_linesDocs) d.close(); // impact.lines
    if (m_hitStopLeft > 0.0f && m_app) m_app->setTimeScale(m_hitStopRestore); // a hit-stop cut short
    m_hitStopLeft = 0.0f;
    if (m_app && m_mistOnTerrain && m_app->groundMist()) m_app->groundMist()->setGround({}); // it read this module's terrain
    m_mistOnTerrain = false;
    m_voxels.reset();  // before the physics world goes (its jobs read the terrain: before that too)
    m_terrain.reset(); // before the physics world goes
    m_twod.reset();
    m_batch.reset();
    m_batchSee.reset();
    m_batchSeeShadow.reset();
    m_pieces.clear();
    m_glass.reset();
}

void ScriptModule::setEditing(bool editing) {
    if (editing == m_editing) return;
    m_editing = editing;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    if (!editing) { // Play: what is shown now is the scene the editor gets back
        std::map<uint32_t, bool> shown;
        for (const ModelModule::InstanceId id : models->instanceIds()) shown[id] = models->instanceVisible(id);
        m_playRestore.start(std::move(shown));
    } else if (m_playRestore.playing()) { // the editor is back: Shown as it was before Play
        const auto ids = models->instanceIds();
        const std::set<ModelModule::InstanceId> alive(ids.begin(), ids.end());
        for (const auto& [id, was] : m_playRestore.stop([&](uint32_t id, bool& now) {
                 if (!alive.count(id)) return false;
                 now = models->instanceVisible(id);
                 return true;
             }))
            models->setVisible(id, was);
    }
}

} // namespace khy
