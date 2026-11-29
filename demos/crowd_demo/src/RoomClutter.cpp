#include "RoomClutter.h"
#include "khy/Index.h"

#include "TownKit.h"

#include "khy/Wfc.h"
#include "khy/WfcModels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace khy_crowd {

namespace {

constexpr int kEmpty = 0, kBlocked = 1;

struct Box {
    glm::vec2 lo, hi;
};
bool overlaps(const Box& a, const Box& b) { return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y; }
Box footprint(glm::vec2 at, glm::vec2 facing, glm::vec2 size) {
    const glm::vec2 half = std::fabs(facing.y) > 0.5f ? size * 0.5f : glm::vec2(size.y, size.x) * 0.5f;
    return { at - half, at + half };
}

} // namespace

std::vector<Scattered> wfcScatter(const ScatterGrid& grid, const std::vector<ClutterRule>& items, float emptyWeight, int maxTotal, uint64_t seed, std::string* failure) {
    std::vector<Scattered> out;
    const int n = grid.width * grid.height;
    if (n <= 0 || items.empty() || maxTotal <= 0) return out;
    using namespace khy::wfc;
    const int tiles = 2 + static_cast<int>(items.size());
    Topology topo = Topology::square(grid.width, grid.height);
    Rules rules(tiles, topo.dirCount());
    for (int d = 0; d < topo.dirCount(); ++d)
        for (int a = 0; a < tiles; ++a) {
            // Anything beside an empty or a blocked cell; a thing never beside another thing.
            rules.allow(a, d, kEmpty);
            rules.allow(a, d, kBlocked);
        }
    rules.setWeight(kEmpty, std::max(0.01, static_cast<double>(emptyWeight)));
    rules.setWeight(kBlocked, 1.0);
    rules.setName(kEmpty, "empty");
    rules.setName(kBlocked, "blocked");
    for (size_t k = 0; k < items.size(); ++k) {
        rules.setWeight(2 + static_cast<int>(k), std::max(0.001, static_cast<double>(items[k].weight)));
        rules.setName(2 + static_cast<int>(k), items[k].model);
    }
    Options opt;
    opt.seed = seed;
    opt.maxTries = 3;
    Solver solver(topo, rules, opt);
    std::vector<int> allThings;
    for (int i = 0; i < n; ++i) {
        if (!grid.usable[static_cast<size_t>(i)]) {
            solver.fix(i, kBlocked);
            continue;
        }
        std::vector<int> may{ kEmpty };
        for (size_t k = 0; k < items.size(); ++k) {
            const ClutterSpot s = items[k].spot;
            const bool ok = s == ClutterSpot::Floor || (s == ClutterSpot::Wall && grid.wall[static_cast<size_t>(i)]) ||
                            (s == ClutterSpot::Corner && grid.corner[static_cast<size_t>(i)]);
            if (ok) may.push_back(2 + static_cast<int>(k));
        }
        solver.restrict(i, may);
    }
    for (size_t k = 0; k < items.size(); ++k) {
        allThings.push_back(2 + static_cast<int>(k));
        solver.addConstraint(std::make_shared<CountConstraint>(std::vector<int>{ 2 + static_cast<int>(k) }, 0, std::max(0, items[k].max)));
    }
    solver.addConstraint(std::make_shared<CountConstraint>(allThings, 0, maxTotal));
    if (solver.run() != Status::Done) {
        if (failure) *failure = solver.failure();
        return out;
    }
    const std::vector<int> r = solver.result();
    for (int i = 0; i < n; ++i) {
        const int t = r[static_cast<size_t>(i)];
        if (t < 2) continue;
        out.push_back({ t - 2, grid.centre(i), grid.inward[static_cast<size_t>(i)], grid.away[static_cast<size_t>(i)] });
    }
    return out;
}

ScatterGrid roomScatterGrid(const StoreyPlan& plan, int roomIndex, const std::vector<PlanFurniture>& taken, const InteriorRules& rules, float cell) {
    ScatterGrid g;
    if (roomIndex < 0 || roomIndex >= static_cast<int>(plan.rooms.size())) return g;
    const PlanRoom& room = plan.rooms[static_cast<size_t>(roomIndex)];
    if (room.cells.empty()) return g;
    const float M = kKitModule;
    glm::ivec2 lo = room.cells[0], hi = room.cells[0];
    for (const glm::ivec2 c : room.cells) {
        lo = glm::min(lo, c);
        hi = glm::max(hi, c);
    }
    const int per = std::max(1, static_cast<int>(std::lround(M / cell)));
    g.cell = M / static_cast<float>(per);
    g.origin = glm::vec2(lo) * M;
    g.width = (hi.x - lo.x + 1) * per;
    g.height = (hi.y - lo.y + 1) * per;
    const size_t n = khy::toIndex(g.width * g.height);
    g.usable.assign(n, 0);
    g.wall.assign(n, 0);
    g.corner.assign(n, 0);
    g.inward.assign(n, glm::vec2(0.0f, 1.0f));
    g.away.assign(n, glm::vec2(0.0f));
    // What is not free: the furniture (with the room it needs in front), the doorways' ways through,
    // the open sides of the stair.
    std::vector<Box> blocked;
    for (const PlanFurniture& f : taken) {
        const Box b = footprint(f.at, f.facing, f.size);
        // A thing beside it may be moved off its wall by up to a fifth of a metre (clutterRoom).
        blocked.push_back({ b.lo - glm::vec2(0.2f), b.hi + glm::vec2(0.2f) });
        // Its front: a person's room to use it (rugs are walked on, they block nothing).
        if (f.model.find("Rug") == std::string::npos) blocked.push_back(footprint(f.at + f.facing * (0.5f * f.size.y + 0.35f), f.facing, { f.size.x, 0.7f }));
    }
    auto way = [&](const PlanWall& w) {
        const glm::vec2 mid = glm::vec2(w.cell) * M + glm::vec2(0.5f * M) + glm::vec2(w.dir) * (0.5f * M);
        const glm::vec2 along(std::fabs(static_cast<float>(w.dir.y)), std::fabs(static_cast<float>(w.dir.x)));
        const glm::vec2 across(std::fabs(static_cast<float>(w.dir.x)), std::fabs(static_cast<float>(w.dir.y)));
        const glm::vec2 half = along * (w.open ? 0.5f * M : rules.doorAlong + 0.1f) + across * (rules.doorDepth + 0.1f);
        blocked.push_back({ mid - half, mid + half });
    };
    for (const PlanWall& w : plan.walls)
        if (w.door || w.open) way(w);
    for (const PlanWall& w : plan.outerDoors) way(w);
    auto wallOn = [&](glm::ivec2 c, glm::ivec2 d) {
        // A wall of this room on the edge (not a doorway, not open): another room or the outside beyond.
        if (std::find(room.cells.begin(), room.cells.end(), c + d) != room.cells.end()) return false;
        for (const PlanWall& w : plan.walls)
            if ((w.cell == c && w.dir == d) || (w.cell == c + d && w.dir == -d)) return !w.door && !w.open;
        for (const PlanWall& w : plan.outerDoors)
            if ((w.cell == c && w.dir == d) || (w.cell == c + d && w.dir == -d)) return false;
        return true;
    };
    constexpr std::array<glm::ivec2, 4> kDirs{ { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } } };
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x) {
            const size_t i = khy::toIndex(x + y * g.width);
            const glm::ivec2 kc = lo + glm::ivec2(x / per, y / per);
            if (std::find(room.cells.begin(), room.cells.end(), kc) == room.cells.end()) continue;
            const Box b{ g.origin + glm::vec2(static_cast<float>(x), static_cast<float>(y)) * g.cell,
                         g.origin + glm::vec2(static_cast<float>(x + 1), static_cast<float>(y + 1)) * g.cell };
            bool free = true;
            for (const Box& k : blocked) free = free && !overlaps(b, k);
            if (!free) continue;
            g.usable[i] = 1;
            // Along a wall: the cell's edge on the kit cell's edge, with a wall there.
            const glm::ivec2 sub(x % per, y % per);
            int walls = 0;
            glm::vec2 in(0.0f);
            for (const glm::ivec2 d : kDirs) {
                const bool atEdge = (d.x > 0 && sub.x == per - 1) || (d.x < 0 && sub.x == 0) || (d.y > 0 && sub.y == per - 1) || (d.y < 0 && sub.y == 0);
                if (atEdge && wallOn(kc, d)) {
                    ++walls;
                    in -= glm::vec2(d);
                }
            }
            if (walls > 0) {
                g.wall[i] = 1;
                g.away[i] = in;
                g.inward[i] = glm::length(in) > 0.0f ? glm::normalize(in) : glm::vec2(0.0f, 1.0f);
                if (std::fabs(g.inward[i].x) > 0.1f && std::fabs(g.inward[i].y) > 0.1f) {
                    g.corner[i] = 1;
                    g.inward[i] = std::fabs(g.inward[i].x) >= std::fabs(g.inward[i].y) ? glm::vec2(glm::sign(g.inward[i].x), 0.0f) : glm::vec2(0.0f, glm::sign(g.inward[i].y));
                }
            }
        }
    return g;
}

std::vector<PlanFurniture> clutterRoom(const StoreyPlan& plan, int roomIndex, const std::vector<PlanFurniture>& placed, const InteriorRules& rules, uint64_t seed,
                                       std::string* failure) {
    std::vector<PlanFurniture> out;
    if (roomIndex < 0 || roomIndex >= static_cast<int>(plan.rooms.size())) return out;
    const RoomRule* rule = rules.ruleFor(plan.rooms[static_cast<size_t>(roomIndex)].kind);
    if (!rule || rule->clutter.empty()) return out;
    const ScatterGrid g = roomScatterGrid(plan, roomIndex, placed, rules);
    // A room's share: about one thing a kit cell, at most six.
    const int maxTotal = std::clamp(static_cast<int>(plan.rooms[static_cast<size_t>(roomIndex)].cells.size()), 1, 6);
    for (const Scattered& s : wfcScatter(g, rule->clutter, rule->emptyWeight, maxTotal, seed, failure)) {
        const ClutterRule& c = rule->clutter[static_cast<size_t>(s.item)];
        PlanFurniture f;
        f.model = c.model;
        f.facing = s.facing;
        f.size = glm::min(c.size, glm::vec2(g.cell - 0.02f));
        // Its back a wall's half thickness and a gap off the wall line (the cell's middle is a quarter
        // of a cell from it): moved in that much, into the free cell in front.
        f.at = s.at;
        // A corner's thing off both walls (its footprint is square enough for either way).
        const float off = std::max(0.0f, kKitWallHalf + rules.wallGap + 0.5f * std::max(f.size.x, f.size.y) - 0.5f * g.cell);
        f.at += s.away * off;
        f.room = roomIndex;
        out.push_back(f);
    }
    return out;
}

} // namespace khy_crowd
