#include "CarryModule.h"
#include "PlayerModule.h"

#include "kke/Application.h"
#include "kke/LuaAux.h"
#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/ScriptBreakables.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"

#include <algorithm>
#include <limits>
#include <map>
#include <typeindex>

namespace starter {

using kke::RigidWorld;
using BodyId = RigidWorld::BodyId;

std::vector<kke::ModuleDependency> CarryModule::dependencies() const {
    return { { std::type_index(typeid(kke::RigidBodyModule)), true, "the pieces are physics bodies" },
             { std::type_index(typeid(kke::ScriptModule)), true, "the carry.* Lua table and the breakables" },
             { std::type_index(typeid(PlayerModule)), true, "where the chest is" } };
}

void CarryModule::init(kke::Application& app) {
    m_app = &app;
    m_world = &app.getModule<kke::RigidBodyModule>()->world();
    m_scripts = app.getModule<kke::ScriptModule>();
    registerLua();
}

kke::RigidBreakables* CarryModule::breakables() {
    kke::ScriptBreakables* sb = m_scripts ? m_scripts->rigidBreakables() : nullptr;
    return sb ? &sb->rigid() : nullptr;
}

// A loose piece: a moving (or lying still) body of a breakable, none of it held by the world.
bool CarryModule::describe(BodyId body, Piece& out) {
    kke::RigidBreakables* rb = breakables();
    if (!rb || body == RigidWorld::kNoBody) return false;
    const uint32_t object = rb->ownerOf(body);
    if (!object) return false;
    const kke::RigidFracture* f = rb->fracture(object);
    if (!f) return false;
    float mass = 0.0f, volume = 0.0f;
    std::map<uint8_t, float> byMaterial; // volume per material
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb->bodyOf(object, c) != body) continue;
        if (rb->chunkHeld(object, c) || rb->anchored(object, c)) return false; // still part of the building
        const kke::RigidFracture::Chunk& ch = f->chunks[c];
        const float density = ch.material < f->materials.size() ? f->materials[ch.material].density : 1000.0f;
        mass += ch.volume * density;
        volume += ch.volume;
        byMaterial[ch.material] += ch.volume;
        const glm::mat4 m = rb->chunkTransform(object, c);
        for (const glm::vec3& p : ch.hull) {
            const glm::vec3 w = glm::vec3(m * glm::vec4(p, 1.0f));
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
        }
    }
    if (mass <= 0.0f) return false;
    uint8_t most = 0;
    float best = -1.0f;
    for (const auto& [mat, vol] : byMaterial)
        if (vol > best) { best = vol; most = mat; }
    out.body = body;
    out.object = object;
    out.mass = mass;
    out.volume = volume;
    out.material = most < f->materials.size() ? f->materials[most].name : std::string("stone");
    out.size = hi - lo;
    out.pos = m_world->centerOfMass(body);
    return true;
}

void CarryModule::push(lua_State* L, const Piece& p) {
    lua_createtable(L, 0, 7);
    lua_pushinteger(L, static_cast<lua_Integer>(p.body));
    lua_setfield(L, -2, "body");
    lua_pushinteger(L, static_cast<lua_Integer>(p.object));
    lua_setfield(L, -2, "object");
    lua_pushnumber(L, p.mass);
    lua_setfield(L, -2, "mass");
    lua_pushnumber(L, p.volume);
    lua_setfield(L, -2, "volume");
    lua_pushstring(L, p.material.c_str());
    lua_setfield(L, -2, "material");
    kke::ScriptVM::pushVec3(L, p.size);
    lua_setfield(L, -2, "size");
    kke::ScriptVM::pushVec3(L, p.pos);
    lua_setfield(L, -2, "pos");
}

void CarryModule::update(const kke::UpdateContext& ctx) {
    if (m_held == RigidWorld::kNoBody) return;
    Piece p;
    PlayerModule* player = m_app->getModule<PlayerModule>();
    if (!describe(m_held, p) || !player) { // split by a hit, or taken
        m_held = RigidWorld::kNoBody;
        return;
    }
    const glm::vec3 target = player->position() + glm::vec3(0.0f, chestUp + lift, 0.0f) + player->facing() * (ahead + 0.5f * std::max(p.size.x, p.size.z));
    const glm::vec3 to = target - p.pos;
    if (glm::length(to) > letGoAt) { // caught on something
        m_held = RigidWorld::kNoBody;
        return;
    }
    // Close the gap in about a tenth of a second, no faster than maxSpeed; the spin dies down.
    glm::vec3 v = to / std::max(0.1f, ctx.dt * 6.0f);
    const float speed = glm::length(v);
    if (speed > maxSpeed) v *= maxSpeed / speed;
    m_world->setVelocity(m_held, v);
    m_world->setAngularVelocity(m_held, m_world->angularVelocity(m_held) * 0.8f);
}

void CarryModule::registerLua() {
    if (!m_scripts) return;
    kke::ScriptVM& vm = m_scripts->vm();
    // carry.aim(from, dir [, max = 3]) -> piece or nil
    vm.registerFunction("carry", "aim", [this](lua_State* L) {
        const glm::vec3 from = kke::ScriptVM::toVec3(L, 1);
        glm::vec3 dir = kke::ScriptVM::toVec3(L, 2, glm::vec3(0.0f, 0.0f, -1.0f));
        const float maxDist = static_cast<float>(luaL_optnumber(L, 3, 3.0));
        if (glm::length(dir) < 1e-6f) return 0;
        dir = glm::normalize(dir);
        const RigidWorld::RayHit hit = m_world->raycastWithDebris(from, dir, maxDist);
        Piece p;
        if (!hit.hit || hit.body == m_held || !describe(hit.body, p)) return 0;
        push(L, p);
        return 1;
    });
    // carry.pickUp(body) -> true
    vm.registerFunction("carry", "pickUp", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        Piece p;
        const bool ok = describe(body, p);
        if (ok) {
            m_held = body;
            m_world->setMotion(body, RigidWorld::Motion::Dynamic); // a piece lying still (restAfter) moves again
        }
        lua_pushboolean(L, ok);
        return 1;
    });
    vm.registerFunction("carry", "held", [this](lua_State* L) {
        Piece p;
        if (m_held == RigidWorld::kNoBody || !describe(m_held, p)) return 0;
        push(L, p);
        return 1;
    });
    // carry.lift(m = 0): hold the piece this much higher than the chest (skip.lua: over the skip's rim).
    vm.registerFunction("carry", "lift", [this](lua_State* L) {
        lift = std::clamp(static_cast<float>(luaL_optnumber(L, 1, 0.0)), 0.0f, 1.0f);
        return 0;
    });
    vm.registerFunction("carry", "drop", [this](lua_State*) {
        m_held = RigidWorld::kNoBody;
        return 0;
    });
    // carry.throw(speed = 6): let go, thrown along the player's facing and a little up.
    vm.registerFunction("carry", "throw", [this](lua_State* L) {
        const float speed = static_cast<float>(luaL_optnumber(L, 1, 6.0));
        if (m_held != RigidWorld::kNoBody) {
            PlayerModule* player = m_app->getModule<PlayerModule>();
            const glm::vec3 dir = glm::normalize((player ? player->facing() : glm::vec3(0, 0, -1)) + glm::vec3(0.0f, 0.35f, 0.0f));
            m_world->setVelocity(m_held, dir * speed);
        }
        m_held = RigidWorld::kNoBody;
        return 0;
    });
    // carry.inside(min, max) -> {piece, ...}: loose pieces whose centre of mass is in the box.
    vm.registerFunction("carry", "inside", [this](lua_State* L) {
        const glm::vec3 lo = kke::ScriptVM::toVec3(L, 1), hi = kke::ScriptVM::toVec3(L, 2);
        lua_newtable(L);
        kke::RigidBreakables* rb = breakables();
        if (!rb) return 1;
        std::vector<RigidWorld::BodyBox> boxes;
        m_world->bodiesInBox(lo, hi, boxes, true);
        int n = 0;
        for (const RigidWorld::BodyBox& box : boxes) {
            const BodyId b = box.id;
            Piece p;
            if (b == m_held || !describe(b, p)) continue;
            if (glm::any(glm::lessThan(p.pos, lo)) || glm::any(glm::greaterThan(p.pos, hi))) continue;
            push(L, p);
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // carry.take(body) -> mass, material (nil when it isn't a loose piece)
    vm.registerFunction("carry", "take", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        Piece p;
        kke::RigidBreakables* rb = breakables();
        if (!rb || !describe(body, p)) return 0;
        std::vector<uint32_t> chunks;
        const kke::RigidFracture* f = rb->fracture(p.object);
        for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
            if (rb->bodyOf(p.object, c) == body) chunks.push_back(c);
        if (body == m_held) m_held = RigidWorld::kNoBody;
        rb->takeChunks(p.object, chunks);
        lua_pushnumber(L, p.mass);
        lua_pushstring(L, p.material.c_str());
        return 2;
    });
    // carry.materialAt(body, point) -> the material of the breakable piece nearest `point` in that
    // body (standing parts too: what a hammer hit, D-41), or nil when the body isn't a breakable's.
    vm.registerFunction("carry", "materialAt", [this](lua_State* L) {
        const auto body = static_cast<BodyId>(luaL_checkinteger(L, 1));
        const glm::vec3 point = kke::ScriptVM::toVec3(L, 2);
        kke::RigidBreakables* rb = breakables();
        const uint32_t object = rb ? rb->ownerOf(body) : 0;
        const kke::RigidFracture* f = object ? rb->fracture(object) : nullptr;
        if (!f) return 0;
        float best = std::numeric_limits<float>::max();
        int material = -1;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (rb->bodyOf(object, c) != body) continue;
            const glm::vec3 centre = glm::vec3(rb->chunkTransform(object, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            const float d = glm::dot(centre - point, centre - point);
            if (d < best) {
                best = d;
                material = f->chunks[c].material;
            }
        }
        if (material < 0 || static_cast<size_t>(material) >= f->materials.size()) return 0;
        lua_pushstring(L, f->materials[static_cast<size_t>(material)].name.c_str());
        return 1;
    });
    vm.registerFunction("carry", "materialOf", [this](lua_State* L) {
        Piece p;
        if (!describe(static_cast<BodyId>(luaL_checkinteger(L, 1)), p)) return 0;
        lua_pushstring(L, p.material.c_str());
        return 1;
    });
}

} // namespace starter
