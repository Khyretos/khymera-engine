// Prefab components at run time (kke/Prefab.h "Components", docs/EDITOR.md "Components"): a copy whose prefab has a
// rigid body stands in the physics with its collider; a trigger area notices who is in it; a breakable one counts its
// hits; a Script component's prefab.behaviour runs for every copy.
//
// The editor and Play: while the editor is open, a copy the editor placed holds still where it was put (its body is
// kept there, so things still land on it), and a dynamic one starts moving only when the editor steps aside (Play,
// F5). When the editor comes back (F2) it goes back to where it was put, so a test can be run again and again. Copies
// a script made are the game's own: they move whenever the game runs.
#include "kke/modules/ScriptModule.h"

#include "kke/Application.h"
#include "kke/GameManifest.h"
#include "kke/Log.h"
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"
#include "kke/ShapeMesh.h"
#include "kke/net/ScriptSpawns.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace kke {

namespace {

struct CopyPose {
    glm::vec3 position{ 0.0f };
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 scale{ 1.0f };
};

CopyPose poseOf(const glm::mat4& m) {
    CopyPose p;
    glm::mat3 axes(m);
    p.scale = glm::vec3(glm::length(axes[0]), glm::length(axes[1]), glm::length(axes[2]));
    for (int c = 0; c < 3; ++c) axes[c] = p.scale[c] > 1e-6f ? axes[c] / p.scale[c] : glm::vec3(c == 0, c == 1, c == 2);
    p.rotation = glm::normalize(glm::quat_cast(axes));
    p.position = glm::vec3(m[3]);
    return p;
}

glm::mat4 compose(const glm::vec3& position, const glm::quat& rotation, const glm::vec3& scale) {
    return glm::scale(glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(rotation), scale);
}

// A path inside the project: relative, no "..", no drive or root.
bool insideProject(const std::string& path) {
    const std::filesystem::path p(path);
    if (path.empty() || p.is_absolute() || p.has_root_name()) return false;
    for (const auto& part : p)
        if (part == "..") return false;
    return true;
}

RigidWorld::Motion motionOf(prefab::Motion m) {
    switch (m) {
    case prefab::Motion::Dynamic: return RigidWorld::Motion::Dynamic;
    case prefab::Motion::Kinematic: return RigidWorld::Motion::Kinematic;
    default: return RigidWorld::Motion::Static;
    }
}

} // namespace

const std::vector<std::string>& ScriptModule::collisionLayerNames() {
    if (!m_layerNamesRead) {
        m_layerNamesRead = true;
        m_layerNames = currentProjectManifest(gameFolder()).collisionLayers;
        if (m_layerNames.empty()) m_layerNames = { "Default" };
    }
    return m_layerNames;
}

uint32_t ScriptModule::collisionMask(const std::vector<std::string>& names, uint32_t fallback) {
    if (names.empty()) return fallback;
    const std::vector<std::string>& all = collisionLayerNames();
    uint32_t mask = 0;
    for (const std::string& n : names)
        for (size_t i = 0; i < all.size() && i < 32; ++i)
            if (all[i] == n) mask |= 1u << i;
    return mask;
}

uint32_t ScriptModule::layerMaskField(lua_State* L, int table, const char* key, uint32_t fallback) {
    lua_getfield(L, table, key);
    uint32_t mask = fallback;
    if (lua_isnumber(L, -1)) mask = uint32_t(lua_tointeger(L, -1));
    else if (lua_isstring(L, -1)) mask = collisionMask({ lua_tostring(L, -1) }, 0u);
    else if (lua_istable(L, -1)) {
        std::vector<std::string> names;
        for (lua_Integer i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            const bool done = !lua_isstring(L, -1);
            if (!done) names.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
            if (done) break;
        }
        mask = collisionMask(names, 0u);
    }
    lua_pop(L, 1);
    return mask;
}

uint32_t ScriptModule::prefabBody(ModelModule::InstanceId instance) const {
    for (const LivePrefab& live : m_livePrefabs)
        if (live.instance == instance) return live.body;
    return RigidWorld::kNoBody;
}

void ScriptModule::dropPrefabBody(LivePrefab& live) {
    if (live.body == RigidWorld::kNoBody) return;
    if (auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr; rbm && rbm->world().exists(live.body)) rbm->world().remove(live.body);
    live.body = RigidWorld::kNoBody;
    live.simulating = false;
    live.heldKinematic = false;
}

void ScriptModule::makePrefabBody(LivePrefab& live, const prefab::Prefab& p) {
    auto* models = m_app->getModule<ModelModule>();
    auto* rbm = m_app->getModule<RigidBodyModule>();
    if (!models || !rbm) return;
    const glm::mat4 at = models->transform(live.instance);
    const CopyPose pose = poseOf(at);
    // The collider in the model's space: the one in the file, or its model's box when it has none or follows the model.
    prefab::ColliderInfo c = p.collider;
    const ModelData* data = models->model(models->instanceModel(live.instance));
    if (!c.on || c.autoFit) {
        glm::vec3 lo(-0.5f, 0.0f, -0.5f), hi(0.5f, 1.0f, 0.5f);
        if (data && data->boundsMax != data->boundsMin) {
            lo = data->boundsMin;
            hi = data->boundsMax;
        }
        if (hi.y - lo.y < 0.02f) lo.y = hi.y - 0.1f; // a flat plane: a 10 cm slab under it, so things land on its top
        c.center = (lo + hi) * 0.5f;
        c.halfSize = glm::max((hi - lo) * 0.5f, glm::vec3(0.005f));
        c.radius = std::max(c.halfSize.x, c.halfSize.z);
        if (c.shape == prefab::ColliderShape::Sphere) c.radius = std::max({ c.halfSize.x, c.halfSize.y, c.halfSize.z });
        c.halfHeight = std::max(0.0f, c.halfSize.y - c.radius);
    }
    RigidWorld::BodyDesc d;
    d.motion = motionOf(p.body.motion); // none (a collider only): static
    const bool moving = d.motion == RigidWorld::Motion::Dynamic;
    switch (c.shape) {
    case prefab::ColliderShape::Sphere:
        d.shape = RigidWorld::Shape::Sphere;
        d.radius = std::max(0.01f, c.radius * std::max({ pose.scale.x, pose.scale.y, pose.scale.z }));
        break;
    case prefab::ColliderShape::Capsule:
        d.shape = RigidWorld::Shape::Capsule;
        d.radius = std::max(0.01f, c.radius * std::max(pose.scale.x, pose.scale.z));
        d.halfHeight = std::max(0.0f, c.halfHeight * pose.scale.y);
        break;
    case prefab::ColliderShape::Mesh:
        if (!moving && data) { // the model's own triangles: only for bodies that don't move by themselves
            d.shape = RigidWorld::Shape::Mesh;
            for (const ModelMesh& mesh : data->meshes) {
                const uint32_t base = uint32_t(d.points.size());
                for (const ModelVertex& v : mesh.vertices) d.points.push_back((v.position - c.center) * pose.scale);
                for (uint32_t i : mesh.indices) d.indices.push_back(base + i);
            }
            if (!d.indices.empty()) break;
            d.points.clear();
        }
        [[fallthrough]];
    default:
        d.shape = RigidWorld::Shape::Box;
        d.halfExtents = glm::max(c.halfSize * pose.scale, glm::vec3(0.005f));
        break;
    }
    d.position = pose.position + pose.rotation * (c.center * pose.scale);
    d.rotation = pose.rotation;
    d.mass = moving ? std::max(0.01f, p.body.mass) : 0.0f;
    d.friction = p.body.friction;
    d.restitution = p.body.bounce;
    d.layers = collisionMask(p.layers, 1u);
    d.collidesWith = collisionMask(p.collidesWith, ~0u);
    live.body = rbm->world().add(d);
    live.bodyScale = pose.scale;
    live.bodyAt = at;
    live.simulating = false;
    live.heldKinematic = false;
    if (live.body == RigidWorld::kNoBody) log::get(name())->warn("prefab {}: its body could not be made (the physics refused the shape)", live.name);
}

void ScriptModule::updatePrefabBodies(float dt) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!models || !rbm) return;
    RigidWorld& world = rbm->world();
    const float step = std::max(dt, 1.0f / 240.0f);
    std::vector<RigidWorld::BodyBox> boxes;
    for (LivePrefab& live : m_livePrefabs) {
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        if (!p) continue;
        const bool held = m_editing && live.source == "editor"; // the editor holds what it placed still
        glm::mat4 at = models->transform(live.instance);
        // The body.
        // A marker (an Empty, a Light, a Camera) shows in the editor only.
        if (p->shape.kind == "marker" && models->instanceVisible(live.instance) == !m_editing) models->setVisible(live.instance, m_editing);
        // A collider on its own is a static body (a floor, a wall); a rigid body says how it moves.
        const bool wantBody = p->body.motion != prefab::Motion::None || p->collider.on;
        if (!wantBody) dropPrefabBody(live);
        else {
            if (live.body != RigidWorld::kNoBody && !world.exists(live.body)) live.body = RigidWorld::kNoBody;
            const CopyPose now = poseOf(at);
            if (live.body != RigidWorld::kNoBody && glm::length(now.scale - live.bodyScale) > 1e-4f && !live.simulating) dropPrefabBody(live);
            if (live.body == RigidWorld::kNoBody) makePrefabBody(live, *p);
            if (live.body != RigidWorld::kNoBody) {
                const bool dynamic = p->body.motion == prefab::Motion::Dynamic;
                const prefab::ColliderInfo& c = p->collider;
                // Where the body's centre is from the model's origin (model space): the file's, or the model box's.
                glm::vec3 centre = c.on && !c.autoFit ? c.center : glm::vec3(0.0f);
                if (!c.on || c.autoFit)
                    if (const ModelData* data = models->model(models->instanceModel(live.instance)); data && data->boundsMax != data->boundsMin) {
                        glm::vec3 lo = data->boundsMin;
                        const glm::vec3 hi = data->boundsMax;
                        if (hi.y - lo.y < 0.02f) lo.y = hi.y - 0.1f;
                        centre = (lo + hi) * 0.5f;
                    }
                if (dynamic && !held) {
                    if (!live.simulating) { // Play: from where it stands now
                        live.simulating = true;
                        live.heldKinematic = false;
                        live.editAt = at;
                        world.setMotion(live.body, RigidWorld::Motion::Dynamic);
                        world.setTransform(live.body, now.position + now.rotation * (centre * now.scale), now.rotation);
                        world.setVelocity(live.body, glm::vec3(0.0f));
                        world.setAngularVelocity(live.body, glm::vec3(0.0f));
                    }
                    // The body moves the model.
                    const glm::quat r = world.rotation(live.body);
                    const glm::vec3 origin = world.position(live.body) - r * (centre * live.bodyScale);
                    at = compose(origin, r, live.bodyScale);
                    models->setTransform(live.instance, at);
                    live.bodyAt = at;
                } else {
                    if (live.simulating) { // the editor is back: where it was put
                        live.simulating = false;
                        at = live.editAt;
                        models->setTransform(live.instance, at);
                        live.bodyAt = glm::mat4(0.0f);
                    }
                    // Held by the editor, a dynamic body is kinematic: gravity can't pull it, things still land on it.
                    if (dynamic && !live.heldKinematic) {
                        world.setMotion(live.body, RigidWorld::Motion::Kinematic);
                        live.heldKinematic = true;
                    }
                    if (at != live.bodyAt) {
                        const CopyPose put = poseOf(at);
                        const glm::vec3 pos = put.position + put.rotation * (centre * put.scale);
                        if (p->body.motion == prefab::Motion::Kinematic && !held) world.moveKinematic(live.body, pos, put.rotation, step);
                        else world.setTransform(live.body, pos, put.rotation);
                        if (dynamic) {
                            world.setVelocity(live.body, glm::vec3(0.0f));
                            world.setAngularVelocity(live.body, glm::vec3(0.0f));
                        }
                        live.bodyAt = at;
                    }
                }
            }
        }
        // The trigger area: characters and bodies whose middle is in its box.
        live.entered = false;
        if (p->trigger.on) {
            const glm::mat4 inv = glm::inverse(at);
            auto inArea = [&](const glm::vec3& w) {
                const glm::vec3 l = glm::vec3(inv * glm::vec4(w, 1.0f)) - p->trigger.center;
                return glm::all(glm::lessThanEqual(glm::abs(l), p->trigger.halfSize));
            };
            std::vector<int> now;
            for (const RigidWorld::CharacterId ch : world.characterIds()) {
                const glm::vec3 feet = world.characterPosition(ch);
                if (inArea(feet) || inArea(feet + glm::vec3(0.0f, 0.9f, 0.0f))) now.push_back(int(ch));
            }
            const glm::vec3 c = glm::vec3(at * glm::vec4(p->trigger.center, 1.0f));
            const float reach = glm::length(glm::vec3(glm::mat3(at) * p->trigger.halfSize)) + 0.01f;
            boxes.clear();
            world.bodiesInBox(c - glm::vec3(reach), c + glm::vec3(reach), boxes);
            for (const RigidWorld::BodyBox& b : boxes)
                if (b.id != live.body && b.motion != RigidWorld::Motion::Static && inArea(b.center)) now.push_back(-1 - int(b.id));
            std::sort(now.begin(), now.end());
            for (int who : now)
                if (!std::binary_search(live.inside.begin(), live.inside.end(), who)) {
                    live.entered = true;
                    if (auto b = m_prefabBehaviours.find(live.name); b != m_prefabBehaviours.end() && b->second.entered)
                        m_vm->callRef(b->second.entered, b->second.source, [&live, who](lua_State* L) {
                            lua_pushinteger(L, lua_Integer(live.instance));
                            lua_createtable(L, 0, 1);
                            lua_pushinteger(L, who >= 0 ? lua_Integer(who) : lua_Integer(-1 - who));
                            lua_setfield(L, -2, who >= 0 ? "character" : "body");
                            return 2;
                        });
                }
            live.inside = std::move(now);
        } else {
            live.inside.clear();
        }
        // The Script component's start and update.
        if (auto b = m_prefabBehaviours.find(live.name); b != m_prefabBehaviours.end() && !held) {
            if (!live.started && b->second.start) {
                live.started = true;
                m_vm->callRef(b->second.start, b->second.source, [&live](lua_State* L) {
                    lua_pushinteger(L, lua_Integer(live.instance));
                    return 1;
                });
            }
            if (b->second.update)
                m_vm->callRef(b->second.update, b->second.source, [&live, dt](lua_State* L) {
                    lua_pushinteger(L, lua_Integer(live.instance));
                    lua_pushnumber(L, double(dt));
                    return 2;
                });
        }
    }
}

// ---------------------------------------------------------------- built-in shapes

bool ScriptModule::writeShapeModel(const prefab::Prefab& p, std::string* why) {
    shapes::Kind kind;
    if (!shapes::fromName(p.shape.kind, kind)) {
        if (why) *why = "\"" + p.shape.kind + "\" is not a built-in shape (cube, sphere, capsule, plane, cylinder, marker)";
        return false;
    }
    const std::string folder = gameFolder();
    if (folder.empty() || p.model.empty() || !insideProject(p.model)) {
        if (why) *why = folder.empty() ? "no project is open" : "the prefab's model is not a path inside the project";
        return false;
    }
    const std::filesystem::path file = std::filesystem::path(folder) / p.model;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    char header[512];
    std::snprintf(header, sizeof header,
                  "%s, %.3g x %.3g x %.3g m: made by the engine (%s, kke::shapes::make) for prefabs/%s.prefab.json.\n"
                  "Change its size in the editor's Inspector (Shape) and this file is made again.\n"
                  "To shape it by hand instead, set the prefab's \"shape\" aside first, or your change is written over.",
                  p.shape.kind.c_str(), double(p.shape.size.x), double(p.shape.size.y), double(p.shape.size.z), shapes::sourceFile(), p.name.c_str());
    const std::string text = shapes::toObj(shapes::make(kind, p.shape.size, p.shape.segments), header);
    const std::filesystem::path temp = file.string() + ".new";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out) {
            if (why) *why = "could not write " + file.string();
            return false;
        }
    }
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        if (why) *why = "could not write " + file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

void ScriptModule::remakePrefabModel(const std::string& prefabName) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const prefab::Prefab* p = prefabs().get(prefabName);
    if (!models || !p) return;
    // Take the copies off (kept: where they are, how they look, their group and name), free the old model, load the
    // file again and put the copies back under their own ids, so the scene tree, undo and scripts still name them.
    struct Kept {
        ModelModule::InstanceId id;
        glm::mat4 at;
        glm::vec3 tint;
        bool visible;
        std::string group, name;
    };
    std::vector<Kept> kept;
    ModelModule::ModelId old = 0;
    for (LivePrefab& live : m_livePrefabs) {
        if (live.name != prefabName || live.depth > 0) continue;
        const ModelModule::InstanceId id = live.instance;
        old = models->instanceModel(id);
        kept.push_back({ id, models->transform(id), models->instanceTint(id), models->instanceVisible(id), models->group(id), models->name(id) });
        dropPrefabParts(live);
        models->remove(id);
    }
    if (old) models->unload(old);
    std::string why;
    const ModelModule::ModelId fresh = loadAsset(p->model, &why);
    if (!fresh) {
        log::get(name())->warn("prefab {}: its model could not be loaded again: {}", prefabName, why);
        return;
    }
    for (const Kept& k : kept) {
        const ModelModule::InstanceId id = models->spawn(fresh, k.at, k.id);
        models->setTint(id, k.tint);
        models->setVisible(id, k.visible);
        if (!k.group.empty()) models->setGroup(id, k.group);
        if (!k.name.empty()) models->setName(id, k.name);
        for (LivePrefab& live : m_livePrefabs)
            if (live.instance == k.id) {
                live.instance = id;
                makePrefabParts(live);
            }
    }
    spawnNestedPrefabs();
}

bool ScriptModule::scriptBody(uint32_t body, ScriptBodyInfo& out) const {
    for (const Body& b : m_bodies)
        if (b.id == body) {
            out.source = b.source;
            out.line = b.line;
            out.sphere = b.shape == uint8_t(script_net::BodySpawn::Shape::Sphere);
            out.density = b.density;
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- prefab.* components in Lua

void ScriptModule::bindPrefabComponents() {
    ScriptVM& vm = *m_vm;
    auto copyOf = [this](lua_State* L, const char* fn) -> LivePrefab* {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        for (LivePrefab& live : m_livePrefabs)
            if (live.instance == inst) return &live;
        kke::luaError(L, "%s: %d is not a prefab copy (prefab.spawn and the editor's + Add make them)", fn, int(inst));
        return nullptr;
    };
    // prefab.body(copy) -> the copy's physics body (physics.velocity, physics.impulse take it), or nil when it has none.
    vm.registerFunction("prefab", "body", [copyOf](lua_State* L) {
        const LivePrefab* live = copyOf(L, "prefab.body");
        if (live && live->body != RigidWorld::kNoBody) lua_pushinteger(L, lua_Integer(live->body));
        else lua_pushnil(L);
        return 1;
    });
    // prefab.inside(copy) -> { {character = id} or {body = id}, ... }: what is in its trigger area now.
    vm.registerFunction("prefab", "inside", [copyOf](lua_State* L) {
        const LivePrefab* live = copyOf(L, "prefab.inside");
        lua_createtable(L, live ? int(live->inside.size()) : 0, 0);
        if (live)
            for (size_t i = 0; i < live->inside.size(); ++i) {
                const int who = live->inside[i];
                lua_createtable(L, 0, 1);
                lua_pushinteger(L, who >= 0 ? lua_Integer(who) : lua_Integer(-1 - who));
                lua_setfield(L, -2, who >= 0 ? "character" : "body");
                lua_rawseti(L, -2, lua_Integer(i) + 1);
            }
        return 1;
    });
    // prefab.hit(copy [, hits]) -> hits left: a breakable copy breaks (goes) at 0. nil for one that is not breakable.
    vm.registerFunction("prefab", "hit", [this, copyOf](lua_State* L) {
        LivePrefab* live = copyOf(L, "prefab.hit");
        const prefab::Prefab* p = live ? m_prefabLib.get(live->name) : nullptr;
        if (!p || !p->breakable.on) {
            lua_pushnil(L);
            return 1;
        }
        if (live->hitsLeft < 0) live->hitsLeft = p->breakable.hits;
        live->hitsLeft = std::max(0, live->hitsLeft - std::max(1, int(luaL_optinteger(L, 2, 1))));
        const int left = live->hitsLeft;
        if (left == 0)
            if (auto* models = m_app->getModule<ModelModule>()) models->remove(live->instance); // its parts and body go next frame
        lua_pushinteger(L, left);
        return 1;
    });
    // prefab.role(name or copy) -> "prop", "weapon", "tool", "interactable" or "pickup".
    vm.registerFunction("prefab", "role", [this](lua_State* L) {
        std::string prefabName;
        if (lua_type(L, 1) == LUA_TNUMBER) {
            const std::string* p = prefabOf(ModelModule::InstanceId(lua_tointeger(L, 1)));
            if (!p) return luaL_error(L, "prefab.role: %d is not a prefab copy", int(lua_tointeger(L, 1)));
            prefabName = *p;
        } else {
            prefabName = luaL_checkstring(L, 1);
        }
        const prefab::Prefab* p = prefabs().get(prefabName);
        if (!p) return luaL_error(L, "prefab.role: no prefab '%s'", prefabName.c_str());
        lua_pushstring(L, prefab::roleName(p->role));
        return 1;
    });
    // prefab.behaviour(name, {start = fn(copy), update = fn(copy, dt), entered = fn(copy, who)}): the Script component's
    // file says what every copy of the prefab does. A file that runs again (saved) replaces its functions.
    vm.registerFunction("prefab", "behaviour", [this](lua_State* L) {
        const std::string prefabName = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        PrefabBehaviour& b = m_prefabBehaviours[prefabName];
        for (int* r : { &b.start, &b.update, &b.entered })
            if (*r) m_vm->unref(*r);
        b = PrefabBehaviour{};
        b.source = m_vm->currentSource();
        auto take = [&](const char* key, int& out) {
            lua_getfield(L, 2, key);
            if (lua_isfunction(L, -1)) out = m_vm->ref(L, -1);
            lua_pop(L, 1);
        };
        take("start", b.start);
        take("update", b.update);
        take("entered", b.entered);
        for (LivePrefab& live : m_livePrefabs)
            if (live.name == prefabName) live.started = false; // the new start runs for every copy
        return 0;
    });
    // physics.layer(name) -> its bit (1, 2, 4 ...): game.json "collisionLayers", for physics.box{layers = ..., collidesWith = ...}.
    vm.registerFunction("physics", "layer", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(collisionMask({ luaL_checkstring(L, 1) }, 0u)));
        return 1;
    });
    // physics.layers() -> the names of the game's collision layers, first is bit 1.
    vm.registerFunction("physics", "layers", [this](lua_State* L) {
        const std::vector<std::string>& names = collisionLayerNames();
        lua_createtable(L, int(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
}

} // namespace kke
