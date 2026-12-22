// vehicle.*: drivable bikes and cars from Lua, made from a model whose wheels are separate parts (khy/VehicleModel.h)
// on Jolt's vehicle physics (khy/Vehicle.h, docs/VEHICLES.md). A rider sits on one with player.ride in the game's
// player module (khy/VehicleRider.h).
//
// Learned from (idea only, nothing copied): Godot's VehicleBody3D, where a script sets throttle, brake and steering and
// seats the character itself (https://docs.godotengine.org/en/stable/classes/class_vehiclebody3d.html).
#include "khy/Parse.h"
#include "khy/modules/ScriptModule.h"

#include "khy/DataFile.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/RiderFit.h"
#include "khy/RiderPose.h"
#include "khy/SpawnGuard.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWater.h"
#include "khy/VehicleModel.h"
#include "khy/modules/ModelModule.h"
#if KHY_ENABLE_JOLT
#include "khy/VehicleWreck.h"
#include "khy/modules/RigidBodyModule.h"
#endif

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <lua.h>

#include <algorithm>
#include <optional>
#include <chrono>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace khy {

const ScriptModule::ScriptVehicle* ScriptModule::scriptVehicle(int id) const {
    const auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [id](const ScriptVehicle& v) { return v.id == id; });
    return it == m_scriptVehicles.end() ? nullptr : &*it;
}

glm::mat4 ScriptModule::vehicleDrawn(const ScriptVehicle& v) const {
#if !KHY_ENABLE_JOLT
    return v.tickTo;
#else
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!rb) return v.tickTo;
    const glm::mat4 now = rb->world().transform(rb->world().vehicleBody(v.vehicle));
    static const bool kLerp = [] { const char* e = std::getenv("KHY_VEHICLE_LERP"); return !(e && e[0] == '0'); }();
    if (!v.tickSeen) {
        v.tickFrom = v.tickTo = now;
        v.tickSeen = true;
    } else if (now != v.tickTo) { // a new physics tick (or a teleport) since the last look
        v.tickFrom = v.tickTo;
        v.tickTo = now;
    }
    if (!kLerp) return now;
    // a jump of over 2 m in one tick is a teleport (vehicle.follow, reset): no sweep
    if (glm::length(glm::vec3(v.tickTo[3]) - glm::vec3(v.tickFrom[3])) > 2.0f) return now;
    const float a = std::clamp(m_app->fixedAlpha(), 0.0f, 1.0f);
    const glm::quat q = glm::slerp(glm::quat_cast(glm::mat3(v.tickFrom)), glm::quat_cast(glm::mat3(v.tickTo)), a);
    glm::mat4 out = glm::mat4_cast(q);
    out[3] = glm::vec4(glm::mix(glm::vec3(v.tickFrom[3]), glm::vec3(v.tickTo[3]), a), 1.0f);
    return out;
#endif
}

constexpr float kLap = 0.08f; // m the ramp's top end lies on the deck

// The ramp's way out (G490): it slides straight back from under the deck (t 0..0.5), its front end then rises to the
// deck's back edge while its foot goes down to the ground (0.5..0.8), then the tailgate folds down onto it (0.8..1).
glm::mat4 ScriptModule::ScriptVehicle::Ramp::board(float at) const {
    const float slide = std::clamp(at / 0.5f, 0.0f, 1.0f), tip = std::clamp((at - 0.5f) / 0.3f, 0.0f, 1.0f);
    // Down, its top end lies on the deck's back edge (kLap m onto it, a hair above): a barrow's wheel rolls off it onto
    // the deck, never into the deck's edge (a pushed barrow snagged there threw the 450 kg trailer up, cloud n129).
    const float drop = std::max(0.0f, deckY + 0.005f - groundY);
    const float down = std::asin(std::clamp(drop / std::max(length, 0.1f), 0.0f, 0.95f)) * tip;
    const glm::vec2 front = glm::mix(glm::vec2(stowY, rearZ + length * (1.0f - slide)), glm::vec2(deckY + 0.5f * thick + 0.005f, rearZ + kLap), tip);
    const glm::vec2 back = front + 0.5f * length * glm::vec2(-std::sin(down), -std::cos(down)); // its middle, (y, z)
    return glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, back.x, back.y)), -down, glm::vec3(1.0f, 0.0f, 0.0f));
}
glm::mat4 ScriptModule::ScriptVehicle::Ramp::gate(float at) const {
    const float fold = std::clamp((at - 0.8f) / 0.2f, 0.0f, 1.0f);
    const float drop = std::max(0.0f, deckY + 0.005f - groundY);
    const float down = std::asin(std::clamp(drop / std::max(length, 0.1f), 0.0f, 0.95f));
    const glm::vec3 hinge(0.0f, deckY, rearZ);
    return glm::translate(glm::mat4(1.0f), hinge) * glm::rotate(glm::mat4(1.0f), -(glm::half_pi<float>() + down) * fold, glm::vec3(1.0f, 0.0f, 0.0f)) *
           glm::translate(glm::mat4(1.0f), -hinge);
}

#if KHY_ENABLE_JOLT

namespace {

// G670 (BUILD 4e75014fb: riders in 7 Synty cabs could not be seen): a part named glass or window drawn with a material
// that is not glass (POLYGON_Construction's SK_Veh_*_Glass parts use the pack's atlas) gets its own copy of that
// material, named "<material> Glass", so vehicleGlassMaterials finds it and vehicle.spawn draws it see-through like
// any glass. Returns how many parts moved.
int glassPartsOwnMaterial(ModelData& data) {
    auto lower = [](std::string n) {
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return n;
    };
    const std::vector<int> glass = vehicleGlassMaterials(data.materials);
    std::vector<int> copyOf(data.materials.size(), -1);
    int moved = 0;
    for (ModelMesh& m : data.meshes) {
        const std::string n = lower(m.name);
        if (n.find("glass") == std::string::npos && n.find("window") == std::string::npos) continue;
        if (m.material >= copyOf.size() || std::find(glass.begin(), glass.end(), static_cast<int>(m.material)) != glass.end()) continue;
        int& copy = copyOf[m.material];
        if (copy < 0) {
            ModelMaterial g = data.materials[m.material];
            g.name += " Glass";
            data.materials.push_back(std::move(g));
            copy = static_cast<int>(data.materials.size()) - 1;
        }
        m.material = static_cast<uint32_t>(copy);
        ++moved;
    }
    return moved;
}

float optNumber(lua_State* L, int table, const char* key, float fallback, float lo, float hi) {
    if (!lua_istable(L, table)) return fallback;
    lua_getfield(L, table, key);
    float v = fallback;
    if (lua_isnumber(L, -1)) {
        v = static_cast<float>(lua_tonumber(L, -1));
        if (!std::isfinite(v)) v = fallback;
    }
    lua_pop(L, 1);
    return std::clamp(v, lo, hi);
}

// Where a vehicle stands for a placed model at `at`: its position, turned only about the upright.
void standingAt(const glm::mat4& at, glm::vec3& pos, glm::quat& turn) {
    pos = glm::vec3(at[3]);
    const glm::vec3 forward = glm::vec3(at[2]);
    turn = glm::angleAxis(std::atan2(forward.x, forward.z), glm::vec3(0.0f, 1.0f, 0.0f));
}

} // namespace

// Where a vehicle hitches, in its own (model) space: its "hitch" shape in interactions.json (the editor moves it),
// else the guess from its parts (khy::VehicleModelParts::hitch).
glm::vec3 ScriptModule::vehicleHitchPoint(const ScriptVehicle& v) {
    const interact::Entry* own = v.from ? interactionsOf(v.from) : nullptr;
    if (!own) own = interactions().get(v.asset);
    if (own)
        if (const int i = own->find("hitch"); i >= 0) return own->shapes[size_t(i)].position * v.scale; // the model's own space, drawn scaled
    for (const interact::Shape& s : v.guesses)
        if (s.name == "hitch") return s.position;
    return glm::vec3(0.0f);
}

bool ScriptModule::vehicleRiderPoints(int id, VehicleRiderPoints& out) {
    const ScriptVehicle* v = scriptVehicle(id);
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!v || !rb) return false;
    const interact::Entry* own = v->from ? interactionsOf(v->from) : nullptr;
    if (!own) own = interactions().get(v->asset);
    // With the lean of an animation its body plays (interact.play: a bike parked on its stand), so the rider leans along.
    out = riderPoints(vehicleDrawn(*v) * objectWhole(v->body), own, v->guesses, v->seat); // (drawn: the seat moves with the body)
    // A body standing at it (a wheelbarrow pushed along) walks at its speed, along the way the stand faces.
    if (out.standing) {
        const glm::vec3 ahead(out.seat[2]);
        if (glm::length(ahead) > 1e-4f) out.walk = glm::dot(rb->world().velocity(rb->world().vehicleBody(v->vehicle)), glm::normalize(ahead));
    }
    return true;
}

bool ScriptModule::driveVehicle(int id, const VehicleInput& input) {
    const ScriptVehicle* v = scriptVehicle(id);
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!v || !rb) return false;
    if (v->towed) { // a trailer only brakes: no engine reaches its wheels and none steer
        VehicleInput brakes;
        brakes.brake = input.brake;
        brakes.handBrake = input.handBrake;
        rb->world().setVehicleInput(v->vehicle, brakes);
        return true;
    }
    rb->world().setVehicleInput(v->vehicle, input);
    return true;
}

// G438: what the frame's contacts and the water did to each vehicle that has damage on. Cost with it on: a scan of the
// frame's contacts (only when something is on) and one water height per damaged vehicle; nothing for the rest.
void ScriptModule::updateVehicleDamage(RigidBodyModule& rb, float dt) {
    bool any = false;
    for (const ScriptVehicle& v : m_scriptVehicles) any = any || v.damage.on;
    if (!any) return;
    RigidWorld& w = rb.world();
    for (ScriptVehicle& v : m_scriptVehicles) {
        v.damage.lastHit = 0.0f;
        v.damage.cooldown = std::max(0.0f, v.damage.cooldown - dt);
    }
    for (const RigidWorld::Contact& ct : rb.frameContacts()) {
        if (ct.speed < VehicleDamage::kMinSpeed) continue;
        for (ScriptVehicle& v : m_scriptVehicles) {
            if (!v.damage.on) continue;
            const RigidWorld::BodyId body = w.vehicleBody(v.vehicle);
            const bool isA = ct.a == body, isB = ct.b == body;
            if (!isA && !isB) continue;
            const RigidWorld::BodyId other = isA ? ct.b : ct.a;
            // Jolt's normal points from a to b: the hit pushes this body along -normal if it is a.
            const glm::vec3 into = isA ? -ct.normal : ct.normal;
            // Light debris does not hurt; the ground only when it lands hard (a roof, a nose-dive).
            if (w.mass(other) > 0.0f && w.mass(other) < 150.0f) continue;
            if (into.y > 0.7f && ct.speed < 6.0f) continue;
            // A wheel touching the ground is not a hit: only the chassis' own contacts are reported for the body, and a
            // landing on the wheels is softened by the springs, so nothing more to filter here.
            const glm::mat4 inv = glm::inverse(w.transform(body));
            const glm::vec3 local = glm::vec3(inv * glm::vec4(ct.point, 1.0f)), localInto = glm::vec3(inv * glm::vec4(into, 0.0f));
            std::vector<glm::vec3> wheels;
            VehicleState st;
            if (w.vehicleState(v.vehicle, st))
                for (const VehicleWheelState& ws : st.wheels) wheels.push_back(glm::vec3(inv * ws.transform[3]));
            const float hurt = v.damage.hit(ct.speed, local, localInto, wheels);
            if (hurt > 0.0f) m_vehicleHits.push_back({ v.id, ct.speed, hurt, ct.point });
        }
    }
    // The crashes no contact told of (a wheel cast meeting a wall): a sudden change of the horizontal velocity.
    for (ScriptVehicle& v : m_scriptVehicles) {
        if (!v.damage.on) continue;
        const RigidWorld::BodyId body = w.vehicleBody(v.vehicle);
        glm::vec3 pushed(0.0f);
        const float drop = v.damage.impactFromVelocity(w.velocity(body), dt, pushed);
        if (drop <= 0.0f || v.damage.lastHit > 0.0f || glm::length(pushed) < 1e-3f) continue; // none, or a contact told already
        const glm::mat4 t = w.transform(body), inv = glm::inverse(t);
        const glm::vec3 into = glm::normalize(pushed);
        const glm::vec3 local = glm::vec3(inv * glm::vec4(glm::vec3(t[3]) - into * 0.8f, 1.0f)), localInto = glm::vec3(inv * glm::vec4(into, 0.0f));
        std::vector<glm::vec3> wheels;
        VehicleState st;
        if (w.vehicleState(v.vehicle, st))
            for (const VehicleWheelState& ws : st.wheels) wheels.push_back(glm::vec3(inv * ws.transform[3]));
        const float hurt = v.damage.hit(drop, local, localInto, wheels);
        if (hurt > 0.0f) m_vehicleHits.push_back({ v.id, drop, hurt, glm::vec3(t[3]) - into * 0.8f });
    }
    for (ScriptVehicle& v : m_scriptVehicles) {
        if (!v.damage.on) continue;
        float h = 0.0f;
        const glm::vec3 at = glm::vec3(w.transform(w.vehicleBody(v.vehicle))[3]);
        if (m_water && m_water->height(glm::vec2(at.x, at.z), h)) v.damage.soak(h - at.y, dt);
        else v.damage.soak(-1.0f, dt);
        if (v.damage.dirty) {
            v.damage.dirty = false;
            w.setVehiclePower(v.vehicle, v.damage.powerScale());
            for (int i = 0; i < VehicleDamage::kMaxWheels; ++i) w.setVehicleWheelGrip(v.vehicle, i, v.damage.wheelGrip(i));
        }
    }
}

void ScriptModule::updateVehicles(float dt) {
    m_vehiclesWoke.clear();
    if (m_scriptVehicles.empty()) return;
    auto* rb = m_app->getModule<RigidBodyModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!rb || !models) return;
    for (const RigidWorld::VehicleId woke : rb->world().takeWokenVehicles())
        for (const ScriptVehicle& v : m_scriptVehicles)
            if (v.vehicle == woke) m_vehiclesWoke.push_back(v.id);
    if (dt > 0.0f) {
        m_vehicleHits.clear();
        static const bool stats = std::getenv("KHY_VEHICLE_STATS") != nullptr; // G438: what the damage step costs
        if (stats) {
            static double total = 0.0;
            static int frames = 0;
            const auto t0 = std::chrono::steady_clock::now();
            updateVehicleDamage(*rb, dt);
            total += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            size_t on = 0;
            for (const ScriptVehicle& v : m_scriptVehicles) on += v.damage.on ? 1 : 0;
            if (on > 0 && ++frames == 300) {
                log::get("Scripts")->info("vehicle stats: damage step {:.1f} us a frame over 300 frames, {} vehicles ({} with damage on), {} contacts a frame now", total / 300.0,
                                          m_scriptVehicles.size(), on, rb->frameContacts().size());
                total = 0.0;
                frames = 0;
            }
        } else {
            updateVehicleDamage(*rb, dt);
        }
    }
    VehicleState state;
    for (ScriptVehicle& v : m_scriptVehicles) {
        if (v.towedBy && !rb->world().hasJoint(v.hitch)) { v.towedBy = 0; v.hitch = 0; } // its tow went
        if (v.from && models->instanceModel(v.from)) {
            models->setVisible(v.from, false);
            if (const glm::mat4 at = models->transform(v.from); at != v.fromAt) { // moved: the vehicle goes there
                v.fromAt = at;
                glm::vec3 pos;
                glm::quat turn;
                standingAt(at, pos, turn);
                rb->world().setTransform(rb->world().vehicleBody(v.vehicle), pos, turn);
                rb->world().resetVehicle(v.vehicle);
            }
        }
        // Parked (G451): asleep where it was drawn last; only a ramp still on its way is stepped
        const bool rampMoving = v.ramp.length > 0.0f && (v.ramp.out ? v.ramp.t < 1.0f : v.ramp.t > 0.0f);
        const bool trayMoving = v.tray.tilt > 0.0f && v.tray.angle != (v.tray.up ? v.tray.tilt : 0.0f);
        if (rb->world().vehicleParked(v.vehicle) && !rampMoving && !trayMoving) continue;
        // G438 dents: pressed into the drawn body when a hit lands (not every frame): the vertices near the hit move in along
        // the push, the most at the point itself, fading out over a radius that grows with the depth.
        // ON since 16 Dec (CB, Kees: hitting trees and lamps "should deform the vehicle"); KHY_VEHICLE_DENTS=0 off. It was off
        // because the drawn body disappeared in the cloud (llvmpipe; the deformed draw not reached) [PC check owed].
        static const bool kDents = [] { const char* e = std::getenv("KHY_VEHICLE_DENTS"); return !(e && e[0] == '0'); }();
        // Task 200: the body cut finer where a dent lands and pressed in like metal (khy/VehicleFlex.h): a Synty car's
        // big flat panels have too few corners to show a dent of their own. KHY_VEHICLE_METAL=0: the old way below.
        static const bool kMetal = [] { const char* e = std::getenv("KHY_VEHICLE_METAL"); return !(e && e[0] == '0'); }();
        // Task 200 step 2: the shell on a cage, doors and bumpers that come off (khy/VehicleWreck.h), when asked for.
        static const char* kWreck = std::getenv("KHY_VEHICLE_WRECK");
        const bool wreckAllOff = kWreck && kWreck[0] == '0';
        const bool wreckAllOn = kWreck && kWreck[0] && !wreckAllOff;
        const bool wreckWanted = kDents && !wreckAllOff && (v.wreckCage || v.wreckParts || wreckAllOn);
        if (wreckWanted && (v.damage.on || v.wreck)) {
            const ModelModule::ModelId bodyModel = models->instanceModel(v.body);
            const ModelData* md = models->model(bodyModel);
            RigidWorld& w = rb->world();
            const RigidWorld::BodyId chassis = w.vehicleBody(v.vehicle);
            if (md && v.damage.dents.empty() && v.wreck && v.dentsApplied > 0) { // repaired: the new body, every part back on
                v.wreck->repair(&w, models, v.body);
                v.dentsApplied = 0;
            } else if (md && v.damage.hits > v.dentsApplied && !v.damage.dents.empty()) {
                if (!v.wreck) {
                    VehicleWreck::Options o;
                    o.cage = v.wreckCage || wreckAllOn;
                    o.parts = v.wreckParts || wreckAllOn;
                    o.solver = wreckAllOn && std::string(kWreck) != "1" ? std::string(kWreck) : v.wreckSolver;
                    VehicleShape shape;
                    shape.min = v.bodyMin;
                    shape.max = v.bodyMax;
                    shape.bedLength = v.bedLength;
                    const glm::mat4 inv = glm::inverse(w.transform(chassis));
                    if (w.vehicleState(v.vehicle, state))
                        for (const VehicleWheelState& ws : state.wheels) {
                            shape.wheels.push_back(glm::vec3(inv * ws.transform[3]));
                            shape.radius.push_back(ws.radius);
                        }
                    v.wreck = std::make_shared<VehicleWreck>(*md, bodyModel, v.scale, shape, o);
                    log::get("Scripts")->info("vehicle {}: wreck on: cage {} ({} corners, {}{}), {} part(s), body {} triangles", v.id, o.cage ? "on" : "off",
                                              v.wreck->cageCorners(), v.wreck->solverName(),
                                              v.wreck->solverWhy().empty() ? std::string() : "; " + v.wreck->solverWhy(), v.wreck->parts().size(),
                                              v.wreck->triangles());
                }
                const size_t fresh = std::min(size_t(v.damage.hits - v.dentsApplied), v.damage.dents.size());
                for (size_t k = v.damage.dents.size() - fresh; k < v.damage.dents.size(); ++k) {
                    const VehicleDamage::Dent& d = v.damage.dents[k];
                    v.wreck->hit(d.at, d.dir, d.depth);
                }
                v.dentsApplied = v.damage.hits;
            }
            if (v.wreck) v.wreck->update(m_dt, w, *models, chassis, v.body);
        } else if (kDents && kMetal && (v.damage.on || v.metal)) {
            const ModelData* md = models->model(models->instanceModel(v.body));
            if (md && v.damage.dents.empty() && v.metal) {
                models->setDeformedVertices(v.body, {}, {}); // repaired: the new body again (its finer cut goes too)
                v.metal.reset();
                v.dentsApplied = 0;
            } else if (md && v.damage.hits > v.dentsApplied && !v.damage.dents.empty()) {
                if (!v.metal) v.metal = std::make_shared<DentedBody>(makeDentedBody(*md));
                const size_t had = v.metal->triangles();
                const float s = std::max(v.scale, 1e-3f); // dents are in metres, body space; the model is drawn `scale` times
                const size_t fresh = std::min(size_t(v.damage.hits - v.dentsApplied), v.damage.dents.size());
                for (size_t k = v.damage.dents.size() - fresh; k < v.damage.dents.size(); ++k) {
                    const VehicleDamage::Dent& d = v.damage.dents[k];
                    const float radius = 0.35f + d.depth * 2.5f;
                    dentMetal(*v.metal, d.at / s, d.dir, d.depth / s, radius / s, 0.25f / s, 0.07f / s);
                }
                v.dentsApplied = v.damage.hits;
                // A finer cut is new geometry for the drawn body; the same cut only moves its corners.
                if (v.metal->triangles() != had || !models->isDeformed(v.body)) models->setDeformedTopology(v.body, v.metal->rest);
                models->setDeformedVertices(v.body, v.metal->positions, v.metal->normals, true);
                if (std::getenv("KHY_VEHICLE_STATS"))
                    log::get("Scripts")->info("vehicle {}: {} dent(s) pressed in, body {} triangles (was {})", v.id, fresh, v.metal->triangles(), had);
            }
        } else if (kDents && (v.damage.on || !v.dented.empty())) {
            const ModelData* md = models->model(models->instanceModel(v.body));
            if (md && v.damage.dents.empty() && !v.dented.empty()) {
                models->setDeformedVertices(v.body, {}, {}); // repaired: the new body again
                v.dented.clear();
                v.dentsApplied = 0;
            } else if (md && v.damage.hits > v.dentsApplied) {
                if (v.dented.empty())
                    for (const ModelMesh& m : md->meshes) {
                        v.dented.emplace_back();
                        for (const ModelVertex& vx : m.vertices) v.dented.back().push_back(vx.position);
                    }
                const size_t fresh = std::min(size_t(v.damage.hits - v.dentsApplied), v.damage.dents.size());
                for (size_t k = v.damage.dents.size() - fresh; k < v.damage.dents.size(); ++k) {
                    const VehicleDamage::Dent& d = v.damage.dents[k];
                    const float radius = 0.35f + d.depth * 2.5f;
                    for (std::vector<glm::vec3>& part : v.dented)
                        for (glm::vec3& p : part) {
                            const float t = 1.0f - glm::length(p * v.scale - d.at) / radius;
                            if (t > 0.0f) p += d.dir * (d.depth * t * t * (3.0f - 2.0f * t) / std::max(v.scale, 1e-3f));
                        }
                }
                v.dentsApplied = v.damage.hits;
                std::vector<std::vector<glm::vec3>> normals;
                for (const ModelMesh& m : md->meshes) {
                    normals.emplace_back();
                    for (const ModelVertex& vx : m.vertices) normals.back().push_back(vx.normal);
                }
                models->setDeformedVertices(v.body, v.dented, normals, true);
            }
        }
        const glm::mat4 drawn = glm::scale(glm::mat4(1.0f), glm::vec3(v.scale)); // vehicle.spawn scale
        const glm::mat4 bodyTick = rb->world().transform(rb->world().vehicleBody(v.vehicle));
        const glm::mat4 bodyAt = vehicleDrawn(v); // between the last two ticks (the 16 Dec stutter)
        const glm::mat4 tickToDrawn = bodyAt * glm::inverse(bodyTick); // what moves a tick-placed part to where it is drawn
        models->setTransform(v.body, bodyAt * drawn);
        if (v.ramp.length > 0.0f) stepRamp(v, *rb);
        if (v.tray.tilt > 0.0f) { // a tipper's tray on its way up or down (vehicle.tip): its boxes turned, its parts drawn so
            ScriptVehicle::Tray& tr = v.tray;
            const float goal = tr.up ? tr.tilt : 0.0f;
            if (tr.angle != goal) {
                const float step = tr.speed * std::clamp(m_dt, 0.0f, 0.1f);
                tr.angle = tr.angle < goal ? std::min(goal, tr.angle + step) : std::max(goal, tr.angle - step);
                rb->world().setVehicleBoxes(v.vehicle, tiltedVehicleBoxes(v.boxes, tr.parts, tr.angle));
            }
            if (tr.mesh) models->setTransform(tr.mesh, bodyAt * vehicleTrayTurn(tr.parts, tr.angle) * drawn);
        }
        if (!rb->world().vehicleState(v.vehicle, state)) continue;
        for (size_t i = 0; i < v.wheels.size() && i < state.wheels.size(); ++i) {
            // A bent wheel (G438) toes out as far as it is bent (about 20 degrees at most).
            const float bend = i < size_t(VehicleDamage::kMaxWheels) ? v.damage.bent[i] : 0.0f;
            const glm::mat4 bent = bend > 0.0f ? glm::rotate(glm::mat4(1.0f), bend * 0.35f, glm::vec3(0.0f, 1.0f, 0.0f)) : glm::mat4(1.0f);
            const glm::mat4 wheelAt = tickToDrawn * state.wheels[i].transform * bent * drawn;
            models->setTransform(v.wheels[i], wheelAt * drawTyre(v, i, state.wheels[i], wheelAt, tickToDrawn));
        }
    }
}

// Task 200: a tyre drawn squashed under its load (khy/VehicleFlex.h): its tread flattened where it meets the road and its
// sidewalls bulged, the wheel lowered so the flat patch sits on the road (the physics wheel is a rigid circle). Returns
// the lowering, in the wheel model's own space (identity when it is drawn as made). KHY_TYRE_FLEX=0 off, a number
// scales the squash. Only while it touches the ground and turns or its squash changes; a tyre that's gone isn't.
glm::mat4 ScriptModule::drawTyre(ScriptVehicle& v, size_t wheel, const VehicleWheelState& ws, const glm::mat4& wheelAt, const glm::mat4& tickToDrawn) {
    static const float kFlex = [] {
        const char* e = std::getenv("KHY_TYRE_FLEX");
        return e && *e ? std::max(0.0f, khy::toFloat(e)) : 1.0f;
    }();
    auto* models = m_app->getModule<ModelModule>();
    if (!models || wheel >= v.wheels.size()) return glm::mat4(1.0f);
    if (v.tyres.size() < v.wheels.size()) v.tyres.resize(v.wheels.size());
    ScriptVehicle::TyreDrawn& tyre = v.tyres[wheel];
    const ModelData* wm = models->model(models->instanceModel(v.wheels[wheel]));
    if (!wm) return glm::mat4(1.0f);
    if (!tyre.measured) {
        tyre.shape = measureWheel(*wm);
        tyre.measured = true;
    }
    const float s = std::max(v.scale, 1e-3f);
    const float art = tyre.shape.radius * s; // m: the drawn tyre's radius
    float squash = 0.0f; // m
    float lower = 0.0f;  // m the wheel is drawn lower
    glm::vec3 downWorld(0.0f);
    if (kFlex > 0.0f && ws.contact && ws.condition != TyreCondition::Rim && art > 0.0f) {
        TyreFlex flex;
        flex.scale = kFlex;
        squash = tyreDeflection(flex, ws.load, ws.pressure, art);
        // A flat tyre: the physics wheel already sits lower (its radius now); the drawn one is squashed down to it.
        if (ws.condition == TyreCondition::Flat) squash = std::max(squash, std::min(art - ws.radius, 0.6f * art));
        downWorld = glm::vec3(tickToDrawn * glm::vec4(ws.contactPoint, 1.0f)) - glm::vec3(wheelAt[3]);
        if (glm::length(downWorld) < 1e-4f) squash = 0.0f;
        else downWorld = glm::normalize(downWorld);
        // The centre is the physics wheel's radius over the road: lower it until the flat patch meets the road.
        lower = std::clamp(ws.radius - (art - squash), 0.0f, squash);
    }
    if (squash < 5e-4f) {
        if (tyre.squash > 0.0f) models->setDeformedVertices(v.wheels[wheel], {}, {}); // drawn as made again
        tyre.squash = 0.0f;
        return glm::mat4(1.0f);
    }
    const glm::mat3 toWheel = glm::inverse(glm::mat3(wheelAt)); // world -> the wheel model's space (its scale too)
    const glm::vec3 down = toWheel * downWorld;
    const float model = squash / s;
    // The tyre turns under its squash as the wheel rolls: draw it again once the patch has moved a little round it or
    // the load has changed a few tenths of a millimetre.
    const float dl = glm::length(down);
    const bool moved = tyre.squash <= 0.0f || std::fabs(model - tyre.squash) > 3e-4f / s ||
                       (dl > 1e-6f && glm::length(tyre.down) > 1e-6f && glm::dot(down / dl, glm::normalize(tyre.down)) < 0.9995f);
    if (moved && flexTyre(*wm, tyre.shape, TyreFlex{}, down, model, tyre.positions)) {
        models->setDeformedVertices(v.wheels[wheel], tyre.positions, {}, true);
        tyre.squash = model;
        tyre.down = down;
    }
    const glm::vec3 downUnit = dl > 1e-6f ? down / dl : glm::vec3(0.0f);
    return glm::translate(glm::mat4(1.0f), downUnit * (lower / s)); // model units: the wheel is drawn `scale` times
}

// The ramp on its way (vehicle.ramp): the tailgate's box leaves the chassis as it starts out and comes back once it is
// stowed; down on the ground it is a still body, taken away (and the ramp stowed) when the vehicle moves off.
void ScriptModule::stepRamp(ScriptVehicle& v, RigidBodyModule& rb) {
    ScriptVehicle::Ramp& r = v.ramp;
    RigidWorld& world = rb.world();
    const glm::mat4 at = world.transform(world.vehicleBody(v.vehicle));
    if (r.body && glm::length(glm::vec3(at[3]) - r.downAt) > 0.5f) r.out = false; // pulled away (not bumped): it comes up
    if (!r.out && r.body) {
        world.remove(r.body);
        r.body = 0;
    }
    const float was = r.t;
    const float step = std::clamp(m_dt, 0.0f, 0.1f) / std::max(0.2f, r.time);
    r.t = std::clamp(r.t + (r.out ? step : -step), 0.0f, 1.0f);
    if (was == 0.0f && r.t > 0.0f && v.gateBox >= 0) { // the tailgate opens
        std::vector<VehicleDesc::Box> open = v.boxes;
        open.erase(open.begin() + v.gateBox);
        world.setVehicleBoxes(v.vehicle, open);
    } else if (was > 0.0f && r.t == 0.0f && v.gateBox >= 0) {
        world.setVehicleBoxes(v.vehicle, v.boxes);
    }
    // While its ramp is out a parked (unhitched) trailer stands on its brakes (the service brake: a trailer's wheels
    // have no hand brake torque): a barrow pushed up into it rolled it 0.6 m off the ramp's foot (trailer_ramp, n131).
    // Hitched, the puller's brakes reach it (driveVehicle). A truck with its own ramp (G672) stands on its brakes the same
    // way until someone drives it, and driving off takes the ramp up (above).
    const bool hold = r.t > 0.0f && v.towedBy == 0;
    if (hold != r.held) {
        VehicleInput in;
        in.brake = hold ? 1.0f : 0.0f;
        world.setVehicleInput(v.vehicle, in);
        r.held = hold;
    }
    if (r.out && r.t >= 1.0f && !r.body) {
        const glm::mat4 b = at * r.board(1.0f);
        RigidWorld::BodyDesc d;
        d.shape = RigidWorld::Shape::Box;
        d.halfExtents = glm::vec3(0.5f * r.width, 0.5f * r.thick, 0.5f * r.length);
        d.motion = RigidWorld::Motion::Static;
        d.position = glm::vec3(b[3]);
        d.rotation = glm::normalize(glm::quat_cast(glm::mat3(b)));
        d.friction = 0.9f; // a barrow's wheel grips it
        r.body = world.add(d);
        r.downAt = glm::vec3(at[3]);
    }
}

void ScriptModule::releaseVehicles(const std::string* source) {
    std::erase_if(m_scriptVehicles, [&](const ScriptVehicle& v) {
        if (source && v.source != *source) return false;
        dropVehicle(v);
        return true;
    });
}

void ScriptModule::dropVehicle(const ScriptVehicle& v) {
    auto* rb = m_app->getModule<RigidBodyModule>();
    // What it tows, or what towed it, comes off the hitch (removing the body takes the joint with it).
    for (ScriptVehicle& other : m_scriptVehicles)
        if (other.towedBy == v.id) {
            if (rb && rb->world().hasJoint(other.hitch)) rb->world().removeJoint(other.hitch);
            other.towedBy = 0; other.hitch = 0;
        }
    if (rb && v.hitch && rb->world().hasJoint(v.hitch)) rb->world().removeJoint(v.hitch);
    // What is strapped onto it, or what it is strapped onto, comes loose (G443).
    for (ScriptVehicle& other : m_scriptVehicles)
        if (other.strappedTo == v.id) {
            if (rb && rb->world().hasJoint(other.strap)) rb->world().removeJoint(other.strap);
            other.strappedTo = 0; other.strap = 0;
        }
    if (rb && v.strap && rb->world().hasJoint(v.strap)) rb->world().removeJoint(v.strap);
    if (rb && v.dragJoint && rb->world().hasJoint(v.dragJoint)) rb->world().removeJoint(v.dragJoint);
    if (rb && v.dragBody) rb->world().remove(v.dragBody);
    if (rb && v.ramp.body) rb->world().remove(v.ramp.body);
    if (v.wreck) v.wreck->release(rb ? &rb->world() : nullptr, m_app->getModule<ModelModule>()); // its loose doors and bumpers
    if (rb) rb->world().removeVehicle(v.vehicle);
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    models->remove(v.body);
    if (v.tray.mesh) models->remove(v.tray.mesh);
    for (ModelModule::InstanceId w : v.wheels) models->remove(w);
    if (v.from && models->instanceModel(v.from)) models->setVisible(v.from, true);
}

void ScriptModule::bindVehicles() {
    ScriptVM& vm = *m_vm;
    auto fail = [](lua_State* L, const std::string& why) {
        lua_pushnil(L);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    auto vehicle = [this](lua_State* L, const char* what) -> const ScriptVehicle& {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        const ScriptVehicle* v = scriptVehicle(id);
        if (!v) khy::luaError(L, "%s: there is no vehicle %d", what, id);
        return *v;
    };
    // vehicle.spawn(model, pos [, {yaw, mass, torque, rpm, lean, steer, grip, seat, bed, bedFloor, bedWall, bedWidth, bedColor, bedRim, bedSkirt, ramp, tray, scale, trailer, hide, alpha, glass, tracks}]) -> id, or nil + why
    // vehicle.spawn(instance [, nil, {...}]): the placed model becomes the vehicle, standing where it stands.
    auto spawn = [this, fail](lua_State* L) {
        const bool fromPlaced = lua_isinteger(L, 1) != 0;
        const ModelModule::InstanceId from = fromPlaced ? ModelModule::InstanceId(lua_tointeger(L, 1)) : 0;
        std::string asset = fromPlaced ? std::string() : std::string(luaL_checkstring(L, 1));
        glm::vec3 pos = fromPlaced ? glm::vec3(0.0f) : ScriptVM::toVec3(L, 2);
        auto* rb = m_app->getModule<RigidBodyModule>();
        auto* models = m_app->getModule<ModelModule>();
        if (!rb || !models) return fail(L, "this game has no physics or no models");
        if (!rb->world().supports(RigidWorld::Feature::Vehicles)) return fail(L, "this physics engine has no vehicles");
        constexpr size_t kMost = 32;
        if (m_scriptVehicles.size() >= kMost) return fail(L, "there are already 32 vehicles");
        ModelData data;
        std::string why;
        glm::quat standing(1.0f, 0.0f, 0.0f, 0.0f);
        if (fromPlaced) {
            const ModelData* had = models->instanceModel(from) ? models->model(models->instanceModel(from)) : nullptr;
            if (!had) return fail(L, "there is no model " + std::to_string(from));
            for (const ScriptVehicle& v : m_scriptVehicles)
                if (v.from == from) return fail(L, "that model is a vehicle already");
            data = *had;
            asset = had->sourcePath;
            standingAt(models->transform(from), pos, standing);
        } else if (!loadAssetData(asset, data, &why)) {
            return fail(L, why);
        } else {
            models->applyFaceCuts(data, asset); // the asset's model_cuts.json parts (its "Paint", its "Window")
            // A cut that took every face of a part leaves it with no indices: an empty part would ask the GPU for a buffer of
            // size 0 (vmaCreateBuffer "Vulkan error (-3)" in vehicle.spawn with the Synty pickup, PC run 12 Dec).
            std::erase_if(data.meshes, [](const ModelMesh& m) { return m.indices.empty(); });
        }
        if (const int moved = glassPartsOwnMaterial(data); moved > 0)
            log::get("Scripts")->info("vehicle.spawn {}: {} glass part(s) drawn with the atlas get their own see-through material", asset, moved);
        // hide = {"Ramp", ...}: parts whose names have any of these in them are left out (a flat trailer's ramps, stowed
        // when it carries debris instead of a machine). A different set gives a different key, so both can be out.
        std::string hidden;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "hide");
            if (lua_istable(L, -1)) {
                std::vector<std::string> words;
                for (int i = 1;; ++i) {
                    lua_rawgeti(L, -1, i);
                    if (!lua_isstring(L, -1)) {
                        lua_pop(L, 1);
                        break;
                    }
                    std::string w = lua_tostring(L, -1);
                    lua_pop(L, 1);
                    std::transform(w.begin(), w.end(), w.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                    if (!w.empty()) words.push_back(std::move(w)), hidden += "|" + words.back();
                }
                std::erase_if(data.meshes, [&](const ModelMesh& m) {
                    std::string n = m.name;
                    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                    return std::any_of(words.begin(), words.end(), [&](const std::string& w) { return n.find(w) != std::string::npos; });
                });
            }
            lua_pop(L, 1);
        }
        VehicleModelParts parts;
        // tracks = {back, front, gauge, radius, turn, rays} (G445, a digger): no wheel parts; four undrawn wheels at the
        // tracks' ends (khy/VehicleModel.h VehicleTracks; 0 or left out = a guess). tracks = true: all guessed.
        // rays = false (G697): the stand-in wheels feel the ground as a tyre's cylinders, not rays (VehicleDesc::wheelRays).
        bool tracked = false;
        VehicleTracks tracks;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "tracks");
            const int at = lua_gettop(L);
            if (lua_istable(L, at)) {
                tracked = true;
                tracks.back = optNumber(L, at, "back", 0.0f, -20.0f, 20.0f);
                tracks.front = optNumber(L, at, "front", 0.0f, -20.0f, 20.0f);
                tracks.gauge = optNumber(L, at, "gauge", 0.0f, 0.0f, 10.0f);
                tracks.radius = optNumber(L, at, "radius", 0.0f, 0.0f, 2.0f);
                tracks.turn = optNumber(L, at, "turn", 0.0f, -90.0f, 90.0f);
                lua_getfield(L, at, "rays");
                if (lua_isboolean(L, -1)) tracks.rays = lua_toboolean(L, -1) != 0;
                lua_pop(L, 1);
            } else if (lua_toboolean(L, at)) {
                tracked = true;
            }
            lua_pop(L, 1);
        }
        if (tracked ? !splitTrackedModel(data, tracks, parts, &why) : !splitVehicleModel(data, parts, &why)) return fail(L, asset + ": " + why);
        // scale (G491: a small trailer from the big one's model): its parts' places and sizes, its model drawn that size
        const float scale = optNumber(L, 3, "scale", 1.0f, 0.25f, 4.0f);
        if (scale != 1.0f) {
            for (glm::vec3& c : parts.centres) c *= scale;
            for (float& r : parts.radius) r *= scale;
            for (float& w : parts.width) w *= scale;
            parts.boundsMin *= scale; parts.boundsMax *= scale; parts.seat *= scale; parts.handle *= scale; parts.feet *= scale;
            parts.hitch *= scale; parts.drawbar *= scale; parts.handleReach *= scale;
        }
        VehicleModelOptions o;
        o.mass = optNumber(L, 3, "mass", 0.0f, 0.0f, 40000.0f);
        o.torque = optNumber(L, 3, "torque", 0.0f, 0.0f, 5000.0f);
        o.rpm = optNumber(L, 3, "rpm", 0.0f, 0.0f, 20000.0f);
        o.steer = optNumber(L, 3, "steer", 0.0f, 0.0f, 60.0f);
        o.grip = optNumber(L, 3, "grip", 0.0f, 0.0f, 3.0f);
        o.lean = optNumber(L, 3, "lean", 0.0f, 0.0f, 60.0f);
        o.shift = optNumber(L, 3, "shift", 0.0f, 0.0f, 1.0f);
        o.gear = optNumber(L, 3, "gear", 0.0f, 0.0f, 8.0f);
        o.arcadeGrip = optNumber(L, 3, "arcadeGrip", 0.0f, 0.0f, 60.0f);
        o.bed = optNumber(L, 3, "bed", 0.0f, 0.0f, 20.0f);
        o.bedFloor = optNumber(L, 3, "bedFloor", 0.0f, 0.0f, 5.0f);
        o.bedWall = optNumber(L, 3, "bedWall", 0.0f, 0.0f, 1.5f);
        o.bedWidth = optNumber(L, 3, "bedWidth", 0.0f, 0.0f, 5.0f);
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "trailer");
            o.trailer = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        VehicleDesc d = describeVehicle(parts, o);
        if (tracked && !tracks.rays) d.wheelRays = false;
        // tray = {tilt, speed, force, part} (G305, a tipper): its bed's floor and walls turn up `tilt` degrees (50) about
        // the bed's back edge at `speed` degrees a second (8) when vehicle.tip says so, the tailgate swinging open, so the
        // load slides out; the model's parts whose names have `part` in them ("tray") turn with them. Not with a ramp.
        ScriptVehicle::Tray tray;
        std::string trayPart;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "tray");
            if (lua_istable(L, -1)) {
                const int at = lua_gettop(L);
                tray.tilt = optNumber(L, at, "tilt", 50.0f, 1.0f, 90.0f); // up to a full quarter turn (G305: a tipper's bin stands on end)
                tray.speed = optNumber(L, at, "speed", 8.0f, 0.5f, 90.0f);
                tray.force = optNumber(L, at, "force", 0.0f, 0.0f, 1.0e9f);
                lua_getfield(L, at, "part");
                trayPart = lua_isstring(L, -1) ? lua_tostring(L, -1) : "tray";
                lua_pop(L, 1);
                if (!makeVehicleTray(d, tray.parts)) {
                    lua_pop(L, 1);
                    return fail(L, "a tray needs a bed (vehicle.spawn bed = m)");
                }
            }
            lua_pop(L, 1);
        }
        // G541: an arcade motorcycle ({arcade = true, fallOnlyOver = N s, leanRate = 1/s}; khy::VehicleDesc::arcade).
        if (lua_istable(L, 3) && d.maxLeanDegrees > 0.0f) {
            lua_getfield(L, 3, "arcade");
            d.arcade = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            d.fallImpulse = optNumber(L, 3, "fallOnlyOver", d.fallImpulse, 1.0f, 100000.0f);
            d.arcadeLeanRate = optNumber(L, 3, "leanRate", d.arcadeLeanRate, 0.5f, 40.0f);
        }
        const float yaw = optNumber(L, 3, "yaw", 0.0f, -36000.0f, 36000.0f);
        d.position = pos;
        d.rotation = fromPlaced ? standing : glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        // {mayFall = true}: the script means it to fall (CB's air drop comes down under its chute from 24 m up)
        bool mayFall = false;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "mayFall");
            mayFall = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        // Spawn guard (khy/SpawnGuard.h): in a test run, ground under it, nothing in its way, on the map. Not for a vehicle
        // made to fall: every CB test with a drop stopped on "no ground under it within 2 m" (BUILD 16 Dec, truck check).
        if (spawnguard::enabled() && !mayFall) {
            SpawnShape shape;
            shape.what = "vehicle";
            shape.name = asset;
            shape.rotation = d.rotation;
            shape.centre = pos + d.rotation * (0.5f * (parts.boundsMin + parts.boundsMax));
            shape.half = 0.5f * (parts.boundsMax - parts.boundsMin);
            spawnguard::guard(rb->world(), shape, {});
        }
        const RigidWorld::VehicleId made = rb->world().addVehicle(d);
        if (!made) return fail(L, "the physics engine could not make the vehicle");
        // Fall guard (khy/SpawnGuard.h, test runs): watched while it lives, unless the script means it to fall ({mayFall = true}).
        if (!mayFall)
            spawnguard::watchFall("vehicle", asset, [made](const RigidWorld& w) -> std::optional<glm::vec3> {
                const RigidWorld::BodyId body = w.vehicleBody(made);
                if (body == RigidWorld::kNoBody || !w.exists(body)) return std::nullopt; // removed
                return w.position(body);
            });
        ScriptVehicle v;
        v.id = m_nextScriptVehicle++;
        v.source = m_vm->currentSource();
        v.vehicle = made;
        v.seat = parts.seat;
        v.guesses = vehicleRiderShapes(parts, d.towed);
        v.towed = d.towed;
        v.scale = scale;
        v.boxes = d.boxes;
        v.tray = tray;
        v.bedLength = o.bed;
        // The tailgate: the rearmost wall (a trailer's, or a pickup's or container truck's bed: G672, not only towed ones).
        float gateZ = 1e9f;
        for (size_t i = 0; i < d.boxes.size(); ++i)
            if (d.boxes[i].wall && d.boxes[i].center.z < gateZ) { gateZ = d.boxes[i].center.z; v.gateBox = static_cast<int>(i); }
        // The deck the ramp leads up to: the box just before the first wall, as makeVehicleTray finds a bed's floor (a
        // trailer's deck, walls, drawbar; a truck's cab, floor, walls), else the first box.
        int deckBox = d.boxes.empty() ? -1 : 0;
        for (size_t i = 1; i < d.boxes.size(); ++i)
            if (d.boxes[i].wall) {
                deckBox = static_cast<int>(i) - 1;
                break;
            }
        if (lua_istable(L, 3) && deckBox >= 0 && v.tray.tilt <= 0.0f) {
            lua_getfield(L, 3, "ramp");
            if (lua_istable(L, -1)) {
                const int at = lua_gettop(L);
                const VehicleDesc::Box& deck = d.boxes[static_cast<size_t>(deckBox)];
                ScriptVehicle::Ramp& r = v.ramp;
                r.deckY = deck.center.y + deck.halfExtents.y;
                r.rearZ = deck.center.z - deck.halfExtents.z;
                r.length = optNumber(L, at, "length", 2.6f, 0.5f, 2.0f * deck.halfExtents.z);
                r.width = optNumber(L, at, "width", 1.6f * deck.halfExtents.x, 0.3f, 2.0f * deck.halfExtents.x);
                r.thick = optNumber(L, at, "thick", 0.05f, 0.02f, 0.2f);
                r.time = optNumber(L, at, "time", 1.5f, 0.2f, 10.0f);
                r.stowY = r.deckY - 2.0f * deck.halfExtents.y - 0.5f * r.thick - 0.02f;
                r.groundY = 1e9f;
                for (size_t i = 0; i < d.wheels.size() && i < parts.centres.size(); ++i) r.groundY = std::min(r.groundY, parts.centres[i].y - d.wheels[i].radius);
                if (r.groundY > r.deckY) r.groundY = r.deckY - 0.5f;
                lua_getfield(L, at, "color");
                if (!lua_isnil(L, -1)) r.color = ScriptVM::toVec3(L, lua_gettop(L), r.color);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "bedColor");
            if (!lua_isnil(L, -1)) {
                const glm::vec3 color = ScriptVM::toVec3(L, lua_gettop(L), glm::vec3(0.5f));
                lua_getfield(L, 3, "bedRim");
                const glm::vec3 rim = lua_isnil(L, -1) ? glm::min(color * 1.25f + glm::vec3(0.05f), glm::vec3(1.0f))
                                                       : ScriptVM::toVec3(L, lua_gettop(L), color);
                lua_pop(L, 1);
                // The sides reach down over the deck's edge (bedSkirt m below its top), so the bak sits on the
                // chassis as one piece, not a frame standing on the planks (Kees 8 Dec 19:31: "a floating square").
                const float skirt = optNumber(L, 3, "bedSkirt", 0.0f, 0.0f, 1.0f);
                const float rimH = 0.035f, post = 0.035f;
                glm::vec3 lo(1e9f), hi(-1e9f);
                for (size_t bi = 0; bi < d.boxes.size(); ++bi) {
                    const VehicleDesc::Box& b = d.boxes[bi];
                    if (!b.wall) continue;
                    const bool gate = static_cast<int>(bi) == v.gateBox && v.ramp.length > 0.0f; // folds down with the ramp
                    const std::vector<int>& turning = v.tray.parts.boxes; // or turns up with a tipper's tray
                    const bool onTray = v.tray.tilt > 0.0f && std::find(turning.begin(), turning.end(), static_cast<int>(bi)) != turning.end();
                    const float bottom = b.center.y - b.halfExtents.y - skirt, top = b.center.y + b.halfExtents.y;
                    const glm::vec3 c(b.center.x, 0.5f * (bottom + top), b.center.z), h(b.halfExtents.x, 0.5f * (top - bottom), b.halfExtents.z);
                    v.shownWalls.push_back({ c, h, color, gate, onTray });
                    // its rim: a little proud of the wall on both faces
                    const glm::vec3 rh = glm::vec3(h.x + (h.x < h.z ? 0.012f : 0.0f), rimH, h.z + (h.z < h.x ? 0.012f : 0.0f));
                    v.shownWalls.push_back({ glm::vec3(c.x, top - rimH, c.z), rh, rim, gate, onTray });
                    lo = glm::min(lo, c - h);
                    hi = glm::max(hi, c + h);
                }
                if (lo.x < hi.x) // a post at each corner, deck edge to rim
                    for (const float x : { lo.x + post, hi.x - post })
                        for (const float z : { lo.z + post, hi.z - post })
                            v.shownWalls.push_back({ glm::vec3(x, 0.5f * (lo.y + hi.y), z), glm::vec3(post + 0.01f, 0.5f * (hi.y - lo.y), post + 0.01f), rim, false,
                                                     v.tray.tilt > 0.0f });
            }
            lua_pop(L, 1);
        }
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "seat");
            if (!lua_isnil(L, -1)) {
                v.seat = ScriptVM::toVec3(L, lua_gettop(L), v.seat);
                for (interact::Shape& s : v.guesses)
                    if (s.name == "seat") s.position = v.seat;
            }
            lua_pop(L, 1);
        }
        const std::vector<glm::vec3> centres = parts.centres;
        const glm::vec3 lo = parts.boundsMin, hi = parts.boundsMax;
        v.asset = asset;
        v.from = from;
        v.bodyMin = lo;
        v.bodyMax = hi;
        v.turned = parts.turned;
        if (from) v.fromAt = models->transform(from);
        // The tray's parts of the model (tray part): a model of their own, drawn turned with the tray. Every part or none
        // named so: nothing split (a model named after its tray, "DumpTray", has that word in every part's name), said.
        ModelData trayModel;
        std::string trayKey;
        if (v.tray.tilt > 0.0f && !trayPart.empty()) {
            std::string word = trayPart;
            std::transform(word.begin(), word.end(), word.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            auto named = [&word](const ModelMesh& m) {
                std::string n = m.name;
                std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                return n.find(word) != std::string::npos;
            };
            const size_t found = static_cast<size_t>(std::count_if(parts.body.meshes.begin(), parts.body.meshes.end(), named));
            if (found > 0 && found < parts.body.meshes.size()) {
                trayModel = parts.body; // its materials and textures
                std::erase_if(trayModel.meshes, [&](const ModelMesh& m) { return !named(m); });
                std::erase_if(parts.body.meshes, named);
                trayKey = "#tray|" + word;
            } else {
                std::string names;
                for (const ModelMesh& m : parts.body.meshes) names += (names.empty() ? "" : ", ") + m.name;
                log::get("Scripts")->info("vehicle.spawn {}: {} of its {} part(s) are named \"{}\", so no model part turns with the tray (its parts: {})",
                                          asset, found, parts.body.meshes.size(), trayPart, names);
            }
        }
        const std::string key = "vehicle/" + asset + (hidden.empty() ? std::string() : "#hide" + hidden) + (parts.tracked ? "#tracks" : "") + trayKey;
        auto modelFor = [models](const std::string& k, ModelData&& m) {
            if (const ModelModule::ModelId had = models->find(k)) return had;
            return models->add(std::move(m), k);
        };
        const ModelModule::ModelId bodyModel = modelFor(key + "#body", std::move(parts.body));
        v.body = models->spawn(bodyModel);
        if (!trayModel.meshes.empty()) v.tray.mesh = models->spawn(modelFor(key + "#tray", std::move(trayModel)));
        // Paint (G448): the placed model's (the editor's Surfaces > Paint), else the one kept for its asset, onto the body
        if (Paint p = from ? models->paint(from) : Paint{}; !p.empty()) models->setPaint(v.body, p);
        else if (auto kept = m_placed.assetPaints.find(asset); kept != m_placed.assetPaints.end()) models->setPaint(v.body, resolvedPaint(kept->second));
        if (v.tray.mesh && !models->paint(v.body).empty()) models->setPaint(v.tray.mesh, models->paint(v.body)); // the tray painted alike
        // alpha = {Glass = 0.35, ...}: those materials of the body see-through (models.materialAlpha): windows
        std::vector<int> named; // materials the game's alpha set
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "alpha");
            if (lua_istable(L, -1)) {
                lua_pushnil(L);
                while (lua_next(L, -2)) {
                    if (lua_type(L, -2) == LUA_TSTRING && lua_isnumber(L, -1)) {
                        const int material = models->materialIndex(bodyModel, lua_tostring(L, -2));
                        if (material >= 0) named.push_back(material);
                        if (material >= 0) models->setMaterialAlpha(v.body, material, static_cast<float>(lua_tonumber(L, -1)));
                        else {
                            std::string names;
                            if (const ModelData* bm = models->model(bodyModel))
                                for (const auto& m : bm->materials) names += (names.empty() ? "" : ", ") + m.name;
                            log::get("Scripts")->info("vehicle.spawn {}: the body has no material \"{}\" (it has: {})", asset, lua_tostring(L, -2), names);
                        }
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
        // Glass (G670): the body's glass and window materials (vehicleGlassMaterials) see-through by default, so the
        // driver shows; glass = false keeps them solid, glass = <0..1> is their alpha. The game's alpha = {...} wins.
        {
            float glass = kVehicleGlassAlpha;
            if (lua_istable(L, 3)) {
                lua_getfield(L, 3, "glass");
                if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) glass = 1.0f;
                else if (lua_isnumber(L, -1)) glass = std::clamp(static_cast<float>(lua_tonumber(L, -1)), 0.0f, 1.0f);
                lua_pop(L, 1);
            }
            if (const ModelData* bm = models->model(bodyModel); bm && glass < 1.0f)
                for (int material : vehicleGlassMaterials(bm->materials))
                    if (std::find(named.begin(), named.end(), material) == named.end()) models->setMaterialAlpha(v.body, material, glass);
        }
        // (on tracks the wheels are not drawn: their models are empty, and an empty model would ask the GPU for a buffer
        // of size 0; every use of v.wheels goes by its size)
        if (!parts.tracked)
            for (size_t i = 0; i < parts.wheels.size(); ++i)
                v.wheels.push_back(models->spawn(modelFor(key + "#wheel" + std::to_string(i), std::move(parts.wheels[i]))));
        // seeThrough = true lets the camera's see-through fade a vehicle in the way like any item; left out it stays
        // solid (CB 2026-12-09: the truck you drive sat between the camera and you and faded to a ghost; KD 2026-12-07:
        // the pickup faded to its wheels). Its alpha windows stay as set.
        bool fades = false;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "seeThrough");
            fades = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        if (!fades) {
            models->setSeeThrough(v.body, false);
            for (ModelModule::InstanceId w : v.wheels) models->setSeeThrough(w, false);
        }
        for (size_t i = 0; i < d.wheels.size(); ++i)
            log::get("Scripts")->info("vehicle.spawn {}: wheel {} middle ({:.2f}, {:.2f}, {:.2f}) radius {:.2f}", asset, i, centres[i].x, centres[i].y,
                                      centres[i].z, d.wheels[i].radius);
        log::get("Scripts")->info("vehicle.spawn {}: body ({:.2f}, {:.2f}, {:.2f}) .. ({:.2f}, {:.2f}, {:.2f}){}", asset, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z,
                                  parts.turned != 0.0f ? fmt::format(", turned {:.0f} deg to face +Z (built along X)", parts.turned) : std::string());
        const glm::vec3 hitchGuess = d.towed ? parts.drawbar : parts.hitch;
        log::get("Scripts")->info("vehicle.spawn {}: {}, hitch guess ({:.2f}, {:.2f}, {:.2f})", asset, d.towed ? "a trailer" : (parts.bike() ? "a bike" : "a car"),
                                  hitchGuess.x, hitchGuess.y, hitchGuess.z);
        m_scriptVehicles.push_back(std::move(v));
        updateVehicles();
        lua_pushinteger(L, m_scriptVehicles.back().id);
        return 1;
    };
    vm.registerFunction("vehicle", "spawn", spawn);
    // vehicle.kinds() -> { entry, ... }: data/vehicles.json's entries as written (the game's own fields too), each with
    // kind and label filled in (G942)
    auto pushKind = [](lua_State* L, const VehicleKind& k) {
        ScriptVM::pushJson(L, k.entry, true);
        lua_pushstring(L, k.kind.c_str());
        lua_setfield(L, -2, "kind");
        lua_pushstring(L, (k.label.empty() ? k.kind : k.label).c_str());
        lua_setfield(L, -2, "label");
    };
    vm.registerFunction("vehicle", "kinds", [this, pushKind](lua_State* L) {
        const std::vector<VehicleKind>& all = vehicleKinds().all();
        lua_createtable(L, static_cast<int>(all.size()), 0);
        for (size_t i = 0; i < all.size(); ++i) {
            pushKind(L, all[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // vehicle.kind(name) -> entry or nil
    vm.registerFunction("vehicle", "kind", [this, pushKind](lua_State* L) {
        const VehicleKind* k = vehicleKinds().find(luaL_checkstring(L, 1));
        if (k) pushKind(L, *k);
        else lua_pushnil(L);
        return 1;
    });
    // vehicle.spawnKind(kind, pos [, opts]) -> id, or nil + why: vehicle.spawn with the kind's model (its stand-in when
    // the model can't be made) and its options, `opts` over them
    vm.registerFunction("vehicle", "spawnKind", [this, fail, spawn](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const VehicleKind* k = vehicleKinds().find(name);
        if (!k) return fail(L, "there is no vehicle kind '" + name + "' in data/vehicles.json");
        std::vector<std::string> tries;
        if (!k->model.empty()) tries.push_back(k->model);
        if (!k->standin.empty() && k->standin != k->model) tries.push_back(k->standin);
        if (tries.empty()) return fail(L, name + " has no model or standin in data/vehicles.json");
        const nlohmann::json options = k->options; // (copied: the file may be read again before we are done)
        // 1 the model (below), 2 pos, 3 the kind's options with the caller's over them
        lua_settop(L, 3);
        const bool callerOpts = lua_istable(L, 3);
        lua_createtable(L, 0, static_cast<int>(options.size()) + 4); // 4
        ScriptVM::pushJson(L, options, true);                        // 5
        lua_pushnil(L);
        while (lua_next(L, 5) != 0) {
            lua_pushvalue(L, -2);
            lua_insert(L, -2);
            lua_settable(L, 4);
        }
        lua_pop(L, 1);
        if (callerOpts) {
            lua_pushnil(L);
            while (lua_next(L, 3) != 0) {
                lua_pushvalue(L, -2);
                lua_insert(L, -2);
                lua_settable(L, 4);
            }
        }
        lua_replace(L, 3);
        std::string why;
        for (const std::string& model : tries) {
            lua_settop(L, 3);
            lua_pushstring(L, model.c_str());
            lua_replace(L, 1);
            const int n = spawn(L);
            if (n >= 1 && lua_isinteger(L, -n)) {
                const int id = static_cast<int>(lua_tointeger(L, -n));
                for (ScriptVehicle& v : m_scriptVehicles)
                    if (v.id == id) v.kind = name;
                log::get("Scripts")->info("vehicle.spawnKind {}: vehicle {} from {}", name, id, model);
                return n;
            }
            why = n >= 2 && lua_isstring(L, -n + 1) ? lua_tostring(L, -n + 1) : "it could not be made";
            log::get("Scripts")->info("vehicle.spawnKind {}: {} not made ({})", name, model, why);
        }
        return fail(L, name + ": " + why);
    });
    // vehicle.drive(id, {throttle, brake, steer, handBrake})
    vm.registerFunction("vehicle", "drive", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.drive");
        luaL_checktype(L, 2, LUA_TTABLE);
        VehicleInput in;
        in.throttle = optNumber(L, 2, "throttle", 0.0f, -1.0f, 1.0f);
        in.brake = optNumber(L, 2, "brake", 0.0f, 0.0f, 1.0f);
        in.steer = optNumber(L, 2, "steer", 0.0f, -1.0f, 1.0f);
        in.handBrake = optNumber(L, 2, "handBrake", 0.0f, 0.0f, 1.0f);
        driveVehicle(v.id, in);
        return 0;
    });
    // vehicle.state(id) -> {pos, yaw, right, up, forward, speed, rpm, gear, wheelsOnGround, wheels, seat, trailer, towedBy, hitchGap, parked, body}
    vm.registerFunction("vehicle", "state", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.state");
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        VehicleState s;
        rb->world().vehicleState(v.vehicle, s);
        (void)body;
        // where it is drawn (between its last two ticks, 16 Dec): what a script puts on it (crates in its bed, a chute)
        // rides along without a tick's jitter
        const glm::mat4 t = vehicleDrawn(v);
        const glm::vec3 forward = glm::vec3(t[2]);
        lua_createtable(L, 0, 14);
        ScriptVM::pushVec3(L, glm::vec3(t[3]));
        lua_setfield(L, -2, "pos");
        if (!v.kind.empty()) {
            lua_pushstring(L, v.kind.c_str());
            lua_setfield(L, -2, "kind");
        }
        lua_pushnumber(L, static_cast<lua_Number>(glm::degrees(std::atan2(forward.x, forward.z))));
        lua_setfield(L, -2, "yaw");
        // Its own axes in the world (unit): a point's place on it is (p - pos) dotted with each, also when it leans or
        // tips (an unhitched trailer resting on its drawbar)
        ScriptVM::pushVec3(L, glm::normalize(glm::vec3(t[0])));
        lua_setfield(L, -2, "right");
        ScriptVM::pushVec3(L, glm::normalize(glm::vec3(t[1])));
        lua_setfield(L, -2, "up");
        ScriptVM::pushVec3(L, glm::normalize(forward));
        lua_setfield(L, -2, "forward");
        lua_pushnumber(L, static_cast<lua_Number>(s.speed));
        lua_setfield(L, -2, "speed");
        lua_pushnumber(L, static_cast<lua_Number>(s.rpm));
        lua_setfield(L, -2, "rpm");
        lua_pushinteger(L, s.gear);
        lua_setfield(L, -2, "gear");
        int grounded = 0;
        for (const VehicleWheelState& w : s.wheels) grounded += w.contact ? 1 : 0;
        lua_pushinteger(L, grounded);
        lua_setfield(L, -2, "wheelsOnGround");
        VehicleRiderPoints rider;
        vehicleRiderPoints(v.id, rider);
        ScriptVM::pushVec3(L, glm::vec3(rider.seat[3]));
        lua_setfield(L, -2, "seat");
        lua_pushboolean(L, v.towed);
        lua_setfield(L, -2, "trailer");
        if (v.ramp.length > 0.0f) { // 0 stowed .. 1 down (vehicle.ramp)
            lua_pushnumber(L, static_cast<lua_Number>(v.ramp.t));
            lua_setfield(L, -2, "ramp");
        }
        if (v.tray.tilt > 0.0f) { // degrees up (vehicle.tip)
            lua_pushnumber(L, static_cast<lua_Number>(v.tray.angle));
            lua_setfield(L, -2, "tray");
            ScriptVM::pushVec3(L, v.tray.parts.hinge); // what it turns about: its floor's back bottom edge (model space)
            lua_setfield(L, -2, "trayHinge");
        }
        ScriptVM::pushVec3(L, v.bodyMin); // its body's box and the turn the engine gave its model (model space, G305)
        lua_setfield(L, -2, "bodyMin");
        ScriptVM::pushVec3(L, v.bodyMax);
        lua_setfield(L, -2, "bodyMax");
        lua_pushnumber(L, static_cast<lua_Number>(v.turned));
        lua_setfield(L, -2, "turned");
        lua_pushboolean(L, rb->world().vehicleParked(v.vehicle));
        lua_setfield(L, -2, "parked");
        lua_pushboolean(L, s.fallen); // G541: a bike lying on its side (an arcade bike until vehicle.upright)
        lua_setfield(L, -2, "fallen");
        lua_pushnumber(L, static_cast<lua_Number>(s.leanDegrees)); // a bike's lean, degrees (+ to its right)
        lua_setfield(L, -2, "lean");
        const RigidWorld::CarrierLoad load = rb->world().loadOf(body);
        lua_pushnumber(L, static_cast<lua_Number>(load.kg));
        lua_setfield(L, -2, "load");
        lua_pushinteger(L, static_cast<lua_Integer>(load.bodies));
        lua_setfield(L, -2, "loadPieces");
        lua_pushinteger(L, static_cast<lua_Integer>(v.body)); // its body's model copy (models.visible, models.paint)
        lua_setfield(L, -2, "body");
        // G724: each wheel, front first, left before right on an axle: {spin = rad/s (+ rolls forward), contact = on the
        // ground, model = its drawn model copy}, so a test can tell a wheel the engine turns from one that only looks still
        lua_createtable(L, static_cast<int>(s.wheels.size()), 0);
        for (size_t i = 0; i < s.wheels.size(); ++i) {
            lua_createtable(L, 0, 3);
            lua_pushnumber(L, static_cast<lua_Number>(s.wheels[i].angularVelocity));
            lua_setfield(L, -2, "spin");
            lua_pushboolean(L, s.wheels[i].contact);
            lua_setfield(L, -2, "contact");
            if (i < v.wheels.size()) {
                lua_pushinteger(L, static_cast<lua_Integer>(v.wheels[i]));
                lua_setfield(L, -2, "model");
            }
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "wheels");
        if (v.strappedTo && rb->world().hasJoint(v.strap)) {
            lua_pushinteger(L, v.strappedTo);
            lua_setfield(L, -2, "strappedTo");
        }
        if (v.towedBy && rb->world().hasJoint(v.hitch)) {
            lua_pushinteger(L, v.towedBy);
            lua_setfield(L, -2, "towedBy");
            // how far apart the two hitch points are now (m): about 0 while the joint holds
            if (const ScriptVehicle* tow = scriptVehicle(v.towedBy)) {
                const glm::vec3 a = glm::vec3(rb->world().transform(rb->world().vehicleBody(tow->vehicle)) * glm::vec4(v.hitchAt, 1.0f));
                const glm::vec3 b = glm::vec3(t * glm::vec4(v.hitchTrailerAt, 1.0f));
                lua_pushnumber(L, static_cast<lua_Number>(glm::length(a - b)));
                lua_setfield(L, -2, "hitchGap");
            }
        }
        return 1;
    });
    // vehicle.upright(id [, seconds]): G541, a fallen bike (or tipped vehicle) stood back on its wheels where it lies,
    // eased over seconds (0.5); an arcade bike rides again.
    vm.registerFunction("vehicle", "upright", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.upright");
        const float seconds = lua_isnoneornil(L, 2) ? 0.5f : std::clamp(static_cast<float>(luaL_checknumber(L, 2)), 0.0f, 5.0f);
        m_app->getModule<RigidBodyModule>()->world().uprightVehicle(v.vehicle, seconds);
        return 0;
    });
    // vehicle.reset(id [, pos [, yaw]]): upright and still, where it is or at pos.
    // vehicle.follow(id, pos, forward, up [, velocity]): the vehicle is put exactly there, turned so (its own axes in the
    // world, as vehicle.state gives them), moving at velocity (m/s, default still) and not turning: a copy of a vehicle
    // that another PC drives, set from what it sends (CB online). Unlike vehicle.reset the wheels keep their state and it
    // is not lifted.
    vm.registerFunction("vehicle", "follow", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.follow");
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        glm::vec3 forward = ScriptVM::toVec3(L, 3);
        glm::vec3 up = ScriptVM::toVec3(L, 4);
        const glm::vec3 vel = lua_isnoneornil(L, 5) ? glm::vec3(0.0f) : ScriptVM::toVec3(L, 5);
        if (!std::isfinite(pos.x + pos.y + pos.z + forward.x + forward.y + forward.z + up.x + up.y + up.z + vel.x + vel.y + vel.z))
            khy::luaError(L, "vehicle.follow: pos, forward, up and velocity must be numbers");
        if (glm::length(forward) < 1e-4f || glm::length(up) < 1e-4f) khy::luaError(L, "vehicle.follow: forward and up must not be zero");
        forward = glm::normalize(forward);
        glm::vec3 right = glm::cross(up, forward);
        if (glm::length(right) < 1e-4f) khy::luaError(L, "vehicle.follow: forward and up must not point the same way");
        right = glm::normalize(right);
        up = glm::cross(forward, right);
        const glm::quat rot = glm::quat_cast(glm::mat3(right, up, forward)); // the model's x right, y up, z forward
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        rb->world().setTransform(body, pos, rot);
        rb->world().setVelocity(body, vel);
        rb->world().setAngularVelocity(body, glm::vec3(0.0f));
        updateVehicles();
        return 0;
    });
    vm.registerFunction("vehicle", "reset", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.reset");
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        const glm::mat4 t = rb->world().transform(body);
        const glm::vec3 pos = lua_isnoneornil(L, 2) ? glm::vec3(t[3]) + glm::vec3(0.0f, 0.3f, 0.0f) : ScriptVM::toVec3(L, 2);
        const glm::vec3 forward = glm::vec3(t[2]);
        const float yaw = lua_isnoneornil(L, 3) ? std::atan2(forward.x, forward.z) : glm::radians(static_cast<float>(luaL_checknumber(L, 3)));
        rb->world().setTransform(body, pos, glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)));
        rb->world().resetVehicle(v.vehicle);
        updateVehicles();
        return 0;
    });
    // vehicle.hitch(towing, trailer [, {at, trailerAt, snap}]) -> true, or nil + why: a ball joint from the towing
    // vehicle's hitch point to the trailer's (each in its own model space; default its "hitch" shape, else the guess).
    // snap (default true) first puts the trailer straight behind, its hitch on the other's.
    vm.registerFunction("vehicle", "hitch", [this, vehicle, fail](lua_State* L) {
        const ScriptVehicle& tow = vehicle(L, "vehicle.hitch");
        const int trailerId = static_cast<int>(luaL_checkinteger(L, 2));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == trailerId; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.hitch: there is no vehicle %d", trailerId);
        ScriptVehicle& trailer = *it;
        if (trailer.id == tow.id) return fail(L, "a vehicle can't tow itself");
        for (int up = tow.towedBy; up; ) { // no circles: the trailer must not be pulling what tows it
            if (up == trailer.id) return fail(L, "that would make a circle of hitches");
            const ScriptVehicle* next = scriptVehicle(up);
            up = next ? next->towedBy : 0;
        }
        auto* rb = m_app->getModule<RigidBodyModule>();
        RigidWorld& world = rb->world();
        if (trailer.hitch && world.hasJoint(trailer.hitch)) return fail(L, "that trailer is hitched already: vehicle.unhitch it first");
        glm::vec3 at = vehicleHitchPoint(tow), trailerAt = vehicleHitchPoint(trailer);
        bool snap = true;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "at");
            if (!lua_isnil(L, -1)) at = ScriptVM::toVec3(L, lua_gettop(L), at);
            lua_pop(L, 1);
            lua_getfield(L, 3, "trailerAt");
            if (!lua_isnil(L, -1)) trailerAt = ScriptVM::toVec3(L, lua_gettop(L), trailerAt);
            lua_pop(L, 1);
            lua_getfield(L, 3, "snap");
            if (!lua_isnil(L, -1)) snap = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        const RigidWorld::BodyId towBody = world.vehicleBody(tow.vehicle), trailerBody = world.vehicleBody(trailer.vehicle);
        const glm::mat4 towAt = world.transform(towBody);
        const glm::vec3 ball = glm::vec3(towAt * glm::vec4(at, 1.0f));
        if (snap) {
            const glm::vec3 forward = glm::vec3(towAt[2]);
            const glm::quat turn = glm::angleAxis(std::atan2(forward.x, forward.z), glm::vec3(0.0f, 1.0f, 0.0f));
            world.setTransform(trailerBody, ball - turn * trailerAt, turn);
            world.resetVehicle(trailer.vehicle);
        }
        RigidWorld::JointDesc j;
        j.type = RigidWorld::JointType::Ball;
        j.a = towBody;
        j.b = trailerBody;
        j.anchor = ball;
        j.collide = false; // the drawbar lies over the tow ball
        const RigidWorld::JointId joint = world.addJoint(j);
        if (!joint) return fail(L, "the physics engine could not make the hitch");
        trailer.towedBy = tow.id;
        trailer.hitch = joint;
        trailer.hitchAt = at;
        trailer.hitchTrailerAt = trailerAt;
        log::get("Scripts")->info("vehicle.hitch: {} tows {} at ({:.2f}, {:.2f}, {:.2f}), trailer's ({:.2f}, {:.2f}, {:.2f})", tow.id, trailer.id, at.x, at.y, at.z,
                                  trailerAt.x, trailerAt.y, trailerAt.z);
        updateVehicles();
        lua_pushboolean(L, 1);
        return 1;
    });
    // vehicle.unhitch(trailer): off the hitch; it rolls free.
    vm.registerFunction("vehicle", "unhitch", [this](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == id; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.unhitch: there is no vehicle %d", id);
        auto* rb = m_app->getModule<RigidBodyModule>();
        if (it->hitch && rb->world().hasJoint(it->hitch)) rb->world().removeJoint(it->hitch);
        it->towedBy = 0; it->hitch = 0;
        return 0;
    });
    // vehicle.strap(id, onto) -> ok, why / vehicle.strap(id, nil): straps a vehicle to another where it stands now (a fixed
    // joint between their bodies: a mini loader driven up a trailer's ramp onto its deck rides along as the trailer is
    // towed, G443); nil takes the straps off and it drives off again. Driving it is up to the game: a strapped vehicle's
    // own wheels still turn but it goes where what it is strapped to goes.
    vm.registerFunction("vehicle", "strap", [this, fail](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == id; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.strap: there is no vehicle %d", id);
        ScriptVehicle& v = *it;
        RigidWorld& world = m_app->getModule<RigidBodyModule>()->world();
        if (v.strap && world.hasJoint(v.strap)) world.removeJoint(v.strap);
        v.strappedTo = 0; v.strap = 0;
        if (lua_isnoneornil(L, 2)) {
            const RigidWorld::BodyId body = world.vehicleBody(v.vehicle);
            if (!world.isActive(body)) world.addImpulse(body, glm::vec3(0.0f, 1e-3f, 0.0f), world.position(body)); // wakes it
            lua_pushboolean(L, 1);
            return 1;
        }
        const int ontoId = static_cast<int>(luaL_checkinteger(L, 2));
        const ScriptVehicle* onto = scriptVehicle(ontoId);
        if (!onto) khy::luaError(L, "vehicle.strap: there is no vehicle %d", ontoId);
        if (onto->id == v.id) return fail(L, "a vehicle can't be strapped to itself");
        for (int down = onto->strappedTo; down; ) { // no circles: what it goes onto must not be strapped onto it
            if (down == v.id) return fail(L, "that would make a circle of straps");
            const ScriptVehicle* next = scriptVehicle(down);
            down = next ? next->strappedTo : 0;
        }
        RigidWorld::JointDesc j;
        j.type = RigidWorld::JointType::Fixed;
        j.a = world.vehicleBody(onto->vehicle);
        j.b = world.vehicleBody(v.vehicle);
        j.anchor = (world.position(j.a) + world.position(j.b)) * 0.5f; // (a fixed joint keeps them as they stand now)
        j.collide = false; // its wheels sit on the deck: no fight between the strap and the contacts
        const RigidWorld::JointId joint = world.addJoint(j);
        if (!joint) return fail(L, "the physics engine could not make the strap");
        v.strappedTo = onto->id;
        v.strap = joint;
        log::get("Scripts")->info("vehicle.strap: {} strapped onto {}", v.id, onto->id);
        lua_pushboolean(L, 1);
        return 1;
    });
    // vehicle.drag(id, target [, {at, strength}]) / vehicle.drag(id, nil): pulls the vehicle's drag point (its own space:
    // `at`, default its hitch point, a trailer's drawbar eye) toward `target` (world) on a soft spring, as a person
    // lifting a trailer by its drawbar walks it somewhere (Kees 8 Dec 19:31). Call it each frame with where the hands
    // are; nil lets go. strength: the spring's Hz (default 3, 1 soft to 6 firm).
    vm.registerFunction("vehicle", "drag", [this, fail](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == id; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.drag: there is no vehicle %d", id);
        ScriptVehicle& v = *it;
        RigidWorld& world = m_app->getModule<RigidBodyModule>()->world();
        auto letGo = [&] {
            if (v.dragJoint && world.hasJoint(v.dragJoint)) world.removeJoint(v.dragJoint);
            if (v.dragBody) world.remove(v.dragBody);
            v.dragJoint = 0; v.dragBody = 0;
        };
        if (lua_isnoneornil(L, 2)) {
            letGo();
            return 0;
        }
        const glm::vec3 target = ScriptVM::toVec3(L, 2, glm::vec3(0.0f));
        if (!v.dragBody || !world.hasJoint(v.dragJoint)) {
            letGo();
            glm::vec3 at = vehicleHitchPoint(v);
            float hz = 3.0f;
            if (lua_istable(L, 3)) {
                lua_getfield(L, 3, "at");
                if (!lua_isnil(L, -1)) at = ScriptVM::toVec3(L, lua_gettop(L), at);
                lua_pop(L, 1);
                hz = optNumber(L, 3, "strength", 3.0f, 0.5f, 10.0f);
            }
            const RigidWorld::BodyId body = world.vehicleBody(v.vehicle);
            const glm::vec3 point = glm::vec3(world.transform(body) * glm::vec4(at, 1.0f));
            RigidWorld::BodyDesc anchor;
            anchor.shape = RigidWorld::Shape::Sphere;
            anchor.radius = 0.05f;
            anchor.motion = RigidWorld::Motion::Kinematic;
            anchor.position = target;
            anchor.collidesWith = 0u; // touches nothing
            v.dragBody = world.add(anchor);
            RigidWorld::JointDesc j;
            j.type = RigidWorld::JointType::Spring;
            j.a = body;
            j.b = v.dragBody;
            j.anchor = point;
            j.anchorB = target;
            j.limited = true;
            j.min = 0.0f;
            j.max = 0.0f;
            j.frequency = hz;
            j.damping = 0.9f;
            j.collide = false;
            v.dragJoint = world.addJoint(j);
            if (!v.dragJoint) {
                letGo();
                return fail(L, "the physics engine could not make the drag joint");
            }
        }
        world.setTransform(v.dragBody, target, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        const RigidWorld::BodyId moved = world.vehicleBody(v.vehicle);
        if (!world.isActive(moved)) world.addImpulse(moved, glm::vec3(0.0f, 1e-3f, 0.0f), world.position(moved)); // wakes it
        lua_pushboolean(L, 1);
        return 1;
    });
    // vehicle.ramp(id [, out]) -> how far out (0..1), or nil + why: out true slides it out and down, false stows it.
    vm.registerFunction("vehicle", "ramp", [this, fail](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == id; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.ramp: there is no vehicle %d", id);
        ScriptVehicle& v = *it;
        if (v.ramp.length <= 0.0f) return fail(L, "it has no ramp (vehicle.spawn ramp = {...})");
        if (!lua_isnoneornil(L, 2)) {
            const bool out = lua_toboolean(L, 2) != 0;
            if (out && !v.ramp.out) {
                RigidWorld& world = m_app->getModule<RigidBodyModule>()->world();
                VehicleState s;
                if (world.vehicleState(v.vehicle, s) && std::abs(s.speed) > 0.5f) return fail(L, "it is moving");
            }
            v.ramp.out = out;
        }
        lua_pushnumber(L, static_cast<lua_Number>(v.ramp.t));
        return 1;
    });
    // vehicle.tip(id [, on]) -> the tray's angle now (degrees), or nil + why: on true tips it up (vehicle.spawn tray's tilt,
    // at its speed), false lowers it (G305).
    vm.registerFunction("vehicle", "tip", [this, fail](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [&](const ScriptVehicle& v) { return v.id == id; });
        if (it == m_scriptVehicles.end()) khy::luaError(L, "vehicle.tip: there is no vehicle %d", id);
        ScriptVehicle& v = *it;
        if (v.tray.tilt <= 0.0f) return fail(L, "it has no tray (vehicle.spawn tray = {...})");
        if (!lua_isnoneornil(L, 2)) v.tray.up = lua_toboolean(L, 2) != 0;
        lua_pushnumber(L, static_cast<lua_Number>(v.tray.angle));
        return 1;
    });
    // vehicle.remove(id)
    // vehicle.park(id [, on]) -> parked: asleep and free (no wheels, engine or tyres stepped) until a hit, a push or a
    // driver wakes it (G451)
    vm.registerFunction("vehicle", "park", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.park");
        auto* rb = m_app->getModule<RigidBodyModule>();
        if (!lua_isnoneornil(L, 2)) rb->world().setVehicleParked(v.vehicle, lua_toboolean(L, 2) != 0);
        lua_pushboolean(L, rb->world().vehicleParked(v.vehicle));
        return 1;
    });
    // vehicle.load(id, pieces [, {tip, jolt}]) -> taken, kg: loose pieces lying in it carried as one load (G449)
    vm.registerFunction("vehicle", "load", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.load");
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
        o.tipDegrees = optNumber(L, 3, "tip", o.tipDegrees, 1.0f, 180.0f);
        o.joltMps2 = optNumber(L, 3, "jolt", o.joltMps2, 0.0f, 1000.0f);
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        const size_t taken = rb->world().loadBodies(body, bodies, o);
        lua_pushinteger(L, static_cast<lua_Integer>(taken));
        lua_pushnumber(L, static_cast<lua_Number>(rb->world().loadOf(body).kg));
        return 2;
    });
    // vehicle.unload(id [, push]) -> n: the load goes loose again, moving as the vehicle did (+ push, m/s)
    vm.registerFunction("vehicle", "unload", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.unload");
        auto* rb = m_app->getModule<RigidBodyModule>();
        const glm::vec3 push = lua_istable(L, 2) ? ScriptVM::toVec3(L, 2) : glm::vec3(0.0f);
        lua_pushinteger(L, static_cast<lua_Integer>(rb->world().unloadBodies(rb->world().vehicleBody(v.vehicle), push).size()));
        return 1;
    });
    // vehicle.paint(id[, {main, secondary, tertiary, decal}]) -> the paint table: models.paint on the vehicle's body
    vm.registerFunction("vehicle", "paint", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.paint");
        return luaPaint(L, v.body, 2, "vehicle.paint");
    });
    // vehicle.woke() -> {id, ...}: the parked vehicles that woke by themselves this frame (hit, pushed, driven)
    vm.registerFunction("vehicle", "woke", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_vehiclesWoke.size()), 0);
        for (size_t i = 0; i < m_vehiclesWoke.size(); ++i) {
            lua_pushinteger(L, m_vehiclesWoke[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // vehicle.damage(id [, {on, toughness, wade, cage, parts}]) -> {on, health (1..0), drowned, totalled, hits, bent = {per wheel
    // 0..1}, dents (count), power (engine scale), cage (its solver), parts = {{name, state, harm}, ...}}. Damage is off until on = true (G438): a hit costs health and dents the body
    // where it landed, a hit at a corner bends that wheel (less grip, the car pulls), health below 1 weakens the
    // engine (half at 0), and 0.6 m of water over the body for 1.2 s drowns it (no power until vehicle.repair).
    vm.registerFunction("vehicle", "damage", [this, vehicle](lua_State* L) {
        const int id = vehicle(L, "vehicle.damage").id;
        ScriptVehicle* v = nullptr;
        for (ScriptVehicle& s : m_scriptVehicles)
            if (s.id == id) v = &s;
        if (!v) khy::luaError(L, "vehicle.damage: there is no vehicle %d", id);
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "on");
            if (!lua_isnil(L, -1)) v->damage.on = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            v->damage.toughness = optNumber(L, 2, "toughness", v->damage.toughness, 0.1f, 20.0f);
            v->damage.wadeDepth = optNumber(L, 2, "wade", v->damage.wadeDepth, 0.0f, 5.0f);
            v->damage.dirty = true;
            // Task 200 step 2 (khy/VehicleWreck.h): cage = true / "femfx" / "springs", parts = true. Read at the first hit.
            lua_getfield(L, 2, "cage");
            if (lua_isstring(L, -1) && lua_type(L, -1) == LUA_TSTRING) {
                v->wreckCage = true;
                v->wreckSolver = lua_tostring(L, -1);
            } else if (!lua_isnil(L, -1)) {
                v->wreckCage = lua_toboolean(L, -1) != 0;
            }
            lua_pop(L, 1);
            lua_getfield(L, 2, "parts");
            if (!lua_isnil(L, -1)) v->wreckParts = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        const VehicleDamage& d = v->damage;
        lua_createtable(L, 0, 8);
        lua_pushboolean(L, d.on);
        lua_setfield(L, -2, "on");
        lua_pushnumber(L, static_cast<lua_Number>(d.health));
        lua_setfield(L, -2, "health");
        lua_pushboolean(L, d.drowned);
        lua_setfield(L, -2, "drowned");
        lua_pushboolean(L, d.totalled());
        lua_setfield(L, -2, "totalled");
        lua_pushinteger(L, d.hits);
        lua_setfield(L, -2, "hits");
        lua_pushinteger(L, static_cast<lua_Integer>(d.dents.size()));
        lua_setfield(L, -2, "dents");
        lua_pushnumber(L, static_cast<lua_Number>(d.powerScale()));
        lua_setfield(L, -2, "power");
        lua_createtable(L, VehicleDamage::kMaxWheels, 0);
        for (int i = 0; i < VehicleDamage::kMaxWheels; ++i) {
            lua_pushnumber(L, static_cast<lua_Number>(d.bent[i]));
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "bent");
        // Task 200 step 2: the cage's solver ("femfx", "springs"; "none" before the first hit or without a cage) and the
        // doors and bumpers: {name, state = "on" | "hanging" | "off", harm (m of dent near it)}.
        lua_pushstring(L, v->wreck ? v->wreck->solverName() : "none");
        lua_setfield(L, -2, "cage");
        const size_t partCount = v->wreck ? v->wreck->parts().size() : 0;
        lua_createtable(L, static_cast<int>(partCount), 0);
        for (size_t i = 0; i < partCount; ++i) {
            const VehiclePart& p = v->wreck->parts()[i];
            lua_createtable(L, 0, 3);
            lua_pushstring(L, p.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, partStateName(p.state));
            lua_setfield(L, -2, "state");
            lua_pushnumber(L, static_cast<lua_Number>(p.harm));
            lua_setfield(L, -2, "harm");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "parts");
        return 1;
    });
    // vehicle.hit(id, speed [, pos [, push]]) -> health lost (0..1): a hit from a script (a falling load, a meteor) at world
    // pos (default: its nose), pushing it along push (default: back along its way). Needs damage on.
    vm.registerFunction("vehicle", "hit", [this, vehicle](lua_State* L) {
        const int id = vehicle(L, "vehicle.hit").id;
        const float speed = static_cast<float>(luaL_checknumber(L, 2));
        auto* rb = m_app->getModule<RigidBodyModule>();
        for (ScriptVehicle& s : m_scriptVehicles) {
            if (s.id != id) continue;
            RigidWorld& w = rb->world();
            const glm::mat4 t = w.transform(w.vehicleBody(s.vehicle)), inv = glm::inverse(t);
            const glm::vec3 pos = lua_isnoneornil(L, 3) ? glm::vec3(t[3]) + glm::normalize(glm::vec3(t[2])) : ScriptVM::toVec3(L, 3);
            glm::vec3 push = lua_isnoneornil(L, 4) ? -glm::vec3(t[2]) : ScriptVM::toVec3(L, 4);
            if (glm::length(push) < 1e-4f) push = -glm::vec3(t[2]);
            std::vector<glm::vec3> wheels;
            VehicleState st;
            if (w.vehicleState(s.vehicle, st))
                for (const VehicleWheelState& ws : st.wheels) wheels.push_back(glm::vec3(inv * ws.transform[3]));
            s.damage.cooldown = 0.0f;
            const float hurt = s.damage.hit(speed, glm::vec3(inv * glm::vec4(pos, 1.0f)), glm::vec3(inv * glm::vec4(glm::normalize(push), 0.0f)), wheels);
            if (hurt > 0.0f) m_vehicleHits.push_back({ s.id, speed, hurt, pos });
            lua_pushnumber(L, static_cast<lua_Number>(hurt));
            return 1;
        }
        return 0;
    });
    // vehicle.repair(id [, amount]) -> health: mends amount (0..1, default all). Wheels straighten twice as fast;
    // full health clears the dents and the flooded engine (the yard's repair).
    vm.registerFunction("vehicle", "repair", [this, vehicle](lua_State* L) {
        const int id = vehicle(L, "vehicle.repair").id;
        const float amount = lua_isnoneornil(L, 2) ? 1.0f : static_cast<float>(luaL_checknumber(L, 2));
        for (ScriptVehicle& s : m_scriptVehicles)
            if (s.id == id) {
                s.damage.repair(amount);
                if (auto* rb = m_app->getModule<RigidBodyModule>()) {
                    rb->world().setVehiclePower(s.vehicle, s.damage.powerScale());
                    for (int i = 0; i < VehicleDamage::kMaxWheels; ++i) rb->world().setVehicleWheelGrip(s.vehicle, i, s.damage.wheelGrip(i));
                    s.damage.dirty = false;
                }
                lua_pushnumber(L, static_cast<lua_Number>(s.damage.health));
                return 1;
            }
        return 0;
    });
    // vehicle.hits() -> {{id, speed, hurt, pos}, ...}: the hits that cost health this frame (sparks, sounds, a HUD flash)
    vm.registerFunction("vehicle", "hits", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_vehicleHits.size()), 0);
        for (size_t i = 0; i < m_vehicleHits.size(); ++i) {
            lua_createtable(L, 0, 4);
            lua_pushinteger(L, m_vehicleHits[i].id);
            lua_setfield(L, -2, "id");
            lua_pushnumber(L, static_cast<lua_Number>(m_vehicleHits[i].speed));
            lua_setfield(L, -2, "speed");
            lua_pushnumber(L, static_cast<lua_Number>(m_vehicleHits[i].hurt));
            lua_setfield(L, -2, "hurt");
            ScriptVM::pushVec3(L, m_vehicleHits[i].point);
            lua_setfield(L, -2, "pos");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // vehicle.riderFit(id, rider [, margin]) -> {fits, worst, checked, hidden, parts = {{part, depth, bone, pos, count}, ...}}
    // (hidden: points through a surface but inside the body's solid, not seen and not in parts; G670)
    // (G669): is the seated body `rider` (player.rideBody()) inside the vehicle's shell? Parts through a surface by more
    // than `margin` m (0.02), deepest first: "feet" through the floor, "head" through the roof (khy/RiderFit.h).
    vm.registerFunction("vehicle", "riderFit", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.riderFit");
        const auto rider = static_cast<ModelModule::InstanceId>(luaL_checkinteger(L, 2));
        const float margin = static_cast<float>(luaL_optnumber(L, 3, 0.02));
        auto* models = m_app->getModule<ModelModule>();
        const ModelData* body = models && models->instanceModel(v.body) ? models->model(models->instanceModel(v.body)) : nullptr;
        const ModelData* person = models && models->instanceModel(rider) ? models->model(models->instanceModel(rider)) : nullptr;
        if (!body || !person) return luaL_error(L, "vehicle.riderFit: the vehicle has no body drawn, or %d is no model copy", int(rider));
        const RiderFit fit = checkRiderFit(*body, models->transform(v.body), *person, models->transform(rider), models->boneWorld(rider), margin);
        lua_createtable(L, 0, 5);
        lua_pushboolean(L, fit.fits());
        lua_setfield(L, -2, "fits");
        lua_pushnumber(L, static_cast<lua_Number>(fit.worst));
        lua_setfield(L, -2, "worst");
        lua_pushinteger(L, fit.pointsChecked);
        lua_setfield(L, -2, "checked");
        lua_pushinteger(L, fit.pointsHidden);
        lua_setfield(L, -2, "hidden");
        lua_createtable(L, static_cast<int>(fit.parts.size()), 0);
        for (size_t i = 0; i < fit.parts.size(); ++i) {
            const RiderFitPart& p = fit.parts[i];
            lua_createtable(L, 0, 5);
            lua_pushstring(L, p.part.c_str());
            lua_setfield(L, -2, "part");
            lua_pushnumber(L, static_cast<lua_Number>(p.depth));
            lua_setfield(L, -2, "depth");
            lua_pushstring(L, p.bone.c_str());
            lua_setfield(L, -2, "bone");
            ScriptVM::pushVec3(L, p.at);
            lua_setfield(L, -2, "pos");
            lua_pushinteger(L, p.pointsOut);
            lua_setfield(L, -2, "count");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "parts");
        return 1;
    });
    vm.registerFunction("vehicle", "remove", [this, vehicle](lua_State* L) {
        const int id = vehicle(L, "vehicle.remove").id;
        std::erase_if(m_scriptVehicles, [&](const ScriptVehicle& v) {
            if (v.id != id) return false;
            dropVehicle(v);
            return true;
        });
        return 0;
    });
}

#else // no Jolt: no vehicles

bool ScriptModule::vehicleRiderPoints(int, VehicleRiderPoints&) { return false; }
bool ScriptModule::driveVehicle(int, const VehicleInput&) { return false; }
void ScriptModule::updateVehicles(float) {}
void ScriptModule::dropVehicle(const ScriptVehicle&) {}
void ScriptModule::releaseVehicles(const std::string*) {}
void ScriptModule::bindVehicles() {}

#endif

// (with or without Jolt: the kinds are data, the editor and scripts read them either way)
const VehicleKinds& ScriptModule::vehicleKinds() {
    const std::filesystem::path folder = m_gameData ? m_gameData->dataFolder() : std::filesystem::path();
    const std::vector<std::filesystem::path> files = folder.empty() ? std::vector<std::filesystem::path>{} : datafile::variants(folder, "vehicles");
    if (files.empty()) {
        m_vehicleKinds.clear();
        m_vehicleKindsFile.clear();
        return m_vehicleKinds;
    }
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(files.front(), ec);
    if (files.front() == m_vehicleKindsFile && !ec && written == m_vehicleKindsTime) return m_vehicleKinds;
    m_vehicleKindsFile = files.front();
    m_vehicleKindsTime = written;
    datafile::Loaded loaded;
    std::string why;
    std::vector<std::string> warnings;
    if (!datafile::load(folder, "vehicles", loaded, &why)) {
        log::get("Scripts")->warn("vehicles: {} not read ({}): the kinds stay as they were", m_vehicleKindsFile.string(), why);
        return m_vehicleKinds;
    }
    if (GameData::likesOn()) GameData::fillLikes(loaded.data); // (as data.load reads it)
    if (!m_vehicleKinds.load(loaded.data, &why, &warnings)) {
        log::get("Scripts")->warn("vehicles: {} not read ({}): the kinds stay as they were", m_vehicleKindsFile.string(), why);
        return m_vehicleKinds;
    }
    for (const std::string& w : warnings) log::get("Scripts")->warn("vehicles: {}", w);
    log::get("Scripts")->info("vehicles: {} kinds from {}", m_vehicleKinds.all().size(), m_vehicleKindsFile.string());
    return m_vehicleKinds;
}

} // namespace khy
