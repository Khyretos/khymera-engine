// Scenes made in the editor (Kees 2026-11-25: "can we save multiple scenes in a 'scenes' folder and switch between them
// seamlessly"). What is placed in the editor ("editor#N" keys) belongs to the open scene and is saved in
// <project>/scenes/<name>.scene.json, in the khy.scene format scene.load reads too (khy/SceneFile.h). What scripts place,
// and the edits to it, stays in editor_placed.json: the scripts run in every scene. Opening another scene takes the open
// one's things away and places the next one's; scene.switch does the same from Lua, between frames, and moves the player
// to the scene's spawn point. Like Unity's scenes and Godot's scene files, minus the scripts, which stay the game's.
//
// Learned from, written anew (nothing copied): Godot's scene files and SceneTree.change_scene_to_file
// (https://docs.godotengine.org, "Change scenes manually") and Unity's SceneManager.LoadScene (https://docs.unity3d.com).
#include "khy/modules/ScriptModule.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/ProjectHistory.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <string>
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

int keyNumber(const std::string& key) { return std::atoi(key.c_str() + 7); } // "editor#12" -> 12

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
    // The open scene's things go, with what the editor kept for them.
    std::vector<std::string> keys;
    for (const auto& [key, asset] : m_placed.added)
        if (isEditorKey(key)) keys.push_back(key);
    for (const std::string& key : keys) {
        removeEditorModel(key);
        m_placed.names.erase(key);
        m_placed.textures.erase(key);
        m_placed.paints.erase(key);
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
        PlacedOverride at;
        at.position = o.position;
        at.yawDegrees = o.yaw;
        at.scale = o.scale;
        at.tint = o.tint;
        at.visible = !o.hidden;
        std::string addWhy;
        if (!addEditorModel(key, joinAsset(o), at, &addWhy)) {
            ++missing;
            m_placed.ids.erase(key);
            m_placed.names.erase(key);
            m_placed.groups.erase(key);
            m_sceneRest.objects.push_back(o); // kept in the file: a save never drops what this PC could not show
            log::get("Scripts")->warn("scene {}: {} not placed: {}", name, joinAsset(o), addWhy);
        }
    }
    log::get("Scripts")->info("scene {} opened: {} thing(s){}", name, sf.objects.size() - missing,
                            missing ? ", " + std::to_string(missing) + " not placed (assets not installed)" : std::string());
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
        o.scale = p.scale;
        o.tint = p.tint;
        o.hidden = !p.visible;
        o.pivot = true;                               // the editor places by the model's own origin
        o.collision = SceneObject::Collision::None;   // its colliders come from its prefab, as in the editor
        if (auto id = m_placed.ids.find(key); id != m_placed.ids.end()) o.id = id->second;
        if (auto n = m_placed.names.find(key); n != m_placed.names.end()) o.label = n->second;
        if (auto g = m_placed.groups.find(key); g != m_placed.groups.end()) o.group = g->second;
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
    m_placed.scene = name;
    if (!m_sceneRest.name.empty() && m_sceneRest.name == before) m_sceneRest.name = name;
    if (!saveOpenScene(where, why)) {
        m_placed.scene = before;
        return false;
    }
    std::string w2, e2;
    if (!savePlacedOverrides(&w2, &e2)) log::get("Scripts")->warn("scene {} saved, editor_placed.json not: {}", name, e2);
    return true;
}

void ScriptModule::runSceneSwitch() {
    if (m_pendingScene.empty()) return;
    const std::string name = std::move(m_pendingScene);
    m_pendingScene.clear();
    std::string why;
    if (!openScene(name, &why)) log::get("Scripts")->error("scene.switch(\"{}\"): {}", name, why);
}

} // namespace khy
