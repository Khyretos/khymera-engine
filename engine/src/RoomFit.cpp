// RoomFit: pieces fitted into rooms by their boxes (khy/RoomFit.h). Written anew; the ideas are cited in the header.
#include "khy/RoomFit.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace khy::roomfit {

namespace {

bool overlaps(const Rect& a, const Rect& b, float clearance) {
    return a.min.x < b.max.x + clearance && b.min.x < a.max.x + clearance && a.min.y < b.max.y + clearance && b.min.y < a.max.y + clearance;
}

Rect around(glm::vec2 centre, glm::vec2 size) { return { centre - size * 0.5f, centre + size * 0.5f }; }

float distanceTo(const Rect& r, glm::vec2 p) {
    const glm::vec2 d = glm::max(glm::max(r.min - p, p - r.max), glm::vec2(0.0f));
    return glm::length(d);
}

std::string metres(glm::vec2 v) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.2f x %.2f m", static_cast<double>(v.x), static_cast<double>(v.y));
    return text;
}

} // namespace

Result fit(const std::vector<Room>& rooms, const std::vector<Item>& items, const Settings& settings) {
    Result result;
    std::vector<std::pair<std::string, Rect>> taken; // room id, footprint placed
    const float step = std::max(0.01f, settings.step);
    for (const Item& item : items) {
        // Its room.
        const Room* room = nullptr;
        if (!item.room.empty()) {
            for (const Room& r : rooms)
                if (r.id == item.room) room = &r;
            if (!room) {
                result.rejected.push_back({ item.id, "no room '" + item.room + "'" });
                continue;
            }
        } else {
            float best = std::numeric_limits<float>::max();
            for (const Room& r : rooms) {
                const float d = distanceTo(r.floor, item.want);
                if (d < best) { best = d; room = &r; }
            }
            if (!room) {
                result.rejected.push_back({ item.id, "no rooms" });
                continue;
            }
        }
        const glm::vec2 roomSize = room->floor.size();
        auto freeAt = [&](const Rect& foot) {
            for (const auto& [id, r] : taken)
                if (id == room->id && overlaps(foot, r, settings.clearance)) return false;
            for (const Rect& k : room->keepClear)
                if (overlaps(foot, k, settings.clearance)) return false;
            return true;
        };
        bool done = false, anyFits = false;
        auto place = [&](glm::vec2 at, int quarter, glm::vec2 size) {
            result.placed.push_back({ item.id, room->id, at, quarter });
            taken.emplace_back(room->id, around(at, size));
            done = true;
        };
        // The gap to the walls along an axis: `gap` where there is room for it, else what there is (at least `tight`).
        auto gapFor = [&](float roomSide, float side) { return std::clamp((roomSide - side) * 0.5f, settings.tight, std::max(settings.gap, settings.tight)); };
        if (!item.againstWall) {
            for (int quarter = 0; quarter < (item.turns ? 2 : 1) && !done; ++quarter) {
                const glm::vec2 size = quarter == 1 ? glm::vec2(item.size.y, item.size.x) : item.size;
                if (roomSize.x < size.x + 2.0f * settings.tight || roomSize.y < size.y + 2.0f * settings.tight) continue;
                anyFits = true;
                const glm::vec2 gap(gapFor(roomSize.x, size.x), gapFor(roomSize.y, size.y));
                const glm::vec2 lo = room->floor.min + gap + size * 0.5f, hi = room->floor.max - gap - size * 0.5f;
                const glm::vec2 at = glm::clamp(item.want, lo, hi);
                if (freeAt(around(at, size))) {
                    place(at, quarter, size);
                    break;
                }
                // The nearest free spot on the grid.
                float best = std::numeric_limits<float>::max();
                glm::vec2 bestAt(0.0f);
                const int nx = static_cast<int>(std::floor((hi.x - lo.x) / step)) + 1, nz = static_cast<int>(std::floor((hi.y - lo.y) / step)) + 1;
                for (int i = 0; i <= nx; ++i)
                    for (int k = 0; k <= nz; ++k) {
                        const glm::vec2 c(std::min(lo.x + static_cast<float>(i) * step, hi.x), std::min(lo.y + static_cast<float>(k) * step, hi.y));
                        const float dist = glm::length(c - item.want);
                        if (dist < best && freeAt(around(c, size))) { best = dist; bestAt = c; }
                    }
                if (best < std::numeric_limits<float>::max()) place(bestAt, quarter, size);
            }
        } else {
            // Its back to a wall, the nearest to where it should go first (Merrell et al.'s wall-facing pieces): the
            // wall at -z with no turn (a model faces +z, its back to -z), at -x turned a quarter, +z a half, +x three.
            struct Wall { int quarter; float dist; };
            Wall walls[4] = { { 1, item.want.x - room->floor.min.x }, { 3, room->floor.max.x - item.want.x },
                              { 0, item.want.y - room->floor.min.y }, { 2, room->floor.max.y - item.want.y } };
            std::stable_sort(walls, walls + 4, [](const Wall& p, const Wall& q) { return p.dist < q.dist; });
            for (const Wall& wall : walls) {
                if (done) break;
                if (!item.turns && wall.quarter != 0) continue;
                const glm::vec2 size = wall.quarter % 2 ? glm::vec2(item.size.y, item.size.x) : item.size;
                if (roomSize.x < size.x + 2.0f * settings.tight || roomSize.y < size.y + 2.0f * settings.tight) continue;
                anyFits = true;
                const bool alongX = wall.quarter % 2 == 0; // the -z and +z walls run along x
                const int axis = alongX ? 0 : 1;           // the coordinate that slides along the wall
                const float alongGap = settings.tight; // side by side along a wall and into its corners, as kitchens are
                const float lo = room->floor.min[axis] + alongGap + size[axis] * 0.5f, hi = room->floor.max[axis] - alongGap - size[axis] * 0.5f;
                glm::vec2 at(0.0f);
                at[1 - axis] = (wall.quarter == 0 || wall.quarter == 1) ? room->floor.min[1 - axis] + settings.tight + size[1 - axis] * 0.5f
                                                                         : room->floor.max[1 - axis] - settings.tight - size[1 - axis] * 0.5f;
                float best = std::numeric_limits<float>::max(), bestAlong = 0.0f;
                const float want = std::clamp(item.want[axis], lo, hi);
                const int n = static_cast<int>(std::floor((hi - lo) / step)) + 1;
                for (int i = -1; i <= n; ++i) {
                    const float c = i < 0 ? want : std::min(lo + static_cast<float>(i) * step, hi);
                    at[axis] = c;
                    const float dist = std::fabs(c - item.want[axis]);
                    if (dist < best && freeAt(around(at, size))) { best = dist; bestAlong = c; }
                }
                if (best < std::numeric_limits<float>::max()) {
                    at[axis] = bestAlong;
                    place(at, wall.quarter, size);
                }
            }
        }
        if (!done)
            result.rejected.push_back({ item.id, anyFits ? "no free spot in room " + room->id
                                                         : metres(item.size) + " is bigger than room " + room->id + " (" + metres(roomSize) + ")" +
                                                               (item.turns ? ", turned too" : "") });
    }
    return result;
}

namespace {

glm::vec2 flat(lua_State* L, int t, const char* key, const char* what) {
    const glm::vec3 v = ScriptVM::fieldVec3(L, t, key, glm::vec3(NAN));
    if (!std::isfinite(v.x) || !std::isfinite(v.z)) luaError(L, "%s: %s should be a Vec", what, key);
    return { v.x, v.z };
}

std::string text(lua_State* L, int t, const char* key) { return ScriptVM::fieldString(L, t, key, ""); }

} // namespace

void bindLua(ScriptVM& vm) {
    // rooms.fit{rooms, items, gap, tight, clearance, step} -> {placed, rejected} (khy/RoomFit.h)
    vm.registerFunction("rooms", "fit", [](lua_State* L) {
        const char* what = "rooms.fit";
        luaL_checktype(L, 1, LUA_TTABLE);
        Settings s;
        s.gap = ScriptVM::fieldNumber(L, 1, "gap", s.gap);
        s.tight = ScriptVM::fieldNumber(L, 1, "tight", s.tight);
        s.clearance = ScriptVM::fieldNumber(L, 1, "clearance", s.clearance);
        s.step = ScriptVM::fieldNumber(L, 1, "step", s.step);
        if (!std::isfinite(s.gap + s.tight + s.clearance + s.step) || s.gap < 0.0f || s.tight < 0.0f || s.clearance < 0.0f || s.step < 0.01f)
            luaError(L, "%s: gap, tight and clearance are 0 or more, step at least 0.01", what);
        std::vector<Room> rooms;
        lua_getfield(L, 1, "rooms");
        if (!lua_istable(L, -1)) luaError(L, "%s: rooms should be a list of {id, min, max}", what);
        for (lua_Integer i = 1, n = luaL_len(L, -1); i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            const int t = lua_gettop(L);
            Room r;
            r.id = text(L, t, "id");
            if (r.id.empty()) r.id = std::to_string(i);
            const glm::vec2 a = flat(L, t, "min", what), b = flat(L, t, "max", what);
            r.floor = { glm::min(a, b), glm::max(a, b) };
            lua_getfield(L, t, "keepClear");
            if (lua_istable(L, -1))
                for (lua_Integer k = 1, m = luaL_len(L, -1); k <= m; ++k) {
                    lua_rawgeti(L, -1, k);
                    const glm::vec2 p = flat(L, lua_gettop(L), "min", what), q = flat(L, lua_gettop(L), "max", what);
                    r.keepClear.push_back({ glm::min(p, q), glm::max(p, q) });
                    lua_pop(L, 1);
                }
            lua_pop(L, 2);
            rooms.push_back(std::move(r));
        }
        lua_pop(L, 1);
        std::vector<Item> items;
        std::vector<float> heights;
        lua_getfield(L, 1, "items");
        if (!lua_istable(L, -1)) luaError(L, "%s: items should be a list of {id, size, at}", what);
        for (lua_Integer i = 1, n = luaL_len(L, -1); i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            const int t = lua_gettop(L);
            Item it;
            it.id = text(L, t, "id");
            if (it.id.empty()) luaError(L, "%s: items[%d] has no id (its UUID)", what, static_cast<int>(i));
            it.size = flat(L, t, "size", what);
            if (!(it.size.x > 0.0f && it.size.y > 0.0f)) luaError(L, "%s: items[%d].size should be above 0 across (x and z)", what, static_cast<int>(i));
            const glm::vec3 at = ScriptVM::fieldVec3(L, t, "at", glm::vec3(0.0f));
            if (!std::isfinite(at.x + at.y + at.z)) luaError(L, "%s: items[%d].at should be a Vec", what, static_cast<int>(i));
            it.want = { at.x, at.z };
            heights.push_back(at.y);
            it.room = text(L, t, "room");
            it.turns = ScriptVM::fieldBool(L, t, "turns", true);
            it.againstWall = ScriptVM::fieldBool(L, t, "againstWall", false);
            lua_pop(L, 1);
            items.push_back(std::move(it));
        }
        lua_pop(L, 1);
        const Result r = fit(rooms, items, s);
        lua_newtable(L);
        lua_createtable(L, static_cast<int>(r.placed.size()), 0);
        for (size_t i = 0; i < r.placed.size(); ++i) {
            const Placed& p = r.placed[i];
            float y = 0.0f;
            for (size_t k = 0; k < items.size(); ++k)
                if (items[k].id == p.id) y = heights[k];
            lua_newtable(L);
            lua_pushlstring(L, p.id.data(), p.id.size());
            lua_setfield(L, -2, "id");
            lua_pushlstring(L, p.room.data(), p.room.size());
            lua_setfield(L, -2, "room");
            ScriptVM::pushVec3(L, glm::vec3(p.centre.x, y, p.centre.y));
            lua_setfield(L, -2, "pos");
            lua_pushinteger(L, p.quarter);
            lua_setfield(L, -2, "quarter");
            lua_pushnumber(L, 90.0 * p.quarter);
            lua_setfield(L, -2, "yaw");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "placed");
        lua_createtable(L, static_cast<int>(r.rejected.size()), 0);
        for (size_t i = 0; i < r.rejected.size(); ++i) {
            lua_newtable(L);
            lua_pushlstring(L, r.rejected[i].id.data(), r.rejected[i].id.size());
            lua_setfield(L, -2, "id");
            lua_pushlstring(L, r.rejected[i].why.data(), r.rejected[i].why.size());
            lua_setfield(L, -2, "why");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "rejected");
        return 1;
    });
}

} // namespace khy::roomfit
