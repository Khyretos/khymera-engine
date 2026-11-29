// Nesting and scene cameras for placed models (E9 and E10 of Kees's b68 editor review).
// - Nesting: any placed model can hang under any other, any depth, as in Godot's scene tree. A child keeps its own place
//   (editor_placed.json holds where each one is in the world) and follows when its parent moves: the editor's moves and a
//   script's models.move / models.aim carry the whole branch by the same change.
// - Scene cameras: one placed model (+ Add > Camera makes one) is the camera the game looks from, like Godot's
//   Camera3D.current or Unity's main camera. Its place, turn, pitch and field of view are edited like any node's.
//
// Learned from (ideas only, no code copied): Godot's Node3D parenting and Camera3D.current
// (https://docs.godotengine.org/en/stable/classes/class_node3d.html, https://docs.godotengine.org/en/stable/classes/class_camera3d.html)
// and Unity's Transform.SetParent (https://docs.unity3d.com/ScriptReference/Transform.SetParent.html).
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Application.h"

#include <lua.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace khy {

bool ScriptModule::placedIsUnder(const std::string& key, const std::string& ancestor) const {
    std::string at = key;
    for (size_t guard = 0; guard <= m_placed.parents.size(); ++guard) {
        const auto it = m_placed.parents.find(at);
        if (it == m_placed.parents.end()) return false;
        if (it->second == ancestor) return true;
        at = it->second;
    }
    return false;
}

bool ScriptModule::setPlacedParent(const std::string& child, const std::string& parent) {
    if (child.empty()) return false;
    if (parent.empty()) {
        m_placed.parents.erase(child);
        return true;
    }
    if (parent == child || placedIsUnder(parent, child)) return false; // a loop: the parent is the child or under it
    m_placed.parents[child] = parent;
    return true;
}

std::string ScriptModule::placedParent(const std::string& key) const {
    const auto it = m_placed.parents.find(key);
    return it == m_placed.parents.end() ? std::string() : it->second;
}

std::vector<std::string> ScriptModule::placedChildren(const std::string& key) const {
    std::vector<std::string> out;
    if (key.empty()) return out;
    for (const auto& [child, parent] : m_placed.parents)
        if (parent == key) out.push_back(child);
    return out; // a std::map: already sorted
}

void ScriptModule::moveWithChildren(ModelModule::InstanceId instance, const glm::mat4& to, bool keep) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !instance) return;
    const glm::mat4 from = models->transform(instance);
    models->setTransform(instance, to);
    const std::string key = placedKey(instance);
    if (key.empty()) return;
    const std::vector<std::string> kids = placedChildren(key);
    if (kids.empty()) return;
    // The change the parent made, laid on each child: turned, moved and scaled with it. A parent squashed to nothing
    // has no inverse, so its children only move along.
    glm::mat4 delta = glm::translate(glm::mat4(1.0f), glm::vec3(to[3]) - glm::vec3(from[3]));
    if (std::abs(glm::determinant(glm::mat3(from))) > 1e-9f) delta = to * glm::inverse(from);
    for (const std::string& kid : kids) {
        const ModelModule::InstanceId ci = placedInstance(kid);
        if (!ci) continue;
        const glm::mat4 m = delta * models->transform(ci);
        moveWithChildren(ci, m, keep);
        if (keep) {
            PlacedOverride p = decomposePlacement(m);
            p.tint = models->instanceTint(ci);
            p.visible = models->instanceVisible(ci);
            m_placed.models[kid] = p;
        }
    }
}

bool ScriptModule::sceneCameraShot(const std::string& key, glm::vec3& position, glm::vec3& target, float& fovDegrees) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelModule::InstanceId inst = key.empty() ? 0 : placedInstance(key);
    if (!models || !inst) return false;
    glm::mat4 world;
    if (!prefabPartWorld(inst, "view", world)) world = models->transform(inst);
    position = glm::vec3(world[3]);
    glm::vec3 f = glm::vec3(world[2]);
    f = glm::dot(f, f) > 1e-8f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f);
    const EditorOverrides::SceneCamera cam = sceneCamera(key);
    const float yaw = std::atan2(f.x, f.z);
    const float pitch = std::asin(std::clamp(f.y, -1.0f, 1.0f)) + glm::radians(cam.pitchDegrees);
    const float p = std::clamp(pitch, glm::radians(-89.0f), glm::radians(89.0f));
    target = position + glm::vec3(std::sin(yaw) * std::cos(p), std::sin(p), std::cos(yaw) * std::cos(p));
    fovDegrees = cam.fovDegrees;
    return true;
}

void ScriptModule::bindNesting() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;
    auto key = [this](lua_State* L, int idx, const char* what) -> std::string {
        if (!lua_isinteger(L, idx)) khy::luaError(L, "%s: expected a model (an id), got %s", what, luaL_typename(L, idx));
        const std::string k = placedKey(ModelModule::InstanceId(lua_tointeger(L, idx)));
        if (k.empty()) khy::luaError(L, "%s: %d is not a model spawned by a script or placed in the editor", what, int(lua_tointeger(L, idx)));
        return k;
    };
    auto pushKey = [this](lua_State* L, const std::string& k) {
        const ModelModule::InstanceId inst = k.empty() ? 0 : placedInstance(k);
        if (inst) lua_pushinteger(L, lua_Integer(inst));
        else lua_pushnil(L);
    };
    // models.parent(inst) -> the model it hangs under, or nil (the scene tree's nesting; khy/EditorEdits.h parents).
    vm.registerFunction("models", "parent", [key, pushKey, this](lua_State* L) {
        pushKey(L, placedParent(key(L, 1, "models.parent")));
        return 1;
    });
    // models.children(inst) -> the models right under it, as a list (not their children: walk on for those).
    vm.registerFunction("models", "children", [this, key](lua_State* L) {
        const std::vector<std::string> kids = placedChildren(key(L, 1, "models.children"));
        lua_createtable(L, int(kids.size()), 0);
        int n = 0;
        for (const std::string& k : kids)
            if (const ModelModule::InstanceId inst = placedInstance(k)) {
                lua_pushinteger(L, lua_Integer(inst));
                lua_rawseti(L, -2, ++n);
            }
        return 1;
    });
    // models.child(inst, "Door") -> the child right under it with that name (models.name), or nil: Godot's get_node.
    vm.registerFunction("models", "child", [this, key, models](lua_State* L) {
        const std::string parent = key(L, 1, "models.child");
        const std::string want = luaL_checkstring(L, 2);
        for (const std::string& k : placedChildren(parent))
            if (const ModelModule::InstanceId inst = placedInstance(k); inst && models->name(inst) == want) {
                lua_pushinteger(L, lua_Integer(inst));
                return 1;
            }
        lua_pushnil(L);
        return 1;
    });
    // models.setParent(child, parent or nil) -> true, or false + why: hangs child under parent (it stays where it is and
    // follows the parent from now on); nil takes it off. A loop (a parent under its own child) is refused.
    vm.registerFunction("models", "setParent", [this, key](lua_State* L) {
        const std::string child = key(L, 1, "models.setParent");
        const std::string parent = lua_isnoneornil(L, 2) ? std::string() : key(L, 2, "models.setParent");
        const bool ok = setPlacedParent(child, parent);
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, "that would make a loop: the parent is the child or hangs under it");
        return 2;
    });
    // camera.use(inst or name or nil): the game looks from that placed model (a camera made with + Add, or any model) until
    // camera.use(nil); its "view" part when it has one. A cutscene (camera.path, camera.hold) still wins while it plays.
    vm.registerFunction("camera", "use", [this, key, models](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            setViewCamera({});
            return 0;
        }
        if (lua_type(L, 1) == LUA_TSTRING) {
            const std::string want = lua_tostring(L, 1);
            for (const ModelInstance& m : m_models)
                if (models->name(m.id) == want || m.key == want) {
                    setViewCamera(m.key);
                    return 0;
                }
            khy::luaError(L, "camera.use: no placed model is called '%s'", want.c_str());
            return 0;
        }
        setViewCamera(key(L, 1, "camera.use"));
        return 0;
    });
    // camera.using() -> the model the game looks from (camera.use, or the editor's "The game looks from here"), or nil.
    vm.registerFunction("camera", "using", [this, pushKey](lua_State* L) {
        pushKey(L, viewCamera());
        return 1;
    });
}

} // namespace khy
