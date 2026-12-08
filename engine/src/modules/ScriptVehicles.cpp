// vehicle.*: drivable bikes and cars from Lua, made from a model whose wheels are separate parts (khy/VehicleModel.h)
// on Jolt's vehicle physics (khy/Vehicle.h, docs/VEHICLES.md). A rider sits on one with player.ride in the game's
// player module (khy/VehicleRider.h).
//
// Learned from (idea only, nothing copied): Godot's VehicleBody3D, where a script sets throttle, brake and steering and
// seats the character itself (https://docs.godotengine.org/en/stable/classes/class_vehiclebody3d.html).
#include "khy/modules/ScriptModule.h"

#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/RiderPose.h"
#include "khy/ScriptVM.h"
#include "khy/VehicleModel.h"
#include "khy/modules/ModelModule.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/RigidBodyModule.h"
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <lua.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace khy {

const ScriptModule::ScriptVehicle* ScriptModule::scriptVehicle(int id) const {
    const auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [id](const ScriptVehicle& v) { return v.id == id; });
    return it == m_scriptVehicles.end() ? nullptr : &*it;
}

#if KHY_ENABLE_JOLT

namespace {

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
        if (const int i = own->find("hitch"); i >= 0) return own->shapes[size_t(i)].position;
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
    out = riderPoints(rb->world().transform(rb->world().vehicleBody(v->vehicle)) * objectWhole(v->body), own, v->guesses, v->seat);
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

void ScriptModule::updateVehicles() {
    if (m_scriptVehicles.empty()) return;
    auto* rb = m_app->getModule<RigidBodyModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!rb || !models) return;
    VehicleState state;
    for (ScriptVehicle& v : m_scriptVehicles) {
        if (v.towedBy && !rb->world().hasJoint(v.hitch)) v.towedBy = 0, v.hitch = 0; // its tow went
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
        models->setTransform(v.body, rb->world().transform(rb->world().vehicleBody(v.vehicle)));
        if (!rb->world().vehicleState(v.vehicle, state)) continue;
        for (size_t i = 0; i < v.wheels.size() && i < state.wheels.size(); ++i) models->setTransform(v.wheels[i], state.wheels[i].transform);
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
            other.towedBy = 0, other.hitch = 0;
        }
    if (rb && v.hitch && rb->world().hasJoint(v.hitch)) rb->world().removeJoint(v.hitch);
    if (rb) rb->world().removeVehicle(v.vehicle);
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    models->remove(v.body);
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
    // vehicle.spawn(model, pos [, {yaw, mass, torque, rpm, lean, steer, grip, seat, bed, bedFloor, bedWall, bedWidth, bedColor, trailer, hide}]) -> id, or nil + why
    // vehicle.spawn(instance [, nil, {...}]): the placed model becomes the vehicle, standing where it stands.
    vm.registerFunction("vehicle", "spawn", [this, fail](lua_State* L) {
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
        }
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
        if (!splitVehicleModel(data, parts, &why)) return fail(L, asset + ": " + why);
        VehicleModelOptions o;
        o.mass = optNumber(L, 3, "mass", 0.0f, 0.0f, 40000.0f);
        o.torque = optNumber(L, 3, "torque", 0.0f, 0.0f, 5000.0f);
        o.rpm = optNumber(L, 3, "rpm", 0.0f, 0.0f, 20000.0f);
        o.steer = optNumber(L, 3, "steer", 0.0f, 0.0f, 60.0f);
        o.grip = optNumber(L, 3, "grip", 0.0f, 0.0f, 3.0f);
        o.lean = optNumber(L, 3, "lean", 0.0f, 0.0f, 60.0f);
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
        const float yaw = optNumber(L, 3, "yaw", 0.0f, -36000.0f, 36000.0f);
        d.position = pos;
        d.rotation = fromPlaced ? standing : glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        const RigidWorld::VehicleId made = rb->world().addVehicle(d);
        if (!made) return fail(L, "the physics engine could not make the vehicle");
        ScriptVehicle v;
        v.id = m_nextScriptVehicle++;
        v.source = m_vm->currentSource();
        v.vehicle = made;
        v.seat = parts.seat;
        v.guesses = vehicleRiderShapes(parts, d.towed);
        v.towed = d.towed;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "bedColor");
            if (!lua_isnil(L, -1)) {
                v.wallColor = ScriptVM::toVec3(L, lua_gettop(L), v.wallColor);
                for (const VehicleDesc::Box& b : d.boxes)
                    if (b.wall) v.shownWalls.push_back(b);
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
        if (from) v.fromAt = models->transform(from);
        const std::string key = "vehicle/" + asset + (hidden.empty() ? std::string() : "#hide" + hidden);
        auto modelFor = [models](const std::string& k, ModelData&& m) {
            if (const ModelModule::ModelId had = models->find(k)) return had;
            return models->add(std::move(m), k);
        };
        v.body = models->spawn(modelFor(key + "#body", std::move(parts.body)));
        for (size_t i = 0; i < parts.wheels.size(); ++i)
            v.wheels.push_back(models->spawn(modelFor(key + "#wheel" + std::to_string(i), std::move(parts.wheels[i]))));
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
    // vehicle.state(id) -> {pos, yaw, right, up, forward, speed, rpm, gear, wheelsOnGround, seat, trailer, towedBy, hitchGap}
    vm.registerFunction("vehicle", "state", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.state");
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        VehicleState s;
        rb->world().vehicleState(v.vehicle, s);
        const glm::mat4 t = rb->world().transform(body);
        const glm::vec3 forward = glm::vec3(t[2]);
        lua_createtable(L, 0, 13);
        ScriptVM::pushVec3(L, glm::vec3(t[3]));
        lua_setfield(L, -2, "pos");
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
    // vehicle.reset(id [, pos [, yaw]]): upright and still, where it is or at pos.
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
        it->towedBy = 0, it->hitch = 0;
        return 0;
    });
    // vehicle.remove(id)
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
void ScriptModule::updateVehicles() {}
void ScriptModule::dropVehicle(const ScriptVehicle&) {}
void ScriptModule::releaseVehicles(const std::string*) {}
void ScriptModule::bindVehicles() {}

#endif

} // namespace khy
