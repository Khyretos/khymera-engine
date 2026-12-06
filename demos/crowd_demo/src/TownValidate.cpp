#include <numeric>
#include "TownValidate.h"

#include "khy/RuleBook.h"
#include "khy/Index.h"

#include "TownRules.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

namespace khy_crowd {

namespace {

constexpr std::array<glm::ivec2, 4> kDirs{ { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } } };

bool contains(const std::vector<glm::ivec2>& v, glm::ivec2 c) { return std::find(v.begin(), v.end(), c) != v.end(); }
std::string cellText(glm::ivec2 c) { return "(" + std::to_string(c.x) + ", " + std::to_string(c.y) + ")"; }
std::string dirText(glm::ivec2 n) { return n.y > 0 ? "+z" : n.y < 0 ? "-z" : n.x > 0 ? "+x" : "-x"; }

bool isOutsideWall(KitRole r) {
    return r == KitRole::Wall || r == KitRole::WallWindow || r == KitRole::WallWindowWide || r == KitRole::WallDoor || r == KitRole::ShopGlass ||
           r == KitRole::ShopGlassDoor;
}

// The plan's own frame back from the town's (kitToWorld turned round).
struct Local {
    glm::vec3 origin, x, z;
    float yaw;
    explicit Local(const KitPlan& plan)
        : origin(kitToWorld(plan, glm::vec3(0.0f))), x(kitToWorld(plan, { 1.0f, 0.0f, 0.0f }) - origin), z(kitToWorld(plan, { 0.0f, 0.0f, 1.0f }) - origin),
          yaw(plan.yaw) {}
    glm::vec2 at(glm::vec3 world) const {
        const glm::vec3 d = world - origin;
        return { glm::dot(d, x), glm::dot(d, z) };
    }
    // The direction a wall piece faces out, from its yaw (+z turned to (sin yaw, cos yaw)).
    glm::ivec2 facing(float pieceYaw) const {
        const float a = glm::radians(pieceYaw - yaw);
        return { static_cast<int>(std::lround(std::sin(a))), static_cast<int>(std::lround(std::cos(a))) };
    }
};

glm::ivec2 cornerCell(glm::vec2 local) {
    return { static_cast<int>(std::lround(local.x / kKitModule)), static_cast<int>(std::lround(local.y / kKitModule)) };
}

// The cell whose edge `n` a wall piece at `pivot` stands on (kitWallPivot turned round).
glm::ivec2 wallCell(glm::vec2 pivot, glm::ivec2 n) {
    const glm::ivec2 p = cornerCell(pivot);
    if (n.y > 0) return { p.x, p.y - 1 };
    if (n.y < 0) return { p.x - 1, p.y };
    if (n.x > 0) return { p.x - 1, p.y - 1 };
    return p;
}

using CellKey = std::tuple<int, int, int, int>;           // unit, storey, i, j
using EdgeKey = std::tuple<int, int, int, int, int, int>; // unit, storey, i, j, nx, ny

struct Box {
    glm::vec2 lo, hi;
};
bool overlaps(const Box& a, const Box& b, float slack) {
    return a.lo.x < b.hi.x - slack && b.lo.x < a.hi.x - slack && a.lo.y < b.hi.y - slack && b.lo.y < a.hi.y - slack;
}
Box footprint(glm::vec2 at, glm::vec2 facing, glm::vec2 size) {
    const glm::vec2 half = std::fabs(facing.y) > 0.5f ? size * 0.5f : glm::vec2(size.y, size.x) * 0.5f;
    return { at - half, at + half };
}
// A doorway's way through, both sides of its edge; an open edge (a stair's side) its whole width.
Box wayThrough(const PlanWall& w, const InteriorRules& rules) {
    const float M = kKitModule;
    const glm::vec2 mid = glm::vec2(w.cell) * M + glm::vec2(0.5f * M) + glm::vec2(w.dir) * (0.5f * M);
    const glm::vec2 along(std::fabs(static_cast<float>(w.dir.y)), std::fabs(static_cast<float>(w.dir.x)));
    const glm::vec2 across(std::fabs(static_cast<float>(w.dir.x)), std::fabs(static_cast<float>(w.dir.y)));
    const float alongHalf = w.open ? 0.5f * M - kKitWallHalf : rules.doorAlong;
    const glm::vec2 half = along * alongHalf + across * rules.doorDepth;
    return { mid - half, mid + half };
}

} // namespace

std::string describe(const TownProblem& p) {
    return "unit " + std::to_string(p.unit) + " storey " + std::to_string(p.storey) + ": " + p.check + ": " + p.detail;
}

std::vector<TownProblem> validateKit(const KitPlan& plan, const KitBuilt& built, int firstUnit) {
    std::vector<TownProblem> out;
    const Local local(plan);
    std::map<CellKey, std::set<KitRole>> cells;
    std::map<EdgeKey, KitRole> edges;
    std::set<int> gables;
    for (const KitPiece& p : built.pieces) {
        const int u = p.unit - firstUnit;
        const glm::vec2 at = local.at(p.pos);
        if (p.role == KitRole::GableRoof) gables.insert(u);
        if (p.role == KitRole::Floor || p.role == KitRole::Ceiling || p.role == KitRole::Roof || p.role == KitRole::Stair) {
            const glm::ivec2 c = cornerCell(at);
            cells[{ u, p.storey, c.x, c.y }].insert(p.role);
        } else if (isOutsideWall(p.role)) {
            const glm::ivec2 n = local.facing(p.yaw);
            const glm::ivec2 c = wallCell(at, n);
            edges[{ u, p.storey, c.x, c.y, n.x, n.y }] = p.role;
        }
    }
    auto has = [&](int u, int s, glm::ivec2 c, KitRole r) {
        const auto it = cells.find({ u, s, c.x, c.y });
        return it != cells.end() && it->second.count(r) > 0;
    };
    auto add = [&](const char* check, int u, int s, std::string detail) { out.push_back({ check, std::move(detail), u, s }); };
    std::vector<std::vector<std::vector<glm::ivec2>>> built_(plan.units.size());
    for (size_t u = 0; u < plan.units.size(); ++u)
        for (int s = 0; s < plan.units[u].storeys; ++s) built_[u].push_back(kitStoreyCells(plan.units[u], s));
    auto ownerAt = [&](glm::ivec2 c, int s) {
        for (size_t v = 0; v < plan.units.size(); ++v)
            if (s < static_cast<int>(built_[v].size()) && contains(built_[v][static_cast<size_t>(s)], c)) return static_cast<int>(v);
        return -1;
    };
    for (size_t uu = 0; uu < plan.units.size(); ++uu) {
        const int u = static_cast<int>(uu);
        const KitUnit& k = plan.units[uu];
        const bool house = k.use == KitUse::House;
        if (house && !gables.count(u)) add("roof", u, k.storeys - 1, "the house has no pitched roof");
        for (int s = 0; s < k.storeys; ++s) {
            for (const glm::ivec2 c : built_[uu][static_cast<size_t>(s)]) {
                const bool lift = k.elevatorCell == c;
                const bool stair = k.stairCell == c || lift; // a lift's shaft has its floor at the foot only, as a stair
                const bool top = s + 1 >= k.storeys || !contains(built_[uu][khy::toIndex(s + 1)], c);
                if ((!stair || s == 0) && !has(u, s, c, KitRole::Floor)) add("floor", u, s, "cell " + cellText(c) + " has no floor");
                if (lift && s == 0) {
                    const glm::ivec2 door = c + k.elevatorOpen;
                    for (int t = 0; t < k.storeys; ++t)
                        if (!contains(built_[uu][static_cast<size_t>(t)], c) || !contains(built_[uu][static_cast<size_t>(t)], door))
                            add("lift", u, t, "the lift in " + cellText(c) + " or its landing " + cellText(door) + " is not built on this storey");
                }
                if (top && !house && !has(u, s, c, KitRole::Roof)) add("roof", u, s, "cell " + cellText(c) + " is the top and has no roof");
                if (stair && !lift && !top) {
                    if (!has(u, s, c, KitRole::Stair)) add("stair", u, s, "stair cell " + cellText(c) + " has no flight");
                    const glm::ivec2 foot = c + k.stairOpen;
                    if (!contains(built_[uu][static_cast<size_t>(s)], foot)) add("stair open", u, s, "the stair opens onto " + cellText(foot) + ", outside the storey");
                    if (!contains(built_[uu][khy::toIndex(s + 1)], foot)) add("stair open", u, s + 1, "the stair arrives at " + cellText(foot) + ", outside the storey");
                }
                for (const glm::ivec2 n : kDirs) {
                    const glm::ivec2 e = c + n;
                    if (contains(built_[uu][static_cast<size_t>(s)], e)) continue;
                    const int v = ownerAt(e, s);
                    const auto it = v >= 0 && v < u ? edges.find({ v, s, e.x, e.y, -n.x, -n.y }) : edges.find({ u, s, c.x, c.y, n.x, n.y });
                    if (it == edges.end()) {
                        add("outside wall", u, s, "cell " + cellText(c) + " has no wall on its " + dirText(n) + " side");
                        continue;
                    }
                    if (stair && v < 0 && it->second != KitRole::Wall && it->second != KitRole::WallDoor && it->second != KitRole::ShopGlassDoor)
                        add("stair window", u, s, "stair cell " + cellText(c) + " has a " + std::string(kitRoleName(it->second)) + " on its " + dirText(n) + " side");
                }
            }
        }
    }
    return out;
}

std::vector<TownProblem> validatePlan(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys) {
    std::vector<TownProblem> out;
    const KitUnit& k = plan.units[unit];
    const int u = static_cast<int>(unit);
    auto add = [&](const char* check, int s, std::string detail) { out.push_back({ check, std::move(detail), u, s }); };
    for (size_t ss = 0; ss < storeys.size(); ++ss) {
        const int s = static_cast<int>(ss);
        const StoreyPlan& sp = storeys[ss];
        if (sp.rooms.empty()) continue;
        const std::vector<glm::ivec2> cells = kitStoreyCells(k, s);
        std::map<std::pair<int, int>, int> seen;
        for (const PlanRoom& r : sp.rooms)
            for (const glm::ivec2 c : r.cells) {
                if (!contains(cells, c)) add("room cell", s, std::string(roomKindName(r.kind)) + " cell " + cellText(c) + " is not built on this storey");
                ++seen[{ c.x, c.y }];
            }
        for (const glm::ivec2 c : cells) {
            const int n = seen.count({ c.x, c.y }) ? seen[{ c.x, c.y }] : 0;
            if (n != 1) add("room cell", s, "cell " + cellText(c) + " is in " + std::to_string(n) + " rooms");
        }
        if (!planConnected(sp)) add("reach", s, "a room can't be reached from the entrance");
        auto wallOn = [&](glm::ivec2 c, glm::ivec2 n) -> const PlanWall* {
            for (const PlanWall& w : sp.walls)
                if ((w.cell == c && w.dir == n) || (w.cell == c + n && w.dir == -n)) return &w;
            return nullptr;
        };
        for (const PlanWall& w : sp.walls) {
            const int a = sp.roomAt(w.cell), b = sp.roomAt(w.cell + w.dir);
            if (a < 0 || b < 0 || a == b) add("door", s, "an inside wall at " + cellText(w.cell) + " " + dirText(w.dir) + " is not between two rooms");
        }
        for (const glm::ivec2 c : cells)
            for (const glm::ivec2 n : kDirs) {
                const int a = sp.roomAt(c), b = sp.roomAt(c + n);
                if (a >= 0 && b >= 0 && a != b && !wallOn(c, n))
                    add("inside wall", s, "no wall between " + std::string(roomKindName(sp.rooms[static_cast<size_t>(a)].kind)) + " and " +
                                              roomKindName(sp.rooms[static_cast<size_t>(b)].kind) + " at " + cellText(c) + " " + dirText(n));
            }
        if (k.stairCell.x < 0) continue;
        const int stairRoom = sp.roomAt(k.stairCell);
        if (stairRoom < 0 || sp.rooms[static_cast<size_t>(stairRoom)].kind != RoomKind::Stair) {
            add("stair", s, "cell " + cellText(k.stairCell) + " is not the stair");
            continue;
        }
        const PlanWall* open = wallOn(k.stairCell, k.stairOpen);
        if (!open || !open->open) add("stair open", s, "the stair's open side " + dirText(k.stairOpen) + " has a wall or a doorway");
        const int onto = sp.roomAt(k.stairCell + k.stairOpen);
        if (onto < 0 || sp.rooms[static_cast<size_t>(onto)].kind == RoomKind::Stair) add("stair open", s, "the stair opens onto no room");
        for (const glm::ivec2 n : kDirs) {
            if (n == k.stairOpen) continue;
            const PlanWall* w = wallOn(k.stairCell, n);
            if (w && (w->door || w->open)) add("stair wall", s, "a doorway beside the flight, " + dirText(n));
        }
    }
    return out;
}

std::vector<TownProblem> validateFurniture(const KitPlan& plan, size_t unit, int storey, const StoreyPlan& sp, const std::vector<PlanFurniture>& items,
                                           const InteriorRules& rules) {
    std::vector<TownProblem> out;
    const glm::ivec2 stair = plan.units[unit].stairCell;
    const int u = static_cast<int>(unit);
    auto add = [&](const char* check, std::string detail) { out.push_back({ check, std::move(detail), u, storey }); };
    std::vector<Box> ways;
    for (const PlanWall& w : sp.walls)
        if (w.door || w.open) ways.push_back(wayThrough(w, rules));
    for (const PlanWall& w : sp.outerDoors) ways.push_back(wayThrough(w, rules));
    // A shop's own goods are another rule's (Interiors.h), not these.
    std::vector<Box> placed;
    constexpr float kSlack = 0.005f;
    for (const PlanFurniture& f : items) {
        const bool rug = f.model.find("Rug") != std::string::npos; // on the floor: walked over
        const Box b = footprint(f.at, f.facing, f.size);
        if (f.room < 0 || f.room >= static_cast<int>(sp.rooms.size())) {
            add("furniture room", f.model + " has no room");
            continue;
        }
        const PlanRoom& room = sp.rooms[static_cast<size_t>(f.room)];
        if (!footprintInRoom(room, f.at, f.facing, f.size, kKitWallHalf - 0.01f))
            add("furniture outside", f.model + " at " + cellText(glm::ivec2(glm::floor(f.at / kKitModule))) + " reaches past its " + roomKindName(room.kind) + "'s walls");
        const Box stairBox{ glm::vec2(stair) * kKitModule, glm::vec2(stair + 1) * kKitModule };
        if (room.kind == RoomKind::Stair || (stair.x >= 0 && overlaps(b, stairBox, kSlack))) add("furniture in stair", f.model + " stands in the stair");
        if (rug) continue;
        for (const Box& w : ways)
            if (overlaps(b, w, kSlack)) {
                add("furniture in doorway", f.model + " in " + roomKindName(room.kind) + " stands in a doorway's way through");
                break;
            }
        for (const Box& p : placed)
            if (overlaps(b, p, kSlack)) {
                add("furniture overlap", f.model + " in " + roomKindName(room.kind) + " overlaps another piece");
                break;
            }
        placed.push_back(b);
        // A tall piece's back to a blank wall: another room's (an inside wall) or another unit's.
        const FurnitureRule* rule = nullptr;
        if (const RoomRule* rr = rules.ruleFor(room.kind)) {
            for (const auto* list : { &rr->items, &rr->smallItems })
                for (const FurnitureRule& x : *list)
                    if (x.model == f.model) rule = &x;
        }
        if (rule && rule->tall) {
            const glm::vec2 behind = f.at - f.facing * (0.5f * f.size.y + 0.3f);
            const glm::ivec2 c(static_cast<int>(std::floor(behind.x / kKitModule)), static_cast<int>(std::floor(behind.y / kKitModule)));
            if (sp.roomAt(c) < 0 && !contains(sp.blankBeyond, c)) add("furniture at window", f.model + " (tall) stands against an outside wall");
        }
    }
    return out;
}

bool usedFrom(const std::string& model, khy::walkreach::Side& side) {
    std::string m = model;
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const char* skip : { "rug", "bedside", "nightstand", "night_stand", "lamp", "plant", "picture", "frame", "chair", "stool", "bin", "mat" })
        if (m.find(skip) != std::string::npos) return false;
    if (m.find("bed") != std::string::npos) {
        side = khy::walkreach::Side::Long;
        return true;
    }
    if (m.find("table") != std::string::npos && m.find("coffee") == std::string::npos && m.find("tv") == std::string::npos) {
        side = khy::walkreach::Side::Any;
        return true;
    }
    for (const char* used : { "couch", "sofa", "desk", "wardrobe", "cupboard", "cabinet", "shelf", "bookcase", "kitchen", "counter", "oven", "stove",
                              "cooker", "fridge", "sink", "toilet", "bath", "shower", "dresser", "drawer", "washing", "tv" })
        if (m.find(used) != std::string::npos) {
            side = khy::walkreach::Side::Front;
            return true;
        }
    return false;
}

khy::walkreach::Plan walkPlanOf(const StoreyPlan& sp, const std::vector<PlanFurniture>& items, std::vector<khy::walkreach::Target>* targets,
                                std::vector<int>* targetRoom, bool spots) {
    namespace wr = khy::walkreach;
    const float M = kKitModule, t = kKitWallHalf;
    wr::Plan plan;
    plan.cell = 0.1f;
    plan.radius = 0.3f;
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const PlanRoom& r : sp.rooms)
        for (const glm::ivec2 c : r.cells) {
            lo = glm::min(lo, glm::vec2(c) * M);
            hi = glm::max(hi, glm::vec2(c + 1) * M);
        }
    if (lo.x > hi.x) return plan;
    plan.bounds = { lo - glm::vec2(1.0f), hi + glm::vec2(1.0f) };
    auto same = [](const PlanWall& a, glm::ivec2 c, glm::ivec2 d) { return (a.cell == c && a.dir == d) || (a.cell == c + d && a.dir == -d); };
    // A wall on the edge of cell c toward d, from corner to corner, a doorway (0.8 to 1.7 m along it, as the kit's) left open.
    auto wall = [&](glm::ivec2 c, glm::ivec2 d, bool door, const char* id) {
        const glm::vec2 mid = (glm::vec2(c) + glm::vec2(0.5f)) * M + glm::vec2(d) * (0.5f * M);
        const glm::vec2 along(std::fabs(static_cast<float>(d.y)), std::fabs(static_cast<float>(d.x)));
        const glm::vec2 across(std::fabs(static_cast<float>(d.x)), std::fabs(static_cast<float>(d.y)));
        const glm::vec2 a = mid - along * (0.5f * M + t);
        auto piece = [&](float from, float to) { // metres along the edge from a
            const glm::vec2 p = a + along * from, q = a + along * to;
            plan.solids.push_back({ id, { glm::min(p, q) - across * t, glm::max(p, q) + across * t }, true });
        };
        if (!door) piece(0.0f, M + 2.0f * t);
        else {
            piece(0.0f, t + 0.8f);
            piece(t + 1.7f, M + 2.0f * t);
        }
    };
    for (size_t ri = 0; ri < sp.rooms.size(); ++ri) {
        const PlanRoom& r = sp.rooms[ri];
        for (const glm::ivec2 c : r.cells)
            for (const glm::ivec2 d : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                const glm::ivec2 e = c + d;
                if (contains(r.cells, e)) continue;
                const auto inner = std::find_if(sp.walls.begin(), sp.walls.end(), [&](const PlanWall& w) { return same(w, c, d); });
                if (inner != sp.walls.end()) {
                    if (!inner->open) wall(c, d, inner->door || inner->lift, inner->lift ? "lift wall" : inner->door ? "inside wall (doorway)" : "inside wall");
                    continue;
                }
                const auto outer = std::find_if(sp.outerDoors.begin(), sp.outerDoors.end(), [&](const PlanWall& w) { return same(w, c, d); });
                if (outer != sp.outerDoors.end()) {
                    wall(c, d, true, "front wall (door)");
                    plan.entrances.push_back((glm::vec2(c) + glm::vec2(0.5f)) * M + glm::vec2(d) * (0.5f * M + 0.45f)); // on the step outside
                    continue;
                }
                wall(c, d, false, sp.roomAt(e) >= 0 ? "wall" : "outside wall");
            }
        // People arrive on this storey up its stair or out of its lift.
        if (r.kind == RoomKind::Stair || r.kind == RoomKind::Elevator)
            for (const glm::ivec2 c : r.cells) plan.entrances.push_back((glm::vec2(c) + glm::vec2(0.5f)) * M);
    }
    std::vector<wr::Target> ts;
    std::vector<int> rooms;
    for (size_t ri = 0; ri < sp.rooms.size(); ++ri) {
        const PlanRoom& r = sp.rooms[ri];
        // A shop's floor has its own street door and furniture (Interiors.h), not the plan's.
        if (r.kind == RoomKind::Stair || r.kind == RoomKind::Elevator || r.kind == RoomKind::Shop) continue;
        for (const glm::ivec2 c : r.cells) {
            ts.push_back(wr::roomTarget("room " + std::to_string(ri), { glm::vec2(c) * M + glm::vec2(t), glm::vec2(c + 1) * M - glm::vec2(t) }));
            ts.back().group = "room " + std::to_string(ri); // walked into when any of its cells is
            rooms.push_back(static_cast<int>(ri));
        }
    }
    for (size_t i = 0; i < items.size(); ++i) {
        const PlanFurniture& f = items[i];
        if (f.lift > 0.05f || f.model.find("Rug") != std::string::npos) continue; // on a top, or walked over
        const Box b = footprint(f.at, f.facing, f.size);
        const std::string id = f.model + " #" + std::to_string(i);
        plan.solids.push_back({ id, { b.lo, b.hi } });
        wr::Side side;
        if (!spots || !usedFrom(f.model, side)) continue;
        ts.push_back(wr::useSpot(id, f.model, { b.lo, b.hi }, side, f.facing, 0.6f));
        rooms.push_back(-1);
    }
    if (targets) *targets = std::move(ts);
    if (targetRoom) *targetRoom = std::move(rooms);
    return plan;
}

std::vector<TownProblem> validateWalk(size_t unit, int storey, const StoreyPlan& sp, const std::vector<PlanFurniture>& items, khy::walkreach::Result* result,
                                      bool explain, bool spots) {
    std::vector<TownProblem> out;
    std::vector<khy::walkreach::Target> targets;
    std::vector<int> rooms;
    khy::walkreach::Plan plan = walkPlanOf(sp, items, &targets, &rooms, spots);
    plan.explain = explain;
    if (plan.entrances.empty() || targets.empty()) return out;
    khy::walkreach::Result r = khy::walkreach::check(plan, targets);
    std::map<int, const khy::walkreach::TargetResult*> roomMiss; // a room is reached when any of its cells is
    std::set<int> roomHit;
    for (size_t i = 0; i < r.targets.size(); ++i) {
        const khy::walkreach::TargetResult& tr = r.targets[i];
        const int room = rooms[i];
        if (room >= 0) {
            if (tr.reached) roomHit.insert(room);
            else if (!roomMiss.count(room)) roomMiss[room] = &tr;
            continue;
        }
        if (!tr.reached)
            out.push_back({ "walk use", tr.kind + " can't be reached from the side it is used from" + (explain ? " (blocked by " + tr.blockedBy + ")" : std::string()),
                            static_cast<int>(unit), storey });
    }
    for (const auto& [room, tr] : roomMiss)
        if (!roomHit.count(room))
            out.push_back({ "walk room", std::string("the ") + roomKindName(sp.rooms[static_cast<size_t>(room)].kind) + " can't be walked into" +
                                             (explain ? " (blocked by " + tr->blockedBy + ")" : std::string()),
                            static_cast<int>(unit), storey });
    if (result) *result = std::move(r);
    return out;
}

int bedroomPassages(const std::vector<StoreyPlan>& storeys) {
    int n = 0;
    for (const StoreyPlan& sp : storeys)
        for (size_t r = 0; r < sp.rooms.size(); ++r) {
            if (sp.rooms[r].kind != RoomKind::Bedroom) continue;
            int doors = 0;
            for (const PlanWall& w : sp.walls)
                if ((w.door || w.open) && (sp.roomAt(w.cell) == static_cast<int>(r) || sp.roomAt(w.cell + w.dir) == static_cast<int>(r))) ++doors;
            if (doors > 1) ++n;
        }
    return n;
}

std::vector<uint8_t> walkPicture(const StoreyPlan& sp, const std::vector<PlanFurniture>& items, int scale, int* width, int* height,
                                 std::vector<TownProblem>* problems) {
    std::vector<khy::walkreach::Target> targets;
    std::vector<int> rooms;
    const khy::walkreach::Plan plan = walkPlanOf(sp, items, &targets, &rooms);
    const khy::walkreach::Result r = khy::walkreach::check(plan, targets);
    std::set<int> reachedRooms;
    for (size_t i = 0; i < r.targets.size(); ++i)
        if (rooms[i] >= 0 && r.targets[i].reached) reachedRooms.insert(rooms[i]);
    std::vector<khy::walkreach::Target> shown;
    khy::walkreach::Result keptResult = r;
    keptResult.targets.clear();
    for (size_t i = 0; i < r.targets.size(); ++i) {
        if (rooms[i] >= 0 && !r.targets[i].reached && reachedRooms.count(rooms[i])) continue; // a room's far cell behind its bed
        shown.push_back(targets[i]);
        keptResult.targets.push_back(r.targets[i]);
    }
    if (problems) *problems = validateWalk(0, 0, sp, items);
    return khy::walkreach::picture(keptResult, plan, shown, scale, width, height);
}

std::vector<TownProblem> validateCirculation(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys) {
    std::vector<TownProblem> out;
    const KitUnit& k = plan.units[unit];
    const int u = static_cast<int>(unit);
    auto add = [&](const char* check, int s, std::string detail) { out.push_back({ check, std::move(detail), u, s }); };
    if (storeys.empty()) return out;
    const int n = static_cast<int>(storeys.size());
    // A way up: a stair or a lift, on every storey in the same cell.
    if (n > 1 && k.stairCell.x < 0 && k.elevatorCell.x < 0) add("no way up", 1, std::to_string(n) + " storeys and neither a stair nor a lift");
    auto roomOfKind = [&](int s, glm::ivec2 cell, RoomKind kind) {
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        const int r = sp.roomAt(cell);
        return r >= 0 && sp.rooms[static_cast<size_t>(r)].kind == kind ? r : -1;
    };
    for (int s = 0; s < n; ++s) {
        if (storeys[static_cast<size_t>(s)].rooms.empty()) continue;
        if (k.stairCell.x >= 0 && roomOfKind(s, k.stairCell, RoomKind::Stair) < 0) add("stair missing", s, "no stair room in " + cellText(k.stairCell));
        if (k.elevatorCell.x >= 0 && roomOfKind(s, k.elevatorCell, RoomKind::Elevator) < 0) add("lift missing", s, "no lift room in " + cellText(k.elevatorCell));
    }
    // Every room of every storey reached from the street: the ground's entrance (the street door's room)
    // and its shops (their own glass door), then doorways on a storey, stairs between neighbouring
    // storeys, the lift between all of them.
    std::vector<std::vector<uint8_t>> seen(static_cast<size_t>(n));
    for (int s = 0; s < n; ++s) seen[static_cast<size_t>(s)].assign(storeys[static_cast<size_t>(s)].rooms.size(), 0);
    std::vector<std::pair<int, int>> todo;
    auto reach = [&](int s, int r) {
        if (s < 0 || s >= n || r < 0 || r >= static_cast<int>(seen[static_cast<size_t>(s)].size()) || seen[static_cast<size_t>(s)][static_cast<size_t>(r)]) return;
        seen[static_cast<size_t>(s)][static_cast<size_t>(r)] = 1;
        todo.push_back({ s, r });
    };
    const StoreyPlan& ground = storeys[0];
    if (!ground.rooms.empty()) {
        reach(0, ground.entrance);
        for (size_t r = 0; r < ground.rooms.size(); ++r)
            if (ground.rooms[r].kind == RoomKind::Shop) reach(0, static_cast<int>(r));
    }
    while (!todo.empty()) {
        const auto [s, r] = todo.back();
        todo.pop_back();
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        for (const PlanWall& w : sp.walls) {
            if (!w.door) continue;
            const int a = sp.roomAt(w.cell), b = sp.roomAt(w.cell + w.dir);
            if (a == r) reach(s, b);
            else if (b == r) reach(s, a);
        }
        const RoomKind kind = sp.rooms[static_cast<size_t>(r)].kind;
        if (kind == RoomKind::Stair)
            for (const int t : { s - 1, s + 1 })
                if (t >= 0 && t < n && !storeys[static_cast<size_t>(t)].rooms.empty()) reach(t, roomOfKind(t, k.stairCell, RoomKind::Stair));
        if (kind == RoomKind::Elevator)
            for (int t = 0; t < n; ++t)
                if (!storeys[static_cast<size_t>(t)].rooms.empty()) reach(t, roomOfKind(t, k.elevatorCell, RoomKind::Elevator));
    }
    for (int s = 0; s < n; ++s) {
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        for (size_t r = 0; r < sp.rooms.size(); ++r)
            if (!seen[static_cast<size_t>(s)][r])
                add("unreachable", s, std::string(roomKindName(sp.rooms[r].kind)) + " at " + cellText(sp.rooms[r].cells.front()) + " can't be reached from the street");
        for (const int r : roomsWithoutWayIn(sp))
            add("no hallway", s, std::string(roomKindName(sp.rooms[static_cast<size_t>(r)].kind)) + " at " + cellText(sp.rooms[static_cast<size_t>(r)].cells.front()) +
                                     " opens only onto another bedroom, kitchen or bathroom");
    }
    return out;
}


// ---------------------------------------------------------------- task 204: the building rule book

namespace {

void registerBuildingBook() {
    using namespace khy::rulebook;
    auto fail = [](Finding& f, std::string why) {
        f.ok = false;
        f.why = std::move(why);
    };
    addRule({ "street-reaches-every-room", "from the street every room of every storey can be reached",
              [fail](const Map& m, const Book&, const Analysis&, const Analysis& alone, Finding& f) {
                  std::vector<uint8_t> seen(static_cast<size_t>(std::max(m.places, 0)), 0);
                  for (const Analysis::State& st : alone.states) seen[static_cast<size_t>(st.place)] = 1;
                  for (int p = 0; p < m.places; ++p)
                      if (!seen[static_cast<size_t>(p)]) return fail(f, m.placeName(p) + " can't be reached from the street");
              } });
    addRule({ "flats-are-whole", "every flat has a front door and every room of it is reached from that door without leaving the flat",
              [fail](const Map& m, const Book&, const Analysis&, const Analysis&, Finding& f) {
                  if (m.group.size() != static_cast<size_t>(m.places)) return;
                  std::map<int, std::vector<int>> flats;
                  for (int p = 0; p < m.places; ++p)
                      if (m.group[static_cast<size_t>(p)] >= 0) flats[m.group[static_cast<size_t>(p)]].push_back(p);
                  for (const auto& [g, rooms] : flats) {
                      int door = -1;
                      for (const Way& w : m.ways) {
                          const bool aIn = m.group[static_cast<size_t>(w.a)] == g, bIn = m.group[static_cast<size_t>(w.b)] == g;
                          if (aIn != bIn) door = aIn ? w.a : w.b;
                          if (door >= 0) break;
                      }
                      if (door < 0) return fail(f, "the flat with " + m.placeName(rooms.front()) + " has no front door");
                      std::set<int> reached = { door };
                      std::vector<int> todo = { door };
                      while (!todo.empty()) {
                          const int p = todo.back();
                          todo.pop_back();
                          for (const Way& w : m.ways) {
                              const int q = w.a == p ? w.b : (w.b == p ? w.a : -1);
                              if (q >= 0 && m.group[static_cast<size_t>(q)] == g && reached.insert(q).second) todo.push_back(q);
                          }
                      }
                      for (const int r : rooms)
                          if (!reached.count(r)) return fail(f, m.placeName(r) + " can't be reached from its flat's front door without leaving the flat");
                  }
              } });
    Book b;
    b.name = "building";
    b.title = "Walkable building";
    b.tip = "from the street every room, every floor and the roof can be reached, and every flat is whole";
    b.rules = { "start-and-end", "end-reachable", "can-leave", "street-reaches-every-room", "flats-are-whole" };
    b.keys = 0;
    b.cracked = 0;
    b.shortcuts = 0;
    addBook(b);
}

} // namespace

std::vector<TownProblem> validateBuildingRules(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys) {
    std::vector<TownProblem> out;
    if (storeys.empty()) return out;
    const KitUnit& k = plan.units[unit];
    const int u = static_cast<int>(unit);
    const int n = static_cast<int>(storeys.size());
    registerBuildingBook();
    // The map: place 0 the street, then the rooms storey by storey, then the roof when a flat roof can be climbed to.
    khy::rulebook::Map map;
    std::vector<int> first(static_cast<size_t>(n) + 1, 0);
    map.names.push_back("the street");
    map.group.push_back(-1);
    for (int s = 0; s < n; ++s) {
        first[static_cast<size_t>(s)] = static_cast<int>(map.names.size());
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        for (const PlanRoom& r : sp.rooms) {
            map.names.push_back(std::string(roomKindName(r.kind)) + " at " + cellText(r.cells.front()) + " on storey " + std::to_string(s));
            map.group.push_back(r.flat >= 0 ? s * 100 + r.flat : -1);
        }
    }
    first[static_cast<size_t>(n)] = static_cast<int>(map.names.size());
    auto place = [&](int s, int r) { return (s < 0 || s >= n || r < 0 || r >= static_cast<int>(storeys[static_cast<size_t>(s)].rooms.size())) ? -1 : first[static_cast<size_t>(s)] + r; };
    auto way = [&](int a, int b, const char* kind) {
        if (a < 0 || b < 0 || a == b) return;
        khy::rulebook::Way w;
        w.a = a;
        w.b = b;
        w.kind = kind;
        map.ways.push_back(w);
    };
    const StoreyPlan& ground = storeys[0];
    if (!ground.rooms.empty()) {
        way(0, place(0, ground.entrance), "street door");
        for (size_t r = 0; r < ground.rooms.size(); ++r)
            if (ground.rooms[r].kind == RoomKind::Shop) way(0, place(0, static_cast<int>(r)), "shop door");
    }
    for (int s = 0; s < n; ++s) {
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        for (const PlanWall& w : sp.walls)
            if (w.door) way(place(s, sp.roomAt(w.cell)), place(s, sp.roomAt(w.cell + w.dir)), "doorway");
        auto kindRoom = [&](int t, glm::ivec2 cell, RoomKind kind) {
            if (cell.x < 0 || t < 0 || t >= n) return -1;
            const StoreyPlan& tp = storeys[static_cast<size_t>(t)];
            const int r = tp.roomAt(cell);
            return r >= 0 && tp.rooms[static_cast<size_t>(r)].kind == kind ? place(t, r) : -1;
        };
        if (s + 1 < n) {
            way(kindRoom(s, k.stairCell, RoomKind::Stair), kindRoom(s + 1, k.stairCell, RoomKind::Stair), "stair");
            way(kindRoom(s, k.elevatorCell, RoomKind::Elevator), kindRoom(s + 1, k.elevatorCell, RoomKind::Elevator), "lift");
        }
    }
    // A flat roof is reached from the top of the stair shaft or the lift (the kit shows no roof door yet: this is the plan's reading,
    // the walk-in look is the PC's). A house's pitched roof is not walked on.
    map.start = 0;
    map.exit = 0;
    map.end = static_cast<int>(map.names.size()) - 1;
    // Only a building with a stair or a lift is asked for its roof: a one-storey shop with neither has no way up.
    if (k.use != KitUse::House && (k.stairCell.x >= 0 || k.elevatorCell.x >= 0)) {
        const int top = n - 1;
        const int roof = static_cast<int>(map.names.size());
        map.names.push_back("the roof");
        map.group.push_back(-1);
        const StoreyPlan& tp = storeys[static_cast<size_t>(top)];
        for (size_t r = 0; r < tp.rooms.size(); ++r)
            if (tp.rooms[r].kind == RoomKind::Stair || tp.rooms[r].kind == RoomKind::Elevator) way(place(top, static_cast<int>(r)), roof, "roof");
        map.end = roof;
    }
    map.places = static_cast<int>(map.names.size());
    const khy::rulebook::Book* book = khy::rulebook::findBook("building");
    const khy::rulebook::Report report = khy::rulebook::check(map, *book);
    for (const khy::rulebook::Finding& f : report.findings)
        if (!f.ok) out.push_back({ "building rule", f.rule + ": " + f.why, u, -1 });
    // Stairs have room in front of them, on every storey.
    for (int s = 0; k.stairCell.x >= 0 && s < n; ++s) {
        const StoreyPlan& sp = storeys[static_cast<size_t>(s)];
        const glm::ivec2 c1 = k.stairCell + k.stairOpen;
        const int r1 = sp.roomAt(c1);
        if (r1 < 0) {
            out.push_back({ "stair front", "the stair opens onto no room", u, s });
            continue;
        }
        const PlanRoom& room = sp.rooms[static_cast<size_t>(r1)];
        if (room.kind != RoomKind::Hall && room.kind != RoomKind::Landing && room.kind != RoomKind::Corridor && room.kind != RoomKind::Living && room.kind != RoomKind::Office && room.kind != RoomKind::Shop)
            out.push_back({ "stair front", std::string("the stair opens onto a ") + roomKindName(room.kind) + ", not a hall, landing, corridor or living room", u, s });
        // Free tiles in line: cells straight on from the stair's open side that stay in the same room.
        int run = 0;
        for (glm::ivec2 c = c1; sp.roomAt(c) == r1 && run < 3; c += k.stairOpen) ++run;
        // A storey of four cells or fewer (a stair, a landing, and one room each side) has nothing to spare: not asked.
        int total = 0;
        for (const PlanRoom& r : sp.rooms) total += static_cast<int>(r.cells.size());
        if (run < 2 && room.cells.size() < 2 && total > 4) {
            // A house's rooms can always be grown to two cells (FloorPlan's programs do). A shop or office block's core is one cell wide by the
            // lot's geometry (addStairCores), which retrying cannot change: it is counted as "tight stair front", not a failure.
            const bool house = k.use == KitUse::House;
            out.push_back({ house ? "stair front" : "tight stair front", "the stair faces a wall or a doorway one tile away with no room to step aside", u, s });
        }
    }
    return out;
}

} // namespace khy_crowd
