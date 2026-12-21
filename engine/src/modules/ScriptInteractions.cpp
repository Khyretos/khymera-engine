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
#include "khy/RiderPose.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ModelAsset.h"
#include "khy/ScriptVM.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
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
// A fault in interactions.json goes to the log as an error once (so the Problems panel lists it), and its end once it is
// fixed: Physics 8 on the shadow desktop, "collider": "blob" made every model "not solid" with no word anywhere.
void sayInteractionsFault(const interact::Table& table, std::string& said) {
    if (table.problem() == said) return;
    if (table.problem().empty()) log::get("Scripts")->info("{} loads again", table.file().filename().string());
    else log::get("Scripts")->error("{}: {} (until it is fixed, its shapes are the ones read before, and the editor won't save over it)",
                                    table.file().string(), table.problem());
    said = table.problem();
}
} // namespace

interact::Table& ScriptModule::interactions() {
    const std::string folder = projectFolder(); // the open project (KHY_PROJECT_DIR), where the editor saves
    m_interactions.setFile(folder.empty() ? std::filesystem::path() : std::filesystem::path(folder) / "interactions.json");
    if (m_interactions.all().empty() && m_interactions.problem().empty() && m_interactScan <= 0.0) {
        m_interactions.refresh();
        sayInteractionsFault(m_interactions, m_interactionsSaid);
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
    sayInteractionsFault(m_interactions, m_interactionsSaid);
}

interact::ObjectKey ScriptModule::objectKey(ModelModule::InstanceId instance, glm::vec3* pivot) {
    if (pivot) *pivot = glm::vec3(0.0f);
    const auto it = m_playingObjects.find(instance);
    const interact::Entry* e = it != m_playingObjects.end() ? interactionsOf(instance) : nullptr;
    if (!e) return {};
    interact::ObjectKey key;
    if (const interact::ObjectAnim* a = it->second.anim.empty() ? nullptr : e->anim(it->second.anim)) {
        interact::ObjectAnim looped = *a;
        looped.loop = it->second.loop || a->loop;
        key = looped.at(it->second.time);
        if (pivot) *pivot = a->pivot;
    }
    interact::addMotors(*e, it->second.motors, it->second.motorTime, key);
    if (it->second.rig) // the rig's sticks and arm joints over the animation's angles for the same parts
        for (const auto& [part, degrees] : it->second.rig->key().parts) key.parts[part] = degrees;
    return key;
}

bool ScriptModule::setObjectMotor(ModelModule::InstanceId instance, const std::string& name, bool on) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const interact::Entry* e = models && models->instanceModel(instance) ? interactionsOf(instance) : nullptr;
    const interact::Part* part = e ? e->part(name) : nullptr;
    if (!part || part->motion == interact::PartMotion::None) return false;
    if (on && models->isDeformed(instance) && !m_playingObjects.count(instance)) return false;
    if (!on && !m_playingObjects.count(instance)) return true;
    PlayingObject& p = m_playingObjects[instance];
    auto& list = p.motors;
    const auto at = std::find(list.begin(), list.end(), part->mesh);
    if (on && at == list.end()) list.push_back(part->mesh);
    if (!on && at != list.end()) list.erase(at);
    if (p.anim.empty() && list.empty() && !p.rig) {
        m_playingObjects.erase(instance);
        models->setDeformedVertices(instance, {}, {});
    }
    return true;
}

const vehicle::RigState* ScriptModule::stepObjectRig(ModelModule::InstanceId instance, const std::map<std::string, float>& inputs, float dt, std::string* why) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const interact::Entry* e = models && models->instanceModel(instance) ? interactionsOf(instance) : nullptr;
    if (!e || e->vehicle.empty()) {
        if (why) *why = "this thing has no vehicle rig (Animation Studio, Object tab, Vehicle)";
        return nullptr;
    }
    if (models->isDeformed(instance) && !m_playingObjects.count(instance)) {
        if (why) *why = "physics moves this copy's shape already; its parts cannot move too";
        return nullptr;
    }
    PlayingObject& p = m_playingObjects[instance];
    // A rig made from the entry as it is now: the editor's changes (a joint's limits, a new stick) take at once.
    if (!p.rig) p.rig = std::make_shared<vehicle::Rig>(e->vehicle);
    else if (!(p.rig->vehicle() == e->vehicle)) {
        const vehicle::RigState was = p.rig->state();
        p.rig = std::make_shared<vehicle::Rig>(e->vehicle);
        for (const auto& [name, deg] : was.joints) p.rig->setJoint(name, deg);
    }
    p.rig->step(inputs, dt);
    // Posed now, not at the next update: the editor's Try works on a paused world, where the update does not run.
    if (const ModelData* data = models->model(models->instanceModel(instance))) {
        glm::vec3 pivot;
        const interact::ObjectKey key = objectKey(instance, &pivot);
        std::vector<std::vector<glm::vec3>> pos, nrm;
        if (interact::poseObject(*data, *e, key, pivot, pos, nrm)) models->setDeformedVertices(instance, pos, nrm, true);
    }
    return &p.rig->state();
}

bool ScriptModule::rigRiderPoints(ModelModule::InstanceId instance, VehicleRiderPoints& out) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const interact::Entry* e = models && models->instanceModel(instance) ? interactionsOf(instance) : nullptr;
    if (!e || e->vehicle.empty()) return false;
    const glm::mat4 place = models->transform(instance);
    out = riderPoints(place * objectWhole(instance), e, {});
    glm::vec3 pivot(0.0f);
    const interact::ObjectKey key = m_playingObjects.count(instance) ? objectKey(instance, &pivot) : interact::ObjectKey{};
    // A shape where it is now: moved with the part it rides on (a stick), then the copy's place.
    auto now = [&](const interact::Shape& s) {
        glm::mat4 local = s.local();
        if (!s.part.empty()) local = interact::partOf(*e, key, pivot, s.part) * local;
        return place * local;
    };
    const interact::Vehicle& v = e->vehicle;
    if (const int seat = v.seat.empty() ? -1 : e->find(v.seat); seat >= 0) {
        const interact::Shape& s = e->shapes[size_t(seat)];
        out.seat = now(s) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, s.halfSize.y, 0.0f)); // sat on at its top
        out.clip = s.clip;
        out.standing = false;
    }
    // The sticks' grips: a name that says left or right goes to that hand, the rest fill the free hands in order.
    std::vector<const interact::Shape*> grips;
    for (const interact::VehicleControl& c : v.controls)
        if (const int i = c.hand.empty() ? -1 : e->find(c.hand); i >= 0) grips.push_back(&e->shapes[size_t(i)]);
    auto sideOf = [](const std::string& name) {
        std::string n = name;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
        if (n.find("left") != std::string::npos || (n.size() > 2 && n.compare(n.size() - 2, 2, "_l") == 0)) return 0;
        if (n.find("right") != std::string::npos || (n.size() > 2 && n.compare(n.size() - 2, 2, "_r") == 0)) return 1;
        return -1;
    };
    bool taken[2] = { false, false };
    std::vector<const interact::Shape*> rest;
    auto put = [&](int hand, const interact::Shape& s) {
        const glm::mat4 w = now(s);
        glm::mat3 f(w);
        for (int k = 0; k < 3; ++k) f[k] = glm::normalize(f[k]);
        out.hand[hand] = glm::vec3(w[3]);
        out.hasHand[hand] = true;
        out.handFrame[hand] = f;
        out.handTurned[hand] = true; // the palm lies on the grip as the stick turns it
        out.handRadius[hand] = std::max(s.halfSize.x, 0.0f);
        out.handHalfLength[hand] = std::max(s.halfSize.y, 0.0f);
        out.handRoom[hand] = std::max(s.fingerRoom, 0.0f);
        out.handGrip[hand] = int(s.hand);
        taken[hand] = true;
    };
    for (const interact::Shape* s : grips) {
        const int side = sideOf(s->name);
        if (side >= 0 && !taken[side]) put(side, *s);
        else rest.push_back(s);
    }
    for (const interact::Shape* s : rest)
        for (int hand = 0; hand < 2; ++hand)
            if (!taken[hand]) {
                put(hand, *s);
                break;
            }
    return true;
}

void ScriptModule::stopObjectRig(ModelModule::InstanceId instance) {
    const auto it = m_playingObjects.find(instance);
    if (it == m_playingObjects.end()) return;
    it->second.rig.reset();
    if (it->second.anim.empty() && it->second.motors.empty()) {
        m_playingObjects.erase(it);
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->setDeformedVertices(instance, {}, {});
    }
}

bool ScriptModule::objectRigOn(ModelModule::InstanceId instance) const {
    const auto it = m_playingObjects.find(instance);
    return it != m_playingObjects.end() && it->second.rig != nullptr;
}

bool ScriptModule::objectMotorOn(ModelModule::InstanceId instance, const std::string& name) {
    const auto it = m_playingObjects.find(instance);
    if (it == m_playingObjects.end()) return false;
    const interact::Entry* e = interactionsOf(instance);
    const interact::Part* part = e ? e->part(name) : nullptr;
    return part && std::find(it->second.motors.begin(), it->second.motors.end(), part->mesh) != it->second.motors.end();
}

glm::mat4 ScriptModule::objectWhole(ModelModule::InstanceId instance) {
    if (!m_playingObjects.count(instance)) return glm::mat4(1.0f);
    glm::vec3 pivot;
    const interact::ObjectKey key = objectKey(instance, &pivot);
    return interact::wholeOf(key, pivot);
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
        const interact::ObjectAnim* a = e && !p.anim.empty() ? e->anim(p.anim) : nullptr;
        if (!a) p.anim.clear();
        if (!e || (!a && p.motors.empty() && !p.rig)) { // the copy is gone, or its animation was taken away and no motor or rig runs
            if (data) models->setDeformedVertices(inst, {}, {});
            it = m_playingObjects.erase(it);
            continue;
        }
        if (!p.motors.empty()) p.motorTime += dt;
        bool moved = !p.motors.empty() || p.rig;
        if (a && !p.done) {
            moved = true;
            p.time += dt * p.speed;
            const float len = a->length();
            if (!(p.loop || a->loop) && (p.time >= len || p.time < 0.0f)) {
                p.time = std::clamp(p.time, 0.0f, len);
                p.done = true; // posed at its last key below, then kept
            }
        }
        if (moved) {
            glm::vec3 pivot;
            const interact::ObjectKey key = objectKey(inst, &pivot);
            std::vector<std::vector<glm::vec3>> pos, nrm;
            if (interact::poseObject(*data, *e, key, pivot, pos, nrm)) models->setDeformedVertices(inst, pos, nrm, true);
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

// A body shape as the physics takes it, for a copy standing at `at` (its model's own data for the convex and exact
// forms). `local` is what follows the copy when it moves: the shape's own frame, or the copy's for the model's own form.
void bodyFor(const interact::Shape& s, const glm::mat4& at, const ModelData* data, RigidWorld::BodyDesc& d, glm::mat4& local) {
    d.motion = RigidWorld::Motion::Kinematic;
    local = s.local();
    glm::vec3 half;
    boxAt(at * local, s.halfSize, d.position, d.rotation, half);
    switch (s.bodyForm) {
    case interact::BodyForm::Sphere:
        d.shape = RigidWorld::Shape::Sphere;
        d.radius = std::max({ half.x, half.y, half.z });
        return;
    case interact::BodyForm::Capsule:
        d.shape = RigidWorld::Shape::Capsule;
        d.radius = std::max(half.x, half.z);
        d.halfHeight = std::max(0.0f, half.y - d.radius);
        return;
    case interact::BodyForm::Convex:
    case interact::BodyForm::Exact: {
        if (!data || data->meshes.empty()) break; // no model data: its box
        // The model's own points (or triangles), in its own space with the copy's scale: placed where the copy stands.
        local = glm::mat4(1.0f);
        glm::vec3 scale;
        boxAt(at, glm::vec3(1.0f), d.position, d.rotation, scale);
        const bool exact = s.bodyForm == interact::BodyForm::Exact;
        for (const ModelMesh& mesh : data->meshes) {
            const uint32_t base = uint32_t(d.points.size());
            for (const ModelVertex& v : mesh.vertices) d.points.push_back(v.position * scale);
            if (exact)
                for (uint32_t i : mesh.indices) d.indices.push_back(base + i);
        }
        d.shape = exact ? RigidWorld::Shape::Mesh : RigidWorld::Shape::ConvexHull;
        if ((exact && d.indices.size() >= 3) || (!exact && d.points.size() >= 4)) return;
        d.points.clear();
        d.indices.clear();
        local = s.local();
        boxAt(at * local, s.halfSize, d.position, d.rotation, half);
        break;
    }
    default:
        break;
    }
    d.shape = RigidWorld::Shape::Box;
    d.halfExtents = half;
}
} // namespace

void ScriptModule::dropAssetBodies() {
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (rbm)
        for (const AssetBodies& a : m_assetBodies)
            for (uint32_t b : a.bodies)
                rbm->world().remove(b); // a taken-out one too: it does not exist() but is kept (G984 round 2)
    m_assetBodies.clear();
}

void ScriptModule::syncAssetBodies(bool paused) {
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
                if (m_bakedAway.count(id)) continue; // G899: moved into the scene, its copy there has the colliders
                AssetBodies a;
                a.instance = id;
                a.at = models->transform(id);
                const ModelData* data = models->model(models->instanceModel(id));
                for (const interact::Shape& s : e->shapes) {
                    if (s.kind != interact::ShapeKind::Body) continue;
                    RigidWorld::BodyDesc d;
                    glm::mat4 local;
                    bodyFor(s, a.at, data, d, local); // a box, a sphere, a capsule, or the model's own convex hull or triangles
                    a.bodies.push_back(world.add(d));
                    a.local.push_back(local);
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
            // Paused, no step comes to carry a driven body there (G924: the collider stayed where the copy had been).
            if (paused) world.setTransform(a.bodies[i], centre, turn);
            else world.moveKinematic(a.bodies[i], centre, turn, std::max(m_dt, 1.0f / 240.0f));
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
        if (const auto was = m_playingObjects.find(inst); was != m_playingObjects.end()) { // its motors keep running
            p.motors = was->second.motors;
            p.motorTime = was->second.motorTime;
        }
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
        if (it == m_playingObjects.end() || it->second.anim.empty()) return 0;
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
    // Where a shape is now on a copy: its place on the thing, moved with the part it rides on (a stroking chisel) and the
    // thing's own animation, then the copy's place in the world.
    auto shapeNow = [this, models](ModelModule::InstanceId inst, const interact::Entry& e, const interact::Shape& s) {
        glm::mat4 local = s.local();
        if (m_playingObjects.count(inst)) {
            glm::vec3 pivot;
            const interact::ObjectKey key = objectKey(inst, &pivot);
            local = interact::partOf(e, key, pivot, s.part) * local;
        }
        return models->transform(inst) * local;
    };
    // One shape as a table: name, id, kind, pos, forward, up, and impulse and radius for an impact point.
    auto pushShape = [shapeNow](lua_State* L, ModelModule::InstanceId inst, const interact::Entry& e, const interact::Shape& s) {
        const glm::mat4 w = shapeNow(inst, e, s);
        lua_createtable(L, 0, 9);
        lua_pushstring(L, s.name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, s.uuid.c_str());
        lua_setfield(L, -2, "id");
        lua_pushstring(L, interact::kindName(s.kind));
        lua_setfield(L, -2, "kind");
        ScriptVM::pushVec3(L, glm::vec3(w[3]));
        lua_setfield(L, -2, "pos");
        ScriptVM::pushVec3(L, unit(glm::vec3(w[2]), { 0.0f, 0.0f, 1.0f }));
        lua_setfield(L, -2, "forward");
        ScriptVM::pushVec3(L, unit(glm::vec3(w[1]), { 0.0f, 1.0f, 0.0f }));
        lua_setfield(L, -2, "up");
        if (!s.part.empty()) {
            lua_pushstring(L, s.part.c_str());
            lua_setfield(L, -2, "part");
        }
        if (s.impact) {
            lua_pushnumber(L, double(s.impactImpulse));
            lua_setfield(L, -2, "impulse");
            lua_pushnumber(L, double(s.impactRadius));
            lua_setfield(L, -2, "radius");
            lua_pushstring(L, interact::impactFormName(s.impactForm));
            lua_setfield(L, -2, "form");
            lua_pushstring(L, s.impactMaterial.c_str());
            lua_setfield(L, -2, "material");
            lua_pushnumber(L, double(s.impactSpeed));
            lua_setfield(L, -2, "speed");
            lua_pushnumber(L, double(s.impactContactRadius()));
            lua_setfield(L, -2, "contact");
            if (s.impactForm == interact::ImpactForm::Line) {
                // The edge's two ends where they are now (along the shape's x).
                const glm::vec3 along = glm::vec3(w[0]) * (0.5f * s.impactLength), at = glm::vec3(w[3]);
                ScriptVM::pushVec3(L, at - along);
                lua_setfield(L, -2, "a");
                ScriptVM::pushVec3(L, at + along);
                lua_setfield(L, -2, "b");
                lua_pushnumber(L, double(s.impactLength));
                lua_setfield(L, -2, "length");
            }
        }
    };
    // interact.point(inst, name_or_id) -> {name, id, kind, pos, forward, up [, part, impulse, radius]} where that shape
    // (a grip, a slot, the jackhammer's tip) is now, or nil when the thing has none of that name or id.
    vm.registerFunction("interact", "point", [this, instanceArg, pushShape](lua_State* L) {
        const auto inst = instanceArg(L, "interact.point");
        const interact::Entry* e = interactionsOf(inst);
        const interact::Shape* sh = e ? e->shape(luaL_checkstring(L, 2)) : nullptr;
        if (!sh) return 0;
        pushShape(L, inst, *e, *sh);
        return 1;
    });
    // interact.impacts(inst) -> { {name, id, pos, forward, impulse, radius}, ... }: the thing's impact points (its
    // Animation editor's Object tab, "Impact point") where they are now, moving with their parts. A game hits the world
    // there (breakable.hit, rigid.impulse): a drill's bit, a jackhammer's chisel, a hammer's face.
    vm.registerFunction("interact", "impacts", [this, instanceArg, pushShape](lua_State* L) {
        const auto inst = instanceArg(L, "interact.impacts");
        const interact::Entry* e = interactionsOf(inst);
        lua_createtable(L, 0, 0);
        if (!e) return 1;
        int n = 0;
        for (const interact::Shape& sh : e->shapes) {
            if (!sh.impact) continue;
            pushShape(L, inst, *e, sh);
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // interact.poses(inst) -> { {name, id}, ... }: the thing's named key poses (Animation editor, Interactions: Keep pose),
    // in order. interact.pose(inst, name_or_id) -> {name, id, points = { hand_l = {name, id, kind, pos, forward, up}, ...}}
    // with each body point of that pose where it is now in the world, or nil when it has no such pose. A game (or the
    // in-betweens) moves a body between them: idle to aim, a wheelbarrow's dump start to dump_end.
    vm.registerFunction("interact", "poses", [this, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.poses");
        const interact::Entry* e = interactionsOf(inst);
        lua_createtable(L, e ? int(e->poses.size()) : 0, 0);
        if (!e) return 1;
        for (size_t i = 0; i < e->poses.size(); ++i) {
            lua_createtable(L, 0, 2);
            lua_pushstring(L, e->poses[i].name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, e->poses[i].uuid.c_str());
            lua_setfield(L, -2, "id");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    auto pushPose = [pushShape](lua_State* L, ModelModule::InstanceId inst, const interact::Entry* e, const interact::KeyPose* k) {
        lua_createtable(L, 0, 3);
        lua_pushstring(L, k->name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, k->uuid.c_str());
        lua_setfield(L, -2, "id");
        lua_createtable(L, 0, int(k->shapes.size()));
        for (const interact::Shape& sh : k->shapes) {
            pushShape(L, inst, *e, sh);
            lua_setfield(L, -2, sh.name.c_str());
        }
        lua_setfield(L, -2, "points");
    };
    vm.registerFunction("interact", "pose", [this, instanceArg, pushPose](lua_State* L) {
        const auto inst = instanceArg(L, "interact.pose");
        const interact::Entry* e = interactionsOf(inst);
        const interact::KeyPose* k = e ? e->keyPose(luaL_checkstring(L, 2)) : nullptr;
        if (!k) return 0;
        pushPose(L, inst, e, k);
        return 1;
    });
    // interact.between(inst, from, to, t) -> the same table as interact.pose, for the body part way from key pose `from`
    // to key pose `to` (names or ids; t 0..1): the in-betweens. Limbs lead and the body follows, turns take the short way,
    // hands and elbows go round the body, not through it. nil when the thing lacks either pose.
    vm.registerFunction("interact", "between", [this, instanceArg, pushPose](lua_State* L) {
        const auto inst = instanceArg(L, "interact.between");
        const interact::Entry* e = interactionsOf(inst);
        const interact::KeyPose* a = e ? e->keyPose(luaL_checkstring(L, 2)) : nullptr;
        const interact::KeyPose* b = e ? e->keyPose(luaL_checkstring(L, 3)) : nullptr;
        if (!a || !b) return 0;
        interact::KeyPose k = interact::inBetween(*a, *b, float(luaL_checknumber(L, 4)));
        k.name = a->name + ">" + b->name;
        pushPose(L, inst, e, &k);
        return 1;
    });
    // interact.blow(inst, impact, material [, {thickness, size}]) -> {kind, radius, depth, energy, force, cuts}: what one
    // blow of the thing's impact point `impact` (name or id: a chisel's edge, a jackhammer's tip) does to `material`
    // (a materials id: "stone"), as materials.impact says, with the impact's form, impulse, speed and its own material.
    // A softer hitter than the target glances off: kind "none", cuts false (a wooden mallet on rock). nil when the
    // thing has no such impact point or a material is unknown.
    vm.registerFunction("interact", "blow", [this, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.blow");
        const interact::Entry* e = interactionsOf(inst);
        const interact::Shape* sh = e ? e->shape(luaL_checkstring(L, 2)) : nullptr;
        if (!sh || !sh->impact) return 0;
        float thickness = 0.0f, size = 1.0f;
        if (lua_istable(L, 4)) {
            thickness = ScriptVM::fieldNumber(L, 4, "thickness", thickness);
            size = ScriptVM::fieldNumber(L, 4, "size", size);
        }
        MaterialInfo::Response r;
        bool cuts = false;
        if (!interact::impactBlow(*sh, luaL_checkstring(L, 3), thickness, size, r, &cuts)) return 0;
        static const char* kKinds[] = { "none", "chip", "break", "shatter", "dent", "tear" };
        lua_createtable(L, 0, 6);
        lua_pushstring(L, kKinds[int(r.kind)]);
        lua_setfield(L, -2, "kind");
        lua_pushnumber(L, double(r.radius));
        lua_setfield(L, -2, "radius");
        lua_pushnumber(L, double(r.depth));
        lua_setfield(L, -2, "depth");
        lua_pushnumber(L, double(r.energy));
        lua_setfield(L, -2, "energy");
        lua_pushnumber(L, double(r.force));
        lua_setfield(L, -2, "force");
        lua_pushboolean(L, cuts);
        lua_setfield(L, -2, "cuts");
        return 1;
    });
    // interact.motor(inst, part, on) -> boolean: runs (or stops) a part's own motion as its Object tab sets it (a drill's
    // bit spinning, a jackhammer's chisel stroking, a wheel spinning). `part`: the mesh part's name or its id. False when
    // the part has no motion.
    vm.registerFunction("interact", "motor", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.motor");
        const std::string name = luaL_checkstring(L, 2);
        const bool on = lua_toboolean(L, 3);
        if (on && models->isDeformed(inst) && !m_playingObjects.count(inst))
            khy::luaError(L, "interact.motor: physics moves this copy's shape already; its parts cannot move too");
        lua_pushboolean(L, setObjectMotor(inst, name, on));
        return 1;
    });
    // interact.vehicle(inst) -> {seat, drive, maxSpeed, turnRate, hud, eye, look, chase, controls = {{name, id, part, hand,
    // input, min, max}...}, joints = {{name, id, part, input, min, max, speed, spin}...}} or nil: its vehicle rig as the
    // Object tab sets it (KD gap 3). eye, look and chase are where they are now (the cockpit camera, the chase camera).
    vm.registerFunction("interact", "vehicle", [this, models, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.vehicle");
        const interact::Entry* e = interactionsOf(inst);
        if (!e || e->vehicle.empty()) {
            lua_pushnil(L);
            return 1;
        }
        const interact::Vehicle& v = e->vehicle;
        const glm::mat4 at = models->transform(inst) * objectWhole(inst);
        lua_createtable(L, 0, 12);
        lua_pushstring(L, v.seat.c_str());
        lua_setfield(L, -2, "seat");
        lua_pushstring(L, interact::driveKindName(v.drive));
        lua_setfield(L, -2, "drive");
        lua_pushnumber(L, double(v.maxSpeed));
        lua_setfield(L, -2, "maxSpeed");
        lua_pushnumber(L, double(v.turnRate));
        lua_setfield(L, -2, "turnRate");
        lua_pushboolean(L, v.hud);
        lua_setfield(L, -2, "hud");
        ScriptVM::pushVec3(L, glm::vec3(at * glm::vec4(v.cockpitEye, 1.0f)));
        lua_setfield(L, -2, "eye");
        ScriptVM::pushVec3(L, unit(glm::mat3(at) * v.cockpitLook, { 0.0f, 0.0f, 1.0f }));
        lua_setfield(L, -2, "look");
        ScriptVM::pushVec3(L, glm::vec3(at * glm::vec4(v.chaseOffset, 1.0f)));
        lua_setfield(L, -2, "chase");
        lua_createtable(L, int(v.controls.size()), 0);
        for (size_t i = 0; i < v.controls.size(); ++i) {
            const interact::VehicleControl& c = v.controls[i];
            lua_createtable(L, 0, 7);
            lua_pushstring(L, c.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, c.uuid.c_str());
            lua_setfield(L, -2, "id");
            lua_pushstring(L, c.part.c_str());
            lua_setfield(L, -2, "part");
            lua_pushstring(L, c.hand.c_str());
            lua_setfield(L, -2, "hand");
            lua_pushstring(L, c.input.c_str());
            lua_setfield(L, -2, "input");
            lua_pushnumber(L, double(c.minDegrees));
            lua_setfield(L, -2, "min");
            lua_pushnumber(L, double(c.maxDegrees));
            lua_setfield(L, -2, "max");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "controls");
        lua_createtable(L, int(v.joints.size()), 0);
        for (size_t i = 0; i < v.joints.size(); ++i) {
            const interact::VehicleJoint& j = v.joints[i];
            lua_createtable(L, 0, 8);
            lua_pushstring(L, j.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, j.uuid.c_str());
            lua_setfield(L, -2, "id");
            lua_pushstring(L, j.part.c_str());
            lua_setfield(L, -2, "part");
            lua_pushstring(L, j.input.c_str());
            lua_setfield(L, -2, "input");
            lua_pushnumber(L, double(j.minDegrees));
            lua_setfield(L, -2, "min");
            lua_pushnumber(L, double(j.maxDegrees));
            lua_setfield(L, -2, "max");
            lua_pushnumber(L, double(j.speed));
            lua_setfield(L, -2, "speed");
            lua_pushboolean(L, j.spin);
            lua_setfield(L, -2, "spin");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "joints");
        return 1;
    });
    // interact.rig(inst, inputs, dt) -> {speed, turn, controls = {name = -1..1}, joints = {name = degrees}}: one step of
    // its vehicle rig from the game's input axes ({left_y = 0.5, boom = -1, ...}): the sticks follow, the arm joints turn
    // and the parts move (each after the part it hangs from); speed (m/s forward) and turn (degrees a second, + right)
    // are for the game to move the body with. interact.rig(inst, nil) stops it (the parts stay where they are not).
    vm.registerFunction("interact", "rig", [this, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.rig");
        if (lua_isnoneornil(L, 2)) {
            stopObjectRig(inst);
            lua_pushnil(L);
            return 1;
        }
        luaL_checktype(L, 2, LUA_TTABLE);
        const float dt = float(luaL_optnumber(L, 3, 1.0 / 60.0));
        std::map<std::string, float> inputs;
        lua_pushnil(L);
        while (lua_next(L, 2) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_isnumber(L, -1)) inputs[lua_tostring(L, -2)] = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        std::string why;
        const vehicle::RigState* state = stepObjectRig(inst, inputs, dt, &why);
        if (!state) khy::luaError(L, "interact.rig: %s", why.c_str());
        const vehicle::RigState& s = *state;
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, double(s.speed));
        lua_setfield(L, -2, "speed");
        lua_pushnumber(L, double(s.turn));
        lua_setfield(L, -2, "turn");
        lua_createtable(L, 0, int(s.controls.size()));
        for (const auto& [name, d] : s.controls) {
            lua_pushnumber(L, double(d));
            lua_setfield(L, -2, name.c_str());
        }
        lua_setfield(L, -2, "controls");
        lua_createtable(L, 0, int(s.joints.size()));
        for (const auto& [name, d] : s.joints) {
            lua_pushnumber(L, double(d));
            lua_setfield(L, -2, name.c_str());
        }
        lua_setfield(L, -2, "joints");
        return 1;
    });
    // interact.parts(inst) -> { {name, id, kind, motion, rate, travel, running}, ... }: the thing's marked parts.
    vm.registerFunction("interact", "parts", [this, instanceArg](lua_State* L) {
        const auto inst = instanceArg(L, "interact.parts");
        const interact::Entry* e = interactionsOf(inst);
        lua_createtable(L, 0, 0);
        if (!e) return 1;
        const auto playing = m_playingObjects.find(inst);
        for (size_t i = 0; i < e->parts.size(); ++i) {
            const interact::Part& part = e->parts[i];
            lua_createtable(L, 0, 7);
            lua_pushstring(L, part.mesh.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, part.uuid.c_str());
            lua_setfield(L, -2, "id");
            lua_pushstring(L, interact::partKindName(part.kind));
            lua_setfield(L, -2, "kind");
            lua_pushstring(L, interact::partMotionName(part.motion));
            lua_setfield(L, -2, "motion");
            lua_pushnumber(L, double(part.rate));
            lua_setfield(L, -2, "rate");
            lua_pushnumber(L, double(part.travel));
            lua_setfield(L, -2, "travel");
            const bool running = playing != m_playingObjects.end() &&
                                 std::find(playing->second.motors.begin(), playing->second.motors.end(), part.mesh) != playing->second.motors.end();
            lua_pushboolean(L, running);
            lua_setfield(L, -2, "running");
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
            lua_createtable(L, 0, 9);
            lua_pushstring(L, s.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, s.uuid.c_str());
            lua_setfield(L, -2, "id");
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
        t.condition = ScriptVM::fieldNumber(L, table, "condition", t.condition);
        t.detail = ScriptVM::fieldString(L, table, "detail", t.detail);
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
    // callout.show(key, { pos = Vec, name, condition, detail, input, label, cross, viewMin, viewMax }): the pickup
    // callout (a dot on pos, a line to a label beside the crosshair), every frame the thing is in reach.
    vm.registerFunction("callout", "show", [this](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        auto* cm = m_app->getModule<CalloutModule>();
        if (!cm) {
            lua_pushnil(L);
            lua_pushstring(L, "this game has no CalloutModule (add it in main.cpp)");
            return 2;
        }
        Callout c;
        c.world = ScriptVM::fieldVec3(L, 2, "pos", c.world);
        c.name = ScriptVM::fieldString(L, 2, "name", c.name);
        c.condition = ScriptVM::fieldNumber(L, 2, "condition", c.condition);
        c.detail = ScriptVM::fieldString(L, 2, "detail", c.detail);
        c.input = ScriptVM::fieldString(L, 2, "input", c.input);
        c.label = ScriptVM::fieldString(L, 2, "label", c.label);
        const glm::vec3 cross = ScriptVM::fieldVec3(L, 2, "cross", glm::vec3(c.cross, 0.0f));
        const glm::vec3 vmin = ScriptVM::fieldVec3(L, 2, "viewMin", glm::vec3(c.viewMin, 0.0f));
        const glm::vec3 vmax = ScriptVM::fieldVec3(L, 2, "viewMax", glm::vec3(c.viewMax, 0.0f));
        c.cross = { cross.x, cross.y };
        c.viewMin = { vmin.x, vmin.y };
        c.viewMax = { vmax.x, vmax.y };
        cm->show(key, c);
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("callout", "hide", [this](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        if (auto* cm = m_app->getModule<CalloutModule>()) cm->hide(key);
        return 0;
    });
    // callout.look{ accent = Vec, line = Vec, lineWidth, dot, gap, hold, upper, enabled }
    vm.registerFunction("callout", "look", [this](lua_State* L) {
        auto* cm = m_app->getModule<CalloutModule>();
        if (!cm) return 0;
        CalloutModule::Settings& st = cm->settings();
        if (lua_istable(L, 1)) {
            st.accent = ScriptVM::fieldVec3(L, 1, "accent", st.accent);
            st.line = ScriptVM::fieldVec3(L, 1, "line", st.line);
            st.lineWidth = ScriptVM::fieldNumber(L, 1, "lineWidth", st.lineWidth);
            st.dot = ScriptVM::fieldNumber(L, 1, "dot", st.dot);
            st.gap = ScriptVM::fieldNumber(L, 1, "gap", st.gap);
            st.hold = ScriptVM::fieldNumber(L, 1, "hold", st.hold);
            st.upper = ScriptVM::fieldBool(L, 1, "upper", st.upper);
            st.enabled = ScriptVM::fieldBool(L, 1, "enabled", st.enabled);
        }
        lua_pushboolean(L, st.enabled);
        return 1;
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
