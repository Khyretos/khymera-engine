// vehicle.*: drivable bikes and cars from Lua, made from a model whose wheels are separate parts (kke/VehicleModel.h)
// on Jolt's vehicle physics (kke/Vehicle.h, docs/VEHICLES.md). A rider sits on one with player.ride in the game's
// player module (kke/VehicleRider.h).
//
// Learned from (idea only, nothing copied): Godot's VehicleBody3D, where a script sets throttle, brake and steering and
// seats the character itself (https://docs.godotengine.org/en/stable/classes/class_vehiclebody3d.html).
#include "kke/modules/ScriptModule.h"

#include "kke/Log.h"
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"
#include "kke/VehicleModel.h"
#include "kke/modules/ModelModule.h"
#if KKE_ENABLE_JOLT
#include "kke/modules/RigidBodyModule.h"
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace kke {

const ScriptModule::ScriptVehicle* ScriptModule::scriptVehicle(int id) const {
    const auto it = std::find_if(m_scriptVehicles.begin(), m_scriptVehicles.end(), [id](const ScriptVehicle& v) { return v.id == id; });
    return it == m_scriptVehicles.end() ? nullptr : &*it;
}

#if KKE_ENABLE_JOLT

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

} // namespace

bool ScriptModule::vehicleSeat(int id, glm::mat4& world) const {
    const ScriptVehicle* v = scriptVehicle(id);
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!v || !rb) return false;
    world = rb->world().transform(rb->world().vehicleBody(v->vehicle)) * glm::translate(glm::mat4(1.0f), v->seat);
    return true;
}

bool ScriptModule::driveVehicle(int id, const VehicleInput& input) {
    const ScriptVehicle* v = scriptVehicle(id);
    auto* rb = m_app->getModule<RigidBodyModule>();
    if (!v || !rb) return false;
    rb->world().setVehicleInput(v->vehicle, input);
    return true;
}

void ScriptModule::updateVehicles() {
    if (m_scriptVehicles.empty()) return;
    auto* rb = m_app->getModule<RigidBodyModule>();
    auto* models = m_app->getModule<ModelModule>();
    if (!rb || !models) return;
    VehicleState state;
    for (const ScriptVehicle& v : m_scriptVehicles) {
        models->setTransform(v.body, rb->world().transform(rb->world().vehicleBody(v.vehicle)));
        if (!rb->world().vehicleState(v.vehicle, state)) continue;
        for (size_t i = 0; i < v.wheels.size() && i < state.wheels.size(); ++i) models->setTransform(v.wheels[i], state.wheels[i].transform);
    }
}

void ScriptModule::releaseVehicles(const std::string* source) {
    auto* rb = m_app->getModule<RigidBodyModule>();
    auto* models = m_app->getModule<ModelModule>();
    std::erase_if(m_scriptVehicles, [&](const ScriptVehicle& v) {
        if (source && v.source != *source) return false;
        if (rb) rb->world().removeVehicle(v.vehicle);
        if (models) {
            models->remove(v.body);
            for (ModelModule::InstanceId w : v.wheels) models->remove(w);
        }
        return true;
    });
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
        if (!v) kke::luaError(L, "%s: there is no vehicle %d", what, id);
        return *v;
    };
    // vehicle.spawn(model, pos [, {yaw, mass, torque, rpm, lean, steer, grip, seat}]) -> id, or nil + why
    vm.registerFunction("vehicle", "spawn", [this, fail](lua_State* L) {
        const std::string asset = luaL_checkstring(L, 1);
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        auto* rb = m_app->getModule<RigidBodyModule>();
        auto* models = m_app->getModule<ModelModule>();
        if (!rb || !models) return fail(L, "this game has no physics or no models");
        if (!rb->world().supports(RigidWorld::Feature::Vehicles)) return fail(L, "this physics engine has no vehicles");
        constexpr size_t kMost = 32;
        if (m_scriptVehicles.size() >= kMost) return fail(L, "there are already 32 vehicles");
        ModelData data;
        std::string why;
        if (!loadAssetData(asset, data, &why)) return fail(L, why);
        VehicleModelParts parts;
        if (!splitVehicleModel(data, parts, &why)) return fail(L, asset + ": " + why);
        VehicleModelOptions o;
        o.mass = optNumber(L, 3, "mass", 0.0f, 0.0f, 40000.0f);
        o.torque = optNumber(L, 3, "torque", 0.0f, 0.0f, 5000.0f);
        o.rpm = optNumber(L, 3, "rpm", 0.0f, 0.0f, 20000.0f);
        o.steer = optNumber(L, 3, "steer", 0.0f, 0.0f, 60.0f);
        o.grip = optNumber(L, 3, "grip", 0.0f, 0.0f, 3.0f);
        o.lean = optNumber(L, 3, "lean", 0.0f, 0.0f, 60.0f);
        VehicleDesc d = describeVehicle(parts, o);
        const float yaw = optNumber(L, 3, "yaw", 0.0f, -36000.0f, 36000.0f);
        d.position = pos;
        d.rotation = glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f));
        const RigidWorld::VehicleId made = rb->world().addVehicle(d);
        if (!made) return fail(L, "the physics engine could not make the vehicle");
        ScriptVehicle v{ m_nextScriptVehicle++, m_vm->currentSource(), made, 0, {}, glm::vec3(0.0f) };
        v.seat = parts.seat;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "seat");
            if (!lua_isnil(L, -1)) v.seat = ScriptVM::toVec3(L, lua_gettop(L), v.seat);
            lua_pop(L, 1);
        }
        const std::vector<glm::vec3> centres = parts.centres;
        const glm::vec3 lo = parts.boundsMin, hi = parts.boundsMax;
        const std::string key = "vehicle/" + asset;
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
        log::get("Scripts")->info("vehicle.spawn {}: body ({:.2f}, {:.2f}, {:.2f}) .. ({:.2f}, {:.2f}, {:.2f})", asset, lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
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
    // vehicle.state(id) -> {pos, yaw, speed, rpm, gear, wheelsOnGround, seat}
    vm.registerFunction("vehicle", "state", [this, vehicle](lua_State* L) {
        const ScriptVehicle& v = vehicle(L, "vehicle.state");
        auto* rb = m_app->getModule<RigidBodyModule>();
        const RigidWorld::BodyId body = rb->world().vehicleBody(v.vehicle);
        VehicleState s;
        rb->world().vehicleState(v.vehicle, s);
        const glm::mat4 t = rb->world().transform(body);
        const glm::vec3 forward = glm::vec3(t[2]);
        lua_createtable(L, 0, 7);
        ScriptVM::pushVec3(L, glm::vec3(t[3]));
        lua_setfield(L, -2, "pos");
        lua_pushnumber(L, static_cast<lua_Number>(glm::degrees(std::atan2(forward.x, forward.z))));
        lua_setfield(L, -2, "yaw");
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
        glm::mat4 seat(1.0f);
        vehicleSeat(v.id, seat);
        ScriptVM::pushVec3(L, glm::vec3(seat[3]));
        lua_setfield(L, -2, "seat");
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
    // vehicle.remove(id)
    vm.registerFunction("vehicle", "remove", [this, vehicle](lua_State* L) {
        const int id = vehicle(L, "vehicle.remove").id;
        auto* rb = m_app->getModule<RigidBodyModule>();
        auto* models = m_app->getModule<ModelModule>();
        std::erase_if(m_scriptVehicles, [&](const ScriptVehicle& v) {
            if (v.id != id) return false;
            rb->world().removeVehicle(v.vehicle);
            if (models) {
                models->remove(v.body);
                for (ModelModule::InstanceId w : v.wheels) models->remove(w);
            }
            return true;
        });
        return 0;
    });
}

#else // no Jolt: no vehicles

bool ScriptModule::vehicleSeat(int, glm::mat4&) const { return false; }
bool ScriptModule::driveVehicle(int, const VehicleInput&) { return false; }
void ScriptModule::updateVehicles() {}
void ScriptModule::releaseVehicles(const std::string*) {}
void ScriptModule::bindVehicles() {}

#endif

} // namespace kke
