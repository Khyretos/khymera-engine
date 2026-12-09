#include "khy/ScriptBodySpawn.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/euler_angles.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy::script_body {

namespace {

const char* nameOf(Kind k) {
    switch (k) {
    case Kind::Box: return "physics.box";
    case Kind::Sphere: return "physics.sphere";
    case Kind::Capsule: return "physics.capsule";
    case Kind::Wedge: return "physics.wedge";
    case Kind::Hull: return "physics.hull";
    }
    return "physics";
}

// The corners of physics.hull{points = {Vec, ...}}: 4 to kMaxHullPoints, each within 100 m of the centre.
std::vector<glm::vec3> readPoints(lua_State* L, int table, const char* what) {
    std::vector<glm::vec3> out;
    lua_getfield(L, table, "points");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        khy::luaError(L, "%s: points must be a list of Vec (the hull's corners around pos)", what);
    }
    const auto n = static_cast<size_t>(lua_rawlen(L, -1));
    if (n < 4 || n > script_net::BodySpawn::kMaxHullPoints) {
        lua_pop(L, 1);
        khy::luaError(L, "%s: a hull needs 4 to %d points, got %d", what, int(script_net::BodySpawn::kMaxHullPoints), int(n));
    }
    out.reserve(n);
    for (size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, -1, static_cast<lua_Integer>(i));
        const glm::vec3 p = ScriptVM::toVec3(L, -1, glm::vec3(NAN));
        lua_pop(L, 1);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || glm::any(glm::greaterThan(glm::abs(p), glm::vec3(100.0f)))) {
            lua_pop(L, 1);
            khy::luaError(L, "%s: point %d is not a Vec within 100 m of pos", what, int(i));
        }
        out.push_back(p);
    }
    lua_pop(L, 1);
    // All on one plane (or a line): no volume, nothing to collide with.
    glm::vec3 lo = out[0], hi = out[0];
    for (const glm::vec3& p : out) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const glm::vec3 a = out[0];
    bool solid = false;
    for (size_t i = 1; i < out.size() && !solid; ++i)
        for (size_t j = i + 1; j < out.size() && !solid; ++j)
            for (size_t k = j + 1; k < out.size() && !solid; ++k)
                solid = std::abs(glm::dot(glm::cross(out[i] - a, out[j] - a), out[k] - a)) > 1e-6f;
    if (!solid) khy::luaError(L, "%s: the points are flat (all on one plane); a hull needs volume", what);
    return out;
}

// A whole-number bit mask field (0 .. 2^32 - 1); anything else (nil, a name, a fraction) gives `fallback`.
uint32_t maskField(lua_State* L, int table, const char* key, uint32_t fallback) {
    lua_getfield(L, table, key);
    int isInt = 0;
    const lua_Integer v = lua_tointegerx(L, -1, &isInt);
    lua_pop(L, 1);
    return isInt && v >= 0 && v <= lua_Integer(0xFFFFFFFFu) ? uint32_t(v) : fallback;
}

} // namespace

glm::quat fromEulerDegrees(const glm::vec3& pyr) {
    const glm::vec3 r = glm::radians(glm::clamp(pyr, glm::vec3(-3600.0f), glm::vec3(3600.0f)));
    return glm::normalize(glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1)));
}

glm::vec3 eulerDegrees(const glm::quat& q) {
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
    glm::extractEulerAngleYXZ(glm::mat4_cast(glm::normalize(q)), yaw, pitch, roll);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}

glm::quat readRotation(lua_State* L, int table) {
    lua_getfield(L, table, "quat");
    if (lua_istable(L, -1)) {
        const int t = lua_gettop(L);
        const glm::quat q(ScriptVM::fieldNumber(L, t, "w", 1.0f), ScriptVM::fieldNumber(L, t, "x", 0.0f), ScriptVM::fieldNumber(L, t, "y", 0.0f),
                          ScriptVM::fieldNumber(L, t, "z", 0.0f));
        lua_pop(L, 1);
        const float len = glm::length(q);
        if (!(len > 1e-4f) || !std::isfinite(len)) khy::luaError(L, "physics: quat needs x, y, z, w with a length above 0");
        return q / len;
    }
    lua_pop(L, 1);
    lua_getfield(L, table, "rot");
    const bool hasRot = !lua_isnil(L, -1);
    lua_pop(L, 1);
    if (hasRot) return fromEulerDegrees(ScriptVM::fieldVec3(L, table, "rot", glm::vec3(0.0f)));
    const float yaw = std::clamp(ScriptVM::fieldNumber(L, table, "yaw", 0.0f), -3600.0f, 3600.0f); // a turned wall
    return glm::angleAxis(glm::radians(yaw), glm::vec3(0, 1, 0));
}

glm::quat readTurn(lua_State* L, int index) {
    index = lua_absindex(L, index);
    luaL_checkany(L, index);
    bool quat = false;
    if (lua_istable(L, index)) {
        lua_getfield(L, index, "w");
        quat = !lua_isnil(L, -1);
        lua_pop(L, 1);
    }
    lua_createtable(L, 0, 1); // read as the options of a new body are: {quat = ...} or {rot = ...}
    lua_pushvalue(L, index);
    lua_setfield(L, -2, quat ? "quat" : "rot");
    const glm::quat q = readRotation(L, lua_gettop(L));
    lua_pop(L, 1);
    return q;
}

void teleport(lua_State* L, RigidWorld& world, RigidWorld::BodyId body) {
    luaL_checktype(L, 2, LUA_TTABLE);
    const float none = std::numeric_limits<float>::quiet_NaN(); // a number left out stays "none", and is refused
    const glm::vec3 at = ScriptVM::toVec3(L, 2, glm::vec3(none));
    if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) khy::luaError(L, "physics.setPosition: the place needs x, y and z as numbers");
    const glm::quat turn = lua_isnoneornil(L, 3) ? world.rotation(body) : readTurn(L, 3);
    world.setTransform(body, at, turn);
    world.setVelocity(body, glm::vec3(0.0f)); // a static body has none: both calls leave it alone
    world.setAngularVelocity(body, glm::vec3(0.0f));
}

RigidWorld::CharacterDesc readCharacter(lua_State* L, int at) {
    luaL_checktype(L, at, LUA_TTABLE);
    RigidWorld::CharacterDesc d;
    d.radius = std::clamp(ScriptVM::fieldNumber(L, at, "radius", d.radius), 0.1f, 2.0f);
    d.height = std::max(ScriptVM::fieldNumber(L, at, "height", d.height), 2.0f * d.radius + 0.1f);
    d.stepUp = std::clamp(ScriptVM::fieldNumber(L, at, "stepUp", d.stepUp), 0.0f, 1.0f);
    d.maxSlopeDegrees = std::clamp(ScriptVM::fieldNumber(L, at, "maxSlope", d.maxSlopeDegrees), 1.0f, 89.0f);
    // A character is a body others bump into (players, other characters that say so too) unless the script says not:
    // an enemy you walk through is a bug, not a default (2026-11-27).
    lua_getfield(L, at, "solid");
    d.solidToCharacters = lua_isnoneornil(L, -1) || lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    lua_getfield(L, at, "pos");
    if (lua_istable(L, -1)) d.position = ScriptVM::toVec3(L, -1);
    lua_pop(L, 1);
    return d;
}

RigidWorld::CharacterInput readCharacterInput(lua_State* L, int at) {
    RigidWorld::CharacterInput in;
    in.move = ScriptVM::toVec3(L, at);
    in.move.y = 0.0f;
    in.jump = lua_toboolean(L, at + 1) != 0;
    return in;
}

std::vector<glm::vec3> wedgePoints(const glm::vec3& h) {
    return { { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { -h.x, -h.y, h.z }, { h.x, -h.y, h.z }, { -h.x, h.y, h.z }, { h.x, h.y, h.z } };
}

void read(lua_State* L, int table, Kind kind, script_net::BodySpawn& d) {
    const char* what = nameOf(kind);
    luaL_checktype(L, table, LUA_TTABLE);
    d.shape = kind == Kind::Sphere ? Shape::Sphere : kind == Kind::Capsule ? Shape::Capsule : kind == Kind::Box ? Shape::Box : Shape::Hull;
    d.position = ScriptVM::fieldVec3(L, table, "pos", glm::vec3(0, 2, 0));
    d.velocity = ScriptVM::fieldVec3(L, table, "velocity", glm::vec3(0.0f));
    d.radius = std::clamp(ScriptVM::fieldNumber(L, table, "radius", 0.25f), 0.02f, 100.0f);
    // A moving box up to 200 m a side; a static one (ground out to the horizon, physics.ground) up to 10 km.
    const bool fixedInPlace = ScriptVM::fieldBool(L, table, "static", false);
    d.halfExtents = glm::clamp(ScriptVM::fieldVec3(L, table, "size", glm::vec3(0.5f)) * 0.5f, glm::vec3(0.01f),
                               glm::vec3(fixedInPlace ? kMaxStaticHalfExtent : kMaxMovingHalfExtent));
    d.halfHeight = 0.0f;
    d.points.clear();
    if (kind == Kind::Capsule) {
        // height: end to end, the round caps included; at least a little more than the ball the caps make.
        const float height = ScriptVM::fieldNumber(L, table, "height", 1.0f);
        d.halfHeight = std::clamp(height * 0.5f - d.radius, 0.01f, 100.0f);
    } else if (kind == Kind::Wedge) {
        d.points = wedgePoints(d.halfExtents);
    } else if (kind == Kind::Hull) {
        d.points = readPoints(L, table, what);
    }
    d.density = std::clamp(ScriptVM::fieldNumber(L, table, "density", 500.0f), 1.0f, 1.0e5f);
    d.friction = ScriptVM::fieldNumber(L, table, "friction", 0.6f);
    d.restitution = ScriptVM::fieldNumber(L, table, "bounce", 0.1f);
    d.material = uint32_t(std::max(0.0f, ScriptVM::fieldNumber(L, table, "material", 0.0f)));
    d.isStatic = ScriptVM::fieldBool(L, table, "static", false);
    d.color = ScriptVM::fieldVec3(L, table, "color", glm::vec3(0.8f));
    // How it looks; it collides the same (docs/SCRIPTING.md "Invisible and glass bodies").
    d.look = !ScriptVM::fieldBool(L, table, "visible", true) ? script_net::BodySpawn::Hidden
             : ScriptVM::fieldBool(L, table, "glass", false) ? script_net::BodySpawn::Glass
                                                             : script_net::BodySpawn::Solid;
    d.cloudy = std::clamp(ScriptVM::fieldNumber(L, table, "cloudy", 0.0f), 0.0f, 1.0f);
    d.rotation = readRotation(L, table);
    // Collision layers as bit masks; the game (ScriptModule) also takes names from game.json "collisionLayers".
    d.layers = maskField(L, table, "layers", 1u);
    d.collidesWith = maskField(L, table, "collidesWith", ~0u);
    d.fadeGroup = uint32_t(std::clamp(ScriptVM::fieldNumber(L, table, "fadeGroup", 0.0f), 0.0f, 4294967295.0f));
}

RigidWorld::BodyDesc toDesc(const script_net::BodySpawn& b) {
    RigidWorld::BodyDesc d;
    switch (b.shape) {
    case Shape::Box: d.shape = RigidWorld::Shape::Box; break;
    case Shape::Sphere: d.shape = RigidWorld::Shape::Sphere; break;
    case Shape::Capsule: d.shape = RigidWorld::Shape::Capsule; break;
    case Shape::Hull: d.shape = RigidWorld::Shape::ConvexHull; break;
    }
    d.position = b.position;
    d.velocity = b.velocity;
    d.radius = b.radius;
    d.halfHeight = b.halfHeight;
    d.halfExtents = b.halfExtents;
    d.points = b.points;
    d.density = b.density;
    d.friction = b.friction;
    d.restitution = b.restitution;
    d.material = b.material;
    d.rotation = b.rotation;
    d.layers = b.layers;
    d.collidesWith = b.collidesWith;
    if (b.isStatic) d.motion = RigidWorld::Motion::Static;
    return d;
}

void capsuleTriangles(float r, float h, std::vector<glm::vec3>& pos, std::vector<glm::vec3>& nrm, std::vector<uint32_t>& idx) {
    const int rings = 8, segs = 12; // rings even: the middle ring is drawn twice, once for each cap, with the straight part between
    const uint32_t base = uint32_t(pos.size());
    int rows = 0;
    for (int i = 0; i <= rings; ++i) {
        for (int copy = 0; copy < (i == rings / 2 ? 2 : 1); ++copy) {
            const float th = glm::pi<float>() * float(i) / float(rings);
            const float lift = (i < rings / 2 || (i == rings / 2 && copy == 0)) ? h : -h;
            for (int j = 0; j <= segs; ++j) {
                const float ph = glm::two_pi<float>() * float(j) / float(segs);
                const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
                pos.push_back(n * r + glm::vec3(0.0f, lift, 0.0f));
                nrm.push_back(n);
            }
            ++rows;
        }
    }
    for (int i = 0; i + 1 < rows; ++i)
        for (int j = 0; j < segs; ++j) {
            const uint32_t a = base + uint32_t(i * (segs + 1) + j), c = a + uint32_t(segs + 1);
            idx.insert(idx.end(), { a, a + 1, c, a + 1, c + 1, c });
        }
}

void readFadeGroups(lua_State* L, int index, std::vector<uint32_t>& out) {
    out.clear();
    if (!lua_istable(L, index)) return;
    for (lua_Integer i = 1;; ++i) {
        lua_rawgeti(L, index, i);
        const bool num = lua_isnumber(L, -1) != 0;
        const lua_Number g = num ? lua_tonumber(L, -1) : 0.0;
        lua_pop(L, 1);
        if (!num) break;
        if (g >= 1.0 && g <= 4294967295.0) out.push_back(uint32_t(g));
    }
}

} // namespace khy::script_body
