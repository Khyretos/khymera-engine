// Interactions at run time (task 158-6, khy/Interactions.h, docs/SCRIPTING.md "interact.*"),
// and things a script makes usable in the shared interaction system
// (task 208, interact.add, khy/modules/InteractionModule.h).
//
// One file per game, <game>/interactions.json: per asset, its tags and its
// grab, sit and use shapes in the model's own space. Scripts ask per
// instance (interact.points, interact.has, interact.inside, interact.near);
// the answer is the file's shapes put where the instance stands now. Dev
// builds read a changed file again twice a second.
#include "khy/modules/ScriptModule.h"
#include "khy/ObjectPose.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

namespace {
constexpr size_t kMaxNear = 64; // results interact.near gives back

glm::vec3 unit(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    return l2 > 1e-12f ? v / std::sqrt(l2) : fallback;
}
} // namespace

interact::Table& ScriptModule::interactions() {
    const std::string folder = projectFolder(); // the open project (KHY_PROJECT_DIR), where the editor saves
    m_interactions.setFile(folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / "interactions.json");
    if (m_interactions.all().empty() && m_interactions.problem().empty() && m_interactScan <= 0.0) {
        m_interactions.refresh();
        m_interactScan = 0.5;
    }
    return m_interactions;
}

const interact::Entry* ScriptModule::interactionsOf(ModelModule::InstanceId instance, std::string* key) {
    interact::Table& table = interactions();
    if (const std::string* p = prefabOf(instance)) {
        // A prefab copy: its own entry, else its model's (a torch prefab is held like the torch).
        const std::string own = "prefab:" + *p;
        if (key) *key = own;
        if (const interact::Entry* e = table.get(own)) return e;
        if (const prefab::Prefab* pf = prefabs().get(*p))
            if (const interact::Entry* e = table.get(pf->model)) {
                if (key) *key = pf->model;
                return e;
            }
        return nullptr;
    }
    const std::string asset = assetOf(instance);
    if (key) *key = asset;
    return asset.empty() ? nullptr : table.get(asset);
}

const interact::Entry* ScriptModule::interactionsOfModel(ModelModule::ModelId model) {
    const std::string asset = assetOfModel(model);
    return asset.empty() ? nullptr : interactions().get(asset);
}

std::string ScriptModule::copyKey(ModelModule::InstanceId instance) const {
    if (const GenOrigin* o = generatedBy(instance); o && !o->generator.empty() && o->index > 0)
        return "gen:" + o->generator + "/" + std::to_string(o->seed) + "#" + std::to_string(o->index);
    return placedKey(instance);
}

std::vector<std::string> ScriptModule::tagsOf(ModelModule::InstanceId instance, bool* own) {
    std::string asset;
    interactionsOf(instance, &asset); // a prefab copy's own entry, else its model's (the key it is filed under)
    return interact::tagsFor(interactions(), asset, copyKey(instance), own);
}

void ScriptModule::updateInteractions(float dt) {
    if (!dev::kEnabled || m_interactions.file().empty()) return;
    if ((m_interactScan -= double(dt)) > 0.0) return;
    m_interactScan = 0.5;
    m_interactions.refresh();
}

glm::mat4 ScriptModule::objectWhole(ModelModule::InstanceId instance) {
    const auto it = m_playingObjects.find(instance);
    const interact::Entry* e = it != m_playingObjects.end() ? interactionsOf(instance) : nullptr;
    const interact::ObjectAnim* a = e ? e->anim(it->second.anim) : nullptr;
    if (!a) return glm::mat4(1.0f);
    interact::ObjectAnim looped = *a;
    looped.loop = it->second.loop || a->loop;
    return interact::wholeOf(looped.at(it->second.time), a->pivot);
}

void ScriptModule::updateObjectAnims(float dt) {
    if (m_playingObjects.empty()) return;
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    for (auto it = m_playingObjects.begin(); it != m_playingObjects.end();) {
        const uint32_t inst = it->first;
        PlayingObject& p = it->second;
        const ModelData* data = models->instanceModel(inst) ? models->model(models->instanceModel(inst)) : nullptr;
        const interact::Entry* e = data ? interactionsOf(inst) : nullptr;
        const interact::ObjectAnim* a = e ? e->anim(p.anim) : nullptr;
        if (!a) { // the copy is gone, or its animation was taken away
            if (data) models->setDeformedVertices(inst, {}, {});
            it = m_playingObjects.erase(it);
            continue;
        }
        if (!p.done) {
            p.time += dt * p.speed;
            const float len = a->length();
            if (!(p.loop || a->loop) && (p.time >= len || p.time < 0.0f)) {
                p.time = std::clamp(p.time, 0.0f, len);
                p.done = true;
            }
            interact::ObjectAnim looped = *a;
            looped.loop = p.loop || a->loop;
            std::vector<std::vector<glm::vec3>> pos, nrm;
            if (interact::poseObject(*data, *e, looped.at(p.time), a->pivot, pos, nrm)) models->setDeformedVertices(inst, pos, nrm, true);
        }
        ++it;
    }
}

// ---------------------------------------------------------------- "body" shapes: colliders that follow their copies

namespace {
// A body shape's box where a copy stands: its centre, its turn and its half extents (the copy's scale applied).
void boxAt(const glm::mat4& world, const glm::vec3& half, glm::vec3& centre, glm::quat& turn, glm::vec3& scaledHalf) {
    glm::mat3 axes(world);
    glm::vec3 scale(glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]));
    for (int c = 0; c < 3; ++c) axes[c] = scale[c] > 1e-6f ? axes[c] / scale[c] : glm::vec3(c == 0, c == 1, c == 2);
    centre = glm::vec3(world[3]);
    turn = glm::normalize(glm::quat_cast(axes));
    scaledHalf = glm::max(half * scale, glm::vec3(0.01f));
}
} // namespace

void ScriptModule::dropAssetBodies() {
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (rbm)
        for (const AssetBodies& a : m_assetBodies)
            for (uint32_t b : a.bodies)
                if (rbm->world().exists(b)) rbm->world().remove(b);
    m_assetBodies.clear();
}

void ScriptModule::syncAssetBodies() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!models || !rbm) return;
    RigidWorld& world = rbm->world();
    const interact::Table& table = interactions();
    // Look over the copies again when the table changed (the editor's Add collider, the file) or copies came or went.
    if (table.generation() != m_assetBodiesGen || models->instanceCount() != m_assetBodiesCopies) {
        m_assetBodiesGen = table.generation();
        m_assetBodiesCopies = models->instanceCount();
        dropAssetBodies();
        bool any = false;
        for (const auto& [asset, e] : table.all())
            if (e.firstOf(interact::ShapeKind::Body)) any = true;
        // A copy a character controller carries (the player, an NPC that walks) already has its capsule: a box too
        // would push its own controller away.
        std::vector<glm::vec3> feet;
        if (any)
            for (const RigidWorld::CharacterId c : world.characterIds()) feet.push_back(world.characterPosition(c));
        auto carried = [&feet](const glm::vec3& at) {
            return std::any_of(feet.begin(), feet.end(), [&at](const glm::vec3& f) {
                return glm::length(glm::vec2(f.x - at.x, f.z - at.z)) < 0.6f && std::abs(f.y - at.y) < 0.6f;
            });
        };
        if (any)
            for (const ModelModule::InstanceId id : models->instanceIds()) {
                const interact::Entry* e = interactionsOf(id);
                if (!e || !e->firstOf(interact::ShapeKind::Body) || carried(glm::vec3(models->transform(id)[3]))) continue;
                AssetBodies a;
                a.instance = id;
                a.at = models->transform(id);
                for (const interact::Shape& s : e->shapes) {
                    if (s.kind != interact::ShapeKind::Body) continue;
                    RigidWorld::BodyDesc d;
                    d.shape = RigidWorld::Shape::Box;
                    d.motion = RigidWorld::Motion::Kinematic;
                    boxAt(a.at * s.local(), s.halfSize, d.position, d.rotation, d.halfExtents);
                    a.bodies.push_back(world.add(d));
                    a.local.push_back(s.local());
                }
                m_assetBodies.push_back(std::move(a));
            }
        if (!m_assetBodies.empty()) log::get("Scripts")->info("colliders: {} cop{} of assets with a body shape stand in the physics", m_assetBodies.size(), m_assetBodies.size() == 1 ? "y" : "ies");
        return;
    }
    // A copy that moved (walked, was dragged in the editor) takes its boxes along.
    for (AssetBodies& a : m_assetBodies) {
        const glm::mat4 now = models->transform(a.instance);
        if (now == a.at) continue;
        a.at = now;
        for (size_t i = 0; i < a.bodies.size(); ++i) {
            if (!world.exists(a.bodies[i])) continue;
            glm::vec3 centre, half;
            glm::quat turn;
            boxAt(now * a.local[i], glm::vec3(1.0f), centre, turn, half);
            world.moveKinematic(a.bodies[i], centre, turn, std::max(m_dt, 1.0f / 240.0f));
        }
    }
}

// ---------------------------------------------------------------- interact.* in Lua

void ScriptModule::bindInteractions() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;
    auto instanceArg = [models](lua_State* L, const char* what) {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        if (!models->instanceModel(inst)) khy::luaError(L, "%s: %d is not a model instance", what, int(inst));
        return inst;
    };
    // interact.tags(inst) -> { "pickup", ... } (empty when it has none).
    vm.registerFunction("interact", "tags", [this, instanceArg](lua_State* L) {
        const std::vector<std::string> tags = tagsOf(instanceArg(L, "interact.tags")); // this copy's own, else its asset's
        lua_createtable(L, int(tags.size()), 0);
        for (size_t i = 0; i < tags.size(); ++i) {
            lua_pushstring(L, tags[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // interact.has(inst, tag) -> boolean.
    vm.registerFunction("interact", "has", [this, instanceArg](lua_State* L) {
        const std::vector<std::string> tags = tagsOf(instanceArg(L, "interact.has"));
        lua_pushboolean(L, std::find(tags.begin(), tags.end(), std::string(luaL_checkstring(L, 2))) != tags.end());
        return 1;
    });
    // interact.play(inst, name [, {loop=, speed=}]) -> length in seconds: the thing's own animation (its Animations
    // screen in the editor: get_on, idle, open), its parts turned on their pivots. A one-shot stays at its last key
    // until interact.stop. Errors when the thing has no animation of that name.
    vm.registerFunction("interact", "play", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.play");
        const std::string name = luaL_checkstring(L, 2);
        const interact::Entry* e = interactionsOf(inst);
        const interact::ObjectAnim* a = e ? e->anim(name) : nullptr;
        if (!a) khy::luaError(L, "interact.play: this thing has no animation \"%s\" (make one in its Animations screen)", name.c_str());
        if (models->isDeformed(inst) && !m_playingObjects.count(inst))
            khy::luaError(L, "interact.play: physics moves this copy's shape already; it cannot play an animation too");
        PlayingObject p;
        p.anim = name;
        p.loop = lua_istable(L, 3) ? ScriptVM::fieldBool(L, 3, "loop", a->loop) : a->loop;
        p.speed = lua_istable(L, 3) ? ScriptVM::fieldNumber(L, 3, "speed", 1.0f) : 1.0f;
        p.time = p.speed < 0.0f ? a->length() : 0.0f; // backwards: from the end (get off as get on reversed)
        m_playingObjects[inst] = p;
        lua_pushnumber(L, double(a->length()));
        return 1;
    });
    // interact.stop(inst): back to its own shape.
    vm.registerFunction("interact", "stop", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.stop");
        if (m_playingObjects.erase(inst)) models->setDeformedVertices(inst, {}, {});
        return 0;
    });
    // interact.playing(inst) -> name, seconds in, finished (nil when nothing plays).
    vm.registerFunction("interact", "playing", [this, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.playing");
        const auto it = m_playingObjects.find(inst);
        if (it == m_playingObjects.end()) return 0;
        lua_pushstring(L, it->second.anim.c_str());
        lua_pushnumber(L, double(it->second.time));
        lua_pushboolean(L, it->second.done);
        return 3;
    });
    // interact.anims(inst) -> { {name, length, loop, for = {"player", ...}}, ... }
    vm.registerFunction("interact", "anims", [this, instanceArg](lua_State* L) {
        const interact::Entry* e = interactionsOf(instanceArg(L, "interact.anims"));
        lua_createtable(L, e ? int(e->anims.size()) : 0, 0);
        if (!e) return 1;
        for (size_t i = 0; i < e->anims.size(); ++i) {
            const interact::ObjectAnim& a = e->anims[i];
            lua_createtable(L, 0, 4);
            lua_pushstring(L, a.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushnumber(L, double(a.length()));
            lua_setfield(L, -2, "length");
            lua_pushboolean(L, a.loop);
            lua_setfield(L, -2, "loop");
            lua_createtable(L, int(a.forWhom.size()), 0);
            for (size_t w = 0; w < a.forWhom.size(); ++w) {
                lua_pushstring(L, a.forWhom[w].c_str());
                lua_rawseti(L, -2, lua_Integer(w) + 1);
            }
            lua_setfield(L, -2, "for");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // interact.points(inst [, kind]) -> { {name, kind, pos, forward, up, half, hand, hands}, ... } where they are now.
    vm.registerFunction("interact", "points", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.points");
        interact::ShapeKind only = interact::ShapeKind::Count;
        if (!lua_isnoneornil(L, 2) && !interact::kindFromName(luaL_checkstring(L, 2), only))
            return luaL_error(L, "interact.points: kind must be grab, sit or use, not '%s'", lua_tostring(L, 2));
        const interact::Entry* e = interactionsOf(inst);
        const glm::mat4 at = models->transform(inst);
        lua_createtable(L, 0, 0);
        if (!e) return 1;
        int n = 0;
        for (const interact::Shape& s : e->shapes) {
            if (only != interact::ShapeKind::Count && s.kind != only) continue;
            const glm::mat4 w = interact::shapeWorld(at, s);
            lua_createtable(L, 0, 8);
            lua_pushstring(L, s.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, interact::kindName(s.kind));
            lua_setfield(L, -2, "kind");
            ScriptVM::pushVec3(L, glm::vec3(w[3]));
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, unit(glm::vec3(w[2]), { 0.0f, 0.0f, 1.0f }));
            lua_setfield(L, -2, "forward");
            ScriptVM::pushVec3(L, unit(glm::vec3(w[1]), { 0.0f, 1.0f, 0.0f }));
            lua_setfield(L, -2, "up");
            ScriptVM::pushVec3(L, s.halfSize * glm::vec3(glm::length(glm::vec3(w[0])), glm::length(glm::vec3(w[1])), glm::length(glm::vec3(w[2]))));
            lua_setfield(L, -2, "half");
            if (s.kind == interact::ShapeKind::Grab) {
                lua_pushstring(L, interact::handName(s.hand));
                lua_setfield(L, -2, "hand");
            }
            lua_pushstring(L, interact::handsName(s.hands));
            lua_setfield(L, -2, "hands");
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // interact.inside(inst, shape, pos) -> boolean: pos is in that sit area or use zone (or near that grab point).
    vm.registerFunction("interact", "inside", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.inside");
        const std::string name = luaL_checkstring(L, 2);
        const glm::vec3 pos = ScriptVM::toVec3(L, 3, glm::vec3(NAN));
        if (!std::isfinite(pos.x + pos.y + pos.z)) return luaL_error(L, "interact.inside: pos must be a Vec");
        const interact::Entry* e = interactionsOf(inst);
        const int i = e ? e->find(name) : -1;
        if (i < 0) return luaL_error(L, "interact.inside: model %d has no shape '%s' (interact.points lists them)", int(inst), name.c_str());
        lua_pushboolean(L, interact::inside(models->transform(inst), e->shapes[size_t(i)], pos));
        return 1;
    });
    // interact.near(pos, radius [, tag]) -> { inst, ... } nearest first: the things with interactions (and that tag) close by.
    vm.registerFunction("interact", "near", [this, models](lua_State* L) {
        const glm::vec3 pos = ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        const float radius = float(luaL_checknumber(L, 2));
        if (!std::isfinite(pos.x + pos.y + pos.z) || !std::isfinite(radius)) return luaL_error(L, "interact.near: pos must be a Vec and radius a number");
        const std::string tag = luaL_optstring(L, 3, "");
        if (interactions().all().empty()) {
            lua_createtable(L, 0, 0);
            return 1;
        }
        std::vector<std::pair<float, ModelModule::InstanceId>> found;
        const float r2 = radius * radius;
        for (ModelModule::InstanceId id : models->instanceIds()) {
            const glm::vec3 d = glm::vec3(models->transform(id)[3]) - pos;
            const float d2 = glm::dot(d, d);
            if (d2 > r2) continue;
            if (tag.empty()) {
                if (!interactionsOf(id) && !interactions().get("copy:" + copyKey(id))) continue;
            } else {
                const std::vector<std::string> tags = tagsOf(id);
                if (std::find(tags.begin(), tags.end(), tag) == tags.end()) continue;
            }
            found.emplace_back(d2, id);
        }
        std::sort(found.begin(), found.end());
        if (found.size() > kMaxNear) found.resize(kMaxNear);
        lua_createtable(L, int(found.size()), 0);
        for (size_t i = 0; i < found.size(); ++i) {
            lua_pushinteger(L, lua_Integer(found[i].second));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
}

// ---------------------------------------------------------------- interact.add (task 208)

namespace {
// actions = { "Sit", { id = "pickup", label = "Pick up", input = "pickup", enabled = true }, ... }
bool readActions(lua_State* L, int table, std::vector<InteractAction>& out) {
    lua_getfield(L, table, "actions");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return false;
    }
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        khy::luaError(L, "interact: actions must be a list of labels or {id, label, input} tables");
    }
    out.clear();
    const int list = lua_gettop(L);
    for (lua_Integer i = 1;; ++i) {
        lua_rawgeti(L, list, i);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            break;
        }
        InteractAction a;
        if (lua_type(L, -1) == LUA_TSTRING) {
            a.label = lua_tostring(L, -1);
        } else if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            a.label = ScriptVM::fieldString(L, t, "label", "");
            a.id = ScriptVM::fieldString(L, t, "id", "");
            a.input = ScriptVM::fieldString(L, t, "input", a.input);
            a.enabled = ScriptVM::fieldBool(L, t, "enabled", true);
        }
        lua_pop(L, 1);
        if (a.label.empty() && a.id.empty()) khy::luaError(L, "interact: action %d has no label", int(i));
        if (a.label.empty()) a.label = a.id;
        if (a.id.empty()) {
            // "Light the brazier" -> "light_the_brazier": the label as an id.
            for (char c : a.label) a.id += c == ' ' ? '_' : (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
        }
        out.push_back(std::move(a));
    }
    lua_pop(L, 1);
    return true;
}
} // namespace

void ScriptModule::updateThings() {
    if (m_scriptThings.empty()) return;
    auto* im = m_app->getModule<InteractionModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!im || !models) return;
    for (const ScriptThing& st : m_scriptThings) {
        if (!st.inst) continue;
        Interactable* t = im->things().find(st.id);
        glm::vec3 lo, hi;
        if (!t || !models->instanceBounds(st.inst, lo, hi)) continue;
        // The model's box where it is now (world axes: a turned lantern's
        // box is a little bigger, never smaller).
        t->world = glm::mat4(1.0f);
        t->center = (lo + hi) * 0.5f;
        t->half = (hi - lo) * 0.5f + glm::vec3(st.grow);
    }
}

void ScriptModule::releaseThings(const std::string* source) {
    auto* im = m_app ? m_app->getModule<InteractionModule>() : nullptr;
    for (const ScriptThing& st : m_scriptThings) {
        if (source && st.source != *source) continue;
        if (im) im->things().remove(st.id);
        if (st.ref && m_vm) m_vm->unref(st.ref);
    }
    std::erase_if(m_scriptThings, [&](const ScriptThing& st) { return !source || st.source == *source; });
}

void ScriptModule::bindInteractables() {
    ScriptVM& vm = *m_vm;
    auto* models = m_app->getModule<ModelModule>();
    // Fill a thing from a table (add, and set's changes).
    auto read = [this, models](lua_State* L, int table, Interactable& t, ScriptThing& st, bool adding) {
        lua_getfield(L, table, "inst");
        if (!lua_isnil(L, -1)) {
            const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, -1));
            if (!models || !models->instanceModel(inst)) khy::luaError(L, "interact: inst %d is not a model instance", int(inst));
            st.inst = inst;
        }
        lua_pop(L, 1);
        st.grow = ScriptVM::fieldNumber(L, table, "grow", adding ? 0.03f : st.grow);
        lua_getfield(L, table, "pos");
        const bool hasPos = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (hasPos) {
            t.world = glm::translate(glm::mat4(1.0f), ScriptVM::fieldVec3(L, table, "pos", glm::vec3(0.0f)));
            st.inst = 0; // put somewhere: it no longer follows a model
        }
        lua_getfield(L, table, "size");
        if (!lua_isnil(L, -1)) t.half = ScriptVM::fieldVec3(L, table, "size", t.half * 2.0f) * 0.5f;
        lua_pop(L, 1);
        t.center = ScriptVM::fieldVec3(L, table, "center", t.center);
        t.name = ScriptVM::fieldString(L, table, "name", t.name);
        t.reach = ScriptVM::fieldNumber(L, table, "reach", t.reach);
        t.above = ScriptVM::fieldNumber(L, table, "above", t.above);
        t.below = ScriptVM::fieldNumber(L, table, "below", t.below);
        t.priority = int(ScriptVM::fieldNumber(L, table, "priority", float(t.priority)));
        t.enabled = ScriptVM::fieldBool(L, table, "enabled", t.enabled);
        t.outline = ScriptVM::fieldBool(L, table, "outline", t.outline);
        if (!readActions(L, table, t.actions) && adding && st.inst) {
            // No list: the model's tags in interactions.json say what it is for (158-6).
            if (const interact::Entry* e = interactionsOf(st.inst)) {
                t.tags = e->tags;
                t.actions = actionsForTags(e->tags);
            }
        }
        lua_getfield(L, table, "on");
        if (lua_isfunction(L, -1)) {
            if (st.ref) m_vm->unref(st.ref);
            st.ref = m_vm->ref(L, -1);
        }
        lua_pop(L, 1);
    };
    // interact.add{ pos = Vec | inst = model, size = Vec, name = "lantern", actions = { "Pick up" }, reach = 1.8,
    //               on = function(id, action) end } -> id
    vm.registerFunction("interact", "add", [this, read](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        auto* im = m_app->getModule<InteractionModule>();
        if (!im) {
            lua_pushnil(L);
            lua_pushstring(L, "this game has no InteractionModule (add it in main.cpp)");
            return 2;
        }
        const std::string source = m_vm->currentSource();
        if (std::count_if(m_scriptThings.begin(), m_scriptThings.end(), [&](const ScriptThing& s) { return s.source == source; }) >= 256)
            return luaL_error(L, "interact.add: this script already has 256 things");
        Interactable t;
        t.owner = source;
        ScriptThing st;
        st.source = source;
        read(L, 1, t, st, true);
        if (t.actions.empty()) {
            if (st.ref) m_vm->unref(st.ref);
            return luaL_error(L, "interact.add: give it actions = { \"Pick up\", ... } (or a model with tags in interactions.json)");
        }
        t.onAction = [this](const Interactable& thing, const InteractAction& action) {
            const auto it = std::find_if(m_scriptThings.begin(), m_scriptThings.end(), [&](const ScriptThing& s) { return s.id == thing.id; });
            if (it == m_scriptThings.end() || !it->ref) return;
            const int id = thing.id, ref = it->ref;
            const std::string what = action.id, owner = it->source;
            m_vm->callRef(ref, owner, [id, what](lua_State* S) {
                lua_pushinteger(S, id);
                lua_pushstring(S, what.c_str());
                return 2;
            });
        };
        st.id = im->things().add(std::move(t));
        m_scriptThings.push_back(st);
        updateThings();
        lua_pushinteger(L, st.id);
        return 1;
    });
    auto own = [this](lua_State* L, const char* what) -> ScriptThing& {
        const int id = int(luaL_checkinteger(L, 1));
        const auto it = std::find_if(m_scriptThings.begin(), m_scriptThings.end(), [&](const ScriptThing& s) { return s.id == id; });
        if (it == m_scriptThings.end() || it->source != m_vm->currentSource()) khy::luaError(L, "%s: %d is not a thing this script added", what, id);
        return *it;
    };
    // interact.set(id, { any of add's fields }): a new label, place, list or on/off.
    vm.registerFunction("interact", "set", [this, read, own](lua_State* L) {
        ScriptThing& st = own(L, "interact.set");
        luaL_checktype(L, 2, LUA_TTABLE);
        auto* im = m_app->getModule<InteractionModule>();
        Interactable* t = im ? im->things().find(st.id) : nullptr;
        if (!t) return 0;
        read(L, 2, *t, st, false);
        return 0;
    });
    vm.registerFunction("interact", "remove", [this, own](lua_State* L) {
        const int id = own(L, "interact.remove").id;
        if (auto* im = m_app->getModule<InteractionModule>()) im->things().remove(id);
        for (const ScriptThing& st : m_scriptThings)
            if (st.id == id && st.ref) m_vm->unref(st.ref);
        std::erase_if(m_scriptThings, [id](const ScriptThing& s) { return s.id == id; });
        return 0;
    });
    // interact.focus() -> id, the chosen action's id, the thing's name: what the player would use now (any game's), or nil.
    vm.registerFunction("interact", "focus", [this](lua_State* L) {
        auto* im = m_app->getModule<InteractionModule>();
        const Interactable* f = im ? im->focused() : nullptr;
        if (!f) {
            lua_pushnil(L);
            return 1;
        }
        const InteractAction* a = im->things().chosen();
        lua_pushinteger(L, f->id);
        lua_pushstring(L, a ? a->id.c_str() : "");
        lua_pushstring(L, f->name.c_str());
        return 3;
    });
    // interact.look{ color = Vec, alpha, width, glow, glowAlpha, pulse, pad, bottom, rows, outline, prompt, debug }:
    // the outline and the prompt, tuned (every number of InteractionModule::Settings).
    vm.registerFunction("interact", "look", [this](lua_State* L) {
        auto* im = m_app->getModule<InteractionModule>();
        if (!im) return 0;
        InteractionModule::Settings& s = im->settings();
        if (lua_istable(L, 1)) {
            const glm::vec3 c = ScriptVM::fieldVec3(L, 1, "color", glm::vec3(s.color));
            s.color = glm::vec4(c, ScriptVM::fieldNumber(L, 1, "alpha", s.color.a));
            s.width = ScriptVM::fieldNumber(L, 1, "width", s.width);
            s.glow = ScriptVM::fieldNumber(L, 1, "glow", s.glow);
            s.glowAlpha = ScriptVM::fieldNumber(L, 1, "glowAlpha", s.glowAlpha);
            s.pulse = ScriptVM::fieldNumber(L, 1, "pulse", s.pulse);
            s.pulseSpeed = ScriptVM::fieldNumber(L, 1, "pulseSpeed", s.pulseSpeed);
            s.pad = ScriptVM::fieldNumber(L, 1, "pad", s.pad);
            s.promptBottom = ScriptVM::fieldNumber(L, 1, "bottom", s.promptBottom);
            s.listRows = int(ScriptVM::fieldNumber(L, 1, "rows", float(s.listRows)));
            s.outline = ScriptVM::fieldBool(L, 1, "outline", s.outline);
            s.prompt = ScriptVM::fieldBool(L, 1, "prompt", s.prompt);
            s.promptFollows = ScriptVM::fieldBool(L, 1, "follow", s.promptFollows);
            s.debug = ScriptVM::fieldBool(L, 1, "debug", s.debug);
            s.debugRadius = ScriptVM::fieldNumber(L, 1, "debugRadius", s.debugRadius);
        }
        lua_pushboolean(L, s.debug);
        return 1;
    });
}

} // namespace khy
