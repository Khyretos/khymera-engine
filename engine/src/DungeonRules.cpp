// Credit: see khy/DungeonRules.h.

// The dungeon rule book, round 2 (task 210): khy/DungeonRules.h, docs/DUNGEON_RULES.md.

#include "khy/DungeonRules.h"
#include "khy/Parse.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <sstream>

namespace khy::gen::rules {

namespace {

constexpr const char* kPack = "POLYGON_Dungeon";

bool has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

std::vector<std::string> splitList(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : text + ",") {
        if (c == ',' || c == ' ' || c == ';') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

bool hasParam(const Params& p, const std::string& name) {
    for (const auto& [n, v] : p.written())
        if (n == name) return true;
    return false;
}

struct Dir {
    int dx, dy;
};
constexpr std::array<Dir, 4> kDirs{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };

bool open(char c) { return c != '#'; }

glm::ivec2 cellOf(const Layout& l, const glm::vec3& pos) {
    return { std::clamp(static_cast<int>(std::floor(pos.x / l.cell + static_cast<float>(l.width) * 0.5f)), 0, std::max(0, l.width - 1)),
             std::clamp(static_cast<int>(std::floor(pos.z / l.cell + static_cast<float>(l.height) * 0.5f)), 0, std::max(0, l.height - 1)) };
}

size_t idx(const Layout& l, int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(l.width) + static_cast<size_t>(x); }

bool inRect(const Node& n, int x, int y) { return x >= n.cell.x && y >= n.cell.y && x < n.cell.x + n.size.x && y < n.cell.y + n.size.y; }

// Breadth-first over open cells from `from`; `blocked(x, y)` cells are never entered. -1 not reached.
template <typename Blocked>
std::vector<int> flood(const Layout& l, glm::ivec2 from, Blocked blocked) {
    std::vector<int> dist(static_cast<size_t>(l.width) * static_cast<size_t>(l.height), -1);
    if (!open(l.at(from.x, from.y)) || blocked(from.x, from.y)) return dist;
    std::deque<glm::ivec2> q{ from };
    dist[idx(l, from.x, from.y)] = 0;
    while (!q.empty()) {
        const glm::ivec2 c = q.front();
        q.pop_front();
        for (const Dir& d : kDirs) {
            const int x = c.x + d.dx, y = c.y + d.dy;
            if (!open(l.at(x, y)) || blocked(x, y)) continue;
            int& dd = dist[idx(l, x, y)];
            if (dd >= 0) continue;
            dd = dist[idx(l, c.x, c.y)] + 1;
            q.push_back({ x, y });
        }
    }
    return dist;
}

int tagNumber(const Node& n, const std::string& prefix) {
    for (const std::string& t : n.tags)
        if (t.rfind(prefix, 0) == 0) return khy::toInt(t.c_str() + prefix.size());
    return -1;
}

void removeTag(Node& n, const std::string& tag) { n.tags.erase(std::remove(n.tags.begin(), n.tags.end(), tag), n.tags.end()); }

int findKind(const Layout& l, const std::string& kind) {
    for (size_t i = 0; i < l.nodes.size(); ++i)
        if (l.nodes[i].kind == kind) return static_cast<int>(i);
    return -1;
}

std::vector<std::vector<int>> adjacency(const Layout& l) {
    std::vector<std::vector<int>> adj(l.nodes.size());
    for (const Link& k : l.links) {
        if (k.a < 0 || k.b < 0 || static_cast<size_t>(k.a) >= l.nodes.size() || static_cast<size_t>(k.b) >= l.nodes.size()) continue;
        adj[static_cast<size_t>(k.a)].push_back(k.b);
        adj[static_cast<size_t>(k.b)].push_back(k.a);
    }
    for (auto& a : adj) std::sort(a.begin(), a.end());
    return adj;
}

Marker marker(const Layout& l, const std::string& kind, int x, int y, int node, int level = 0, float yaw = 0.0f) {
    Marker m;
    m.kind = kind;
    m.pos = l.cellPos(x, y);
    m.node = node;
    m.level = level;
    m.yaw = yaw;
    return m;
}

// A door's push direction (the yaw a piece faces when it swings away from you): from the neighbour
// nearer the start to the one further away.
float pushYaw(const Layout& l, const std::vector<int>& fromStart, int x, int y) {
    int best = -1;
    float yaw = 0.0f;
    for (const Dir& d : kDirs) {
        const int ax = x - d.dx, ay = y - d.dy, bx = x + d.dx, by = y + d.dy;
        if (!open(l.at(ax, ay)) || !open(l.at(bx, by))) continue;
        const int da = fromStart[idx(l, ax, ay)], db = fromStart[idx(l, bx, by)];
        if (da < 0 || db < 0) continue;
        const int gain = db - da;
        if (gain > best) {
            best = gain;
            // yaw 0 faces +z (khy/Gen.h: a piece's front is +z), 90 +x.
            yaw = d.dx > 0 ? 90.0f : d.dx < 0 ? 270.0f : d.dy > 0 ? 0.0f : 180.0f;
        }
    }
    return yaw;
}

} // namespace

bool isGate(char c) { return (c >= '1' && c <= '9') || c == '=' || c == '%' || c == '!' || c == '&' || c == 'w' || c == '$'; }

// ---------------------------------------------------------------- the data

const std::vector<Tier>& tiers() {
    // Kees, 2026-11-15: "easy dungeon with 5 rooms, medium dungeon, 8 rooms, difficult dungeon, 12
    // rooms ... hard rooms to be like 20 rooms where you spend about 20 minutes or half an hour".
    static const std::vector<Tier> t = {
        { "easy", 3, 5, 8.0f, { "key", "slay", "boss" }, 0, 0, 2, 2 },
        { "medium", 7, 8, 12.0f, { "key", "torches", "slay", "boss" }, 1, 1, 3, 2 },
        { "hard", 11, 12, 20.0f, { "key", "slay", "torches", "lure", "key", "slay", "boss" }, 1, 1, 4, 3 },
        { "epic", 18, 20, 30.0f, { "key", "slay", "torches", "key", "button", "lure", "slay", "torches", "key", "boss" }, 2, 2, 5, 4 },
    };
    return t;
}

const Tier* findTier(const std::string& name) {
    for (const Tier& t : tiers())
        if (t.name == name) return &t;
    return nullptr;
}

int roomsFor(const Tier& tier, int players) {
    // One player: the tier's top. Each friend after that adds about a third of it, so four players
    // get about twice the rooms (Kees: "a 5-room dungeon for 4 people is not interesting, a 10-room
    // dungeon for a 4-player team is").
    const int p = std::clamp(players, 1, 8);
    const float f = 1.0f + 0.35f * static_cast<float>(p - 1);
    return std::clamp(static_cast<int>(std::lround(static_cast<float>(tier.roomsMax) * f)), 2, 40);
}

int enemiesFor(const Tier& tier, int players) {
    const int p = std::clamp(players, 1, 8);
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(tier.enemies) * (1.0f + 0.5f * static_cast<float>(p - 1)))));
}

const std::vector<std::string>& sectionNames() {
    static const std::vector<std::string> s = { "key", "slay", "torches", "button", "lure", "boss", "treasure" };
    return s;
}

const std::vector<std::string>& conditionNames() {
    static const std::vector<std::string> s = { "slay", "torches", "button" };
    return s;
}

// ---------------------------------------------------------------- parameters

void addParams(Generator& g) {
    std::vector<std::string> names = { "custom" };
    for (const Tier& t : tiers()) names.push_back(t.name);
    g.params.push_back(Param::choice("tier", names, "custom", "difficulty: easy 3-5 rooms, medium about 8, hard about 12, epic up to 20 (custom: the plain parameters)"));
    g.params.push_back(Param::integer("players", 1, 1, 8, "how many play: more rooms, more enemies, an optional co-op chest (never needed to finish)"));
    g.params.push_back(Param::text("sections", "", "the sections in order, comma separated: key, slay, torches, button, lure, boss or treasure (empty: the tier's)"));
    g.params.push_back(Param::choice("goal", { "tier", "boss", "treasure" }, "tier", "how the dungeon ends: slay the boss or take the treasure (tier: the last section's)"));
    g.params.push_back(Param::integer("forks", -1, -1, 4, "paths that part and meet again, each holding half the boss door's seal (-1: the tier's)"));
    g.params.push_back(Param::choice("style", { "cave", "fortress" }, "cave", "cave: one floor; fortress: rooms on floors above and below, stairs between"));
    g.params.push_back(Param::integer("floors", -1, -1, 8, "a fortress's floors (-1: the tier's)"));
    g.params.push_back(Param::real("storey", 4.0, 2.0, 12.0, "metres between two floors of a fortress"));
    g.params.push_back(Param::real("hidden", 0.5, 0.0, 1.0, "chance a dead end's reward is behind a hidden wall (a bomb opens it) instead of in the open"));
    g.params.push_back(Param::real("rusty", 0.3, 0.0, 1.0, "chance a door off the main way is rusty: it can be bashed open, loudly"));
    g.params.push_back(Param::flag("coop", true, "with 2+ players: a chest that needs two plates pressed at once (a bonus, never required)"));
    g.params.push_back(Param::integer("enemies", -1, -1, 40, "enemies in a slay room, players included (-1: the tier's, scaled by players)"));
}

bool tiered(const Params& p) { return hasParam(p, "tier"); }

const Tier* tierOf(const Params& p) { return tiered(p) ? findTier(p.text("tier")) : nullptr; }

Wanted wanted(const Params& p) {
    Wanted w;
    if (!tiered(p)) return w;
    const Tier* t = tierOf(p);
    w.active = t != nullptr || !splitList(p.text("sections")).empty() || p.integer("forks") > 0 || p.text("style") == "fortress";
    w.tier = t ? t->name : "custom";
    w.players = p.integer("players");
    w.rooms = t ? roomsFor(*t, w.players) : 0;
    if (t && t->roomsMax > t->roomsMin) {
        // Within the tier's range, by the seed (the same seed, the same count), then scaled.
        const int base = t->roomsMin + static_cast<int>(p.seed() % static_cast<uint64_t>(t->roomsMax - t->roomsMin + 1));
        Tier s = *t;
        s.roomsMax = base;
        w.rooms = roomsFor(s, w.players);
    }
    w.sections = splitList(p.text("sections"));
    if (w.sections.empty()) w.sections = t ? t->sections : std::vector<std::string>{ "key", "slay", "boss" };
    // Unknown names are left out (the check notes them).
    w.sections.erase(std::remove_if(w.sections.begin(), w.sections.end(), [](const std::string& s) { return !has(sectionNames(), s); }), w.sections.end());
    const std::string goal = p.text("goal");
    if (goal == "boss" || goal == "treasure") {
        w.goal = goal;
    } else {
        w.goal = "boss";
        for (const std::string& s : w.sections)
            if (s == "boss" || s == "treasure") w.goal = s;
    }
    w.sections.erase(std::remove_if(w.sections.begin(), w.sections.end(), [](const std::string& s) { return s == "boss" || s == "treasure"; }), w.sections.end());
    w.sections.push_back(w.goal);
    w.forks = p.integer("forks") >= 0 ? p.integer("forks") : (t ? t->forks : 0);
    if (hasParam(p, "mission") && p.text("mission") == "grammar") w.forks = 0; // task 213c: the mission grammar shapes the paths
    w.keys = static_cast<int>(std::count(w.sections.begin(), w.sections.end(), "key"));
    w.cracked = t ? t->cracked : -1;
    w.style = p.text("style");
    w.floors = w.style == "fortress" ? (p.integer("floors") >= 0 ? std::max(1, p.integer("floors")) : (t ? t->floors : 2)) : 1;
    w.storey = static_cast<float>(p.real("storey"));
    w.rewards = static_cast<float>(p.real("hidden"));
    w.rusty = static_cast<float>(p.real("rusty"));
    w.coop = p.flag("coop") && w.players >= 2;
    w.lure = has(w.sections, "lure");
    w.enemies = p.integer("enemies") >= 0 ? p.integer("enemies") : enemiesFor(t ? *t : tiers().front(), w.players);
    w.minutes = t ? t->minutes : 0.0f;
    return w;
}

// ---------------------------------------------------------------- mission (after the graph)

namespace {

void runMission(Context& ctx) {
    Layout& l = ctx.layout();
    const Wanted w = wanted(ctx.params());
    if (!w.active) return;
    l.stats["players"] = w.players;
    const int entrance = findKind(l, "entrance"), boss = findKind(l, "boss");
    if (entrance < 0 || boss < 0) return;
    const size_t n = l.nodes.size();
    auto adj = adjacency(l);
    // The room tree from the entrance (breadth-first; the extra links are the loops).
    std::vector<int> parent(n, -1), depth(n, -1), order;
    std::deque<int> q{ entrance };
    depth[static_cast<size_t>(entrance)] = 0;
    while (!q.empty()) {
        const int u = q.front();
        q.pop_front();
        order.push_back(u);
        for (int v : adj[static_cast<size_t>(u)]) {
            if (depth[static_cast<size_t>(v)] >= 0) continue;
            depth[static_cast<size_t>(v)] = depth[static_cast<size_t>(u)] + 1;
            parent[static_cast<size_t>(v)] = u;
            q.push_back(v);
        }
    }
    auto ancestor = [&](int a, int b) { // a is b or above it
        for (int x = b; x >= 0; x = parent[static_cast<size_t>(x)])
            if (x == a) return true;
        return false;
    };
    auto lca = [&](int a, int b) {
        while (a != b) {
            if (depth[static_cast<size_t>(a)] >= depth[static_cast<size_t>(b)]) a = parent[static_cast<size_t>(a)];
            else b = parent[static_cast<size_t>(b)];
            if (a < 0 || b < 0) return -1;
        }
        return a;
    };
    // Forks: two rooms on different arms below one room (neither above the other), joined so the
    // two arms meet again. An existing loop link first; else the nearest such pair gets one.
    std::set<int> used{ entrance, boss };
    auto mid = [&](int i) { return l.nodes[static_cast<size_t>(i)].cell + l.nodes[static_cast<size_t>(i)].size / 2; };
    int forks = 0;
    for (int f = 0; f < w.forks; ++f) {
        int bu = -1, bv = -1, bestD = 1 << 30;
        bool fromLoop = false;
        for (const Link& k : l.links) {
            const bool tree = parent[static_cast<size_t>(k.b)] == k.a || parent[static_cast<size_t>(k.a)] == k.b;
            if (tree || used.count(k.a) || used.count(k.b) || ancestor(k.a, k.b) || ancestor(k.b, k.a)) continue;
            const int d = std::abs(mid(k.a).x - mid(k.b).x) + std::abs(mid(k.a).y - mid(k.b).y);
            if (d < bestD) { bestD = d; bu = k.a; bv = k.b; fromLoop = true; }
        }
        if (bu < 0) {
            for (size_t a = 0; a < n; ++a)
                for (size_t b = a + 1; b < n; ++b) {
                    const int ia = static_cast<int>(a), ib = static_cast<int>(b);
                    if (used.count(ia) || used.count(ib) || depth[a] < 0 || depth[b] < 0 || ancestor(ia, ib) || ancestor(ib, ia)) continue;
                    const int d = std::abs(mid(ia).x - mid(ib).x) + std::abs(mid(ia).y - mid(ib).y);
                    if (d < bestD) { bestD = d; bu = ia; bv = ib; }
                }
            if (bu >= 0) {
                Link k;
                k.a = std::min(bu, bv);
                k.b = std::max(bu, bv);
                k.loop = true;
                l.links.push_back(k);
            }
        }
        if (bu < 0) {
            ctx.note("fork " + std::to_string(f + 1) + ": no two rooms on different arms (fewer rooms than the forks want)");
            break;
        }
        const int top = lca(bu, bv);
        l.nodes[static_cast<size_t>(bu)].tags.push_back("seal-half:" + std::to_string(2 * f + 1));
        l.nodes[static_cast<size_t>(bv)].tags.push_back("seal-half:" + std::to_string(2 * f + 2));
        if (top >= 0) l.nodes[static_cast<size_t>(top)].tags.push_back("fork:" + std::to_string(f + 1));
        used.insert(bu);
        used.insert(bv);
        ++forks;
        ctx.note("fork " + std::to_string(f + 1) + ": the ways part at room " + std::to_string(top) + " and meet again between rooms " + std::to_string(bu) + " and " +
                 std::to_string(bv) + (fromLoop ? " (a loop it had)" : " (a link added)") + "; each holds half the seal");
    }
    // A mission's side rooms fork the way too (task 172c: the PC's hard grammar dungeons had side rooms and said "forks 0").
    const auto side = l.stats.find("side-rooms");
    l.stats["forks"] = forks + (side != l.stats.end() ? static_cast<int>(side->second) : 0);
    // A fortress's floors: each room one up, the same, or one down from the room it opens from.
    if (w.floors > 1) {
        Rng rng = ctx.rng();
        std::vector<int> floor(n, 0);
        int top = 0;
        for (int u : order) {
            const int p = parent[static_cast<size_t>(u)];
            if (p < 0) continue;
            const float r = rng.unit();
            const int step = r < 0.45f ? 1 : (r < 0.8f ? 0 : -1);
            floor[static_cast<size_t>(u)] = std::clamp(floor[static_cast<size_t>(p)] + step, 0, w.floors - 1);
            top = std::max(top, floor[static_cast<size_t>(u)]);
        }
        for (size_t i = 0; i < n; ++i) l.nodes[i].tags.push_back("floor:" + std::to_string(floor[i]));
        l.stats["floors"] = top + 1;
    }
}

// ---------------------------------------------------------------- puzzles (after the 195 rules)

struct RoomInfo {
    int node = -1;
    int dist = 0;      // from the start, cells (its middle)
    bool choke = false; // the end can't be reached without walking through it
    std::vector<glm::ivec2> entry, forward; // open cells next to it, on the start's side and beyond
};

std::vector<glm::ivec2> roomCells(const Layout& l, int node) {
    std::vector<glm::ivec2> out;
    const Node& nd = l.nodes[static_cast<size_t>(node)];
    for (int y = nd.cell.y; y < nd.cell.y + nd.size.y; ++y)
        for (int x = nd.cell.x; x < nd.cell.x + nd.size.x; ++x)
            if (open(l.at(x, y))) out.push_back({ x, y });
    return out;
}

// How many separate ways lead out of a room: the open cells round it, grouped where they touch.
int waysOut(const Layout& l, int node) {
    const Node& nd = l.nodes[static_cast<size_t>(node)];
    std::set<std::pair<int, int>> out;
    for (int y = nd.cell.y - 1; y <= nd.cell.y + nd.size.y; ++y)
        for (int x = nd.cell.x - 1; x <= nd.cell.x + nd.size.x; ++x) {
            if (inRect(nd, x, y) || !open(l.at(x, y))) continue;
            bool side = false;
            for (const Dir& d : kDirs) side = side || (inRect(nd, x + d.dx, y + d.dy) && open(l.at(x + d.dx, y + d.dy)));
            if (side) out.insert({ x, y });
        }
    int groups = 0;
    std::set<std::pair<int, int>> seen;
    for (const auto& c : out) {
        if (seen.count(c)) continue;
        ++groups;
        std::vector<std::pair<int, int>> stack{ c };
        seen.insert(c);
        while (!stack.empty()) {
            const auto [x, y] = stack.back();
            stack.pop_back();
            for (const Dir& d : kDirs) {
                const std::pair<int, int> n{ x + d.dx, y + d.dy };
                if (out.count(n) && seen.insert(n).second) stack.push_back(n);
            }
        }
    }
    return groups;
}

// A free floor cell of the room, as near its middle (or, `wall`, a wall) as there is; -1 none.
glm::ivec2 freeCell(const Layout& l, int node, bool wall, const std::set<std::pair<int, int>>& taken, int skip = 0) {
    const Node& nd = l.nodes[static_cast<size_t>(node)];
    const glm::ivec2 m = nd.cell + nd.size / 2;
    std::vector<std::pair<int, glm::ivec2>> c;
    for (const glm::ivec2& p : roomCells(l, node)) {
        if (l.at(p.x, p.y) != '.' || taken.count({ p.x, p.y })) continue;
        bool byWall = false;
        for (const Dir& d : kDirs) byWall = byWall || !open(l.at(p.x + d.dx, p.y + d.dy));
        if (wall && !byWall) continue;
        c.push_back({ std::abs(p.x - m.x) + std::abs(p.y - m.y), p });
    }
    std::sort(c.begin(), c.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : (a.second.y != b.second.y ? a.second.y < b.second.y : a.second.x < b.second.x); });
    if (c.empty()) return { -1, -1 };
    return c[static_cast<size_t>(std::min<int>(skip, static_cast<int>(c.size()) - 1))].second;
}

void addGate(Layout& l, int x, int y, const std::string& gate, float wallHeight) {
    const bool alongX = open(l.at(x - 1, y)) && open(l.at(x + 1, y));
    Collider g;
    g.centre = l.cellPos(x, y, wallHeight * 0.5f);
    g.half = alongX ? glm::vec3(0.3f, wallHeight * 0.5f, l.cell * 0.5f) : glm::vec3(l.cell * 0.5f, wallHeight * 0.5f, 0.3f);
    g.gate = gate;
    l.colliders.push_back(g);
}

void runPuzzles(Context& ctx) {
    Layout& l = ctx.layout();
    const Params& p = ctx.params();
    const Wanted w = wanted(p);
    if (!w.active) return;
    const float wallH = static_cast<float>(p.real("wallHeight"));
    const int entrance = findKind(l, "entrance"), boss = findKind(l, "boss");
    if (entrance < 0 || boss < 0 || l.startCell.x < 0) return;
    Rng rng = ctx.rng();
    const std::vector<int> fromStart = flood(l, l.startCell, [](int, int) { return false; });
    std::set<std::pair<int, int>> taken;
    for (const glm::ivec2& c : l.route) taken.insert({ c.x, c.y }); // the traced way stays clear
    auto put = [&](int x, int y, char g) {
        l.set(x, y, g);
        taken.insert({ x, y });
    };
    // Which rooms the end can't be reached without, and their ways in and on.
    std::vector<RoomInfo> rooms;
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const int ni = static_cast<int>(i);
        if (ni == entrance || ni == boss) continue;
        const Node& nd = l.nodes[i];
        RoomInfo r;
        r.node = ni;
        const glm::ivec2 m = nd.cell + nd.size / 2;
        r.dist = fromStart[idx(l, std::clamp(m.x, 0, l.width - 1), std::clamp(m.y, 0, l.height - 1))];
        if (r.dist < 0) continue;
        const std::vector<int> without = flood(l, l.startCell, [&](int x, int y) { return inRect(nd, x, y); });
        r.choke = without[idx(l, l.endCell.x, l.endCell.y)] < 0;
        std::set<std::pair<int, int>> seen;
        for (const glm::ivec2& c : roomCells(l, ni))
            for (const Dir& d : kDirs) {
                const int x = c.x + d.dx, y = c.y + d.dy;
                if (inRect(nd, x, y) || !open(l.at(x, y)) || !seen.insert({ x, y }).second) continue;
                (without[idx(l, x, y)] >= 0 ? r.entry : r.forward).push_back({ x, y });
            }
        rooms.push_back(r);
    }
    std::sort(rooms.begin(), rooms.end(), [](const RoomInfo& a, const RoomInfo& b) { return a.dist != b.dist ? a.dist < b.dist : a.node < b.node; });
    auto plainWay = [&](const std::vector<glm::ivec2>& cells) {
        for (const glm::ivec2& c : cells) {
            const char g = l.at(c.x, c.y);
            if (g != ',' && g != '+') return false;
        }
        return true;
    };
    // Not right beside another gate: bars against a locked door is one gate too many.
    auto byGate = [&](const std::vector<glm::ivec2>& cells) {
        for (const glm::ivec2& c : cells)
            for (const Dir& d : kDirs)
                if (isGate(l.at(c.x + d.dx, c.y + d.dy))) return true;
        return false;
    };
    std::set<int> usedRooms;
    for (const Node& nd : l.nodes)
        if (tagNumber(nd, "seal-half:") > 0) usedRooms.insert(static_cast<int>(&nd - l.nodes.data()));
    // The sections in order: each condition goes to the next narrow room along the way that fits it.
    std::vector<std::string> conds;
    std::vector<int> designated; // per condition: the room the mission put it in (-1: the next narrow room that fits)
    {
        // Task 213c: with the mission grammar the fights, torches and plates come from its steps, in the order of play,
        // each wanted in the room its step stands in.
        std::vector<std::pair<std::pair<int, int>, std::pair<std::string, int>>> fromMission; // (depth, node), (cond, node)
        for (size_t i = 0; i < l.nodes.size(); ++i)
            for (const std::string& t : l.nodes[i].tags)
                if (t.rfind("mission:", 0) == 0) fromMission.push_back({ { l.nodes[i].depth, static_cast<int>(i) }, { t.substr(8), static_cast<int>(i) } });
        std::sort(fromMission.begin(), fromMission.end());
        for (const auto& m : fromMission) { conds.push_back(m.second.first); designated.push_back(m.second.second); }
    }
    if (conds.empty())
        for (const std::string& s : w.sections)
            if (s != "key" && s != "boss" && s != "treasure") conds.push_back(s);
    designated.resize(conds.size(), -1);
    std::vector<int> chokes;
    for (const RoomInfo& r : rooms)
        if (r.choke && !r.entry.empty() && !usedRooms.count(r.node)) chokes.push_back(static_cast<int>(&r - rooms.data()));
    int placedRequired = 0, placedOptional = 0, order = 0;
    size_t next = 0;
    const size_t perStep = conds.empty() ? 1 : std::max<size_t>(1, chokes.size() / conds.size());
    for (size_t ci = 0; ci < conds.size(); ++ci) {
        const std::string& cond = conds[ci];
        ++order;
        int pick = -1;
        // The room the mission chose, when it fits (the same test as below, narrow or not).
        if (designated[ci] >= 0) {
            for (size_t k = 0; k < rooms.size() && pick < 0; ++k) {
                const RoomInfo& r = rooms[k];
                if (r.node != designated[ci] || usedRooms.count(r.node)) continue;
                if (!r.forward.empty() && r.forward.size() <= 4 && plainWay(r.forward) && !byGate(r.forward)) pick = static_cast<int>(k);
            }
        }
        // Spread along the way: start looking at this section's share of the narrow rooms.
        for (size_t k = next; k < chokes.size() && pick < 0 && designated[ci] < 0; ++k) {
            const RoomInfo& r = rooms[static_cast<size_t>(chokes[k])];
            if (usedRooms.count(r.node)) continue;
            if (cond == "lure" ? (r.entry.size() == 1 && plainWay(r.entry) && !byGate(r.entry)) : (!r.forward.empty() && r.forward.size() <= 4 && plainWay(r.forward) && !byGate(r.forward))) {
                pick = chokes[k];
                next = k + std::max<size_t>(1, perStep);
            }
        }
        bool required = pick >= 0;
        if (pick < 0) {
            // No narrow room left: a side room holds it, guarding a chest (the section becomes a bonus); the mission's own room first.
            for (const RoomInfo& r : rooms) {
                if (designated[ci] >= 0 && r.node != designated[ci]) continue;
                if (usedRooms.count(r.node) || r.choke) continue;
                if (cond == "lure" ? (r.entry.size() + r.forward.size() == 1 && plainWay(r.entry)) : true) {
                    pick = static_cast<int>(&r - rooms.data());
                    break;
                }
            }
        }
        if (pick < 0) {
            ctx.note("section " + std::to_string(order) + " (" + cond + "): no room left for it");
            continue;
        }
        const RoomInfo& r = rooms[static_cast<size_t>(pick)];
        Node& nd = l.nodes[static_cast<size_t>(r.node)];
        usedRooms.insert(r.node);
        nd.tags.push_back("section:" + std::to_string(order) + ":" + cond);
        removeTag(nd, "chest");
        const glm::ivec2 m = freeCell(l, r.node, false, taken);
        if (m.x >= 0) l.markers.push_back(marker(l, "section", m.x, m.y, r.node, order));
        if (cond == "lure") {
            // A guard waits inside behind a window door: a noise outside makes him open it.
            const glm::ivec2 d = r.entry.front();
            put(d.x, d.y, 'w');
            l.markers.push_back(marker(l, "window-door", d.x, d.y, r.node, order, pushYaw(l, fromStart, d.x, d.y)));
            addGate(l, d.x, d.y, "window:" + std::to_string(r.node), wallH);
            const glm::ivec2 g = freeCell(l, r.node, false, taken);
            if (g.x >= 0) l.markers.push_back(marker(l, "guard", g.x, g.y, r.node, order));
        } else {
            if (required) {
                // Bars across every way on: they open when the room is cleared.
                for (const glm::ivec2& c : r.forward) {
                    put(c.x, c.y, '!');
                    l.markers.push_back(marker(l, "bars", c.x, c.y, r.node, order, pushYaw(l, fromStart, c.x, c.y)));
                    addGate(l, c.x, c.y, "bars:" + std::to_string(r.node), wallH);
                }
            } else {
                // A side room: clearing it opens its chest (a bonus, never on the way).
                const glm::ivec2 c = freeCell(l, r.node, true, taken);
                if (c.x >= 0) {
                    put(c.x, c.y, 'C');
                    l.markers.push_back(marker(l, "chest", c.x, c.y, r.node));
                    l.markers.push_back(marker(l, "prize", c.x, c.y, r.node, order));
                }
            }
            if (cond == "slay") {
                if (m.x >= 0) l.markers.push_back(marker(l, "slay-room", m.x, m.y, r.node, w.enemies));
            } else if (cond == "torches") {
                const int count = 2 + static_cast<int>(rng.below(3));
                for (int k = 0; k < count; ++k) {
                    const glm::ivec2 c = freeCell(l, r.node, true, taken, k * 3);
                    if (c.x < 0) break;
                    put(c.x, c.y, 'i');
                    l.markers.push_back(marker(l, "puzzle-torch", c.x, c.y, r.node, order));
                }
            } else if (cond == "button") {
                const glm::ivec2 plate = freeCell(l, r.node, false, taken, 1);
                if (plate.x >= 0) {
                    put(plate.x, plate.y, 'p');
                    l.markers.push_back(marker(l, "plate", plate.x, plate.y, r.node, order));
                }
                const glm::ivec2 crate = freeCell(l, r.node, true, taken, 2);
                if (crate.x >= 0) {
                    put(crate.x, crate.y, 'q');
                    l.markers.push_back(marker(l, "crate", crate.x, crate.y, r.node, order));
                }
            }
        }
        (required ? placedRequired : placedOptional)++;
    }
    l.stats["sections-required"] = placedRequired;
    l.stats["sections-bonus"] = placedOptional;
    // The seal: each fork's half in its room; the boss room's ways in need every half.
    int halves = 0;
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const int h = tagNumber(l.nodes[i], "seal-half:");
        if (h <= 0) continue;
        removeTag(l.nodes[i], "chest");
        const glm::ivec2 c = freeCell(l, static_cast<int>(i), false, taken);
        if (c.x < 0) continue;
        put(c.x, c.y, 'h');
        l.markers.push_back(marker(l, "seal-half", c.x, c.y, static_cast<int>(i), h));
        ++halves;
    }
    if (halves > 0) {
        const Node& b = l.nodes[static_cast<size_t>(boss)];
        for (int y = b.cell.y - 1; y <= b.cell.y + b.size.y; ++y)
            for (int x = b.cell.x - 1; x <= b.cell.x + b.size.x; ++x) {
                if (inRect(b, x, y)) continue;
                bool side = false;
                for (const Dir& d : kDirs) side = side || inRect(b, x + d.dx, y + d.dy);
                const char g = l.at(x, y);
                if (!side || (g != ',' && g != '+')) continue;
                put(x, y, '&');
                l.markers.push_back(marker(l, "seal-door", x, y, boss, halves, pushYaw(l, fromStart, x, y)));
                addGate(l, x, y, "seal:" + std::to_string(halves), wallH);
            }
    }
    l.stats["seal-halves"] = halves;
    // The end: the boss, or the treasure.
    if (w.goal == "treasure") l.nodes[static_cast<size_t>(boss)].tags.push_back("treasure");
    // No bare dead ends (Kees: "I don't like dead ends"): a room with one way in and nothing in it,
    // and a corridor that stops, each get a reward: in the open, or in a niche behind a hidden wall.
    int hidden = 0, rewards = 0;
    auto niche = [&](glm::ivec2 from, int node) {
        for (const Dir& d : kDirs) {
            const int x1 = from.x + d.dx, y1 = from.y + d.dy, x2 = x1 + d.dx, y2 = y1 + d.dy;
            if (open(l.at(x1, y1)) || open(l.at(x2, y2)) || x2 <= 0 || y2 <= 0 || x2 >= l.width - 1 || y2 >= l.height - 1) continue;
            bool alone = true; // the niche touches nothing else open
            for (const Dir& e : kDirs) {
                const int nx = x2 + e.dx, ny = y2 + e.dy;
                if (nx == x1 && ny == y1) continue;
                alone = alone && !open(l.at(nx, ny));
            }
            for (const Dir& e : kDirs) {
                const int nx = x1 + e.dx, ny = y1 + e.dy;
                if ((nx == from.x && ny == from.y) || (nx == x2 && ny == y2)) continue;
                alone = alone && !open(l.at(nx, ny));
            }
            if (!alone) continue;
            put(x1, y1, '$');
            put(x2, y2, 'C');
            const float yaw = d.dx > 0 ? 90.0f : d.dx < 0 ? 270.0f : d.dy > 0 ? 0.0f : 180.0f;
            l.markers.push_back(marker(l, "hidden-wall", x1, y1, node, 0, yaw));
            l.markers.push_back(marker(l, "treasure", x2, y2, node));
            addGate(l, x1, y1, "hidden", wallH);
            return true;
        }
        return false;
    };
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const int ni = static_cast<int>(i);
        if (ni == entrance || ni == boss || usedRooms.count(ni) || waysOut(l, ni) != 1) continue;
        Node& nd = l.nodes[i];
        removeTag(nd, "chest");
        bool holds = false;
        for (const glm::ivec2& c : roomCells(l, ni)) holds = holds || std::string("KbfhC").find(l.at(c.x, c.y)) != std::string::npos;
        nd.tags.push_back("dead-end");
        if (holds) continue; // a key or bombs: the rule book's, already worth the walk
        bool done = false;
        if (rng.chance(w.rewards)) {
            for (const glm::ivec2& c : roomCells(l, ni)) {
                if (l.at(c.x, c.y) != '.' || taken.count({ c.x, c.y })) continue;
                if (niche(c, ni)) {
                    done = true;
                    ++hidden;
                    break;
                }
            }
        }
        if (!done) {
            const glm::ivec2 c = freeCell(l, ni, true, taken);
            if (c.x >= 0) {
                put(c.x, c.y, 'C');
                l.markers.push_back(marker(l, "chest", c.x, c.y, ni));
                ++rewards;
            }
        }
    }
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            if (l.at(x, y) != ',' || l.nodeAt(x, y) >= 0) continue;
            int ways = 0;
            for (const Dir& d : kDirs) ways += open(l.at(x + d.dx, y + d.dy)) ? 1 : 0;
            if (ways != 1) continue;
            if (rng.chance(w.rewards) && niche({ x, y }, -1)) {
                ++hidden;
                continue;
            }
            put(x, y, 'g');
            l.markers.push_back(marker(l, "reward", x, y, -1));
            ++rewards;
        }
    // A hidden wall needs a bomb: a bomb flower at the entrance, every visit (the 195 fallback).
    if (hidden > 0) {
        const glm::ivec2 f = freeCell(l, entrance, true, taken);
        if (f.x >= 0) {
            put(f.x, f.y, 'f');
            l.markers.push_back(marker(l, "bomb-flower", f.x, f.y, entrance));
        }
    }
    l.stats["hidden-walls"] = hidden;
    l.stats["rewards"] = rewards;
    // Co-op (2+ players): two plates pressed at once open a chest. A bonus: never on the way.
    if (w.coop) {
        for (const RoomInfo& r : rooms) {
            if (usedRooms.count(r.node) || r.choke) continue;
            const glm::ivec2 a = freeCell(l, r.node, true, taken), b = freeCell(l, r.node, true, taken, 4);
            if (a.x < 0 || b.x < 0 || a == b) continue;
            put(a.x, a.y, 'P');
            put(b.x, b.y, 'P');
            l.markers.push_back(marker(l, "coop-plate", a.x, a.y, r.node, 2));
            l.markers.push_back(marker(l, "coop-plate", b.x, b.y, r.node, 2));
            const glm::ivec2 c = freeCell(l, r.node, false, taken);
            if (c.x >= 0) {
                put(c.x, c.y, 'C');
                l.markers.push_back(marker(l, "coop-chest", c.x, c.y, r.node, 2));
            }
            usedRooms.insert(r.node);
            break;
        }
    }
    // Doors by rule: every doorway left gets a door you push (away from where you came from) or
    // pull; off the way some are rusty (bash them open: loud, enemies that can hear it come).
    std::set<std::pair<int, int>> onRoute;
    for (const glm::ivec2& c : l.route) onRoute.insert({ c.x, c.y });
    int doors = 0, rusty = 0;
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            if (l.at(x, y) != '+') continue;
            const bool way = onRoute.count({ x, y }) > 0;
            const bool isRusty = !way && rng.chance(w.rusty);
            l.markers.push_back(marker(l, isRusty ? "door-rusty" : "door-swing", x, y, l.nodeAt(x, y), 0, pushYaw(l, fromStart, x, y)));
            ++doors;
            rusty += isRusty ? 1 : 0;
        }
    l.stats["doors-swing"] = doors - rusty;
    l.stats["doors-rusty"] = rusty;
    l.legend += std::string("  ") + kLegend;
}

// ---------------------------------------------------------------- populate (after dress)

const char* pieceFor(const std::string& kind) {
    static const std::map<std::string, const char*> pieces = {
        { "bars", "SM_Env_Door_Bars_01" },        { "seal-door", "SM_Env_Door_Large_Stone_01" }, { "window-door", "SM_Env_Door_Bars_01" },
        { "hidden-wall", "SM_Env_Wall_01" },      { "treasure", "SM_Prop_Chest_01" },            { "reward", "SM_Item_Coins_01" },
        { "seal-half", "SM_Env_Gem_Large_01" },   { "puzzle-torch", "SM_Prop_Torch_Ornate_01" }, { "plate", "SM_Env_Tiles_01" },
        { "crate", "SM_Prop_Crate_01" },          { "coop-plate", "SM_Env_Tiles_01" },           { "coop-chest", "SM_Prop_Chest_01" },
        { "door-swing", "SM_Prop_Door_01" },      { "door-rusty", "SM_Prop_Door_01" },           { "stairs", "SM_Env_Stairs_01" },
    };
    auto it = pieces.find(kind);
    return it == pieces.end() ? nullptr : it->second;
}

void runPopulate(Context& ctx) {
    Layout& l = ctx.layout();
    const Params& p = ctx.params();
    const Wanted w = wanted(p);
    const bool pieces = p.text("theme") != "none";
    const size_t before = l.markers.size();
    int enemies = 0;
    std::set<std::pair<int, int>> taken;
    for (const glm::ivec2& c : l.route) taken.insert({ c.x, c.y });
    for (const Marker& m : l.markers) {
        const glm::ivec2 c = cellOf(l, m.pos);
        taken.insert({ c.x, c.y });
    }
    auto spawnIn = [&](int node, int count, const std::string& kind) {
        Rng rng = ctx.rng(static_cast<uint64_t>(node) * 31u + static_cast<uint64_t>(kind.size()));
        const std::vector<glm::ivec2> cells = roomCells(l, node);
        for (int k = 0; k < count && !cells.empty(); ++k) {
            glm::ivec2 c = cells[rng.below(static_cast<uint32_t>(cells.size()))];
            for (int t = 0; t < 8 && taken.count({ c.x, c.y }); ++t) c = cells[rng.below(static_cast<uint32_t>(cells.size()))];
            taken.insert({ c.x, c.y });
            l.markers.push_back(marker(l, kind, c.x, c.y, node, 0, static_cast<float>(rng.range(0, 3) * 90)));
            ++enemies;
        }
    };
    // The rules: a slay room has its quota (players included); a room past the half way has a
    // couple of wanderers, more with more players; the guard is the lure's; the boss is the end.
    std::set<int> slay;
    // The rooms first, then the spawning: spawnIn adds markers, which can move the vector while a loop over it is
    // running (the loop then read freed memory: a slay room got fewer enemies than its quota, on the compiler and
    // build where the freed buffer was overwritten, G104).
    std::vector<std::pair<int, int>> slayRooms; // node, quota
    for (const Marker& m : l.markers)
        if (m.kind == "slay-room") slayRooms.emplace_back(m.node, m.level);
    for (const auto& [node, quota] : slayRooms) {
        slay.insert(node);
        spawnIn(node, quota, "enemy");
    }
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const Node& n = l.nodes[i];
        if (n.kind == "boss") {
            if (w.goal == "boss") spawnIn(static_cast<int>(i), 1, "boss-spawn");
            continue;
        }
        if (slay.count(static_cast<int>(i)) || n.kind == "entrance") continue;
        if (std::find(n.tags.begin(), n.tags.end(), "kill-quota") == n.tags.end()) continue;
        spawnIn(static_cast<int>(i), 1 + (w.players - 1) / 2, "enemy");
    }
    l.stats["enemies"] = enemies;
    // Props: a barrel or crate or two against the walls of each room, never on the way.
    int props = 0;
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        Rng rng = ctx.rng(1000 + i);
        const int count = static_cast<int>(rng.below(3));
        for (int k = 0; k < count; ++k) {
            const glm::ivec2 c = freeCell(l, static_cast<int>(i), true, taken, 2 + k * 5 + static_cast<int>(rng.below(4)));
            if (c.x < 0 || taken.count({ c.x, c.y })) continue;
            bool byDoor = false;
            for (const Dir& d : kDirs) byDoor = byDoor || l.at(c.x + d.dx, c.y + d.dy) == '+' || isGate(l.at(c.x + d.dx, c.y + d.dy));
            if (byDoor) continue;
            taken.insert({ c.x, c.y });
            l.markers.push_back(marker(l, rng.chance(0.5f) ? "barrel" : "crate-prop", c.x, c.y, static_cast<int>(i), 0, static_cast<float>(rng.range(0, 3) * 90)));
            ++props;
        }
    }
    l.stats["props"] = props;
    // A fortress: every cell at its floor's height, corridors ramping between, stairs where it steps.
    std::vector<float> height(static_cast<size_t>(l.width) * static_cast<size_t>(l.height), 0.0f);
    std::vector<uint8_t> set(height.size(), 0);
    int stairs = 0;
    if (w.floors > 1) {
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const float h = static_cast<float>(std::max(0, tagNumber(l.nodes[i], "floor:"))) * w.storey;
            for (const glm::ivec2& c : roomCells(l, static_cast<int>(i))) {
                height[idx(l, c.x, c.y)] = h;
                set[idx(l, c.x, c.y)] = 1;
            }
        }
        // Each link's corridor as the corridors stage carved it (the same seed tree: rng("corridors", i)).
        for (size_t i = 0; i < l.links.size(); ++i) {
            const Link& k = l.links[i];
            const Node& na = l.nodes[static_cast<size_t>(k.a)];
            const Node& nb = l.nodes[static_cast<size_t>(k.b)];
            const glm::ivec2 a = na.cell + na.size / 2, b = nb.cell + nb.size / 2;
            Rng crng = ctx.rng("corridors", i);
            const bool xFirst = crng.chance(0.5f);
            const glm::ivec2 bend = xFirst ? glm::ivec2(b.x, a.y) : glm::ivec2(a.x, b.y);
            std::vector<glm::ivec2> path;
            for (glm::ivec2 q = a; q != bend; q += glm::sign(bend - q)) path.push_back(q);
            for (glm::ivec2 q = bend; q != b; q += glm::sign(b - q)) path.push_back(q);
            path.push_back(b);
            std::vector<glm::ivec2> outside;
            for (const glm::ivec2& q : path)
                if (!inRect(na, q.x, q.y) && !inRect(nb, q.x, q.y) && open(l.at(q.x, q.y))) outside.push_back(q);
            const float ha = static_cast<float>(std::max(0, tagNumber(na, "floor:"))) * w.storey;
            const float hb = static_cast<float>(std::max(0, tagNumber(nb, "floor:"))) * w.storey;
            for (size_t s = 0; s < outside.size(); ++s) {
                const size_t c = idx(l, outside[s].x, outside[s].y);
                if (set[c]) continue;
                const float t = outside.size() == 1 ? 0.5f : static_cast<float>(s) / static_cast<float>(outside.size() - 1);
                // Steps of a quarter storey: stairs, not a slide.
                const float q = w.storey * 0.25f;
                height[c] = std::round((ha + (hb - ha) * t) / q) * q;
                set[c] = 1;
            }
        }
        for (int y = 0; y < l.height; ++y)
            for (int x = 0; x < l.width; ++x) {
                if (!open(l.at(x, y)) || l.nodeAt(x, y) >= 0) continue;
                const float h = height[idx(l, x, y)];
                for (const Dir& d : kDirs) {
                    const int nx = x + d.dx, ny = y + d.dy;
                    if (!open(l.at(nx, ny)) || height[idx(l, nx, ny)] <= h + 0.01f) continue;
                    const float yaw = d.dx > 0 ? 90.0f : d.dx < 0 ? 270.0f : d.dy > 0 ? 0.0f : 180.0f;
                    Marker m = marker(l, "stairs", x, y, -1, static_cast<int>(std::lround((height[idx(l, nx, ny)] - h) * 100.0f)), yaw);
                    l.markers.push_back(m);
                    if (l.at(x, y) == ',') l.set(x, y, '<');
                    ++stairs;
                    break;
                }
            }
        l.stats["stairs"] = stairs;
    }
    // Kit pieces for what this book added, then every piece, marker and collider at its height.
    if (pieces) {
        for (size_t i = before; i < l.markers.size(); ++i) {
            const Marker& m = l.markers[i];
            const char* a = m.kind == "barrel" ? "SM_Prop_Barrel_01" : (m.kind == "crate-prop" ? "SM_Prop_Crate_01" : pieceFor(m.kind));
            if (!a) continue;
            Placement pl;
            pl.asset = a;
            pl.pack = kPack;
            pl.pos = m.pos;
            pl.yaw = m.yaw;
            pl.collide = m.kind == "barrel" || m.kind == "crate-prop";
            pl.stage = ctx.stage();
            pl.rule = "task 210: a " + m.kind + " marker gets its kit piece";
            pl.cell = cellOf(l, m.pos);
            pl.node = m.node;
            l.placements.push_back(pl);
        }
        for (const Marker& m : std::vector<Marker>(l.markers.begin(), l.markers.begin() + static_cast<long>(before))) {
            const char* a = pieceFor(m.kind);
            if (!a) continue;
            Placement pl;
            pl.asset = a;
            pl.pack = kPack;
            pl.pos = m.pos;
            pl.yaw = m.yaw;
            pl.collide = false; // the gate colliders hold the way
            pl.stage = ctx.stage();
            pl.rule = "task 210: a " + m.kind + " marker gets its kit piece";
            pl.cell = cellOf(l, m.pos);
            pl.node = m.node;
            l.placements.push_back(pl);
        }
    }
    if (w.floors > 1) {
        auto at = [&](const glm::vec3& pos) { const glm::ivec2 c = cellOf(l, pos); return height[idx(l, c.x, c.y)]; };
        for (Marker& m : l.markers) m.pos.y += at(m.pos);
        for (Placement& pl : l.placements) pl.pos.y += pl.cell.x >= 0 ? height[idx(l, pl.cell.x, pl.cell.y)] : at(pl.pos);
        for (Collider& c : l.colliders) c.centre.y += at(c.centre);
        if (l.hasSpawn) l.spawn.y += at(l.spawn);
        // The floors under raised cells: one block a run of cells at the same height along a row.
        for (int y = 0; y < l.height; ++y) {
            int run = -1;
            for (int x = 0; x <= l.width; ++x) {
                const bool same = run >= 0 && x < l.width && open(l.at(x, y)) && std::abs(height[idx(l, x, y)] - height[idx(l, run, y)]) < 0.01f;
                if (same) continue;
                if (run >= 0 && height[idx(l, run, y)] > 0.01f) {
                    const float h = height[idx(l, run, y)];
                    const glm::vec3 a = l.cellPos(run, y), b = l.cellPos(x - 1, y);
                    Collider c;
                    c.centre = (a + b) * 0.5f + glm::vec3(0.0f, h * 0.5f, 0.0f);
                    c.half = { (b.x - a.x) * 0.5f + l.cell * 0.5f, h * 0.5f, l.cell * 0.5f };
                    c.gate = "floor";
                    l.colliders.push_back(c);
                }
                run = (x < l.width && open(l.at(x, y))) ? x : -1;
            }
        }
    }
    l.stats["markers"] = static_cast<double>(l.markers.size());
    l.stats["placements"] = static_cast<double>(l.placements.size());
}

// ---------------------------------------------------------------- the check

void runCheck(Context& ctx) {
    Layout& l = ctx.layout();
    const Wanted w = wanted(ctx.params());
    if (!w.active) return;
    const dep::Graph g = depGraph(l, w.players);
    const dep::Report r = dep::check(g);
    const std::vector<Finding> own = checkRules(l, g, r);
    std::ostringstream text;
    text << "dep (task 211): " << (r.ok ? "ok" : "FAILS") << ", " << g.size() << " nodes, " << g.edges().size() << " edges, " << r.acts.size() << " acts, critical path "
         << r.criticalSteps << " steps";
    if (r.criticalMinutes > 0.0f) text << ", about " << static_cast<int>(std::lround(r.criticalMinutes)) << " min";
    text << "\n";
    for (const dep::Problem& pr : r.problems)
        if (pr.severity == dep::Severity::Error) text << "  dep " << pr.code << ": " << pr.message << "\n";
    bool ok = r.ok;
    std::string why;
    for (const Finding& f : own) {
        text << f.rule << ": " << (f.ok ? "ok" : "FAILS") << (f.why.empty() ? "" : " - " + f.why) << "\n";
        if (!f.ok && ok) why = f.rule + ": " + f.why;
        ok = ok && f.ok;
    }
    if (!r.ok) {
        for (const dep::Problem& pr : r.problems)
            if (pr.severity == dep::Severity::Error) {
                why = "dep " + pr.code + ": " + pr.message;
                break;
            }
    }
    l.rulesReport += (l.rulesReport.empty() || l.rulesReport.back() == '\n' ? "" : "\n") + text.str();
    l.stats["dep-nodes"] = static_cast<double>(g.size());
    l.stats["dep-acts"] = static_cast<double>(r.acts.size());
    l.stats["dep-steps"] = r.criticalSteps;
    l.stats["dep-minutes"] = std::round(double(r.criticalMinutes) * 10.0) / 10.0;
    l.stats["dep-warnings"] = r.warnings();
    if (!ok) ctx.reject(why);
}

} // namespace

Stage missionStage() { return { "mission", "task 210: forks whose two arms each hold half the seal; a fortress's floors", runMission }; }
Stage puzzlesStage() { return { "puzzles", "task 210: sections as room clear conditions, the seal, the lure, rewards for dead ends, doors by rule", runPuzzles }; }
Stage populateStage() { return { "populate", "task 210: enemies, guard, boss and props by the rules; a fortress's heights and stairs", runPopulate }; }
Stage checkStage() { return { "check", "task 210: the dungeon as a khy::dep graph, checked with this book's rules; made again when it fails", runCheck }; }

// ---------------------------------------------------------------- the graph

dep::Graph depGraph(const Layout& l, int players) {
    dep::Graph g;
    g.name = "dungeon seed " + std::to_string(l.seed);
    if (players <= 0) {
        players = 1;
        for (const auto& [n, v] : l.params)
            if (n == "players") players = std::max(1, khy::toInt(v.c_str()));
    }
    g.players = std::clamp(players, 1, 8);
    if (l.width <= 0 || l.height <= 0 || l.startCell.x < 0) return g;
    // One region a connected open area between gates.
    std::vector<int> region(static_cast<size_t>(l.width) * static_cast<size_t>(l.height), -1);
    int regions = 0;
    std::vector<int> cells;
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            if (!open(l.at(x, y)) || isGate(l.at(x, y)) || region[idx(l, x, y)] >= 0) continue;
            std::deque<glm::ivec2> q{ { x, y } };
            region[idx(l, x, y)] = regions;
            int count = 0;
            while (!q.empty()) {
                const glm::ivec2 c = q.front();
                q.pop_front();
                ++count;
                for (const Dir& d : kDirs) {
                    const int nx = c.x + d.dx, ny = c.y + d.dy;
                    if (!open(l.at(nx, ny)) || isGate(l.at(nx, ny)) || region[idx(l, nx, ny)] >= 0) continue;
                    region[idx(l, nx, ny)] = regions;
                    q.push_back({ nx, ny });
                }
            }
            cells.push_back(count);
            ++regions;
        }
    const int startRegion = region[idx(l, l.startCell.x, l.startCell.y)];
    // How far each region is from the start, walking through every gate (to draw the ways forward).
    std::vector<int> regionDist(static_cast<size_t>(regions), 1 << 30);
    const std::vector<int> startDist = flood(l, l.startCell, [](int, int) { return false; });
    {
        const std::vector<int>& d = startDist;
        for (int y = 0; y < l.height; ++y)
            for (int x = 0; x < l.width; ++x) {
                const int r = region[idx(l, x, y)], dd = d[idx(l, x, y)];
                if (r >= 0 && dd >= 0) regionDist[static_cast<size_t>(r)] = std::min(regionDist[static_cast<size_t>(r)], dd);
            }
    }
    auto areaId = [&](int r) { return r == startRegion ? std::string("start") : "area" + std::to_string(r); };
    for (int r = 0; r < regions; ++r) {
        dep::Node n;
        n.id = areaId(r);
        n.kind = r == startRegion ? dep::NodeKind::Start : dep::NodeKind::Area;
        n.optional = true; // a place: fine when it only leads to a bonus
        // About the walk across it: cells ~ an area, a person walks 1.4 m/s.
        n.minutes = static_cast<float>(std::sqrt(static_cast<double>(cells[static_cast<size_t>(r)])) * double(l.cell) * 1.5 / 1.4 / 60.0);
        std::string label;
        for (int y = 0; y < l.height && label.empty(); ++y)
            for (int x = 0; x < l.width && label.empty(); ++x)
                if (region[idx(l, x, y)] == r && l.nodeAt(x, y) >= 0) label = "room " + std::to_string(l.nodeAt(x, y));
        n.label = label.empty() ? "corridor " + std::to_string(r) : label;
        n.room = label;
        g.addNode(n);
    }
    auto regionAt = [&](glm::ivec2 c) { return (c.x < 0 || c.y < 0 || c.x >= l.width || c.y >= l.height) ? -1 : region[idx(l, c.x, c.y)]; };
    auto markerAt = [&](int x, int y, const std::string& kind) -> const Marker* {
        for (const Marker& m : l.markers)
            if (m.kind == kind && cellOf(l, m.pos) == glm::ivec2(x, y)) return &m;
        return nullptr;
    };
    auto leads = [&](const std::string& from, const std::string& to, bool oneWay) {
        dep::Edge e;
        e.from = g.find(from);
        e.to = g.find(to);
        e.kind = dep::EdgeKind::LeadsTo;
        e.oneWay = oneWay;
        g.addEdge(e);
    };
    // Things in the regions: keys, bombs, seal halves, rewards, the conditions of rooms.
    std::map<int, std::vector<std::string>> keys; // level -> key ids
    std::vector<std::string> bombs, halves;
    std::map<int, std::string> condOf; // room node -> its condition's id
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            const char c = l.at(x, y);
            const int r = region[idx(l, x, y)];
            if (r < 0) continue;
            const std::string at = std::to_string(x) + "_" + std::to_string(y);
            dep::Node n;
            if (c == 'K') {
                const Marker* m = markerAt(x, y, "key");
                const int level = m ? std::max(1, m->level) : 1;
                n.id = "key" + std::to_string(level) + "@" + at;
                n.kind = dep::NodeKind::Key;
                n.label = "key " + std::to_string(level);
                n.minutes = 0.1f;
                keys[level].push_back(n.id);
            } else if (c == 'b' || c == 'f') {
                n.id = std::string(c == 'b' ? "bombs@" : "flower@") + at;
                n.kind = dep::NodeKind::Item;
                n.label = c == 'b' ? "bombs" : "bomb flower";
                n.refill = c == 'f';
                n.count = 2;
                n.optional = true;
                bombs.push_back(n.id);
            } else if (c == 'h') {
                const Marker* m = markerAt(x, y, "seal-half");
                n.id = "half" + std::to_string(m ? m->level : static_cast<int>(halves.size()) + 1);
                n.kind = dep::NodeKind::Item;
                n.label = "seal half " + std::to_string(m ? m->level : static_cast<int>(halves.size()) + 1);
                n.minutes = 0.2f;
                halves.push_back(n.id);
            } else if (c == 'C' || c == 'g') {
                n.id = std::string(c == 'C' ? "chest@" : "reward@") + at;
                n.kind = dep::NodeKind::Item;
                n.label = c == 'C' ? "chest" : "reward";
                n.optional = true;
                if (markerAt(x, y, "coop-chest")) {
                    // Opened by the co-op plates (below), never on the way.
                    n.label = "co-op chest";
                }
            } else {
                continue;
            }
            n.room = std::to_string(l.nodeAt(x, y));
            g.addNode(n);
            leads(areaId(r), n.id, true);
        }
    // Room clear conditions, guards and the co-op plates, from the markers.
    for (const Marker& m : l.markers) {
        const int r = regionAt(cellOf(l, m.pos));
        if (r < 0 || m.node < 0) continue;
        dep::Node n;
        const std::string room = std::to_string(m.node);
        const std::string kind = m.kind;
        if (kind == "slay-room") {
            n.id = "slay" + room;
            n.kind = dep::NodeKind::Slay;
            n.amount = m.level;
            n.label = "slay " + std::to_string(m.level) + " in room " + room;
            n.minutes = 0.6f * static_cast<float>(m.level); // a fight a foe, about
        } else if (kind == "puzzle-torch") {
            n.id = "torches" + room;
            if (g.find(n.id) >= 0) continue;
            n.kind = dep::NodeKind::Puzzle;
            n.label = "light every torch in room " + room;
            n.minutes = 2.0f;
        } else if (kind == "plate") {
            n.id = "button" + room;
            n.kind = dep::NodeKind::Button;
            n.label = "crate on the plate in room " + room;
            n.minutes = 1.5f;
        } else if (kind == "guard") {
            // The lure is done outside, at the window door: the region on its other side.
            int outside = -1;
            for (const Marker& d : l.markers)
                if (d.kind == "window-door" && d.node == m.node) {
                    const glm::ivec2 c = cellOf(l, d.pos);
                    for (const Dir& dd : kDirs) {
                        const int rr = regionAt({ c.x + dd.dx, c.y + dd.dy });
                        if (rr >= 0 && rr != r) outside = rr;
                    }
                }
            if (outside < 0) continue;
            n.id = "lure" + room;
            n.kind = dep::NodeKind::Puzzle;
            n.label = "lure the guard out of room " + room + " (a noise he can hear)";
            n.minutes = 2.5f;
            n.room = room;
            g.addNode(n);
            leads(areaId(outside), n.id, true);
            condOf[m.node] = n.id;
            continue;
        } else if (kind == "coop-plate") {
            n.id = "coop" + room;
            if (g.find(n.id) >= 0) continue;
            n.kind = dep::NodeKind::Button;
            n.label = "two plates at once in room " + room;
            n.minPlayers = 2;
            n.optional = true;
            n.room = room;
            g.addNode(n);
            leads(areaId(r), n.id, true);
            for (const Marker& c : l.markers)
                if (c.kind == "coop-chest" && c.node == m.node) {
                    const glm::ivec2 cc = cellOf(l, c.pos);
                    const int chest = g.find("chest@" + std::to_string(cc.x) + "_" + std::to_string(cc.y));
                    if (chest >= 0) g.addEdge(n.id, g.node(chest).id, dep::EdgeKind::Needs);
                }
            continue;
        } else {
            continue;
        }
        n.room = room;
        g.addNode(n);
        leads(areaId(r), n.id, true);
        condOf[m.node] = n.id;
    }
    // A side room's prize: its chest opens when the room is cleared.
    for (const Marker& m : l.markers) {
        if (m.kind != "prize") continue;
        const glm::ivec2 c = cellOf(l, m.pos);
        auto it = condOf.find(m.node);
        if (it != condOf.end() && g.find("chest@" + std::to_string(c.x) + "_" + std::to_string(c.y)) >= 0)
            g.addEdge(it->second, "chest@" + std::to_string(c.x) + "_" + std::to_string(c.y), dep::EdgeKind::Needs);
    }
    // A bomb: any bombs or flower.
    if (!bombs.empty()) {
        dep::Node any;
        any.id = "bomb";
        any.kind = dep::NodeKind::Or;
        any.label = "a bomb";
        any.optional = true;
        g.addNode(any);
        for (const std::string& b : bombs) g.addEdge(b, "bomb", dep::EdgeKind::Needs);
    }
    // Gates: a lock between the regions on its sides, with what opens it.
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            const char c = l.at(x, y);
            if (!isGate(c)) continue;
            std::set<int> sides;
            for (const Dir& d : kDirs) {
                const int r = regionAt({ x + d.dx, y + d.dy });
                if (r >= 0) sides.insert(r);
            }
            dep::Node n;
            n.id = "gate@" + std::to_string(x) + "_" + std::to_string(y);
            n.kind = dep::NodeKind::Lock;
            n.optional = true;
            n.minutes = 0.1f;
            n.room = std::to_string(l.nodeAt(x, y));
            std::vector<std::pair<std::string, dep::EdgeKind>> needs;
            if (c >= '1' && c <= '9') {
                n.label = "door " + std::string(1, c);
                for (const std::string& k : keys[c - '0']) needs.push_back({ k, dep::EdgeKind::Unlocks });
                if (keys[c - '0'].empty()) needs.push_back({ "", dep::EdgeKind::Unlocks });
            } else if (c == '=' || c == '$') {
                n.label = c == '=' ? "cracked wall" : "hidden wall";
                needs.push_back({ bombs.empty() ? "" : "bomb", dep::EdgeKind::Needs });
            } else if (c == '%') {
                n.label = "outside gate";
                needs.push_back({ "", dep::EdgeKind::Needs });
            } else if (c == '&') {
                n.label = "sealed door";
                for (const std::string& h : halves) needs.push_back({ h, dep::EdgeKind::Needs });
            } else if (c == '!' || c == 'w') {
                int room = -1;
                for (const Marker& m : l.markers)
                    if ((m.kind == "bars" || m.kind == "window-door") && cellOf(l, m.pos) == glm::ivec2(x, y)) room = m.node;
                n.label = c == '!' ? "bars of room " + std::to_string(room) : "window door of room " + std::to_string(room);
                auto it = condOf.find(room);
                needs.push_back({ it == condOf.end() ? "" : it->second, dep::EdgeKind::Needs });
            }
            g.addNode(n);
            for (const auto& [from, kind] : needs) {
                if (from.empty()) {
                    // Nothing opens it: a missing node the check names ("lock-no-key" / never reached).
                    dep::Node none;
                    none.id = "nothing-opens@" + std::to_string(x) + "_" + std::to_string(y);
                    none.kind = dep::NodeKind::Item;
                    none.label = "what opens the " + n.label + " (nothing in the dungeon)";
                    none.optional = true;
                    g.addNode(none);
                    dep::Node gate;
                    gate.id = none.id + "!";
                    gate.kind = dep::NodeKind::Event;
                    gate.optional = true;
                    g.addNode(gate);
                    g.addEdge(gate.id, none.id, dep::EdgeKind::Needs);
                    g.addEdge(none.id, gate.id, dep::EdgeKind::Needs); // a loop nothing starts: never reached
                    g.addEdge(none.id, n.id, kind);
                    continue;
                }
                g.addEdge(from, n.id, kind);
            }
            // Drawn from the side nearer the start to the gate, and on to the far sides (two-way:
            // the back way is never a requirement), so dep's "helps" and critical path follow the way.
            // A side nearer the start than the gate leads to it; the others are where it leads.
            const int gateDist = startDist[idx(l, x, y)] < 0 ? (1 << 30) : startDist[idx(l, x, y)];
            for (int r : sides) {
                if (regionDist[static_cast<size_t>(r)] < gateDist) leads(areaId(r), n.id, false);
                else leads(n.id, areaId(r), false);
            }
        }
    // Two gates side by side (bars right before a locked door): one leads to the other, from the
    // one nearer the start.
    {
        const std::vector<int> d = flood(l, l.startCell, [](int, int) { return false; });
        for (int y = 0; y < l.height; ++y)
            for (int x = 0; x < l.width; ++x) {
                if (!isGate(l.at(x, y))) continue;
                for (const Dir& dd : { Dir{ 1, 0 }, Dir{ 0, 1 } }) {
                    const int nx = x + dd.dx, ny = y + dd.dy;
                    if (!isGate(l.at(nx, ny))) continue;
                    const std::string a = "gate@" + std::to_string(x) + "_" + std::to_string(y), b = "gate@" + std::to_string(nx) + "_" + std::to_string(ny);
                    if (g.find(a) < 0 || g.find(b) < 0) continue;
                    const bool aFirst = d[idx(l, x, y)] <= d[idx(l, nx, ny)];
                    leads(aFirst ? a : b, aFirst ? b : a, false);
                }
            }
    }
    // The goal: the boss slain (or the treasure taken) in the end's region.
    const int endRegion = regionAt(l.endCell);
    bool treasure = false;
    for (const Node& n : l.nodes)
        if (std::find(n.tags.begin(), n.tags.end(), "treasure") != n.tags.end()) treasure = true;
    if (endRegion >= 0) {
        dep::Node b;
        b.id = treasure ? "treasure" : "boss";
        b.kind = treasure ? dep::NodeKind::Item : dep::NodeKind::Slay;
        b.amount = 1;
        b.label = treasure ? "the treasure" : "the boss";
        b.minutes = treasure ? 0.5f : 5.0f;
        g.addNode(b);
        leads(areaId(endRegion), b.id, true);
        dep::Node end;
        end.id = "end";
        end.kind = dep::NodeKind::Goal;
        end.label = treasure ? "take the treasure" : "slay the boss";
        g.addNode(end);
        g.addEdge(b.id, "end", dep::EdgeKind::Needs);
        g.goalId = "end";
    }
    return g;
}

std::vector<Finding> checkRules(const Layout& l, const dep::Graph& g, const dep::Report& r) {
    std::vector<Finding> out;
    // no-bare-dead-end: a room with one way in, or a corridor that stops, holds something (a reward,
    // a key, bombs, a half, a chest) or has a hidden wall beside it.
    {
        Finding f{ "no-bare-dead-end", true, "" };
        int bare = 0;
        std::string first;
        auto holds = [&](char c) { return std::string("KbfhCgipqP").find(c) != std::string::npos; };
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const Node& n = l.nodes[i];
            if (n.kind == "entrance" || n.kind == "boss" || waysOut(l, static_cast<int>(i)) != 1) continue;
            bool ok = false;
            for (const glm::ivec2& c : roomCells(l, static_cast<int>(i))) {
                ok = ok || holds(l.at(c.x, c.y));
                for (const Dir& d : kDirs) ok = ok || l.at(c.x + d.dx, c.y + d.dy) == '$';
            }
            // A room whose ways in are gated by its own condition is a section, not a dead end.
            for (const std::string& t : n.tags) ok = ok || t.rfind("section:", 0) == 0;
            if (!ok) {
                ++bare;
                if (first.empty()) first = "room " + std::to_string(i);
            }
        }
        for (int y = 0; y < l.height; ++y)
            for (int x = 0; x < l.width; ++x) {
                const char c = l.at(x, y);
                if (!open(c) || isGate(c) || l.nodeAt(x, y) >= 0 || glm::ivec2(x, y) == l.startCell) continue;
                int ways = 0;
                bool niche = false;
                for (const Dir& d : kDirs) {
                    const char o = l.at(x + d.dx, y + d.dy);
                    ways += open(o) ? 1 : 0;
                    niche = niche || o == '$';
                }
                if (ways != 1 || holds(c) || niche) continue;
                // A niche's own chest cell (behind the hidden wall) is one way in by design.
                ++bare;
                if (first.empty()) first = "the corridor end at (" + std::to_string(x) + ", " + std::to_string(y) + ")";
            }
        f.ok = bare == 0;
        if (!f.ok) f.why = std::to_string(bare) + " dead end(s) with nothing in them, the first " + first;
        out.push_back(f);
    }
    // sections-in-order: the room clear conditions can be done in the order they were planned
    // (dep's earliest layer never goes down along the plan).
    {
        Finding f{ "sections-in-order", true, "" };
        std::vector<std::pair<int, int>> planned; // order, layer
        for (const Marker& m : l.markers) {
            if (m.kind != "section" || m.node < 0) continue;
            for (const char* p : { "slay", "torches", "button", "lure" }) {
                const int i = g.find(std::string(p) + std::to_string(m.node));
                if (i >= 0 && r.required.size() > static_cast<size_t>(i) && r.required[static_cast<size_t>(i)]) planned.push_back({ m.level, r.layer[static_cast<size_t>(i)] });
            }
        }
        std::sort(planned.begin(), planned.end());
        for (size_t i = 1; i < planned.size(); ++i)
            if (planned[i].second < planned[i - 1].second) {
                f.ok = false;
                f.why = "section " + std::to_string(planned[i].first) + " can be done before section " + std::to_string(planned[i - 1].first);
                break;
            }
        if (f.ok) f.why = std::to_string(planned.size()) + " required section(s) in order";
        out.push_back(f);
    }
    // boss-sealed: with seal halves, the end can't be walked to without the sealed door.
    {
        Finding f{ "boss-sealed", true, "" };
        bool sealed = false;
        for (const std::string& row : l.rows) sealed = sealed || row.find('&') != std::string::npos;
        if (sealed) {
            const std::vector<int> d = flood(l, l.startCell, [&](int x, int y) { return l.at(x, y) == '&'; });
            f.ok = d[idx(l, l.endCell.x, l.endCell.y)] < 0;
            if (!f.ok) f.why = "a way round the sealed door reaches the end";
        } else {
            f.why = "no seal";
        }
        out.push_back(f);
    }
    // sections-on-the-way: most sections are on the way (a room you must clear), at most one in four a bonus.
    {
        Finding f{ "sections-on-the-way", true, "" };
        auto stat = [&](const char* k) { auto it = l.stats.find(k); return it == l.stats.end() ? 0 : static_cast<int>(it->second); };
        const int req = stat("sections-required"), bonus = stat("sections-bonus");
        f.ok = bonus <= (req + bonus) / 4;
        f.why = std::to_string(req) + " on the way, " + std::to_string(bonus) + " bonus";
        out.push_back(f);
    }
    // tier-size: the rooms the tier asks for (players included).
    {
        Finding f{ "tier-size", true, "" };
        std::string tier, playersText = "1";
        for (const auto& [n, v] : l.params) {
            if (n == "tier") tier = v;
            if (n == "players") playersText = v;
        }
        if (const Tier* t = findTier(tier)) {
            const int players = std::max(1, khy::toInt(playersText.c_str()));
            Tier lo = *t;
            lo.roomsMax = t->roomsMin;
            const int least = players == 1 ? t->roomsMin : roomsFor(lo, players);
            const int rooms = static_cast<int>(l.nodes.size());
            f.ok = rooms >= least;
            f.why = std::to_string(rooms) + " rooms (" + t->name + " for " + std::to_string(players) + ": at least " + std::to_string(least) + ")";
        } else {
            f.why = "custom";
        }
        out.push_back(f);
    }
    return out;
}

} // namespace khy::gen::rules
