// ScriptModule's v2 bindings (docs/SCRIPTING.md): models, FEMFX breakables,
// RmlUi documents, scenes and networking. The core bindings (khy, physics,
// audio, input, camera) are in ScriptModule.cpp.
//
// Every binding follows the same rules:
// - What a script makes is remembered with the script's name, and
//   releaseScript() takes it all back out when the script is reloaded,
//   unloaded or stopped. A per-script budget caps each kind.
// - A script only changes what it made itself (an id from another script,
//   or a made-up one, is an error naming the id).
// - Anything that can fail for reasons outside the script (a pack that
//   isn't installed, a scene that doesn't exist) returns nil plus the
//   reason, so a script can carry on; a wrong argument raises an error.
// - Paths a script names stay inside the game's folders: no absolute
//   paths, no "..".
#include "DebugUi.h"
#include "khy/GameManifest.h"
#include "khy/Isolation.h"
#include "khy/Text.h"
#include "khy/ui/Ring.h"
#include "khy/DevTools.h"
#include "khy/LuaAux.h"
#include "khy/MaterialGraph.h"
#include "khy/MaterialLibrary.h"
#include "khy/RigidBreakables.h"
#include "khy/Parse.h"
#include "khy/Profiler.h"
#include "khy/ProjectHistory.h"
#include "khy/RuntimeFolder.h"
#include "khy/modules/ScriptModule.h"
#include "khy/UserData.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/MotionLimits.h"
#include "khy/Mocap.h"
#include "khy/Application.h"
#include "khy/GroundMist.h"
#include "khy/DataFile.h"
#include "khy/Log.h"
#include "khy/ParticleLibrary.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/RmlTextSafety.h"
#include "khy/ShadingRate.h"
#include "khy/modules/AudioModule.h"
#include "khy/WeaponSounds.h"
#include "khy/modules/GameShellModule.h"
#include "khy/ai/AiScript.h"
#include "khy/ModelShape.h"
#include "khy/ShapeCook.h"
#include "khy/UnityModelFind.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/modules/UiModule.h"
#include "khy/ChargedStrike.h"
#include "khy/LuaCharge.h"
#if KHY_ENABLE_FEMFX
#include "khy/FracturePattern.h"
#include "khy/modules/PhysicsModule.h"
#endif
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#endif
#if KHY_ENABLE_NET
#include "khy/modules/NetModule.h"
#endif

#include <cctype>
#include <chrono>
#include <future>
#include <thread>
#include <functional>
#include <optional>
#include <set>
#include <unordered_set>
#include <unordered_map>
#include <memory>
#include <string>

#include <lua.h>
#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstring>

namespace khy {

namespace {

// A path a script may name: relative, inside its base folder.
bool safeRelativePath(const std::string& path) {
    if (path.empty() || path.size() > 512) return false;
    const std::filesystem::path p(path);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p)
        if (part == "..") return false;
    return path.find('\\') == std::string::npos && path.find(':') == std::string::npos;
}

// "back-out", "elastic-in-out", "linear" -> a curve and its eased end (ui.animate, ENG-F45).
bool uiTween(const std::string& name, ui::Curve& curve, ui::Ease& ease) {
    if (name == "linear") {
        curve = ui::Curve::Linear;
        ease = ui::Ease::InOut;
        return true;
    }
    static const std::pair<const char*, ui::Curve> curves[] = {
        { "quadratic", ui::Curve::Quadratic }, { "cubic", ui::Curve::Cubic },       { "quartic", ui::Curve::Quartic },
        { "quintic", ui::Curve::Quintic },     { "sine", ui::Curve::Sine },         { "circular", ui::Curve::Circular },
        { "exponential", ui::Curve::Exponential }, { "back", ui::Curve::Back },     { "elastic", ui::Curve::Elastic },
        { "bounce", ui::Curve::Bounce },
    };
    for (const auto& [c, type] : curves) {
        const std::string n = c;
        if (name == n + "-in") ease = ui::Ease::In;
        else if (name == n + "-out" || name == n) ease = ui::Ease::Out;
        else if (name == n + "-in-out") ease = ui::Ease::InOut;
        else continue;
        curve = type;
        return true;
    }
    return false;
}

std::string baseDir() {
    const char* base = khy::runtimeBasePath();
    return base ? base : "";
}

// Script ids are plain integers; this reads one or raises a clear error.
int checkId(lua_State* L, int index, const char* what) {
    if (!lua_isinteger(L, index)) khy::luaError(L, "%s: expected an id (an integer), got %s", what, luaL_typename(L, index));
    return int(lua_tointeger(L, index));
}

glm::mat4 placement(const glm::vec3& pos, float yawDegrees, const glm::vec3& scale) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
    m = glm::rotate(m, glm::radians(yawDegrees), glm::vec3(0, 1, 0));
    return glm::scale(m, scale);
}

// `scale` may be a number (uniform) or a Vec.
glm::vec3 fieldScale(lua_State* L, int table, float fallback) {
    return ScriptVM::fieldVec3(L, table, "scale", glm::vec3(fallback));
}

} // namespace

// One listener for every script document: a click anywhere in a document
// is matched against the ui.onClick handlers of the clicked element and its
// parents, and run at the next update (not inside the UI's event dispatch).
void ScriptModule::heardClick(const ui::ElementEvent& event) {
    ui::Element e = event.target();
    const ui::Document doc = e.document();
    if (!doc) return;
    const int id = doc.root().attributeInt("data-khy-script-doc", 0);
    if (event.type == "dragdrop") { // ui.onDrop (ENG-F43): the dragged element landed on e or a parent
        const ui::Element dragged = event.dragged();
        if (!dragged || dragged.id().empty()) return;
        for (; e && e != doc.root(); e = e.parent())
            if (!e.id().empty()) queueDrop(id, e.id(), dragged.id());
        return;
    }
    for (; e && e != doc.root(); e = e.parent())
        if (!e.id().empty()) queueClick(id, e.id());
}

void ScriptModule::queueClick(int document, const std::string& elementId) { m_pendingClicks.emplace_back(document, elementId); }

void ScriptModule::queueDrop(int document, const std::string& target, const std::string& dragged) { m_pendingDrops.push_back({ document, target, dragged }); }

bool ScriptModule::runsHere(const std::string& path, bool authority) {
    const std::string file = std::filesystem::path(path).filename().string();
    if (file.rfind("sv_", 0) == 0) return authority;
    return true;
}

bool ScriptModule::loadingTips(LoadingTips& out) const {
    const GameManifest manifest = currentProjectManifest(gameFolder());
    if (manifest.loadingTips.empty()) return false;
    out.tips = manifest.loadingTips;
    if (manifest.loadingTipSeconds > 0.0f) out.seconds = manifest.loadingTipSeconds;
    return true;
}

std::string ScriptModule::gameFolder() const {
    // The editor asks every frame (the Files list, source control): the answer for the last scripts folder is kept
    // instead of taking the path apart again each time (pf6d: per-frame allocations).
    static thread_local std::string lastDir, lastGame;
    static thread_local bool known = false;
    if (known && lastDir == m_dir) return lastGame;
    std::filesystem::path dir(m_dir);
    if (!dir.has_filename()) dir = dir.parent_path(); // "games/x/scripts/"
    known = true;
    lastDir = m_dir;
    lastGame = dir.parent_path().string();
    return lastGame;
}

std::string ScriptModule::projectFolder() const {
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) {
        std::error_code ec;
        if (std::filesystem::is_directory(project, ec)) return project;
    }
    return gameFolder();
}

std::filesystem::path ScriptModule::editsDir() const {
    const std::filesystem::path project = projectFolder();
    const std::filesystem::path game = gameFolder();
    std::error_code ec;
    if (project.empty() || std::filesystem::equivalent(project, game, ec)) return m_dir;
    // Scripts run from a copy (bin/runtime/scripts of a compiled game): its edits live in the project's scripts folder.
    std::filesystem::path dir(m_dir);
    if (!dir.has_filename()) dir = dir.parent_path();
    return project / dir.filename();
}

std::filesystem::path ScriptModule::gameFile(const std::string& dataPath, const std::filesystem::path& own) const {
    if (std::filesystem::path p = m_mods.packFile(dataPath); !p.empty()) return p;
    return own;
}

std::filesystem::path videoRecordPath(const std::string& asked, const std::string& project, const std::string& recordings, std::string* why) {
    namespace fs = std::filesystem;
    auto no = [&](const std::string& reason) {
        if (why) *why = reason;
        return fs::path();
    };
    const std::string user = "user://";
    const bool inUser = asked.rfind(user, 0) == 0;
    const fs::path rel = fs::path(inUser ? asked.substr(user.size()) : asked);
    if (rel.empty() || rel.is_absolute() || rel.has_root_name() || rel.has_root_directory())
        return no("video.record: give a file in the game's folder (\"clips/intro.webm\") or \"user://name.webm\", not a full path");
    const std::string rootText = inUser ? recordings : project;
    if (rootText.empty()) return no(inUser ? "video.record: this user's recordings folder could not be made" : "video.record: the game has no folder to record into");
    if (rel.extension() != ".webm") return no("video.record: the file must end in .webm");
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(fs::absolute(fs::path(rootText), ec), ec);
    fs::path file = fs::weakly_canonical(root / rel, ec); // (a link inside that leads out is followed, then refused)
    const fs::path back = file.lexically_relative(root);
    if (ec || back.empty() || back.is_absolute() || *back.begin() == "..")
        return no("video.record: '" + asked + "' leads outside " + (inUser ? "the recordings folder" : "the game's folder"));
    return file;
}

namespace {
// `path` under `root`, as a data path ("ui/menu.rcss"), or "" when it isn't under it.
std::string under(const std::filesystem::path& root, const std::filesystem::path& path) {
    if (root.empty()) return {};
    std::error_code ec;
    const std::filesystem::path rel = std::filesystem::absolute(path, ec).lexically_normal().lexically_relative(std::filesystem::absolute(root, ec).lexically_normal());
    if (rel.empty() || rel.is_absolute() || *rel.begin() == "..") return {};
    return rel.generic_string();
}
} // namespace

std::string ScriptModule::uiFile(const std::string& path) const {
    if (m_mods.plan.order.empty()) return path;
    // In a pack's folder (a pack's document; mods/ lies inside the game's folder, so first): what
    // that pack lacks comes from the other packs, then the game's folder.
    for (const packs::Mount::Layer& layer : m_mods.packFiles.layers())
        if (const std::string key = under(layer.root, path); !key.empty()) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(path, ec)) return path;
            return gameFile(key, std::filesystem::path(gameFolder()) / key).string();
        }
    // In the game's folder: a pack's copy wins.
    if (const std::string key = under(gameFolder(), path); !key.empty()) return gameFile(key, path).string();
    return path;
}

std::vector<std::string> ScriptModule::sceneFolders() const {
    std::vector<std::string> out;
    std::error_code ec;
    const std::filesystem::path own = std::filesystem::path(gameFolder()) / "scenes";
    if (!gameFolder().empty() && std::filesystem::is_directory(own, ec)) out.push_back(own.string());
    const std::string shared = findAssetFolder("scenes", {"KHY_SCENES_DIR"}, baseDir());
    if (!shared.empty() && std::filesystem::absolute(shared, ec) != std::filesystem::absolute(own, ec)) out.push_back(shared);
    return out;
}

void ScriptModule::startCatalogScan() {
    if (m_catalogJob.valid()) return;
    // Where to look is worked out here, on the main thread; the worker only reads folders.
    // R7 project isolation: the catalog is the open project's own assets/synty (copies it owns, tools/project/isolate.py
    // makes them), never the repository's shared folder. A project with no copies has no packs and says how to get them.
    // Only the packs the game lists in its game.json "packs" (Kees 2026-11-24: a project reads only what it uses; an empty
    // list, as the starter kits have, reads none: the game has only its own folder).
    CatalogScanOptions options;
    const GameManifest manifest = currentProjectManifest(gameFolder());
    std::string root;
    {
        std::string project = gameFolder();
        if (const char* dir = dev::env("KHY_PROJECT_DIR"); dir && *dir) project = dir;
        const bool exported = isExportedGame(); // its packs are in its runtime folder, not beside its scripts
        const char* record = dev::env("KHY_RECORD_PACKS"); // an export's art recording run (tools/packaging/export_game.py)
        root = scriptPackFolder(project, exported, baseDir(), record ? record : "");
        // "packs": [] asks for none: nothing is missing. A hint for whoever makes the game, never in a player's log (G998):
        // developer builds, at debug level.
        if constexpr (dev::kEnabled) {
            if (root.empty() && !exported && !project.empty() && !(manifest.packsListed && manifest.packs.empty()))
                log::get(name())->debug("this project has no assets/synty of its own, so it has no packs: python3 tools/project/isolate.py NAME copies "
                                        "the ones it uses (docs/ISOLATION.md)");
        }
    }
    if (manifest.packsListed) {
        options.onlyPacks = manifest.packs;
        if (manifest.packs.empty()) root.clear();
    }
    // The game's own models: models/ (the old layout), else assets/ (the project layout, where import puts them).
    // Opened as a project (the Projects page, ./khy open): that folder, as the editor's Files and Import use.
    std::string game = gameFolder();
    if (const char* project = dev::env("KHY_PROJECT_DIR"); project && *project) game = project;
    std::error_code ec;
    std::string own = (std::filesystem::path(game) / "models").string();
    if (!std::filesystem::is_directory(own, ec)) own = (std::filesystem::path(game) / "assets").string();
    if (game.empty()) own.clear();
    // A scripts folder somewhere else (KHY_SCRIPTS_DIR, a proof folder) with its own models/ (BUG-098).
    std::string scriptsModels;
    const std::filesystem::path sm = std::filesystem::path(m_dir) / "models";
    if (std::filesystem::is_directory(sm, ec) &&
        std::filesystem::absolute(sm, ec).lexically_normal() != std::filesystem::absolute(own, ec).lexically_normal())
        scriptsModels = sm.string();
    const bool none = manifest.packsListed && manifest.packs.empty();
    m_catalogJob = std::async(std::launch::async, [root, own, scriptsModels, options, none] {
        CatalogScan out;
        const auto started = std::chrono::steady_clock::now();
        if (!root.empty()) out.catalog = AssetCatalog::scan(root, options);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
        out.notes.push_back("asset catalog: " + std::to_string(out.catalog.assets.size()) + " assets" +
                            (none ? " (game.json lists no packs: only the game's own folder)" : root.empty() ? " (no packs installed)" : " in " + root + " (read in " + std::to_string(ms) + " ms, on its own thread)"));
        if (const size_t n = own.empty() ? 0 : out.catalog.addOwnModels(own))
            out.notes.push_back("the game's own models: " + std::to_string(n) + " in " + own);
        if (!scriptsModels.empty())
            if (const size_t n = out.catalog.addOwnModels(scriptsModels))
                out.notes.push_back("the scripts folder's own models: " + std::to_string(n) + " in " + scriptsModels);
        return out;
    });
}

void ScriptModule::takeCatalogScan() {
    CatalogScan done = m_catalogJob.get();
    m_catalog = std::move(done.catalog);
    m_catalogScanned = true;
    for (const std::string& n : done.notes) log("", n);
}

const AssetCatalog& ScriptModule::catalog() {
    if (!m_catalogScanned) {
        startCatalogScan();
        // Still reading: wait, and let the window system know this program is alive (no "not responding" box).
        const bool main = std::this_thread::get_id() == m_mainThread;
        while (m_catalogJob.wait_for(std::chrono::milliseconds(40)) != std::future_status::ready)
            if (main && m_app) m_app->window().pumpEvents();
        takeCatalogScan();
    }
    return m_catalog;
}

const AssetCatalog* ScriptModule::catalogIfReady() {
    if (m_catalogScanned) return &m_catalog;
    startCatalogScan();
    if (m_catalogJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
    takeCatalogScan();
    return &m_catalog;
}

void ScriptModule::rescanCatalog() {
    if (m_catalogJob.valid()) {
        m_catalogJob.wait();
        m_catalogJob = {};
    }
    m_catalogScanned = false;
    m_catalog = AssetCatalog{};
}

ScriptModule::Document* ScriptModule::document(int id) {
    for (Document& d : m_documents)
        if (d.id == id) return &d;
    return nullptr;
}

// ---------------------------------------------------------------- models.*
int ScriptModule::borrowClips(ModelModule::ModelId target, ModelModule::ModelId source) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelData* t = models ? models->model(target) : nullptr;
    const ModelData* src = models ? models->model(source) : nullptr;
    if (!t || !src || src->animations.empty()) return 0;
    ModelData skeleton;
    skeleton.bones = src->bones;
    skeleton.boundsMin = src->boundsMin;
    skeleton.boundsMax = src->boundsMax;
    MotionCleanOptions clean;
    for (size_t b = 0; b < skeleton.bones.size(); ++b)
        if (canonicalBoneName(skeleton.bones[b].name) == "pelvis") clean.inPlaceBone = int(b); // the body moves by physics: the clips stay in place
    for (const ModelAnimation& c : src->animations) skeleton.animations.push_back(cleanAnimation(c, clean));
    const BoneMatch match = matchBones(skeleton, *t, models->boneAliases(source), models->boneAliases(target));
    if (match.matched == 0) return 0;
    models->addAnimations(target, retargetAnimations(skeleton, *t, match));
    return match.matched;
}

void ScriptModule::bindModels() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;

    // models.rescan(): the asset list is read again (files were just copied into the game's assets/).
    vm.registerFunction("models", "rescan", [this](lua_State*) {
        rescanCatalog();
        return 0;
    });

    // models.load(name) -> model id, or nil + reason. `name` is an asset
    // from an installed pack ("SM_Prop_Crate_01"), the same from one pack
    // when several have it ("POLYGON_NatureBiomes_AridDesert/SM_Env_Rock_01",
    // as sprite: names do), or a file in the game's folder ("models/door.fbx").
    // models.load(name, {twoSided = true}): every static mesh drawn from both sides too (an open shell: a parachute).
    vm.registerFunction("models", "load", [this, models](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        bool twoSided = false;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "twoSided");
            twoSided = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        ModelModule::ModelId id = 0;
        std::string why;
        // "unity:<pack>/<name>": a model from an unpacked Unity Asset Store pack (task 175b,
        // khy/UnityModelFind.h): assets/unity-store, or KHY_UNITY_STORE_DIR.
        if (name.rfind("unity:", 0) == 0) {
            const std::string root = findAssetFolder("assets/unity-store", { "KHY_UNITY_STORE_DIR" }, baseDir());
            UnityModelRef ref;
            if (!findUnityModel(root, name.substr(6), ref, &why)) {
                lua_pushnil(L);
                lua_pushstring(L, why.c_str());
                return 2;
            }
            ModelLoadOptions opts;
            opts.textureSearchPaths = ref.textureDirs;
            if (!ref.textureByMaterial.empty())
                opts.textureOverride = [byMaterial = ref.textureByMaterial](const std::string& material) {
                    auto it = byMaterial.find(material);
                    if (it == byMaterial.end()) it = byMaterial.find("*"); // the whole model's look (a prefab's, or task 202b's ID-mask bake)
                    return it != byMaterial.end() ? it->second : std::string();
                };
            // Unity's import scale (the .meta's globalScale), for a model without bones; one that would
            // make it a speck or a mountain is one Unity undoes another way, so it is left out (as the
            // Unity import demo does).
            if (ref.scale != 1.0f)
                opts.edit = [s = ref.scale](ModelData& m) {
                    const glm::vec3 size = (m.boundsMax - m.boundsMin) * s;
                    if (!m.bones.empty() || glm::length(size) < 0.03f || size.y > 60.0f) return;
                    for (ModelMesh& mesh : m.meshes)
                        for (ModelVertex& v : mesh.vertices) v.position *= s;
                    m.boundsMin *= s;
                    m.boundsMax *= s;
                };
            id = models->load(ref.file.string(), opts);
            if (!id) {
                lua_pushnil(L);
                lua_pushfstring(L, "'%s' did not load (%s)", name.c_str(), ref.file.string().c_str());
                return 2;
            }
            // Its key in interactions.json (task 202b): "unity:<pack as named>/<the file found>", one per variant
            // ("unity:Low Poly Medieval Weapons/PT_Sword_01_a"), so its grab point is the editor's to place.
            m_assetKeys.try_emplace(uint32_t(id), "unity:" + name.substr(6, name.find('/') - 6) + "/" + ref.file.stem().string());
            lua_pushinteger(L, lua_Integer(id));
            return 1;
        }
        // The same lookup as the engine's own loadAsset (BUG-098): a pack's asset, then the file in the
        // game's folder, the scripts folder (KHY_SCRIPTS_DIR) or the runtime folder.
        const CatalogAsset* a = catalog().findQualified(name, &why);
        if (!a && why.empty() && !safeRelativePath(name))
            return luaL_error(L, "models.load: '%s' must be an asset name or a relative path inside the game's folder", name.c_str());
        id = loadAsset(name, &why, twoSided);
        if (!id) {
            // G257: a car the demo's level named was "not loaded: nil" for rounds, because its gathered assets/synty was older than
            // the level and loadAsset gave no reason. Say where it looked and what refreshes it.
            if (why.empty())
                why = "'" + name + "' is not in this game's assets (" + std::to_string(catalog().assets.size()) +
                      " in its catalog); if the game keeps its own copies in assets/synty, refresh them: python3 tools/project/gather_assets.py <game folder>";
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // models.retarget(target, source [, {inPlace=, smooth=, loop=}]) -> first new clip (1-based), count, bones matched:
    // the source model's clips (a BVH motion capture, another rig) made for the target's skeleton,
    // matched by bone name (docs/MOVEMENT.md "Motion capture"). Cleaned on the way: flips fixed,
    // `smooth` seconds of smoothing, `feet` holds planted feet still, `inPlace` takes the root's travel out, `loop` seconds crossfade.
    vm.registerFunction("models", "retarget", [models](lua_State* L) {
        const auto target = ModelModule::ModelId(checkId(L, 1, "models.retarget"));
        const auto source = ModelModule::ModelId(checkId(L, 2, "models.retarget"));
        const ModelData* t = models->model(target);
        const ModelData* src = models->model(source);
        if (!t || !src) return luaL_error(L, "models.retarget: %d is not a loaded model", int(t ? source : target));
        if (src->animations.empty()) return luaL_error(L, "models.retarget: model %d has no clips to take", int(source));
        // Cleaned on the source, whose root is the model's own (a target's
        // pelvis may sit under a turned root bone, so "horizontal" there is not).
        MotionCleanOptions clean;
        bool inPlace = false, feet = false;
        if (lua_istable(L, 3)) {
            clean.smoothSeconds = float(ScriptVM::fieldNumber(L, 3, "smooth", 0.0f));
            clean.loopBlendSeconds = float(ScriptVM::fieldNumber(L, 3, "loop", 0.0f));
            lua_getfield(L, 3, "inPlace");
            inPlace = lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 3, "feet");
            feet = lua_toboolean(L, -1);
            lua_pop(L, 1);
        }
        ModelData skeleton;
        skeleton.bones = src->bones;
        skeleton.boundsMin = src->boundsMin;
        skeleton.boundsMax = src->boundsMax;
        if (feet) { // planted feet held still (Mocap.h "Foot contacts"), on the source's own legs
            clean.skeleton = &skeleton;
            clean.feet = footChains(skeleton);
            if (clean.feet.empty()) return luaL_error(L, "models.retarget: feet = true, but model %d has no thigh, calf and foot bones", int(source));
        }
        if (inPlace)
            for (size_t b = 0; b < skeleton.bones.size(); ++b)
                if (canonicalBoneName(skeleton.bones[b].name) == "pelvis") clean.inPlaceBone = int(b);
        for (const ModelAnimation& c : src->animations) skeleton.animations.push_back(cleanAnimation(c, clean));
        const BoneMatch match = matchBones(skeleton, *t, models->boneAliases(source), models->boneAliases(target));
        if (match.matched == 0)
            return luaL_error(L, "models.retarget: no bone of model %d matches one of model %d by name (models.boneNames can name them)", int(source), int(target));
        std::vector<ModelAnimation> clips = retargetAnimations(skeleton, *t, match);
        const int count = static_cast<int>(clips.size());
        const int first = models->addAnimations(target, std::move(clips));
        lua_pushinteger(L, first + 1);
        lua_pushinteger(L, count);
        lua_pushinteger(L, match.matched);
        return 3;
    });
    // models.icon(name) -> file or nil, why: the model's picture (3/4 view, transparent background, 128 px PNG)
    // for a game's UI (<img src="...">): nil, "working" the first frames while it is drawn; call again.
    vm.registerFunction("models", "icon", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr;
        if (!thumbs) {
            lua_pushnil(L);
            lua_pushstring(L, "no pictures in this game (add khy::ThumbnailModule)");
            return 2;
        }
        if (!thumbs->unavailable().empty()) {
            lua_pushnil(L);
            lua_pushstring(L, thumbs->unavailable().c_str());
            return 2;
        }
        std::string why, path, pack;
        std::function<ModelLoadOptions()> options;
        if (const CatalogAsset* a = catalog().findQualified(name, &why)) {
            path = a->path;
            pack = a->pack;
            options = [this, a] { return packLoadOptions(catalog(), *a); };
        } else if (why.empty() && safeRelativePath(name)) {
            const std::vector<std::filesystem::path> files = assetFiles(name);
            if (!files.empty()) path = files.front().string();
        }
        if (path.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, why.empty() ? ("'" + name + "' not found").c_str() : why.c_str());
            return 2;
        }
        const std::string file = thumbs->pictureFile(path, pack, options);
        if (file.empty()) {
            const ThumbnailModule::View v = thumbs->get(path, pack, options);
            lua_pushnil(L);
            lua_pushstring(L, v.error ? v.error->c_str() : "working");
            return 2;
        }
        lua_pushstring(L, file.c_str());
        return 1;
    });
    // models.portrait(instance, key) -> file or nil, why: a copy's picture AS IT STANDS NOW (its pose this frame), facing
    // the camera, for a portrait (Kees 2026-12-09: the buddy card showed a T-pose from the back). Drawn once per key and
    // run: the first call poses it (khy::posedPortraitModel) and asks for it; ask again a little later for the file.
    // An optional third argument {from, to} frames only that part of its height (0 feet, 1 top).
    vm.registerFunction("models", "portrait", [this](lua_State* L) {
        const auto inst = static_cast<ModelModule::InstanceId>(luaL_checkinteger(L, 1));
        const std::string key = std::string("portrait:") + luaL_checkstring(L, 2);
        auto* thumbs = m_app ? m_app->getModule<ThumbnailModule>() : nullptr;
        auto* mm = m_app ? m_app->getModule<ModelModule>() : nullptr;
        if (!thumbs || !mm) {
            lua_pushnil(L);
            lua_pushstring(L, "no pictures in this game (add khy::ThumbnailModule)");
            return 2;
        }
        if (!thumbs->unavailable().empty()) {
            lua_pushnil(L);
            lua_pushstring(L, thumbs->unavailable().c_str());
            return 2;
        }
        static std::unordered_map<const void*, std::unordered_set<std::string>> asked; // per module: posed once per key
        std::unordered_set<std::string>& mine = asked[thumbs];
        std::string file;
        if (mine.count(key)) {
            file = thumbs->pictureFileOf(key, ModelData{}); // (asked before: the model given then is the one drawn)
        } else {
            const ModelData* src = mm->model(mm->instanceModel(inst));
            if (!src) {
                lua_pushnil(L);
                lua_pushstring(L, "no such copy");
                return 2;
            }
            mine.insert(key);
            // The copy's own material colours (models.color) too: the CB buddy card showed the mannequin's
            // orange and purple while the buddy in the match was painted in its team colour (PC check 2026-12-10).
            ModelData posed = posedPortraitModel(*src, mm->boneWorld(inst));
            for (size_t i = 0; i < posed.materials.size(); ++i)
                if (const std::optional<glm::vec3> c = mm->materialColor(inst, static_cast<int>(i))) posed.materials[i].baseColor = *c;
            // What it holds or wears (slots.attach: a CB buddy's headband, goggles, cap or cape, Kees 15 Dec 22:21 "I do
            // not see the distinct visual feature of the buddies in their portrait"), placed as it is drawn on it.
            // KHY_PORTRAIT_PARTS=0: the body alone (before).
            if (const char* e = dev::env("KHY_PORTRAIT_PARTS"); !(e && std::string(e) == "0")) {
                const glm::mat4 toBody = glm::inverse(mm->transform(inst));
                for (const ModelModule::InstanceId item : mm->attachedTo(inst)) {
                    const ModelData* part = mm->model(mm->instanceModel(item));
                    if (!part) continue;
                    // (the item's own colours too, as the body's above)
                    const size_t first = posed.materials.size();
                    addPortraitPart(posed, *src, *part, toBody * mm->transform(item), mm->boneWorld(item));
                    for (size_t i = first; i < posed.materials.size(); ++i)
                        if (const std::optional<glm::vec3> c = mm->materialColor(item, static_cast<int>(i - first))) posed.materials[i].baseColor = *c;
                }
            }
            // {from, to}: the part of its height the picture frames (0 the feet, 1 the top), so a head-to-thighs
            // portrait gets the whole 128 px instead of a third of them (Kees 2026-12-10: "looks low quality").
            // What lies outside is cut off at the picture's edge.
            const float from = std::clamp(ScriptVM::fieldNumber(L, 3, "from", 0.0f), 0.0f, 1.0f);
            const float to = std::clamp(ScriptVM::fieldNumber(L, 3, "to", 1.0f), 0.0f, 1.0f);
            if (to > from + 0.05f && (from > 0.0f || to < 1.0f)) {
                const float lo = posed.boundsMin.y, h = posed.boundsMax.y - posed.boundsMin.y;
                posed.boundsMin.y = lo + h * from;
                posed.boundsMax.y = lo + h * to;
            }
            file = thumbs->pictureFileOf(key, posed);
        }
        if (file.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, "working");
            return 2;
        }
        lua_pushstring(L, file.c_str());
        return 1;
    });
    // models.spawn(model, {pos, yaw, scale, tint, group, layers}) -> instance id
    vm.registerFunction("models", "spawn", [this, models](lua_State* L) {
        const auto model = ModelModule::ModelId(checkId(L, 1, "models.spawn"));
        if (!models->model(model)) return luaL_error(L, "models.spawn: %d is not a loaded model (use models.load)", int(model));
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const ModelInstance& m : m_models) mine += m.source == src;
        const auto own = m_modelLimit.find(src);
        const size_t limit = own != m_modelLimit.end() ? own->second : maxModelsPerScript;
        if (mine >= limit) return luaL_error(L, "models.spawn: this script already has %d models (maxModelsPerScript; models.limit raises it)", int(limit));
        const glm::mat4 t = placement(ScriptVM::fieldVec3(L, 2, "pos", glm::vec3(0.0f)), ScriptVM::fieldNumber(L, 2, "yaw", 0.0f), fieldScale(L, 2, 1.0f));
        const ModelModule::InstanceId inst = models->spawn(model, t);
        if (!inst) return luaL_error(L, "models.spawn: the model module refused the instance");
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "tint");
            if (lua_istable(L, -1)) models->setTint(inst, ScriptVM::toVec3(L, -1, glm::vec3(1.0f)));
            lua_pop(L, 1);
            lua_getfield(L, 2, "group");
            if (lua_type(L, -1) == LUA_TSTRING) models->setGroup(inst, lua_tostring(L, -1));
            lua_pop(L, 1);
            // layers (physics.layer bits): what the camera's see-through counts it as, for a prop with no body (a wall's
            // trim fades with the Walls layer); left out, it fades only when every layer does.
            lua_getfield(L, 2, "layers");
            if (lua_isnumber(L, -1)) models->setLayers(inst, uint32_t(std::clamp(lua_tonumber(L, -1), 0.0, 4294967295.0)));
            lua_pop(L, 1);
        }
        // Its stable key for the editor: this script's how-manyth spawn. An edit saved for it wins over the script's numbers.
        const std::string key = std::filesystem::path(src).filename().string() + "#" + std::to_string(++m_spawnCount[src]);
        if (auto edit = m_placed.models.find(key); edit != m_placed.models.end()) {
            models->setTransform(inst, composePlacement(edit->second));
            models->setTint(inst, edit->second.tint);
            models->setVisible(inst, edit->second.visible);
        }
        if (auto g = m_placed.groups.find(key); g != m_placed.groups.end()) models->setGroup(inst, g->second);
    if (auto nm = m_placed.names.find(key); nm != m_placed.names.end()) models->setName(inst, nm->second);
        applySurface(inst, key); // a texture chosen in the editor (task 158-7)
        // G899: moved into the scene in the editor (Move into Scene): the scene's copy is drawn, this one is kept unseen.
        m_spawnedAt[inst] = glm::vec3(t[3]);
        m_spawnClock[inst] = m_playClock; // row 87 round 3: level or play (spawnedInPlay)
        if (!m_placed.bakedModels.empty() &&
            m_placed.bakedModels.count(bakedModelKey(std::filesystem::path(src).filename().string(), std::filesystem::path(models->modelPath(model)).filename().string(), glm::vec3(t[3])))) {
            models->setVisible(inst, false);
            m_bakedAway.insert(inst);
        }
        m_models.push_back({inst, src, key});
        lua_pushinteger(L, lua_Integer(inst));
        return 1;
    });
    // models.limit([n]) -> this script's model limit now: a generator's town or forest may own more
    // than maxModelsPerScript (2000) copies (task 165b, the worlds demo's 4 x 4 block town: ~2800 street
    // pieces). Copies of one model are drawn instanced, so the limit guards against runaway loops, not the GPU.
    vm.registerFunction("models", "limit", [this](lua_State* L) {
        const std::string src = m_vm->currentSource();
        if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) {
            const lua_Integer n = luaL_checkinteger(L, 1);
            if (n < 1 || n > lua_Integer(kMaxModelLimit))
                return luaL_error(L, "models.limit: between 1 and %d models, got %d", int(kMaxModelLimit), int(n));
            m_modelLimit[src] = size_t(n);
        }
        const auto own = m_modelLimit.find(src);
        lua_pushinteger(L, lua_Integer(own != m_modelLimit.end() ? own->second : maxModelsPerScript));
        return 1;
    });
    auto owned = [this](lua_State* L, int idx, const char* what) -> ModelModule::InstanceId {
        const auto id = ModelModule::InstanceId(checkId(L, idx, what));
        for (const ModelInstance& m : m_models)
            if (m.id == id) return id;
        khy::luaError(L, "%s: %d is not a model spawned by a script", what, int(id));
        return 0;
    };
    // models.valid(inst) -> true while inst is a model a script spawned and nothing has removed (a reload of the script that
    // spawned it takes it back): for ids kept in something that outlives the reload.
    vm.registerFunction("models", "valid", [this](lua_State* L) {
        bool found = false;
        if (lua_isinteger(L, 1)) {
            const auto id = ModelModule::InstanceId(lua_tointeger(L, 1));
            found = std::any_of(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == id; });
        }
        lua_pushboolean(L, found);
        return 1;
    });
    vm.registerFunction("models", "move", [this, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.move");
        m_drivenModels.insert(inst); // G899: its script moves it
        moveWithChildren(inst, placement(ScriptVM::toVec3(L, 2), float(luaL_optnumber(L, 3, 0.0)),
                                         lua_istable(L, 4) ? ScriptVM::toVec3(L, 4, glm::vec3(1.0f)) : glm::vec3(float(luaL_optnumber(L, 4, 1.0))))); // E10: its children come along
        return 0;
    });
    // models.aim(inst, pos, forward, up?, scale?): placed at pos with the model's +Z along `forward` and its +Y toward
    // `up` (default straight up), any way round, not only a yaw: a chain link along its chain, a rope, a spear in flight.
    vm.registerFunction("models", "aim", [this, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.aim");
        m_drivenModels.insert(inst);
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        glm::vec3 fwd = ScriptVM::toVec3(L, 3, glm::vec3(0.0f, 0.0f, 1.0f));
        glm::vec3 up = lua_istable(L, 4) || lua_isuserdata(L, 4) ? ScriptVM::toVec3(L, 4, glm::vec3(0.0f, 1.0f, 0.0f)) : glm::vec3(0.0f, 1.0f, 0.0f);
        fwd = glm::length(fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 side = glm::cross(up, fwd);
        if (glm::length(side) < 1e-4f) side = glm::cross(std::abs(fwd.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f), fwd);
        side = glm::normalize(side);
        up = glm::cross(fwd, side);
        const glm::vec3 scale = lua_istable(L, 5) || lua_isuserdata(L, 5) ? ScriptVM::toVec3(L, 5, glm::vec3(1.0f)) : glm::vec3(float(luaL_optnumber(L, 5, 1.0)));
        glm::mat4 m(1.0f);
        m[0] = glm::vec4(side * scale.x, 0.0f);
        m[1] = glm::vec4(up * scale.y, 0.0f);
        m[2] = glm::vec4(fwd * scale.z, 0.0f);
        m[3] = glm::vec4(pos, 1.0f);
        moveWithChildren(inst, m); // E10: its children come along
        return 0;
    });
    // models.position(inst) -> pos, yaw (degrees): where it is now (an ai.* creature moves itself).
    vm.registerFunction("models", "position", [models, owned](lua_State* L) {
        const glm::mat4 t = models->transform(owned(L, 1, "models.position"));
        ScriptVM::pushVec3(L, glm::vec3(t[3]));
        lua_pushnumber(L, static_cast<lua_Number>(glm::degrees(std::atan2(t[2].x, t[2].z))));
        return 2;
    });
    // models.bonePosition(inst, bone) -> Vec (task 46d-b): where a bone is in the world now, e.g. a foot for a foot-slide
    // readout. `bone` is the file's name or the canonical one ("foot_l"). nil when the model has no such bone. Only reads,
    // so any model counts, not only a script's (BUILD's PC check: the editor's posed copy in the Animation Studio).
    vm.registerFunction("models", "bonePosition", [models](lua_State* L) {
        const auto inst = ModelModule::InstanceId(checkId(L, 1, "models.bonePosition"));
        if (models->instanceModel(inst) == 0) khy::luaError(L, "models.bonePosition: %d is not a model", int(inst));
        const std::string want = luaL_checkstring(L, 2);
        const ModelData* d = models->model(models->instanceModel(inst));
        int bone = d ? d->findBone(want) : -1;
        if (d && bone < 0) {
            const std::string canonical = canonicalBoneName(want);
            for (size_t b = 0; b < d->bones.size() && bone < 0; ++b)
                if (canonicalBoneName(d->bones[b].name) == canonical) bone = int(b);
        }
        const std::vector<glm::mat4> world = models->boneWorld(inst);
        if (bone < 0 || size_t(bone) >= world.size()) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, glm::vec3(models->transform(inst) * world[size_t(bone)][3]));
        return 1;
    });

    // ---- matgraph.*: material graphs (task 220b, khy/MaterialGraph.h, docs/MATERIAL_GRAPH.md)
    // The graph at `index`: a materials/<name>.matgraph.json in the game's folder, or a table {name, nodes, wires}.
    auto readMatGraph = [this](lua_State* L, int index, const char* what, NodeGraph& graph, std::string& name) {
        if (lua_type(L, index) == LUA_TSTRING) {
            const std::string file = lua_tostring(L, index);
            if (!safeRelativePath(file)) khy::luaError(L, "%s: '%s' is not a path inside the game's folder", what, file.c_str());
            const std::filesystem::path path = std::filesystem::path(gameFolder()) / file;
            isolation::ifstream in(path, std::ios::binary);
            if (!in) khy::luaError(L, "%s: can't read %s", what, path.generic_string().c_str());
            std::stringstream text;
            text << in.rdbuf();
            try {
                graph = NodeGraph::fromJson(text.str(), file);
            } catch (const std::exception& e) {
                khy::luaError(L, "%s: %s", what, e.what());
            }
            name = path.filename().string();
            if (const size_t dot = name.find('.'); dot != std::string::npos) name.resize(dot);
            return;
        }
        luaL_checktype(L, index, LUA_TTABLE);
        lua_getfield(L, index, "name");
        name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
        lua_pop(L, 1);
        if (name.empty() || !safeRelativePath(name) || name.find('/') != std::string::npos)
            khy::luaError(L, "%s: the graph needs a name (letters, digits, _ and -), e.g. name = \"brick_wall\"", what);
        std::vector<matgraph::Part> parts;
        lua_getfield(L, index, "nodes");
        if (!lua_istable(L, -1)) khy::luaError(L, "%s: nodes = { key = { \"type\", pin = value, ... } } is missing", what);
        const int nodes = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, nodes)) {
            matgraph::Part p;
            if (lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1)) khy::luaError(L, "%s: each node is key = { \"type\", ... }", what);
            p.key = lua_tostring(L, -2);
            const int t = lua_gettop(L);
            lua_rawgeti(L, t, 1);
            if (lua_type(L, -1) != LUA_TSTRING) khy::luaError(L, "%s: node '%s' needs its type first, e.g. { \"noise\", scale = 8 }", what, p.key.c_str());
            p.type = lua_tostring(L, -1);
            lua_pop(L, 1);
            lua_pushnil(L);
            while (lua_next(L, t)) {
                if (lua_type(L, -2) == LUA_TSTRING) {
                    std::string value;
                    if (lua_istable(L, -1)) {
                        const glm::vec3 v = ScriptVM::toVec3(L, lua_gettop(L));
                        value = khy::floatText(double(v.x)) + " " + khy::floatText(double(v.y)) + " " + khy::floatText(double(v.z));
                    } else if (lua_type(L, -1) == LUA_TNUMBER || lua_type(L, -1) == LUA_TSTRING) {
                        lua_pushvalue(L, -1);
                        value = lua_tostring(L, -1);
                        lua_pop(L, 1);
                    } else {
                        khy::luaError(L, "%s: node '%s' pin '%s' needs a number, text or Vec", what, p.key.c_str(), lua_tostring(L, -2));
                    }
                    p.values[lua_tostring(L, -2)] = value;
                }
                lua_pop(L, 1);
            }
            parts.push_back(std::move(p));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        std::sort(parts.begin(), parts.end(), [](const matgraph::Part& a, const matgraph::Part& b) { return a.key < b.key; }); // the same ids every run
        std::vector<std::string> wires;
        lua_getfield(L, index, "wires");
        if (lua_istable(L, -1))
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                if (lua_type(L, -1) != LUA_TSTRING) khy::luaError(L, "%s: each wire is \"part.pin -> part.pin\"", what);
                wires.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        std::string why;
        if (!matgraph::fromParts(name, parts, wires, graph, &why)) khy::luaError(L, "%s: %s", what, why.c_str());
    };
    // matgraph.check(graph) -> { {code, message, error, node}, ... }: what is wrong (empty when it bakes).
    vm.registerFunction("matgraph", "check", [readMatGraph](lua_State* L) {
        NodeGraph graph;
        std::string name;
        readMatGraph(L, 1, "matgraph.check", graph, name);
        const std::vector<GraphIssue> issues = matgraph::check(graph);
        lua_createtable(L, int(issues.size()), 0);
        for (size_t i = 0; i < issues.size(); ++i) {
            lua_createtable(L, 0, 4);
            lua_pushstring(L, issues[i].code.c_str());
            lua_setfield(L, -2, "code");
            lua_pushstring(L, issues[i].message.c_str());
            lua_setfield(L, -2, "message");
            lua_pushboolean(L, issues[i].error);
            lua_setfield(L, -2, "error");
            lua_pushinteger(L, issues[i].node);
            lua_setfield(L, -2, "node");
            lua_rawseti(L, -2, int(i + 1));
        }
        return 1;
    });
    // matgraph.bake(graph [, {size, save}]) -> look | nil, why: bakes into the game's materials/<name>/ and loads the
    // preview (a ball and a cube wearing it) as a model.
    vm.registerFunction("matgraph", "bake", [this, models, readMatGraph](lua_State* L) {
        NodeGraph graph;
        std::string name;
        readMatGraph(L, 1, "matgraph.bake", graph, name);
        int size = 512;
        bool save = false;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "size");
            if (lua_isnumber(L, -1)) size = std::clamp(int(lua_tointeger(L, -1)), 4, 4096);
            lua_pop(L, 1);
            lua_getfield(L, 2, "save");
            save = lua_toboolean(L, -1);
            lua_pop(L, 1);
        }
        const std::string root = gameFolder();
        if (root.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, "matgraph.bake: the game has no folder of its own to bake into");
            return 2;
        }
        const std::filesystem::path folder = std::filesystem::path(root) / "materials";
        std::string why;
        const matgraph::Maps maps = matgraph::bake(graph, size, &why);
        matgraph::Files files;
        if (maps.size == 0 || !matgraph::writeMaps(maps, folder / name, name, &files, &why)) {
            lua_pushnil(L);
            lua_pushstring(L, ("matgraph.bake: " + why).c_str());
            return 2;
        }
        if (save && lua_istable(L, 1)) {
            std::ofstream out(folder / (name + ".matgraph.json"), std::ios::binary);
            out << matgraph::toJson(graph);
        }
        lua_createtable(L, 0, 9);
        lua_pushstring(L, name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, maps.physical.c_str());
        lua_setfield(L, -2, "physical");
        ScriptVM::pushVec3(L, maps.averageColor);
        lua_setfield(L, -2, "color");
        lua_pushnumber(L, lua_Number(maps.averageRoughness));
        lua_setfield(L, -2, "roughness");
        lua_pushnumber(L, lua_Number(maps.averageMetallic));
        lua_setfield(L, -2, "metallic");
        lua_pushstring(L, (folder / name).generic_string().c_str());
        lua_setfield(L, -2, "folder");
        lua_createtable(L, 0, 7);
        const std::pair<const char*, const std::filesystem::path*> list[] = { { "albedo", &files.albedo },       { "normal", &files.normal },
                                                                              { "roughness", &files.roughness }, { "metallic", &files.metallic },
                                                                              { "emission", &files.emission },   { "mtl", &files.mtl },
                                                                              { "preview", &files.preview } };
        for (const auto& [key, path] : list) {
            lua_pushstring(L, path->generic_string().c_str());
            lua_setfield(L, -2, key);
        }
        lua_setfield(L, -2, "files");
        // A bake again over the same files: the model cache would hand back the old look, so load it fresh (when no
        // instance still draws the old one).
        if (const ModelModule::ModelId old = models->find(files.preview.string())) models->unload(old);
        const ModelModule::ModelId model = models->load(files.preview.string());
        if (model) {
            lua_pushinteger(L, lua_Integer(model));
            lua_setfield(L, -2, "model");
        }
        return 1;
    });
    vm.registerFunction("models", "remove", [this, models, owned](lua_State* L) {
        if (lua_istable(L, 1)) {
            // A list of instances: one pass however many (taking a level down), not a search per instance.
            std::unordered_set<ModelModule::InstanceId> mine;
            mine.reserve(m_models.size());
            for (const ModelInstance& m : m_models) mine.insert(m.id);
            std::unordered_set<ModelModule::InstanceId> gone;
            const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, 1));
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                const lua_Integer v = lua_tointeger(L, -1);
                lua_pop(L, 1);
                const auto id = static_cast<ModelModule::InstanceId>(v);
                if (!mine.count(id)) return luaL_error(L, "models.remove: item %d (%d) is not a model spawned by a script", int(i), int(v));
                gone.insert(id);
            }
            for (const ModelModule::InstanceId id : gone) {
                forgetCreature(id);
                models->remove(id);
            }
            m_models.erase(std::remove_if(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return gone.count(m.id) != 0; }), m_models.end());
            return 0;
        }
        const auto inst = owned(L, 1, "models.remove");
        forgetCreature(inst);
        models->remove(inst);
        m_models.erase(std::remove_if(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == inst; }), m_models.end());
        return 0;
    });
    vm.registerFunction("models", "tint", [models, owned](lua_State* L) {
        models->setTint(owned(L, 1, "models.tint"), ScriptVM::toVec3(L, 2, glm::vec3(1.0f)));
        return 0;
    });
    // models.texture(inst [, file]) -> true, or false + why: another texture in place of the instance's
    // albedo textures (a pack's recoloured atlas, a file in the game's folder); nil or "" = its own.
    // For this run only: the editor's Surfaces section keeps one (task 158-7).
    // models.color(inst, [material,] colour|nil): the instance's own base colour in place of a material's
    // (ModelModule::setMaterialColor, as Unity's MaterialPropertyBlock): material is a name or a 0-based number,
    // left out for every material; nil puts the material's own back. Any model, also one the game made.
    vm.registerFunction("models", "color", [models](lua_State* L) {
        const auto id = ModelModule::InstanceId(checkId(L, 1, "models.color"));
        int material = -1;
        int colorArg = 2;
        if (lua_gettop(L) >= 3) {
            colorArg = 3;
            if (lua_type(L, 2) == LUA_TSTRING) {
                material = models->materialIndex(models->instanceModel(id), lua_tostring(L, 2));
                if (material < 0) return luaL_error(L, "models.color: the model has no material \"%s\"", lua_tostring(L, 2));
            } else if (!lua_isnil(L, 2)) {
                material = static_cast<int>(luaL_checkinteger(L, 2));
            }
        }
        std::optional<glm::vec3> color;
        if (!lua_isnoneornil(L, colorArg)) color = ScriptVM::toVec3(L, colorArg, glm::vec3(1.0f));
        if (!models->setMaterialColor(id, material, color)) return luaL_error(L, "models.color: there is no model %d or material %d", int(id), material);
        return 0;
    });
    // models.paint(inst[, {main, secondary, tertiary, decal}]) -> {main, secondary, tertiary, decal, slots}: the copy's
    // own paint (khy/Paint.h, G448): colours {r, g, b} 0..1 for the materials named Paint, Paint2, Paint3, a picture
    // file for the one named Decal. A part left out keeps what it has, false takes it off; false for the whole table
    // takes all of it off. slots lists the parts the model has ({} = nothing to paint). For this run only: the
    // editor's Surfaces > Paint keeps one. Any model, also one the game made.
    vm.registerFunction("models", "paint", [this](lua_State* L) {
        return luaPaint(L, ModelModule::InstanceId(checkId(L, 1, "models.paint")), 2, "models.paint");
    });
    // models.materialAlpha(inst, [material,] a): one material of this copy see-through (1 solid .. 0 gone): a car's
    // windows. material is a name or a 0-based number, left out for every material. Any model instance.
    vm.registerFunction("models", "materialAlpha", [models](lua_State* L) {
        const auto id = ModelModule::InstanceId(checkId(L, 1, "models.materialAlpha"));
        int material = -1;
        int alphaArg = 2;
        if (lua_gettop(L) >= 3) {
            alphaArg = 3;
            if (lua_type(L, 2) == LUA_TSTRING) {
                material = models->materialIndex(models->instanceModel(id), lua_tostring(L, 2));
                if (material < 0) return luaL_error(L, "models.materialAlpha: the model has no material \"%s\"", lua_tostring(L, 2));
            } else if (!lua_isnil(L, 2)) {
                material = static_cast<int>(luaL_checkinteger(L, 2));
            }
        }
        const lua_Number a = luaL_checknumber(L, alphaArg);
        if (!std::isfinite(a)) return luaL_error(L, "models.materialAlpha: a number from 0 to 1");
        if (!models->setMaterialAlpha(id, material, static_cast<float>(a))) return luaL_error(L, "models.materialAlpha: there is no model %d or material %d", int(id), material);
        return 0;
    });
    // models.opacity(inst, a): 1 solid .. 0 gone. Any model, also one the game made (player.body()): it only looks.
    vm.registerFunction("models", "opacity", [models](lua_State* L) {
        const auto id = ModelModule::InstanceId(checkId(L, 1, "models.opacity"));
        const lua_Number a = luaL_checknumber(L, 2);
        if (!std::isfinite(a)) return luaL_error(L, "models.opacity: a number from 0 to 1");
        if (!models->setOpacity(id, static_cast<float>(a))) return luaL_error(L, "models.opacity: there is no model %d", int(id));
        return 0;
    });
    // models.seeThrough(inst, on): false keeps the instance solid under the camera's see-through and fade (what a
    // player holds: a carried crate or plank). Any model instance.
    vm.registerFunction("models", "seeThrough", [models](lua_State* L) {
        const auto id = ModelModule::InstanceId(checkId(L, 1, "models.seeThrough"));
        models->setSeeThrough(id, lua_toboolean(L, 2) != 0);
        return 0;
    });
    // models.lightmap({inst, ...}, opts): bakes one lightmap for still model copies and draws them with it (task 87,
    // docs/LIGHTMAPS.md), or loads the one baked before (opts.bake = false). True, or nil and why.
    vm.registerFunction("models", "lightmap", [this, models](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        std::vector<ModelModule::InstanceId> ids;
        const lua_Integer count = luaL_len(L, 1);
        for (lua_Integer i = 1; i <= count; ++i) {
            lua_rawgeti(L, 1, i);
            ids.push_back(ModelModule::InstanceId(checkId(L, -1, "models.lightmap")));
            lua_pop(L, 1);
        }
        ModelModule::LightmapBakeRequest request;
        std::string file = "lightmaps/level.png";
        // The sun as it stands: the key light (light 0) when it is a sun.
        if (const Light& key = m_app->lighting().lights[0]; key.enabled && key.isDirectional && glm::length(key.direction) > 1e-6f)
            request.sunDirection = -glm::normalize(key.direction);
        if (lua_istable(L, 2)) {
            auto number = [&](const char* name, float lo, float hi, float& out) {
                lua_getfield(L, 2, name);
                if (lua_isnumber(L, -1)) out = std::clamp(float(lua_tonumber(L, -1)), lo, hi);
                lua_pop(L, 1);
            };
            lua_getfield(L, 2, "file");
            if (lua_isstring(L, -1)) file = lua_tostring(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "bake");
            if (lua_isboolean(L, -1)) request.reuse = !lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "sun");
            if (lua_istable(L, -1)) request.sunDirection = ScriptVM::toVec3(L, lua_gettop(L));
            lua_pop(L, 1);
            number("texelsPerMeter", 0.25f, 64.0f, request.layout.texelsPerMeter);
            float size = float(request.layout.maxSize), sky = float(request.bake.skyRays), sunRays = float(request.bake.sunRays);
            float dilate = float(request.dilate);
            number("maxSize", 64.0f, 8192.0f, size);
            number("sky", 1.0f, 1024.0f, sky);
            number("sunRays", 1.0f, 64.0f, sunRays);
            number("sunAngle", 0.0f, 20.0f, request.bake.sunAngle);
            number("dilate", 0.0f, 16.0f, dilate);
            request.layout.maxSize = uint32_t(size);
            request.bake.skyRays = int(sky);
            request.bake.sunRays = int(sunRays);
            request.dilate = int(dilate);
        }
        if (file.empty() || std::filesystem::path(file).is_absolute() || file.find("..") != std::string::npos)
            return luaL_error(L, "models.lightmap: file is a path inside the game's folder, like \"lightmaps/park.png\"");
        request.maskFile = (std::filesystem::path(gameFolder()) / file).string();
        const std::string error = models->bakeLightmaps(ids, request);
        if (!error.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, ("models.lightmap: " + error).c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("models", "texture", [this, models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.texture");
        const std::string file = lua_isstring(L, 2) ? lua_tostring(L, 2) : "";
        const std::string resolved = file.empty() ? std::string() : resolveTexture(file);
        if (!file.empty() && resolved.empty()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, ("models.texture: no texture '" + file + "' in the game's folder or the packs").c_str());
            return 2;
        }
        models->setTextureOverride(inst, resolved);
        lua_pushboolean(L, 1);
        return 1;
    });
    // models.glow(inst, material, {r,g,b}[, texture | true]): that material of the instance's model
    // glows (linear colour times strength, {0,0,0} = off; "" = every material). Every copy of
    // the model changes with it. Returns how many materials changed.
    vm.registerFunction("models", "glow", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.glow");
        const char* material = lua_isstring(L, 2) ? lua_tostring(L, 2) : "";
        // true for the texture: each material glows through its own albedo map (task 133h: a gem
        // that glows in its own colours and shapes, not as a flat silhouette).
        const bool ownMap = lua_isboolean(L, 4) && lua_toboolean(L, 4);
        const char* texture = ownMap ? ModelModule::kGlowOwnAlbedo : (lua_type(L, 4) == LUA_TSTRING ? lua_tostring(L, 4) : "");
        lua_pushinteger(L, models->setGlow(models->instanceModel(inst), material, ScriptVM::toVec3(L, 3, glm::vec3(0.0f)), texture));
        return 1;
    });
    // models.group(inst[, "name"]) -> its group: the folder the editor's scene tree files it under
    // ("Trees", or nested: "Town/Shop 3"); "" takes it out. A name only: nothing else changes.
    vm.registerFunction("models", "group", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.group");
        if (lua_type(L, 2) == LUA_TSTRING) models->setGroup(inst, lua_tostring(L, 2));
        else if (!lua_isnoneornil(L, 2)) return luaL_error(L, "models.group: the group is a name (a string)");
        lua_pushstring(L, models->group(inst).c_str());
        return 1;
    });
    // models.name(inst[, "name"]) -> its name: what the editor's scene tree shows for it ("Big oak"; F2 there sets it
    // too); "" takes it off and the tree shows its file's name again.
    vm.registerFunction("models", "name", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.name");
        if (lua_type(L, 2) == LUA_TSTRING) models->setName(inst, lua_tostring(L, 2));
        else if (!lua_isnoneornil(L, 2)) return luaL_error(L, "models.name: the name is a string");
        lua_pushstring(L, models->name(inst).c_str());
        return 1;
    });
    // models.find("UAL1") -> the instances whose model or name has that text in it (any case), oldest first: how a model's
    // own node graph finds its model (khy/GameNodes.h node.owned).
    vm.registerFunction("models", "find", [this, models](lua_State* L) {
        std::string part = luaL_checkstring(L, 1);
        for (char& c : part) c = char(std::tolower(static_cast<unsigned char>(c)));
        auto has = [&](std::string text) {
            for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
            return text.find(part) != std::string::npos;
        };
        lua_newtable(L);
        int n = 0;
        for (const ModelInstance& m : m_models) {
            if (!has(models->name(m.id))) continue;
            lua_pushinteger(L, lua_Integer(m.id));
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // models.inGroup("Trees") -> every model in that group or a group inside it ("Town" holds "Town/Shop 3"), as a list
    // of instances: a group's script walks them (for _, m in ipairs(models.inGroup("Trees")) do ... end).
    vm.registerFunction("models", "inGroup", [models](lua_State* L) {
        const std::vector<ModelModule::InstanceId> all = models->inGroup(luaL_checkstring(L, 1));
        lua_createtable(L, int(all.size()), 0);
        for (size_t i = 0; i < all.size(); ++i) {
            lua_pushinteger(L, lua_Integer(all[i]));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    vm.registerFunction("models", "visible", [this, models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.visible");
        m_drivenModels.insert(inst); // G899: its script shows and hides it
        if (!m_bakedAway.count(inst)) models->setVisible(inst, lua_toboolean(L, 2)); // moved into the scene: its copy is the one seen
        return 0;
    });
    // A clip argument: its name, or its number (1-based) in models.clips();
    // -1 for nil when `allowNil`.
    auto clipArg = [](lua_State* L, int idx, const ModelData* d, const char* what, bool allowNil) -> int {
        int clip = -1;
        if (lua_isinteger(L, idx)) {
            clip = int(lua_tointeger(L, idx)) - 1;
        } else if (lua_isstring(L, idx)) {
            const std::string want = lua_tostring(L, idx);
            if (d)
                for (size_t k = 0; k < d->animations.size(); ++k)
                    if (d->animations[k].name == want) clip = int(k);
            if (clip < 0) khy::luaError(L, "%s: the model has no clip named '%s' (see models.clips)", what, want.c_str());
            return clip;
        } else if (!allowNil || !lua_isnoneornil(L, idx)) {
            khy::luaError(L, "%s: clip must be a name%s", what, allowNil ? ", a number or nil" : " or a number");
        }
        if (clip >= 0 && (!d || clip >= int(d->animations.size())))
            return luaL_error(L, "%s: clip %d doesn't exist (the model has %d)", what, clip + 1, d ? int(d->animations.size()) : 0);
        return clip;
    };
    // models.play(instance, clip [, loop=true, speed=1]): clip by name, or
    // its number (1-based) in models.clips(); nil stops.
    vm.registerFunction("models", "play", [this, models, owned, clipArg](lua_State* L) {
        const auto inst = owned(L, 1, "models.play");
        m_drivenModels.insert(inst);
        const int clip = clipArg(L, 2, models->model(models->instanceModel(inst)), "models.play", true);
        models->playAnimation(inst, clip, lua_isnoneornil(L, 3) ? true : bool(lua_toboolean(L, 3)), float(luaL_optnumber(L, 4, 1.0)));
        return 0;
    });
    // models.speed(instance, speed): the clip models.play plays goes on at this speed from where it is (no restart; 1 its
    // own pace): a walk kept matched to how fast the body moves (models.strideSpeed).
    vm.registerFunction("models", "speed", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.speed");
        const double speed = luaL_checknumber(L, 2);
        if (!std::isfinite(speed)) return luaL_error(L, "models.speed: speed must be a number");
        models->setAnimationSpeed(inst, float(speed));
        return 0;
    });
    // models.share(instance [, on = true]) -> whether it is drawn from a shared pose now (ENG-F73: a crowd's
    // looping clips skinned once per copy and drawn instanced; docs/AI.md "Crowds").
    // models.stats() -> {draws, instanced, shared, copies}: last frame's draw calls, instances drawn instanced,
    // instances drawn from shared poses, and the shared-pose copies alive.
    vm.registerFunction("models", "stats", [models](lua_State* L) {
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, lua_Integer(models->drawCallsLastFrame()));
        lua_setfield(L, -2, "draws");
        lua_pushinteger(L, lua_Integer(models->instancedLastFrame()));
        lua_setfield(L, -2, "instanced");
        lua_pushinteger(L, lua_Integer(models->sharedDrawnLastFrame()));
        lua_setfield(L, -2, "shared");
        lua_pushinteger(L, lua_Integer(models->poseCopies()));
        lua_setfield(L, -2, "copies");
        return 1;
    });
    vm.registerFunction("models", "share", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "models.share");
        models->setSharedPose(inst, lua_isnoneornil(L, 2) ? true : bool(lua_toboolean(L, 2)));
        lua_pushboolean(L, models->sharesPose(inst));
        return 1;
    });
    // models.lod(instance) -> level of detail now (0 = full). models.autoLod([on]) -> whether automatic levels of
    // detail are on (docs/LOD.md); models.lodStats() -> instances below full detail, triangles saved (last frame).
    vm.registerFunction("models", "lod", [models, owned](lua_State* L) {
        lua_pushinteger(L, models->lodOf(owned(L, 1, "models.lod")));
        return 1;
    });
    vm.registerFunction("models", "autoLod", [models](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) models->setAutoLod(lua_toboolean(L, 1));
        lua_pushboolean(L, models->autoLod());
        return 1;
    });
    // models.lodStats() -> instances below full detail, triangles saved, impostor cards drawn (last frame)
    vm.registerFunction("models", "lodStats", [models](lua_State* L) {
        lua_pushinteger(L, lua_Integer(models->lodInstancesLastFrame()));
        lua_pushinteger(L, lua_Integer(models->lodTrianglesSavedLastFrame()));
        lua_pushinteger(L, lua_Integer(models->impostorsLastFrame()));
        return 3;
    });
    // models.lodFade([seconds]) -> the cross-fade between levels (docs/LOD.md "Cross-fades"; 0 = switch at once)
    vm.registerFunction("models", "lodFade", [models](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) models->setLodFade(std::clamp(static_cast<float>(luaL_checknumber(L, 1)), 0.0f, 1.0f));
        lua_pushnumber(L, static_cast<lua_Number>(models->lodFade()));
        return 1;
    });
    // models.lodBias([bias]) -> how far full detail reaches (graphics.lodBias, docs/LOD.md; 2 = default, > 1 farther, 0.25..4)
    vm.registerFunction("models", "lodBias", [models](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) models->setLodBias(std::clamp(static_cast<float>(luaL_checknumber(L, 1)), 0.25f, 4.0f));
        lua_pushnumber(L, static_cast<lua_Number>(models->lodBias()));
        return 1;
    });
    // ---- face.*: facial animation on a skinned model's blend shapes (docs/FACIAL_ANIMATION.md)
    // face.expressions(instance) -> {"happy", "blink", "aa", ...}: what this model can do.
    vm.registerFunction("face", "expressions", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "face.expressions");
        const std::vector<std::string> list = models->face(inst).expressions();
        lua_createtable(L, int(list.size()), 0);
        int i = 1;
        for (const std::string& e : list) {
            lua_pushstring(L, e.c_str());
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
    // face.morphs(instance) -> {"smile", "jawOpen", ...}: the model's blend shapes by their own names.
    vm.registerFunction("face", "morphs", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "face.morphs");
        const std::vector<std::string> list = models->morphNames(inst);
        lua_createtable(L, int(list.size()), 0);
        int i = 1;
        for (const std::string& e : list) {
            lua_pushstring(L, e.c_str());
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
    // face.expression(instance, "happy" [, weight=1]) -> true, or false when the model cannot do it.
    vm.registerFunction("face", "expression", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "face.expression");
        lua_pushboolean(L, models->face(inst).setExpression(luaL_checkstring(L, 2), float(luaL_optnumber(L, 3, 1.0))));
        return 1;
    });
    // face.morph(instance, "jawOpen", weight): one blend shape directly, by any spelling of its name.
    vm.registerFunction("face", "morph", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "face.morph");
        lua_pushboolean(L, models->face(inst).setMorph(luaL_checkstring(L, 2), float(luaL_checknumber(L, 3))));
        return 1;
    });
    // face.say(instance, text, seconds): the mouth moves through the vowels of the text for that long.
    vm.registerFunction("face", "say", [models, owned](lua_State* L) {
        const auto inst = owned(L, 1, "face.say");
        models->face(inst).say(FaceRig::lipSyncFromText(luaL_checkstring(L, 2), float(luaL_checknumber(L, 3))));
        return 0;
    });
    // face.level(instance, 0..1): the mouth follows a voice's loudness (call it every frame while it talks).
    vm.registerFunction("face", "level", [models, owned](lua_State* L) {
        models->face(owned(L, 1, "face.level")).setSpeechLevel(float(luaL_checknumber(L, 2)));
        return 0;
    });
    vm.registerFunction("face", "blink", [models, owned](lua_State* L) {
        models->face(owned(L, 1, "face.blink")).blink();
        return 0;
    });
    // face.autoBlink(instance, on): on by default.
    vm.registerFunction("face", "autoBlink", [models, owned](lua_State* L) {
        models->face(owned(L, 1, "face.autoBlink")).setAutoBlink(lua_toboolean(L, 2));
        return 0;
    });
    vm.registerFunction("face", "clear", [models, owned](lua_State* L) {
        models->face(owned(L, 1, "face.clear")).clear();
        return 0;
    });
    // models.event(model, clip, seconds, name): an animation event, the
    // "AnimEvent" hook for every script model of `model` playing `clip`.
    // models.event(model, clip, nil) removes that clip's events.
    vm.registerFunction("models", "event", [models, clipArg](lua_State* L) {
        const auto model = ModelModule::ModelId(checkId(L, 1, "models.event"));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "models.event: %d is not a loaded model (use models.load)", int(model));
        const int clip = clipArg(L, 2, d, "models.event", false);
        if (clip < 0) return luaL_error(L, "models.event: clip numbers start at 1");
        if (lua_isnoneornil(L, 3)) {
            models->clearClipEvents(model, clip);
            return 0;
        }
        const float seconds = float(luaL_checknumber(L, 3));
        const std::string name = luaL_checkstring(L, 4);
        if (!(seconds >= 0.0f) || seconds > d->animations[size_t(clip)].duration + 1e-4f)
            return luaL_error(L, "models.event: %f s is outside the clip (0 to %f s)", double(seconds), double(d->animations[size_t(clip)].duration));
        models->addClipEvent(model, clip, seconds, name);
        return 0;
    });
    // models.clips(model) -> { "Idle", "Walk", ... }
    vm.registerFunction("models", "clips", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.clips")));
        if (!d) return luaL_error(L, "models.clips: %d is not a loaded model", int(lua_tointeger(L, 1)));
        lua_createtable(L, int(d->animations.size()), 0);
        for (size_t k = 0; k < d->animations.size(); ++k) {
            lua_pushstring(L, d->animations[k].name.c_str());
            lua_rawseti(L, -2, lua_Integer(k) + 1);
        }
        return 1;
    });
    // models.strideSpeed(model, clip) -> m/s, or nil: how fast a walk or run clip's own stride carries the body (its standing
    // foot going back under the hips; khy::clipStrideSpeed, measured once a clip). A script that moves a body plays the
    // clip at its move speed / this, so the feet don't slide (Chaos Buddies' rival and buddies, CB 12 Dec). nil for a clip
    // with no stride (an idle) or a model without feet.
    vm.registerFunction("models", "strideSpeed", [models, clipArg](lua_State* L) {
        const auto model = ModelModule::ModelId(checkId(L, 1, "models.strideSpeed"));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "models.strideSpeed: %d is not a loaded model", int(lua_tointeger(L, 1)));
        const int clip = clipArg(L, 2, d, "models.strideSpeed", false);
        if (clip < 0) return 0;
        static std::unordered_map<uint64_t, float> measured; // (model, clip) -> m/s: a model's clips never change once loaded
        const uint64_t key = (uint64_t(model) << 24) | uint64_t(uint32_t(clip));
        auto it = measured.find(key);
        if (it == measured.end()) {
            // (one AnimationSet a model, kept: making it turns every clip into frames, too slow to do for each clip)
            static std::unordered_map<ModelModule::ModelId, std::unique_ptr<const AnimationSet>> sets;
            std::unique_ptr<const AnimationSet>& set = sets[model];
            if (!set) set = std::make_unique<const AnimationSet>(*d);
            it = measured.emplace(key, clipStrideSpeed(*d, *set, clip)).first;
        }
        if (!(it->second > 0.0f)) return 0;
        lua_pushnumber(L, lua_Number(it->second));
        return 1;
    });
    // models.bounds(model) -> min, max (model space)
    vm.registerFunction("models", "bounds", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.bounds")));
        if (!d) return luaL_error(L, "models.bounds: %d is not a loaded model", int(lua_tointeger(L, 1)));
        ScriptVM::pushVec3(L, d->boundsMin);
        ScriptVM::pushVec3(L, d->boundsMax);
        return 2;
    });
    // models.centreAt(model, from, to) -> Vec (model space): the middle of the vertices between those
    // heights (fractions of the box, 0 bottom .. 1 top), e.g. a torch's head at 0.9..1 (khy/ModelShape.h).
    vm.registerFunction("models", "centreAt", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.centreAt")));
        if (!d) return luaL_error(L, "models.centreAt: %d is not a loaded model", int(lua_tointeger(L, 1)));
        const float from = float(luaL_checknumber(L, 2)), to = float(luaL_checknumber(L, 3));
        if (!std::isfinite(from) || !std::isfinite(to)) return luaL_error(L, "models.centreAt: from and to must be numbers");
        ScriptVM::pushVec3(L, modelCentreAt(*d, from, to));
        return 1;
    });
    // models.walkTop(model) -> height (model space) of the face you stand on: the area-weighted middle
    // height of its upward faces, not its highest bump (khy/ModelShape.h).
    vm.registerFunction("models", "walkTop", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.walkTop")));
        if (!d) return luaL_error(L, "models.walkTop: %d is not a loaded model", int(lua_tointeger(L, 1)));
        lua_pushnumber(L, static_cast<lua_Number>(modelWalkTop(*d)));
        return 1;
    });
    // models.islands(model) -> {{pos, size, right, up, forward, uv, tris}...}: the model's pieces (khy::modelIslands): its
    // islands of connected triangles, each as its own box (pos its middle, size along its axes, longest first; right, up
    // and forward those axes as Vecs) and the middle of its texture coordinates (which swatch of an atlas it wears). A
    // Synty building's planks, trims, sheets and hinges: build it again as a breakable piece by piece (Kees 2026-11-29).
    vm.registerFunction("models", "islands", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.islands")));
        if (!d) return luaL_error(L, "models.islands: %d is not a loaded model", int(lua_tointeger(L, 1)));
        const std::vector<ModelIsland> islands = modelIslands(*d);
        lua_createtable(L, int(islands.size()), 0);
        for (size_t i = 0; i < islands.size(); ++i) {
            const ModelIsland& o = islands[i];
            lua_createtable(L, 0, 7);
            ScriptVM::pushVec3(L, o.centre);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, o.half * 2.0f);
            lua_setfield(L, -2, "size");
            ScriptVM::pushVec3(L, o.axes[0]);
            lua_setfield(L, -2, "right");
            ScriptVM::pushVec3(L, o.axes[1]);
            lua_setfield(L, -2, "up");
            ScriptVM::pushVec3(L, o.axes[2]);
            lua_setfield(L, -2, "forward");
            lua_createtable(L, 2, 0);
            lua_pushnumber(L, double(o.uv.x));
            lua_rawseti(L, -2, 1);
            lua_pushnumber(L, double(o.uv.y));
            lua_rawseti(L, -2, 2);
            lua_setfield(L, -2, "uv");
            lua_pushinteger(L, lua_Integer(o.triangles.size()));
            lua_setfield(L, -2, "tris");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // models.without(model, {names = {"Crate"}, below = 0.8}) -> new model, {dropped mesh names}: a copy of the model with
    // the meshes whose name holds any of `names` (any case) or whose top lies below `below` m (model space) left out.
    // A pack model that comes with a part of its own the game draws itself (CB 15 Dec 23:36: the Battle Royale drop chute's
    // own yellow crate fell inside the game's crate; "each attachment is its own thing"). Same model and options: same copy.
    vm.registerFunction("models", "without", [models](lua_State* L) {
        const auto id = ModelModule::ModelId(checkId(L, 1, "models.without"));
        const ModelData* d = models->model(id);
        if (!d) return luaL_error(L, "models.without: %d is not a loaded model", int(id));
        luaL_checktype(L, 2, LUA_TTABLE);
        std::vector<std::string> names;
        lua_getfield(L, 2, "names");
        if (lua_istable(L, -1))
            for (lua_Integer i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (!lua_isstring(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                std::string n = lua_tostring(L, -1);
                std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                names.push_back(n);
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        const float below = ScriptVM::fieldNumber(L, 2, "below", -1e9f);
        std::string key = "without:" + std::to_string(id) + ":" + std::to_string(below);
        for (const std::string& n : names) key += ":" + n;
        ModelData copy = *d;
        copy.meshes.clear();
        lua_newtable(L); // (the dropped names, pushed after the id below)
        int dropped = 0;
        for (const ModelMesh& m : d->meshes) {
            std::string lower = m.name;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            bool drop = std::any_of(names.begin(), names.end(), [&](const std::string& n) { return !n.empty() && lower.find(n) != std::string::npos; });
            if (!drop && below > -1e8f && !m.vertices.empty()) {
                float top = -1e30f;
                for (const ModelVertex& v : m.vertices) top = std::max(top, v.position.y);
                drop = top < below;
            }
            if (drop) {
                lua_pushstring(L, m.name.c_str());
                lua_rawseti(L, -2, ++dropped);
            } else {
                copy.meshes.push_back(m);
            }
        }
        const ModelModule::ModelId made = models->find(key) ? models->find(key) : models->add(std::move(copy), key);
        lua_pushinteger(L, lua_Integer(made));
        lua_insert(L, -2);
        return 2;
    });
    // models.cook(model [, {maxError = 0.02, maxParts = 16, attachShare = 0.15, hullCorners = 24, samples = 600}]) -> {parts, pieces,
    // attachments, boxes, wraps, out_mm, in_mm, ms}: the model's collision made from its own mesh (khy/ShapeCook.h, G816): its
    // islands, attachments (stairs, rails) kept apart, each part a box or a convex wrap, merged while within maxError of the real faces.
    // Each part: {kind = "box" | "wrap", attachment, name, pieces, tris, out_mm, in_mm, pos, size, right, up, forward (a box),
    // points (a wrap's corners)}; out_mm is how far it sticks out past the real faces, in_mm how far the faces stick out of it.
    // Logs "[cook] <model>: ..." once per call.
    vm.registerFunction("models", "cook", [models](lua_State* L) {
        const ModelData* d = models->model(ModelModule::ModelId(checkId(L, 1, "models.cook")));
        if (!d) return luaL_error(L, "models.cook: %d is not a loaded model", int(lua_tointeger(L, 1)));
        shapecook::Options o;
        if (lua_istable(L, 2)) {
            auto num = [&](const char* k, float& v, float lo, float hi) {
                lua_getfield(L, 2, k);
                if (lua_isnumber(L, -1)) v = std::clamp(static_cast<float>(lua_tonumber(L, -1)), lo, hi);
                lua_pop(L, 1);
            };
            float parts = float(o.maxParts), corners = float(o.hullCorners), samples = float(o.samples);
            num("maxError", o.maxError, 0.001f, 1.0f);
            num("maxParts", parts, 1.0f, 256.0f);
            num("attachShare", o.attachShare, 0.0f, 1.0f);
            num("hullCorners", corners, 8.0f, 64.0f);
            num("samples", samples, 16.0f, 20000.0f);
            o.maxParts = int(parts);
            o.hullCorners = int(corners);
            o.samples = int(samples);
        }
        const shapecook::Result r = shapecook::cookModel(*d, o);
        log::get("Scripts")->info("[cook] {}: {} pieces -> {} parts ({} boxes, {} wraps, {} attachments), out {:.1f} mm, in {:.1f} mm, {:.0f} ms",
                                  d->sourcePath, r.pieces, r.parts.size(), r.boxes, r.wraps, r.attachments, r.worstOut * 1000.0f, r.worstIn * 1000.0f, r.ms);
        lua_createtable(L, 0, 8);
        lua_createtable(L, int(r.parts.size()), 0);
        for (size_t i = 0; i < r.parts.size(); ++i) {
            const shapecook::Part& p = r.parts[i];
            lua_createtable(L, 0, 12);
            lua_pushstring(L, p.box() ? "box" : "wrap");
            lua_setfield(L, -2, "kind");
            lua_pushboolean(L, p.attachment);
            lua_setfield(L, -2, "attachment");
            lua_pushstring(L, p.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, lua_Integer(p.pieces.size()));
            lua_setfield(L, -2, "pieces");
            lua_pushinteger(L, lua_Integer(p.triangles));
            lua_setfield(L, -2, "tris");
            lua_pushnumber(L, double(p.out) * 1000.0);
            lua_setfield(L, -2, "out_mm");
            lua_pushnumber(L, double(p.in) * 1000.0);
            lua_setfield(L, -2, "in_mm");
            if (p.box()) {
                const glm::mat3 rot = glm::mat3_cast(p.shape.rotation);
                ScriptVM::pushVec3(L, p.shape.centre);
                lua_setfield(L, -2, "pos");
                ScriptVM::pushVec3(L, p.shape.half * 2.0f);
                lua_setfield(L, -2, "size");
                ScriptVM::pushVec3(L, rot[0]);
                lua_setfield(L, -2, "right");
                ScriptVM::pushVec3(L, rot[1]);
                lua_setfield(L, -2, "up");
                ScriptVM::pushVec3(L, rot[2]);
                lua_setfield(L, -2, "forward");
            } else {
                lua_createtable(L, int(p.shape.points.size()), 0);
                for (size_t k = 0; k < p.shape.points.size(); ++k) {
                    ScriptVM::pushVec3(L, p.shape.points[k]);
                    lua_rawseti(L, -2, lua_Integer(k) + 1);
                }
                lua_setfield(L, -2, "points");
            }
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "parts");
        lua_pushinteger(L, lua_Integer(r.pieces));
        lua_setfield(L, -2, "pieces");
        lua_pushinteger(L, lua_Integer(r.attachments));
        lua_setfield(L, -2, "attachments");
        lua_pushinteger(L, lua_Integer(r.boxes));
        lua_setfield(L, -2, "boxes");
        lua_pushinteger(L, lua_Integer(r.wraps));
        lua_setfield(L, -2, "wraps");
        lua_pushnumber(L, double(r.worstOut) * 1000.0);
        lua_setfield(L, -2, "out_mm");
        lua_pushnumber(L, double(r.worstIn) * 1000.0);
        lua_setfield(L, -2, "in_mm");
        lua_pushnumber(L, r.ms);
        lua_setfield(L, -2, "ms");
        return 1;
    });
}

// ------------------------------------------------------------- breakable.*
// charge.update(key, dt, held [, settings]) -> state: a hold-to-charge strike (khy/ChargedStrike.h), one per key (a
// player's slap, a hammer). settings is an item's "charge" block (khy/LuaCharge.h), read when given; the state is
// {charging, held, charge, sweet, windBack, released, tap, force, radius, damage}, released for one frame.
// charge.state(key) -> the same without a step (nil for an unknown key); charge.cancel(key) drops a charge unstruck.
void ScriptModule::bindCharge() {
    ScriptVM& vm = *m_vm;
    auto charges = std::make_shared<std::unordered_map<std::string, ChargedStrike>>();
    vm.registerFunction("charge", "update", [charges](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        const float dt = static_cast<float>(luaL_checknumber(L, 2));
        const bool held = lua_toboolean(L, 3) != 0;
        if (!std::isfinite(dt) || dt < 0.0f) return luaL_error(L, "charge.update: dt must be 0 or more seconds");
        ChargedStrike& c = (*charges)[key];
        if (lua_istable(L, 4)) {
            ChargeSettings s = c.settings();
            const char* why = nullptr;
            if (!readChargeSettings(L, 4, s, &why)) return luaL_error(L, "charge.update: %s", why ? why : "bad settings");
            c.settings() = s;
        }
        c.update(dt, held);
        pushChargeState(L, c.state());
        return 1;
    });
    vm.registerFunction("charge", "state", [charges](lua_State* L) {
        const auto it = charges->find(luaL_checkstring(L, 1));
        if (it == charges->end()) return 0;
        pushChargeState(L, it->second.state());
        return 1;
    });
    vm.registerFunction("charge", "cancel", [charges](lua_State* L) {
        const auto it = charges->find(luaL_checkstring(L, 1));
        if (it != charges->end()) it->second.cancel();
        return 0;
    });
}

#if KHY_ENABLE_FEMFX
namespace {
constexpr const char* kJoltBreakables = "khy.breakable.jolt";
constexpr const char* kFemfxBreakables = "khy.breakable.femfx";
// FEMFX breakables' ids as scripts see them beside Jolt's: the FEMFX handle plus this (Jolt's ids count up from 1).
constexpr lua_Integer kFemfxIdBase = lua_Integer(1) << 40;

// Calls `table`'s `name` (a registry table: Jolt's or FEMFX's breakable.*) with every argument given; returns how many
// values it gave back, left on the stack in place of the arguments.
int forwardBreakable(lua_State* L, const char* table, const char* name) {
    const int n = lua_gettop(L);
    lua_getfield(L, LUA_REGISTRYINDEX, table);
    lua_getfield(L, -1, name);
    lua_remove(L, -2);
    lua_insert(L, 1);
    lua_call(L, n, LUA_MULTRET);
    return lua_gettop(L);
}
// The same with the arguments copied, so a second call can have them too: the results sit on top of the arguments.
int forwardBreakableKeep(lua_State* L, const char* table, const char* name) {
    const int n = lua_gettop(L);
    lua_getfield(L, LUA_REGISTRYINDEX, table);
    lua_getfield(L, -1, name);
    lua_remove(L, -2);
    for (int i = 1; i <= n; ++i) lua_pushvalue(L, i);
    lua_call(L, n, LUA_MULTRET);
    return lua_gettop(L) - n;
}
bool isFemfxId(lua_State* L, int index) {
    return lua_isinteger(L, index) && lua_tointeger(L, index) >= kFemfxIdBase;
}
// A result's "breakable" field (flying's entries, hit's table) moved into FEMFX's id range.
void shiftBreakableField(lua_State* L, int table) {
    lua_getfield(L, table, "breakable");
    if (lua_isinteger(L, -1)) {
        const lua_Integer id = lua_tointeger(L, -1) + kFemfxIdBase;
        lua_pop(L, 1);
        lua_pushinteger(L, id);
        lua_setfield(L, table, "breakable");
    } else {
        lua_pop(L, 1);
    }
}
// game.json "physics": {"breakables": "femfx"} (Game settings > Physics): box and ball are made on FEMFX unless a call
// says femfx = false. Read again when game.json changes (looked at once a second at most).
bool femfxBreakablesByDefault(const std::string& gameFolder) {
    static std::string folder;
    static std::filesystem::file_time_type seen{};
    static bool femfx = false;
    static std::chrono::steady_clock::time_point checked{};
    const auto now = std::chrono::steady_clock::now(); // determinism: ok (how often game.json is looked at)
    if (folder == gameFolder && now - checked < std::chrono::seconds(1)) return femfx;
    checked = now;
    const std::filesystem::path file = std::filesystem::path(gameFolder) / "game.json";
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(file, ec);
    if (folder == gameFolder && !ec && stamp == seen) return femfx;
    folder = gameFolder;
    seen = ec ? std::filesystem::file_time_type{} : stamp;
    femfx = false;
    std::ifstream in(file);
    const nlohmann::json j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json();
    if (j.is_object() && j.contains("physics") && j["physics"].is_object()) {
        const auto& b = j["physics"].value("breakables", std::string());
        femfx = b == "femfx";
    }
    return femfx;
}

void bindBreakableDispatch(ScriptVM& vm, const std::string& folder) {
    lua_State* S = vm.state();
    lua_getglobal(S, "breakable");
    lua_setfield(S, LUA_REGISTRYINDEX, kFemfxBreakables);
    lua_pushnil(S);
    lua_setglobal(S, "breakable");
    // Every Jolt call, by name (FEMFX's are all among them: BreakableApi.FemfxNamesAreAllOnJoltAndTheSharedOnesOnBoth).
    std::vector<std::string> names;
    lua_getfield(S, LUA_REGISTRYINDEX, kJoltBreakables);
    lua_pushnil(S);
    while (lua_next(S, -2)) {
        if (lua_type(S, -2) == LUA_TSTRING) names.emplace_back(lua_tostring(S, -2));
        lua_pop(S, 1);
    }
    lua_pop(S, 1);
    std::sort(names.begin(), names.end());
    const std::set<std::string> byId = { "remove", "broken", "pieces" };
    for (const std::string& name : names) {
        if (name == "box" || name == "ball") {
            vm.registerFunction("breakable", name, [name, folder](lua_State* L) {
                luaL_checktype(L, 1, LUA_TTABLE);
                lua_getfield(L, 1, "femfx");
                const bool asked = !lua_isnil(L, -1);
                const bool femfx = asked ? lua_toboolean(L, -1) != 0 : femfxBreakablesByDefault(folder);
                lua_pop(L, 1);
                if (!femfx) return forwardBreakable(L, kJoltBreakables, name.c_str());
                const int got = forwardBreakable(L, kFemfxBreakables, name.c_str());
                if (got >= 1 && lua_isinteger(L, 1)) {
                    const lua_Integer id = lua_tointeger(L, 1) + kFemfxIdBase;
                    lua_pushinteger(L, id);
                    lua_replace(L, 1);
                }
                return got;
            });
        } else if (byId.count(name)) {
            vm.registerFunction("breakable", name, [name](lua_State* L) {
                if (!isFemfxId(L, 1)) return forwardBreakable(L, kJoltBreakables, name.c_str());
                lua_pushinteger(L, lua_tointeger(L, 1) - kFemfxIdBase);
                lua_replace(L, 1);
                return forwardBreakable(L, kFemfxBreakables, name.c_str());
            });
        } else if (name == "count") {
            vm.registerFunction("breakable", name, [](lua_State* L) {
                lua_settop(L, 0);
                const int a = forwardBreakable(L, kJoltBreakables, "count");
                const lua_Integer jolt = a >= 1 ? lua_tointeger(L, 1) : 0;
                lua_settop(L, 0);
                const int b = forwardBreakable(L, kFemfxBreakables, "count");
                const lua_Integer femfx = b >= 1 ? lua_tointeger(L, 1) : 0;
                lua_settop(L, 0);
                lua_pushinteger(L, jolt + femfx);
                return 1;
            });
        } else if (name == "flying") {
            // Both lists in one: FEMFX's entries after Jolt's, their breakable in FEMFX's id range.
            vm.registerFunction("breakable", name, [](lua_State* L) {
                const int n = lua_gettop(L);
                if (forwardBreakableKeep(L, kJoltBreakables, "flying") < 1 || !lua_istable(L, n + 1)) return luaL_error(L, "breakable.flying: no list");
                lua_settop(L, n + 1);
                const int out = n + 1;
                lua_Integer next = lua_Integer(lua_rawlen(L, out));
                lua_getfield(L, LUA_REGISTRYINDEX, kFemfxBreakables);
                lua_getfield(L, -1, "flying");
                lua_remove(L, -2);
                for (int i = 1; i <= n; ++i) lua_pushvalue(L, i);
                lua_call(L, n, 1);
                if (lua_istable(L, -1)) {
                    const int femfx = lua_gettop(L);
                    const lua_Integer m = lua_Integer(lua_rawlen(L, femfx));
                    for (lua_Integer i = 1; i <= m; ++i) {
                        lua_rawgeti(L, femfx, i);
                        if (lua_istable(L, -1)) shiftBreakableField(L, lua_gettop(L));
                        lua_rawseti(L, out, ++next);
                    }
                }
                lua_settop(L, out);
                return 1;
            });
        } else if (name == "hit") {
            // What Jolt's hit finds, else FEMFX's.
            vm.registerFunction("breakable", name, [](lua_State* L) {
                const int n = lua_gettop(L);
                const int got = forwardBreakableKeep(L, kJoltBreakables, "hit");
                if (got >= 1 && !lua_isnil(L, n + 1)) {
                    for (int i = 0; i < n; ++i) lua_remove(L, 1);
                    return got;
                }
                lua_settop(L, n);
                const int femfx = forwardBreakable(L, kFemfxBreakables, "hit");
                if (femfx >= 1 && lua_istable(L, 1)) shiftBreakableField(L, 1);
                return femfx;
            });
        } else if (name == "crack" || name == "blast") {
            // Settings for both (crack: Jolt's answer is given back), a blast on both (the pieces it broke, added up).
            vm.registerFunction("breakable", name, [name](lua_State* L) {
                const int n = lua_gettop(L);
                const int got = forwardBreakableKeep(L, kFemfxBreakables, name.c_str());
                const lua_Integer femfx = got >= 1 && lua_isinteger(L, n + 1) ? lua_tointeger(L, n + 1) : 0;
                lua_settop(L, n);
                const int jolt = forwardBreakable(L, kJoltBreakables, name.c_str());
                if (name == "blast" && jolt >= 1 && lua_isinteger(L, 1)) {
                    const lua_Integer sum = lua_tointeger(L, 1) + femfx;
                    lua_settop(L, 0);
                    lua_pushinteger(L, sum);
                    return 1;
                }
                return jolt;
            });
        } else if (name == "femfx") {
            vm.registerFunction("breakable", name, [](lua_State* L) {
                lua_pushboolean(L, 1);
                return 1;
            });
        } else {
            // Jolt only (joints, structure, save/load, pin...): an id FEMFX made is refused, not read as a Jolt one.
            vm.registerFunction("breakable", name, [name](lua_State* L) {
                if (isFemfxId(L, 1))
                    return luaL_error(L, "breakable.%s: %d is a FEMFX breakable (made with femfx = true); this call is for Jolt ones", name.c_str(),
                                      int(lua_tointeger(L, 1) - kFemfxIdBase));
                return forwardBreakable(L, kJoltBreakables, name.c_str());
            });
        }
    }
}
} // namespace
#endif

void ScriptModule::bindBreakables() {
#if KHY_ENABLE_FEMFX
    auto* femfx = m_app->getModule<PhysicsModule>();
    if (!femfx) return;
    ScriptVM& vm = *m_vm;
    // G384 (LIST 7 Dec, option A): a game with a Jolt world has Jolt's breakable.* (every call) and FEMFX's beside it.
    // Jolt's table was bound first; it is put aside here, FEMFX's is bound into a fresh one, and bindBreakableDispatch
    // makes the table scripts see: box/ball on FEMFX when asked (femfx = true, or Game settings > Physics), the rest by id.
    const bool both = m_rigidBreakables != nullptr;
    if (both) {
        lua_State* S = vm.state();
        lua_getglobal(S, "breakable");
        lua_setfield(S, LUA_REGISTRYINDEX, kJoltBreakables);
        lua_pushnil(S);
        lua_setglobal(S, "breakable");
    }

    struct Preset { const char* name; Material m; FracturePattern pattern; float chunk; };
    auto presets = std::make_shared<std::vector<Preset>>();
    {
        // The showcase's breaking-yard materials (textureId: PhysicsModule's
        // library order, 0 wood, 1 stone, 2 iron, 3 rubber, 4 glass).
        Material glass; glass.density = 2500.0f; glass.stiffness = 7.0e7f; glass.poissonsRatio = 0.22f;
        glass.fractureStressThreshold = 1.0e5f; glass.roughness = 0.05f; glass.textureId = 4;
        Material stone; stone.density = 2500.0f; stone.stiffness = 3.0e7f; stone.poissonsRatio = 0.25f;
        stone.fractureStressThreshold = 1.0e5f; stone.roughness = 0.9f; stone.textureId = 1;
        Material wood; wood.density = 600.0f; wood.stiffness = 1.0e7f; wood.poissonsRatio = 0.3f;
        wood.fractureStressThreshold = 1.5e5f; wood.roughness = 0.75f; wood.textureId = 0;
        Material iron; iron.density = 7800.0f; iron.stiffness = 2.0e8f; iron.fractureStressThreshold = 1.0e12f;
        iron.metallic = 1.0f; iron.roughness = 0.35f; iron.textureId = 2;
        Material ice = glass; ice.density = 920.0f; ice.stiffness = 9.0e6f; ice.fractureStressThreshold = 4.0e4f; ice.roughness = 0.15f;
        *presets = {{"glass", glass, FracturePattern::Radial, 0.45f},
                    {"stone", stone, FracturePattern::Voronoi, 0.3f},
                    {"wood", wood, FracturePattern::Splinters, 0.35f},
                    {"ice", ice, FracturePattern::Shards, 0.2f},
                    {"iron", iron, FracturePattern::Solid, 1.0f}};
    }
    // Any other shared material id ("concrete", "brick", "cardboard", ...; khy/MaterialLibrary.h), as on rigid
    // breakables (ScriptBreakables.cpp lookOf): the preset its BreakStyle is nearest to, with the material's own
    // density, roughness and piece size. Made once for each id (the map keeps them where breakables point at them).
    auto shared = std::make_shared<std::unordered_map<std::string, std::pair<std::string, Preset>>>();
    auto preset = [presets, shared](lua_State* L, int table, const char* what) -> const Preset& {
        const std::string want = ScriptVM::fieldString(L, table, "material", "stone");
        for (const Preset& p : *presets)
            if (want == p.name) return p;
        if (auto it = shared->find(want); it != shared->end()) return it->second.second;
        if (const MaterialInfo* info = MaterialLibrary::shared().find(want)) {
            size_t base = 1; // stone
            switch (info->breaks) {
            case BreakStyle::Shatter:
            case BreakStyle::Burst:
            case BreakStyle::Crack: base = info->roughness < 0.2f ? (info->density < 1500.0f ? 3 : 0) : 1; break;
            case BreakStyle::Splinter: base = 2; break;
            case BreakStyle::Crumble:
            case BreakStyle::Tear: base = 1; break;
            case BreakStyle::Bend:
            case BreakStyle::None: base = 4; break;
            }
            Preset made = (*presets)[base];
            made.m.density = info->density;
            made.m.roughness = info->roughness;
            made.chunk = std::clamp(info->piece, 0.1f, 1.0f);
            auto& slot = (*shared)[want];
            slot.first = want;
            slot.second = made;
            slot.second.name = slot.first.c_str();
            return slot.second;
        }
        khy::luaError(L, "%s: unknown material '%s' (glass, stone, wood, ice, iron, or any id materials.names() lists)", what, want.c_str());
        return presets->front();
    };
    auto budget = [this](lua_State* L, const char* what) {
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const Breakable& b : m_breakables) mine += b.source == src;
        if (mine >= maxBreakablesPerScript)
            khy::luaError(L, "%s: this script already has %d breakables (maxBreakablesPerScript)", what, int(maxBreakablesPerScript));
        return src;
    };

    // breakable.box{pos, size, material="stone", pattern, cells, chunk, arm=3} -> id
    vm.registerFunction("breakable", "box", [this, femfx, preset, budget](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = budget(L, "breakable.box");
        const Preset& p = preset(L, 1, "breakable.box");
        const glm::vec3 size = glm::clamp(ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f)), glm::vec3(0.02f), glm::vec3(20.0f));
        FracturePattern pattern = p.pattern;
        const std::string pat = ScriptVM::fieldString(L, 1, "pattern", "");
        if (!pat.empty()) {
            const std::pair<const char*, FracturePattern> names[] = {{"shards", FracturePattern::Shards}, {"voronoi", FracturePattern::Voronoi},
                                                                     {"splinters", FracturePattern::Splinters}, {"radial", FracturePattern::Radial},
                                                                     {"solid", FracturePattern::Solid}};
            bool found = false;
            for (const auto& [n, f] : names)
                if (pat == n) { pattern = f; found = true; }
            if (!found) return luaL_error(L, "breakable.box: unknown pattern '%s' (shards, voronoi, splinters, radial, solid)", pat.c_str());
        }
        // Default cells: about one per 12 cm, capped (cost grows with tets).
        const glm::vec3 autoCells = glm::clamp(glm::ceil(size / 0.12f), glm::vec3(1.0f), glm::vec3(16.0f));
        const glm::ivec3 cells = glm::clamp(glm::ivec3(ScriptVM::fieldVec3(L, 1, "cells", autoCells)), glm::ivec3(1), glm::ivec3(24));
        const PhysicsModule::ObjectHandle h = femfx->spawnPatternedBox(
            cells, size, ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0)), p.m, int(pattern),
            std::max(0.05f, ScriptVM::fieldNumber(L, 1, "chunk", p.chunk)), 0, ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f)),
            std::max(0.0f, ScriptVM::fieldNumber(L, 1, "arm", 3.0f)));
        if (h == PhysicsModule::kInvalidHandle) {
            lua_pushnil(L);
            lua_pushstring(L, "the FEMFX scene is full");
            return 2;
        }
        m_breakables.push_back({h, src});
        {
            Breakable& made = m_breakables.back();
            made.netKind = script_net::kSpawnBreakableBox;
            made.netDesc = script_net::encode(script_net::BreakableBoxSpawn{cells, size, ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0)),
                                                                            ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f)), p.m, int(pattern),
                                                                            std::max(0.05f, ScriptVM::fieldNumber(L, 1, "chunk", p.chunk)),
                                                                            std::max(0.0f, ScriptVM::fieldNumber(L, 1, "arm", 3.0f)), femfx->breakableSeed(h)});
            replicate(made);
        }
        lua_pushinteger(L, lua_Integer(h));
        return 1;
    });
    // breakable.ball{pos, radius, velocity, material="iron"} -> id (a thrown ball that can break things)
    vm.registerFunction("breakable", "ball", [this, femfx, preset, budget](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = budget(L, "breakable.ball");
        lua_getfield(L, 1, "material");
        const bool hasMaterial = !lua_isnil(L, -1);
        lua_pop(L, 1);
        Material m;
        if (hasMaterial) m = preset(L, 1, "breakable.ball").m;
        else { m.density = 7800.0f; m.stiffness = 2.0e8f; m.fractureStressThreshold = 1.0e12f; m.metallic = 1.0f; m.roughness = 0.35f; m.textureId = 2; }
        const float r = std::clamp(ScriptVM::fieldNumber(L, 1, "radius", 0.15f), 0.03f, 2.0f);
        const glm::vec3 pos = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0)), velocity = ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f));
        const PhysicsModule::ObjectHandle h = femfx->spawnFracturableTetMesh(PhysicsModule::buildSphere(3, r), pos, m, velocity);
        if (h == PhysicsModule::kInvalidHandle) {
            lua_pushnil(L);
            lua_pushstring(L, "the FEMFX scene is full");
            return 2;
        }
        m_breakables.push_back({h, src});
        m_breakables.back().netKind = script_net::kSpawnBall;
        m_breakables.back().netDesc = script_net::encode(script_net::BallSpawn{r, pos, velocity, m});
        replicate(m_breakables.back());
        lua_pushinteger(L, lua_Integer(h));
        return 1;
    });
    auto owned = [this](lua_State* L, int idx, const char* what) -> Breakable& {
        const auto id = uint32_t(checkId(L, idx, what));
        for (Breakable& b : m_breakables)
            if (b.handle == id) return b;
        khy::luaError(L, "%s: %d is not a breakable made by a script", what, int(id));
        return m_breakables.front();
    };
    vm.registerFunction("breakable", "remove", [this, femfx, owned](lua_State* L) {
        Breakable& gone = owned(L, 1, "breakable.remove");
        const uint32_t h = gone.handle;
        unreplicate(gone.netId);
        femfx->removeObject(h);
        m_breakables.erase(std::remove_if(m_breakables.begin(), m_breakables.end(), [&](const Breakable& b) { return b.handle == h; }), m_breakables.end());
        return 0;
    });
    vm.registerFunction("breakable", "broken", [femfx, owned](lua_State* L) {
        lua_pushboolean(L, femfx->pieceCount(owned(L, 1, "breakable.broken").handle) > 1);
        return 1;
    });
    vm.registerFunction("breakable", "pieces", [femfx, owned](lua_State* L) {
        lua_pushinteger(L, lua_Integer(femfx->pieceCount(owned(L, 1, "breakable.pieces").handle)));
        return 1;
    });
    vm.registerFunction("breakable", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_breakables.size()));
        return 1;
    });
    // G384: breakable.hit, breakable.crack and breakable.blast as on Jolt (ScriptBreakables.cpp), on FEMFX's wear:
    // each hit on a spot wears the piece there by 1/crack.hits, so the hit after `hits` breaks it out and throws it
    // at crack.burst; a blast wears every piece within its radius by impulse/400 (1 = loose) and throws what it
    // freed at `push`. The settings are the same CrackSettings, shared by every script.
    auto crackSettings = std::make_shared<RigidBreakables::CrackSettings>();
    struct Spot { uint32_t breakable; glm::vec3 at; int hits; };
    auto spots = std::make_shared<std::vector<Spot>>();
    auto ownsHandle = [this](uint32_t h) {
        return std::any_of(m_breakables.begin(), m_breakables.end(), [h](const Breakable& b) { return b.handle == h; });
    };
    vm.registerFunction("breakable", "hit", [femfx, crackSettings, spots, ownsHandle](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const glm::vec3 dir = ScriptVM::toVec3(L, 2);
        if (!(glm::dot(dir, dir) > 1e-8f) || !(glm::dot(dir, dir) < 1e12f)) return luaL_error(L, "breakable.hit: dir must be a direction (into what is hit)");
        const float impulse = std::clamp(float(luaL_optnumber(L, 3, 5e5)), 0.0f, 1e9f);
        const float reach = std::clamp(float(luaL_optnumber(L, 4, 0.5)), 0.0f, 10.0f);
        const glm::vec3 d = glm::normalize(dir);
        const IPhysicsWorld::Hit ray = femfx->physicsRaycast(at - d * reach, d, 2.0f * reach + 0.01f);
        const PhysicsModule::ObjectHandle part = ray.hit ? PhysicsModule::ObjectHandle(ray.body) : PhysicsModule::kInvalidHandle;
        const PhysicsModule::ObjectHandle owner = part != PhysicsModule::kInvalidHandle ? femfx->breakableOfPart(part) : PhysicsModule::kInvalidHandle;
        if (owner == PhysicsModule::kInvalidHandle || !ownsHandle(uint32_t(owner))) {
            lua_pushnil(L);
            return 1;
        }
        const RigidBreakables::CrackSettings& c = *crackSettings;
        Spot* spot = nullptr;
        for (Spot& sp : *spots)
            if (sp.breakable == uint32_t(owner) && glm::length(sp.at - ray.point) <= c.spot) spot = &sp;
        if (!spot) {
            spots->push_back({ uint32_t(owner), ray.point, 0 });
            spot = &spots->back();
        }
        const int hitsNeeded = std::max(1, int(std::lround(c.hits)));
        const bool wasThrough = spot->hits >= hitsNeeded;
        ++spot->hits;
        const size_t before = femfx->brokenBorderCount(owner);
        // The impulse scales the wear as on Jolt's cut (5e5 N s: one share a hit).
        const float share = std::clamp(impulse / 5e5f, 0.0f, 10.0f) / float(hitsNeeded + 1);
        femfx->wearPiece(part, ray.point, wasThrough ? 10.0f : share);
        size_t flew = 0;
        if (wasThrough && c.burst > 0.0f) flew = femfx->physicsBlast(ray.point + d * (c.width * 0.5f), std::max(c.width, 0.05f), c.burst);
        lua_createtable(L, 0, 8);
        lua_pushinteger(L, spot->hits);
        lua_setfield(L, -2, "hits");
        lua_pushnumber(L, std::min(1.0, double(spot->hits) / double(hitsNeeded)));
        lua_setfield(L, -2, "depth");
        lua_pushboolean(L, spot->hits >= hitsNeeded);
        lua_setfield(L, -2, "through");
        lua_pushinteger(L, 0);
        lua_setfield(L, -2, "cut");
        lua_pushinteger(L, lua_Integer(femfx->brokenBorderCount(owner) - before));
        lua_setfield(L, -2, "cracked");
        lua_pushinteger(L, lua_Integer(flew));
        lua_setfield(L, -2, "flew");
        lua_pushinteger(L, 0);
        lua_setfield(L, -2, "spalled");
        lua_pushinteger(L, lua_Integer(owner));
        lua_setfield(L, -2, "breakable");
        return 1;
    });
    vm.registerFunction("breakable", "crack", [crackSettings](lua_State* L) {
        const auto& fields = RigidBreakables::crackFields();
        if (lua_istable(L, 1)) {
            lua_pushnil(L);
            while (lua_next(L, 1)) {
                lua_pop(L, 1);
                const char* key = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "?";
                if (std::none_of(fields.begin(), fields.end(), [key](const RigidBreakables::CrackField& f) { return std::string_view(f.key) == key; }))
                    return luaL_error(L, "breakable.crack: no setting '%s' (spot, width, widen, hits, open, tilt, burst, spall, cut, maxThrough)", key);
            }
            for (const RigidBreakables::CrackField& f : fields) {
                lua_getfield(L, 1, f.key);
                if (!lua_isnil(L, -1)) {
                    const float v = float(luaL_checknumber(L, -1));
                    if (!(v >= f.min && v <= f.max)) return luaL_error(L, "breakable.crack: %s must be %f to %f", f.key, double(f.min), double(f.max));
                    (*crackSettings).*f.value = v;
                }
                lua_pop(L, 1);
            }
        } else if (!lua_isnoneornil(L, 1)) {
            return luaL_error(L, "breakable.crack: give a table of settings, or nothing to read them");
        }
        lua_createtable(L, 0, int(fields.size()));
        for (const RigidBreakables::CrackField& f : fields) {
            lua_createtable(L, 0, 5);
            lua_pushnumber(L, double((*crackSettings).*f.value));
            lua_setfield(L, -2, "value");
            lua_pushstring(L, f.label);
            lua_setfield(L, -2, "label");
            lua_pushstring(L, f.hint);
            lua_setfield(L, -2, "hint");
            lua_pushnumber(L, double(f.min));
            lua_setfield(L, -2, "min");
            lua_pushnumber(L, double(f.max));
            lua_setfield(L, -2, "max");
            lua_setfield(L, -2, f.key);
        }
        return 1;
    });
    vm.registerFunction("breakable", "blast", [femfx](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float radius = float(luaL_checknumber(L, 2));
        if (!(radius > 0.0f) || radius > 100.0f) return luaL_error(L, "breakable.blast: radius must be above 0 (metres)");
        const float impulse = std::clamp(float(luaL_optnumber(L, 3, 400.0)), 0.0f, 1e9f);
        const float push = std::clamp(float(luaL_optnumber(L, 4, 0.0)), 0.0f, 100.0f);
        // 5th (dir, or {dir, reach}) is accepted as on Jolt; FEMFX throws out of the blast's middle.
        const size_t broken = femfx->wearWithin(at, radius, impulse / 400.0f);
        if (push > 0.0f) femfx->physicsBlast(at, radius, push);
        lua_pushinteger(L, lua_Integer(broken));
        return 1;
    });
    // breakable.flying([minSpeed [, resting]]) -> the pieces of the script's breakables moving faster than minSpeed m/s
    // (default 4), or every piece with resting = true, each {pos, velocity, speed, mass, radius, breakable}: the same
    // list as on Jolt (ScriptBreakables.cpp), so bins, loads and debris checks work in a game on either physics.
    vm.registerFunction("breakable", "flying", [this, femfx](lua_State* L) {
        const float minSpeed = std::max(0.0f, float(luaL_optnumber(L, 1, 4.0)));
        const bool resting = lua_toboolean(L, 2) != 0;
        lua_createtable(L, 0, 0);
        lua_Integer n = 0;
        for (const Breakable& b : m_breakables) {
            for (const PhysicsModule::PieceState& p : femfx->pieceStates(b.handle)) {
                if (n >= 4096) break; // FEMFX breaks into baked parts: more entries than Jolt bodies
                if (!resting && (p.asleep || glm::dot(p.velocity, p.velocity) <= minSpeed * minSpeed)) continue;
                lua_createtable(L, 0, 6);
                ScriptVM::pushVec3(L, p.center);
                lua_setfield(L, -2, "pos");
                ScriptVM::pushVec3(L, p.velocity);
                lua_setfield(L, -2, "velocity");
                lua_pushnumber(L, static_cast<lua_Number>(glm::length(p.velocity)));
                lua_setfield(L, -2, "speed");
                lua_pushnumber(L, static_cast<lua_Number>(p.mass));
                lua_setfield(L, -2, "mass");
                lua_pushnumber(L, static_cast<lua_Number>(p.radius));
                lua_setfield(L, -2, "radius");
                lua_pushinteger(L, lua_Integer(b.handle));
                lua_setfield(L, -2, "breakable");
                lua_rawseti(L, -2, ++n);
            }
        }
        return 1;
    });
    // breakable.femfx() -> true: FEMFX breakables can be made here (box/ball with femfx = true).
    vm.registerFunction("breakable", "femfx", [](lua_State* L) {
        lua_pushboolean(L, 1);
        return 1;
    });
    if (both) bindBreakableDispatch(vm, gameFolder());
#endif
}

void ScriptModule::checkBreaks() {
#if KHY_ENABLE_FEMFX
    auto* femfx = m_app->getModule<PhysicsModule>();
    if (!femfx) return;
    for (size_t i = 0; i < m_breakables.size(); ++i) {
        Breakable& b = m_breakables[i];
        if (b.broken || femfx->pieceCount(b.handle) <= 1) continue;
        b.broken = true;
        const uint32_t h = b.handle; // the hook may remove it (and reshuffle the list)
        // Beside Jolt's breakables the id scripts know it by (bindBreakableDispatch): the handle in FEMFX's range.
        if (m_rigidBreakables) m_vm->callHook("Break", uint64_t(h) + uint64_t(kFemfxIdBase));
        else m_vm->callHook("Break", h);
    }
#endif
}

// -------------------------------------------------------------------- ui.*
void ScriptModule::bindUi() {
    auto* ui = m_app->getModule<UiModule>();
    if (!ui) return;
    ScriptVM& vm = *m_vm;
    ui->setPathResolver([this](const std::string& path) { return uiFile(path); }); // packs' style sheets and images (ENG-G14)

    // `url`: where relative paths inside the document (images, style
    // sheets) are looked up.
    auto open = [this, ui](lua_State* L, const std::string& rml, const std::string& url, const std::string& what) {
        if (!ui->running()) return luaL_error(L, "%s: the UI isn't running", what.c_str());
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const Document& d : m_documents) mine += d.source == src;
        if (mine >= maxDocumentsPerScript) return luaL_error(L, "%s: this script already has %d documents (maxDocumentsPerScript)", what.c_str(), int(maxDocumentsPerScript));
        ui::Document doc = ui->loadText(rml, url);
        if (!doc) return luaL_error(L, "%s: the UI couldn't load the document (see the log for why)", what.c_str());
        const int id = m_nextId++;
        doc.root().setAttribute("data-khy-script-doc", std::to_string(id));
        doc.root().setAttribute("data-khy-script", src); // the editor's UI tab: which script opened it
        for (const char* event : { "click", "dragdrop" }) doc.root().listen(event, [this](const ui::ElementEvent& e) { heardClick(e); });
        doc.show(true);
        m_documents.push_back({id, doc, src});
        lua_pushinteger(L, id);
        return 1;
    };
    // ui.open(rml) -> document id: RML text (a full <rml> document).
    vm.registerFunction("ui", "open", [this, open](lua_State* L) {
        return open(L, luaL_checkstring(L, 1), (std::filesystem::path(m_dir) / "script.rml").generic_string(), "ui.open");
    });
    // ui.load("hud.rml") -> document id: a file next to the scripts.
    vm.registerFunction("ui", "load", [this, open](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!safeRelativePath(name)) return luaL_error(L, "ui.load: '%s' must be a relative path inside the scripts folder", name.c_str());
        const std::filesystem::path own = std::filesystem::path(m_dir) / name;
        const std::filesystem::path file = uiFile(own.string()); // a pack's document first
        isolation::ifstream in(file, std::ios::binary);
        if (!in) {
            lua_pushnil(L);
            lua_pushfstring(L, "can't open '%s' in %s", name.c_str(), m_dir.c_str());
            return 2;
        }
        std::stringstream ss;
        ss << in.rdbuf();
        checkPageBindings(file.generic_string(), ss.str()); // a binding to something the game does not publish: a Problems row with its line
        return open(L, ss.str(), file.generic_string(), "ui.load");
    });
    auto element = [this](lua_State* L, const char* what) -> ui::Element {
        const int id = checkId(L, 1, what);
        Document* d = document(id);
        if (!d || d->source != m_vm->currentSource()) khy::luaError(L, "%s: %d is not a document this script opened", what, id);
        const char* elementId = luaL_checkstring(L, 2);
        ui::Element e = d->doc.find(elementId);
        if (!e) khy::luaError(L, "%s: %s has no element with id '%s'", what, std::filesystem::path(d->doc.source()).filename().string().c_str(), elementId);
        return e;
    };
    // ui.profile() -> "phone" | "desktop" | "console": what kind of screen
    // the game's menus are for (khy/UiProfile.h). Every document's body
    // also carries the class khy-phone/khy-desktop/khy-console and
    // khy-portrait/khy-landscape, so RCSS can lay a menu out per screen.
    vm.registerFunction("ui", "profile", [this](lua_State* L) {
        lua_pushstring(L, uiProfileName(m_app->uiProfile()));
        return 1;
    });
    // ui.crosshair(on) -> was it on: the engine's aim mark in the middle of the screen
    // (UiModule::setCrosshair). Its look (cross or dot, pixels wide, line thickness) is the
    // player's, in Settings > Controls > CROSSHAIR. ui.crosshair() alone tells whether it shows.
    vm.registerFunction("ui", "crosshair", [this](lua_State* L) {
        auto* uiHere = m_app->getModule<UiModule>();
        const bool was = uiHere && uiHere->crosshairShown();
        if (uiHere && !lua_isnone(L, 1)) uiHere->setCrosshair(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, was);
        return 1;
    });
    // ui.splitLine([px]) -> was: split screen's line between the views, px wide (0: none, at most 16; 2 by default,
    // UiModule::setSplitLine). Each view shows the crosshair in its own middle. ui.splitLine() alone tells the width.
    vm.registerFunction("ui", "splitLine", [this](lua_State* L) {
        auto* uiHere = m_app->getModule<UiModule>();
        const double was = uiHere ? static_cast<double>(uiHere->splitLine()) : 0.0;
        if (uiHere && lua_isnumber(L, 1)) uiHere->setSplitLine(static_cast<float>(lua_tonumber(L, 1)));
        lua_pushnumber(L, was);
        return 1;
    });
    // ui.topEdge([dp]) -> was: a HUD up to the screen's top edge: the UI's top dp under the screen's top instead of the
    // safe area's (the status bar's inset and the phone margin); nil or no number: back to the safe area. Returns the
    // setting before (nil when off). Sides, bottom and the touch controls keep the safe area.
    vm.registerFunction("ui", "topEdge", [this](lua_State* L) {
        auto* uiHere = m_app->getModule<UiModule>();
        const float was = uiHere ? uiHere->topEdge() : -1.0f;
        if (uiHere && !lua_isnone(L, 1)) {
            const double dp = lua_isnumber(L, 1) ? lua_tonumber(L, 1) : -1.0;
            if (dp > 200.0) return luaL_error(L, "ui.topEdge: %d dp is not near the top (0 to 200)", static_cast<int>(dp));
            uiHere->setTopEdge(dp >= 0.0 ? static_cast<float>(dp) : -1.0f);
        }
        if (was >= 0.0f) lua_pushnumber(L, double(was));
        else lua_pushnil(L);
        return 1;
    });
    // ui.hudEditable([on]) -> was: whether players may move, size and hide the parts of the HUD marked data-hud (the
    // shell's Settings > Display > Edit HUD layout; game.json "hud": {"editable": true} sets it at start).
    vm.registerFunction("ui", "hudEditable", [this](lua_State* L) {
        auto* uiHere = m_app->getModule<UiModule>();
        const bool was = uiHere && uiHere->hudEditable();
        if (uiHere && !lua_isnone(L, 1)) uiHere->setHudEditable(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, was);
        return 1;
    });
    // ui.editHud([on = true]): opens (or closes, saving) the HUD layout editor over the game, as the shell's button does.
    vm.registerFunction("ui", "editHud", [this](lua_State* L) {
        if (auto* uiHere = m_app->getModule<UiModule>()) uiHere->editHud(lua_isnone(L, 1) || lua_toboolean(L, 1) != 0);
        return 0;
    });
    // ui.hudParts() -> list of {id = "score", label = "Score"}: the parts of the HUD the open pages mark data-hud.
    vm.registerFunction("ui", "hudParts", [this](lua_State* L) {
        lua_newtable(L);
        auto* uiHere = m_app->getModule<UiModule>();
        if (!uiHere) return 1;
        int i = 0;
        for (const auto& [id, label] : uiHere->hudElements()) {
            lua_newtable(L);
            lua_pushstring(L, id.c_str());
            lua_setfield(L, -2, "id");
            lua_pushstring(L, label.c_str());
            lua_setfield(L, -2, "label");
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });
    // ui.font("fonts/Caveat.ttf") -> ok, why: a font face of the game's own (a .ttf/.otf in the game
    // folder or a pack), for any document's RCSS `font-family` by its family name from then on.
    vm.registerFunction("ui", "font", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!safeRelativePath(name)) return luaL_error(L, "ui.font: '%s' must be a relative path inside the game folder", name.c_str());
        auto* uiHere = m_app->getModule<UiModule>();
        std::string file = resolveTexture(name); // the game folder, then the packs
        // then the engine's own fonts (assets/fonts: the tabler line icons a game's UI may use, Kees 2026-12-09)
        if (file.empty() && name.rfind("assets/fonts/", 0) == 0) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(name, ec)) file = name;
        }
        if (!uiHere || file.empty() || !uiHere->loadFont(file)) {
            lua_pushboolean(L, 0);
            if (file.empty()) lua_pushfstring(L, "'%s' not found in the game folder", name.c_str());
            else lua_pushfstring(L, "'%s' is not a font RmlUi can load", name.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // ui.text(doc, id, text): plain text, shown as typed (no markup).
    vm.registerFunction("ui", "text", [element](lua_State* L) {
        element(L, "ui.text").setText(luaL_tolstring(L, 3, nullptr));
        return 0;
    });
    // ui.value(doc, id [, value]) -> value: what a form field (<input type="text">, a <select>, a range) holds; a value given
    // puts it in first. A name the player typed is read with it; show it with ui.text, never ui.rml.
    vm.registerFunction("ui", "value", [element](lua_State* L) {
        const ui::Element e = element(L, "ui.value");
        if (!lua_isnoneornil(L, 3)) e.setValue(luaL_tolstring(L, 3, nullptr));
        const std::string v = e.value();
        lua_pushlstring(L, v.data(), v.size());
        return 1;
    });
    // ui.focus(doc, id): gives the element the keyboard and pad focus; a text field then types what the player types (and
    // a player on a pad gets the on-screen keyboard, VirtualInputModule).
    vm.registerFunction("ui", "focus", [element](lua_State* L) {
        element(L, "ui.focus").focus();
        return 0;
    });
    // ui.rml(doc, id, rml): markup.
    vm.registerFunction("ui", "rml", [element](lua_State* L) {
        element(L, "ui.rml").setMarkup(luaL_checkstring(L, 3));
        return 0;
    });
    // ui.class(doc, id, name, on)
    vm.registerFunction("ui", "class", [element](lua_State* L) {
        element(L, "ui.class").setClass(luaL_checkstring(L, 3), lua_toboolean(L, 4));
        return 0;
    });
    // ui.property(doc, id, name, value): an RCSS property ("width", "40%").
    vm.registerFunction("ui", "property", [element](lua_State* L) {
        const char* prop = luaL_checkstring(L, 3);
        const char* value = luaL_checkstring(L, 4);
        if (!element(L, "ui.property").setProperty(prop, value)) return luaL_error(L, "ui.property: '%s: %s' isn't a valid property", prop, value);
        return 0;
    });
    // ui.ring(doc, id, value [, {mark = {from, to} | false, fill, track, markColour, markFill, thickness}]): fills a <ring>
    // (khy/ui/Ring.h, docs/manual/howto/make-a-charge-ring.md) to value 0..1; the options change its look, left out they stay.
    vm.registerFunction("ui", "ring", [element](lua_State* L) {
        const ui::Element e = element(L, "ui.ring");
        const double value = luaL_checknumber(L, 3);
        if (!std::isfinite(value)) return luaL_error(L, "ui.ring: value must be a number from 0 to 1");
        char text[64];
        std::snprintf(text, sizeof text, "%.4f", std::clamp(value, 0.0, 1.0));
        e.setAttribute("value", text);
        if (!lua_istable(L, 4)) return 0;
        lua_getfield(L, 4, "mark");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            const double from = luaL_checknumber(L, -2), to = luaL_checknumber(L, -1);
            lua_pop(L, 2);
            std::snprintf(text, sizeof text, "%.4f %.4f", from, to);
            e.setAttribute("mark", text);
        } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            e.setAttribute("mark", "");
        }
        lua_pop(L, 1);
        const std::pair<const char*, const char*> colours[] = { { "fill", "fill" }, { "track", "track" }, { "markColour", "mark-color" }, { "markFill", "mark-fill" } };
        for (const auto& [field, attribute] : colours) {
            lua_getfield(L, 4, field);
            if (lua_isstring(L, -1)) {
                glm::vec4 check;
                if (!ui::parseRingColour(lua_tostring(L, -1), check)) return luaL_error(L, "ui.ring: %s must be a colour like \"#ffc840\" or \"#ffc84080\"", field);
                e.setAttribute(attribute, lua_tostring(L, -1));
            }
            lua_pop(L, 1);
        }
        lua_getfield(L, 4, "thickness");
        if (lua_isnumber(L, -1)) {
            std::snprintf(text, sizeof text, "%.2f", std::max(0.0, lua_tonumber(L, -1)));
            e.setAttribute("thickness", text);
        }
        lua_pop(L, 1);
        return 0;
    });
    auto ownedDoc = [this](lua_State* L, const char* what) -> Document& {
        const int id = checkId(L, 1, what);
        Document* d = document(id);
        if (!d || d->source != m_vm->currentSource()) khy::luaError(L, "%s: %d is not a document this script opened", what, id);
        return *d;
    };
    // ui.scale(doc [, factor [, {player = true}]]) -> factor: the size of a whole page, px and dp alike, as a browser's
    // zoom does: the page is laid out on a screen 1/factor as big and drawn factor as big, so what is anchored to a corner
    // stays in its corner. player = true multiplies by the player's Menu and HUD size (graphics.uiScale), for a page
    // written in px; sizes in dp follow that setting by themselves. For full-screen pages such as a HUD.
    vm.registerFunction("ui", "scale", [this, ownedDoc](lua_State* L) {
        Document& d = ownedDoc(L, "ui.scale");
        if (!lua_isnoneornil(L, 2)) {
            const lua_Number f = luaL_checknumber(L, 2);
            if (!(f >= 0.25 && f <= 4.0)) return luaL_error(L, "ui.scale: the factor is a number from 0.25 to 4");
            d.scale = static_cast<float>(f);
            d.playerScale = false;
            if (lua_istable(L, 3)) {
                lua_getfield(L, 3, "player");
                d.playerScale = lua_toboolean(L, -1) != 0;
                lua_pop(L, 1);
            }
            applyDocumentScale(d);
        }
        lua_pushnumber(L, static_cast<lua_Number>(d.scale));
        return 1;
    });
    // ui.menuOpen() -> true while the game's own menu (title, pause, settings) is open:
    // a script's cards and HUD can step aside.
    vm.registerFunction("ui", "menuOpen", [this](lua_State* L) {
        const auto* shell = m_app->getModule<GameShellModule>();
        lua_pushboolean(L, shell && shell->menuOpen());
        return 1;
    });
    // ui.valid(doc) -> true while doc is a document the running script opened (a reload of the script closes its documents,
    // and an id kept somewhere that outlives the reload then names nothing).
    vm.registerFunction("ui", "valid", [this](lua_State* L) {
        const Document* d = lua_isinteger(L, 1) ? document(static_cast<int>(lua_tointeger(L, 1))) : nullptr;
        lua_pushboolean(L, d && d->source == m_vm->currentSource());
        return 1;
    });
    vm.registerFunction("ui", "show", [ownedDoc](lua_State* L) {
        Document& d = ownedDoc(L, "ui.show");
        if (lua_isnoneornil(L, 2) || lua_toboolean(L, 2)) d.doc.show(true);
        else d.doc.hide();
        return 0;
    });
    // ui.fpsBox() -> bottom: where the frame-rate readout (top left, Settings > Graphics) ends, as a share of the screen's
    // height, 0 while it is off: a game's HUD in that corner starts under it (as the engine's demo panel does).
    vm.registerFunction("ui", "fpsBox", [this](lua_State* L) {
        lua_pushnumber(L, m_app ? double(m_app->debugUi().fpsBoxBottom()) : double(0.0f));
        return 1;
    });
    // ui.fpsCorner([corner [, dp]]) -> was: the phone's small frame-rate readout in a screen corner ("tl", "tr", "bl",
    // "br"), dp in from both its edges (default 10); nil: back to the strip beside the camera cutout. Returns the corner
    // before, nil when none. (CB's phone HUD, Kees 2026-12-15 10:53: "the FPS top left with a DP10 margin".)
    vm.registerFunction("ui", "fpsCorner", [this](lua_State* L) {
        DebugUi& d = m_app->debugUi();
        const std::string was = d.fpsSmallCorner();
        if (!lua_isnone(L, 1)) {
            const std::string corner = lua_isstring(L, 1) ? lua_tostring(L, 1) : "";
            if (!corner.empty() && corner != "tl" && corner != "tr" && corner != "bl" && corner != "br")
                return luaL_error(L, "ui.fpsCorner: '%s' is not a corner (tl, tr, bl or br)", corner.c_str());
            const double dp = luaL_optnumber(L, 2, 10.0);
            if (dp < 0.0 || dp > 100.0) return luaL_error(L, "ui.fpsCorner: %d dp is not 0 to 100", static_cast<int>(dp));
            const auto* uiHere = m_app->getModule<UiModule>();
            const glm::uvec2 frame = m_app->frameSize();
            const float shortSide = static_cast<float>(std::max(1u, std::min(frame.x, frame.y)));
            d.setFpsSmallCorner(corner, static_cast<float>(dp) * (uiHere ? uiHere->dpRatio() : 1.0f) / shortSide);
        }
        if (was.empty()) lua_pushnil(L);
        else lua_pushstring(L, was.c_str());
        return 1;
    });
    // ui.front(doc): lays the document over this game's other documents (a card tapped comes forward; Unity's
    // Transform.SetAsLastSibling, Godot's move_to_front). The engine's own pages (menus, the on-screen keyboard) raise
    // themselves over it again when they open.
    vm.registerFunction("ui", "front", [ownedDoc](lua_State* L) {
        ownedDoc(L, "ui.front").doc.toFront();
        return 0;
    });
    vm.registerFunction("ui", "close", [this, ownedDoc](lua_State* L) {
        const int id = ownedDoc(L, "ui.close").id;
        for (auto it = m_clickHandlers.begin(); it != m_clickHandlers.end();) {
            if (it->document == id) {
                m_vm->unref(it->ref);
                it = m_clickHandlers.erase(it);
            } else {
                ++it;
            }
        }
        document(id)->doc.close(); // its listeners go with it
        m_documents.erase(std::remove_if(m_documents.begin(), m_documents.end(), [&](const Document& x) { return x.id == id; }), m_documents.end());
        return 0;
    });
    // ui.onClick(doc, id, fn): fn() runs when the element (or anything in it) is clicked.
    vm.registerFunction("ui", "onClick", [this, element](lua_State* L) {
        // Tappable on a phone too: the touch controls leave an element with this mark to the UI (UiModule's hit test),
        // as they do a <button>; without it a finger on a clickable <div> was the camera's (KD's paper notes, phone n105).
        element(L, "ui.onClick").setAttribute("data-khy-tap", "1");
        luaL_checktype(L, 3, LUA_TFUNCTION);
        const int doc = int(lua_tointeger(L, 1));
        const std::string id = lua_tostring(L, 2);
        for (ClickHandler& h : m_clickHandlers)
            if (h.document == doc && h.element == id) {
                m_vm->unref(h.ref);
                h.ref = m_vm->ref(L, 3);
                return 0;
            }
        m_clickHandlers.push_back({doc, id, m_vm->ref(L, 3), m_vm->currentSource()});
        return 0;
    });
    // ui.draggable(doc, id [, on]): the element can be picked up and dropped (ENG-F43; RCSS `drag: drag-drop`).
    vm.registerFunction("ui", "draggable", [element](lua_State* L) {
        ui::Element e = element(L, "ui.draggable");
        // clone: a copy follows the pointer and the element stays put until the drop says otherwise.
        e.setProperty("drag", lua_isnoneornil(L, 3) || lua_toboolean(L, 3) ? "clone" : "none");
        return 0;
    });
    // ui.onDrop(doc, id, fn(draggedId, targetId)): something draggable was dropped on the element (or inside it).
    vm.registerFunction("ui", "onDrop", [this, element](lua_State* L) {
        element(L, "ui.onDrop");
        luaL_checktype(L, 3, LUA_TFUNCTION);
        const int doc = int(lua_tointeger(L, 1));
        const std::string key = std::string("drop:") + lua_tostring(L, 2);
        for (ClickHandler& h : m_clickHandlers)
            if (h.document == doc && h.element == key) {
                m_vm->unref(h.ref);
                h.ref = m_vm->ref(L, 3);
                return 0;
            }
        m_clickHandlers.push_back({doc, key, m_vm->ref(L, 3), m_vm->currentSource()});
        return 0;
    });
    // ui.animate(doc, id, property, value, seconds [, easing [, repeat]]) (ENG-F45): the property glides
    // to the value; easing "linear", "<curve>-in", "<curve>-out" (default "cubic-out") or "<curve>-in-out" with
    // curve quadratic, cubic, quartic, quintic, sine, circular, exponential, back, elastic or bounce.
    vm.registerFunction("ui", "animate", [element](lua_State* L) {
        ui::Element e = element(L, "ui.animate");
        const std::string prop = luaL_checkstring(L, 3), value = luaL_checkstring(L, 4);
        const float seconds = std::max(0.0f, float(luaL_checknumber(L, 5)));
        const std::string easing = luaL_optstring(L, 6, "cubic-out");
        const int repeat = int(luaL_optinteger(L, 7, 1));
        ui::Curve curve = ui::Curve::Cubic;
        ui::Ease ease = ui::Ease::Out;
        if (!uiTween(easing, curve, ease)) return luaL_error(L, "ui.animate: unknown easing '%s' (cubic-out, back-out, elastic-in-out, bounce-out, linear...)", easing.c_str());
        if (!ui::isProperty(prop, value)) return luaL_error(L, "ui.animate: '%s: %s' isn't a valid property", prop.c_str(), value.c_str());
        if (!e.animate(prop, value, seconds, curve, ease, repeat == 0 ? -1 : repeat, repeat < 0))
            return luaL_error(L, "ui.animate: '%s' can't be animated", prop.c_str());
        return 0;
    });
}

void ScriptModule::dispatchClicks() {
    if (!m_pendingDrops.empty()) {
        auto drops = std::move(m_pendingDrops);
        m_pendingDrops.clear();
        for (const PendingDrop& d : drops)
            for (const ClickHandler& h : m_clickHandlers)
                if (h.document == d.document && h.element == "drop:" + d.target) {
                    const std::string dragged = d.dragged, target = d.target;
                    m_vm->callRef(h.ref, h.source, [&](lua_State* L) {
                        lua_pushstring(L, dragged.c_str());
                        lua_pushstring(L, target.c_str());
                        return 2;
                    });
                    break;
                }
    }
    if (m_pendingClicks.empty()) return;
    auto clicks = std::move(m_pendingClicks);
    m_pendingClicks.clear();
    for (const auto& [doc, element] : clicks) {
        int ref = 0;
        std::string source;
        for (const ClickHandler& h : m_clickHandlers)
            if (h.document == doc && h.element == element) { ref = h.ref; source = h.source; }
        if (ref) m_vm->callRef(ref, source);
    }
}

// ----------------------------------------------------------------- scene.*
void ScriptModule::bindScenes() {
#if KHY_ENABLE_JOLT
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;
    // scene.list() -> { "forest_trail", "town_block", ... }: the game's own
    // assets/scenes/ folder and the shared one (sceneFolders()).
    vm.registerFunction("scene", "list", [this](lua_State* L) {
        lua_newtable(L);
        std::vector<std::string> names;
        for (const std::string& dir : sceneFolders()) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                // forest.scene.json, .yml or .yaml: listed once whichever exist
                if (std::string n = datafile::nameOf(e.path().filename(), ".scene"); !n.empty()) names.push_back(std::move(n));
            }
        }
        for (const std::string& key : m_mods.packFiles.list("scenes")) // and the packs' (ENG-G14)
            if (std::string n = datafile::nameOf(std::filesystem::path(key).filename(), ".scene"); !n.empty()) names.push_back(std::move(n));
        std::sort(names.begin(), names.end());
        names.erase(std::unique(names.begin(), names.end()), names.end());
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // scene.load(name, origin) -> scene id (+ how many assets were missing), or nil + reason
    vm.registerFunction("scene", "load", [this, models](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!safeRelativePath(name) || name.find('/') != std::string::npos)
            return luaL_error(L, "scene.load: '%s' must be a scene name from scene.list()", name.c_str());
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const Scene& s : m_scenes) mine += s.source == src;
        if (mine >= maxScenesPerScript) return luaL_error(L, "scene.load: this script already has %d scenes loaded (maxScenesPerScript)", int(maxScenesPerScript));
        const std::filesystem::path file = sceneFile(name);
        SceneFile sf;
        try {
            sf = SceneFile::load(file.string());
        } catch (const std::exception& e) {
            lua_pushnil(L);
            lua_pushstring(L, e.what());
            return 2;
        }
        auto* rbm = m_app->getModule<RigidBodyModule>();
        const glm::vec3 origin = ScriptVM::toVec3(L, 2);
        Scene s{m_nextId++, loadScene(sf, catalog(), *models, rbm ? &rbm->world() : nullptr, origin), src, origin + sf.spawn, sf.spawnYaw};
        const size_t missing = s.loaded.missing.size();
        m_scenes.push_back(std::move(s));
        if (missing) log(src, "scene '" + name + "': " + std::to_string(missing) + " asset(s) not installed, left out");
        lua_pushinteger(L, m_scenes.back().id);
        lua_pushinteger(L, lua_Integer(missing));
        return 2;
    });
    // scene.loadAsync(name, origin, fn(id, missingOrReason)) -> ticket: scene.load in the background (ENG-F64). The
    // scene file and its models are read and parsed on a worker thread while the game runs; once they are, the scene
    // goes into the world (between frames) and fn gets the scene id and how many assets were missing, or nil and why.
    // scene.cancel(ticket) drops a load not handed over yet (fn is not called).
    vm.registerFunction("scene", "loadAsync", [this, models](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!safeRelativePath(name) || name.find('/') != std::string::npos)
            return luaL_error(L, "scene.loadAsync: '%s' must be a scene name from scene.list()", name.c_str());
        const glm::vec3 origin = ScriptVM::toVec3(L, 2);
        if (!lua_isnoneornil(L, 3)) luaL_checktype(L, 3, LUA_TFUNCTION);
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const SceneLoad& l : m_sceneLoads) mine += l.source == src;
        if (mine >= maxSceneLoadsPerScript)
            return luaL_error(L, "scene.loadAsync: this script already has %d loads in flight (maxSceneLoadsPerScript)", int(maxSceneLoadsPerScript));
        size_t loaded = 0;
        for (const Scene& s : m_scenes) loaded += s.source == src;
        if (loaded + mine >= maxScenesPerScript) { // refused now, not after the worker has read it all
            lua_pushnil(L);
            lua_pushfstring(L, "this script already has %d scenes loaded or loading (maxScenesPerScript)", int(maxScenesPerScript));
            return 2;
        }
        const std::filesystem::path file = sceneFile(name);
        if (file.empty()) {
            lua_pushnil(L);
            lua_pushfstring(L, "no scene '%s' in the scenes folder", name.c_str());
            return 2;
        }
        if (!m_loadJobs) m_loadJobs = std::make_unique<BackgroundJobs>(std::max(1, sceneLoadThreads));
        SceneLoad load;
        load.ticket = m_nextSceneLoad++;
        load.name = name;
        load.source = src;
        load.origin = origin;
        load.callback = lua_isfunction(L, 3) ? m_vm->ref(L, 3) : 0;
        load.askedAt = m_sceneFrame;
        const std::vector<std::string> keys = models->modelKeys();
        const AssetCatalog* cat = &catalog();
        auto* rbmShapes = m_app->getModule<RigidBodyModule>();
        RigidWorld* builder = rbmShapes ? &rbmShapes->world() : nullptr; // its collision shapes are built on the worker too (ENG-F64)
        load.job = m_loadJobs->submit([file, cat, builder, have = std::set<std::string>(keys.begin(), keys.end())] { return prepareScene(file, *cat, have, 1, builder); });
        m_sceneLoads.push_back(std::move(load));
        lua_pushinteger(L, m_sceneLoads.back().ticket);
        return 1;
    });
    vm.registerFunction("scene", "cancel", [this](lua_State* L) {
        const int ticket = static_cast<int>(luaL_checkinteger(L, 1));
        for (auto it = m_sceneLoads.begin(); it != m_sceneLoads.end(); ++it)
            if (it->ticket == ticket && it->source == m_vm->currentSource()) {
                it->job->cancel();
                if (it->callback) m_vm->unref(it->callback);
                m_sceneLoads.erase(it);
                lua_pushboolean(L, 1);
                return 1;
            }
        lua_pushboolean(L, 0);
        return 1;
    });
    // scene.loading() -> how many scene.loadAsync loads of this script are not handed over yet
    vm.registerFunction("scene", "loading", [this](lua_State* L) {
        lua_Integer n = 0;
        for (const SceneLoad& l : m_sceneLoads) n += l.source == m_vm->currentSource();
        lua_pushinteger(L, n);
        return 1;
    });
    auto owned = [this](lua_State* L, const char* what) -> Scene& {
        const int id = checkId(L, 1, what);
        for (Scene& s : m_scenes)
            if (s.id == id && s.source == m_vm->currentSource()) return s;
        khy::luaError(L, "%s: %d is not a scene this script loaded", what, id);
        return m_scenes.front();
    };
    vm.registerFunction("scene", "unload", [this, models, owned](lua_State* L) {
        Scene& s = owned(L, "scene.unload");
        auto* rbm = m_app->getModule<RigidBodyModule>();
        unloadScene(s.loaded, *models, rbm ? &rbm->world() : nullptr);
        const int id = s.id;
        m_scenes.erase(std::remove_if(m_scenes.begin(), m_scenes.end(), [&](const Scene& x) { return x.id == id; }), m_scenes.end());
        return 0;
    });
    // scene.switch(name) -> true, or nil + why: the editor's scenes (scenes/<name>.scene.json, File > Save Scene). Between
    // this frame and the next the open scene's things go and that scene's come; the player moves to its spawn point and
    // hook "SceneChanged" (name, spawn, yaw) runs. What scripts placed stays: the scripts are the game's, not the scene's.
    vm.registerFunction("scene", "switch", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        std::error_code ec;
        if (!validSceneName(name) || !std::filesystem::exists(sceneFileOf(name), ec)) {
            lua_pushnil(L);
            lua_pushfstring(L, "no scene '%s' in the game's scenes folder (File > Save Scene As makes one)", name.c_str());
            return 2;
        }
        m_pendingScene = name;
        lua_pushboolean(L, 1);
        return 1;
    });
    // scene.current() -> the open scene's name, or nil when the game has no scenes of the editor's
    vm.registerFunction("scene", "current", [this](lua_State* L) {
        if (m_placed.scene.empty()) lua_pushnil(L);
        else lua_pushstring(L, m_placed.scene.c_str());
        return 1;
    });
    // scene.spawnPoint(id) -> position, yaw (degrees)
    vm.registerFunction("scene", "spawnPoint", [owned](lua_State* L) {
        const Scene& sc = owned(L, "scene.spawnPoint");
        ScriptVM::pushVec3(L, sc.spawn);
        lua_pushnumber(L, static_cast<lua_Number>(sc.spawnYaw));
        return 2;
    });
#endif
}

// ------------------------------------------------------------------- net.*
void ScriptModule::bindNet() {
#if KHY_ENABLE_NET
    auto* net = m_app->getModule<NetModule>();
    if (!net) return;
    ScriptVM& vm = *m_vm;
    // net.call / net.handle (khy/ScriptCalls.h): a host or an offline game
    // answers its own calls and its clients'; a client asks the host.
    m_calls = std::make_unique<ScriptCalls>(vm, ScriptCalls::Link{
        [net] { return net->role() != NetModule::Role::Client; },
        [net](const std::vector<uint8_t>& bytes) {
            if (!net->connected()) return false;
            net->sendEvent(script_net::kScriptCall, bytes);
            return true;
        },
        [net](int player, const std::vector<uint8_t>& bytes) { net->sendEventTo(uint8_t(player), script_net::kScriptReply, bytes); },
        [net] { return int(net->localPlayerId()); },
        [this](const std::function<bool()>& run) { return runCallAtomically(run); },
    });
    m_calls->maxPayloadBytes = khy::net::kMaxEventBytes;
    m_calls->warn = [this](const std::string& line) { log::get(name())->warn("{}", line); };
    m_calls->bind();
    // net.table / net.watch (khy/ScriptTables.h): the tables live where
    // the sv_ scripts run; everyone watches.
    khy::net::TableLimits limits;
    limits.maxEventBytes = khy::net::kMaxEventBytes;
    m_tables = std::make_unique<ScriptTables>(vm, ScriptTables::Link{
        [net] { return net->role() != NetModule::Role::Client; },
        [net] { return net->role() == NetModule::Role::Client && net->connected(); },
        [net](uint16_t kind, const std::vector<uint8_t>& bytes) { net->sendEvent(kind, bytes); },
        [net](int player, const std::vector<uint8_t>& bytes) { net->sendEventTo(uint8_t(player), khy::net::kTableRows, bytes); },
    }, limits);
    m_tables->warn = m_calls->warn;
    m_tables->bind();
    net->addPlayerListener([this](uint8_t id, bool joined) {
        if (!joined) m_tables->playerLeft(id);
    });
    net->addEventListener([this, net](const net::GameEventMsg& e) {
        if (e.kind == khy::net::kTableSubscribe || e.kind == khy::net::kTableUnsubscribe || e.kind == khy::net::kTableRows) {
            m_tables->received(e.kind, e.fromPlayer, e.payload);
            return;
        }
        if (e.kind == script_net::kScriptCall) {
            if (net->role() == NetModule::Role::Host) m_calls->callReceived(e.fromPlayer, e.payload);
            return;
        }
        if (e.kind == script_net::kScriptReply) {
            if (net->role() == NetModule::Role::Client) m_calls->replyReceived(e.payload);
            return;
        }
        if (e.kind != NetModule::kScriptEventKind) return;
        // name \0 value-bytes (ScriptVM::encodeValue); anything else is dropped.
        const auto zero = std::find(e.payload.begin(), e.payload.end(), uint8_t(0));
        if (zero == e.payload.end() || zero == e.payload.begin() || zero - e.payload.begin() > 64) {
            log::get(name())->warn("dropped a script net message from player {}: no name", e.fromPlayer);
            return;
        }
        if (m_netInbox.size() >= 256) {
            log::get(name())->warn("dropped a script net message from player {}: 256 already waiting", e.fromPlayer);
            return;
        }
        m_netInbox.push_back({std::string(e.payload.begin(), zero), std::string(zero + 1, e.payload.end()), int(e.fromPlayer)});
    });
    // net.time() -> seconds on the session's shared clock (NetModule::sharedTime): the same for every player at the
    // same moment, so waves and anything else computed from it alone look the same everywhere
    vm.registerFunction("net", "time", [net](lua_State* L) {
        lua_pushnumber(L, net->sharedTime());
        return 1;
    });
    // net.drawTime() -> seconds on the shared clock that other players are drawn at (NetModule::remoteDrawTime: net.time()
    // less the interpolation delay). A hit on another player's body is claimed at this time (G811: combat.skinJudge).
    vm.registerFunction("net", "drawTime", [net](lua_State* L) {
        lua_pushnumber(L, net->remoteDrawTime());
        return 1;
    });
    vm.registerFunction("net", "role", [net](lua_State* L) {
        lua_pushstring(L, net->role() == NetModule::Role::Host ? "host" : net->role() == NetModule::Role::Client ? "client" : "offline");
        return 1;
    });
    vm.registerFunction("net", "isServer", [net](lua_State* L) { lua_pushboolean(L, net->authority()); return 1; });
    vm.registerFunction("net", "connected", [net](lua_State* L) { lua_pushboolean(L, net->connected()); return 1; });
    vm.registerFunction("net", "playerId", [net](lua_State* L) { lua_pushinteger(L, net->localPlayerId()); return 1; });
    // net.setState{pos, velocity, yaw, state, flags, speed, progress, aux, teleported}: this machine's player as the
    // others see it (NetModule::setLocalPlayer): sent every network tick, slid between on their side. Fields left out
    // keep their value. Voice chat's nearby voices come from pos.
    vm.registerFunction("net", "setState", [this, net](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        net::NetPlayerState& s = m_netState;
        lua_getfield(L, 1, "pos");
        if (!lua_isnil(L, -1)) s.position = ScriptVM::toVec3(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 1, "velocity");
        if (!lua_isnil(L, -1)) s.velocity = ScriptVM::toVec3(L, -1);
        lua_pop(L, 1);
        s.yaw = ScriptVM::fieldNumber(L, 1, "yaw", s.yaw);
        s.state = uint8_t(std::clamp(int(ScriptVM::fieldNumber(L, 1, "state", float(s.state))), 0, 15));
        s.flags = uint8_t(std::clamp(int(ScriptVM::fieldNumber(L, 1, "flags", float(s.flags & 0x7f))), 0, 127));
        if (ScriptVM::fieldBool(L, 1, "teleported", false)) s.flags |= net::kPlayerTeleported;
        s.speed = std::clamp(ScriptVM::fieldNumber(L, 1, "speed", s.speed), 0.0f, 20.0f);
        s.progress = std::clamp(ScriptVM::fieldNumber(L, 1, "progress", s.progress), 0.0f, 1.0f);
        s.aux = std::clamp(ScriptVM::fieldNumber(L, 1, "aux", s.aux), 0.0f, 32.0f);
        net->setLocalPlayer(s);
        s.flags &= uint8_t(~net::kPlayerTeleported); // a jump is one state, not every one after
        return 0;
    });
    // net.states() -> { { id, name, pos, velocity, yaw, state, flags, speed, progress, aux }, ... }: the other players'
    // states (net.setState on their machines), slid between ticks for now; a player the server hides is left out
    vm.registerFunction("net", "states", [net](lua_State* L) {
        const auto& players = net->remotePlayers();
        lua_createtable(L, int(players.size()), 0);
        int n = 0;
        for (const net::RemotePlayer& p : players) {
            if (!p.hasState) continue;
            lua_createtable(L, 0, 10);
            lua_pushinteger(L, p.id);
            lua_setfield(L, -2, "id");
            lua_pushstring(L, p.name.c_str());
            lua_setfield(L, -2, "name");
            ScriptVM::pushVec3(L, p.state.position);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, p.state.velocity);
            lua_setfield(L, -2, "velocity");
            lua_pushnumber(L, double(p.state.yaw));
            lua_setfield(L, -2, "yaw");
            lua_pushinteger(L, p.state.state);
            lua_setfield(L, -2, "state");
            lua_pushinteger(L, p.state.flags & 0x7f);
            lua_setfield(L, -2, "flags");
            lua_pushnumber(L, double(p.state.speed));
            lua_setfield(L, -2, "speed");
            lua_pushnumber(L, double(p.state.progress));
            lua_setfield(L, -2, "progress");
            lua_pushnumber(L, double(p.state.aux));
            lua_setfield(L, -2, "aux");
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // net.players() -> { { id = 1, name = "Kees" }, ... } (the others)
    vm.registerFunction("net", "players", [net](lua_State* L) {
        const auto& players = net->remotePlayers();
        lua_createtable(L, int(players.size()), 0);
        for (size_t i = 0; i < players.size(); ++i) {
            lua_createtable(L, 0, 2);
            lua_pushinteger(L, players[i].id);
            lua_setfield(L, -2, "id");
            lua_pushstring(L, players[i].name.c_str());
            lua_setfield(L, -2, "name");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // Groups (docs/NETWORKING.md "Groups"): the host puts players in rooms.
    auto hostOnly = [net](lua_State* L, const char* what) {
        if (net->role() != NetModule::Role::Host) khy::luaError(L, "%s: only the host puts players in groups", what);
        const lua_Integer id = luaL_checkinteger(L, 1);
        if (id < 0 || id > lua_Integer(khy::net::kMaxPlayers)) khy::luaError(L, "%s: %d isn't a player id", what, int(id));
        return uint8_t(id);
    };
    auto groupArg = [](lua_State* L, int index, const char* what) {
        const lua_Integer g = luaL_checkinteger(L, index);
        if (g < 0 || g > 65535) khy::luaError(L, "%s: a group is 0 to 65535", what);
        return uint16_t(g);
    };
    vm.registerFunction("net", "setGroup", [net, hostOnly, groupArg](lua_State* L) {
        net->setPlayerGroup(hostOnly(L, "net.setGroup"), groupArg(L, 2, "net.setGroup"));
        return 0;
    });
    vm.registerFunction("net", "group", [net](lua_State* L) {
        lua_pushinteger(L, net->playerGroup(uint8_t(std::clamp<lua_Integer>(luaL_checkinteger(L, 1), 0, 255))));
        return 1;
    });
    vm.registerFunction("net", "showGroups", [net, hostOnly, groupArg](lua_State* L) {
        const uint8_t id = hostOnly(L, "net.showGroups");
        std::vector<uint16_t> groups;
        if (!lua_isnoneornil(L, 2)) {
            luaL_checktype(L, 2, LUA_TTABLE);
            for (lua_Integer i = 1, n = lua_Integer(lua_rawlen(L, 2)); i <= n && i <= 64; ++i) {
                lua_rawgeti(L, 2, i);
                groups.push_back(groupArg(L, -1, "net.showGroups"));
                lua_pop(L, 1);
            }
        }
        net->showGroups(id, std::move(groups));
        return 0;
    });
    vm.registerFunction("net", "solid", [net, hostOnly](lua_State* L) {
        const uint8_t id = hostOnly(L, "net.solid");
        net->setSolid(id, lua_toboolean(L, 2));
        return 0;
    });
    // net.send(name, data): from a client to the host; from the host to
    // every client. The receiver's scripts get hook "NetMessage"(name, data, from).
    vm.registerFunction("net", "send", [this, net](lua_State* L) {
        size_t len = 0;
        const char* name = luaL_checklstring(L, 1, &len);
        if (len == 0 || len > 64 || std::memchr(name, 0, len)) return luaL_error(L, "net.send: the name must be 1-64 characters");
        std::string bytes, err;
        if (!ScriptVM::encodeValue(L, 2, bytes, err, khy::net::kMaxEventBytes - 1 - len)) return luaL_error(L, "net.send: %s", err.c_str());
        if (!net->connected() && net->role() != NetModule::Role::Host) {
            lua_pushboolean(L, 0);
            return 1;
        }
        std::vector<uint8_t> payload(name, name + len);
        payload.push_back(0);
        payload.insert(payload.end(), bytes.begin(), bytes.end());
        if (m_inCall) m_heldSends.push_back(std::move(payload)); // sent once the call succeeded
        else net->sendEvent(NetModule::kScriptEventKind, payload);
        lua_pushboolean(L, 1);
        return 1;
    });
#endif
}

bool ScriptModule::runCallAtomically(const std::function<bool()>& run) {
    // The script store's writes, the synced tables and the net.sends are all
    // or nothing; what else a game's handler changes (bodies, UI) stays.
    m_inCall = true;
    if (m_tables) m_tables->server().beginUndo();
    storage::Store* store = m_store ? m_store->store() : nullptr;
    const bool ok = store ? store->transaction(run) : run();
    m_inCall = false;
    if (m_tables) {
        if (ok) m_tables->server().endUndo();
        else m_tables->server().rollback();
    }
    std::vector<std::vector<uint8_t>> held = std::move(m_heldSends);
    m_heldSends.clear();
#if KHY_ENABLE_NET
    if (ok)
        if (auto* net = m_app->getModule<NetModule>())
            for (const auto& payload : held) net->sendEvent(NetModule::kScriptEventKind, payload);
#endif
    return ok;
}

void ScriptModule::dispatchNet() {
#if KHY_ENABLE_NET
    if (m_calls)
        if (auto* net = m_app->getModule<NetModule>()) {
            const bool online = net->role() == NetModule::Role::Client && net->connected();
            if (m_callsOnline && !online) m_calls->disconnected("the connection to the server was lost");
            m_callsOnline = online;
            m_calls->update(m_time);
            if (m_tables) m_tables->update();
        }
#endif
    if (m_netInbox.empty()) return;
    auto inbox = std::move(m_netInbox);
    m_netInbox.clear();
    for (const NetMessage& m : inbox) {
        m_vm->callHookWith("NetMessage", [&](lua_State* L) {
            lua_pushlstring(L, m.name.data(), m.name.size());
            std::string err;
            if (!ScriptVM::decodeValue(L, m.data, err)) {
                log::get(name())->warn("script net message '{}' from player {} is damaged ({}): data is nil", m.name, m.from, err);
                lua_pushnil(L);
            }
            lua_pushinteger(L, m.from);
            return 3;
        });
    }
}

// ---------------------------------------------------------------- cleanup
// ---------------------------------------------------------------- audio.* (sounds and music)
namespace {

// "effects" (impacts), "footsteps", "voice", "ambience", "ui", "music", "alerts".
bool categoryNamed(const std::string& n, SoundCategory& out) {
    static const std::pair<const char*, SoundCategory> names[] = {
        { "effects", SoundCategory::Impact },  { "impact", SoundCategory::Impact }, { "footsteps", SoundCategory::Footstep },
        { "footstep", SoundCategory::Footstep }, { "voice", SoundCategory::Voice },  { "ambience", SoundCategory::Ambient },
        { "ambient", SoundCategory::Ambient }, { "ui", SoundCategory::Ui },          { "music", SoundCategory::Music },
        { "alerts", SoundCategory::Alert },    { "alert", SoundCategory::Alert },
    };
    for (const auto& [name, c] : names)
        if (n == name) {
            out = c;
            return true;
        }
    return false;
}

SoundCategory checkCategory(lua_State* L, int index, const char* fn) {
    const std::string n = luaL_checkstring(L, index);
    SoundCategory c{};
    if (!categoryNamed(n, c))
        khy::luaError(L, "%s: '%s' isn't a sound category (effects, footsteps, voice, ambience, ui, music, alerts)", fn, n.c_str());
    return c;
}

float finiteField(lua_State* L, int table, const char* key, float fallback) {
    const float v = ScriptVM::fieldNumber(L, table, key, fallback);
    return std::isfinite(v) ? v : fallback;
}

} // namespace

void ScriptModule::bindAudio() {
    auto* audio = m_app->getModule<AudioModule>();
    if (!audio) return;
    ScriptVM& vm = *m_vm;

    // The file a sound's name stands for ("" + why when there is none): see soundArg.
    auto soundPath = [this, audio](lua_State* L, int index, const char* fn, std::string* why) -> std::string {
        const std::string name = luaL_checkstring(L, index);
        if (name.rfind("event:", 0) == 0) {
            const std::string event = name.substr(6);
            const auto& events = audio->library().events();
            const auto it = events.find(event);
            if (it == events.end() || it->second.files.empty()) {
                *why = "no event '" + event + "' with a recording in the sound library" + (audio->library().empty() ? " (there is none)" : "");
                return {};
            }
            return (audio->library().root() / it->second.files.front()).string();
        }
        if (!safeRelativePath(name)) khy::luaError(L, "%s: '%s' must be a relative path inside the game's folder", fn, name.c_str());
        const std::vector<std::filesystem::path> files = assetFiles(name);
        if (files.empty()) {
            *why = "'" + name + "' not found in the game's folder";
            return {};
        }
        return files.front().string();
    };
    // A sound by id (audio.sound) or by its file name, loaded on first use.
    auto soundArg = [this, audio](lua_State* L, int index, const char* fn, std::string* why) -> SoundHandle {
        if (lua_isinteger(L, index)) {
            const lua_Integer id = lua_tointeger(L, index);
            if (id < 1 || id > lua_Integer(m_soundFiles.size()))
                khy::luaError(L, "%s: %d is not a sound (use audio.sound)", fn, int(id));
            return m_soundFiles[size_t(id - 1)];
        }
        const std::string name = luaL_checkstring(L, index);
        // "event:<name>": the first recording of that sound-library event (assets/sounds/sound_events.yaml), wherever the
        // library is: the PC's assets/sounds, or the cooked copy an exported or installed game carries (khy_cook --sounds
        // cooks every event a game's sources name). A game names library recordings this way, never by a path into
        // assets/sounds: that path is only right on the machine that has the packs (CB 2026-12-06: the installed game
        // found none of its hit sounds or music).
        if (name.rfind("event:", 0) == 0) {
            const std::string event = name.substr(6);
            const auto& events = audio->library().events();
            const auto it = events.find(event);
            if (it == events.end() || it->second.files.empty()) {
                *why = "no event '" + event + "' with a recording in the sound library" + (audio->library().empty() ? " (there is none)" : "");
                return nullptr;
            }
            const std::string path = (audio->library().root() / it->second.files.front()).string();
            SoundHandle s = audio->cachedSound(path);
            if (!s) *why = "'" + event + "': its recording '" + it->second.files.front() + "' doesn't load";
            return s;
        }
        if (!safeRelativePath(name)) khy::luaError(L, "%s: '%s' must be a relative path inside the game's folder", fn, name.c_str());
        // As models are found: a pack's copy, the game's folder (a project's imported sound), the scripts folder, the runtime.
        const std::vector<std::filesystem::path> files = assetFiles(name);
        if (files.empty()) {
            *why = "'" + name + "' not found in the game's folder";
            return nullptr;
        }
        SoundHandle s = audio->cachedSound(files.front().string());
        if (!s) *why = "'" + name + "' isn't a sound file this engine reads (WAV, FLAC, MP3 or Ogg Vorbis)";
        return s;
    };
    // Adaptive music (music.*, khy/ScriptMusic.h): its layers are files in the game's folder like audio.sound's.
    m_music.attach(
        &audio->mixer(),
        [this, audio](const std::string& name) -> SoundHandle {
            const std::vector<std::filesystem::path> files = assetFiles(name); // empty for a path outside the game's folder
            return files.empty() ? nullptr : audio->cachedSound(files.front().string());
        },
        m_dir);
    m_music.bind(vm);
    // The voice a script started, or 0 for one that already ended; another
    // script's (or a made-up) id is an error.
    auto ownedVoice = [this](lua_State* L, int index, const char* fn) -> uint32_t {
        const auto id = uint32_t(checkId(L, index, fn));
        for (const Sound& s : m_sounds)
            if (s.voice == id) {
                if (s.source != m_vm->currentSource()) khy::luaError(L, "%s: %d is another script's sound", fn, int(id));
                return id;
            }
        khy::luaError(L, "%s: %d is not a sound this script played (use audio.play)", fn, int(id));
        return 0;
    };

    // audio.preload(file) -> true when its decode started on the audio worker (or it is decoded or decoding already);
    // false + reason when not (no worker now: audio.sound decodes it in the frame that asks, as before). G376: a
    // script names what it plays later (Chaos Buddies' music) at its start, and the start doesn't wait for the decode.
    vm.registerFunction("audio", "preload", [audio, soundPath](lua_State* L) {
        std::string why;
        const std::string path = soundPath(L, 1, "audio.preload", &why);
        if (path.empty()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        if (!audio->preloadSound(path)) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "decoded when first used (no audio worker now)");
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // audio.sound(file) -> sound id, or nil + reason. The same file is the same id.
    vm.registerFunction("audio", "sound", [this, soundArg](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (auto it = m_soundIds.find(name); it != m_soundIds.end()) {
            lua_pushinteger(L, it->second);
            return 1;
        }
        std::string why;
        SoundHandle s = soundArg(L, 1, "audio.sound", &why);
        if (!s) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        if (m_soundFiles.size() >= 1024) return luaL_error(L, "audio.sound: 1024 different sounds are loaded already");
        m_soundFiles.push_back(s);
        const int id = int(m_soundFiles.size());
        m_soundIds.emplace(name, id);
        lua_pushinteger(L, id);
        return 1;
    });
    // audio.beep(hz, seconds) -> sound id: a short made-up electronic beep (khy::synthBeep, the
    // destruction demo's C4 arming and countdown beeps), made once per pitch and length, played
    // with audio.play like any loaded sound.
    vm.registerFunction("audio", "beep", [this](lua_State* L) {
        const float hz = float(luaL_checknumber(L, 1));
        const float seconds = float(luaL_checknumber(L, 2));
        if (!std::isfinite(hz) || hz < 20.0f || hz > 20000.0f) return luaL_error(L, "audio.beep: hz must be 20 to 20000");
        if (!std::isfinite(seconds) || seconds <= 0.0f || seconds > 5.0f) return luaL_error(L, "audio.beep: seconds must be above 0 and at most 5");
        char key[64];
        std::snprintf(key, sizeof key, "<beep %.1f Hz %.3f s>", double(hz), double(seconds));
        if (auto it = m_soundIds.find(key); it != m_soundIds.end()) {
            lua_pushinteger(L, it->second);
            return 1;
        }
        if (m_soundFiles.size() >= 1024) return luaL_error(L, "audio.beep: 1024 different sounds are loaded already");
        m_soundFiles.push_back(synthBeep(hz, seconds));
        const int id = int(m_soundFiles.size());
        m_soundIds.emplace(key, id);
        lua_pushinteger(L, id);
        return 1;
    });
    // audio.clicks({t1, t2, ...}) -> sound id: short mechanical clicks at those times in seconds
    // (khy::synthClicks, the destruction demo's C4 being pressed onto a wall), made once per list.
    vm.registerFunction("audio", "clicks", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const lua_Integer n = luaL_len(L, 1);
        if (n < 1 || n > 4) return luaL_error(L, "audio.clicks: give 1 to 4 times");
        std::string key = "<clicks";
        float t[4] = {};
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, 1, i);
            const double v = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (!std::isfinite(v) || v < 0.0 || v > 5.0) return luaL_error(L, "audio.clicks: each time must be 0 to 5 seconds");
            t[i - 1] = float(v);
            char one[24];
            std::snprintf(one, sizeof one, " %.3f", v);
            key += one;
        }
        key += '>';
        if (auto it = m_soundIds.find(key); it != m_soundIds.end()) {
            lua_pushinteger(L, it->second);
            return 1;
        }
        if (m_soundFiles.size() >= 1024) return luaL_error(L, "audio.clicks: 1024 different sounds are loaded already");
        SoundHandle s;
        switch (n) { // synthClicks takes an initializer list
        case 1: s = synthClicks({ t[0] }, 0x13579bdu); break;
        case 2: s = synthClicks({ t[0], t[1] }, 0x13579bdu); break;
        case 3: s = synthClicks({ t[0], t[1], t[2] }, 0x13579bdu); break;
        default: s = synthClicks({ t[0], t[1], t[2], t[3] }, 0x13579bdu); break;
        }
        m_soundFiles.push_back(std::move(s));
        const int id = int(m_soundFiles.size());
        m_soundIds.emplace(key, id);
        lua_pushinteger(L, id);
        return 1;
    });
    // Plays `d` (its sound, gain and pitch set) with the options table at index 2 ({pos, volume, pitch,
    // loop, category, near, range, fade, priority}): audio.play's and audio.event's shared half.
    // -> voice id, or nil + reason (dropped: too quiet or too far)
    auto playVoice = [this, audio](lua_State* L, VoiceDesc d, const char* fn) -> int {
        const std::string src = m_vm->currentSource();
        // Ended sounds stay known (audio.stop on one is fine) until there are many.
        if (m_sounds.size() > 4096)
            m_sounds.erase(std::remove_if(m_sounds.begin(), m_sounds.end(), [&](const Sound& o) { return !audio->mixer().isPlaying(o.voice); }),
                           m_sounds.end());
        size_t mine = 0;
        for (const Sound& o : m_sounds) mine += o.source == src && audio->mixer().isPlaying(o.voice);
        if (mine >= maxSoundsPerScript)
            return luaL_error(L, "%s: this script already plays %d sounds (maxSoundsPerScript)", fn, int(maxSoundsPerScript));
        d.spatial = false;
        float volume = 1.0f; // the voice's fade gain, so audio.volume sets it outright
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "pos");
            if (!lua_isnil(L, -1)) {
                d.spatial = true;
                d.position = ScriptVM::toVec3(L, -1);
            }
            lua_pop(L, 1);
            volume = std::clamp(finiteField(L, 2, "volume", 1.0f), 0.0f, 4.0f);
            d.pitch *= finiteField(L, 2, "pitch", 1.0f);
            d.loop = ScriptVM::fieldBool(L, 2, "loop", false);
            d.minDistance = std::max(0.05f, finiteField(L, 2, "near", 1.0f));
            d.maxDistance = std::max(d.minDistance + 0.1f, finiteField(L, 2, "range", 60.0f));
            d.fadeIn = std::max(0.0f, finiteField(L, 2, "fade", 0.0f));
            // priority: how much this sound counts when the 32 voices are full (its loudness times this): a sound
            // that must be heard (a pay-out's ka-ching) takes the voice of a quieter one instead of being dropped.
            d.priority = std::clamp(finiteField(L, 2, "priority", 1.0f), 0.0f, 100.0f);
            if (lua_getfield(L, 2, "category") != LUA_TNIL) d.category = checkCategory(L, -1, fn);
            else d.category = d.spatial ? SoundCategory::Impact : SoundCategory::Ui;
            lua_pop(L, 1);
        } else if (!lua_isnoneornil(L, 2)) {
            return luaL_error(L, "%s: the second argument is a table {pos =, volume =, loop =, ...}", fn);
        } else {
            d.category = SoundCategory::Ui;
        }
        const uint32_t voice = audio->play(d);
        if (!voice) {
            lua_pushnil(L);
            lua_pushstring(L, "not played: too quiet, too far, or quieter than the 32 sounds playing");
            return 2;
        }
        if (volume != 1.0f || d.fadeIn > 0.0f) audio->mixer().fade(voice, volume, d.fadeIn);
        m_sounds.push_back({ voice, src });
        lua_pushinteger(L, lua_Integer(voice));
        return 1;
    };
    // audio.play(sound, {pos, volume, pitch, loop, category, near, range, fade, priority})
    //   -> voice id, or nil + reason (no such file; dropped: too quiet or too far)
    vm.registerFunction("audio", "play", [soundArg, playVoice](lua_State* L) {
        std::string why;
        SoundHandle s = soundArg(L, 1, "audio.play", &why);
        if (!s) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        VoiceDesc d;
        d.sound = std::move(s);
        return playVoice(L, std::move(d), "audio.play");
    });
    // audio.event(name, {pos, volume, pitch, loop, category, near, range, fade, intensity, priority})
    //   -> voice id, or nil + reason: a sound event of the sound library (khy::SoundLibrary,
    //   assets/sounds/sound_events.yaml), one of its recordings picked, played as audio.play plays.
    vm.registerFunction("audio", "event", [audio, playVoice](lua_State* L) {
        const std::string event = luaL_checkstring(L, 1);
        const float intensity = lua_istable(L, 2) ? std::clamp(finiteField(L, 2, "intensity", 0.5f), 0.0f, 1.0f) : 0.5f;
        VoiceDesc d;
        if (!audio->eventVoice(event, intensity, 0, d)) {
            lua_pushnil(L);
            lua_pushstring(L, ("no recording for '" + event + "' in the sound library").c_str());
            return 2;
        }
        return playVoice(L, std::move(d), "audio.event");
    });
    // audio.stop(voice [, fade seconds])
    vm.registerFunction("audio", "stop", [audio, ownedVoice](lua_State* L) {
        const uint32_t v = ownedVoice(L, 1, "audio.stop");
        const float fade = float(luaL_optnumber(L, 2, 0.0));
        if (fade > 0.0f) audio->mixer().fade(v, 0.0f, fade, true);
        else audio->mixer().stop(v);
        return 0;
    });
    // audio.move(voice, pos): a sound that follows something.
    vm.registerFunction("audio", "move", [audio, ownedVoice](lua_State* L) {
        audio->mixer().setPosition(ownedVoice(L, 1, "audio.move"), ScriptVM::toVec3(L, 2));
        return 0;
    });
    // audio.volume(voice, volume [, seconds]): glides there.
    vm.registerFunction("audio", "volume", [audio, ownedVoice](lua_State* L) {
        const uint32_t v = ownedVoice(L, 1, "audio.volume");
        audio->mixer().fade(v, std::clamp(float(luaL_checknumber(L, 2)), 0.0f, 4.0f), float(luaL_optnumber(L, 3, 0.0)));
        return 0;
    });
    vm.registerFunction("audio", "playing", [audio, ownedVoice](lua_State* L) {
        lua_pushboolean(L, audio->mixer().isPlaying(ownedVoice(L, 1, "audio.playing")));
        return 1;
    });
    // audio.music(sound | nil [, {fade, volume}]): one looping track; a new one crossfades, nil fades out.
    vm.registerFunction("audio", "music", [this, audio, soundArg](lua_State* L) {
        float fade = 1.5f, volume = 0.8f;
        if (lua_istable(L, 2)) {
            fade = std::max(0.0f, finiteField(L, 2, "fade", fade));
            volume = finiteField(L, 2, "volume", volume);
        }
        if (lua_isnoneornil(L, 1)) {
            audio->stopMusic(fade);
            m_musicSource.clear();
            return 0;
        }
        std::string why;
        SoundHandle s = soundArg(L, 1, "audio.music", &why);
        if (!s) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        audio->playMusic(s, fade, volume);
        m_musicSource = m_vm->currentSource();
        lua_pushboolean(L, 1);
        return 1;
    });
    // audio.bus(category [, volume [, seconds]]) -> its volume now: the game's
    // own gain per category, on top of the player's volume settings.
    vm.registerFunction("audio", "bus", [audio](lua_State* L) {
        const SoundCategory c = checkCategory(L, 1, "audio.bus");
        if (!lua_isnoneornil(L, 2)) audio->mixer().setBusGain(c, float(luaL_checknumber(L, 2)), float(luaL_optnumber(L, 3, 0.0)));
        lua_pushnumber(L, static_cast<lua_Number>(audio->mixer().busTarget(c)));
        return 1;
    });
    // audio.snapshot({music = 0.4, effects = 0, ...} [, seconds]): several buses at once
    // (a pause menu, underwater, a cutscene); categories left out go back to 1.
    vm.registerFunction("audio", "snapshot", [audio](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const float seconds = float(luaL_optnumber(L, 2, 0.5));
        float gains[size_t(SoundCategory::Count)];
        std::fill(std::begin(gains), std::end(gains), 1.0f);
        lua_pushnil(L);
        while (lua_next(L, 1)) {
            if (lua_type(L, -2) != LUA_TSTRING) return luaL_error(L, "audio.snapshot: keys are category names");
            const SoundCategory c = checkCategory(L, -2, "audio.snapshot");
            if (!lua_isnumber(L, -1)) return luaL_error(L, "audio.snapshot: a category's volume is a number");
            gains[size_t(c)] = float(lua_tonumber(L, -1));
            if (c == SoundCategory::Impact) // "effects" is every sound effect
                for (SoundCategory e : { SoundCategory::Footstep, SoundCategory::Ambient, SoundCategory::Alert }) gains[size_t(e)] = gains[size_t(c)];
            lua_pop(L, 1);
        }
        // Explicit footsteps / ambience / alerts win over what "effects" set.
        lua_pushnil(L);
        while (lua_next(L, 1)) {
            SoundCategory c{};
            if (categoryNamed(lua_tostring(L, -2), c) && c != SoundCategory::Impact) gains[size_t(c)] = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        for (size_t c = 0; c < size_t(SoundCategory::Count); ++c) audio->mixer().setBusGain(SoundCategory(c), gains[c], seconds);
        return 0;
    });
    // audio.duck(by, target [, {volume, attack, release}]): while `by` plays, `target` drops
    // (dialogue over music: audio.duck("voice", "music")). Setting a pair again changes it.
    vm.registerFunction("audio", "duck", [audio](lua_State* L) {
        DuckRule r;
        r.by = checkCategory(L, 1, "audio.duck");
        r.target = checkCategory(L, 2, "audio.duck");
        if (r.by == r.target) return luaL_error(L, "audio.duck: a category can't duck itself");
        if (lua_istable(L, 3)) {
            r.gain = finiteField(L, 3, "volume", r.gain);
            r.attack = finiteField(L, 3, "attack", r.attack);
            r.release = finiteField(L, 3, "release", r.release);
        }
        if (audio->mixer().duckCount() >= 32) return luaL_error(L, "audio.duck: 32 duck rules at most");
        audio->mixer().addDuck(r);
        return 0;
    });
    vm.registerFunction("audio", "clearDucks", [audio](lua_State*) {
        audio->mixer().clearDucks();
        return 0;
    });
    // audio.reverbZone{pos, size | radius, fade, preset | rt60, wet, damping, preDelay, priority} -> id (ENG-F42)
    vm.registerFunction("audio", "reverbZone", [this, audio](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        ReverbZone z;
        z.centre = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        lua_getfield(L, 1, "size");
        const bool box = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (box) z.halfExtents = glm::max(ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f)) * 0.5f, glm::vec3(0.01f));
        else z.radius = std::max(0.01f, ScriptVM::fieldNumber(L, 1, "radius", 5.0f));
        z.fade = std::clamp(ScriptVM::fieldNumber(L, 1, "fade", 2.0f), 0.0f, 100.0f);
        z.priority = int(ScriptVM::fieldNumber(L, 1, "priority", 0.0f));
        const std::string preset = ScriptVM::fieldString(L, 1, "preset", "room");
        if (!reverbPreset(preset, z.params)) {
            std::string names;
            for (const std::string& n : reverbPresetNames()) names += (names.empty() ? "" : ", ") + n;
            return luaL_error(L, "audio.reverbZone: unknown preset '%s' (%s)", preset.c_str(), names.c_str());
        }
        z.params.rt60 = std::clamp(ScriptVM::fieldNumber(L, 1, "rt60", z.params.rt60), 0.05f, 20.0f);
        z.params.wet = std::clamp(ScriptVM::fieldNumber(L, 1, "wet", z.params.wet), 0.0f, 1.0f);
        z.params.damping = std::clamp(ScriptVM::fieldNumber(L, 1, "damping", z.params.damping), 0.0f, 1.0f);
        z.params.preDelay = std::clamp(ScriptVM::fieldNumber(L, 1, "preDelay", z.params.preDelay), 0.0f, 0.5f);
        const uint32_t id = audio->reverbZones().add(z);
        m_reverbZones.push_back({ id, m_vm->currentSource() });
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    vm.registerFunction("audio", "removeReverbZone", [this, audio](lua_State* L) {
        const auto id = uint32_t(checkId(L, 1, "audio.removeReverbZone"));
        auto it = std::find_if(m_reverbZones.begin(), m_reverbZones.end(), [&](const auto& z) { return z.first == id; });
        if (it == m_reverbZones.end() || it->second != m_vm->currentSource())
            return luaL_error(L, "audio.removeReverbZone: %d is not a zone this script made", int(id));
        audio->reverbZones().remove(id);
        m_reverbZones.erase(it);
        return 0;
    });
    // audio.reverb() -> rt60, wet, zone: what the listener hears now (zone 0 = the probed room alone)
    vm.registerFunction("audio", "reverb", [audio](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(audio->reverbNow().rt60));
        lua_pushnumber(L, static_cast<lua_Number>(audio->reverbNow().wet));
        lua_pushinteger(L, lua_Integer(audio->reverbZoneNow()));
        return 3;
    });
}

// ---------------------------------------------------------------- nav.* (pathfinding)
void ScriptModule::bindNav() {
    ScriptVM& vm = *m_vm;
    auto need = [this](lua_State* L, const char* fn) -> ai::NavMesh& {
        if (!m_nav || !m_nav->valid()) khy::luaError(L, "%s: there's no navmesh yet (call nav.build first)", fn);
        return *m_nav;
    };

    // nav.build({radius, height, climb, slope, cell, tile, dynamic}) -> true, info; or nil, reason.
    // From the level's collision: every static body (physics.box{static = true}, scenes, terrain).
    vm.registerFunction("nav", "build", [this](lua_State* L) {
#if KHY_ENABLE_JOLT
        auto* rbm = m_app->getModule<RigidBodyModule>();
        if (!rbm) return luaL_error(L, "nav.build: this game has no physics world to build from");
        ai::NavMeshSettings s;
        ai::DynamicNavSettings d;
        bool dynamic = true;
        if (lua_istable(L, 1)) {
            auto field = [L](const char* k, float fallback, float lo, float hi) {
                const float v = ScriptVM::fieldNumber(L, 1, k, fallback);
                return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
            };
            s.agentRadius = field("radius", s.agentRadius, 0.05f, 5.0f);
            s.agentHeight = field("height", s.agentHeight, 0.2f, 10.0f);
            s.agentMaxClimb = field("climb", s.agentMaxClimb, 0.0f, 3.0f);
            s.agentMaxSlope = field("slope", s.agentMaxSlope, 0.0f, 85.0f);
            s.cellSize = field("cell", s.cellSize, 0.05f, 2.0f);
            s.cellHeight = std::min(s.cellHeight, s.cellSize);
            d.tileSize = field("tile", d.tileSize, 4.0f, 256.0f);
            dynamic = ScriptVM::fieldBool(L, 1, "dynamic", true);
            // areas = { {pos =, size =, area = "mud"}, ... }: ground that costs more (nav.cost)
            lua_getfield(L, 1, "areas");
            if (lua_istable(L, -1)) {
                const int list = lua_gettop(L);
                for (lua_Integer i = 1; i <= 1024; ++i) {
                    lua_rawgeti(L, list, i);
                    if (!lua_istable(L, -1)) {
                        lua_pop(L, 1);
                        break;
                    }
                    const int e = lua_gettop(L);
                    const glm::vec3 c = ScriptVM::fieldVec3(L, e, "pos", glm::vec3(0.0f));
                    const glm::vec3 half = ScriptVM::fieldVec3(L, e, "size", glm::vec3(2.0f)) * 0.5f;
                    const std::string name = ScriptVM::fieldString(L, e, "area", "slow");
                    auto it = m_navAreas.find(name);
                    if (it == m_navAreas.end()) {
                        if (m_navAreas.size() >= 62) return luaL_error(L, "nav.build: at most 62 area names");
                        it = m_navAreas.emplace(name, uint8_t(m_navAreas.size() + 1)).first;
                    }
                    s.areas.push_back({ c - half, c + half, it->second });
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
            // links = { {from =, to =, both = true, radius = 0.6, kind = "jump"}, ... }: jumps, ladders, drops
            lua_getfield(L, 1, "links");
            if (lua_istable(L, -1)) {
                const int list = lua_gettop(L);
                for (lua_Integer i = 1; i <= 1024; ++i) {
                    lua_rawgeti(L, list, i);
                    if (!lua_istable(L, -1)) {
                        lua_pop(L, 1);
                        break;
                    }
                    const int e = lua_gettop(L);
                    ai::NavMeshSettings::Link link;
                    link.from = ScriptVM::fieldVec3(L, e, "from", glm::vec3(0.0f));
                    link.to = ScriptVM::fieldVec3(L, e, "to", glm::vec3(0.0f));
                    link.radius = std::clamp(ScriptVM::fieldNumber(L, e, "radius", 0.6f), 0.1f, 5.0f);
                    link.bothWays = ScriptVM::fieldBool(L, e, "both", true);
                    const std::string kind = ScriptVM::fieldString(L, e, "kind", "jump");
                    if (!ai::linkKindFromName(kind, link.kind))
                        return luaL_error(L, "nav.build: link %d's kind is \"%s\"; it is \"jump\", \"ladder\" or \"drop\"", int(i), kind.c_str());
                    s.links.push_back(link);
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        } else if (!lua_isnoneornil(L, 1)) {
            return luaL_error(L, "nav.build: the argument is a table {radius =, height =, climb =, ...}");
        }
        std::vector<glm::vec3> v;
        std::vector<uint32_t> idx;
        const auto t0 = std::chrono::steady_clock::now();
        const size_t tris = rbm->world().staticTriangles(v, idx);
        const auto gathered = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
        // The old mesh's obstacles go with it.
        m_navObstacles.clear();
        m_navDebris.kept.clear(nullptr); // (nav.debris stays on: its pieces go into the new mesh at the next scan)
        auto mesh = std::make_unique<ai::NavMesh>();
        std::string error;
        const bool ok = tris > 0 && (dynamic ? mesh->buildDynamic(v, idx, s, d, &error) : mesh->build(v, idx, s, &error));
        if (!ok) {
            m_nav.reset();
            m_ai->setNavMesh(nullptr);
            lua_pushnil(L);
            lua_pushstring(L, tris == 0 ? "nothing to walk on: the level has no static bodies" : error.c_str());
            return 2;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        log::get("Scripts")->info("nav.build: {} triangle(s) gathered in {:.0f} ms, mesh built in {:.0f} ms ({} tile(s))", tris,
                                  std::chrono::duration<double, std::milli>(gathered - t0).count(),
                                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - gathered).count(), mesh->tileCount());
        m_nav = std::move(mesh);
        for (const auto& [area, cost] : m_navCosts) m_nav->setAreaCost(area, cost);
        // A crowd walks one mesh: the old one's agents go with it.
        if (!m_crowdMembers.empty()) log::get("Scripts")->warn("nav.build: the crowd's {} agent(s) are gone with the old navmesh", m_crowdMembers.size());
        if (m_crowd) watch::remove(*m_crowd);
        m_crowd.reset();
        m_crowdMembers.clear();
        m_ai->setNavMesh(m_nav.get());
        m_navSource = m_vm->currentSource();
        lua_pushboolean(L, 1);
        lua_createtable(L, 0, 4);
        lua_pushinteger(L, lua_Integer(m_nav->polygonCount()));
        lua_setfield(L, -2, "polygons");
        lua_pushinteger(L, lua_Integer(tris));
        lua_setfield(L, -2, "triangles");
        lua_pushinteger(L, lua_Integer(m_nav->tileCount()));
        lua_setfield(L, -2, "tiles");
        lua_pushnumber(L, ms);
        lua_setfield(L, -2, "ms");
        lua_pushinteger(L, lua_Integer(m_nav->linkCount()));
        lua_setfield(L, -2, "links");
        return 2;
#else
        lua_pushnil(L);
        lua_pushstring(L, "this build has no physics (Jolt) to build a navmesh from");
        return 2;
#endif
    });
    // nav.cost(area, cost): what walking a metre of that area costs a path (1 = plain ground, 3 = mud, 50 = only if there's no other way).
    vm.registerFunction("nav", "cost", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const float cost = std::clamp(float(luaL_checknumber(L, 2)), 0.01f, 10000.0f);
        auto it = m_navAreas.find(name);
        if (it == m_navAreas.end()) {
            if (m_navAreas.size() >= 62) return luaL_error(L, "nav.cost: at most 62 area names");
            it = m_navAreas.emplace(name, uint8_t(m_navAreas.size() + 1)).first;
        }
        m_navCosts[it->second] = cost;
        if (m_nav) m_nav->setAreaCost(it->second, cost);
        if (m_crowd) m_crowd->setAreaCost(it->second, cost);
        return 0;
    });
    vm.registerFunction("nav", "ready", [this](lua_State* L) {
        lua_pushboolean(L, m_nav && m_nav->valid());
        return 1;
    });
    // nav.path(from, to) -> { Vec, ... }, partial, links; or nil when either end is off the mesh.
    vm.registerFunction("nav", "path", [need](lua_State* L) {
        ai::NavMesh& nav = need(L, "nav.path");
        ai::NavMesh::Path p;
        if (!nav.findPath(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2), p)) {
            lua_pushnil(L);
            lua_pushstring(L, "off the navmesh");
            return 2;
        }
        lua_createtable(L, int(p.points.size()), 0);
        for (size_t i = 0; i < p.points.size(); ++i) {
            ScriptVM::pushVec3(L, p.points[i]);
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_pushboolean(L, p.partial);
        // Third: the corners where a link (jump, ladder) starts; it ends at the next corner.
        lua_createtable(L, int(p.linkStarts.size()), 0);
        for (size_t i = 0; i < p.linkStarts.size(); ++i) {
            lua_pushinteger(L, lua_Integer(p.linkStarts[i]) + 1);
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 3;
    });
    // nav.walkable(from, to) -> clear, fraction (how far the straight line gets).
    vm.registerFunction("nav", "walkable", [need](lua_State* L) {
        float t = 0.0f;
        const bool clear = need(L, "nav.walkable").walkable(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2), &t);
        lua_pushboolean(L, clear);
        lua_pushnumber(L, static_cast<lua_Number>(t));
        return 2;
    });
    // nav.nearest(pos [, reach]) -> the closest point on the mesh, or nil.
    vm.registerFunction("nav", "nearest", [need](lua_State* L) {
        ai::NavMesh& nav = need(L, "nav.nearest");
        const float reach = std::clamp(float(luaL_optnumber(L, 2, 2.0)), 0.1f, 100.0f);
        glm::vec3 out;
        if (!nav.nearestPoint(ScriptVM::toVec3(L, 1), out, { reach, reach * 2.0f, reach })) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, out);
        return 1;
    });
    // nav.move(from, to) -> where sliding along the ground from `from` towards `to` ends.
    vm.registerFunction("nav", "move", [need](lua_State* L) {
        ScriptVM::pushVec3(L, need(L, "nav.move").moveAlongSurface(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2)));
        return 1;
    });
    // nav.random(centre, radius) -> a reachable point about that far, or nil.
    vm.registerFunction("nav", "random", [this, need](lua_State* L) {
        ai::NavMesh& nav = need(L, "nav.random");
        const float radius = std::clamp(float(luaL_checknumber(L, 2)), 0.1f, 500.0f);
        auto next = [this] {
            m_navRandom ^= m_navRandom << 13; // xorshift32: the same points every run
            m_navRandom ^= m_navRandom >> 17;
            m_navRandom ^= m_navRandom << 5;
            return float(m_navRandom >> 8) / float(1u << 24);
        };
        glm::vec3 out;
        if (!nav.randomPointNear(ScriptVM::toVec3(L, 1), radius, next, out)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, out);
        return 1;
    });
    // nav.obstacle{pos, size, yaw} (a box; pos is its middle) or {pos, radius, height}
    // (a post standing on pos) -> id, or nil + reason. Paths go round it from the next frame.
    vm.registerFunction("nav", "obstacle", [this, need](lua_State* L) {
        ai::NavMesh& nav = need(L, "nav.obstacle");
        luaL_checktype(L, 1, LUA_TTABLE);
        if (!nav.dynamic()) return luaL_error(L, "nav.obstacle: this navmesh was built with dynamic = false");
        const std::string src = m_vm->currentSource();
        size_t mine = 0;
        for (const NavObstacle& o : m_navObstacles) mine += o.source == src;
        if (mine >= maxNavObstaclesPerScript)
            return luaL_error(L, "nav.obstacle: this script already has %d obstacles (maxNavObstaclesPerScript)", int(maxNavObstaclesPerScript));
        const glm::vec3 pos = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        ai::NavMesh::ObstacleId id = 0;
        lua_getfield(L, 1, "size");
        const bool box = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (box) {
            const glm::vec3 size = ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f));
            id = nav.addBoxObstacle(pos, size * 0.5f, glm::radians(ScriptVM::fieldNumber(L, 1, "yaw", 0.0f)));
        } else {
            id = nav.addCylinderObstacle(pos, ScriptVM::fieldNumber(L, 1, "radius", 0.5f), ScriptVM::fieldNumber(L, 1, "height", 2.0f));
        }
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "refused: a size or radius that isn't above 0, or too many obstacles waiting (try next frame)");
            return 2;
        }
        m_navObstacles.push_back({ id, src });
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    vm.registerFunction("nav", "remove", [this, need](lua_State* L) {
        ai::NavMesh& nav = need(L, "nav.remove");
        const auto id = ai::NavMesh::ObstacleId(checkId(L, 1, "nav.remove"));
        auto it = std::find_if(m_navObstacles.begin(), m_navObstacles.end(), [&](const NavObstacle& o) { return o.id == id; });
        if (it == m_navObstacles.end() || it->source != m_vm->currentSource())
            return luaL_error(L, "nav.remove: %d is not an obstacle this script added", int(id));
        nav.removeObstacle(id);
        m_navObstacles.erase(it);
        return 0;
    });
    // nav.debris{from, to, size = 0.6, step = 0.35, moved = 0.25, count = 96, every = 0.5}: rubble at rest inside the
    // box from..to goes into the navmesh as obstacles (pieces whose wider side is at least `size` and that stand at
    // least `step` high), and comes out when it wakes, moves or goes (G543: a buddy walked into the heap across its
    // door and pushed there). nav.debris(false) stops and takes them out. nav.debris() -> in, waiting.
    vm.registerFunction("nav", "debris", [this, need](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            lua_pushinteger(L, lua_Integer(m_navDebris.kept.count()));
            lua_pushinteger(L, lua_Integer(m_navDebris.kept.left()));
            return 2;
        }
        if (lua_isboolean(L, 1) && !lua_toboolean(L, 1)) {
            m_navDebris.kept.clear(m_nav.get());
            m_navDebris.on = false;
            m_navDebris.source.clear();
            return 0;
        }
        luaL_checktype(L, 1, LUA_TTABLE);
        if (!need(L, "nav.debris").dynamic()) return luaL_error(L, "nav.debris: this navmesh was built with dynamic = false");
        auto field = [L](const char* k, float fallback, float lo, float hi) {
            const float v = ScriptVM::fieldNumber(L, 1, k, fallback);
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
        };
        NavDebrisScan& d = m_navDebris;
        const glm::vec3 a = ScriptVM::fieldVec3(L, 1, "from", glm::vec3(-500.0f, -50.0f, -500.0f));
        const glm::vec3 b = ScriptVM::fieldVec3(L, 1, "to", glm::vec3(500.0f, 100.0f, 500.0f));
        d.from = glm::min(a, b);
        d.to = glm::max(a, b);
        d.settings.size = field("size", d.settings.size, 0.05f, 50.0f);
        d.settings.step = field("step", d.settings.step, 0.0f, 5.0f);
        d.settings.moved = field("moved", d.settings.moved, 0.01f, 10.0f);
        d.settings.count = int(field("count", float(d.settings.count), 0.0f, 1024.0f));
        d.every = field("every", d.every, 0.05f, 10.0f);
        d.wait = 0.0f; // the first scan on the next frame
        d.on = true;
        d.source = m_vm->currentSource();
        return 0;
    });
    // nav.stuck(key, pos, trying [, {metres = 1, seconds = 1}]) -> stuck, times: true on the frame something that is
    // trying to move (it has a path) has got less than `metres` in the last `seconds` (G543). Then the watch starts over,
    // so it is told again `seconds` later if it stays stuck. A game asks for a new path, hops or gives up.
    // nav.stuck(key, false) forgets the key. One watch per script and key (a number or a string).
    vm.registerFunction("nav", "stuck", [this](lua_State* L) {
        luaL_checkany(L, 1);
        const std::string key = m_vm->currentSource() + '\n' + luaL_tolstring(L, 1, nullptr);
        lua_pop(L, 1);
        if (lua_isboolean(L, 2) && !lua_toboolean(L, 2)) {
            m_stuckWatches.erase(key);
            return 0;
        }
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        const bool trying = lua_toboolean(L, 3) != 0;
        ai::StuckWatch::Settings s;
        if (lua_istable(L, 4)) {
            const float m = ScriptVM::fieldNumber(L, 4, "metres", s.metres), t = ScriptVM::fieldNumber(L, 4, "seconds", s.seconds);
            s.metres = std::isfinite(m) ? std::clamp(m, 0.01f, 100.0f) : s.metres;
            s.seconds = std::isfinite(t) ? std::clamp(t, 0.05f, 60.0f) : s.seconds;
        }
        if (m_stuckWatches.size() >= 4096 && !m_stuckWatches.count(key)) return luaL_error(L, "nav.stuck: 4096 keys watched; forget some (nav.stuck(key, false))");
        ai::StuckWatch& w = m_stuckWatches[key];
        lua_pushboolean(L, w.update(pos, trying, m_time, s));
        lua_pushinteger(L, w.times());
        return 2;
    });
}

void ScriptModule::scanNavDebris(float dt) {
    NavDebrisScan& d = m_navDebris;
    if (!d.on || !m_nav || !m_nav->dynamic()) return;
    d.wait -= dt;
    if (d.wait > 0.0f) return;
    d.wait = d.every;
#if KHY_ENABLE_JOLT
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!rbm) return;
    KHY_PROFILE_SCOPE("Scripts.navDebris");
    RigidWorld& world = rbm->world();
    static thread_local std::vector<RigidWorld::BodyBox> boxes;
    static thread_local std::vector<ai::NavDebris::Piece> pieces;
    boxes.clear();
    pieces.clear();
    world.bodiesInBox(d.from, d.to, boxes, true);
    for (const RigidWorld::BodyBox& b : boxes) {
        // loose: static bodies are in the navmesh already, kinematic ones are moved by something
        if (b.motion != RigidWorld::Motion::Dynamic) continue;
        const glm::mat3 r = glm::mat3_cast(b.rotation);
        const glm::vec3 half = glm::abs(r[0]) * b.halfExtents.x + glm::abs(r[1]) * b.halfExtents.y + glm::abs(r[2]) * b.halfExtents.z;
        pieces.push_back({ uint64_t(b.id), b.center - half, b.center + half, !world.isActive(b.id) });
    }
    d.kept.sync(*m_nav, pieces, d.settings);
#endif
}

// ---------------------------------------------------------------- crowd.* (ENG-F73, khy/ai/Crowd.h)
void ScriptModule::bindCrowd() {
    ScriptVM& vm = *m_vm;
    auto* models = m_app->getModule<ModelModule>();
    auto member = [this](lua_State* L, int idx, const char* fn) -> CrowdMember& {
        const auto id = ai::Crowd::AgentId(checkId(L, idx, fn));
        for (CrowdMember& c : m_crowdMembers)
            if (c.id == id) return c;
        khy::luaError(L, "%s: %d is not a crowd agent (crowd.add)", fn, int(id));
        return m_crowdMembers.front(); // not reached: luaL_error doesn't return
    };
    // crowd.add(pos, {radius, height, speed, accel, separation, quality, model, walk, idle}) -> id; or nil, reason.
    vm.registerFunction("crowd", "add", [this, models](lua_State* L) {
        if (!m_nav || !m_nav->valid()) return luaL_error(L, "crowd.add: there's no navmesh yet (call nav.build first)");
        if (!m_crowd) {
            m_crowd = std::make_unique<ai::Crowd>(*m_nav, 1024, 2.0f);
            m_watch.watch("Scripts: crowd", *m_crowd);
        }
        if (!m_crowd->valid()) return luaL_error(L, "crowd.add: the crowd couldn't start on this navmesh");
        const glm::vec3 pos = ScriptVM::toVec3(L, 1);
        ai::CrowdAgentParams p;
        CrowdMember c;
        if (lua_istable(L, 2)) {
            auto field = [L](const char* k, float fallback, float lo, float hi) {
                const float v = ScriptVM::fieldNumber(L, 2, k, fallback);
                return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
            };
            p.radius = field("radius", p.radius, 0.05f, 2.0f);
            p.height = field("height", p.height, 0.2f, 10.0f);
            p.maxSpeed = field("speed", p.maxSpeed, 0.0f, 30.0f);
            p.maxAcceleration = field("accel", p.maxAcceleration, 0.0f, 100.0f);
            p.separation = field("separation", p.separation, 0.0f, 20.0f);
            p.avoidanceQuality = static_cast<int>(field("quality", float(p.avoidanceQuality), 0.0f, 3.0f));
            lua_getfield(L, 2, "model");
            if (lua_isinteger(L, -1)) c.model = uint32_t(lua_tointeger(L, -1));
            lua_pop(L, 1);
            if (c.model) {
                const ModelData* d = nullptr;
                for (const ModelInstance& m : m_models)
                    if (m.id == c.model && models) d = models->model(models->instanceModel(c.model));
                if (!d) return luaL_error(L, "crowd.add: model %d is not one a script spawned", int(c.model));
                const glm::vec3 forward = modelForward(*d);
                c.facing = std::atan2(forward.x, forward.z);
                auto clip = [&](const char* key) {
                    lua_getfield(L, 2, key);
                    int found = -1;
                    if (lua_isstring(L, -1)) {
                        const std::string want = lua_tostring(L, -1);
                        for (size_t k = 0; k < d->animations.size(); ++k)
                            if (d->animations[k].name == want) found = int(k);
                        if (found < 0) {
                            lua_pop(L, 1);
                            khy::luaError(L, "crowd.add: the model has no clip named '%s' (see models.clips)", want.c_str());
                        }
                    }
                    lua_pop(L, 1);
                    return found;
                };
                c.walk = clip("walk");
                c.idle = clip("idle");
                // Shared poses (ENG-F73): skinned once per clip copy, drawn instanced. share = false keeps its own.
                lua_getfield(L, 2, "share");
                c.shared = lua_isnil(L, -1) || lua_toboolean(L, -1);
                lua_pop(L, 1);
            }
        }
        c.id = m_crowd->add(pos, p);
        if (!c.id) {
            lua_pushnil(L);
            lua_pushstring(L, m_crowd->count() >= size_t(m_crowd->capacity()) ? "the crowd is full (1024 agents)" : "that point is off the navmesh");
            return 2;
        }
        c.source = m_vm->currentSource();
        if (c.model && c.shared && models) models->setSharedPose(c.model, true);
        if (c.idle >= 0 && models) models->playAnimation(c.model, c.idle, true);
        m_crowdMembers.push_back(c);
        lua_pushinteger(L, lua_Integer(c.id));
        return 1;
    });
    vm.registerFunction("crowd", "remove", [this, member, models](lua_State* L) {
        const CrowdMember& gone = member(L, 1, "crowd.remove");
        const ai::Crowd::AgentId id = gone.id;
        if (gone.model && gone.shared && models) models->setSharedPose(gone.model, false); // the model plays on its own again
        m_crowd->remove(id);
        std::erase_if(m_crowdMembers, [&](const CrowdMember& c) { return c.id == id; });
        return 0;
    });
    // crowd.go(id, pos) -> true; false when the point is off the mesh.
    vm.registerFunction("crowd", "go", [this, member](lua_State* L) {
        lua_pushboolean(L, m_crowd->moveTo(member(L, 1, "crowd.go").id, ScriptVM::toVec3(L, 2)));
        return 1;
    });
    // crowd.goAll(pos): every agent of this script to one place (they spread around it).
    vm.registerFunction("crowd", "goAll", [this](lua_State* L) {
        const glm::vec3 to = ScriptVM::toVec3(L, 1);
        int sent = 0;
        for (const CrowdMember& c : m_crowdMembers)
            if (c.source == m_vm->currentSource() && m_crowd->moveTo(c.id, to)) ++sent;
        lua_pushinteger(L, sent);
        return 1;
    });
    vm.registerFunction("crowd", "steer", [this, member](lua_State* L) {
        lua_pushboolean(L, m_crowd->setVelocity(member(L, 1, "crowd.steer").id, ScriptVM::toVec3(L, 2)));
        return 1;
    });
    vm.registerFunction("crowd", "stop", [this, member](lua_State* L) {
        m_crowd->stop(member(L, 1, "crowd.stop").id);
        return 0;
    });
    vm.registerFunction("crowd", "position", [this, member](lua_State* L) {
        ScriptVM::pushVec3(L, m_crowd->position(member(L, 1, "crowd.position").id));
        return 1;
    });
    vm.registerFunction("crowd", "velocity", [this, member](lua_State* L) {
        ScriptVM::pushVec3(L, m_crowd->velocity(member(L, 1, "crowd.velocity").id));
        return 1;
    });
    vm.registerFunction("crowd", "arrived", [this, member](lua_State* L) {
        lua_pushboolean(L, m_crowd->arrived(member(L, 1, "crowd.arrived").id, static_cast<float>(luaL_optnumber(L, 2, 0.5))));
        return 1;
    });
    vm.registerFunction("crowd", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_crowdMembers.size()));
        return 1;
    });
    vm.registerFunction("crowd", "list", [this](lua_State* L) {
        lua_createtable(L, int(m_crowdMembers.size()), 0);
        int n = 0;
        for (const CrowdMember& c : m_crowdMembers) {
            lua_pushinteger(L, lua_Integer(c.id));
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
}

// ui.scale: laid out on a screen 1/factor as big, drawn factor as big from the top left corner.
void ScriptModule::applyDocumentScale(Document& d) const {
    const auto* ui = m_app->getModule<UiModule>();
    const float total = d.scale * (d.playerScale && ui ? ui->uiScale() : 1.0f);
    if (std::abs(total - d.applied) < 1e-4f) return;
    d.applied = total;
    if (std::abs(total - 1.0f) < 1e-4f) {
        for (const char* name : { "width", "height", "transform", "transform-origin" }) d.doc.root().removeProperty(name);
        return;
    }
    const std::string size = floatText(double(100.0f / total)) + "%";
    d.doc.setProperty("width", size);
    d.doc.setProperty("height", size);
    d.doc.setProperty("transform-origin", "0% 0%");
    d.doc.setProperty("transform", "scale(" + floatText(double(total)) + ")");
}

// ---------------------------------------------------------------- window.* (ENG-F46)
void ScriptModule::bindWindow() {
    ScriptVM& vm = *m_vm;
    // video.record(file [, {fps, quality, speed, seconds}]) -> true, or nil + reason: records what the window shows, with
    // the game's sound, to an AV1 WebM (a trailer, a cutscene; Application::startVideoRecording). A relative file goes in
    // the game's folder, "user://name.webm" in this user's recordings folder; nothing else (a script or a mod may not
    // write outside those two, as Godot keeps scripts to res:// and user://), and only a .webm. fps 30, quality 30 (CRF:
    // lower is better and bigger), speed 8 (SVT-AV1 preset: higher is faster), seconds: stop by itself after that much
    // game time. With KHY_FIXED_DT=<fps> every frame is one picture.
    vm.registerFunction("video", "record", [this](lua_State* L) {
        std::string why;
        const std::filesystem::path file = videoRecordPath(luaL_checkstring(L, 1), projectFolder(), userDataFolder("recordings"), &why);
        if (file.empty()) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        int fps = 30, quality = 30, speed = 8;
        double seconds = -1.0;
        if (lua_istable(L, 2)) {
            fps = int(finiteField(L, 2, "fps", 30.0f));
            quality = int(finiteField(L, 2, "quality", 30.0f));
            speed = int(finiteField(L, 2, "speed", 8.0f));
            seconds = double(finiteField(L, 2, "seconds", -1.0f));
        }
        if (!m_app->startVideoRecording(file.string(), fps, quality, speed, &why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        if (seconds > 0.0) m_app->setVideoRecordingLength(seconds);
        lua_pushboolean(L, 1);
        return 1;
    });
    // video.stop() -> true, or nil + reason: ends the recording and writes the file.
    vm.registerFunction("video", "stop", [this](lua_State* L) {
        std::string why;
        if (!m_app->stopVideoRecording(&why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // video.recording() -> seconds recorded so far, or nil when not recording.
    vm.registerFunction("video", "recording", [this](lua_State* L) {
        double seconds = 0.0;
        if (!m_app->videoRecording(&seconds)) return 0;
        lua_pushnumber(L, seconds);
        return 1;
    });
    // rays.shadows([mode]) -> mode: ray-traced sun shadows (ENG-F07), "off", "khy", "classic", or "khy_software" /
    // "classic_software" through the compute BVH tracer even with ray query (ENG-F86), to compare them in one run.
    vm.registerFunction("rays", "shadows", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) {
            const std::string name = luaL_checkstring(L, 1);
            if (shadowRaysFromName(name, ShadowRays(-1)) == ShadowRays(-1))
                return luaL_error(L, "rays.shadows: unknown mode '%s' (off, khy, classic, khy_software, classic_software)", name.c_str());
            m_app->setShadowRays(shadowRaysFromName(name, ShadowRays::Off), shadowRaysSoftwareFromName(name));
        }
        const ShadowRays mode = m_app->shadowRays();
        std::string name = mode == ShadowRays::Off ? "off" : mode == ShadowRays::Khy ? "khy" : "classic";
        if (mode != ShadowRays::Off && m_app->softwareRays()) name += "_software";
        lua_pushstring(L, name.c_str());
        return 1;
    });
    // rays.info() -> {rayQuery, software, ms}: whether the GPU has ray query, whether rays are the software kind now,
    // and the shadow rays' GPU time (ms, with KHY_SHADOW_RAY_TIMING=1; averaged over up to the last 2 seconds).
    vm.registerFunction("rays", "info", [this](lua_State* L) {
        lua_createtable(L, 0, 3);
        lua_pushboolean(L, !m_app->glTier() && m_app->rayQuery());
        lua_setfield(L, -2, "rayQuery");
        lua_pushboolean(L, m_app->softwareRays());
        lua_setfield(L, -2, "software");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->shadowRayMs()));
        lua_setfield(L, -2, "ms");
        return 1;
    });
    // shading.toon{bands = 3, softness = 0.15, strength = 1, terrain = true, boxes = true, models = true} or
    // shading.toon(false): each light's direct light in flat bands (khy::Lighting::Toon, cel shading), per kind of
    // draw. Returns what is set now: {bands, softness, strength, terrain, boxes, models}.
    vm.registerFunction("shading", "toon", [this](lua_State* L) {
        Lighting::Toon& t = m_app->lighting().toon;
        if (lua_isboolean(L, 1) && !lua_toboolean(L, 1)) t.bands = 0;
        else if (lua_istable(L, 1)) {
            t.bands = std::clamp(int(ScriptVM::fieldNumber(L, 1, "bands", float(t.bands >= 2 ? t.bands : 3))), 0, 16);
            t.softness = std::clamp(ScriptVM::fieldNumber(L, 1, "softness", t.softness), 0.0f, 1.0f);
            t.strength = std::clamp(ScriptVM::fieldNumber(L, 1, "strength", t.strength), 0.0f, 1.0f);
            auto kind = [&](const char* key, uint32_t bit) {
                if (ScriptVM::fieldBool(L, 1, key, (t.kinds & bit) != 0)) t.kinds |= bit;
                else t.kinds &= ~bit;
            };
            kind("terrain", 1u);
            kind("boxes", 2u);
            kind("models", 4u);
        }
        lua_createtable(L, 0, 6);
        lua_pushinteger(L, t.bands);
        lua_setfield(L, -2, "bands");
        lua_pushnumber(L, double(t.softness));
        lua_setfield(L, -2, "softness");
        lua_pushnumber(L, double(t.strength));
        lua_setfield(L, -2, "strength");
        lua_pushboolean(L, (t.kinds & 1u) != 0);
        lua_setfield(L, -2, "terrain");
        lua_pushboolean(L, (t.kinds & 2u) != 0);
        lua_setfield(L, -2, "boxes");
        lua_pushboolean(L, (t.kinds & 4u) != 0);
        lua_setfield(L, -2, "models");
        return 1;
    });
    // shading.rate([{mode=, strength=, gaze={x, y}, stats=}]) -> {available, mode, strength, gaze={x, y}[, shaded, full, half,
    // quarter]}: variable-rate shading (ENG-F06, khy/ShadingRate.h). Sets the game's request (fields left out keep their value):
    // mode "off" | "foveated" | "adaptive" | "both", strength 0..1, gaze 0..1 in each view (where the player looks), stats = true
    // to keep the share of shading work left (two frames late). Returns what is used now: the player's setting
    // (graphics.shadingRate) over the request, mode "off" where the GPU has no shading-rate image.
    vm.registerFunction("shading", "rate", [this](lua_State* L) {
        const bool vulkan = !m_app->glTier();
        if (!lua_isnoneornil(L, 1)) {
            luaL_checktype(L, 1, LUA_TTABLE);
            ShadingRateParams req = vulkan ? m_app->renderer().shadingRateRequest() : ShadingRateParams{};
            lua_getfield(L, 1, "mode");
            if (!lua_isnil(L, -1)) {
                const std::string name = luaL_checkstring(L, -1);
                if (!shadingRateModeFromName(name, req.mode))
                    return luaL_error(L, "shading.rate: unknown mode '%s' (off, foveated, adaptive, both)", name.c_str());
            }
            lua_pop(L, 1);
            lua_getfield(L, 1, "strength");
            if (!lua_isnil(L, -1)) req.strength = std::clamp(float(luaL_checknumber(L, -1)), 0.0f, 1.0f);
            lua_pop(L, 1);
            lua_getfield(L, 1, "gaze");
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "x");
                if (!lua_isnil(L, -1)) req.gaze.x = std::clamp(float(luaL_checknumber(L, -1)), 0.0f, 1.0f);
                lua_pop(L, 1);
                lua_getfield(L, -1, "y");
                if (!lua_isnil(L, -1)) req.gaze.y = std::clamp(float(luaL_checknumber(L, -1)), 0.0f, 1.0f);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
            lua_getfield(L, 1, "stats");
            const bool setStats = !lua_isnil(L, -1), stats = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            lua_getfield(L, 1, "tiles");
            const bool setTiles = !lua_isnil(L, -1), tiles = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            if (vulkan) {
                m_app->renderer().setShadingRate(req);
                if (setStats) m_app->renderer().setShadingRateStats(stats);
                if (setTiles) m_app->renderer().setShadingRateTiles(tiles);
            }
        }
        const ShadingRateParams now = vulkan ? m_app->renderer().shadingRate() : ShadingRateParams{};
        lua_createtable(L, 0, 10);
        lua_pushboolean(L, vulkan && m_app->renderer().shadingRateAvailable());
        lua_setfield(L, -2, "available");
        lua_pushstring(L, shadingRateModeName(now.mode));
        lua_setfield(L, -2, "mode");
        lua_pushnumber(L, static_cast<lua_Number>(now.strength));
        lua_setfield(L, -2, "strength");
        lua_createtable(L, 0, 2);
        lua_pushnumber(L, static_cast<lua_Number>(now.gaze.x));
        lua_setfield(L, -2, "x");
        lua_pushnumber(L, static_cast<lua_Number>(now.gaze.y));
        lua_setfield(L, -2, "y");
        lua_setfield(L, -2, "gaze");
        lua_pushboolean(L, vulkan && m_app->renderer().shadingRateTiles());
        lua_setfield(L, -2, "tiles");
        if (vulkan && m_app->renderer().shadingRateStats().valid) {
            const Renderer::ShadingRateStats& st = m_app->renderer().shadingRateStats();
            lua_pushnumber(L, static_cast<lua_Number>(st.shaded));
            lua_setfield(L, -2, "shaded");
            lua_pushnumber(L, static_cast<lua_Number>(st.full));
            lua_setfield(L, -2, "full");
            lua_pushnumber(L, static_cast<lua_Number>(st.half));
            lua_setfield(L, -2, "half");
            lua_pushnumber(L, static_cast<lua_Number>(st.quarter));
            lua_setfield(L, -2, "quarter");
        }
        return 1;
    });
    // window.displays() -> { {name, width, height, refresh, scale, primary}, ... }
    vm.registerFunction("window", "displays", [this](lua_State* L) {
        const std::vector<Window::DisplayInfo> list = m_app->window().displays();
        lua_createtable(L, int(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            const Window::DisplayInfo& d = list[i];
            lua_createtable(L, 0, 6);
            lua_pushstring(L, d.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, d.width);
            lua_setfield(L, -2, "width");
            lua_pushinteger(L, d.height);
            lua_setfield(L, -2, "height");
            lua_pushnumber(L, static_cast<lua_Number>(d.refreshRate));
            lua_setfield(L, -2, "refresh");
            lua_pushnumber(L, static_cast<lua_Number>(d.scale));
            lua_setfield(L, -2, "scale");
            lua_pushboolean(L, d.primary);
            lua_setfield(L, -2, "primary");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // window.display([n]) -> n: which monitor the game is on (1 = the first); with n, moves there.
    vm.registerFunction("window", "display", [this](lua_State* L) {
        Window& w = m_app->window();
        if (!lua_isnoneornil(L, 1)) {
            const lua_Integer n = luaL_checkinteger(L, 1);
            if (!w.moveToDisplay(int(n) - 1)) return luaL_error(L, "window.display: there is no monitor %d (window.displays())", int(n));
        }
        lua_pushinteger(L, w.displayIndex() + 1);
        return 1;
    });
    // probes.*: light probes (ENG-F15, khy/LightProbes.h, docs/RENDERING_PRINCIPLES.md "Light probes")
    const auto plainName = [](lua_State* L, const char* fn) {
        const std::string name = luaL_checkstring(L, 1);
        if (name.empty() || name.size() > 64 || name.find_first_of("/\\:.") != std::string::npos)
            khy::luaError(L, "%s: a plain name please (letters, digits, - and _), got '%s'", fn, name.c_str());
        return name;
    };
    vm.registerFunction("probes", "bake", [this](lua_State* L) {
        ProbeBakeSettings s;
        bool hasBox = false;
        if (lua_istable(L, 1)) {
            lua_getfield(L, 1, "min");
            hasBox = !lua_isnil(L, -1);
            lua_pop(L, 1);
        }
        if (hasBox) {
            s.min = ScriptVM::fieldVec3(L, 1, "min", s.min);
            s.max = ScriptVM::fieldVec3(L, 1, "max", s.max);
        } else if (m_app->staticSceneBounds(s.min, s.max)) {
            s.min -= glm::vec3(1.0f, 0.0f, 1.0f); // a little past the walls, and from the floor up
            s.max += glm::vec3(1.0f, 1.0f, 1.0f);
        } else {
            lua_pushnil(L);
            lua_pushstring(L, "no static bodies to bake around: give probes.bake{min = ..., max = ...}");
            return 2;
        }
        if (lua_istable(L, 1)) {
            s.spacing = std::clamp(ScriptVM::fieldNumber(L, 1, "spacing", s.spacing), 0.25f, 50.0f);
            s.rays = std::clamp(static_cast<int>(ScriptVM::fieldNumber(L, 1, "rays", static_cast<float>(s.rays))), 16, 2048);
            s.bounces = std::clamp(static_cast<int>(ScriptVM::fieldNumber(L, 1, "bounces", static_cast<float>(s.bounces))), 1, 4);
            s.albedo = std::clamp(ScriptVM::fieldNumber(L, 1, "albedo", s.albedo), 0.0f, 0.95f);
        }
        if (!m_app->bakeLightProbes(s)) {
            lua_pushnil(L);
            lua_pushstring(L, "light probes need the physics world or models to bake through");
            return 2;
        }
        // auto = true: baked again by itself when the scene changes (and holds still a second).
        if (lua_istable(L, 1)) m_app->setLightProbeAutoBake(ScriptVM::fieldBool(L, 1, "auto", false), s);
        // live = true: after the bake the probes keep relighting themselves (ENG-F01; keep, budget in ms);
        // instant = true as well: the whole grid every frame (instant bounce, khy/ProbeTransfer.h).
        if (lua_istable(L, 1) && ScriptVM::fieldBool(L, 1, "live", false))
            m_app->setLightProbesLive(true, s, ScriptVM::fieldNumber(L, 1, "keep", 0.85f), ScriptVM::fieldNumber(L, 1, "budget", 2.0f),
                                      ScriptVM::fieldBool(L, 1, "instant", false));
        lua_pushboolean(L, 1);
        return 1;
    });
    // probes.live(on [, {keep, budget, rays, albedo, instant}]): live probes on the grid there is (baked or loaded) -> true, or nil and why.
    // instant = true: the whole grid relit every frame from what its rays saw once (instant bounce).
    vm.registerFunction("probes", "live", [this](lua_State* L) {
        const bool on = lua_toboolean(L, 1) != 0;
        if (on && m_app->lightProbes().empty()) {
            lua_pushnil(L);
            lua_pushstring(L, "no light probes to keep live: probes.bake{...} or probes.load(name) first");
            return 2;
        }
        ProbeBakeSettings s;
        float keep = 0.85f, budget = 2.0f;
        bool instant = false;
        if (lua_istable(L, 2)) {
            instant = ScriptVM::fieldBool(L, 2, "instant", false);
            keep = ScriptVM::fieldNumber(L, 2, "keep", keep);
            budget = ScriptVM::fieldNumber(L, 2, "budget", budget);
            s.rays = std::clamp(static_cast<int>(ScriptVM::fieldNumber(L, 2, "rays", static_cast<float>(s.rays))), 16, 2048);
            s.albedo = std::clamp(ScriptVM::fieldNumber(L, 2, "albedo", s.albedo), 0.0f, 0.95f);
        }
        m_app->setLightProbesLive(on, s, keep, budget, instant);
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("probes", "progress", [this](lua_State* L) {
        const float p = m_app->lightProbeBakeProgress();
        if (p < 0.0f) lua_pushnil(L);
        else lua_pushnumber(L, static_cast<lua_Number>(p));
        return 1;
    });
    vm.registerFunction("probes", "info", [this](lua_State* L) {
        const LightProbeGrid& g = m_app->lightProbes();
        if (g.empty()) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 4);
        ScriptVM::pushVec3(L, g.min());
        lua_setfield(L, -2, "min");
        ScriptVM::pushVec3(L, g.max());
        lua_setfield(L, -2, "max");
        lua_pushinteger(L, lua_Integer(g.dims().x) * g.dims().y * g.dims().z);
        lua_setfield(L, -2, "count");
        lua_pushnumber(L, static_cast<lua_Number>(g.cell().x));
        lua_setfield(L, -2, "spacing");
        lua_pushboolean(L, m_app->lightProbesLive());
        lua_setfield(L, -2, "live");
        lua_pushinteger(L, static_cast<lua_Integer>(m_app->liveProbeSweeps()));
        lua_setfield(L, -2, "sweeps");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->liveProbeSlowestMs()));
        lua_setfield(L, -2, "probeMs");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->liveProbeWaitMs()));
        lua_setfield(L, -2, "waitMs");
        // Instant bounce: running now, the last relight's ms, its surface patches, how far a (re)build is (1 = none).
        lua_pushboolean(L, m_app->lightProbesInstant());
        lua_setfield(L, -2, "instant");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->instantProbeMs()));
        lua_setfield(L, -2, "instantMs");
        lua_pushinteger(L, static_cast<lua_Integer>(m_app->instantProbePatches()));
        lua_setfield(L, -2, "patches");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->instantProbeBuild()));
        lua_setfield(L, -2, "build");
        return 1;
    });
    // probes.show([on]) -> shown: lit surfaces use the probes, or the sky's ambient as if there
    // were none (to compare the two; the probes stay baked and live).
    vm.registerFunction("probes", "show", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) m_app->setLightProbesShown(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, m_app->lightProbesShown());
        return 1;
    });
    // probes.visibility([on]) -> on: probe visibility (ENG-F01): each probe lights only what its rays
    // could see, so light stays out of walls. On by default; the player's "Keep light out of walls"
    // setting (graphics.probeVisibility) sets it too.
    vm.registerFunction("probes", "visibility", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) m_app->setLightProbeVisibility(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, m_app->lightProbeVisibility());
        return 1;
    });

    // ---------------------------------------------------------- ground mist
    // mist.set{...} -> true: low mist that parts round whatever pushes it (khy/GroundMist.h). Fields
    // left out keep their value (the defaults the first time): size (cells per side), extent (metres
    // per side), thickness (metres), density (per metre), coverage (0..1), patchSize (metres),
    // drift (m/s), refill (per second), drag (per second), push (strength), base (ground height), and
    // how it reacts, each a scale with 1 the engine's feel: wake, gust, wind (the share of the wind's
    // speed it drifts at, 0.5), turbulence, swirl, slump (how fast shoved mist rolls back),
    // heaviness (how heavy it moves: 0 quick like a liquid, 1 mist pushed by the wind, up to 3); and how
    // finely it is drawn: steps (steps along each view ray, 1..16), detail (drawn cells per map
    // cell, 1..4); and how the lamps light it: lampsAlong (true: each step where it is, a tight halo;
    // false: once at the stretch's middle, the look before G178; true also means the mist has no light
    // of its own, it only hides), lampGlow (0..4, 1 the engine's), lampReach (metres a lamp lights it, 1.5).
    vm.registerFunction("mist", "set", [this](lua_State* L) {
        GroundMistSettings s = m_app->groundMist() ? m_app->groundMist()->settings() : GroundMistSettings{};
        if (lua_istable(L, 1)) {
            s.size = static_cast<uint32_t>(std::clamp(ScriptVM::fieldNumber(L, 1, "size", static_cast<float>(s.size)), 16.0f, 512.0f));
            s.extent = std::clamp(ScriptVM::fieldNumber(L, 1, "extent", s.extent), 4.0f, 1024.0f);
            s.thickness = std::clamp(ScriptVM::fieldNumber(L, 1, "thickness", s.thickness), 0.05f, 50.0f);
            s.density = std::clamp(ScriptVM::fieldNumber(L, 1, "density", s.density), 0.0f, 10.0f);
            s.coverage = std::clamp(ScriptVM::fieldNumber(L, 1, "coverage", s.coverage), 0.0f, 1.0f);
            s.patchSize = std::clamp(ScriptVM::fieldNumber(L, 1, "patchSize", s.patchSize), 0.5f, 500.0f);
            s.drift = std::clamp(ScriptVM::fieldNumber(L, 1, "drift", s.drift), -20.0f, 20.0f);
            s.refill = std::clamp(ScriptVM::fieldNumber(L, 1, "refill", s.refill), 0.0f, 20.0f);
            s.drag = std::clamp(ScriptVM::fieldNumber(L, 1, "drag", s.drag), 0.0f, 20.0f);
            s.pushStrength = std::clamp(ScriptVM::fieldNumber(L, 1, "push", s.pushStrength), 0.0f, 10.0f);
            s.baseHeight = ScriptVM::fieldNumber(L, 1, "base", s.baseHeight);
            s.wake = std::clamp(ScriptVM::fieldNumber(L, 1, "wake", s.wake), 0.0f, 4.0f);
            s.gustStrength = std::clamp(ScriptVM::fieldNumber(L, 1, "gust", s.gustStrength), 0.0f, 4.0f);
            s.windResponse = std::clamp(ScriptVM::fieldNumber(L, 1, "wind", s.windResponse), 0.0f, 2.0f);
            s.turbulence = std::clamp(ScriptVM::fieldNumber(L, 1, "turbulence", s.turbulence), 0.0f, 4.0f);
            s.swirl = std::clamp(ScriptVM::fieldNumber(L, 1, "swirl", s.swirl), 0.0f, 3.0f);
            s.slump = std::clamp(ScriptVM::fieldNumber(L, 1, "slump", s.slump), 0.0f, 4.0f);
            s.heaviness = std::clamp(ScriptVM::fieldNumber(L, 1, "heaviness", s.heaviness), 0.0f, 3.0f);
            s.drawSteps = static_cast<int>(std::clamp(ScriptVM::fieldNumber(L, 1, "steps", static_cast<float>(s.drawSteps)), 1.0f, 16.0f));
            s.drawDetail = static_cast<uint32_t>(std::clamp(ScriptVM::fieldNumber(L, 1, "detail", static_cast<float>(s.drawDetail)), 1.0f, 4.0f));
            s.lampsAlong = ScriptVM::fieldBool(L, 1, "lampsAlong", s.lampsAlong);
            s.lampGlow = std::clamp(ScriptVM::fieldNumber(L, 1, "lampGlow", s.lampGlow), 0.0f, 4.0f);
            s.lampReach = std::clamp(ScriptVM::fieldNumber(L, 1, "lampReach", s.lampReach), 0.05f, 20.0f);
        }
        GroundMist& mist = m_app->enableGroundMist(s);
        if (m_mistOnTerrain) mist.setGround(mistGround());
        lua_pushboolean(L, 1);
        return 1;
    });
    // mist.ground(on): true lays the mist on the terrain's hills and valleys (terrain.create or
    // terrain.stream) instead of the flat `base` height; false goes back to flat. Call it again
    // after sculpting: each cell reads the ground once, as it comes into the mist's square.
    vm.registerFunction("mist", "ground", [this](lua_State* L) {
        m_mistOnTerrain = lua_toboolean(L, 1) != 0;
        if (GroundMist* m = m_app->groundMist()) m->setGround(m_mistOnTerrain ? mistGround() : std::function<float(float, float)>());
        return 0;
    });
    // mist.off(): no more mist.
    vm.registerFunction("mist", "off", [this](lua_State*) {
        m_app->disableGroundMist();
        return 0;
    });
    // mist.push(pos, radius [, velocity]): something is there this frame and shoves the mist aside
    // (call it every frame for as long as it is). Nothing happens without mist.
    vm.registerFunction("mist", "push", [this](lua_State* L) {
        if (GroundMist* m = m_app->groundMist())
            m->push(ScriptVM::toVec3(L, 1), static_cast<float>(luaL_optnumber(L, 2, 0.5)), ScriptVM::toVec3(L, 3));
        return 0;
    });
    // mist.gust(pos, dir, strength [, radius [, spread]]): a burst of air, once: an axe swing, a throw,
    // a landing, an explosion. dir (a vec3; Vec(0,0,0) = all ways out, a blast), strength in m/s where it
    // starts (8 is a hard swing), radius in metres (4), spread 0 = a narrow jet .. 1 = a half circle (0.5).
    vm.registerFunction("mist", "gust", [this](lua_State* L) {
        if (GroundMist* m = m_app->groundMist())
            m->gust(ScriptVM::toVec3(L, 1), ScriptVM::toVec3(L, 2), static_cast<float>(luaL_checknumber(L, 3)), static_cast<float>(luaL_optnumber(L, 4, 4.0)),
                    static_cast<float>(luaL_optnumber(L, 5, 0.5)));
        return 0;
    });
    // mist.wind([x, z]): the wind the mist drifts with, in m/s; without arguments it follows the
    // weather's wind again (the default). Returns the wind it drifts with now.
    vm.registerFunction("mist", "wind", [this](lua_State* L) {
        if (lua_gettop(L) >= 2) m_app->setGroundMistWind(glm::vec2(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2))));
        else if (lua_gettop(L) == 0) m_app->clearGroundMistWind();
        const GroundMist* m = m_app->groundMist();
        const glm::vec2 w = m ? m->wind() : glm::vec2(0.0f);
        lua_pushnumber(L, static_cast<lua_Number>(w.x));
        lua_pushnumber(L, static_cast<lua_Number>(w.y));
        return 2;
    });
    // mist.at(pos) -> 0..1, ground: how much mist stands there (0 without mist): "is the player
    // hidden?"; and the height of the ground it lies on there (the terrain's after mist.ground(true)).
    vm.registerFunction("mist", "at", [this](lua_State* L) {
        const glm::vec3 p = ScriptVM::toVec3(L, 1);
        const GroundMist* m = m_app->groundMist();
        lua_pushnumber(L, m ? static_cast<lua_Number>(m->mistAt(p.x, p.z)) : 0.0);
        lua_pushnumber(L, m ? static_cast<lua_Number>(m->groundUnder(p.x, p.z)) : 0.0);
        return 2;
    });
    // mist.focus([pos]): the mist's square stays centred on pos (the player, in a game whose camera
    // looks from far away); without pos it follows the camera again.
    vm.registerFunction("mist", "focus", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) m_app->clearGroundMistFocus();
        else m_app->setGroundMistFocus(ScriptVM::toVec3(L, 1));
        return 0;
    });
    // mist.info() -> {on, ms, size, extent, pushes, moved}: ms is the last frame's cost on the CPU;
    // pushes is how many of the last frame's mist.push calls touched mist (0 while you push: they are
    // above its top or off its square, so nothing moves); moved is how much mist is off its rest now
    // (cells, summed: a gust that landed makes it jump).
    vm.registerFunction("mist", "info", [this](lua_State* L) {
        const GroundMist* m = m_app->groundMist();
        lua_createtable(L, 0, 6);
        lua_pushnumber(L, m ? static_cast<lua_Number>(m->disturbance()) : 0.0);
        lua_setfield(L, -2, "moved");
        lua_pushboolean(L, m != nullptr);
        lua_setfield(L, -2, "on");
        lua_pushinteger(L, m ? static_cast<lua_Integer>(m->pushesLanded()) : 0);
        lua_setfield(L, -2, "pushes");
        lua_pushnumber(L, static_cast<lua_Number>(m_app->groundMistMs()));
        lua_setfield(L, -2, "ms");
        lua_pushinteger(L, m ? static_cast<lua_Integer>(m->settings().size) : 0);
        lua_setfield(L, -2, "size");
        lua_pushnumber(L, m ? static_cast<lua_Number>(m->settings().extent) : 0.0);
        lua_setfield(L, -2, "extent");
        return 1;
    });
    // probes.glow([scale]) -> scale: how much glowing materials light the probes (1 as they are, 0 not
    // at all, up to 16), times the player's "Light from glowing things" setting (graphics.glowLight).
    vm.registerFunction("probes", "glow", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) m_app->setGlowLight(static_cast<float>(luaL_checknumber(L, 1)), m_app->glowLightPlayer());
        lua_pushnumber(L, static_cast<lua_Number>(m_app->glowLightGame()));
        return 1;
    });
    vm.registerFunction("probes", "clear", [this](lua_State*) {
        m_app->setLightProbes(LightProbeGrid{});
        return 0;
    });
    // probes.save(name) -> path (<game>/probes/<name>.kkprobes); probes.load(name): the scenes folders first (a game ships them beside its scenes), then <game>/probes/.
    vm.registerFunction("probes", "save", [this, plainName](lua_State* L) {
        const std::string name = plainName(L, "probes.save");
        std::error_code ec;
        // In the game's own folder (R7), not in the folder the program runs in.
        const std::filesystem::path dir = projectFolder().empty() ? std::filesystem::path("probes") : std::filesystem::path(projectFolder()) / "probes";
        std::filesystem::create_directories(dir, ec);
        const std::string path = (dir / (name + ".kkprobes")).string();
        if (!m_app->lightProbes().save(path)) {
            lua_pushnil(L);
            lua_pushstring(L, m_app->lightProbes().empty() ? "no light probes to save" : ("can't write " + path).c_str());
            return 2;
        }
        lua_pushstring(L, path.c_str());
        return 1;
    });
    vm.registerFunction("probes", "load", [this, plainName](lua_State* L) {
        const std::string name = plainName(L, "probes.load");
        std::vector<std::filesystem::path> where;
        for (const std::string& dir : sceneFolders()) where.push_back(std::filesystem::path(dir) / (name + ".kkprobes"));
        if (!projectFolder().empty()) where.push_back(std::filesystem::path(projectFolder()) / "probes" / (name + ".kkprobes"));
        where.push_back(std::filesystem::path("probes") / (name + ".kkprobes"));
        for (const std::filesystem::path& file : where) {
            LightProbeGrid g;
            if (g.load(file.string())) {
                m_app->setLightProbes(std::move(g));
                lua_pushboolean(L, 1);
                return 1;
            }
        }
        lua_pushnil(L);
        lua_pushfstring(L, "no light probes '%s' (bake and probes.save them first)", name.c_str());
        return 2;
    });
    // portal.*: light portals (ENG-F17, khy/LightPortals.h): windows that let the sky into a room
    vm.registerFunction("portal", "add", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        auto& placed = m_app->lighting().portals.portals;
        if (placed.size() >= static_cast<size_t>(LightPortals::kMax)) {
            lua_pushnil(L);
            lua_pushfstring(L, "every light portal is in use (%d)", LightPortals::kMax);
            return 2;
        }
        LightPortal p;
        p.center = ScriptVM::fieldVec3(L, 1, "pos", p.center);
        p.normal = ScriptVM::fieldVec3(L, 1, "normal", p.normal);
        if (glm::length(p.normal) < 1e-4f) return luaL_error(L, "portal.add: normal must not be zero");
        p.normal = glm::normalize(p.normal);
        const float width = std::max(0.05f, ScriptVM::fieldNumber(L, 1, "width", 1.0f));
        const float height = std::max(0.05f, ScriptVM::fieldNumber(L, 1, "height", 1.0f));
        // Its height runs along the world's up where it can (a window), else along z (a skylight).
        const glm::vec3 up = std::abs(p.normal.y) > 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 across = glm::normalize(glm::cross(up, p.normal));
        const glm::vec3 along = glm::normalize(glm::cross(p.normal, across));
        p.halfU = across * (0.5f * width);
        p.halfV = along * (0.5f * height);
        lua_getfield(L, 1, "room");
        if (!lua_istable(L, -1)) return luaL_error(L, "portal.add: room = {min = Vec(...), max = Vec(...)} (the box it lights)");
        const int room = lua_gettop(L);
        p.roomMin = glm::min(ScriptVM::fieldVec3(L, room, "min", p.roomMin), ScriptVM::fieldVec3(L, room, "max", p.roomMax));
        p.roomMax = glm::max(ScriptVM::fieldVec3(L, room, "min", p.roomMin), ScriptVM::fieldVec3(L, room, "max", p.roomMax));
        lua_pop(L, 1);
        p.tint = glm::max(ScriptVM::fieldVec3(L, 1, "tint", p.tint), glm::vec3(0.0f));
        p.intensity = std::clamp(ScriptVM::fieldNumber(L, 1, "intensity", p.intensity), 0.0f, 20.0f);
        p.id = m_nextPortal++;
        placed.push_back(p);
        m_portals.push_back({ p.id, m_vm->currentSource() });
        lua_pushinteger(L, p.id);
        return 1;
    });
    vm.registerFunction("portal", "remove", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto mineIt = std::find_if(m_portals.begin(), m_portals.end(), [&](const Portal& p) { return p.id == id && p.source == m_vm->currentSource(); });
        if (mineIt == m_portals.end()) return luaL_error(L, "portal.remove: %d is not a portal this script placed", id);
        auto& placed = m_app->lighting().portals.portals;
        placed.erase(std::remove_if(placed.begin(), placed.end(), [&](const LightPortal& l) { return l.id == id; }), placed.end());
        m_portals.erase(mineIt);
        return 0;
    });
    vm.registerFunction("portal", "leak", [this](lua_State* L) {
        float& leak = m_app->lighting().portals.leak;
        if (lua_gettop(L) >= 1) leak = std::clamp(static_cast<float>(luaL_checknumber(L, 1)), 0.0f, 1.0f);
        lua_pushnumber(L, static_cast<lua_Number>(leak));
        return 1;
    });
    // replay.save(name) -> path: this session so far, to watch again (ENG-F54); nil + reason on failure.
    vm.registerFunction("replay", "save", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (name.empty() || name.size() > 64 || name.find_first_of("/\\:.") != std::string::npos)
            return luaL_error(L, "replay.save: a plain name please (letters, digits, - and _), got '%s'", name.c_str());
        const std::string path = "replays/" + name + ".khyreplay";
        if (!m_app->saveReplay(path)) {
            lua_pushnil(L);
            lua_pushstring(L, ("can't write " + path).c_str());
            return 2;
        }
        lua_pushstring(L, path.c_str());
        return 1;
    });
    vm.registerFunction("replay", "playing", [this](lua_State* L) {
        lua_pushboolean(L, m_app->replaying());
        return 1;
    });
    vm.registerFunction("replay", "frame", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_app->replayFrame()));
        return 1;
    });
    // replay.diverged() -> nil while the replay matches its recording, else
    // {tick = n, module = "RigidBodies"}: where it first came out different.
    // replay.claim(key, value): the run's result ("score", 1234), recorded into
    // the replay; verifying the replay accepts it only when the game claims the
    // same again (docs/DETERMINISM.md "Verifying a run"). Numbers are written
    // as Lua prints them. true, or false + reason.
    vm.registerFunction("replay", "claim", [this](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        luaL_checkany(L, 2);
        if (!lua_isstring(L, 2) && !lua_isboolean(L, 2)) return luaL_error(L, "replay.claim: the value must be a number, string or boolean");
        size_t n = 0;
        const char* text = luaL_tolstring(L, 2, &n);
        const std::string value(text, n);
        lua_pop(L, 1);
        if (!m_app->claimReplay(key, value)) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "replay.claim: key is 1-32 of a-z 0-9 _ - ., value one line of at most 200 bytes, at most 256 claims");
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("replay", "diverged", [this](lua_State* L) {
        const Application::ReplayDivergence* d = m_app->replayDivergence();
        if (!d) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, lua_Integer(d->tick));
        lua_setfield(L, -2, "tick");
        lua_pushstring(L, d->module.c_str());
        lua_setfield(L, -2, "module");
        return 1;
    });
    vm.registerFunction("replay", "record", [this](lua_State* L) {
        m_app->setRecordReplay(lua_toboolean(L, 1));
        return 0;
    });
    vm.registerFunction("window", "fullscreen", [this](lua_State* L) {
        Window& w = m_app->window();
        if (lua_isboolean(L, 1)) w.setFullscreen(lua_toboolean(L, 1));
        lua_pushboolean(L, w.isFullscreen());
        return 1;
    });
    // More OS windows from this game (G640, Application::openWindow). window.open(title, w, h [, monitor]) -> id, or
    // nil and why. Views go in one through players.windows (a local player's own window); the UI is drawn over it from
    // window.place(id).
    vm.registerFunction("window", "open", [this](lua_State* L) {
        const std::string title = luaL_checkstring(L, 1);
        const lua_Integer w = luaL_checkinteger(L, 2), h = luaL_checkinteger(L, 3);
        if (w < 64 || h < 64 || w > 16384 || h > 16384) return luaL_error(L, "window.open: %d x %d is outside 64..16384 points", int(w), int(h));
        int display = -1; // the screen after the main window's
        if (!lua_isnoneornil(L, 4)) {
            const lua_Integer n = luaL_checkinteger(L, 4);
            if (n < 1 || n > static_cast<lua_Integer>(m_app->window().displays().size()))
                return luaL_error(L, "window.open: there is no monitor %d (window.displays())", int(n));
            display = static_cast<int>(n) - 1;
        }
        const int id = m_app->openWindow(title, static_cast<int>(w), static_cast<int>(h), display);
        if (id == 0) {
            lua_pushnil(L);
            lua_pushstring(L, m_app->glTier() ? "the OpenGL tier draws one window" : "the window would not open (the log says why)");
            return 2;
        }
        lua_pushinteger(L, id);
        return 1;
    });
    // window.close(id): closes one window.open gave (before the next frame); the main window (0) is not closed this way.
    vm.registerFunction("window", "close", [this](lua_State* L) {
        const lua_Integer id = luaL_checkinteger(L, 1);
        if (id <= 0) return luaL_error(L, "window.close: %d is not an extra window (the main one is 0)", int(id));
        m_app->closeWindow(static_cast<int>(id));
        return 0;
    });
    // window.list() -> { id, ... }: the extra windows open now, oldest first (not the main one).
    vm.registerFunction("window", "list", [this](lua_State* L) {
        const std::vector<int> ids = m_app->openWindows();
        lua_createtable(L, static_cast<int>(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushinteger(L, ids[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // window.size([id]) -> width, height in pixels (0 or none: the main window); 0, 0 for one that is not open.
    vm.registerFunction("window", "size", [this](lua_State* L) {
        const glm::uvec2 s = m_app->windowSize(static_cast<int>(luaL_optinteger(L, 1, 0)));
        lua_pushinteger(L, static_cast<lua_Integer>(s.x));
        lua_pushinteger(L, static_cast<lua_Integer>(s.y));
        return 2;
    });
    // window.place(id) -> x, y, w, h: where window id sits beside the main one, in the main window's fractions (x from 1):
    // a UI element placed there shows in that window.
    vm.registerFunction("window", "place", [this](lua_State* L) {
        const ViewRect r = m_app->windowInMain(static_cast<int>(luaL_checkinteger(L, 1)));
        for (float x : { r.x, r.y, r.w, r.h }) lua_pushnumber(L, static_cast<lua_Number>(x));
        return 4;
    });
}

void ScriptModule::stepCrowd(float dt) {
    if (!m_crowd || m_crowdMembers.empty()) return;
    m_crowd->update(dt);
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    for (CrowdMember& c : m_crowdMembers) {
        if (!c.model) continue;
        const glm::vec3 pos = m_crowd->position(c.id), vel = m_crowd->velocity(c.id);
        const float speed = glm::length(glm::vec2(vel.x, vel.z));
        // Face where it walks; standing, it keeps its last heading.
        if (speed > 0.1f) c.yaw = std::atan2(vel.x, vel.z);
        const glm::mat4 old = models->transform(c.model);
        const glm::vec3 scale(glm::length(glm::vec3(old[0])), glm::length(glm::vec3(old[1])), glm::length(glm::vec3(old[2])));
        glm::mat4 t = glm::translate(glm::mat4(1.0f), pos);
        // Turned so the model's own front (not its +Z) points where it walks.
        t = glm::rotate(t, c.yaw - c.facing, glm::vec3(0, 1, 0));
        models->setTransform(c.model, glm::scale(t, scale));
        const bool walking = speed > 0.2f;
        if (walking != c.walking) {
            const int clip = walking ? c.walk : c.idle;
            if (clip >= 0) models->playAnimation(c.model, clip, true);
            c.walking = walking;
        }
    }
}

// ---------------------------------------------------------------- ai.* (creatures on script models)
void ScriptModule::bindCreatures() {
    auto* models = m_app->getModule<ModelModule>();
    // A thing is a model a script spawned (models.spawn), or an actor (ai.actor).
    ai::bindAi(*m_vm, *m_ai, [this, models](uint32_t thing, glm::vec3& at) {
        if (!models) return false;
        for (const ModelInstance& m : m_models)
            if (m.id == thing) {
                at = glm::vec3(models->transform(m.id)[3]);
                return true;
            }
        return false;
    });
#if KHY_ENABLE_JOLT
    if (auto* rbm = m_app->getModule<RigidBodyModule>()) {
        const RigidWorld* world = &rbm->world();
        auto level = [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; };
        // Off a navmesh, creatures stand on the level's ground ...
        m_ai->groundHeight = [world, level](float x, float z, float& y) {
            const RigidWorld::RayHit h = world->raycast({ x, y + 1.5f, z }, { 0, -1, 0 }, 30.0f, level);
            if (!h.hit) return false;
            y = h.point.y;
            return true;
        };
        // ... and walls hide what's behind them.
        m_ai->lineOfSight = [world, level](const glm::vec3& from, const glm::vec3& to) {
            const glm::vec3 d = to - from;
            const float len = glm::length(d);
            if (len < 1e-3f) return true;
            return !world->raycast(from, d / len, len, level).hit;
        };
    }
#endif
    ScriptVM& vm = *m_vm;
    // ai.actor(id, pos [, species = "farmer"] [, velocity]): something creatures see but
    // don't steer (the player, a car); call it every frame as it moves.
    // Use ids of your own above 1000000, clear of model ids.
    vm.registerFunction("ai", "actor", [this](lua_State* L) {
        const lua_Integer id = luaL_checkinteger(L, 1);
        if (id < 1000000 || id > 0x7fffffff) return luaL_error(L, "ai.actor: an actor's id is a number from 1000000 up (clear of model ids)");
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        const glm::vec3 vel = lua_isnoneornil(L, 4) ? glm::vec3(0.0f) : ScriptVM::toVec3(L, 4);
        if (!m_ai->has(uint32_t(id))) {
            const std::string species = luaL_optstring(L, 3, "farmer");
            if (!m_ai->addActor(uint32_t(id), species, pos)) return luaL_error(L, "ai.actor: '%s' isn't a species (ai.species())", species.c_str());
        }
        const float yaw = glm::length(glm::vec2(vel.x, vel.z)) > 0.05f ? glm::degrees(std::atan2(vel.x, vel.z)) : 0.0f;
        m_ai->setTransform(uint32_t(id), pos, vel, yaw);
        return 0;
    });
    // ai.anims(thing, { idle = "Idle", walk = "Walk", run = "Run", attack = "Punch", ... }):
    // the model's clips for what the creature does. Anything left out plays
    // the nearest one given (run -> walk -> idle).
    vm.registerFunction("ai", "anims", [this, models](lua_State* L) {
        const auto inst = uint32_t(checkId(L, 1, "ai.anims"));
        luaL_checktype(L, 2, LUA_TTABLE);
        const ModelData* d = nullptr;
        for (const ModelInstance& m : m_models)
            if (m.id == inst && models) d = models->model(models->instanceModel(inst));
        if (!d) return luaL_error(L, "ai.anims: %d is not a model spawned by a script", int(inst));
        CreatureClips c;
        lua_pushnil(L);
        while (lua_next(L, 2)) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TSTRING) {
                const std::string want = lua_tostring(L, -1);
                int clip = -1;
                for (size_t k = 0; k < d->animations.size(); ++k)
                    if (d->animations[k].name == want) clip = int(k);
                if (clip < 0) return luaL_error(L, "ai.anims: the model has no clip named '%s' (see models.clips)", want.c_str());
                c.byAnim[lua_tostring(L, -2)] = clip;
            }
            lua_pop(L, 1);
        }
        m_creatureClips[inst] = std::move(c);
        return 0;
    });
}

void ScriptModule::forgetCreature(uint32_t instance) {
    m_spawnedAt.erase(instance); // (G899) a removed model's bake place and marks go with it
    m_spawnClock.erase(instance);
    m_bakedAway.erase(instance);
    m_drivenModels.erase(instance);
    for (CrowdMember& c : m_crowdMembers)
        if (c.model == instance) c.model = 0; // the agent walks on without it
    m_ai->remove(instance);
    m_creatureClips.erase(instance);
    m_creatureFacing.erase(instance);
}

void ScriptModule::stepCreatures(float dt) {
    if (m_ai->agents().empty()) return;
    m_ai->setNavMesh(m_nav && m_nav->valid() ? m_nav.get() : nullptr);
    m_ai->update(dt);
    if (auto* models = m_app->getModule<ModelModule>()) {
        for (const ai::Agent& a : m_ai->agents()) {
            if (a.actor) continue;
            auto own = std::find_if(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == a.id; });
            if (own == m_models.end()) continue;
            // Where the AI put it, turned to face where it's going, at the model's own scale.
            const glm::mat4 old = models->transform(a.id);
            const glm::vec3 scale(glm::length(glm::vec3(old[0])), glm::length(glm::vec3(old[1])), glm::length(glm::vec3(old[2])));
            // The model's own front (UAL's mannequin faces -Z, Synty +Z) turned to the AI's heading.
            auto facing = m_creatureFacing.find(a.id);
            if (facing == m_creatureFacing.end()) {
                const ModelData* d = models->model(models->instanceModel(a.id));
                const glm::vec3 forward = d ? modelForward(*d) : glm::vec3(0, 0, 1);
                facing = m_creatureFacing.emplace(a.id, std::atan2(forward.x, forward.z)).first;
            }
            glm::mat4 t = glm::translate(glm::mat4(1.0f), a.position);
            t = glm::rotate(t, glm::radians(a.yaw) - facing->second, glm::vec3(0, 1, 0));
            models->setTransform(a.id, glm::scale(t, scale));
            auto clips = m_creatureClips.find(a.id);
            if (clips == m_creatureClips.end() || clips->second.playing == a.anim) continue;
            const auto& by = clips->second.byAnim;
            // A missing clip falls back to the nearest one given: run to walk,
            // fall to jump, climb to walk, anything else to idle.
            auto pick = [&](const std::string& anim) -> int {
                const char* near = anim == "run" || anim == "climb" ? "walk" : anim == "fall" ? "jump" : "idle";
                for (const char* name : { anim.c_str(), near, anim == "fall" ? "walk" : "idle", "idle" }) {
                    auto it = by.find(name);
                    if (it != by.end()) return it->second;
                }
                return -1;
            };
            const int clip = pick(a.anim);
            if (clip >= 0) models->playAnimation(a.id, clip, a.anim != "attack" && a.anim != "jump"); // a jump and a bite play once
            clips->second.playing = a.anim;
        }
    }
    ai::fireAiEvents(*m_vm, m_ai->takeEvents());
}

std::string ScriptModule::placedKey(ModelModule::InstanceId instance) const {
    for (const ModelInstance& m : m_models)
        if (m.id == instance) return m.key;
    return {};
}

ModelModule::InstanceId ScriptModule::placedInstance(const std::string& key) const {
    for (const ModelInstance& m : m_models)
        if (m.key == key) return m.id;
    return 0;
}

std::string ScriptModule::lightKey(int slot) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.slot == slot) return p.key;
    return {};
}

int ScriptModule::lightSlot(const std::string& key) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.key == key) return p.slot;
    return -1;
}

std::vector<std::filesystem::path> ScriptModule::assetFiles(const std::string& name) const {
    std::vector<std::filesystem::path> out;
    if (!safeRelativePath(name)) return out;
    std::error_code ec;
    auto add = [&](const std::filesystem::path& file) {
        if (!std::filesystem::is_regular_file(file, ec)) return;
        const std::filesystem::path norm = std::filesystem::absolute(file, ec).lexically_normal();
        for (const std::filesystem::path& o : out)
            if (o == norm) return;
        out.push_back(norm);
    };
    if (std::filesystem::path p = m_mods.packFile(name); !p.empty()) add(p); // a pack's copy wins (ENG-G14)
    if (const std::string game = gameFolder(); !game.empty()) add(std::filesystem::path(game) / name); // "models/torch.obj"
    add(std::filesystem::path(m_dir) / name); // the scripts folder's own ("models/x.glb" next to KHY_SCRIPTS_DIR's scripts)
    if (name.rfind("scripts/", 0) == 0) add(std::filesystem::path(m_dir) / name.substr(8)); // "scripts/hlod/x.obj" when the scripts folder is elsewhere
    add(std::filesystem::path(baseDir()) / name); // the runtime folder
    return out;
}

ModelModule::ModelId ScriptModule::loadAsset(const std::string& name, std::string* why, bool twoSided) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) {
        if (why) *why = "no model module";
        return 0;
    }
    std::string err;
    // Found but nothing to draw (b40 mouse tests: a Mixamo clip dragged in placed nothing, with an empty reason).
    const auto noMesh = [&](const std::filesystem::path& file) {
        if (why) *why = file.filename().string() + " has no mesh to draw: it could not be read, or it holds only bones and moves "
                        "(an animation file, like a Mixamo clip). Pick a model, or give the animation to a character.";
    };
    // Both sides: its own copy, under its own key (the one-sided model stays as it is for everyone else).
    const auto loadFile = [&](const std::string& path, const ModelLoadOptions& opts) -> ModelModule::ModelId {
        if (!twoSided) return models->load(path, opts);
        const std::string key = path + "#twoSided";
        if (const ModelModule::ModelId had = models->find(key)) return had;
        ModelData data;
        try {
            data = loadModel(path, opts);
        } catch (const std::exception& e) {
            log::get("Scripts")->error("models.load {}: {}", name, e.what());
            return 0;
        }
        if (data.meshes.empty()) return 0;
        for (ModelMesh& m : data.meshes)
            if (!m.skinned && m.morphs.empty()) makeTwoSided(m);
        return models->add(std::move(data), key);
    };
    if (const CatalogAsset* a = catalog().findQualified(name, &err)) {
        const ModelModule::ModelId id = loadFile(a->path, packLoadOptions(catalog(), *a));
        if (!id) noMesh(a->path);
        return id;
    }
    if (!err.empty()) {
        if (why) *why = err;
        return 0;
    }
    std::filesystem::path tried;
    for (const std::filesystem::path& file : assetFiles(name)) {
        if (const ModelModule::ModelId id = loadFile(file.string(), {})) return id;
        tried = file;
    }
    // "assets/animations/...": also the engine's shared animations folders, where the player's own bodies come from
    // (PlayerBody::setBody's female mannequin). A game's menu scripts asked for the same file and got nothing, so the menu
    // room stayed male while the match was female (CB, PC check 10 Dec).
    static const std::string kAnims = "assets/animations/";
    if (tried.empty() && name.rfind(kAnims, 0) == 0 && name.find("..") == std::string::npos) {
        std::error_code ec;
        for (const std::string& root : findAssetFolders("assets/animations", { "KHY_ANIMATIONS_DIR" }, baseDir())) {
            const std::filesystem::path file = std::filesystem::path(root) / name.substr(kAnims.size());
            if (!std::filesystem::exists(file, ec)) continue;
            if (const ModelModule::ModelId id = loadFile(file.string(), {})) return id;
            tried = file;
        }
    }
    if (!tried.empty()) noMesh(tried);
    else if (why) *why = "'" + name + "' not found (not in any installed pack or the game's folder)";
    return 0;
}

bool ScriptModule::loadAssetData(const std::string& name, ModelData& out, std::string* why) {
    std::string err;
    if (const CatalogAsset* a = catalog().findQualified(name, &err)) {
        out = loadModel(a->path, packLoadOptions(catalog(), *a));
        return !out.meshes.empty();
    }
    if (!err.empty()) {
        if (why) *why = err;
        return false;
    }
    for (const std::filesystem::path& file : assetFiles(name)) {
        out = loadModel(file.string());
        if (!out.meshes.empty()) return true;
    }
    if (why) *why = "'" + name + "' not found (not in any installed pack or the game's folder)";
    return false;
}

ModelModule::InstanceId ScriptModule::addEditorModel(const std::string& key, const std::string& asset, const PlacedOverride& at, std::string* why,
                                                     ModelModule::ModelId loaded, ModelModule::InstanceId wanted) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return 0;
    ModelModule::InstanceId inst = 0;
    if (asset.rfind("prefab:", 0) == 0) { // a prefab from Assets (task 158-5): the model and its parts
        inst = spawnPrefab(asset.substr(7), composePlacement(at), "editor", why);
        if (!inst) return 0;
    } else {
        const ModelModule::ModelId model = loaded && !models->modelPath(loaded).empty() ? loaded : loadAsset(asset, why);
        if (!model) return 0;
        inst = models->spawn(model, composePlacement(at), wanted);
        if (!inst) {
            if (why) *why = "the model module refused the instance";
            return 0;
        }
    }
    models->setTint(inst, at.tint);
    models->setVisible(inst, at.visible);
    if (auto g = m_placed.groups.find(key); g != m_placed.groups.end()) models->setGroup(inst, g->second);
    if (auto nm = m_placed.names.find(key); nm != m_placed.names.end()) models->setName(inst, nm->second);
    applySurface(inst, key); // a texture chosen in the editor (task 158-7)
    m_models.push_back({ inst, "editor", key });
    m_placed.added[key] = asset;
    m_placed.models[key] = at;
    syncAssetBodies(); // its colliders stand now, not at the next update (the game may be paused: undo and redo must give back the same scene)
    if (!m_placed.ids.count(key)) { // an editor-made thing keeps its id for good (task 234), also through a delete and its undo
        const auto retired = m_retiredIds.find(key);
        m_placed.ids[key] = retired != m_retiredIds.end() ? retired->second : Uuid::make().str();
        if (retired != m_retiredIds.end()) m_retiredIds.erase(retired);
    }
    return inst;
}

void ScriptModule::removeEditorModel(const std::string& key) {
    if (const ModelModule::InstanceId inst = placedInstance(key)) {
        if (auto* models = m_app->getModule<ModelModule>()) models->remove(inst);
        std::erase_if(m_models, [&](const ModelInstance& m) { return m.key == key; });
    }
    m_placed.added.erase(key);
    m_placed.models.erase(key);
    m_placed.groups.erase(key);
    // What hung on the copy goes now, not at the next update: a paused game never gets there, and an undo that leaves a
    // collider or a prefab's parts behind is a scene with one thing more than before (undo test, seed 561314).
    reapPrefabs();
    syncAssetBodies();
    if (auto id = m_placed.ids.find(key); id != m_placed.ids.end()) {
        m_retiredIds[key] = id->second;
        m_placed.ids.erase(id);
    }
}

std::string ScriptModule::newEditorKey() const {
    int most = 0;
    for (const auto& [key, asset] : m_placed.added)
        if (isEditorKey(key)) most = std::max(most, khy::toInt(key.c_str() + 7));
    for (const ModelInstance& m : m_models)
        if (isEditorKey(m.key)) most = std::max(most, khy::toInt(m.key.c_str() + 7));
    for (const auto& [key, id] : m_retiredIds) // a removed key may come back by undo: a new model never takes it
        if (isEditorKey(key)) most = std::max(most, khy::toInt(key.c_str() + 7));
    return "editor#" + std::to_string(most + 1);
}

std::string ScriptModule::assetOf(ModelModule::InstanceId instance) {
    if (const std::string* p = prefabOf(instance)) return "prefab:" + *p; // a copy is copied as a copy (Ctrl+D)
    const std::string key = placedKey(instance);
    if (auto a = m_placed.added.find(key); a != m_placed.added.end()) return a->second;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    return models ? assetOfModel(models->instanceModel(instance)) : std::string();
}

std::string ScriptModule::assetOfModel(ModelModule::ModelId model) {
    if (auto known = m_assetKeys.find(uint32_t(model)); known != m_assetKeys.end()) return known->second;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !model) return {};
    std::string& out = m_assetKeys[uint32_t(model)]; // found once per model: a catalog has thousands of assets
    out = findAssetKey(models->modelPath(model));
    return out;
}

std::string ScriptModule::findAssetKey(const std::string& path) {
    if (path.empty()) return {};
    std::error_code ec;
    const std::filesystem::path file = std::filesystem::weakly_canonical(path, ec);
    // A pack's asset: the same file (compared in full only for the same file name: a catalog has thousands).
    const std::string fileName = std::filesystem::path(path).filename().string();
    for (const CatalogAsset& a : catalog().assets)
        if (a.path == path || (a.path.size() >= fileName.size() && a.path.compare(a.path.size() - fileName.size(), fileName.size(), fileName) == 0 &&
                               std::filesystem::weakly_canonical(a.path, ec) == file))
            return a.pack.empty() ? a.name : a.pack + "/" + a.name;
    // The same pack file in another copy of the pack: a game's C++ may load the shared copy while the project has its own
    // (R7, tools/project/isolate.py). The project's copy is the one to keep, so Ctrl+D, Ctrl+C and Save work on it (b34 undo
    // test: Showcase's plants could not be copied).
    for (const CatalogAsset& a : catalog().assets)
        if (samePackFile(path, a)) return a.pack.empty() ? a.name : a.pack + "/" + a.name;
    // Inside the game's folder (or the runtime folder): that relative path.
    for (const std::string& root : { gameFolder(), baseDir() }) {
        if (root.empty()) continue;
        const std::filesystem::path rel = std::filesystem::relative(file, std::filesystem::weakly_canonical(root, ec), ec);
        if (!ec && !rel.empty() && rel.generic_string().rfind("..", 0) != 0) return rel.generic_string(); // generic_string: native() is a wstring on Windows
    }
    return {};
}

bool ScriptModule::savePlacedOverrides(std::string* where, std::string* error) {
    const std::filesystem::path file = EditorOverrides::fileIn(editsDir());
    if (where) *where = file.string();
    std::error_code ec;
    if (m_placed.models.empty() && m_placed.lights.empty() && m_placed.groups.empty() && m_placed.names.empty() && m_placed.icons.empty() && m_placed.groupInfo.empty() && m_placed.added.empty() && m_placed.ids.empty() && m_placed.textures.empty() && m_placed.assetTextures.empty() && m_placed.paints.empty() && m_placed.assetPaints.empty() && !m_placed.hasWires && m_placed.locked.empty() && m_placed.removedBodies.empty() && m_placed.hiddenBodies.empty() && m_placed.movedBodies.empty() && m_placed.sizedBodies.empty() && m_placed.bakedModels.empty() && m_placed.bakedLights.empty() && m_placed.sceneWrecks.empty() && m_placed.materialColours.empty() && m_placed.terrain.empty() && m_placed.scene.empty() && !std::filesystem::exists(file, ec))
        return true; // nothing placed, nothing to write
    // History (task 233): the file as it is now is kept first, so a bad edit can be taken back (khy history).
    const std::filesystem::path game = projectFolder();
    std::filesystem::create_directories(file.parent_path(), ec);
    ec.clear();
    const std::string rel = std::filesystem::relative(file, game, ec).generic_string();
    if (!ec) project::snapshots::keep(game, rel, "before save");
    // A scene is open (File > Open Scene): the things placed in the editor are saved in its file, so this one keeps only
    // what scripts placed and the edits to it (ScriptEditorScenes.cpp).
    bool ok = true;
    if (!m_placed.scene.empty()) {
        std::string sceneWhere;
        ok = saveOpenScene(&sceneWhere, error);
        if (ok && where) *where = sceneWhere;
    }
    EditorOverrides shared = m_placed;
    if (!shared.scene.empty()) {
        // The scene's own things are in its file; this one keeps the things placed with no scene open (kept aside while
        // the scene is open), so going back to the game's own world finds them (closeScene).
        EditorOverrides sceneOwn;
        takeEditorKeyed(shared, sceneOwn, true);
        EditorOverrides noScene = m_noScene;
        takeEditorKeyed(noScene, shared, false);
    }
    ok = ok && shared.save(file, error);
    if (ok && !ec) {
        project::snapshots::keep(game, rel, "saved");
        project::logEvent(game, "placed.saved", { { "file", rel }, { "models", m_placed.models.size() }, { "lights", m_placed.lights.size() } });
    }
    noteDataFiles();
    return ok;
}

bool ScriptModule::rememberOpenScene(std::string* error) {
    const std::filesystem::path file = EditorOverrides::fileIn(editsDir());
    EditorOverrides onDisk;
    if (!onDisk.load(file, error)) return false;
    if (onDisk.scene == m_placed.scene) return true; // nothing to write (no file and no scene: none is made)
    onDisk.scene = m_placed.scene;
    return onDisk.save(file, error);
}

void ScriptModule::releaseScript(const std::string& source) {
    m_spawnCount.erase(source); // run again, it counts its spawns from 1
    m_modelLimit.erase(source);
    m_lightCount.erase(source);
    m_placedLights.erase(std::remove_if(m_placedLights.begin(), m_placedLights.end(), [&](const PlacedLight& p) { return p.source == source; }), m_placedLights.end());
    if (m_calls) m_calls->release(source);
    if (m_tables) m_tables->release(source);
    auto mine = [&](const std::string& s) { return s == source; };
    releaseVehicles(&source);
    // Replicated ones: gone on the clients too.
    for (const Body& b : m_bodies)
        if (mine(b.source)) unreplicate(b.netId);
    for (const Breakable& b : m_breakables)
        if (mine(b.source)) unreplicate(b.netId);
#if KHY_ENABLE_JOLT
    auto* rb = m_app->getModule<RigidBodyModule>();
    for (const Joint& j : m_joints)
        if (mine(j.source) && rb) rb->world().removeJoint(j.id);
    for (const Body& b : m_bodies)
        if (mine(b.source) && rb) rb->world().remove(b.id);
#endif
    std::erase_if(m_joints, [&](const Joint& j) { return mine(j.source); });
#if KHY_ENABLE_JOLT
    for (const Walker& w : m_walkers)
        if (mine(w.source) && rb) rb->world().removeCharacter(w.id);
#endif
    std::erase_if(m_walkers, [&](const Walker& w) { return mine(w.source); });
    m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return mine(b.source); }), m_bodies.end());

    if (auto* models = m_app->getModule<ModelModule>())
        for (const ModelInstance& m : m_models)
            if (mine(m.source)) {
                forgetCreature(m.id);
                models->remove(m.id);
            }
    m_models.erase(std::remove_if(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return mine(m.source); }), m_models.end());
    for (const CrowdMember& c : m_crowdMembers)
        if (mine(c.source) && m_crowd) m_crowd->remove(c.id);
    std::erase_if(m_crowdMembers, [&](const CrowdMember& c) { return mine(c.source); });

#if KHY_ENABLE_FEMFX
    if (auto* femfx = m_app->getModule<PhysicsModule>())
        for (const Breakable& b : m_breakables)
            if (mine(b.source)) femfx->removeObject(b.handle);
#endif
    m_breakables.erase(std::remove_if(m_breakables.begin(), m_breakables.end(), [&](const Breakable& b) { return mine(b.source); }), m_breakables.end());

    for (const ClickHandler& h : m_clickHandlers)
        if (mine(h.source)) m_vm->unref(h.ref);
    m_clickHandlers.erase(std::remove_if(m_clickHandlers.begin(), m_clickHandlers.end(), [&](const ClickHandler& h) { return mine(h.source); }), m_clickHandlers.end());
    for (const Document& d : m_documents)
        if (mine(d.source)) ui::Document(d.doc).close(); // its listeners go with it
    m_documents.erase(std::remove_if(m_documents.begin(), m_documents.end(), [&](const Document& d) { return mine(d.source); }), m_documents.end());

#if KHY_ENABLE_JOLT
    if (auto* models = m_app->getModule<ModelModule>())
        for (Scene& s : m_scenes)
            if (mine(s.source)) unloadScene(s.loaded, *models, rb ? &rb->world() : nullptr);
#endif
    m_scenes.erase(std::remove_if(m_scenes.begin(), m_scenes.end(), [&](const Scene& s) { return mine(s.source); }), m_scenes.end());
    for (SceneLoad& l : m_sceneLoads)
        if (mine(l.source)) {
            l.job->cancel();
            if (l.callback) m_vm->unref(l.callback);
        }
    m_sceneLoads.erase(std::remove_if(m_sceneLoads.begin(), m_sceneLoads.end(), [&](const SceneLoad& l) { return mine(l.source); }), m_sceneLoads.end());
    m_lights.releaseAll(m_app->lighting(), source);
    for (int ref : m_worldButtons.releaseAll(source)) m_vm->unref(ref);
    releaseThings(&source);
    {
        auto& placed = m_app->lighting().portals.portals;
        for (const Portal& p : m_portals)
            if (mine(p.source))
                placed.erase(std::remove_if(placed.begin(), placed.end(), [&](const LightPortal& l) { return l.id == p.id; }), placed.end());
        m_portals.erase(std::remove_if(m_portals.begin(), m_portals.end(), [&](const Portal& p) { return mine(p.source); }), m_portals.end());
    }
    // Its sounds stop (a short fade, no click); so does the music it started.
    if (auto* audio = m_app->getModule<AudioModule>()) {
        for (const Sound& snd : m_sounds)
            if (mine(snd.source)) audio->mixer().fade(snd.voice, 0.0f, 0.05f, true);
        if (!m_musicSource.empty() && mine(m_musicSource)) {
            audio->stopMusic(0.5f);
            m_musicSource.clear();
        }
        for (const auto& [zone, src] : m_reverbZones)
            if (mine(src)) audio->reverbZones().remove(zone);
    }
    std::erase_if(m_reverbZones, [&](const auto& z) { return mine(z.second); });
    m_sounds.erase(std::remove_if(m_sounds.begin(), m_sounds.end(), [&](const Sound& snd) { return mine(snd.source); }), m_sounds.end());
    // Its obstacles; the navmesh with the script that built it.
    if (m_nav)
        for (const NavObstacle& o : m_navObstacles)
            if (mine(o.source)) m_nav->removeObstacle(o.id);
    m_navObstacles.erase(std::remove_if(m_navObstacles.begin(), m_navObstacles.end(), [&](const NavObstacle& o) { return mine(o.source); }),
                         m_navObstacles.end());
    if (m_navDebris.on && mine(m_navDebris.source)) {
        m_navDebris.kept.clear(m_nav.get());
        m_navDebris.on = false;
        m_navDebris.source.clear();
    }
    std::erase_if(m_stuckWatches, [&](const auto& w) { return mine(w.first.substr(0, w.first.find('\n'))); });
    if (m_nav && mine(m_navSource)) {
        m_navDebris.kept.clear(nullptr);
        m_nav.reset();
        m_ai->setNavMesh(nullptr);
        m_navObstacles.clear();
        m_navSource.clear();
    }
    if (source == m_directorOwner) { // its cutscene ends: back to gameplay, quickly
        m_director.release(0.3f);
        m_directorOwner.clear();
    }
    // Its effects stop emitting; what is already in the air finishes.
    for (ScriptFx::EmitterId id : m_fx.releaseAll(source))
        if (m_fxLibrary) m_fxLibrary->stop(id);
}

void ScriptModule::releaseAll() {
    std::vector<std::string> sources;
    auto add = [&](const std::string& s) {
        if (std::find(sources.begin(), sources.end(), s) == sources.end()) sources.push_back(s);
    };
    for (const Body& b : m_bodies) add(b.source);
    for (const ModelInstance& m : m_models) add(m.source);
    for (const Breakable& b : m_breakables) add(b.source);
    for (const Document& d : m_documents) add(d.source);
    for (const ClickHandler& h : m_clickHandlers) add(h.source);
    for (const Scene& s : m_scenes) add(s.source);
    for (const Sound& s : m_sounds) add(s.source);
    if (!m_musicSource.empty()) add(m_musicSource);
    for (const NavObstacle& o : m_navObstacles) add(o.source);
    if (!m_navSource.empty()) add(m_navSource);
    for (const std::string& s : sources) releaseScript(s);
    releaseVehicles(nullptr);
    m_lights.clear(m_app->lighting());
    for (int ref : m_worldButtons.clear()) m_vm->unref(ref);
    releaseThings(nullptr);
    m_placedLights.clear();
    m_lightCount.clear();
    m_spawnCount.clear();
    m_playClock = 0.0; // what the scripts spawn next is the level again (spawnedInPlay)
    m_modelLimit.clear();
    m_fx.clear();
    if (m_fxLibrary) m_fxLibrary->stopAll();
}

std::filesystem::path ScriptModule::sceneFile(const std::string& name) const {
    // The first scenes folder that has it: the game's own, then the shared one.
    std::error_code ec;
    // A pack's assets/scenes/ first (ENG-G14), as .json, .yml or .yaml.
    for (const char* ext : { ".scene.json", ".scene.yml", ".scene.yaml" })
        if (std::filesystem::path file = m_mods.packFile("scenes/" + name + ext); !file.empty()) return file;
    for (const std::string& dir : sceneFolders()) {
        std::filesystem::path file = datafile::resolve(std::filesystem::path(dir) / (name + ".scene.json"));
        if (std::filesystem::is_regular_file(file, ec)) return file;
    }
    return {};
}

void ScriptModule::pumpSceneLoads() {
    ++m_sceneFrame;
#if KHY_ENABLE_JOLT
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || m_sceneLoads.empty()) return;
    // Deterministic: every load whose frame has come, in the order asked, waiting if the worker is behind. Otherwise
    // the oldest that is ready, one a frame (the GPU upload is the main thread's share of the work).
    std::vector<SceneLoad> ready;
    for (auto it = m_sceneLoads.begin(); it != m_sceneLoads.end();) {
        const bool due = deterministicLoads ? m_sceneFrame >= it->askedAt + static_cast<uint64_t>(std::max(1, sceneLoadFrames))
                                            : it->job->done() && m_sceneFrame > it->askedAt && ready.empty();
        if (!due) {
            ++it;
            continue;
        }
        it->job->wait();
        ready.push_back(std::move(*it));
        it = m_sceneLoads.erase(it);
    }
    auto* rbm = m_app->getModule<RigidBodyModule>();
    for (SceneLoad& l : ready) {
        PreparedScene prepared = l.job->cancelled() ? PreparedScene{} : l.job->take();
        if (l.job->cancelled()) prepared.error = "the load was stopped";
        int id = 0;
        size_t missing = 0;
        if (prepared.error.empty()) {
            size_t mine = 0;
            for (const Scene& s : m_scenes) mine += s.source == l.source;
            if (mine >= maxScenesPerScript) prepared.error = "this script already has " + std::to_string(maxScenesPerScript) + " scenes loaded (maxScenesPerScript)";
        }
        if (prepared.error.empty()) {
            Scene s{ m_nextId++, finishScene(prepared, catalog(), *models, rbm ? &rbm->world() : nullptr, l.origin), l.source,
                     l.origin + prepared.file.spawn, prepared.file.spawnYaw };
            missing = s.loaded.missing.size();
            id = s.id;
            m_scenes.push_back(std::move(s));
            if (missing) log(l.source, "scene '" + l.name + "': " + std::to_string(missing) + " asset(s) not installed, left out");
        }
        if (!l.callback) continue;
        const int ref = l.callback;
        m_vm->callRef(ref, l.source, [&](lua_State* L) {
            if (id) {
                lua_pushinteger(L, id);
                lua_pushinteger(L, lua_Integer(missing));
            } else {
                lua_pushnil(L);
                lua_pushstring(L, prepared.error.c_str());
            }
            return 2;
        });
        m_vm->unref(ref);
    }
#endif
}

} // namespace khy
