// bullet.fire / bullet.made (khy/ScriptBullets.h).
#include "khy/ScriptBullets.h"

#include "khy/BulletDamage.h"
#include "khy/ImpactSynth.h"
#include "khy/MaterialLibrary.h"
#include "khy/Projectiles.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

namespace {

// A body's sound material (BodyDesc::material, khy::AudioMaterialTable ids) as a shared material, when a script
// didn't say: metal is steel plate, dirt the ground (stops a bullet, no bounce).
std::string fromSound(uint32_t id) {
    switch (id) {
    case AudioMaterialTable::Stone: return "stone";
    case AudioMaterialTable::Wood: return "wood";
    case AudioMaterialTable::Metal: return "steel";
    case AudioMaterialTable::Glass: return "glass";
    case AudioMaterialTable::Plastic: return "plastic";
    case AudioMaterialTable::Concrete: return "concrete";
    default: return "concrete";
    }
}

} // namespace

void bindBullets(ScriptVM& vm, ScriptBreakables& sb) {
    auto made = std::make_shared<std::unordered_map<uint32_t, std::string>>();
    // bullet.made(body, id): what a body is made of, a materials id ("steel", "cardboard"); nil forgets it.
    // bullet.made(body) -> its id, or nil when it has none of its own.
    vm.registerFunction("bullet", "made", [made](lua_State* L) {
        const uint32_t body = uint32_t(luaL_checkinteger(L, 1));
        if (lua_gettop(L) < 2) {
            const auto it = made->find(body);
            if (it == made->end()) return 0;
            lua_pushstring(L, it->second.c_str());
            return 1;
        }
        if (lua_isnil(L, 2)) {
            made->erase(body);
            return 0;
        }
        const std::string id = luaL_checkstring(L, 2);
        if (!MaterialLibrary::shared().has(id)) return luaL_error(L, "bullet.made: unknown material '%s' (materials.names() lists them)", id.c_str());
        (*made)[body] = id;
        return 0;
    });
    // bullet.fire(from, velocity [, {kind = "round"|"arrow", mass = 0.008, diameter = 0.009, drag = 0.002, life = 2,
    // ignore = body, push = 1}]) -> the hits in order, each {pos, normal, body, material, speed (m/s arriving), out (m/s
    // leaving, 0 = it stayed in), exit (the far side), through, ricochet, stopped, energy (J), depth (m it went in when
    // it stuck), dir (its way arriving)}. The whole flight at once (a hitscan that knows walls); what it hits is pushed
    // by its momentum. kind "arrow" (task 187): Projectiles::arrow(), it drops and slows on the way, glances off a hard
    // surface it can't cut (a slow arrow off a steel helmet) and sticks in a soft one.
    vm.registerFunction("bullet", "fire", [made, &sb](lua_State* L) {
        const glm::vec3 from = ScriptVM::toVec3(L, 1);
        const glm::vec3 velocity = ScriptVM::toVec3(L, 2);
        Projectiles::Type t = Projectiles::pistol();
        uint32_t ignore = RigidWorld::kNoBody;
        float push = 1.0f;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "kind");
            const std::string kind = lua_isstring(L, -1) ? lua_tostring(L, -1) : "round";
            lua_pop(L, 1);
            if (kind == "arrow") t = Projectiles::arrow();
            else if (kind != "round") return luaL_error(L, "bullet.fire: kind '%s' is not \"round\" or \"arrow\"", kind.c_str());
            t.mass = std::clamp(ScriptVM::fieldNumber(L, 3, "mass", t.mass), 1e-5f, 100.0f);
            t.diameter = std::clamp(ScriptVM::fieldNumber(L, 3, "diameter", t.diameter), 1e-4f, 1.0f);
            t.drag = std::max(ScriptVM::fieldNumber(L, 3, "drag", t.drag), 0.0f);
            t.life = std::clamp(ScriptVM::fieldNumber(L, 3, "life", t.arrow ? t.life : 2.0f), 0.01f, 10.0f);
            t.minSpeed = std::max(ScriptVM::fieldNumber(L, 3, "min_speed", t.minSpeed), 0.1f);
            t.maxHits = int(std::clamp(ScriptVM::fieldNumber(L, 3, "max_hits", float(t.maxHits)), 1.0f, 32.0f));
            lua_getfield(L, 3, "ignore");
            if (lua_isinteger(L, -1)) ignore = uint32_t(lua_tointeger(L, -1));
            lua_pop(L, 1);
            push = std::max(ScriptVM::fieldNumber(L, 3, "push", 1.0f), 0.0f);
        } else {
            t.life = 2.0f;
        }
        RigidWorld& world = sb.rigid().world();
        PieceWear wear(sb);
        std::vector<std::string> names;
        Projectiles shots(world);
        shots.pushScale = push;
        shots.hitsDebris = true;
        auto materialAt = [&](const RigidWorld::RayHit& h) {
            uint32_t object = 0, chunk = 0;
            std::string id;
            if (breakablePieceAt(sb.rigid(), h.body, h.point, object, chunk)) id = wear.materialOf(object, chunk);
            if (id == "iron") id = "steel";
            if (id.empty()) {
                const auto it = made->find(h.body);
                if (it != made->end()) id = it->second;
                else if (id = sb.plateMaterial(h.body); id.empty()) id = fromSound(h.material);
            }
            return id;
        };
        std::string last;
        shots.materialAt = [&](const RigidWorld::RayHit& h) {
            last = materialAt(h);
            // A breakable's own tuned material (breakable.box{tune = ...}, the Inspector's per-asset numbers) when it has one.
            uint32_t object = 0, chunk = 0;
            const MaterialInfo* own = breakablePieceAt(sb.rigid(), h.body, h.point, object, chunk) ? sb.materialOfObject(object) : nullptr;
            ProjectileMaterial m = own && own->id == last ? Projectiles::fromMaterial(*own) : Projectiles::fromMaterial(last);
            if (last == "concrete" && !made->count(h.body) && (h.material == AudioMaterialTable::Dirt || h.material == AudioMaterialTable::Grass || h.material == AudioMaterialTable::Sand)) m.ricochetBelow = 0.0f;
            return m;
        };
        std::vector<Projectiles::Hit> hits;
        shots.onHit = [&](const Projectiles::Hit& h) {
            hits.push_back(h);
            names.push_back(last);
            // A plate (breakable.plate) dents where the round lands.
            if (!h.exit && !h.ricochet) sb.hitPlate(h.body, h.point, h.velocity, t.mass, 0.5f * t.diameter);
        };
        shots.fire(from, velocity, t, ignore);
        for (int i = 0; i < 1200 && !shots.shots().empty(); ++i) shots.step(1.0f / 120.0f);
        lua_createtable(L, int(hits.size()), 0);
        for (size_t i = 0; i < hits.size(); ++i) {
            const Projectiles::Hit& h = hits[i];
            lua_createtable(L, 0, 13);
            ScriptVM::pushVec3(L, h.point);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, h.normal);
            lua_setfield(L, -2, "normal");
            lua_pushinteger(L, lua_Integer(h.body));
            lua_setfield(L, -2, "body");
            lua_pushstring(L, names[i].c_str());
            lua_setfield(L, -2, "material");
            // Arriving speed, and leaving: the exit hit's velocity is the one it leaves with.
            const bool exitNext = i + 1 < hits.size() && hits[i + 1].exit && hits[i + 1].shot == h.shot;
            lua_pushnumber(L, h.exit && i > 0 ? double(glm::length(hits[i - 1].velocity)) : double(glm::length(h.velocity)));
            lua_setfield(L, -2, "speed");
            lua_pushnumber(L, h.exit ? double(glm::length(h.velocity)) : exitNext ? double(glm::length(hits[i + 1].velocity)) : double(0.0f));
            lua_setfield(L, -2, "out");
            lua_pushboolean(L, h.exit);
            lua_setfield(L, -2, "exit");
            lua_pushboolean(L, h.through);
            lua_setfield(L, -2, "through");
            lua_pushboolean(L, h.ricochet);
            lua_setfield(L, -2, "ricochet");
            lua_pushboolean(L, h.stopped);
            lua_setfield(L, -2, "stopped");
            lua_pushnumber(L, double(h.energy));
            lua_setfield(L, -2, "energy");
            lua_pushnumber(L, double(h.depth));
            lua_setfield(L, -2, "depth");
            const float arriving = glm::length(h.velocity);
            ScriptVM::pushVec3(L, arriving > 1e-6f ? h.velocity / arriving : glm::vec3(0.0f));
            lua_setfield(L, -2, "dir");
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
}

} // namespace khy
