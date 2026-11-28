#include "CarryModule.h"
#include "PlayerModule.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/LuaAux.h"
#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/ScriptBreakables.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstdlib>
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
    glm::vec3 llo = lo, lhi = hi; // in the body's own frame
    const glm::mat4 toBody = glm::inverse(m_world->transform(body));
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
            const glm::vec3 l = glm::vec3(toBody * glm::vec4(w, 1.0f));
            llo = glm::min(llo, l);
            lhi = glm::max(lhi, l);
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
    out.mid = 0.5f * (lo + hi);
    out.localMid = 0.5f * (llo + lhi);
    out.localHalf = 0.5f * (lhi - llo);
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
    PlayerModule* player = m_app->getModule<PlayerModule>();
    Piece p;
    if (m_held != RigidWorld::kNoBody && (!describe(m_held, p) || !player)) m_held = RigidWorld::kNoBody; // split by a hit, or taken
    if (m_held == RigidWorld::kNoBody) {
        if (player && m_armsOn) player->carryBox(std::nullopt);
        m_armsOn = false;
        m_dirSet = false;
        m_lastMidSet = false;
        return;
    }
    // The breakables lay a slow piece to rest (kinematic, asleep): a piece held still in the arms would freeze
    // in the air and stop following (the build check: hands 17-28 cm off, a plank that would not come along).
    if (!m_world->isActive(m_held)) m_world->setMotion(m_held, RigidWorld::Motion::Dynamic);
    // G155: carried in the arms, the way a person carries a board or a box: its longest side across the
    // body, its thinnest up and down, its near side `ahead` in front of the body and its middle at chestUp.
    // The hands go on its own box (PlayerBody::poseCarry), so it is turned square to them first.
    // The way it is carried turns with the body round the body, at most turnRate: turning on the spot, it
    // swings round in front of the chest, never through it (straight to the new front it went through
    // the capsule and over the head, the frames of a turn round).
    glm::vec3 facing = player->facing();
    facing.y = 0.0f;
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec3(0.0f, 0.0f, -1.0f);
    if (!m_dirSet) {
        m_dir = facing;
        m_dirSet = true;
    }
    {
        const float now = std::atan2(m_dir.x, m_dir.z), want = std::atan2(facing.x, facing.z);
        float d = want - now;
        while (d > glm::pi<float>()) d -= glm::two_pi<float>();
        while (d < -glm::pi<float>()) d += glm::two_pi<float>();
        const float step = std::clamp(d, -turnRate * ctx.dt, turnRate * ctx.dt);
        m_dir = glm::vec3(std::sin(now + step), 0.0f, std::cos(now + step));
    }
    const glm::vec3 f = m_dir;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(f, up);
    const glm::mat4 bodyNow = m_world->transform(m_held);
    const glm::vec3& h = p.localHalf;
    int longest = 0, thinnest = 0;
    for (int k = 1; k < 3; ++k) {
        if (h[k] > h[longest]) longest = k;
        if (h[k] < h[thinnest]) thinnest = k;
    }
    if (longest == thinnest) thinnest = (longest + 1) % 3; // a cube: any two
    const int middle = 3 - longest - thinnest;
    glm::mat3 want(1.0f);
    const glm::vec3 nowLong = glm::vec3(bodyNow[longest]), nowThin = glm::vec3(bodyNow[thinnest]);
    want[longest] = glm::dot(nowLong, right) >= 0.0f ? right : -right; // the nearer way round: no half turn
    want[thinnest] = glm::dot(nowThin, up) >= 0.0f ? up : -up;
    want[middle] = glm::cross(want[(middle + 1) % 3], want[(middle + 2) % 3]);
    glm::quat err = glm::quat_cast(want) * glm::inverse(m_world->rotation(m_held));
    if (err.w < 0.0f) err = -err;
    const float angle = 2.0f * std::acos(std::clamp(err.w, -1.0f, 1.0f));
    const glm::vec3 axis(err.x, err.y, err.z);
    glm::vec3 spin(0.0f);
    if (glm::length(axis) > 1e-5f) spin = glm::normalize(axis) * std::min(angle / std::max(turnTime, ctx.dt), 12.0f);
    // Where its middle goes: its reach along the facing is its middle side's half once turned.
    const glm::vec3 midAt = player->position() + glm::vec3(0.0f, chestUp + lift, 0.0f) + f * (ahead + h[middle]);
    const glm::vec3 midNow = glm::vec3(bodyNow * glm::vec4(p.localMid, 1.0f));
    const glm::vec3 to = midAt - midNow; // the body moves with its middle
    if (glm::length(to) > letGoAt) { // caught on something
        m_held = RigidWorld::kNoBody;
        player->carryBox(std::nullopt);
        m_armsOn = false;
        return;
    }
    // The hands on it where it is now (not where it is pulled to): its own box.
    player->carryBox(bodyNow * glm::translate(glm::mat4(1.0f), p.localMid), h, p.mass);
    m_armsOn = true;
    if (const char* e = std::getenv("KKE_CARRY_LOG"); e && e[0] == '1') {
        m_logClock += ctx.dt;
        if (m_logClock >= 0.25f) {
            m_logClock = 0.0f;
            kke::log::get("Carry")->info("carry piece: mid ({:.2f}, {:.2f}, {:.2f}) wants ({:.2f}, {:.2f}, {:.2f}), turn left {:.0f} deg, long {} thin {}, half ({:.2f}, {:.2f}, {:.2f})",
                                         midNow.x, midNow.y, midNow.z, midAt.x, midAt.y, midAt.z, glm::degrees(angle), longest, thinnest, h.x, h.y, h.z);
        }
    }
    // Move with where it should be (walking, turning: before, it fell 0.45 m behind into the body), and close
    // the gap in about a tenth of a second, no faster than maxSpeed.
    const glm::vec3 follow = m_lastMidSet && ctx.dt > 1e-4f ? (midAt - m_lastMidAt) / ctx.dt : glm::vec3(0.0f);
    m_lastMidAt = midAt;
    m_lastMidSet = true;
    glm::vec3 v = follow + to / std::max(0.1f, ctx.dt * 6.0f);
    const float speed = glm::length(v);
    if (speed > maxSpeed) v *= maxSpeed / speed;
    m_world->setVelocity(m_held, v);
    m_world->setAngularVelocity(m_held, spin);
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
