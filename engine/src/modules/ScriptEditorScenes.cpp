// Scenes made in the editor (Kees 2026-11-25: "can we save multiple scenes in a 'scenes' folder and switch between them
// seamlessly"). What is placed in the editor ("editor#N" keys) belongs to the open scene and is saved in
// <project>/scenes/<name>.scene.json, in the khy.scene format scene.load reads too (khy/SceneFile.h). What scripts place,
// and the edits to it, stays in editor_placed.json: the scripts run in every scene. Opening another scene takes the open
// one's things away and places the next one's; scene.switch does the same from Lua, between frames, and moves the player
// to the scene's spawn point. Like Unity's scenes and Godot's scene files, minus the scripts, which stay the game's.
//
// Learned from, written anew (nothing copied): Godot's scene files and SceneTree.change_scene_to_file
// (https://docs.godotengine.org, "Change scenes manually") and Unity's SceneManager.LoadScene (https://docs.unity3d.com).
#include "khy/Parse.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/ProjectHistory.h"
#include "khy/ScriptTerrain.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWater.h"
#include "khy/Spline.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#endif

#include <glm/gtc/quaternion.hpp>
#include <lua.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy {

namespace {

// An editor asset ("POLYGON_Town/SM_Prop_Crate_01", "assets/models/crate.glb", "prefab:crate") as a scene object's asset
// and pack, so scene.load finds a pack's model by its name the way it always has.
void splitAsset(const std::string& asset, SceneObject& o) {
    const size_t slash = asset.find('/');
    const bool file = asset.find('.') != std::string::npos;
    if (asset.rfind("prefab:", 0) == 0 || file || slash == std::string::npos) {
        o.asset = asset;
        return;
    }
    o.pack = asset.substr(0, slash);
    o.asset = asset.substr(slash + 1);
}

std::string joinAsset(const SceneObject& o) { return o.pack.empty() ? o.asset : o.pack + "/" + o.asset; }

int keyNumber(const std::string& key) { return khy::toInt(key.c_str() + 7); } // "editor#12" -> 12

} // namespace

bool ScriptModule::validSceneName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; });
}

std::filesystem::path ScriptModule::sceneFileOf(const std::string& name) const {
    return std::filesystem::path(projectFolder()) / "scenes" / (name + ".scene.json");
}

std::vector<std::string> ScriptModule::projectScenes() const {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(projectFolder()) / "scenes", ec)) {
        const std::string file = e.path().filename().string();
        constexpr const char* kTail = ".scene.json";
        if (file.size() > 11 && file.compare(file.size() - 11, 11, kTail) == 0) out.push_back(file.substr(0, file.size() - 11));
    }
    std::sort(out.begin(), out.end());
    return out;
}

void ScriptModule::takeEditorKeyed(EditorOverrides& from, EditorOverrides& to, bool erase) {
    auto part = [&](auto& a, auto& b) {
        for (auto it = a.begin(); it != a.end();) {
            if (it->first.rfind("editor#", 0) == 0) {
                b[it->first] = it->second;
                if (erase) {
                    it = a.erase(it);
                    continue;
                }
            }
            ++it;
        }
    };
    part(from.added, to.added);
    part(from.models, to.models);
    part(from.groups, to.groups);
    part(from.names, to.names);
    part(from.ids, to.ids);
    part(from.textures, to.textures);
    part(from.paints, to.paints);
    part(from.materialColours, to.materialColours);
    part(from.icons, to.icons);
    for (auto it = from.locked.begin(); it != from.locked.end();) {
        if (it->rfind("editor#", 0) == 0) {
            to.locked.insert(*it);
            if (erase) {
                it = from.locked.erase(it);
                continue;
            }
        }
        ++it;
    }
}

// ---------------------------------------------------------------- G781 step 4: the scene's streams

size_t ScriptModule::setPathWater(const std::vector<NamedSpline>& paths) {
    if (!m_water) return 0;
    m_water->release(kPathWaterOwner);
    size_t made = 0;
    for (const NamedSpline& p : paths) {
        if (!p.spline.isStream() || p.spline.segments() == 0) continue;
        const std::vector<glm::vec3> line = splineWaterLine(p.spline);
        if (m_water->addRiver(line, std::max(p.spline.widest(), 0.5f), ScriptWater::kRiverFlow, kPathWaterOwner)) ++made;
        else log::get("Scripts")->warn("stream {}: no water (at most {} lakes and rivers)", p.name, ScriptWater::kMaxLakes);
    }
    return made;
}

void ScriptModule::loadPathWater() {
    std::vector<NamedSpline> paths;
    std::string why;
    if (!loadScenePaths(scenePathsFile(projectFolder(), m_placed.scene), paths, &why)) {
        log::get("Scripts")->warn("the scene's streams not made: {}", why);
        return;
    }
    if (const size_t made = setPathWater(paths)) log::get("Scripts")->info("{} stream(s) of the scene's paths filled with water", made);
}

size_t ScriptModule::takeOutEditorThings() {
    std::vector<std::string> keys;
    for (const auto& [key, asset] : m_placed.added)
        if (isEditorKey(key)) keys.push_back(key);
    for (const std::string& key : keys) removeEditorModel(key);
    EditorOverrides gone;
    takeEditorKeyed(m_placed, gone, true);
    return keys.size();
}

size_t ScriptModule::placeEditorThings(const EditorOverrides& from, const char* where) {
    EditorOverrides back = from; // a copy: addEditorModel writes to m_placed
    takeEditorKeyed(back, m_placed, false);
    size_t placed = 0;
    for (const auto& [key, asset] : back.added) {
        const auto at = back.models.find(key);
        std::string addWhy;
        if (addEditorModel(key, asset, at != back.models.end() ? at->second : PlacedOverride{}, &addWhy)) ++placed;
        else log::get("Scripts")->warn("{}: {} ({}) not placed: {}", where, key, asset, addWhy);
    }
    return placed;
}

void ScriptModule::keepSceneAside(bool on) {
    m_keepSceneAside = on;
    m_asideScene.reset();
}

bool ScriptModule::bringSceneBack() {
    m_keepSceneAside = false;
    if (!m_asideScene) return false;
    const std::unique_ptr<AsideScene> kept = std::move(m_asideScene);
    takeOutEditorThings();
    m_placed.scene = kept->things.scene;
    m_sceneRest = kept->rest;
    m_noScene = kept->noScene;
    m_editorKeysNoScene = kept->noSceneKeys;
    const size_t placed = placeEditorThings(kept->things, "the scene from before Play");
    loadPathWater();
    log::get("Scripts")->info("scene {} is back as it stood at the switch: {} thing(s)", m_placed.scene.empty() ? "(none open)" : m_placed.scene, placed);
    if (!m_placed.scene.empty()) sceneOpened(kept->rest);
    return true;
}

bool ScriptModule::closeScene(std::string* why) {
    (void)why;
    if (m_placed.scene.empty()) return true;
    takeOutEditorThings(); // the scene's things go (as when another opens)...
    const std::string was = m_placed.scene;
    m_placed.scene.clear();
    m_sceneRest = SceneFile{};
    // ... and the ones placed with no scene open come back, where they stood.
    const size_t placed = placeEditorThings(m_noScene, "the game's own world");
    m_editorKeysNoScene = true;
    loadPathWater();
    log::get("Scripts")->info("scene {} closed: back in the game's own world, {} thing(s) placed with no scene open", was, placed);
    return true;
}

bool ScriptModule::openScene(const std::string& name, std::string* why) {
    if (!validSceneName(name)) {
        if (why) *why = "\"" + name + "\" is not a scene name (letters, digits, _ and -)";
        return false;
    }
    const std::filesystem::path file = sceneFileOf(name);
    SceneFile sf;
    try {
        sf = SceneFile::load(file.string());
    } catch (const std::exception& e) {
        if (why) *why = e.what();
        return false;
    }
    // The things placed with no scene open stay saved in editor_placed.json, kept aside while this scene is open (usability
    // check 19 Dec: opening or saving a scene had moved the game's own placements out of that file).
    if (m_placed.scene.empty() || m_editorKeysNoScene) {
        m_noScene = EditorOverrides{};
        takeEditorKeyed(m_placed, m_noScene, false);
    }
    m_editorKeysNoScene = false;
    // The open scene's things go, with what the editor kept for them.
    std::vector<std::string> keys;
    for (const auto& [key, asset] : m_placed.added)
        if (isEditorKey(key)) keys.push_back(key);
    for (const std::string& key : keys) {
        removeEditorModel(key);
        m_placed.names.erase(key);
        m_placed.textures.erase(key);
        m_placed.paints.erase(key);
        m_placed.materialColours.erase(key);
        m_placed.locked.erase(key);
        m_placed.icons.erase(key);
    }
    m_placed.scene = name;
    m_sceneRest = sf;
    m_sceneRest.objects.clear();
    size_t missing = 0;
    for (const SceneObject& o : sf.objects) {
        const std::string key = newEditorKey();
        if (!o.id.empty()) m_placed.ids[key] = o.id;
        if (!o.label.empty()) m_placed.names[key] = o.label;
        if (!o.group.empty()) m_placed.groups[key] = o.group;
        // Its texture (G899: a road tile moved in from a script keeps its road picture): a path as Save Scene writes it,
        // or a variant's file name in its pack (the sandbox's scenes).
        if (!o.texture.empty())
            m_placed.textures[key] = o.texture.find('/') != std::string::npos || o.pack.empty() ? o.texture : o.pack + "/Textures/" + o.texture;
        if (!o.colours.empty()) m_placed.materialColours[key] = o.colours; // models.color's colours, kept with the scene
        if (!o.paint.empty()) m_placed.paints[key] = o.paint;
        PlacedOverride at;
        at.position = o.position;
        at.yawDegrees = o.yaw;
        at.pitchDegrees = o.pitch;
        at.rollDegrees = o.roll;
        at.scale = o.scale;
        at.tint = o.tint;
        at.visible = !o.hidden;
        std::string addWhy;
        if (!addEditorModel(key, joinAsset(o), at, &addWhy)) {
            ++missing;
            m_placed.ids.erase(key);
            m_placed.names.erase(key);
            m_placed.groups.erase(key);
            m_placed.textures.erase(key);
            m_placed.materialColours.erase(key);
            m_placed.paints.erase(key);
            m_sceneRest.objects.push_back(o); // kept in the file: a save never drops what this PC could not show
            log::get("Scripts")->warn("scene {}: {} not placed: {}", name, joinAsset(o), addWhy);
        }
    }
    log::get("Scripts")->info("scene {} opened: {} thing(s){}", name, sf.objects.size() - missing,
                            missing ? ", " + std::to_string(missing) + " not placed (assets not installed)" : std::string());
    loadPathWater();
    sceneOpened(sf);
    return true;
}

void ScriptModule::sceneOpened(const SceneFile& file) {
    if (!m_vm) return;
    // The player to the scene's start, when the game has one that can be moved (the starter kits' player.teleport).
    char move[192];
    std::snprintf(move, sizeof move, "if player and player.teleport then player.teleport(Vec(%.4f, %.4f, %.4f)) end", double(file.spawn.x),
                  double(file.spawn.y), double(file.spawn.z));
    m_vm->runString(move, "scene.switch");
    const std::string name = m_placed.scene;
    const glm::vec3 spawn = file.spawn;
    const float yaw = file.spawnYaw;
    m_vm->callHookWith("SceneChanged", [&](lua_State* L) {
        lua_pushstring(L, name.c_str());
        ScriptVM::pushVec3(L, spawn);
        lua_pushnumber(L, static_cast<lua_Number>(yaw));
        return 3;
    });
}

bool ScriptModule::saveOpenScene(std::string* where, std::string* why) {
    if (m_placed.scene.empty()) {
        if (why) *why = "no scene is open";
        return false;
    }
    const std::filesystem::path file = sceneFileOf(m_placed.scene);
    if (where) *where = file.string();
    SceneFile sf = m_sceneRest;
    if (sf.name.empty()) sf.name = m_placed.scene;
    std::vector<std::string> keys;
    for (const auto& [key, asset] : m_placed.added)
        if (isEditorKey(key)) keys.push_back(key);
    std::sort(keys.begin(), keys.end(), [](const std::string& a, const std::string& b) { return keyNumber(a) < keyNumber(b); });
    std::vector<SceneObject> placed;
    for (const std::string& key : keys) {
        SceneObject o;
        splitAsset(m_placed.added.at(key), o);
        const auto at = m_placed.models.find(key);
        const PlacedOverride p = at != m_placed.models.end() ? at->second : PlacedOverride{};
        o.position = p.position;
        o.yaw = p.yawDegrees;
        o.pitch = p.pitchDegrees;
        o.roll = p.rollDegrees;
        o.scale = p.scale;
        o.tint = p.tint;
        o.hidden = !p.visible;
        o.pivot = true;                               // the editor places by the model's own origin
        o.collision = SceneObject::Collision::None;   // its colliders come from its prefab, as in the editor
        if (auto id = m_placed.ids.find(key); id != m_placed.ids.end()) o.id = id->second;
        if (auto n = m_placed.names.find(key); n != m_placed.names.end()) o.label = n->second;
        if (auto g = m_placed.groups.find(key); g != m_placed.groups.end()) o.group = g->second;
        if (auto t = m_placed.textures.find(key); t != m_placed.textures.end()) o.texture = t->second; // kept with the scene (G899)
        if (auto c = m_placed.materialColours.find(key); c != m_placed.materialColours.end()) o.colours = c->second;
        if (auto pHere = m_placed.paints.find(key); pHere != m_placed.paints.end()) o.paint = pHere->second;
        placed.push_back(std::move(o));
    }
    sf.objects.insert(sf.objects.begin(), placed.begin(), placed.end());
    std::error_code ec;
    const std::filesystem::path game = projectFolder();
    const std::string rel = std::filesystem::relative(file, game, ec).generic_string();
    if (!ec && std::filesystem::exists(file, ec)) project::snapshots::keep(game, rel, "before save");
    try {
        std::filesystem::create_directories(file.parent_path(), ec);
        sf.save(file.string());
    } catch (const std::exception& e) {
        if (why) *why = e.what();
        return false;
    }
    if (!ec) project::snapshots::keep(game, rel, "saved");
    return true;
}

bool ScriptModule::newScene(const std::string& name, std::string* why) {
    if (!validSceneName(name)) {
        if (why) *why = "\"" + name + "\" is not a scene name: use letters, digits, _ and -";
        return false;
    }
    const std::filesystem::path file = sceneFileOf(name);
    std::error_code ec;
    if (std::filesystem::exists(file, ec)) {
        if (why) *why = "scenes/" + name + ".scene.json is already there: pick another name, or open it";
        return false;
    }
    SceneFile empty;
    empty.name = name;
    try {
        std::filesystem::create_directories(file.parent_path(), ec);
        empty.save(file.string());
    } catch (const std::exception& e) {
        if (why) *why = e.what();
        return false;
    }
    return openScene(name, why);
}

bool ScriptModule::saveSceneAs(const std::string& name, std::string* where, std::string* why) {
    if (!validSceneName(name)) {
        if (why) *why = "\"" + name + "\" is not a scene name: use letters, digits, _ and -";
        return false;
    }
    const std::string before = m_placed.scene;
    // From the game's own world: its placed things become the new scene's too (copies), and stay the world's own.
    const bool wasNoScene = m_editorKeysNoScene;
    if (before.empty() || m_editorKeysNoScene) {
        m_noScene = EditorOverrides{};
        takeEditorKeyed(m_placed, m_noScene, false);
    }
    m_editorKeysNoScene = false;
    m_placed.scene = name;
    if (!m_sceneRest.name.empty() && m_sceneRest.name == before) m_sceneRest.name = name;
    if (!saveOpenScene(where, why)) {
        m_placed.scene = before;
        m_editorKeysNoScene = wasNoScene;
        return false;
    }
    std::string w2, e2;
    if (!savePlacedOverrides(&w2, &e2)) log::get("Scripts")->warn("scene {} saved, editor_placed.json not: {}", name, e2);
    return true;
}

// ---------------------------------------------------------------- G899: a script's level content moved into the scene

std::string ScriptModule::bakedModelKey(const std::string& script, const std::string& modelFile, const glm::vec3& spawnedAt) {
    std::string key = script + " " + modelFile + "@";
    for (int i = 0; i < 3; ++i) key += std::to_string(std::lround(spawnedAt[i] * 100.0f)) + (i < 2 ? "," : "");
    return key; // "town1.lua SM_Env_Road_01.fbx@12034,2,-5310"
}

std::string ScriptModule::bakeKeyOf(ModelModule::InstanceId instance) const {
    for (const ModelInstance& m : m_models)
        if (m.id == instance) return bakeKeyOf(m);
    return {};
}

std::string ScriptModule::bakeKeyOf(const ModelInstance& m) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const auto at = m_spawnedAt.find(m.id);
    if (!models || at == m_spawnedAt.end() || m.source == "editor") return {};
    return bakedModelKey(std::filesystem::path(m.source).filename().string(),
                         std::filesystem::path(models->modelPath(models->instanceModel(m.id))).filename().string(), at->second);
}

void ScriptModule::setModelsBaked(const std::set<std::string>& keys, bool on) {
    if (keys.empty()) return;
    for (const std::string& key : keys) {
        if (on) m_placed.bakedModels.insert(key);
        else m_placed.bakedModels.erase(key);
    }
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    for (const ModelInstance& m : m_models) { // one pass, however many keys (a town's thousand road tiles)
        if (!keys.count(bakeKeyOf(m))) continue;
        if (on) {
            m_bakedAway.insert(m.id);
            models->setVisible(m.id, false);
        } else {
            m_bakedAway.erase(m.id);
            const auto edit = m_placed.models.find(m.key);
            models->setVisible(m.id, edit == m_placed.models.end() || edit->second.visible);
        }
    }
    m_assetBodiesCopies = SIZE_MAX; // its asset colliders (interactions.json "body" shapes) go or come back at once
    syncAssetBodies();
}

bool ScriptModule::liesFlatOn(const glm::vec3& centre, const glm::quat& turn, const glm::vec3& half, const glm::vec3& lo, const glm::vec3& hi) {
    if ((turn * glm::vec3(0.0f, 1.0f, 0.0f)).y < 0.999f) return false; // tilted: no flat top to lie on
    if (hi.y - lo.y > kDressingTall) return false;
    const float top = centre.y + half.y;
    if (lo.y < top - 0.1f || lo.y > top + 0.1f) return false; // a road tile sits a few cm over its box (KD TILE_LIFT 0.03)
    const glm::vec3 middle = glm::inverse(turn) * ((lo + hi) * 0.5f - centre);
    return std::abs(middle.x) <= half.x + 0.05f && std::abs(middle.z) <= half.z + 0.05f;
}

std::vector<ModelModule::InstanceId> ScriptModule::bodyDressing(uint32_t body) const {
    std::vector<ModelModule::InstanceId> out;
#if KHY_ENABLE_JOLT
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!rbm || !models || body == 0) return out;
    std::vector<RigidWorld::BodyBox> boxes;
    rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
    const auto box = std::find_if(boxes.begin(), boxes.end(), [body](const RigidWorld::BodyBox& b) { return b.id == body; });
    if (box == boxes.end() || box->motion != RigidWorld::Motion::Static) return out;
    float covered = 0.0f;
    for (const ModelInstance& m : m_models) {
        if (m.source == "editor" || m_bakedAway.count(m.id)) continue; // the editor's own copies are things of their own
        glm::vec3 lo, hi;
        if (!models->instanceBounds(m.id, lo, hi) || !liesFlatOn(box->center, box->rotation, box->halfExtents, lo, hi)) continue;
        out.push_back(m.id);
        covered += (hi.x - lo.x) * (hi.z - lo.z);
    }
    const float topArea = 4.0f * box->halfExtents.x * box->halfExtents.z;
    if (topArea <= 0.0f || covered < 0.5f * topArea) out.clear(); // a few things on a big box: not its look
#else
    (void)body;
#endif
    return out;
}

uint32_t ScriptModule::dressedBody(ModelModule::InstanceId instance) const {
#if KHY_ENABLE_JOLT
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    glm::vec3 lo, hi;
    if (!rbm || !models || m_bakedAway.count(instance) || !models->instanceBounds(instance, lo, hi)) return 0;
    std::vector<RigidWorld::BodyBox> near;
    rbm->world().bodiesInBox(lo - glm::vec3(0.2f), hi + glm::vec3(0.2f), near);
    for (const RigidWorld::BodyBox& b : near) {
        if (b.motion != RigidWorld::Motion::Static || !liesFlatOn(b.center, b.rotation, b.halfExtents, lo, hi)) continue;
        const std::vector<ModelModule::InstanceId> dressing = bodyDressing(b.id);
        if (std::find(dressing.begin(), dressing.end(), instance) != dressing.end()) return b.id;
    }
#else
    (void)instance;
#endif
    return 0;
}

std::string ScriptModule::bakedLightKey(const std::string& script, const glm::vec3& placedAt) {
    std::string key = script + " light@";
    for (int i = 0; i < 3; ++i) key += std::to_string(std::lround(placedAt[i] * 100.0f)) + (i < 2 ? "," : "");
    return key; // "town1.lua light@120,410,-50"
}

std::string ScriptModule::lightBakeKey(int slot) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.slot == slot) return bakedLightKey(std::filesystem::path(p.source).filename().string(), p.at);
    return {};
}

bool ScriptModule::remakeTerrain(std::string* why) {
    const std::string owner = m_terrain && m_terrain->terrain() ? m_terrain->owner() : std::string();
    if (owner.empty()) {
        if (why) *why = "no script made a terrain";
        return false;
    }
    // Unloading the owner releases its land (onUnload); running it again makes it with the editor's settings.
    const bool ok = m_vm && reloadKeepingStrokes(owner);
    for (ScriptFile& f : m_files)
        if (f.path == owner) f.ok = ok;
    if (!ok && why) *why = "could not run " + owner + " again (see the error above)";
    m_drawListsStale = true; // a paused editor draws the new land at once
    return ok;
}

std::string ScriptModule::lightGroup(int slot) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.slot == slot) {
            if (const auto g = m_placed.groups.find(p.key); g != m_placed.groups.end()) return g->second;
            return p.group;
        }
    return {};
}

bool ScriptModule::lightBakedAway(int slot) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.slot == slot) return p.baked;
    return false;
}

bool ScriptModule::lightDriven(int slot) const {
    for (const PlacedLight& p : m_placedLights)
        if (p.slot == slot) return p.driven;
    return false;
}

void ScriptModule::setLightsBaked(const std::set<std::string>& keys, bool on) {
    if (keys.empty()) return;
    for (const std::string& key : keys) {
        if (on) m_placed.bakedLights.insert(key);
        else m_placed.bakedLights.erase(key);
    }
    if (!m_app) return;
    for (PlacedLight& p : m_placedLights) {
        if (!keys.count(bakedLightKey(std::filesystem::path(p.source).filename().string(), p.at))) continue;
        p.baked = on;
        const auto edit = m_placed.lights.find(p.key);
        m_app->lighting().at(p.slot).enabled = !on && (edit == m_placed.lights.end() || edit->second.visible);
    }
}

void ScriptModule::setBodiesRemoved(const std::vector<std::string>& keys, bool on) {
    if (keys.empty()) return;
    if (on) {
        m_placed.removedBodies.insert(keys.begin(), keys.end());
        takeOutRemovedBodies(); // one pass over the bodies for them all
        return;
    }
    for (const std::string& key : keys) setBodyRemoved(key, false);
}

void ScriptModule::giveSurfaceTo(ModelModule::InstanceId from, const std::string& key) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || key.empty()) return;
    const std::string was = placedKey(from);
    if (auto t = m_placed.textures.find(was); !was.empty() && t != m_placed.textures.end()) m_placed.textures[key] = t->second;
    else if (const std::string file = models->textureOverride(from); !file.empty()) m_placed.textures[key] = storedTexturePath(file);
    if (auto p = m_placed.paints.find(was); !was.empty() && p != m_placed.paints.end()) m_placed.paints[key] = p->second;
    // models.color's own colours (live, so a script's colour counts as much as one kept for its key)
    std::map<int, glm::vec3> colours;
    if (const ModelData* d = models->model(models->instanceModel(from)))
        for (size_t i = 0; i < d->materials.size(); ++i)
            if (const std::optional<glm::vec3> c = models->materialColor(from, int(i))) colours[int(i)] = *c;
    if (colours.empty()) m_placed.materialColours.erase(key);
    else m_placed.materialColours[key] = std::move(colours);
}

namespace {
// The script bodies standing still in the physics now (static, in the world).
std::unordered_set<uint32_t> staticBodies(Application* app) {
    std::unordered_set<uint32_t> out;
#if KHY_ENABLE_JOLT
    if (auto* rbm = app ? app->getModule<RigidBodyModule>() : nullptr) {
        std::vector<RigidWorld::BodyBox> boxes;
        rbm->world().bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
        for (const RigidWorld::BodyBox& b : boxes)
            if (b.motion == RigidWorld::Motion::Static) out.insert(b.id);
    }
#else
    (void)app;
#endif
    return out;
}
} // namespace

ScriptModule::ScriptContent ScriptModule::scriptContent(const std::string& file) const {
    ScriptContent out;
    auto mine = [&file](const std::string& source) { return !file.empty() && std::filesystem::path(source).filename().string() == file; };
    for (const ModelInstance& m : m_models)
        if (m.source != "editor" && mine(m.source) && !m_bakedAway.count(m.id)) out.models.push_back(m.id);
    const std::unordered_set<uint32_t> still = staticBodies(m_app);
    for (const Body& b : m_bodies)
        if (mine(b.source) && still.count(b.id) && !bodyTakenOut(b.id)) out.bodies.push_back(b.id);
    for (const PlacedLight& p : m_placedLights)
        if (mine(p.source) && !p.baked) out.lights.push_back(p.slot);
    return out;
}

std::vector<std::pair<std::string, size_t>> ScriptModule::scriptsWithContent() const {
    std::map<std::string, size_t> count;
    for (const ModelInstance& m : m_models)
        if (m.source != "editor" && !m_bakedAway.count(m.id)) ++count[std::filesystem::path(m.source).filename().string()];
    const std::unordered_set<uint32_t> still = staticBodies(m_app);
    for (const Body& b : m_bodies)
        if (still.count(b.id) && !bodyTakenOut(b.id)) ++count[std::filesystem::path(b.source).filename().string()];
    for (const PlacedLight& p : m_placedLights)
        if (!p.baked) ++count[std::filesystem::path(p.source).filename().string()];
    count.erase("");
    return { count.begin(), count.end() };
}

void ScriptModule::runSceneSwitch() {
    if (m_pendingScene.empty()) return;
    const std::string name = std::move(m_pendingScene);
    m_pendingScene.clear();
    if (m_keepSceneAside && !m_asideScene) {
        m_asideScene = std::make_unique<AsideScene>();
        takeEditorKeyed(m_placed, m_asideScene->things, false);
        m_asideScene->things.scene = m_placed.scene;
        m_asideScene->noScene = m_noScene;
        m_asideScene->rest = m_sceneRest;
        m_asideScene->noSceneKeys = m_editorKeysNoScene;
    } else if (!m_asideScene && sceneSwitchAsk && sceneSwitchAsk(name)) {
        return;
    }
    std::string why;
    if (!openScene(name, &why)) log::get("Scripts")->error("scene.switch(\"{}\"): {}", name, why);
}

} // namespace khy
