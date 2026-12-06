#include "FloorPlan.h"
#include "khy/Index.h"
#include "khy/Steps.h"

#include "TownKit.h"
#include "TownRules.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace khy_crowd {

namespace {

// Task 156i: the rooms a bathroom may open off as their own (an en-suite, an office's toilet).
bool opensOffSuite(RoomKind k) { return k == RoomKind::Bedroom || k == RoomKind::Office; }

constexpr std::array<glm::ivec2, 4> kDirs{ { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } } };

// The storey's cells in a little grid over their bounds: -2 not the storey's, -1 free, else a room.
struct Grid {
    glm::ivec2 lo{ 0 }, size{ 0 };
    std::vector<int> owner;
    explicit Grid(const std::vector<glm::ivec2>& cells) {
        if (cells.empty()) return;
        glm::ivec2 hi = cells[0];
        lo = cells[0];
        for (const glm::ivec2 c : cells) {
            lo = glm::min(lo, c);
            hi = glm::max(hi, c);
        }
        size = hi - lo + 1;
        owner.assign(khy::toIndex(size.x * size.y), -2);
        for (const glm::ivec2 c : cells) at(c) = -1;
    }
    bool in(glm::ivec2 c) const {
        const glm::ivec2 d = c - lo;
        return d.x >= 0 && d.y >= 0 && d.x < size.x && d.y < size.y;
    }
    int& at(glm::ivec2 c) {
        const glm::ivec2 d = c - lo;
        return owner[khy::toIndex(d.y * size.x + d.x)];
    }
    int get(glm::ivec2 c) const {
        if (!in(c)) return -2;
        const glm::ivec2 d = c - lo;
        return owner[khy::toIndex(d.y * size.x + d.x)];
    }
};

bool contains(const std::vector<glm::ivec2>& v, glm::ivec2 c) { return std::find(v.begin(), v.end(), c) != v.end(); }

// An edge in one form: the cell on its -x / -z side, and +x or +z.
PlanWall canonical(PlanWall w) {
    if (w.dir.x < 0 || w.dir.y < 0) {
        w.cell += w.dir;
        w.dir = -w.dir;
    }
    return w;
}
bool sameEdge(const PlanWall& a, const PlanWall& b) {
    const PlanWall x = canonical(a), y = canonical(b);
    return x.cell == y.cell && x.dir == y.dir;
}

bool isPublic(RoomKind k) { return k == RoomKind::Hall || k == RoomKind::Living || k == RoomKind::Landing || k == RoomKind::Corridor; }

// How well room kind `parent` serves as the way into `child` (Merrell et al. 2010's room graph: the
// public rooms hand out the doors; no bathroom off the kitchen; bedrooms off a bedroom only if nothing else).
float doorScore(RoomKind parent, RoomKind child) {
    float s = 0.0f;
    switch (parent) {
    case RoomKind::Hall:
    case RoomKind::Landing:
    case RoomKind::Corridor: s = 3.0f; break;
    case RoomKind::Living: s = 2.0f; break;
    case RoomKind::Bedroom: s = -2.0f; break; // task 156m: nobody walks through a bedroom (a one-cell one with two doorways has no room for a bed); still before a bathroom off the kitchen
    case RoomKind::Kitchen: s = 0.4f; break;
    default: s = -4.0f; break; // a bathroom is a dead end
    }
    if (child == RoomKind::Bath && parent == RoomKind::Kitchen) s -= 3.0f;
    if (child == RoomKind::Kitchen && parent == RoomKind::Living) s += 1.0f;
    if (child == RoomKind::Bedroom && parent == RoomKind::Bedroom) s -= 1.0f;
    return s;
}

// The room cells of `cells` still make one piece (4-neighbours).
bool onepiece(const std::vector<glm::ivec2>& cells) {
    if (cells.size() <= 1) return !cells.empty();
    std::vector<glm::ivec2> todo{ cells[0] }, seen{ cells[0] };
    while (!todo.empty()) {
        const glm::ivec2 c = todo.back();
        todo.pop_back();
        for (const glm::ivec2 n : kDirs) {
            const glm::ivec2 e = c + n;
            if (contains(cells, e) && !contains(seen, e)) {
                seen.push_back(e);
                todo.push_back(e);
            }
        }
    }
    return seen.size() == cells.size();
}

// Task 156i: a corridor to every grown room that needs a way in and touches no grown circulation room
// (Marson and Musse 2010, 3.4; see planStorey). A breadth-first search from the circulation rooms'
// cells over the other grown rooms' cells finds the shortest run of cells to one beside the room; the
// run becomes a corridor if every room it takes cells from keeps at least one and stays in one piece,
// else the cell that broke a room is left out of the search and it looks again.
void carveCorridors(StoreyPlan& plan, Grid& g, const StoreyBrief& brief, int fixedCount) {
    const int rooms0 = static_cast<int>(plan.rooms.size());
    for (int r = fixedCount; r < rooms0; ++r) {
        if (!needsCirculation(plan.rooms[static_cast<size_t>(r)].kind)) continue;
        auto grownWay = [&](int o) { return o >= fixedCount && isCirculation(plan.rooms[static_cast<size_t>(o)].kind); };
        const bool bath = plan.rooms[static_cast<size_t>(r)].kind == RoomKind::Bath;
        auto touchesWay = [&]() {
            for (const glm::ivec2 c : plan.rooms[static_cast<size_t>(r)].cells)
                for (const glm::ivec2 n : kDirs)
                    if (const int o = g.get(c + n); o >= 0 && o != r && (grownWay(o) || (bath && o >= fixedCount && plan.rooms[static_cast<size_t>(o)].kind == RoomKind::Bedroom)))
                        return true;
            return false;
        };
        if (touchesWay()) continue;
        std::vector<glm::ivec2> locked;
        for (int attempt = 0; attempt < 8; ++attempt) {
            // Breadth first from every circulation cell; `from` leads each reached cell back.
            std::vector<glm::ivec2> frontier, from(g.owner.size(), glm::ivec2(-9999));
            std::vector<uint8_t> seen(g.owner.size(), 0);
            auto idx = [&](glm::ivec2 c) { return khy::toIndex((c.y - g.lo.y) * g.size.x + (c.x - g.lo.x)); };
            for (const glm::ivec2 c : brief.cells)
                if (const int o = g.get(c); o >= 0 && grownWay(o)) {
                    frontier.push_back(c);
                    seen[idx(c)] = 1;
                }
            glm::ivec2 goal(-9999);
            for (size_t head = 0; head < frontier.size() && goal.x == -9999; ++head) {
                const glm::ivec2 c = frontier[head];
                for (const glm::ivec2 n : kDirs) {
                    const glm::ivec2 e = c + n;
                    const int o = g.get(e);
                    if (o < fixedCount || o == r || seen[idx(e)] || contains(locked, e)) continue;
                    seen[idx(e)] = 1;
                    from[idx(e)] = c;
                    bool beside = false;
                    for (const glm::ivec2 m : kDirs) beside = beside || g.get(e + m) == r;
                    if (beside) {
                        goal = e;
                        break;
                    }
                    frontier.push_back(e);
                }
            }
            if (goal.x == -9999) break; // no way: the plan's check says so
            std::vector<glm::ivec2> run;
            for (glm::ivec2 c = goal; c.x != -9999 && !grownWay(g.get(c)); c = from[idx(c)]) run.push_back(c);
            // Would a room lose its last cell or fall in two?
            glm::ivec2 broke(-9999);
            for (int o = fixedCount; o < static_cast<int>(plan.rooms.size()) && broke.x == -9999; ++o) {
                std::vector<glm::ivec2> left;
                bool gives = false;
                for (const glm::ivec2 c : plan.rooms[static_cast<size_t>(o)].cells) {
                    if (contains(run, c)) gives = true;
                    else left.push_back(c);
                }
                if (gives && !onepiece(left))
                    for (const glm::ivec2 c : run)
                        if (g.get(c) == o) broke = c;
            }
            if (broke.x != -9999) {
                locked.push_back(broke);
                continue;
            }
            PlanRoom corridor;
            corridor.kind = RoomKind::Corridor;
            corridor.flat = brief.flat;
            const int id = static_cast<int>(plan.rooms.size());
            for (const glm::ivec2 c : run) {
                PlanRoom& donor = plan.rooms[static_cast<size_t>(g.get(c))];
                donor.cells.erase(std::remove(donor.cells.begin(), donor.cells.end(), c), donor.cells.end());
                g.at(c) = id;
                corridor.cells.push_back(c);
            }
            plan.rooms.push_back(corridor);
            break;
        }
    }
}

// Task 156i: how many rooms that need the circulation can't get a door to it (as roomsWithoutWayIn, from
// which rooms touch which): a bathroom may open off a bedroom that has its way in, never off a kitchen.
std::vector<int> roomsOffCirculationList(const StoreyPlan& plan, const Grid& g) {
    const size_t n = plan.rooms.size();
    std::vector<std::vector<int>> next(n);
    for (size_t r = 0; r < n; ++r)
        for (const glm::ivec2 c : plan.rooms[r].cells)
            for (const glm::ivec2 d : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                const int o = g.get(c + d);
                if (o >= 0 && o != static_cast<int>(r) && std::find(next[r].begin(), next[r].end(), o) == next[r].end()) next[r].push_back(o);
            }
    auto touchesCirculation = [&](size_t r) {
        return std::any_of(next[r].begin(), next[r].end(), [&](int o) { return isCirculation(plan.rooms[static_cast<size_t>(o)].kind); });
    };
    std::vector<int> bad;
    for (size_t r = 0; r < n; ++r) {
        const RoomKind k = plan.rooms[r].kind;
        if (!needsCirculation(k) || touchesCirculation(r)) continue;
        const bool enSuite = k == RoomKind::Bath && std::any_of(next[r].begin(), next[r].end(), [&](int o) {
                                 return opensOffSuite(plan.rooms[static_cast<size_t>(o)].kind) && touchesCirculation(static_cast<size_t>(o));
                             });
        if (!enSuite) bad.push_back(static_cast<int>(r));
    }
    return bad;
}
int roomsOffCirculation(const StoreyPlan& plan, const Grid& g) { return static_cast<int>(roomsOffCirculationList(plan, g).size()); }

// Task 156i, the last resort when no try grew a plan whose rooms all reach the circulation: a spare
// bedroom or office (the floor keeps one) beside a room without a way in, that itself touches the
// circulation, becomes a corridor to it. A room less, never a kitchen reached through a bedroom.
void bedroomsToCorridors(StoreyPlan& plan, const Grid& g, int fixedCount) {
    for (std::vector<int> bad = roomsOffCirculationList(plan, g); !bad.empty();) {
        bool changed = false;
        for (const int r : bad) {
            for (size_t o = static_cast<size_t>(fixedCount); o < plan.rooms.size() && !changed; ++o) {
                const RoomKind k = plan.rooms[o].kind;
                const auto many = std::count_if(plan.rooms.begin(), plan.rooms.end(), [k](const PlanRoom& x) { return x.kind == k; });
                if ((k != RoomKind::Bedroom && k != RoomKind::Office) || many < 2 || static_cast<int>(o) == r) continue;
                bool beside = false, toCirculation = false;
                for (const glm::ivec2 c : plan.rooms[o].cells)
                    for (const glm::ivec2 d : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                        const int x = g.get(c + d);
                        if (x == r) beside = true;
                        if (x >= 0 && x != static_cast<int>(o) && isCirculation(plan.rooms[static_cast<size_t>(x)].kind)) toCirculation = true;
                    }
                if (beside && toCirculation) {
                    plan.rooms[o].kind = RoomKind::Corridor;
                    changed = true;
                }
            }
            if (changed) break;
        }
        if (!changed) return;
        bad = roomsOffCirculationList(plan, g);
    }
}

// Task 156i: a room grown where it touches no hall, landing, corridor or living room swaps what it is
// with a grown room of the same size that does (a bedroom for the bathroom beside the landing, which then
// opens off it as an en-suite), while that leaves fewer rooms without a way in.
void swapKindsToCirculation(StoreyPlan& plan, const Grid& g, int fixedCount) {
    for (int bad = roomsOffCirculation(plan, g); bad > 0;) {
        int bestBad = bad;
        size_t ba = 0, bb = 0;
        for (size_t a = static_cast<size_t>(fixedCount); a < plan.rooms.size(); ++a)
            for (size_t b = a + 1; b < plan.rooms.size(); ++b) {
                PlanRoom &ra = plan.rooms[a], &rb = plan.rooms[b];
                if (ra.kind == rb.kind || !needsCirculation(ra.kind) || !needsCirculation(rb.kind) || ra.cells.size() != rb.cells.size()) continue;
                std::swap(ra.kind, rb.kind);
                const int now = roomsOffCirculation(plan, g);
                std::swap(ra.kind, rb.kind);
                if (now < bestBad) {
                    bestBad = now;
                    ba = a;
                    bb = b;
                }
            }
        if (bestBad == bad) return;
        std::swap(plan.rooms[ba].kind, plan.rooms[bb].kind);
        bad = bestBad;
    }
}

} // namespace

const char* roomKindName(RoomKind kind) {
    switch (kind) {
    case RoomKind::Hall: return "hall";
    case RoomKind::Living: return "living room";
    case RoomKind::Kitchen: return "kitchen";
    case RoomKind::Bedroom: return "bedroom";
    case RoomKind::Bath: return "bathroom";
    case RoomKind::Landing: return "landing";
    case RoomKind::Stair: return "stair";
    case RoomKind::Shop: return "shop";
    case RoomKind::Corridor: return "corridor";
    case RoomKind::Elevator: return "elevator";
    case RoomKind::Office: return "office";
    default: return "?";
    }
}

bool isCirculation(RoomKind kind) {
    return kind == RoomKind::Hall || kind == RoomKind::Landing || kind == RoomKind::Corridor || kind == RoomKind::Living;
}
bool needsCirculation(RoomKind kind) {
    return kind == RoomKind::Bedroom || kind == RoomKind::Bath || kind == RoomKind::Kitchen || kind == RoomKind::Office;
}

int StoreyPlan::roomAt(glm::ivec2 cell) const {
    for (size_t r = 0; r < rooms.size(); ++r)
        if (contains(rooms[r].cells, cell)) return static_cast<int>(r);
    return -1;
}

const std::vector<FlatType>& defaultFlatTypes() {
    using K = RoomKind;
    // A bedroom of one cell (2.24 m inside) takes a single bed only as a dead end (one doorway): walked through, no bed fits
    // with its doorways free and a side to get in from (task 156m's walk check). So most bedrooms have two cells.
    static const std::vector<FlatType> types{
        { "one_room", 1, 1, { { K::Living, 0 } } },
        { "studio", 2, 3, { { K::Living, 0 }, { K::Bath, 1 } } },
        { "student", 4, 4, { { K::Living, 0 }, { K::Bedroom, 1 }, { K::Bath, 1 } } }, // a one-cell bedroom off a living room of two
        { "one_bedroom", 5, 7, { { K::Hall, 1 }, { K::Living, 0 }, { K::Bath, 1 }, { K::Bedroom, 2 } } },
        { "two_bedroom", 8, 10, { { K::Hall, 1 }, { K::Living, 0 }, { K::Bath, 1 }, { K::Bedroom, 2 }, { K::Bedroom, 2 } } },
        { "three_bedroom", 11, 1000, { { K::Hall, 1 }, { K::Living, 0 }, { K::Kitchen, 1 }, { K::Bath, 1 }, { K::Bedroom, 2 }, { K::Bedroom, 2 }, { K::Bedroom, 2 } } },
    };
    return types;
}

std::vector<RoomWant> flatProgram(const std::vector<FlatType>& types, int cells, std::string* name) {
    if (types.empty()) return { { RoomKind::Living, std::max(1, cells) } };
    const FlatType* type = &types.back();
    for (const FlatType& t : types)
        if (cells >= t.minCells && cells <= t.maxCells) {
            type = &t;
            break;
        }
    if (name) *name = type->name;
    int fixed = 0;
    for (const RoomWant& w : type->rooms) fixed += w.target;
    std::vector<RoomWant> p;
    for (const RoomWant& w : type->rooms) {
        const int n = w.target > 0 ? w.target : std::max(1, cells - fixed);
        p.push_back({ w.kind, n });
    }
    return p;
}

std::vector<RoomWant> roomProgram(Program program, int cells) {
    std::vector<RoomWant> p;
    auto put = [&p](RoomKind k, int n) {
        if (n > 0) p.push_back({ k, n });
    };
    switch (program) {
    case Program::HouseOnly: // one storey: the whole house
        if (cells >= 6) {
            put(RoomKind::Hall, 1);
            put(RoomKind::Living, cells - 4);
        } else if (cells == 4) {
            // Task 156m: a narrow house on one storey (two by two): a living room of two cells with the kitchen in a corner
            // (open plan, as the narrow houses of two storeys: Kees chose it 2026-12-06), so the bedroom and the bathroom
            // both open onto it and neither is walked through.
            p.push_back({ RoomKind::Living, 2, true });
            put(RoomKind::Bedroom, 1);
            put(RoomKind::Bath, 1);
            break;
        } else {
            put(RoomKind::Living, std::max(1, cells - 3));
        }
        put(RoomKind::Kitchen, cells >= 3 ? 1 : 0);
        put(RoomKind::Bedroom, cells >= 2 ? 1 : 0);
        put(RoomKind::Bath, cells >= 4 ? 1 : 0);
        break;
    case Program::HouseGround: // under the bedrooms: the hall, living room and kitchen
        // Task 204: a hall of two cells when there is room, so the stair never faces a wall or a door one tile away.
        {
            const int hall = cells >= 5 ? 2 : 0;
            put(RoomKind::Hall, hall);
            if (cells == 3) {
                // Task 156m: a narrow house (three cells round its stair): only two rooms can open onto the way in, so the
                // living room has the kitchen in a corner (open plan) and a shower room is off it; upstairs the landing
                // and a bedroom of two cells.
                p.push_back({ RoomKind::Living, 2, true });
                put(RoomKind::Bath, 1);
                break;
            }
            put(RoomKind::Living, std::min(2, cells));
            put(RoomKind::Kitchen, cells - hall - std::min(2, cells));
        }
        break;
    case Program::HouseUpper: // over them: the landing, bedrooms and the bathroom
        // Task 156i: a landing at the stair's top whenever there is room for it and one more room, so
        // the bedrooms and the bathroom open onto it (not one through the other).
        if (cells == 3) { // task 156m: a narrow house's (its bathroom is downstairs: HouseGround)
            put(RoomKind::Landing, 1);
            put(RoomKind::Bedroom, 2);
        } else if (cells >= 3) {
            const int landing = cells >= 5 ? 2 : 1; // task 204: two cells, so the stair has a free tile to step off to
            put(RoomKind::Landing, landing);
            const int rest = cells - landing - 1; // less the landing and the bathroom
            put(RoomKind::Bedroom, std::min(2, rest));
            if (rest >= 3) put(RoomKind::Bedroom, rest - 2);
            put(RoomKind::Bath, 1);
        } else {
            put(RoomKind::Bedroom, 1);
            put(RoomKind::Bath, cells >= 2 ? 1 : 0);
        }
        break;
    case Program::Office: // an office floor: the reception by the stair and lift, offices of about two cells, the toilets
        put(RoomKind::Hall, 1);
        if (cells >= 4) put(RoomKind::Bath, 1);
        for (int left = cells - (cells >= 4 ? 2 : 1); left > 0;) {
            const int n = left >= 4 ? 2 : left;
            put(RoomKind::Office, n);
            left -= n;
        }
        break;
    case Program::Flat: // a flat on one floor, by its type (task 156m)
        p = flatProgram(defaultFlatTypes(), cells);
        break;
    }
    return p;
}

static StoreyPlan planStoreyOnce(const StoreyBrief& brief, const std::vector<RoomWant>& program, khy::Rng& rng, bool lastResort) {
    StoreyPlan plan;
    plan.blankBeyond = brief.blankBeyond;
    plan.outerDoors = brief.outerDoors;
    Grid g(brief.cells);
    if (brief.cells.empty()) return plan;
    // The fixed rooms first.
    for (const PlanRoom& f : brief.fixed) {
        PlanRoom r = f;
        r.cells.clear();
        for (const glm::ivec2 c : f.cells)
            if (g.get(c) == -1) {
                g.at(c) = static_cast<int>(plan.rooms.size());
                r.cells.push_back(c);
            }
        plan.rooms.push_back(r);
    }
    const int firstGrown = static_cast<int>(plan.rooms.size());
    std::vector<int> target;
    for (const RoomWant& w : program) {
        PlanRoom r;
        r.kind = w.kind;
        r.flat = brief.flat;
        r.kitchenCorner = w.kitchenCorner;
        plan.rooms.push_back(r);
        target.push_back(std::max(1, w.target));
    }
    const glm::vec2 front = glm::vec2(brief.front);
    // How far along the street side a cell is, 0 at the back to 1 at the front.
    float lo = 1e9f, hi = -1e9f;
    for (const glm::ivec2 c : brief.cells) {
        const float d = glm::dot(glm::vec2(c), front);
        lo = std::min(lo, d);
        hi = std::max(hi, d);
    }
    auto frontness = [&](glm::ivec2 c) { return hi > lo ? (glm::dot(glm::vec2(c), front) - lo) / (hi - lo) : 0.5f; };

    // Seeds (Lopes et al.: one cell a room, spread apart, each where its kind likes to be).
    std::vector<glm::ivec2> seeds;
    for (size_t k = 0; k < program.size(); ++k) {
        const int room = firstGrown + static_cast<int>(k);
        glm::ivec2 best(0);
        float bestScore = -1e9f;
        bool found = false;
        if (k == 0 && g.get(brief.entryCell) == -1) {
            best = brief.entryCell;
            found = true;
        } else {
            for (const glm::ivec2 c : brief.cells) {
                if (g.get(c) != -1) continue;
                const RoomKind kind = program[k].kind;
                float s = rng.range(0.0f, 0.6f);
                if (isPublic(kind)) s += 1.5f * frontness(c);
                else if (kind == RoomKind::Bath || kind == RoomKind::Kitchen) s += 1.2f * (1.0f - frontness(c));
                else s += 0.6f * (1.0f - frontness(c));
                // Room to grow: free cells round it, away from the other seeds.
                for (const glm::ivec2 n : kDirs)
                    if (g.get(c + n) == -1) s += 0.25f;
                for (const glm::ivec2 o : seeds) s -= 1.2f / static_cast<float>(1 + std::abs(o.x - c.x) + std::abs(o.y - c.y));
                if (s > bestScore) {
                    bestScore = s;
                    best = c;
                    found = true;
                }
            }
        }
        if (!found) continue;
        g.at(best) = room;
        plan.rooms[static_cast<size_t>(room)].cells.push_back(best);
        seeds.push_back(best);
    }
    auto grownSize = [&](int room) { return static_cast<int>(plan.rooms[static_cast<size_t>(room)].cells.size()); };

    // Rectangles first: each room in turn takes a whole free row beside it while that keeps it at most
    // its target, so rooms come out as rectangles where they can.
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t k = 0; k < program.size(); ++k) {
            const int room = firstGrown + static_cast<int>(k);
            PlanRoom& r = plan.rooms[static_cast<size_t>(room)];
            if (r.cells.empty() || grownSize(room) >= target[k]) continue;
            glm::ivec2 a = r.cells[0], b = r.cells[0];
            for (const glm::ivec2 c : r.cells) {
                a = glm::min(a, c);
                b = glm::max(b, c);
            }
            if ((b.x - a.x + 1) * (b.y - a.y + 1) != grownSize(room)) continue; // no longer a rectangle
            std::array<int, 4> order{ { 0, 1, 2, 3 } };
            for (int s = 3; s > 0; --s) std::swap(order[static_cast<size_t>(s)], order[rng.below(static_cast<uint32_t>(s + 1))]);
            for (const int d : order) {
                const glm::ivec2 n = kDirs[static_cast<size_t>(d)];
                std::vector<glm::ivec2> row;
                bool ok = true;
                if (n.x != 0) {
                    const int x = n.x > 0 ? b.x + 1 : a.x - 1;
                    for (int z = a.y; z <= b.y && ok; ++z) {
                        ok = g.get({ x, z }) == -1;
                        row.push_back({ x, z });
                    }
                } else {
                    const int z = n.y > 0 ? b.y + 1 : a.y - 1;
                    for (int x = a.x; x <= b.x && ok; ++x) {
                        ok = g.get({ x, z }) == -1;
                        row.push_back({ x, z });
                    }
                }
                if (!ok || grownSize(room) + static_cast<int>(row.size()) > target[k]) continue;
                for (const glm::ivec2 c : row) {
                    g.at(c) = room;
                    r.cells.push_back(c);
                }
                grew = true;
                break;
            }
        }
    }
    // Then any free cell beside a room still short of its size (an L).
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t k = 0; k < program.size(); ++k) {
            const int room = firstGrown + static_cast<int>(k);
            PlanRoom& r = plan.rooms[static_cast<size_t>(room)];
            if (r.cells.empty() || grownSize(room) >= target[k]) continue;
            glm::ivec2 pick(0);
            int most = 0;
            for (const glm::ivec2 c : r.cells)
                for (const glm::ivec2 n : kDirs) {
                    const glm::ivec2 e = c + n;
                    if (g.get(e) != -1) continue;
                    int touching = 0;
                    for (const glm::ivec2 m : kDirs) touching += g.get(e + m) == room ? 1 : 0;
                    if (touching > most) {
                        most = touching;
                        pick = e;
                    }
                }
            if (most == 0) continue;
            g.at(pick) = room;
            r.cells.push_back(pick);
            grew = true;
        }
    }
    // What is left goes to a room beside it, the living rooms first, a bathroom last.
    auto takerScore = [](RoomKind k) {
        switch (k) {
        case RoomKind::Living: return 5;
        case RoomKind::Hall:
        case RoomKind::Landing: return 4;
        case RoomKind::Bedroom: return 3;
        case RoomKind::Kitchen: return 2;
        case RoomKind::Bath: return 1;
        default: return 0;
        }
    };
    for (int pass = 0; pass < 64; ++pass) {
        bool left = false, took = false;
        for (const glm::ivec2 c : brief.cells) {
            if (g.get(c) != -1) continue;
            left = true;
            int best = -1, bestScore = 0;
            for (const glm::ivec2 n : kDirs) {
                const int o = g.get(c + n);
                if (o < 0) continue;
                const PlanRoom& r = plan.rooms[static_cast<size_t>(o)];
                // Grown rooms first; a fixed hall or landing may take one too; never a stair or a shop.
                const int s = takerScore(r.kind) + (o >= firstGrown ? 10 : 0);
                if (r.kind == RoomKind::Stair || r.kind == RoomKind::Shop) continue;
                if (s > bestScore) {
                    bestScore = s;
                    best = o;
                }
            }
            if (best < 0) continue;
            g.at(c) = best;
            plan.rooms[static_cast<size_t>(best)].cells.push_back(c);
            took = true;
        }
        if (!left || !took) break;
    }
    // Empty rooms (a seed found no cell) leave; the grid's numbers follow.
    {
        std::vector<int> renumber(plan.rooms.size(), -1);
        std::vector<PlanRoom> kept;
        for (size_t r = 0; r < plan.rooms.size(); ++r) {
            if (plan.rooms[r].cells.empty()) continue;
            renumber[r] = static_cast<int>(kept.size());
            kept.push_back(plan.rooms[r]);
        }
        plan.rooms = std::move(kept);
        for (int& o : g.owner)
            if (o >= 0) o = renumber[static_cast<size_t>(o)];
    }
    plan.entrance = g.get(brief.entryCell);
    if (plan.entrance < 0) plan.entrance = 0;
    // The fixed rooms (still first after the renumbering) have their own doors: the forced ones.
    const int fixedCount = static_cast<int>(std::count_if(brief.fixed.begin(), brief.fixed.end(), [&](const PlanRoom& f) {
        return std::any_of(f.cells.begin(), f.cells.end(), [&](glm::ivec2 c) { return contains(brief.cells, c); });
    }));
    carveCorridors(plan, g, brief, fixedCount);
    swapKindsToCirculation(plan, g, fixedCount);
    if (lastResort) bedroomsToCorridors(plan, g, fixedCount);

    // The edges between rooms, by pair.
    struct Pair {
        int a, b;
        std::vector<PlanWall> edges;
    };
    std::vector<Pair> pairs;
    for (const glm::ivec2 c : brief.cells)
        for (const glm::ivec2 n : { glm::ivec2(1, 0), glm::ivec2(0, 1) }) {
            const int a = g.get(c), b = g.get(c + n);
            if (a < 0 || b < 0 || a == b) continue;
            const int x = std::min(a, b), y = std::max(a, b);
            auto it = std::find_if(pairs.begin(), pairs.end(), [&](const Pair& p) { return p.a == x && p.b == y; });
            if (it == pairs.end()) {
                pairs.push_back({ x, y, {} });
                it = pairs.end() - 1;
            }
            it->edges.push_back({ c, n, false });
        }
    std::vector<PlanWall> doors = brief.forcedDoors;
    // The doors: a tree over the grown rooms from the entrance (Prim's, best door first), so every room
    // is reached and no wall gets two doors to the same room. Task 156i: first only doors out of the
    // circulation (hall, landing, corridor, living room), so every room that touches one gets its door
    // from it; then any door for what is left.
    std::vector<bool> reached(plan.rooms.size(), false);
    if (plan.entrance >= 0) reached[static_cast<size_t>(plan.entrance)] = true;
    for (int phase = 0; phase < 2; ++phase)
        for (;;) {
            int best = -1;
            float bestScore = -1e9f;
            for (size_t p = 0; p < pairs.size(); ++p) {
                const Pair& q = pairs[p];
                const bool ra = reached[static_cast<size_t>(q.a)], rb = reached[static_cast<size_t>(q.b)];
                if (ra == rb) continue;
                const int from = ra ? q.a : q.b, to = ra ? q.b : q.a;
                if (from < fixedCount || to < fixedCount) continue;
                const RoomKind fromKind = plan.rooms[static_cast<size_t>(from)].kind;
                if (phase == 0 && !isCirculation(fromKind)) continue;
                const float s = doorScore(fromKind, plan.rooms[static_cast<size_t>(to)].kind) + rng.range(0.0f, 0.2f);
                if (s > bestScore) {
                    bestScore = s;
                    best = static_cast<int>(p);
                }
            }
            if (best < 0) break;
            Pair& q = pairs[static_cast<size_t>(best)];
            reached[static_cast<size_t>(q.a)] = reached[static_cast<size_t>(q.b)] = true;
            // The door on the pair's middle edge.
            doors.push_back(q.edges[q.edges.size() / 2]);
        }
    for (const Pair& q : pairs)
        for (const PlanWall& e : q.edges) {
            PlanWall w = e;
            const auto forced = std::find_if(doors.begin(), doors.end(), [&](const PlanWall& d) { return sameEdge(d, e); });
            w.door = forced != doors.end();
            w.open = w.door && forced->open;
            w.lift = w.door && forced->lift;
            plan.walls.push_back(w);
        }
    return plan;
}

std::vector<int> roomsWithoutWayIn(const StoreyPlan& plan) {
    std::vector<int> out;
    for (size_t r = 0; r < plan.rooms.size(); ++r) {
        if (!needsCirculation(plan.rooms[r].kind)) continue;
        bool way = false;
        for (const PlanWall& w : plan.walls) {
            if (!w.door) continue;
            const int a = plan.roomAt(w.cell), b = plan.roomAt(w.cell + w.dir);
            const int o = a == static_cast<int>(r) ? b : b == static_cast<int>(r) ? a : -1;
            if (o < 0) continue;
            const RoomKind other = plan.rooms[static_cast<size_t>(o)].kind;
            // A bathroom off a bedroom is its en-suite (off an office: the office's own toilet).
            if (isCirculation(other) || (plan.rooms[r].kind == RoomKind::Bath && opensOffSuite(other))) way = true;
        }
        if (!way) out.push_back(static_cast<int>(r));
    }
    return out;
}

size_t passageBedrooms(const StoreyPlan& plan) {
    size_t n = 0;
    for (size_t r = 0; r < plan.rooms.size(); ++r) {
        if (plan.rooms[r].kind != RoomKind::Bedroom) continue;
        int doors = 0;
        for (const PlanWall& w : plan.walls)
            if ((w.door || w.open) && (plan.roomAt(w.cell) == static_cast<int>(r) || plan.roomAt(w.cell + w.dir) == static_cast<int>(r))) ++doors;
        if (doors > 1) ++n;
    }
    return n;
}

StoreyPlan planStorey(const StoreyBrief& brief, const std::vector<RoomWant>& program, khy::Rng& rng) {
    // Task 156i: Lopes et al. 2010 grow a plan several times and keep the best; here the first whose
    // rooms all reach the circulation (roomsWithoutWayIn), else the one with fewest left without.
    constexpr int kTries = 32;
    StoreyPlan best;
    size_t bestBad = static_cast<size_t>(-1);
    for (int t = 0; t < 2 * kTries && bestBad > 0; ++t) {
        // The second half of the tries may turn a spare bedroom into a corridor (bedroomsToCorridors).
        StoreyPlan plan = planStoreyOnce(brief, program, rng, t >= kTries);
        // Task 156m: then the fewest bedrooms people walk through (no bed fits a small one with its doorways free).
        const size_t bad = (roomsWithoutWayIn(plan).size() + (planConnected(plan) ? 0u : 100u)) * 16u + passageBedrooms(plan);
        if (bad < bestBad) {
            bestBad = bad;
            best = std::move(plan);
        }
    }
    return best;
}

bool planConnected(const StoreyPlan& plan) {
    if (plan.rooms.empty()) return true;
    std::vector<bool> seen(plan.rooms.size(), false);
    std::vector<int> todo{ plan.entrance };
    seen[static_cast<size_t>(plan.entrance)] = true;
    while (!todo.empty()) {
        const int r = todo.back();
        todo.pop_back();
        for (const PlanWall& w : plan.walls) {
            if (!w.door) continue;
            const int a = plan.roomAt(w.cell), b = plan.roomAt(w.cell + w.dir);
            const int o = a == r ? b : b == r ? a : -1;
            if (o < 0 || seen[static_cast<size_t>(o)]) continue;
            seen[static_cast<size_t>(o)] = true;
            todo.push_back(o);
        }
    }
    for (size_t r = 0; r < plan.rooms.size(); ++r)
        if (!seen[r] && plan.rooms[r].kind != RoomKind::Shop) return false;
    return true;
}

// ---- Furniture -------------------------------------------------------------------------------------

namespace {

struct Box {
    glm::vec2 lo, hi;
};
bool overlaps(const Box& a, const Box& b) { return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y; }

Box footprint(glm::vec2 at, glm::vec2 facing, glm::vec2 size) {
    const glm::vec2 half = std::fabs(facing.y) > 0.5f ? glm::vec2(size.x, size.y) * 0.5f : glm::vec2(size.y, size.x) * 0.5f;
    return { at - half, at + half };
}

// A doorway's room to swing and walk through, on both sides of its edge.
Box doorZone(const PlanWall& w, float alongHalf = 0.75f, float depth = 1.0f) {
    const float M = kKitModule;
    const glm::vec2 c0 = glm::vec2(w.cell) * M;
    const glm::vec2 mid = c0 + glm::vec2(0.5f * M) + glm::vec2(w.dir) * (0.5f * M);
    const glm::vec2 along(std::fabs(static_cast<float>(w.dir.y)), std::fabs(static_cast<float>(w.dir.x)));
    const glm::vec2 across(std::fabs(static_cast<float>(w.dir.x)), std::fabs(static_cast<float>(w.dir.y)));
    // An open edge (a stair's side) is a way through its whole width.
    const glm::vec2 half = along * (w.open ? 0.5f * M - kKitWallHalf : alongHalf) + across * depth;
    return { mid - half, mid + half };
}

} // namespace

namespace {
// The first piece was placed (its middle is where the room's first piece went).
bool haveFirst(const std::vector<PlanFurniture>& out, glm::vec2 firstAt) { return !out.empty() && glm::length(out[0].at - firstAt) < 1e-3f; }
} // namespace

bool footprintInRoom(const PlanRoom& room, glm::vec2 at, glm::vec2 facing, glm::vec2 size, float margin) {
    const Box b = footprint(at, facing, size);
    const glm::vec2 lo = b.lo - glm::vec2(margin), hi = b.hi + glm::vec2(margin);
    const float M = kKitModule;
    const glm::ivec2 c0(static_cast<int>(std::floor(lo.x / M)), static_cast<int>(std::floor(lo.y / M)));
    const glm::ivec2 c1(static_cast<int>(std::floor((hi.x - 1e-4f) / M)), static_cast<int>(std::floor((hi.y - 1e-4f) / M)));
    for (int j = c0.y; j <= c1.y; ++j)
        for (int i = c0.x; i <= c1.x; ++i)
            if (!contains(room.cells, { i, j })) return false;
    return true;
}

std::vector<PlanFurniture> furnishPlan(const StoreyPlan& plan, int roomIndex, uint32_t look) { return furnishPlan(plan, roomIndex, look, defaultTownRules().interiors); }

std::vector<PlanFurniture> furnishPlan(const StoreyPlan& plan, int roomIndex, uint32_t look, const InteriorRules& rules, const FurnitureAccept& accept) {
    std::vector<PlanFurniture> out;
    if (roomIndex < 0 || roomIndex >= static_cast<int>(plan.rooms.size())) return out;
    const PlanRoom& room = plan.rooms[static_cast<size_t>(roomIndex)];
    const float M = kKitModule, wall = kKitWallHalf + rules.wallGap;
    // What may not be covered: every doorway's way through (the room's own and its neighbours').
    std::vector<Box> blocked;
    for (const PlanWall& w : plan.walls)
        if (w.door) blocked.push_back(doorZone(w, rules.doorAlong, rules.doorDepth));
    for (const PlanWall& w : plan.outerDoors) blocked.push_back(doorZone(w, rules.doorAlong, rules.doorDepth));
    const size_t doorZones = blocked.size();
    // The room's walls: each cell edge on its outline, but not a doorway; whether it is blank (another
    // room's wall inside, or a party wall) or the outside (windows).
    struct Edge {
        glm::vec2 mid;
        glm::vec2 inward; // into the room
        bool blank;
    };
    std::vector<Edge> edges;
    for (const glm::ivec2 c : room.cells)
        for (const glm::ivec2 n : kDirs) {
            const glm::ivec2 e = c + n;
            if (contains(room.cells, e)) continue;
            const PlanWall w{ c, n, false };
            const auto here = std::find_if(plan.walls.begin(), plan.walls.end(), [&](const PlanWall& x) { return sameEdge(x, w); });
            if (here != plan.walls.end() && here->door) continue;
            if (std::any_of(plan.outerDoors.begin(), plan.outerDoors.end(), [&](const PlanWall& x) { return sameEdge(x, w); })) continue;
            const bool inside = here != plan.walls.end();
            const bool party = contains(plan.blankBeyond, e);
            // An edge with no wall at all (open to a room of no wall: shouldn't be) is skipped.
            if (!inside && plan.roomAt(e) >= 0) continue;
            const glm::vec2 mid = (glm::vec2(c) + glm::vec2(0.5f)) * M + glm::vec2(n) * (0.5f * M);
            edges.push_back({ mid, -glm::vec2(n), inside || party });
        }
    khy::Rng rng(static_cast<uint64_t>(look) * 2654435761ull + static_cast<uint64_t>(roomIndex) * 97u + 1u);
    // The room kind's rule (TownRules.h): its pieces, the small room's when it has one cell.
    const RoomRule* rule = rules.ruleFor(room.kind);
    if (!rule) return out;
    std::vector<FurnitureRule> items = room.cells.size() == 1 && !rule->smallItems.empty() ? rule->smallItems : rule->items;
    // Task 156m: an open-plan living room takes the kitchen's pieces after its own.
    if (room.kitchenCorner)
        if (const RoomRule* kitchen = rules.ruleFor(RoomKind::Kitchen)) items.insert(items.end(), kitchen->items.begin(), kitchen->items.end());
    glm::vec2 lastAt(0.0f);
    bool haveLast = false;
    glm::vec2 firstAt(0.0f), firstFacing(0.0f);
    for (size_t k = 0; k < items.size(); ++k) {
        const FurnitureRule& base = items[k];
        float bestScore = -1e9f;
        PlanFurniture best;
        Box bestBox{}, bestClear{};
        FurnitureRule it = base;
        // Task 156m: every spot it fits at this size, best first; the first `accept` takes (a person can still walk to
        // every room and every piece with it there), else the next size down.
        struct Spot {
            float score;
            PlanFurniture f;
            Box box, clear;
        };
        std::vector<Spot> spots;
        for (const float scale : khy::steps<float>(1.0f, base.minScale - 1e-3f, -std::max(rules.shrinkStep, 0.01f))) {
        if (bestScore > -1e8f) break;
        spots.clear();
        it.size = base.size * scale;
        for (const Edge& e : edges) {
            if (it.tall && !e.blank) continue;
            const glm::vec2 along(e.inward.y, -e.inward.x);
            for (const float t : khy::steps<float>(-0.75f, 0.751f, 0.25f)) {
                const glm::vec2 at = e.mid + along * t + e.inward * (wall + 0.5f * it.size.y);
                if (!footprintInRoom(room, at, e.inward, it.size, kKitWallHalf)) continue;
                const Box b = footprint(at, e.inward, it.size);
                bool ok = true;
                for (const Box& x : blocked) ok = ok && !overlaps(b, x);
                if (!ok) continue;
                // Room in front of it, kept clear of what comes later (a bed you can get into).
                const Box clear = footprint(at + e.inward * (0.5f * (it.size.y + it.front)), e.inward, { it.size.x, std::max(it.front, 0.01f) });
                float s = rng.range(0.0f, 0.3f);
                // The first piece faces the room's middle; the bedside table goes beside the bed; the
                // kitchen's pieces run on from the last; the bookshelf away from the couch.
                if (k > 0 && room.kind == RoomKind::Bedroom && k == 1) s -= glm::length(at - firstAt) - 0.5f * (it.size.x + items[0].size.x);
                if (room.kind == RoomKind::Kitchen && haveLast) s -= 0.8f * glm::length(at - lastAt);
                if (room.kind == RoomKind::Living && k == 1) s += 0.2f * glm::length(at - firstAt);
                // Away from the doorways (beds and couches the most).
                for (const Box& x : blocked) {
                    const glm::vec2 c = (x.lo + x.hi) * 0.5f;
                    s += (k == 0 ? 0.25f : 0.05f) * std::min(glm::length(at - c), 4.0f);
                }
                PlanFurniture f;
                f.model = it.model;
                f.at = at;
                f.facing = e.inward;
                f.size = it.size;
                f.scale = it.size.x / std::max(base.size.x, 0.01f);
                f.room = roomIndex;
                spots.push_back({ s, f, b, clear });
            }
        }
        std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
        for (const Spot& sp : spots) {
            if (accept && !accept(out, sp.f)) continue;
            bestScore = sp.score;
            best = sp.f;
            bestBox = sp.box;
            bestClear = sp.clear;
            break;
        }
        }
        if (bestScore <= -1e8f) continue;
        out.push_back(best);
        // Pieces never overlap (a hand's gap), nor sit in the room another needs in front.
        blocked.push_back({ bestBox.lo - glm::vec2(rules.pieceGap), bestBox.hi + glm::vec2(rules.pieceGap) });
        if (it.front > 0.0f) blocked.push_back(bestClear);
        lastAt = best.at;
        haveLast = true;
        if (k == 0) {
            firstAt = best.at;
            firstFacing = best.facing;
        }
    }
    // A rug in front of the couch or the bed, on the floor (nothing stands on it but their feet).
    if (rule->rug && room.cells.size() >= 2 && !out.empty()) {
        const glm::vec2 at = firstAt + firstFacing * (room.kind == RoomKind::Living ? 1.35f : 1.4f);
        const glm::vec2 size(1.8f, 1.2f);
        if (footprintInRoom(room, at, firstFacing, size, kKitWallHalf + 0.1f)) {
            PlanFurniture rug;
            rug.model = look % 2 == 0 ? "SM_Prop_Rug_01" : "SM_Prop_Rug_02";
            rug.at = at;
            rug.facing = firstFacing;
            rug.size = size;
            rug.room = roomIndex;
            out.push_back(rug);
        }
    }
    // Task 156d: the room's middle piece in front of the first (a coffee table before the couch), on the
    // rug, a step's room between them, clear of the doorways and of the other pieces.
    if (!rule->centre.model.empty() && room.cells.size() >= 2 && !out.empty() && out[0].room == roomIndex && haveFirst(out, firstAt)) {
        const glm::vec2 size = rule->centre.size;
        const glm::vec2 at = firstAt + firstFacing * (0.5f * out[0].size.y + 0.45f + 0.5f * size.y);
        const Box b = footprint(at, firstFacing, size);
        bool ok = footprintInRoom(room, at, firstFacing, size, kKitWallHalf + 0.1f);
        for (size_t i = 0; ok && i < doorZones; ++i) ok = !overlaps(b, blocked[i]);
        for (const PlanFurniture& f : out)
            if (ok && f.model.find("Rug") == std::string::npos) ok = !overlaps(b, footprint(f.at, f.facing, f.size));
        if (ok) {
            PlanFurniture c;
            c.model = rule->centre.model;
            c.at = at;
            c.facing = -firstFacing; // facing the couch
            c.size = size;
            c.room = roomIndex;
            out.push_back(c);
        }
    }
    if (room.kind == RoomKind::Bath && !out.empty()) {
        const glm::vec2 at = out[0].at + out[0].facing * 0.85f;
        if (footprintInRoom(room, at, out[0].facing, { 1.0f, 0.6f }, kKitWallHalf + 0.05f)) {
            PlanFurniture rug;
            rug.model = "SM_Prop_BathroomRug_01";
            rug.at = at;
            rug.facing = out[0].facing;
            rug.size = { 1.0f, 0.6f };
            rug.room = roomIndex;
            out.push_back(rug);
        }
    }
    return out;
}

} // namespace khy_crowd
