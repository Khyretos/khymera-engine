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
#include "khy/AnimRig.h"
#include "khy/Equipment.h"
#include "khy/Interactions.h"
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Application.h"

#include <lua.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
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

// ---- G293: a character holds a thing (Unreal's sockets, Godot's BoneAttachment3D: ideas only). The palm frame is
// Equipment's (measured on the rest pose, as the player's hands), the item's grip its first grab point (as player.hold).

namespace {

// "right hand" / "left hand" for the ways a hand is named; anything else is a slot's name as it was given.
std::string handOf(const std::string& where) {
    std::string w;
    for (char c : where) w += char(std::tolower(static_cast<unsigned char>(c)));
    if (w.empty() || w == "right" || w == "right hand" || w == "hand_r" || w == "r") return "right hand";
    if (w == "left" || w == "left hand" || w == "hand_l" || w == "l") return "left hand";
    return {};
}

int slotBoneOf(const ModelData& rig, const std::string& name) {
    if (const int exact = rig.findBone(name); exact >= 0) return exact;
    const std::string want = canonicalBoneName(name);
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (canonicalBoneName(rig.bones[i].name) == want) return static_cast<int>(i);
    return -1;
}

} // namespace

const Equipment* ScriptModule::holdRig(ModelModule::ModelId model) const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const ModelData* rig = models ? models->model(model) : nullptr;
    if (!rig || rig->bones.empty()) return nullptr;
    std::shared_ptr<Equipment>& eq = m_holdRigs[model];
    if (!eq) eq = std::make_shared<Equipment>(*rig);
    return eq.get();
}

bool ScriptModule::holdFrame(ModelModule::InstanceId character, ModelModule::InstanceId item, const std::string& where, int& bone,
                             glm::mat4& inBone, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto fail = [why](std::string s) {
        if (why) *why = std::move(s);
        return false;
    };
    if (!models || !models->instanceModel(character) || !models->instanceModel(item)) return fail("the character or the item is gone");
    if (character == item) return fail("a thing can't hold itself");
    const ModelModule::ModelId model = models->instanceModel(character);
    const ModelData* rig = models->model(model);
    if (!rig || rig->bones.empty()) return fail("it has no skeleton to hold anything with (only a character can)");
    // The item's grip: its first grab point, else its origin.
    ItemGrip grip;
    if (const interact::Entry* e = interactionsOf(item))
        if (const interact::Shape* g = e->firstOf(interact::ShapeKind::Grab)) {
            grip.frame = g->local();
            if (g->halfSize.x > 0.0f) grip.radius = g->halfSize.x + g->fingerRoom;
        }
    const std::string hand = handOf(where);
    if (hand.empty()) {
        const interact::Entry* ce = interactionsOf(character);
        const int i = ce ? ce->find(where) : -1;
        if (i < 0 || ce->shapes[size_t(i)].kind != interact::ShapeKind::Slot)
            return fail("it has no hand or slot called '" + where + "' (right hand, left hand, or a slot from slots.list)");
        const interact::Shape& slot = ce->shapes[size_t(i)];
        bone = slotBoneOf(*rig, slot.bone);
        if (bone < 0) return fail("it has no bone '" + slot.bone + "' for slot '" + where + "'");
        inBone = slot.local() * glm::inverse(grip.frame);
        return true;
    }
    const Equipment* eq = holdRig(model);
    const int side = hand == "right hand" ? 1 : 0;
    if (!eq->hand(side).valid()) return fail("its skeleton has no " + hand + " (hand, finger and forearm bones)");
    Equippable thing;
    thing.grips = { grip };
    bone = eq->hand(side).hand;
    inBone = eq->inHand(side, thing, 0);
    return true;
}

bool ScriptModule::holdIn(ModelModule::InstanceId character, ModelModule::InstanceId item, const std::string& where, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    int bone = -1;
    glm::mat4 inBone(1.0f);
    if (!models || !holdFrame(character, item, where, bone, inBone, why)) return false;
    models->attach(item, character, bone, inBone);
    const std::string hand = handOf(where);
    m_holds[item] = Hold{ character, hand.empty() ? where : hand }; // "right" kept as "right hand", as the Inspector lists it
    return true;
}

void ScriptModule::letGo(ModelModule::InstanceId item) {
    if (m_holds.erase(item) == 0) return;
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->detach(item);
}

ModelModule::InstanceId ScriptModule::heldBy(ModelModule::InstanceId item) const {
    const auto it = m_holds.find(item);
    return it == m_holds.end() ? 0 : it->second.character;
}

std::string ScriptModule::heldWhere(ModelModule::InstanceId item) const {
    const auto it = m_holds.find(item);
    return it == m_holds.end() ? std::string() : it->second.where;
}

std::vector<std::string> ScriptModule::holdPlaces(ModelModule::InstanceId character) const {
    std::vector<std::string> out;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const Equipment* eq = models ? holdRig(models->instanceModel(character)) : nullptr;
    if (!eq) return out;
    if (eq->hand(1).valid()) out.push_back("right hand");
    if (eq->hand(0).valid()) out.push_back("left hand");
    if (const interact::Entry* ce = const_cast<ScriptModule*>(this)->interactionsOf(character))
        for (const interact::Shape& s : ce->shapes)
            if (s.kind == interact::ShapeKind::Slot) out.push_back(s.name);
    return out;
}

std::string ScriptModule::placedHeld(const std::string& key) const {
    const auto it = m_placed.held.find(key);
    return it == m_placed.held.end() ? std::string() : it->second;
}

bool ScriptModule::setPlacedHeld(const std::string& child, const std::string& where, std::string* why) {
    const ModelModule::InstanceId item = child.empty() ? 0 : placedInstance(child);
    if (where.empty()) {
        m_placed.held.erase(child);
        if (item) letGo(item);
        return true;
    }
    const std::string parent = placedParent(child);
    const ModelModule::InstanceId by = parent.empty() ? 0 : placedInstance(parent);
    if (!item || !by) {
        if (why) *why = "nest it under the character first (drag it onto the character in the Scene tree)";
        return false;
    }
    if (!holdIn(by, item, where, why)) return false;
    m_placed.held[child] = where;
    return true;
}

void ScriptModule::updateHolds() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    // The placed ones: held by their parent as the file says (a reload or Play may have made new copies).
    for (const auto& [child, where] : m_placed.held) {
        const ModelModule::InstanceId item = placedInstance(child);
        const std::string parent = placedParent(child);
        const ModelModule::InstanceId by = parent.empty() ? 0 : placedInstance(parent);
        if (!item || !by) continue;
        const auto it = m_holds.find(item);
        const std::string hand = handOf(where);
        if (it == m_holds.end() || it->second.character != by || it->second.where != (hand.empty() ? where : hand)) holdIn(by, item, where);
    }
    // Every hold again with the grip as it is now, so a grab point moved in the editor shows in the hand at once.
    for (auto it = m_holds.begin(); it != m_holds.end();) {
        int bone = -1;
        glm::mat4 inBone(1.0f);
        if (!holdFrame(it->second.character, it->first, it->second.where, bone, inBone, nullptr)) {
            if (models->instanceModel(it->first)) models->detach(it->first);
            it = m_holds.erase(it);
            continue;
        }
        models->attach(it->first, it->second.character, bone, inBone);
        ++it;
    }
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
    // models.hold(character, item [, where]) -> true, or false + why (G293): the character holds it in its right hand (where
    // "left hand", or one of its slots), by the item's first grab point, until models.letGo; grip edits show at once.
    vm.registerFunction("models", "hold", [this, models](lua_State* L) {
        const auto character = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        const auto item = ModelModule::InstanceId(luaL_checkinteger(L, 2));
        const std::string where = luaL_optstring(L, 3, "right hand");
        std::string why;
        if (!models->instanceModel(character)) why = "models.hold: the character is not a model";
        else if (!models->instanceModel(item)) why = "models.hold: the item is not a model";
        const bool ok = why.empty() && holdIn(character, item, where, &why);
        if (ok) m_drivenModels.insert(item); // G899: it rides a hand now
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // models.letGo(item): whoever holds it lets go; it stays where it was.
    vm.registerFunction("models", "letGo", [this](lua_State* L) {
        letGo(ModelModule::InstanceId(luaL_checkinteger(L, 1)));
        return 0;
    });
    // models.heldBy(item) -> the character holding it (models.hold), or nil.
    vm.registerFunction("models", "heldBy", [this](lua_State* L) {
        const ModelModule::InstanceId by = heldBy(ModelModule::InstanceId(luaL_checkinteger(L, 1)));
        if (by) lua_pushinteger(L, lua_Integer(by));
        else lua_pushnil(L);
        return 1;
    });
    // models.setParent(child, parent or nil) -> true, or false + why: hangs child under parent (it stays where it is and
    // follows the parent from now on); nil takes it off. A loop (a parent under its own child) is refused.
    vm.registerFunction("models", "setParent", [this, key](lua_State* L) {
        const std::string child = key(L, 1, "models.setParent");
        const std::string parent = lua_isnoneornil(L, 2) ? std::string() : key(L, 2, "models.setParent");
        const bool ok = setPlacedParent(child, parent);
        if (ok)
            for (const ModelInstance& m : m_models)
                if (m.key == child || m.key == parent) m_drivenModels.insert(m.id); // G899: they move together now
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
