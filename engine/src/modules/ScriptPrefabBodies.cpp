// Prefab components at run time (khy/Prefab.h "Components", docs/EDITOR.md "Components"): a copy whose prefab has a
// rigid body stands in the physics with its collider; a trigger area notices who is in it; a breakable one counts its
// hits; a Script component's prefab.behaviour runs for every copy.
//
// The editor and Play: while the editor is open, a copy the editor placed holds still where it was put (its body is
// kept there, so things still land on it), and a dynamic one starts moving only when the editor steps aside (Play,
// F5). When the editor comes back (F2) it goes back to where it was put, so a test can be run again and again. Copies
// a script made are the game's own: they move whenever the game runs.
#include "khy/PrefabScriptRules.h"
#include "khy/Isolation.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Layers.h"

#include "khy/AnimPlayer.h"
#include "khy/JumpArms.h"
#include "khy/Application.h"
#include "khy/GameManifest.h"
#include "khy/Log.h"
#include "khy/Mood.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/ModelCache.h"
#include "khy/ScriptBodySpawn.h"
#include "khy/ShapeMesh.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace khy {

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

// Fits kept on disk between starts (shapefit::FitCache, next to the model cache): CB's props fitted on every start (G376).
// Used on the main thread only; shapes.prefit's workers only fit and hand their results back.
shapefit::FitCache& fitCache() {
    static shapefit::FitCache cache([] {
        const std::string models = modelcache::folder();
        return models.empty() ? std::string() : (std::filesystem::path(models).parent_path() / "shape-fits.bin").string();
    }());
    return cache;
}

// shapes.fit / shapes.prefit options table at idx: parts, coverage, grid.
void readFitOptions(lua_State* L, int idx, shapefit::Options& o, const char* fn) {
    if (!lua_istable(L, idx)) return;
    o.maxParts = int(ScriptVM::fieldNumber(L, idx, "parts", float(o.maxParts)));
    o.coverage = ScriptVM::fieldNumber(L, idx, "coverage", o.coverage);
    o.grid = int(ScriptVM::fieldNumber(L, idx, "grid", float(o.grid)));
    if (o.maxParts < 1 || o.maxParts > 12) luaL_error(L, "%s: parts is from 1 to 12, not %d", fn, o.maxParts);
    if (!(o.coverage >= 0.5f && o.coverage <= 1.0f)) luaL_error(L, "%s: coverage is from 0.5 to 1", fn);
    if (o.grid < 8 || o.grid > 96) luaL_error(L, "%s: grid is from 8 to 96, not %d", fn, o.grid);
}

RigidWorld::Motion motionOf(prefab::Motion m) {
    switch (m) {
    case prefab::Motion::Dynamic: return RigidWorld::Motion::Dynamic;
    case prefab::Motion::Kinematic: return RigidWorld::Motion::Kinematic;
    default: return RigidWorld::Motion::Static;
    }
}

// Where a copy's body centre is from the model's origin (model space): the file's collider centre, or the model box's.
glm::vec3 bodyCentre(const prefab::Prefab& p, const ModelData* data) {
    const prefab::ColliderInfo& c = p.collider;
    glm::vec3 centre = c.on && !c.autoFit ? c.center : glm::vec3(0.0f);
    if ((!c.on || c.autoFit) && data && data->boundsMax != data->boundsMin) {
        glm::vec3 lo = data->boundsMin;
        const glm::vec3 hi = data->boundsMax;
        if (hi.y - lo.y < 0.02f) lo.y = hi.y - 0.1f;
        centre = (lo + hi) * 0.5f;
    }
    return centre;
}

} // namespace

const std::vector<std::string>& ScriptModule::collisionLayerNames() {
    if (!m_layerNamesRead) {
        m_layerNamesRead = true;
        const GameManifest manifest = currentProjectManifest(gameFolder());
        m_layerNames = manifest.collisionLayers;
        m_layerPairsOff = manifest.layerPairsOff;
        m_seeThroughLayers = manifest.seeThroughLayers;
        if (m_layerNames.empty()) m_layerNames = { "Default" };
    }
    return m_layerNames;
}

const std::vector<std::pair<std::string, std::string>>& ScriptModule::layerPairsOff() {
    collisionLayerNames(); // reads both
    return m_layerPairsOff;
}

const std::vector<std::string>& ScriptModule::seeThroughLayers() {
    collisionLayerNames(); // reads all three
    return m_seeThroughLayers;
}

uint32_t ScriptModule::seeThroughMask() {
    const std::vector<std::string>& names = seeThroughLayers();
    return khy::layers::maskOf(names, collisionLayerNames()); // none named: 0, nothing is cut
}

uint32_t ScriptModule::defaultCollidesWith(uint32_t layers) {
    return khy::layers::touchesByDefault(layers, collisionLayerNames(), layerPairsOff());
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

uint32_t ScriptModule::layerMaskAt(lua_State* L, int index, const char* fn) {
    if (lua_isnumber(L, index)) return uint32_t(lua_tointeger(L, index));
    std::vector<std::string> names;
    if (lua_isstring(L, index)) names.emplace_back(lua_tostring(L, index));
    else if (lua_istable(L, index))
        for (lua_Integer i = 1;; ++i) {
            lua_rawgeti(L, index, i);
            const bool done = !lua_isstring(L, -1);
            if (!done) names.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
            if (done) break;
        }
    else khy::luaError(L, "%s: give a layer's name, a list of names or a mask (physics.layer)", fn);
    const std::vector<std::string>& all = collisionLayerNames();
    for (const std::string& n : names)
        if (std::find(all.begin(), all.end(), n) == all.end())
            khy::luaError(L, "%s: no collision layer \"%s\" (game.json \"collisionLayers\"; physics.layers() lists them)", fn, n.c_str());
    return collisionMask(names, 0u);
}

uint32_t ScriptModule::prefabBody(ModelModule::InstanceId instance) const {
    for (const LivePrefab& live : m_livePrefabs)
        if (live.instance == instance) return live.body;
    return RigidWorld::kNoBody;
}

bool ScriptModule::isPrefabBody(uint32_t body) const {
    if (body == RigidWorld::kNoBody) return false;
    for (const LivePrefab& live : m_livePrefabs)
        if (live.body == body) return true;
    return false;
}

ModelModule::InstanceId ScriptModule::prefabCopyOfBody(uint32_t body, bool* falls) const {
    if (falls) *falls = false;
    if (body == RigidWorld::kNoBody) return 0;
    for (const LivePrefab& live : m_livePrefabs)
        if (live.body == body) {
            if (falls) *falls = live.heldKinematic || live.simulating;
            return live.instance;
        }
    return 0;
}

void ScriptModule::dropPrefabBody(LivePrefab& live) {
    if (live.body == RigidWorld::kNoBody) return;
    // Not only when it exists(): a body taken out of the physics for an edit (setInWorld false) does not "exist" but is
    // still kept, and counted; remove() deletes a taken-out one too (G984 round 2: kept ones were left behind).
    if (auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr) rbm->world().remove(live.body);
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
    if (!c.on || (c.autoFit && c.shape != prefab::ColliderShape::Fitted)) {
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
    case prefab::ColliderShape::Fitted:
        if (!c.parts.empty()) { // the fitted parts, one hull each, glued into one body (khy/ShapeFit.h)
            d.shape = RigidWorld::Shape::Compound;
            for (const shapefit::Frustum& part : c.parts) {
                std::vector<glm::vec3> hull = shapefit::hullPoints(part);
                for (glm::vec3& point : hull) point = (point - c.center) * pose.scale;
                d.parts.push_back(std::move(hull));
            }
            break;
        }
        d.shape = RigidWorld::Shape::Box; // no parts yet: the model's box
        d.halfExtents = glm::max(c.halfSize * pose.scale, glm::vec3(0.005f));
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
        if (moving && data) { // a moving body can't have loose triangles: the tightest lump round its corners (exact for a triangle)
            d.shape = RigidWorld::Shape::ConvexHull;
            for (const ModelMesh& mesh : data->meshes)
                for (const ModelVertex& v : mesh.vertices) d.points.push_back((v.position - c.center) * pose.scale);
            if (d.points.size() >= 4) break;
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
    d.layers = live.layersSet ? live.layers : collisionMask(p.layers, 1u);
    d.collidesWith = live.layersSet ? live.collidesWith : collisionMask(p.collidesWith, defaultCollidesWith(d.layers));
    live.body = rbm->world().add(d);
    live.bodyScale = pose.scale;
    live.bodyAt = at;
    live.simulating = false;
    live.heldKinematic = false;
    if (live.body == RigidWorld::kNoBody) log::get(name())->warn("prefab {}: its body could not be made (the physics refused the shape)", live.name);
}

// Paused (the editor's pause), update() does not run, so updatePrefabBodies does not either: a copy made or given a body
// then had none until Play, and a copy moved then left its body where it was (G924 on dbd4c24c8). Only the bodies are
// looked after here, nothing of the game: each copy that should have one gets it, and a body is put where its model is
// now, standing still. A running game's dynamic body that was moved goes on from there when the game goes on.
void ScriptModule::holdPrefabBodiesPaused() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!models || !rbm) return;
    RigidWorld& world = rbm->world();
    for (LivePrefab& live : m_livePrefabs) {
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        if (!p || live.collected || !models->instanceModel(live.instance)) continue;
        if (p->body.motion == prefab::Motion::None && !p->collider.on) {
            dropPrefabBody(live);
            continue;
        }
        if (live.body != RigidWorld::kNoBody && !world.exists(live.body)) live.body = RigidWorld::kNoBody;
        const glm::mat4 at = models->transform(live.instance);
        const CopyPose now = poseOf(at);
        if (live.body != RigidWorld::kNoBody && glm::length(now.scale - live.bodyScale) > 1e-4f && !live.simulating) dropPrefabBody(live);
        const bool dynamic = p->body.motion == prefab::Motion::Dynamic;
        if (live.body == RigidWorld::kNoBody) {
            makePrefabBody(live, *p); // where the model stands (bodyAt = its transform)
            if (live.body == RigidWorld::kNoBody) continue;
            if (dynamic && m_editing && live.source == "editor") { // held still, as updatePrefabBodies holds it
                world.setMotion(live.body, RigidWorld::Motion::Kinematic);
                live.heldKinematic = true;
            }
            continue;
        }
        if (at == live.bodyAt) continue;
        const glm::vec3 centre = bodyCentre(*p, models->model(models->instanceModel(live.instance)));
        world.setTransform(live.body, now.position + now.rotation * (centre * now.scale), now.rotation);
        if (dynamic) {
            world.setVelocity(live.body, glm::vec3(0.0f));
            world.setAngularVelocity(live.body, glm::vec3(0.0f));
        }
        live.bodyAt = at;
    }
}

void ScriptModule::updatePrefabBodies(float dt) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!models || !rbm) return;
    RigidWorld& world = rbm->world();
    const float step = std::max(dt, 1.0f / 240.0f);
    std::vector<RigidWorld::BodyBox> boxes;
    // The editor is back: every pickup comes back and the score starts again.
    if (m_editing && m_pickupsLive) {
        m_pickupsLive = false;
        m_score = 0;
        m_scoreWon = false;
        for (LivePrefab& live : m_livePrefabs)
            if (live.collected) {
                live.collected = false;
                models->setVisible(live.instance, true);
            }
        if (m_scoreDoc) m_scoreDoc.hide();
    }
    for (LivePrefab& live : m_livePrefabs) {
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        if (!p) continue;
        if (live.collected) { // picked up: no body until the editor puts it back
            dropPrefabBody(live);
            continue;
        }
        const bool held = m_editing && live.source == "editor"; // the editor holds what it placed still
        glm::mat4 at = models->transform(live.instance);
        // Its layers on the model too, for what picks by layer besides physics (the camera's see-through, forces).
        if (const uint32_t on = live.layersSet ? live.layers : collisionMask(p->layers, 1u); models->layers(live.instance) != on)
            models->setLayers(live.instance, on);
        // The body.
        // A marker (an Empty, a Light, a Camera) shows in the editor only.
        if (p->shape.kind == "marker" && models->instanceVisible(live.instance) == !m_editing) models->setVisible(live.instance, m_editing);
        // Its layers for the camera's see-through too (ModelModule::setLayers; Kees 2026-11-26: walls on a "Walls" layer).
        models->setLayers(live.instance, live.layersSet ? live.layers : collisionMask(p->layers, 1u));
        // A collider on its own is a static body (a floor, a wall); a rigid body says how it moves.
        const bool wantBody = p->body.motion != prefab::Motion::None || p->collider.on;
        if (!wantBody) dropPrefabBody(live);
        else {
            if (live.body != RigidWorld::kNoBody && !world.exists(live.body)) live.body = RigidWorld::kNoBody;
            const CopyPose now = poseOf(at);
            if (live.body != RigidWorld::kNoBody && glm::length(now.scale - live.bodyScale) > 1e-4f && !live.simulating) dropPrefabBody(live);
            if (live.body == RigidWorld::kNoBody) makePrefabBody(live, *p);
            if (live.body != RigidWorld::kNoBody) {
                // Its layers follow the prefab's (the editor's picker, G43) while the game runs, unless a script set its own.
                const uint32_t wantOn = live.layersSet ? live.layers : collisionMask(p->layers, 1u);
                const uint32_t wantWith = live.layersSet ? live.collidesWith : collisionMask(p->collidesWith, defaultCollidesWith(wantOn));
                RigidWorld::Surface surf = world.surface(live.body);
                if (surf.layers != wantOn || surf.collidesWith != wantWith) {
                    surf.layers = wantOn;
                    surf.collidesWith = wantWith;
                    world.setSurface(live.body, surf);
                }
                const bool dynamic = p->body.motion == prefab::Motion::Dynamic;
                const glm::vec3 centre = bodyCentre(*p, models->model(models->instanceModel(live.instance)));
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
                    // A Kinematic body moved by a script (its velocity, physics.setPosition) while nobody moved the model: the
                    // body moves the model, or you ride an invisible lift (G105, lesson 0g). Put back for the editor.
                    const bool kinematic = p->body.motion == prefab::Motion::Kinematic;
                    if (kinematic && !m_editing && live.bodyAt != glm::mat4(0.0f) && at == live.bodyAt) {
                        const glm::quat r = world.rotation(live.body);
                        const glm::vec3 origin = world.position(live.body) - r * (centre * live.bodyScale);
                        const CopyPose was = poseOf(at);
                        // Not the float noise of a body that reached where the model sent it.
                        if (glm::length(origin - was.position) > 1e-4f || std::abs(glm::dot(r, was.rotation)) < 1.0f - 1e-7f) {
                            if (!live.bodyRides) {
                                live.bodyRides = true;
                                live.editAt = at;
                            }
                            at = compose(origin, r, live.bodyScale);
                            models->setTransform(live.instance, at);
                            live.bodyAt = at;
                        }
                    } else if (kinematic && m_editing && live.bodyRides) { // the editor is back: where it was put, standing still
                        live.bodyRides = false;
                        at = live.editAt;
                        models->setTransform(live.instance, at);
                        world.setVelocity(live.body, glm::vec3(0.0f));
                        world.setAngularVelocity(live.body, glm::vec3(0.0f));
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
        // Spin (no code): it turns round its own up axis while the game runs; the editor gets it back as it was.
        if (!m_editing && p->spin.on && !live.simulating) { // a falling body turns by its own physics
            if (!live.spinning && !live.playerSlid) live.editAt = at;
            live.spinning = true;
            at = at * glm::rotate(glm::mat4(1.0f), glm::radians(p->spin.speed * dt), glm::vec3(0.0f, 1.0f, 0.0f));
            models->setTransform(live.instance, at);
        } else if (m_editing && live.spinning) {
            at = live.editAt;
            models->setTransform(live.instance, at);
            live.spinning = false;
        }
        // Move between two points (no code, G106): A, wait, B, wait, back; the editor gets it back where it was put.
        if (!m_editing && p->mover.on && !live.simulating) {
            if (!live.moving) {
                if (!live.spinning && !live.playerSlid) live.editAt = at; // a spinning one kept it this frame already
                live.moverTime = 0.0f;
            }
            live.moving = true;
            live.moverTime += dt;
            glm::mat4 put = live.spinning ? at : live.editAt; // a spinning mover keeps its turn
            put[3] = live.editAt[3] + glm::vec4(prefab::moverOffset(p->mover, live.moverTime), 0.0f);
            at = put;
            models->setTransform(live.instance, at);
        } else if (m_editing && live.moving) {
            at = live.editAt;
            models->setTransform(live.instance, at);
            live.moving = false;
        }
        // Player control and the follow camera (no code, lessons G55 and G56): only while the game runs.
        if (!m_editing && p->chase.on) chaseTarget(live, *p, at, dt);
        if (!m_editing && (p->player.on || p->followCamera.on)) playerAndCamera(live, *p, at, dt);
        else if (m_editing && (live.playerReady || live.cameraFollowing)) { // the editor is back
            if (live.playerSlid) {
                at = live.editAt; // where it was put, as a rigid body comes back
                models->setTransform(live.instance, at);
            }
            // The camera goes back to where it looked from before Play (it followed the copy, maybe off a ledge).
            if (live.cameraFollowing) m_app->camera() = m_cameraBeforeFollow;
            live.playerReady = live.playerSlid = live.cameraFollowing = false;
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
            // "Only the player": a body counts when it belongs to a copy with Player control (the game's character was counted above).
            auto isPlayerBody = [&](RigidWorld::BodyId id) {
                for (const LivePrefab& other : m_livePrefabs)
                    if (other.body == id)
                        if (const prefab::Prefab* op = m_prefabLib.get(other.name)) return op->player.on;
                return false;
            };
            for (const RigidWorld::BodyBox& b : boxes)
                if (b.id != live.body && b.motion != RigidWorld::Motion::Static && inArea(b.center) && (!p->trigger.onlyPlayer || isPlayerBody(b.id)))
                    now.push_back(-1 - int(b.id));
            std::sort(now.begin(), now.end());
            for (int who : now)
                if (!std::binary_search(live.inside.begin(), live.inside.end(), who)) {
                    live.entered = true;
                    if (auto b = m_prefabBehaviours.find(live.name); b != m_prefabBehaviours.end() && b->second.entered && !p->script.empty())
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
        // The Script component's start and update: only while it has the component (G99: taking the Script part off left its
        // file's functions running on every copy; put it back and they run again, start first).
        if (p->script.empty()) live.started = false;
        else if (auto b = m_prefabBehaviours.find(live.name); b != m_prefabBehaviours.end() && !held) {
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

void ScriptModule::pickupsAndScore() {
    if (m_editing) return;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!models) return;
    // Who can collect: copies with Player control (their middle) and the game's characters (their chest).
    std::vector<glm::vec3> players;
    int goal = 0;
    bool anyPickup = false;
    auto boxOf = [&](const LivePrefab& live, glm::vec3& centre, float& radius) {
        const glm::mat4 at = models->transform(live.instance);
        glm::vec3 lo(-0.5f), hi(0.5f);
        if (const ModelData* data = models->model(models->instanceModel(live.instance)); data && data->boundsMax != data->boundsMin)
            { lo = data->boundsMin; hi = data->boundsMax; }
        centre = glm::vec3(at * glm::vec4((lo + hi) * 0.5f, 1.0f));
        radius = glm::length(glm::vec3(glm::mat3(at) * ((hi - lo) * 0.5f)));
    };
    for (const LivePrefab& live : m_livePrefabs) {
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        if (!p) continue;
        if (p->player.on) {
            glm::vec3 c;
            float r = 0.0f;
            boxOf(live, c, r);
            players.push_back(c);
            goal = std::max(goal, p->player.winAt);
        }
        if (p->role == prefab::Role::Pickup) anyPickup = true;
    }
    if (rbm)
        for (const RigidWorld::CharacterId ch : rbm->world().characterIds()) players.push_back(rbm->world().characterPosition(ch) + glm::vec3(0.0f, 0.9f, 0.0f));
    if (!anyPickup) return;
    m_pickupsLive = true;
    // Touching: the player's middle within the pickup's own half size plus half a metre (a body's half width).
    bool changed = !m_scoreDoc || !m_scoreDoc.visible();
    for (LivePrefab& live : m_livePrefabs) {
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        if (!p || p->role != prefab::Role::Pickup || live.collected || m_scoreWon) continue;
        glm::vec3 c;
        float r = 0.0f;
        boxOf(live, c, r);
        for (const glm::vec3& who : players)
            if (glm::length(who - c) < r + 0.5f && glm::length(who - c) > 1e-4f) {
                live.collected = true;
                models->setVisible(live.instance, false);
                dropPrefabBody(live);
                m_score += p->pickup.points;
                changed = true;
                log::get(name())->info("pickup: '{}' collected, score {}", live.name, m_score);
                break;
            }
    }
    if (goal > 0 && m_score >= goal && !m_scoreWon) {
        m_scoreWon = true;
        changed = true;
        log::get(name())->info("pickup: score {} reached {}: the level is won", m_score, goal);
    }
    if (!changed) return;
    // The score line: made once, at the top of the game, in the engine's own words.
    auto* uim = m_app->getModule<UiModule>();
    if (!uim) return;
    if (!m_scoreDoc) {
        m_scoreDoc = uim->loadText(R"(<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  #score { position: absolute; top: 14dp; left: 50%; width: 360dp; margin-left: -180dp; text-align: center; font-size: 24dp; font-weight: bold;
           color: #2b2622; padding: 6dp 14dp; background-color: #f8f6f2e8; border-radius: 10dp; }
  #won { position: absolute; top: 38%; left: 10%; width: 80%; text-align: center; font-size: 56dp; font-weight: bold; color: #f2b632;
         display: none; }
</style></head><body><div id="score"></div><div id="won">You win!</div></body></rml>)",
                                   "pickup-score.rml");
        if (!m_scoreDoc) return;
    }
    if (ui::Element e = m_scoreDoc.find("score")) e.setText(goal > 0 ? "Score " + std::to_string(m_score) + " / " + std::to_string(goal) : "Score " + std::to_string(m_score));
    if (ui::Element e = m_scoreDoc.find("won")) e.setProperty("display", m_scoreWon ? "block" : "none");
    m_scoreDoc.show();
}

void ScriptModule::chaseTarget(LivePrefab& live, const prefab::Prefab& p, glm::mat4& at, float dt) {
    auto* models = m_app->getModule<ModelModule>();
    auto* rbm = m_app->getModule<RigidBodyModule>();
    if (!models) return;
    const bool body = rbm && live.body != RigidWorld::kNoBody && live.simulating;
    const glm::vec3 from = body ? rbm->world().position(live.body) : glm::vec3(at[3]);
    // The nearest target: the player (a copy with Player control, or the game's character), or the nearest copy of the named prefab.
    bool found = false;
    glm::vec3 best(0.0f);
    float bestDist = 0.0f;
    auto consider = [&](const glm::vec3& c) {
        const float d = glm::distance(c, from);
        if (!found || d < bestDist) { found = true; best = c; bestDist = d; }
    };
    for (const LivePrefab& other : m_livePrefabs) {
        if (&other == &live || other.instance == 0) continue;
        const prefab::Prefab* op = m_prefabLib.get(other.name);
        if (!op) continue;
        if (p.chase.target.empty() ? !op->player.on : other.name != p.chase.target) continue;
        consider(glm::vec3(models->transform(other.instance)[3]));
    }
    if (p.chase.target.empty() && rbm)
        for (const RigidWorld::CharacterId ch : rbm->world().characterIds()) consider(rbm->world().characterPosition(ch));
    if (!found) return;
    if (!live.playerReady) { // Play started: where it was kept for the editor
        live.playerReady = true;
        if (!live.simulating) live.editAt = at;
        const glm::vec3 f = poseOf(at).rotation * glm::vec3(0.0f, 0.0f, -1.0f);
        live.playerYaw = std::atan2(-f.x, -f.z);
    }
    const glm::vec3 to = p.chase.stayOnGround ? glm::vec3(best.x, from.y, best.z) : best;
    // The model rests on the ground at its feet while the target's feet or middle may sit higher: only the sideways way counts.
    const glm::vec3 next = prefab::chaseStep(from, to, p.chase, dt, &live.playerYaw);
    const glm::quat upright = glm::angleAxis(live.playerYaw, glm::vec3(0.0f, 1.0f, 0.0f));
    if (body) {
        RigidWorld& world = rbm->world();
        const glm::vec3 want = dt > 0.0f ? (next - from) / dt : glm::vec3(0.0f);
        const glm::vec3 v = world.velocity(live.body);
        world.setVelocity(live.body, glm::vec3(want.x, p.chase.stayOnGround ? v.y : want.y, want.z)); // gravity stays when it stays on the ground
        world.setAngularVelocity(live.body, glm::vec3(0.0f));
        world.setTransform(live.body, from, upright);
    } else {
        const CopyPose pose = poseOf(at);
        at = compose(next, upright, pose.scale);
        models->setTransform(live.instance, at);
        live.playerSlid = true;
    }
}

bool ScriptModule::sceneHasFollowCamera(const std::string& except) const {
    for (const LivePrefab& l : m_livePrefabs) {
        if (l.depth != 0 || l.name == except) continue;
        const prefab::Prefab* p = m_prefabLib.get(l.name);
        if (p && p->followCamera.on) return true;
    }
    return false;
}

void ScriptModule::animatePlayer(LivePrefab& live, const prefab::Prefab& p, float speed, bool grounded, bool jumped, float dt) {
    auto* models = m_app->getModule<ModelModule>();
    if (!p.player.animate || live.animFailed || !models) return;
    AnimPlayer* ap = models->animPlayer(live.instance);
    if (!ap) { // not a rigged model (a cube): nothing to animate
        live.animFailed = true;
        return;
    }
    if (!live.animReady) {
        live.animReady = true;
        // The clip a role is played with: the mannequin's names first, then the common ones (Mixamo, Quaternius packs).
        auto pick = [&](std::initializer_list<const char*> names) -> std::string {
            for (const char* n : names)
                if (ap->findClip(n) >= 0) return n;
            return std::string();
        };
        auto locomotion = [&] { return !pick({ "Idle_Loop", "Idle" }).empty() && !pick({ "Walk_Loop", "Walk", "Walking" }).empty(); };
        // A character that came without walking clips borrows the free mannequin's, matched by bone name.
        if (!locomotion()) {
            std::string why;
            const ModelModule::ModelId own = models->instanceModel(live.instance);
            const ModelModule::ModelId lib = loadAsset("assets/animations/UAL1_Standard.fbx", &why);
            if (lib && lib != own && borrowClips(own, lib) == 0)
                log::get("prefab")->warn("Player control: '{}' has no walking clips and none of the mannequin's fit its bones: it stays as it is", p.name);
        }
        live.animJump = pick({ "Jump_Loop", "Jump", "Jumping" });
        live.animJumpStart = pick({ "Jump_Start" });
        std::vector<AnimPlayer::LinearChild> kids;
        const struct { std::initializer_list<const char*> names; float at; } roles[] = {
            { { "Idle_Loop", "Idle" }, 0.0f }, { { "Walk_Loop", "Walk", "Walking" }, 1.4f },
            { { "Jog_Fwd_Loop", "Run", "Running", "Jog" }, 3.0f }, { { "Sprint_Loop", "Sprint" }, 6.0f } };
        for (const auto& r : roles)
            if (const std::string clip = pick(r.names); !clip.empty()) kids.push_back({ clip, r.at });
        if (kids.empty() || !ap->linearMixer("player", kids)) {
            live.animFailed = true;
            return;
        }
        AnimPlay how;
        how.fade = 0.0f;
        ap->play("player", how);
        // G108: the mannequin's jump clips hold both arms straight out at the shoulders (a T-pose in the air): they are
        // turned down while it is off the ground (khy/JumpArms.h).
        live.animArms = std::make_shared<float>(0.0f);
        const ModelData* rig = models->model(models->instanceModel(live.instance));
        if (rig)
            models->setPoseModifier(live.instance, [rig, arms = live.animArms](std::vector<glm::mat4>& bones, float) {
                lowerArmsInAir(*rig, bones, *arms);
            });
    }
    live.animSpeed += (speed - live.animSpeed) * (1.0f - std::exp(-10.0f * std::max(dt, 0.0f)));
    if (AnimState* mix = ap->find("player")) mix->setParameter(live.animSpeed);
    if (live.animArms) // the arms go down as the jump clip comes in, and back to the walk's as it fades out on landing
        *live.animArms += ((live.animAir > 0.0f ? 1.0f : 0.0f) - *live.animArms) * (1.0f - std::exp(-12.0f * std::max(dt, 0.0f)));
    AnimPlay fade;
    // A frame or two of "on the ground" right after take-off do not count as a landing: it has to stay down for a moment.
    live.animGround = grounded ? live.animGround + dt : 0.0f;
    if (!grounded) {
        const bool first = live.animAir <= 0.0f;
        live.animAir += std::max(dt, 0.001f);
        if (first && jumped && !live.animJumpStart.empty()) {
            fade.fade = 0.05f;
            fade.mode = FadeMode::FromStart;
            fade.loop = false;
            ap->play(live.animJumpStart, fade);
        } else if (live.animAir > 0.3f && !live.animJump.empty() && !live.animLoop) {
            live.animLoop = true;
            fade.fade = 0.15f;
            ap->play(live.animJump, fade);
        }
    } else if (live.animAir > 0.0f && live.animGround > 0.12f) { // landed: back to walking or standing
        live.animAir = 0.0f;
        live.animLoop = false;
        fade.fade = 0.15f;
        ap->play("player", fade);
    }
}

void ScriptModule::playerAndCamera(LivePrefab& live, const prefab::Prefab& p, glm::mat4& at, float dt) {
    auto* models = m_app->getModule<ModelModule>();
    auto* rbm = m_app->getModule<RigidBodyModule>();
    auto* input = m_app->getModule<InputModule>();
    if (p.player.on && input && models) {
        // The "move" action (WASD, the arrows, the left stick): x right, y forward; the world's forward is -z, as the
        // follow camera looks.
        if (!live.playerReady) { // Play started: it faces the way it was put
            live.playerReady = true;
            const glm::vec3 f = poseOf(at).rotation * glm::vec3(0.0f, 0.0f, -1.0f);
            live.playerYaw = std::atan2(-f.x, -f.z);
            if (!live.simulating) live.editAt = at;
        }
        const glm::vec2 stick = input->map(0).axis2("move");
        const glm::vec3 walk(stick.x * p.player.speed, 0.0f, -stick.y * p.player.speed);
        if (glm::dot(stick, stick) > 0.01f) live.playerYaw = std::atan2(-walk.x, -walk.z);
        const glm::quat upright = glm::angleAxis(live.playerYaw, glm::vec3(0.0f, 1.0f, 0.0f));
        if (rbm && live.body != RigidWorld::kNoBody && live.simulating) {
            RigidWorld& world = rbm->world();
            glm::vec3 v = world.velocity(live.body);
            glm::vec3 lo(0.0f), hi(0.0f);
            models->instanceBounds(live.instance, lo, hi);
            const glm::vec3 centre = world.position(live.body);
            const float down = std::max(0.05f, centre.y - lo.y) + 0.1f;
            const RigidWorld::RayHit ground = world.raycast(centre, glm::vec3(0.0f, -1.0f, 0.0f), down,
                                                            [&live](RigidWorld::BodyId b, RigidWorld::Motion) { return b != live.body; });
            if (ground.hit && input->map(0).pressed("jump")) v.y = p.player.jump;
            world.setVelocity(live.body, glm::vec3(walk.x, v.y, walk.z));
            world.setAngularVelocity(live.body, glm::vec3(0.0f)); // upright: a player does not roll like a ball
            world.setTransform(live.body, centre, upright);
            {
                const bool jumpNow = ground.hit && input->map(0).pressed("jump");
                animatePlayer(live, p, glm::length(glm::vec2(walk.x, walk.z)), ground.hit && !jumpNow, jumpNow, dt);
            }
        } else {
            // No rigid body: it slides along the ground where it stands.
            const CopyPose pose = poseOf(at);
            at = compose(pose.position + walk * dt, upright, pose.scale);
            models->setTransform(live.instance, at);
            live.playerSlid = true;
            animatePlayer(live, p, glm::length(glm::vec2(walk.x, walk.z)), true, false, dt);
        }
    }
    if (p.followCamera.on && models) {
        // From behind (+z, where the engine's camera looks from) and above, eased so a jump does not shake the view.
        Camera& cam = m_app->camera();
        const glm::vec3 target = glm::vec3(at[3]) + glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 want = glm::vec3(at[3]) + glm::vec3(0.0f, p.followCamera.height, p.followCamera.distance);
        const float ease = 1.0f - std::exp(-8.0f * std::max(dt, 0.0f));
        if (!live.cameraFollowing) { // the first frame: straight there
            m_cameraBeforeFollow = cam; // put back when the editor returns
            cam.position = want;
            cam.target = target;
            live.cameraFollowing = true;
        } else {
            cam.position += (want - cam.position) * ease;
            cam.target += (target - cam.target) * ease;
        }
    }
}

// ---------------------------------------------------------------- built-in shapes

bool ScriptModule::writeShapeModel(const prefab::Prefab& p, std::string* why) {
    shapes::Kind kind;
    if (!shapes::fromName(p.shape.kind, kind)) {
        if (why) *why = "\"" + p.shape.kind + "\" is not a built-in shape (cube, sphere, capsule, plane, cylinder, triangle, marker)";
        return false;
    }
    const std::string folder = projectFolder(); // the open project (KHY_PROJECT_DIR), where the editor saves
    if (folder.empty() || p.model.empty() || !insideProject(p.model)) {
        if (why) *why = folder.empty() ? "no project is open" : "the prefab's model is not a path inside the project";
        return false;
    }
    const std::filesystem::path file = std::filesystem::path(folder) / p.model;
    std::error_code ec;
    khy::isolation::makeFolders(file.parent_path(), ec);
    char header[512];
    std::snprintf(header, sizeof header,
                  "%s, %.3g x %.3g x %.3g m: made by the engine (%s, khy::shapes::make) for prefabs/%s.prefab.json.\n"
                  "Change its size in the editor's Inspector (Shape) and this file is made again.\n"
                  "To shape it by hand instead, set the prefab's \"shape\" aside first, or your change is written over.",
                  p.shape.kind.c_str(), double(p.shape.size.x), double(p.shape.size.y), double(p.shape.size.z), shapes::sourceFile(), p.name.c_str());
    // Its colour in a .mtl beside it: from the prefab's "colour" when it has one (the Inspector's Colour field, G103), else
    // written once with the kind's colour (a colour changed there by hand stays when the size changes). One written from the
    // prefab's colour is made again when that colour is gone (undo back to the kind's own colour).
    const std::filesystem::path mtl = std::filesystem::path(file).replace_extension(".mtl");
    bool fromPrefab = false;
    if (!p.shape.hasColour && std::filesystem::exists(mtl, ec)) {
        khy::isolation::ifstream in(mtl, std::ios::binary);
        std::string first;
        std::getline(in, first);
        fromPrefab = first.find("from the prefab's") != std::string::npos;
    }
    if (p.shape.hasColour || fromPrefab || !std::filesystem::exists(mtl, ec)) {
        khy::isolation::ofstream out(mtl, std::ios::binary | std::ios::trunc);
        out << shapes::mtlText(p.shape.hasColour ? p.shape.colour : shapes::defaultColour(kind),
                               "The colour of " + file.filename().string() + (p.shape.hasColour ? " (from the prefab's \"shape\" \"colour\": change it there or in the "
                                                                                                    "editor's Inspector)."
                                                                                                  : " (Kd: red, green, blue, 0 to 1)."));
    }
    const std::string text = shapes::toObj(shapes::make(kind, p.shape.size, p.shape.segments), header, mtl.filename().string());
    const std::filesystem::path temp = file.string() + ".new";
    {
        khy::isolation::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out) {
            if (why) *why = "could not write " + file.string();
            return false;
        }
    }
    khy::isolation::rename(temp, file, ec);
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

namespace {
// Where it stands and looks: the field of view is the player's setting (Settings makes it 60), not a sign a game moved it.
bool sameCamera(const Camera& a, const Camera& b) { return a.position == b.position && a.target == b.target && a.up == b.up; }
} // namespace

void ScriptModule::autoFrameCamera() {
    if (!m_app) return;
    Camera& cam = m_app->camera();
    // Only while nobody else has moved it: the engine's starting camera, or the one this put there last.
    const bool untouched = sameCamera(cam, Camera{}) || (m_autoCameraSet && sameCamera(cam, m_autoCamera));
    if (!untouched) {
        // The game took the camera: its own range comes back (G899 step 7: KD asks for 900 m and drew 2,646 m on).
        if (m_autoCameraSet) cam.farPlane = m_autoCameraRange.handBack(cam.farPlane);
        m_autoCameraSet = false;
        return;
    }
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    // Framed again only when things come or go (+ Add, a script spawning), not as they move: a falling cube does not
    // drag the camera along.
    const int count = int(models->instanceIds().size() + m_bodies.size());
    if (m_autoCameraSet && count == m_autoCameraWait) return;
    m_autoCameraWait = count;
    Camera next = cam;
    bool found = false;
    // A + Add Camera (a copy with a "view" part): look through it.
    for (const LivePrefab& live : m_livePrefabs) {
        glm::mat4 world;
        if (live.depth == 0 && prefabPartWorld(live.instance, "view", world)) {
            const glm::vec3 at(world[3]);
            glm::vec3 f(world[2]);
            f = glm::dot(f, f) > 1e-8f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f);
            next.position = at;
            next.target = at + f;
            found = true;
            break;
        }
    }
    if (!found) { // else everything in the scene, seen from the front and above (where the engine's own camera looks from)
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const ModelModule::InstanceId id : models->instanceIds()) {
            glm::vec3 a, b;
            if (!models->instanceBounds(id, a, b)) continue;
            lo = glm::min(lo, a);
            hi = glm::max(hi, b);
            found = true;
        }
        if (auto* rbm = m_app->getModule<RigidBodyModule>())
            for (const Body& b : m_bodies) {
                const glm::vec3 c = rbm->world().position(b.id);
                lo = glm::min(lo, c - b.half);
                hi = glm::max(hi, c + b.half);
                found = true;
            }
        if (!found) return;
        const glm::vec3 centre = (lo + hi) * 0.5f;
        const float radius = std::max(1.0f, glm::length(hi - lo) * 0.5f);
        const float distance = radius / std::sin(glm::radians(std::clamp(cam.fovDegrees, 20.0f, 120.0f) * 0.5f)) * 1.05f;
        next.target = centre;
        next.position = centre + glm::normalize(Camera{}.position - Camera{}.target) * distance;
        next.farPlane = m_autoCameraRange.raise(cam.farPlane, distance + radius * 2.0f);
    }
    cam = next;
    m_autoCamera = next;
    m_autoCameraSet = true;
}

void ScriptModule::autoSun() {
    if (!m_app) return;
    Lighting& l = m_app->lighting();
    Light& slot = l.lights[0];
    const bool stillOurs = m_autoSunOn && slot.enabled && slot.direction == m_autoSunLight.direction && slot.color == m_autoSunLight.color &&
                           slot.intensity == m_autoSunLight.intensity;
    bool other = false;
    for (int i = 0; i < Lighting::kMaxLights; ++i)
        if (l.lights[size_t(i)].enabled && !(i == 0 && stillOurs)) other = true;
    for (const Light& m : l.manyLights) other = other || m.enabled;
    if (m_autoSunOn) {
        if (!stillOurs || other) { // the game lit itself (a mood, a lamp, its own sun): ours steps back
            if (stillOurs) {
                slot.enabled = false;
                l.ambientColor = m_ambientBeforeSun;
            }
            m_autoSunOn = false;
        }
        return;
    }
    if (other || m_app->mood().name != "") return; // only the plain "none" look, which has no sun of its own
    // Only for 3D things: a + Add shape or a script's box (a 2D kit on mood "none" keeps its even light).
    bool shapes = !m_bodies.empty();
    for (const LivePrefab& live : m_livePrefabs) {
        if (shapes) break;
        const prefab::Prefab* p = m_prefabLib.get(live.name);
        shapes = p && !p->shape.empty() && p->shape.kind != "marker";
    }
    if (!shapes) return;
    Light sun;
    sun.enabled = true;
    sun.isDirectional = true;
    sun.direction = glm::normalize(glm::vec3(0.8f, -0.9f, -0.15f)); // from the left of the default view, mid-afternoon: the shadow falls beside a thing, not hidden behind it
    sun.color = glm::vec3(1.0f, 0.95f, 0.88f);
    sun.intensity = 2.4f; // as the "playful" mood's sun
    slot = sun;
    m_autoSunLight = sun;
    m_ambientBeforeSun = l.ambientColor;
    l.ambientColor = glm::vec3(0.25f); // the even 0.55 would wash the shading out
    m_autoSunOn = true;
}

bool ScriptModule::scriptBody(uint32_t body, ScriptBodyInfo& out) const {
    for (const Body& b : m_bodies)
        if (b.id == body) {
            out.source = b.source;
            out.line = b.line;
            out.sphere = b.shape == uint8_t(script_net::BodySpawn::Shape::Sphere);
            out.density = b.density;
            out.box = b.shape == uint8_t(script_net::BodySpawn::Shape::Box);
            out.color = b.color;
            out.look = b.look;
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
        khy::luaError(L, "%s: %d is not a prefab copy (prefab.spawn and the editor's + Add make them)", fn, int(inst));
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
    // G813 (docs/NETWORKING.md "Same shapes everywhere"): a packaged game's shipped fits (tools/packaging/ship_shapes.py) are
    // found before any fitting, and their number goes along when this game hosts or joins.
    if (const std::string game = gameFolder(); !game.empty()) {
        std::error_code ec;
        const std::filesystem::path shipped = std::filesystem::path(game) / "shapes" / "shape-fits.bin";
        if (std::filesystem::is_regular_file(shipped, ec) && fitCache().readShipped(shipped.string()))
            log::get("Scripts")->info("shapes: {} shipped (shapes {:08x})", shipped.generic_string(), fitCache().shippedNumber());
    }
    // shapes.fit(model [, {parts=, coverage=, grid=}]) -> {parts, coverage, spill, volume}: a few simple parts that stand in for a loaded model
    // (khy/ShapeFit.h). Each part: kind ("box", "sphere", "capsule" or "hull"), pos, rot (degrees), half, radius, roundness, taper, points (its corners).
    vm.registerFunction("shapes", "fit", [this](lua_State* L) {
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        const auto id = ModelModule::ModelId(luaL_checkinteger(L, 1));
        const ModelData* data = models ? models->model(id) : nullptr;
        if (!data) return luaL_error(L, "shapes.fit: %d is not a loaded model (models.load gives one)", int(id));
        shapefit::Options o;
        readFitOptions(L, 2, o, "shapes.fit");
        shapefit::FitCache& cache = fitCache();
        const std::string key = shapefit::FitCache::keyFor(models->modelPath(id), o);
        shapefit::Result r;
        if (!cache.find(key, r)) {
            const auto from = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
            r = shapefit::fitModel(*data, o);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            if (ms >= 20.0)
                log::get("Scripts")->info("shapes.fit: {} in {:.0f} ms ({} part(s)){}", std::filesystem::path(models->modelPath(id)).filename().string(), ms,
                                          r.parts.size(), key.empty() ? "" : ", kept for the next start");
            cache.keep(key, r);
        }
        lua_createtable(L, 0, 4);
        lua_createtable(L, int(r.parts.size()), 0);
        int n = 0;
        for (const shapefit::Frustum& part : r.parts) {
            const shapefit::Collider c = shapefit::collider(part);
            static constexpr const char* kKind[] = { "box", "sphere", "capsule", "hull" };
            lua_createtable(L, 0, 8);
            lua_pushstring(L, kKind[size_t(c.kind)]);
            lua_setfield(L, -2, "kind");
            ScriptVM::pushVec3(L, part.centre);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, script_body::eulerDegrees(part.rotation));
            lua_setfield(L, -2, "rot");
            ScriptVM::pushVec3(L, part.half + glm::vec3(part.dilation));
            lua_setfield(L, -2, "half");
            lua_pushnumber(L, double(c.kind == shapefit::Collider::Kind::Box || c.kind == shapefit::Collider::Kind::Hull ? 0.0f : c.half.x));
            lua_setfield(L, -2, "radius");
            lua_pushnumber(L, double(part.roundness));
            lua_setfield(L, -2, "roundness");
            lua_pushnumber(L, double(part.taper));
            lua_setfield(L, -2, "taper");
            const std::vector<glm::vec3> hull = shapefit::hullPoints(part);
            lua_createtable(L, int(hull.size()), 0);
            int k = 0;
            for (const glm::vec3& point : hull) {
                ScriptVM::pushVec3(L, point);
                lua_rawseti(L, -2, ++k);
            }
            lua_setfield(L, -2, "points");
            lua_rawseti(L, -2, ++n);
        }
        lua_setfield(L, -2, "parts");
        lua_pushnumber(L, double(r.coverage));
        lua_setfield(L, -2, "coverage");
        lua_pushnumber(L, double(r.spill));
        lua_setfield(L, -2, "spill");
        lua_pushnumber(L, double(r.solidVolume));
        lua_setfield(L, -2, "volume");
        return 1;
    });
    // shapes.prefit({model, ...} [, {parts=, coverage=, grid=}]) -> n: fits the listed models that no start has kept yet, side by
    // side on worker threads, and keeps them, so shapes.fit with the same options finds each at once. Returns how many it fitted.
    // A cold start (empty cache folder) fitted CB's base props one after another in ~1.8 s (G376).
    vm.registerFunction("shapes", "prefit", [this](lua_State* L) {
        auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
        luaL_checktype(L, 1, LUA_TTABLE);
        shapefit::Options o;
        readFitOptions(L, 2, o, "shapes.prefit");
        shapefit::FitCache& cache = fitCache();
        struct Job {
            const ModelData* data = nullptr;
            std::string key;
            std::string name;
            shapefit::Result result;
        };
        std::vector<Job> jobs;
        const int count = int(lua_rawlen(L, 1));
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, 1, i);
            const bool isId = lua_type(L, -1) == LUA_TNUMBER;
            const auto id = ModelModule::ModelId(isId ? lua_tointeger(L, -1) : 0);
            lua_pop(L, 1);
            const ModelData* data = isId && models ? models->model(id) : nullptr;
            if (!data) return luaL_error(L, "shapes.prefit: entry %d is not a loaded model (models.load gives one)", i);
            Job job;
            job.key = shapefit::FitCache::keyFor(models->modelPath(id), o);
            shapefit::Result kept;
            if (job.key.empty() || cache.find(job.key, kept)) continue; // nothing to keep, or kept already
            bool listed = false;
            for (const Job& j : jobs) listed = listed || j.key == job.key;
            if (listed) continue;
            job.data = data;
            job.name = std::filesystem::path(models->modelPath(id)).filename().string();
            jobs.push_back(std::move(job));
        }
        if (!jobs.empty()) {
            const auto from = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
            const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
            const size_t threads = std::min<size_t>(jobs.size(), hw > 1 ? hw - 1 : 1);
            std::atomic<size_t> next{ 0 };
            auto work = [&] {
                for (size_t i = next++; i < jobs.size(); i = next++) jobs[i].result = shapefit::fitModel(*jobs[i].data, o);
            };
            std::vector<std::thread> pool;
            pool.reserve(threads > 0 ? threads - 1 : 0);
            for (size_t t = 1; t < threads; ++t) pool.emplace_back(work);
            work();
            for (std::thread& t : pool) t.join();
            for (const Job& j : jobs) cache.keep(j.key, j.result);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            log::get("Scripts")->info("shapes.prefit: {} model(s) fitted in {:.0f} ms on {} thread(s), kept for the next start", jobs.size(), ms,
                                      threads);
        }
        lua_pushinteger(L, lua_Integer(jobs.size()));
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
        if (const prefab::Prefab* own = prefabs().get(prefabName); own && !own->script.empty())
            b.fromComponent = prefab::behaviourIsTheScriptComponent(b.source, own->script);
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
    // physics.seeThroughLayers() -> mask: the layers the camera's see-through cuts open (the editor's Camera page, game.json
    // "seeThroughLayers"); every layer when none are ticked. For player.seeThrough(on, share, physics.seeThroughLayers()).
    vm.registerFunction("physics", "seeThroughLayers", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(seeThroughMask()));
        return 1;
    });
    // physics.setLayer(body, layers [, collidesWith]): a body's collision layers while the game runs (G43): a name, a list
    // of names or a mask each; collidesWith left out: what the project's table says (every layer but the pairs that never
    // touch, Game settings > Layers). A script's body or a prefab copy's (prefab.body).
    vm.registerFunction("physics", "setLayer", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.setLayer: no physics in this game");
        const auto id = uint32_t(luaL_checkinteger(L, 1));
        const uint32_t on = layerMaskAt(L, 2, "physics.setLayer");
        const uint32_t with = lua_isnoneornil(L, 3) ? defaultCollidesWith(on) : layerMaskAt(L, 3, "physics.setLayer");
        if (on == 0) khy::luaError(L, "physics.setLayer: a body is on at least one layer");
        bool known = std::any_of(m_bodies.begin(), m_bodies.end(), [id](const Body& b) { return b.id == id; });
        for (LivePrefab& live : m_livePrefabs)
            if (live.body == id) {
                live.layersSet = true; // kept when its body is made again
                live.layers = on;
                live.collidesWith = with;
                known = true;
            }
        if (!known) khy::luaError(L, "physics.setLayer: %d is not a body of a script or of a prefab copy", int(id));
        RigidWorld::Surface now = rbm->world().surface(id); // RigidWorld::setSurface (G41): a ragdoll's bone keeps its own group
        now.layers = on;
        now.collidesWith = with;
        rbm->world().setSurface(id, now);
        return 0;
    });
    // The game's own allowed overlap (game.json "physics": {"overlapAllowed": 0.001}), each time its scripts start.
    // Not before the physics module's own init (it reads the same settings there): scripts can start first.
    if (auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr; rbm && rbm->hasWorld()) {
        const GameManifest manifest = currentProjectManifest(gameFolder());
        if (manifest.overlapAllowed >= 0.0f) rbm->world().setOverlapAllowed(manifest.overlapAllowed);
        rbm->world().setSolverRounds(manifest.solverSpeedRounds, manifest.solverPushRounds); // 0 leaves the engine's own
        if (manifest.stepsPerFrame > 0) rbm->world().setStepsPerFrame(manifest.stepsPerFrame);
        rbm->world().setCrumbsTouchCrumbs(manifest.crumbsTouchCrumbs);
    }
    // physics.setOverlapAllowed(metres): how deep two bodies may sit in each other before they are pushed apart, for the
    // whole world, from the next step (RigidWorld::setOverlapAllowed). 0.001 keeps rubble and piles within millimetres.
    vm.registerFunction("physics", "setOverlapAllowed", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.setOverlapAllowed: no physics in this game");
        const double metres = luaL_checknumber(L, 1);
        if (!(metres >= 0.0 && metres <= 0.05)) khy::luaError(L, "physics.setOverlapAllowed: from 0 to 0.05 m, got %g", metres);
        rbm->world().setOverlapAllowed(float(metres));
        return 0;
    });
    // physics.setStepsPerFrame(n): collision steps per 1/60 s for the whole world, 1 to 8 (RigidWorld::setStepsPerFrame). 4 for
    // thin hollow things thrown faster than 20 m/s; each step costs about as much as the first.
    vm.registerFunction("physics", "setStepsPerFrame", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.setStepsPerFrame: no physics in this game");
        const lua_Integer n = luaL_checkinteger(L, 1);
        if (n < 1 || n > 8) khy::luaError(L, "physics.setStepsPerFrame: from 1 to 8, got %d", int(n));
        rbm->world().setStepsPerFrame(int(n));
        return 0;
    });
    // physics.setCrumbsTouchCrumbs(on): whether rubble touches rubble (RigidWorld::setCrumbsTouchCrumbs, G470).
    vm.registerFunction("physics", "setCrumbsTouchCrumbs", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.setCrumbsTouchCrumbs: no physics in this game");
        luaL_checktype(L, 1, LUA_TBOOLEAN);
        rbm->world().setCrumbsTouchCrumbs(lua_toboolean(L, 1) != 0);
        return 0;
    });
    // physics.crumbsTouchCrumbs() -> boolean: whether rubble touches rubble now.
    vm.registerFunction("physics", "crumbsTouchCrumbs", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.crumbsTouchCrumbs: no physics in this game");
        lua_pushboolean(L, rbm->world().crumbsTouchCrumbs() ? 1 : 0);
        return 1;
    });
    // physics.overlapAllowed() -> metres: what it is now.
    vm.registerFunction("physics", "overlapAllowed", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        if (!rbm) khy::luaError(L, "physics.overlapAllowed: no physics in this game");
        lua_pushnumber(L, double(rbm->world().overlapAllowed()));
        return 1;
    });
    // physics.layersOf(body) -> layers, collidesWith: its masks now (physics.layer("Player") is one bit).
    vm.registerFunction("physics", "layersOf", [this](lua_State* L) {
        auto* rbm = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
        const auto id = uint32_t(luaL_checkinteger(L, 1));
        if (!rbm || !rbm->world().exists(id)) khy::luaError(L, "physics.layersOf: no such body");
        const RigidWorld::Surface now = rbm->world().surface(id);
        lua_pushinteger(L, lua_Integer(now.layers));
        lua_pushinteger(L, lua_Integer(now.collidesWith));
        return 2;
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

} // namespace khy
