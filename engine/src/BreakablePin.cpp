// Credit: see khy/BreakablePin.h.

// A point pinned to one piece of a breakable (khy/BreakablePin.h).
#include "khy/BreakablePin.h"

#include "khy/BulletDamage.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <unordered_map>
#include <vector>

namespace khy {

namespace {

constexpr float kLooseMetres = 0.02f;

void anchorTo(const RigidBreakables& rb, BreakablePin& pin, uint32_t chunk, const glm::vec3& point, const glm::vec3& normal) {
    const glm::mat4 toWorld = rb.chunkTransform(pin.object, chunk);
    const glm::mat4 toLocal = glm::inverse(toWorld);
    pin.chunk = chunk;
    pin.local = glm::vec3(toLocal * glm::vec4(point, 1.0f));
    const glm::vec3 n = glm::mat3(toLocal) * normal;
    pin.localNormal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
    pin.last = point;
    pin.lastNormal = normal;
    pin.version = rb.version(pin.object);
}

// The piece of `object` still there whose middle is nearest `point` (UINT32_MAX: none).
uint32_t nearestPresent(const RigidBreakables& rb, RigidBreakables::ObjectId object, const glm::vec3& point) {
    const RigidFracture* f = rb.fracture(object);
    if (!f) return UINT32_MAX;
    uint32_t best = UINT32_MAX;
    float bd = std::numeric_limits<float>::max();
    for (uint32_t c = 0; c < uint32_t(f->chunks.size()); ++c) {
        if (!rb.chunkPresent(object, c)) continue;
        const glm::vec3 at = glm::vec3(rb.chunkTransform(object, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::dot(at - point, at - point);
        if (d < bd) {
            bd = d;
            best = c;
        }
    }
    return best;
}

// The piece still there that holds the pin's point in the object's own space (a piece cut from its old one shares
// that space: a charge or a crack that cuts the piece before throwing it, RigidBreakables::chargeCut), wherever the
// pieces have flown since; UINT32_MAX when none is within `reach` m of it there.
uint32_t presentAtLocal(const RigidBreakables& rb, RigidBreakables::ObjectId object, const glm::vec3& local, float reach) {
    const RigidFracture* f = rb.fracture(object);
    if (!f) return UINT32_MAX;
    uint32_t best = UINT32_MAX;
    float bd = reach * reach;
    for (uint32_t c = 0; c < uint32_t(f->chunks.size()); ++c) {
        if (!rb.chunkPresent(object, c)) continue;
        const glm::vec3 d = f->chunks[c].centre - local;
        if (glm::dot(d, d) < bd) {
            bd = glm::dot(d, d);
            best = c;
        }
    }
    return best;
}

} // namespace

bool pinBreakable(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& normal, BreakablePin& out) {
    uint32_t object = 0, chunk = 0;
    if (!breakablePieceAt(rb, body, point, object, chunk)) return false;
    out = BreakablePin{};
    out.object = object;
    out.start = point;
    anchorTo(rb, out, chunk, point, glm::dot(normal, normal) > 1e-12f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f));
    return true;
}

bool pinBreakableNear(const RigidBreakables& rb, const glm::vec3& point, const glm::vec3& normal, float reach, BreakablePin& out) {
    std::vector<RigidWorld::BodyBox> near;
    const glm::vec3 r(std::max(reach, 0.01f));
    rb.world().bodiesInBox(point - r, point + r, near, true);
    bool found = false;
    float bd = std::numeric_limits<float>::max();
    for (const RigidWorld::BodyBox& b : near) {
        BreakablePin p;
        if (!pinBreakable(rb, b.id, point, normal, p)) continue;
        const RigidFracture* f = rb.fracture(p.object);
        const glm::vec3 at = glm::vec3(rb.chunkTransform(p.object, p.chunk) * glm::vec4(f->chunks[p.chunk].centre, 1.0f));
        const float d = glm::dot(at - point, at - point);
        if (d < bd) {
            bd = d;
            out = p;
            found = true;
        }
    }
    return found;
}

PinPose followPin(const RigidBreakables& rb, BreakablePin& pin) {
    PinPose pose;
    pose.point = pin.last;
    pose.normal = pin.lastNormal;
    if (!pin.object || !rb.has(pin.object)) {
        pose.gone = true;
        pose.loose = true;
        return pose;
    }
    if (rb.version(pin.object) != pin.version && !rb.chunkPresent(pin.object, pin.chunk)) {
        // Cut: the piece cut from it that holds the point carries it on, even if it has flown since the cut (MVP48:
        // a C4 rides its piece). Taken away: the nearest piece still there carries it on from where it was.
        const uint32_t child = presentAtLocal(rb, pin.object, pin.local, 0.3f);
        if (child != UINT32_MAX) {
            pin.chunk = child; // the same object space: local and localNormal hold
        } else if (const uint32_t again = nearestPresent(rb, pin.object, pin.last); again != UINT32_MAX) {
            anchorTo(rb, pin, again, pin.last, pin.lastNormal);
        } else {
            pose.gone = true;
            pose.loose = true;
            return pose;
        }
    }
    pin.version = rb.version(pin.object);
    const glm::mat4 toWorld = rb.chunkTransform(pin.object, pin.chunk);
    pose.point = glm::vec3(toWorld * glm::vec4(pin.local, 1.0f));
    const glm::vec3 n = glm::mat3(toWorld) * pin.localNormal;
    pose.normal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : pin.lastNormal;
    pose.loose = glm::length(pose.point - pin.start) > kLooseMetres;
    pin.last = pose.point;
    pin.lastNormal = pose.normal;
    return pose;
}

void bindBreakablePins(ScriptVM& vm, const RigidBreakables& rb) {
    struct Pins {
        std::unordered_map<lua_Integer, BreakablePin> live;
        lua_Integer next = 1;
    };
    auto pins = std::make_shared<Pins>();
    vm.registerFunction("breakable", "pin", [&rb, pins](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const glm::vec3 normal = lua_isnoneornil(L, 2) ? glm::vec3(0.0f, 1.0f, 0.0f) : ScriptVM::toVec3(L, 2);
        const float reach = std::clamp(float(luaL_optnumber(L, 3, 0.3)), 0.0f, 10.0f);
        BreakablePin pin;
        if (!pinBreakableNear(rb, at, normal, reach, pin)) {
            lua_pushnil(L);
            return 1;
        }
        const lua_Integer id = pins->next++;
        pins->live.emplace(id, pin);
        lua_pushinteger(L, id);
        return 1;
    });
    vm.registerFunction("breakable", "pinned", [&rb, pins](lua_State* L) {
        const auto it = pins->live.find(luaL_checkinteger(L, 1));
        if (it == pins->live.end()) {
            lua_pushnil(L);
            return 1;
        }
        const PinPose p = followPin(rb, it->second);
        ScriptVM::pushVec3(L, p.point);
        ScriptVM::pushVec3(L, p.normal);
        lua_pushboolean(L, p.loose);
        lua_pushboolean(L, p.gone);
        return 4;
    });
    vm.registerFunction("breakable", "unpin", [pins](lua_State* L) {
        pins->live.erase(luaL_checkinteger(L, 1));
        return 0;
    });
}

} // namespace khy
