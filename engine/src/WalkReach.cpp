// Credit: see khy/WalkReach.h.
// WalkReach: can a person walk from the way in to every room and every piece they use (khy/WalkReach.h). Written
// anew; the ideas are cited in the header.
#include "khy/WalkReach.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/Index.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace khy::walkreach {

namespace {

constexpr float kDiagonal = 1.41421356f;

// The grid of a plan: squares, which are solid and which too close, by solid.
struct Grid {
    int cols = 0, rows = 0;
    float cell = 0.1f;
    glm::vec2 origin{ 0.0f };
    glm::vec2 centre(int c, int r) const { return origin + glm::vec2((static_cast<float>(c) + 0.5f) * cell, (static_cast<float>(r) + 0.5f) * cell); }
    int index(int c, int r) const { return r * cols + c; }
    bool inside(int c, int r) const { return c >= 0 && r >= 0 && c < cols && r < rows; }
    void at(glm::vec2 p, int& c, int& r) const {
        c = static_cast<int>(std::floor((p.x - origin.x) / cell));
        r = static_cast<int>(std::floor((p.y - origin.y) / cell));
    }
};

float distanceTo(const Rect& r, glm::vec2 p) {
    const glm::vec2 d = glm::max(glm::max(r.min - p, p - r.max), glm::vec2(0.0f));
    return glm::length(d);
}

// Marks every square: Solid where a solid covers its centre, TooClose where the walker's body would touch one, else Free.
// `skip` leaves one solid out (to see whether it alone blocks a target).
std::vector<Cell> mark(const Grid& g, const Plan& plan, int skip) {
    std::vector<Cell> cells(static_cast<size_t>(g.cols) * static_cast<size_t>(g.rows), Cell::Free);
    const float radius = std::max(0.0f, plan.radius);
    for (int s = 0; s < static_cast<int>(plan.solids.size()); ++s) {
        if (s == skip) continue;
        const Rect& box = plan.solids[static_cast<size_t>(s)].box;
        int c0, r0, c1, r1;
        g.at(box.min - glm::vec2(radius + g.cell), c0, r0);
        g.at(box.max + glm::vec2(radius + g.cell), c1, r1);
        c0 = std::max(c0, 0);
        r0 = std::max(r0, 0);
        c1 = std::min(c1, g.cols - 1);
        r1 = std::min(r1, g.rows - 1);
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c) {
                Cell& cell = cells[static_cast<size_t>(g.index(c, r))];
                if (cell == Cell::Solid) continue;
                const float d = distanceTo(box, g.centre(c, r));
                if (d <= 0.0f) cell = Cell::Solid;
                else if (d < radius) cell = Cell::TooClose;
            }
    }
    // The plan's own edge is a wall: the body can't hang over it.
    for (int r = 0; r < g.rows; ++r)
        for (int c = 0; c < g.cols; ++c) {
            const glm::vec2 p = g.centre(c, r);
            const float edge = std::min({ p.x - plan.bounds.min.x, plan.bounds.max.x - p.x, p.y - plan.bounds.min.y, plan.bounds.max.y - p.y });
            Cell& cell = cells[static_cast<size_t>(g.index(c, r))];
            if (cell == Cell::Free && edge < radius) {
                // An entrance just outside the door may sit on the edge: the edge is open there.
                bool nearEntrance = false;
                for (const glm::vec2& e : plan.entrances) nearEntrance = nearEntrance || glm::length(e - p) < radius + g.cell;
                if (!nearEntrance) cell = Cell::TooClose;
            }
        }
    return cells;
}

// Flood fill from the entrances: walk distance (m) a square, infinity where not reached; `from` the square before.
void flood(const Grid& g, const Plan& plan, std::vector<Cell>& cells, std::vector<float>& dist, std::vector<int>* from) {
    dist.assign(cells.size(), std::numeric_limits<float>::infinity());
    if (from) from->assign(cells.size(), -1);
    // Dijkstra on a small grid with two step costs: a deque in cost order is enough (1 and sqrt 2 are close).
    std::vector<int> open;
    auto push = [&](int i, float d, int before) {
        if (d >= dist[static_cast<size_t>(i)]) return;
        dist[static_cast<size_t>(i)] = d;
        if (from) (*from)[static_cast<size_t>(i)] = before;
        open.push_back(i);
        std::push_heap(open.begin(), open.end(), [&](int a, int b) { return dist[static_cast<size_t>(a)] > dist[static_cast<size_t>(b)]; });
    };
    for (const glm::vec2& e : plan.entrances) {
        int c, r;
        g.at(e, c, r);
        // The nearest free square to the entrance, within half a metre (a door's step, a wall's thickness).
        int best = -1;
        float bestD = 0.5f + g.cell;
        const int reach = static_cast<int>(std::ceil(bestD / g.cell));
        for (int dr = -reach; dr <= reach; ++dr)
            for (int dc = -reach; dc <= reach; ++dc) {
                if (!g.inside(c + dc, r + dr)) continue;
                const int i = g.index(c + dc, r + dr);
                if (cells[static_cast<size_t>(i)] != Cell::Free) continue;
                const float d = glm::length(g.centre(c + dc, r + dr) - e);
                if (d < bestD) { bestD = d; best = i; }
            }
        if (best >= 0) push(best, 0.0f, -1);
    }
    const auto cmp = [&](int a, int b) { return dist[static_cast<size_t>(a)] > dist[static_cast<size_t>(b)]; };
    while (!open.empty()) {
        std::pop_heap(open.begin(), open.end(), cmp);
        const int i = open.back();
        open.pop_back();
        const int c = i % g.cols, r = i / g.cols;
        const float here = dist[static_cast<size_t>(i)];
        for (int dr = -1; dr <= 1; ++dr)
            for (int dc = -1; dc <= 1; ++dc) {
                if ((dr == 0 && dc == 0) || !g.inside(c + dc, r + dr)) continue;
                const int j = g.index(c + dc, r + dr);
                if (cells[static_cast<size_t>(j)] == Cell::Solid || cells[static_cast<size_t>(j)] == Cell::TooClose) continue;
                if (dr != 0 && dc != 0) { // a diagonal only past two free sides: never between two corners
                    const Cell a = cells[static_cast<size_t>(g.index(c + dc, r))], b = cells[static_cast<size_t>(g.index(c, r + dr))];
                    if (a == Cell::Solid || a == Cell::TooClose || b == Cell::Solid || b == Cell::TooClose) continue;
                }
                push(j, here + g.cell * ((dr != 0 && dc != 0) ? kDiagonal : 1.0f), i);
            }
    }
    for (size_t i = 0; i < cells.size(); ++i)
        if (std::isfinite(dist[i])) cells[i] = Cell::Reached;
}

// True when nothing solid (but the piece itself) is on the straight line from p to the nearest point of the piece.
bool sees(const Grid& g, const std::vector<Cell>& cells, glm::vec2 p, const Rect& piece) {
    const glm::vec2 q = glm::clamp(p, piece.min, piece.max);
    const float len = glm::length(q - p);
    const int steps = std::max(1, static_cast<int>(std::ceil(len / (0.5f * g.cell))));
    // The piece's own squares (a square its edge passes through is solid too) end the line: grown by one square.
    const Rect near{ piece.min - glm::vec2(g.cell), piece.max + glm::vec2(g.cell) };
    for (int k = 1; k < steps; ++k) {
        const glm::vec2 s = p + (q - p) * (static_cast<float>(k) / static_cast<float>(steps));
        if (near.holds(s)) return true;
        int c, r;
        g.at(s, c, r);
        if (g.inside(c, r) && cells[static_cast<size_t>(g.index(c, r))] == Cell::Solid) return false;
    }
    return true;
}

// The nearest reached square in a target's area (from where its piece can be seen): its index, or -1.
int standIn(const Grid& g, const std::vector<float>& dist, const std::vector<Cell>& cells, const Target& t) {
    const Rect& area = t.area;
    const bool piece = t.piece.size().x > 0.0f && t.piece.size().y > 0.0f;
    int c0, r0, c1, r1;
    g.at(area.min, c0, r0);
    g.at(area.max, c1, r1);
    int best = -1;
    float bestD = std::numeric_limits<float>::infinity();
    for (int r = std::max(r0, 0); r <= std::min(r1, g.rows - 1); ++r)
        for (int c = std::max(c0, 0); c <= std::min(c1, g.cols - 1); ++c) {
            if (!area.holds(g.centre(c, r))) continue;
            const float d = dist[static_cast<size_t>(g.index(c, r))];
            if (d < bestD && (!piece || sees(g, cells, g.centre(c, r), t.piece))) { bestD = d; best = g.index(c, r); }
        }
    return best;
}

Grid gridOf(const Plan& plan) {
    Grid g;
    g.cell = std::max(0.02f, plan.cell);
    g.origin = plan.bounds.min;
    const glm::vec2 size = glm::max(plan.bounds.size(), glm::vec2(g.cell));
    g.cols = std::min(4000, static_cast<int>(std::ceil(size.x / g.cell)));
    g.rows = std::min(4000, static_cast<int>(std::ceil(size.y / g.cell)));
    return g;
}

} // namespace

Target roomTarget(const std::string& id, const Rect& floor) { return { id, "room", floor, {}, {} }; }

Target useSpot(const std::string& id, const std::string& kind, const Rect& box, Side side, glm::vec2 front, float depth) {
    depth = std::max(0.05f, depth);
    const glm::vec2 size = box.size();
    Rect a;
    switch (side) {
    case Side::Front: {
        // The side it faces: the axis the facing leans to most.
        if (std::abs(front.x) >= std::abs(front.y)) {
            a.min = { front.x > 0.0f ? box.max.x : box.min.x - depth, box.min.y };
            a.max = { front.x > 0.0f ? box.max.x + depth : box.min.x, box.max.y };
        } else {
            a.min = { box.min.x, front.y > 0.0f ? box.max.y : box.min.y - depth };
            a.max = { box.max.x, front.y > 0.0f ? box.max.y + depth : box.min.y };
        }
        return { id, kind, a, box, {} };
    }
    case Side::Long:
    case Side::Any: {
        // Long: a strip along both long sides (the walker needs one of them; a strip is one rectangle, so the target is
        // the box grown across its short axis, and the box itself never holds a reached square). Any: grown all round.
        const bool alongX = size.x >= size.y;
        a = box;
        if (side == Side::Any || alongX) { a.min.y -= depth; a.max.y += depth; }
        if (side == Side::Any || !alongX) { a.min.x -= depth; a.max.x += depth; }
        return { id, kind, a, box, {} };
    }
    }
    return { id, kind, box, box, {} };
}

Result check(const Plan& plan, const std::vector<Target>& targets) {
    Result result;
    const Grid g = gridOf(plan);
    result.cols = g.cols;
    result.rows = g.rows;
    result.cells = mark(g, plan, -1);
    std::vector<float> dist;
    std::vector<int> from;
    flood(g, plan, result.cells, dist, &from);
    size_t free = 0, reached = 0;
    for (const Cell c : result.cells) {
        free += c == Cell::Free || c == Cell::Reached;
        reached += c == Cell::Reached;
    }
    result.reachedShare = free ? static_cast<float>(reached) / static_cast<float>(free) : 0.0f;
    for (const Target& t : targets) {
        TargetResult tr;
        tr.id = t.id;
        tr.kind = t.kind;
        const int at = standIn(g, dist, result.cells, t);
        if (at >= 0) {
            tr.reached = true;
            tr.walk = dist[static_cast<size_t>(at)];
            tr.standAt = g.centre(at % g.cols, at / g.cols);
            for (int i = at; i >= 0; i = from[static_cast<size_t>(i)]) tr.path.push_back(g.centre(i % g.cols, i / g.cols));
            std::reverse(tr.path.begin(), tr.path.end());
        }
        result.targets.push_back(std::move(tr));
    }
    // A group is reached when any of its targets is; the rest are each their own.
    std::set<std::string> groupsHit, groupsMissed;
    for (size_t i = 0; i < targets.size(); ++i)
        if (result.targets[i].reached && !targets[i].group.empty()) groupsHit.insert(targets[i].group);
    for (size_t i = 0; i < targets.size(); ++i) {
        const Target& t = targets[i];
        TargetResult& tr = result.targets[i];
        tr.covered = tr.reached || (!t.group.empty() && groupsHit.count(t.group));
        if (tr.covered) continue;
        if (t.group.empty() || groupsMissed.insert(t.group).second) ++result.unreached;
        {
            tr.blockedBy = "walled off";
            // Which solid alone blocks it: the pieces that can be moved first, the nearest to the target first (a night
            // table before the bed's wall), then the building's own; never the target's own piece.
            std::vector<std::pair<float, int>> near;
            const glm::vec2 mid = 0.5f * (t.area.min + t.area.max);
            auto own = [&](const Rect& b) { return glm::all(glm::lessThan(glm::abs(b.min - t.piece.min), glm::vec2(1e-4f))) && glm::all(glm::lessThan(glm::abs(b.max - t.piece.max), glm::vec2(1e-4f))); };
            size_t movable = 0;
            for (const bool fixed : { false, true })
                for (int s = 0; s < static_cast<int>(plan.solids.size()); ++s) {
                    const Solid& so = plan.solids[static_cast<size_t>(s)];
                    if (so.fixed != fixed || own(so.box)) continue;
                    near.emplace_back(distanceTo(so.box, mid) + (fixed ? 1e6f : 0.0f), s);
                    if (!fixed) ++movable;
                }
            std::sort(near.begin(), near.end());
            // Up to 12 pieces, then up to 12 parts of the building.
            std::vector<int> order;
            for (size_t k = 0; k < near.size(); ++k)
                if ((k < movable && k < 12) || (k >= movable && k < movable + 12)) order.push_back(near[k].second);
            const size_t tries = plan.explain ? order.size() : 0;
            for (size_t k = 0; k < tries; ++k) {
                std::vector<Cell> without = mark(g, plan, order[k]);
                std::vector<float> d2;
                flood(g, plan, without, d2, nullptr);
                if (standIn(g, d2, without, t) >= 0) {
                    tr.blockedBy = plan.solids[static_cast<size_t>(order[k])].id;
                    break;
                }
            }
        }
    }
    return result;
}

std::vector<uint8_t> picture(const Result& result, const Plan& plan, const std::vector<Target>& targets, int scale, int* width, int* height) {
    scale = std::clamp(scale, 1, 16);
    const int w = result.cols * scale, h = result.rows * scale;
    if (width) *width = w;
    if (height) *height = h;
    std::vector<uint8_t> rgb(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 0);
    const Grid g = gridOf(plan);
    auto put = [&](int x, int y, uint8_t r, uint8_t gr, uint8_t b) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        uint8_t* p = &rgb[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3];
        p[0] = r; p[1] = gr; p[2] = b;
    };
    // Plan coordinates to pixels: +z up.
    auto px = [&](glm::vec2 p, int& x, int& y) {
        x = static_cast<int>((p.x - g.origin.x) / g.cell * static_cast<float>(scale));
        y = h - 1 - static_cast<int>((p.y - g.origin.y) / g.cell * static_cast<float>(scale));
    };
    for (int r = 0; r < result.rows; ++r)
        for (int c = 0; c < result.cols; ++c) {
            const Cell cell = result.cells[khy::toIndex(r * result.cols + c)];
            uint8_t col[3] = { 60, 60, 64 };
            if (cell == Cell::TooClose) { col[0] = 128; col[1] = 128; col[2] = 132; }
            if (cell == Cell::Free) { col[0] = 200; col[1] = 60; col[2] = 50; }
            if (cell == Cell::Reached) { col[0] = 214; col[1] = 236; col[2] = 206; }
            for (int y = 0; y < scale; ++y)
                for (int x = 0; x < scale; ++x) put(c * scale + x, h - 1 - (r * scale + y), col[0], col[1], col[2]);
        }
    auto outline = [&](const Rect& a, uint8_t r, uint8_t gr, uint8_t b, bool fill) {
        int x0, y0, x1, y1;
        px(a.min, x0, y1);
        px(a.max, x1, y0);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (fill || x == x0 || x == x1 || y == y0 || y == y1) put(x, y, r, gr, b);
    };
    for (size_t i = 0; i < targets.size() && i < result.targets.size(); ++i) {
        const TargetResult& tr = result.targets[i];
        if (!tr.reached) {
            outline(targets[i].area, 250, 150, 30, true);
            continue;
        }
        outline(targets[i].area, 40, 150, 60, false);
        for (const glm::vec2& p : tr.path) {
            int x, y;
            px(p, x, y);
            for (int dy = -(scale / 3); dy <= scale / 3; ++dy)
                for (int dx = -(scale / 3); dx <= scale / 3; ++dx) put(x + dx, y + dy, 40, 90, 220);
        }
    }
    for (const glm::vec2& e : plan.entrances) {
        int x, y;
        px(e, x, y);
        for (int dy = -scale * 2; dy <= scale * 2; ++dy)
            for (int dx = -scale * 2; dx <= scale * 2; ++dx) put(x + dx, y + dy, 255, 255, 255);
    }
    return rgb;
}

namespace {

glm::vec2 flat(lua_State* L, int t, const char* key, const char* what) {
    const glm::vec3 v = ScriptVM::fieldVec3(L, t, key, glm::vec3(NAN));
    if (!std::isfinite(v.x) || !std::isfinite(v.z)) luaError(L, "%s: %s should be a Vec", what, key);
    return { v.x, v.z };
}

Rect rectOf(lua_State* L, int t, const char* what) {
    const glm::vec2 a = flat(L, t, "min", what), b = flat(L, t, "max", what);
    return { glm::min(a, b), glm::max(a, b) };
}

void pushVec(lua_State* L, glm::vec2 p, float y) { ScriptVM::pushVec3(L, glm::vec3(p.x, y, p.y)); }

} // namespace

void bindLua(ScriptVM& vm) {
    // rooms.walk{min, max, cell, radius, entrances, solids, targets} -> {ok, unreached, share, targets} (khy/WalkReach.h)
    vm.registerFunction("rooms", "walk", [](lua_State* L) {
        const char* what = "rooms.walk";
        luaL_checktype(L, 1, LUA_TTABLE);
        Plan plan;
        plan.bounds = rectOf(L, 1, what);
        plan.cell = ScriptVM::fieldNumber(L, 1, "cell", plan.cell);
        plan.radius = ScriptVM::fieldNumber(L, 1, "radius", plan.radius);
        plan.explain = ScriptVM::fieldBool(L, 1, "explain", true);
        if (!std::isfinite(plan.cell + plan.radius) || plan.cell < 0.02f || plan.cell > 1.0f || plan.radius < 0.0f || plan.radius > 2.0f)
            luaError(L, "%s: cell is 0.02 to 1 m, radius 0 to 2 m", what);
        const glm::vec2 size = plan.bounds.size();
        if (size.x / plan.cell > 4000.0f || size.y / plan.cell > 4000.0f) luaError(L, "%s: at most 4000 squares a side (a bigger cell, or a smaller area)", what);
        lua_getfield(L, 1, "entrances");
        if (!lua_istable(L, -1)) luaError(L, "%s: entrances should be a list of Vecs", what);
        for (lua_Integer i = 1, n = luaL_len(L, -1); i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            const glm::vec3 e = ScriptVM::toVec3(L, -1);
            plan.entrances.push_back({ e.x, e.z });
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "solids");
        if (lua_istable(L, -1))
            for (lua_Integer i = 1, n = luaL_len(L, -1); i <= n; ++i) {
                lua_rawgeti(L, -1, i);
                const int t = lua_gettop(L);
                plan.solids.push_back({ ScriptVM::fieldString(L, t, "id", std::to_string(i)), rectOf(L, t, what), ScriptVM::fieldBool(L, t, "fixed", false) });
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        std::vector<Target> targets;
        lua_getfield(L, 1, "targets");
        if (lua_istable(L, -1))
            for (lua_Integer i = 1, n = luaL_len(L, -1); i <= n; ++i) {
                lua_rawgeti(L, -1, i);
                const int t = lua_gettop(L);
                Target target{ ScriptVM::fieldString(L, t, "id", std::to_string(i)), ScriptVM::fieldString(L, t, "kind", "spot"), rectOf(L, t, what), {}, {} };
                lua_getfield(L, t, "piece");
                if (lua_istable(L, -1)) target.piece = rectOf(L, lua_gettop(L), what);
                lua_pop(L, 1);
                target.group = ScriptVM::fieldString(L, t, "group", "");
                targets.push_back(std::move(target));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        const Result r = check(plan, targets);
        lua_newtable(L);
        lua_pushboolean(L, r.ok());
        lua_setfield(L, -2, "ok");
        lua_pushinteger(L, r.unreached);
        lua_setfield(L, -2, "unreached");
        lua_pushnumber(L, static_cast<lua_Number>(r.reachedShare));
        lua_setfield(L, -2, "share");
        lua_createtable(L, static_cast<int>(r.targets.size()), 0);
        for (size_t i = 0; i < r.targets.size(); ++i) {
            const TargetResult& t = r.targets[i];
            lua_newtable(L);
            lua_pushstring(L, t.id.c_str());
            lua_setfield(L, -2, "id");
            lua_pushstring(L, t.kind.c_str());
            lua_setfield(L, -2, "kind");
            lua_pushboolean(L, t.reached);
            lua_setfield(L, -2, "reached");
            lua_pushboolean(L, t.covered);
            lua_setfield(L, -2, "covered");
            lua_pushnumber(L, static_cast<lua_Number>(t.walk));
            lua_setfield(L, -2, "walk");
            if (t.reached) {
                pushVec(L, t.standAt, 0.0f);
                lua_setfield(L, -2, "pos");
            } else {
                lua_pushstring(L, t.blockedBy.c_str());
                lua_setfield(L, -2, "blockedBy");
            }
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        lua_setfield(L, -2, "targets");
        return 1;
    });
    // rooms.useSpot{id, kind, min, max, side, front, depth} -> a target for rooms.walk
    vm.registerFunction("rooms", "useSpot", [](lua_State* L) {
        const char* what = "rooms.useSpot";
        luaL_checktype(L, 1, LUA_TTABLE);
        const Rect box = rectOf(L, 1, what);
        const std::string s = ScriptVM::fieldString(L, 1, "side", "front");
        const Side side = s == "long" ? Side::Long : s == "any" ? Side::Any : s == "front" ? Side::Front : static_cast<Side>(255);
        if (static_cast<int>(side) == 255) luaError(L, "%s: side is \"front\", \"long\" or \"any\"", what);
        const glm::vec3 f = ScriptVM::fieldVec3(L, 1, "front", glm::vec3(0.0f, 0.0f, 1.0f));
        const float depth = ScriptVM::fieldNumber(L, 1, "depth", 0.6f);
        if (!std::isfinite(depth) || depth <= 0.0f || depth > 3.0f) luaError(L, "%s: depth is above 0 and at most 3 m", what);
        const Target t = useSpot(ScriptVM::fieldString(L, 1, "id", ""), ScriptVM::fieldString(L, 1, "kind", "spot"), box, side, { f.x, f.z }, depth);
        lua_newtable(L);
        lua_pushstring(L, t.id.c_str());
        lua_setfield(L, -2, "id");
        lua_pushstring(L, t.kind.c_str());
        lua_setfield(L, -2, "kind");
        pushVec(L, t.area.min, 0.0f);
        lua_setfield(L, -2, "min");
        pushVec(L, t.area.max, 0.0f);
        lua_setfield(L, -2, "max");
        lua_newtable(L);
        pushVec(L, t.piece.min, 0.0f);
        lua_setfield(L, -2, "min");
        pushVec(L, t.piece.max, 0.0f);
        lua_setfield(L, -2, "max");
        lua_setfield(L, -2, "piece");
        return 1;
    });
}

} // namespace khy::walkreach
