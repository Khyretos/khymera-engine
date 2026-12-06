#include "TownGrammar.h"

#include "FloorPlan.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace khy_crowd {

float blockDensity(glm::vec2 block, glm::vec2 centre, float radius) {
    const float d = glm::length(block - centre) / std::max(radius, 0.001f);
    return std::clamp(1.0f - d, 0.0f, 1.0f);
}

namespace {

// The old town's ring (task 133): three 2 x 2 shops a side, each side owning the corner at its end.
std::vector<ShopLot> ring(khy::Rng& rng, int floors) {
    static constexpr std::array<glm::ivec2, 12> kCells{ { { 4, 2 }, { 6, 2 }, { 8, 2 }, { 8, 4 }, { 8, 6 }, { 8, 8 }, { 6, 8 }, { 4, 8 }, { 2, 8 }, { 2, 6 }, { 2, 4 }, { 2, 2 } } };
    static constexpr std::array<uint8_t, 4> kSide{ { kSideMinusZ, kSidePlusX, kSidePlusZ, kSideMinusX } };
    std::vector<ShopLot> out;
    for (size_t k = 0; k < kCells.size(); ++k) {
        ShopLot lot;
        lot.unit.cell = kCells[k];
        lot.unit.size = glm::ivec2(2);
        lot.unit.storeys = floors + 1;
        lot.unit.use = KitUse::Shop;
        lot.unit.look = static_cast<uint8_t>(rng.below(20));
        lot.unit.doorCell = static_cast<int>(rng.below(2));
        lot.corner = k % 3 == 2;
        lot.streetSides = kSide[k / 3];
        if (lot.corner) lot.streetSides |= kSide[(k / 3 + 1) % 4];
        out.push_back(lot);
    }
    return out;
}

// Widths (cells) that split a side's `length` between its two corners: one lot, or two narrow ones.
std::vector<int> splitFrontage(khy::Rng& rng, int length) {
    if (length <= 0) return {};
    if (length == 4 && rng.chance(0.5f)) return { 2, 2 };
    if (length == 5) return rng.chance(0.5f) ? std::vector<int>{ 2, 3 } : std::vector<int>{ 3, 2 };
    if (length >= 6) return { 3, length - 3 };
    return { length };
}

// The street edges round a unit at the ground (what buildKit numbers its door by).
int streetEdges(const ShopLot& lot) {
    int n = 0;
    if (lot.streetSides & (kSideMinusZ | kSidePlusZ)) n += lot.unit.size.x * (((lot.streetSides & kSideMinusZ) ? 1 : 0) + ((lot.streetSides & kSidePlusZ) ? 1 : 0));
    if (lot.streetSides & (kSideMinusX | kSidePlusX)) n += lot.unit.size.y * (((lot.streetSides & kSideMinusX) ? 1 : 0) + ((lot.streetSides & kSidePlusX) ? 1 : 0));
    return std::max(1, n);
}

} // namespace

std::vector<ShopLot> shopsBlockLots(khy::Rng& rng, float density, bool varied, int floors, const ShopRules& rules) {
    if (!varied) return ring(rng, floors);
    constexpr int lo = kBuildFirst, hi = kBuildFirst + kBuildCells; // the buildable cells [lo, hi)
    // The four corners (SW, SE, NE, NW): each 2 or 3 cells along x and along z, on its own.
    std::array<glm::ivec2, 4> c{};
    for (glm::ivec2& k : c) k = glm::ivec2(rng.chance(rules.cornerThreeChance) ? 3 : 2, rng.chance(rules.cornerThreeChance) ? 3 : 2);
    std::vector<ShopLot> out;
    auto lot = [&](glm::ivec2 cell, glm::ivec2 size, uint8_t sides, bool corner) {
        ShopLot l;
        l.unit.cell = cell;
        l.unit.size = size;
        l.unit.use = KitUse::Shop;
        l.streetSides = sides;
        l.corner = corner;
        out.push_back(l);
    };
    lot({ lo, lo }, c[0], kSideMinusZ | kSideMinusX, true);
    lot({ hi - c[1].x, lo }, c[1], kSideMinusZ | kSidePlusX, true);
    lot({ hi - c[2].x, hi - c[2].y }, c[2], kSidePlusZ | kSidePlusX, true);
    lot({ lo, hi - c[3].y }, c[3], kSidePlusZ | kSideMinusX, true);
    // Between the corners: each side's lots no deeper than its shallower corner, so none share a cell.
    auto depthFor = [&](int most) { return most >= 3 && rng.chance(0.5f) ? 3 : 2; };
    {
        const int d = depthFor(std::min(c[0].y, c[1].y));
        int x = lo + c[0].x;
        for (int w : splitFrontage(rng, hi - c[1].x - x)) { lot({ x, lo }, { w, d }, kSideMinusZ, false); x += w; }
    }
    {
        const int d = depthFor(std::min(c[1].x, c[2].x));
        int z = lo + c[1].y;
        for (int w : splitFrontage(rng, hi - c[2].y - z)) { lot({ hi - d, z }, { d, w }, kSidePlusX, false); z += w; }
    }
    {
        const int d = depthFor(std::min(c[2].y, c[3].y));
        int x = lo + c[3].x;
        for (int w : splitFrontage(rng, hi - c[2].x - x)) { lot({ x, hi - d }, { w, d }, kSidePlusZ, false); x += w; }
    }
    {
        const int d = depthFor(std::min(c[3].x, c[0].x));
        int z = lo + c[0].y;
        for (int w : splitFrontage(rng, hi - c[3].y - z)) { lot({ lo, z }, { d, w }, kSideMinusX, false); z += w; }
    }
    // Heights from the block's density (2 storeys at the town's edge to 5 in its middle), a storey
    // either way a lot, corners one taller; then each lot's look.
    const float base = rules.baseStoreys + rules.densityStoreys * std::clamp(density, 0.0f, 1.0f);
    for (ShopLot& l : out) {
        KitUnit& u = l.unit;
        u.storeys = std::clamp(static_cast<int>(std::lround(base + rng.range(-rules.storeyJitter, rules.storeyJitter))) + (l.corner ? rules.cornerExtra : 0), rules.minStoreys,
                               std::max(rules.minStoreys, rules.maxStoreys));
        u.look = static_cast<uint8_t>(rng.below(20));
        u.style = static_cast<uint8_t>(rng.below(kFacadeStyles));
        u.rhythm = static_cast<uint8_t>(rng.below(kKitRhythms));
        // Five storeys and up: the top floor steps back from each street side the lot is 3 cells deep
        // from (2 cells stay: a flat's room), over a terrace with its parapet.
        if (u.storeys >= rules.setbackFrom) {
            uint8_t sides = 0;
            if ((l.streetSides & (kSideMinusZ | kSidePlusZ)) && u.size.y >= rules.setbackMinDepth) sides |= l.streetSides & (kSideMinusZ | kSidePlusZ);
            if ((l.streetSides & (kSideMinusX | kSidePlusX)) && u.size.x >= rules.setbackMinDepth) sides |= l.streetSides & (kSideMinusX | kSidePlusX);
            if (sides) {
                u.setbackFrom = u.storeys - 1;
                u.setbackSides = sides;
            }
        }
        u.doorCell = static_cast<int>(rng.below(static_cast<uint32_t>(std::min(streetEdges(l), 3))));
    }
    return out;
}

glm::ivec2 lotStreetDir(uint8_t sides) {
    if (sides & kSideMinusZ) return { 0, -1 };
    if (sides & kSidePlusZ) return { 0, 1 };
    if (sides & kSidePlusX) return { 1, 0 };
    return { -1, 0 };
}

void addStairCores(std::vector<ShopLot>& lots, khy::Rng& rng, const ApartmentRules& rules) {
    for (ShopLot& l : lots) {
        KitUnit& u = l.unit;
        const bool alongX = (l.streetSides & (kSideMinusZ | kSidePlusZ)) != 0; // the frontage runs along x
        const int frontage = alongX ? u.size.x : u.size.y;
        const int depth = alongX ? u.size.y : u.size.x;
        const bool atEnd = rng.chance(rules.coreAtEndChance); // drawn for every lot, so one lot's core leaves the next's alone
        // Task 156i: every building of two storeys or more is reached to its top (Kees 2026-11-15: "if you
        // want to reach the last floor, you should be able to reach that, whether it's by stairs or by
        // elevator"): corners and two-cell lots get a core too (rules: core_on_corners, core_min_frontage 2).
        if ((l.corner && !rules.coreOnCorners) || frontage < std::max(2, rules.coreMinFrontage) || u.storeys < std::max(2, rules.coreMinStoreys)) continue;
        // The street side (lotStreetDir: the same one planUnit and the town use) and the way to it.
        const glm::ivec2 toStreet = lotStreetDir(l.streetSides);
        const glm::ivec2 lo = u.cell, hi = u.cell + u.size;
        glm::ivec2 c0 = lo, c1 = hi;
        if (alongX) {
            c0.x = atEnd ? hi.x - 1 : lo.x;
            c1.x = c0.x + 1;
        } else {
            c0.y = atEnd ? hi.y - 1 : lo.y;
            c1.y = c0.y + 1;
        }
        l.coreLo = c0;
        l.coreHi = c1;
        // The stair at the back of the column, opening to the street side; the door at its front.
        const glm::ivec2 back = toStreet.x > 0 || toStreet.y > 0 ? c0 : c1 - glm::ivec2(1);
        const glm::ivec2 front = toStreet.x > 0 || toStreet.y > 0 ? c1 - glm::ivec2(1) : c0;
        u.stairCell = back;
        u.stairOpen = toStreet;
        u.entryCell = u.use == KitUse::Office ? glm::ivec2(-1) : front; // an office is entered by its lobby's glass door
        // The shop's door among the frontage's other cells.
        u.doorCell = std::min(u.doorCell, frontage - 2);
        // Task 156i: a lift beside the stair, against the back wall in the next column in, its door to the
        // street side onto a lobby cell that joins the landing (Hahn, Bhatt and Bidarra 2006, as Lopes et al.
        // 2010 tell it: what spans the floors, the lift shafts and the stairs, is placed first, then each
        // floor is split round it). Kept to the back so the floor round it stays one piece: a lift in the
        // middle of a small floor cut its back row off. Offices (their ground floor is all lobby) need 2
        // cells of frontage (the core and the lift beside it) and 3 of depth, or 3 and 2; tall flats 4 of
        // frontage (the core, the lift, two more for the shop and the flat) and 3 of depth.
        const bool tall = u.storeys >= std::max(2, rules.elevatorFromStoreys);
        const bool office = u.use == KitUse::Office;
        const bool officeFits = office && ((depth >= 3 && frontage >= 2) || (depth >= 2 && frontage >= 3));
        if (rules.elevators && (officeFits || (tall && depth >= 3 && frontage >= 4))) {
            const glm::ivec2 inward = alongX ? glm::ivec2(c0.x == lo.x ? 1 : -1, 0) : glm::ivec2(0, c0.y == lo.y ? 1 : -1);
            u.elevatorCell = back + inward;
            u.elevatorOpen = toStreet;
        }
        // A setback (the top floor stepped back from a street) never takes the stair, the landing at its
        // top or the lift: that side keeps its full depth, so the stair reaches the top floor.
        if (u.setbackFrom > 0) {
            auto takes = [&](uint8_t side, glm::ivec2 c) {
                return c.x >= 0 && (((side & kSideMinusZ) && c.y == lo.y) || ((side & kSidePlusZ) && c.y == hi.y - 1) || ((side & kSideMinusX) && c.x == lo.x) ||
                                    ((side & kSidePlusX) && c.x == hi.x - 1));
            };
            for (const uint8_t side : { kSidePlusZ, kSidePlusX, kSideMinusZ, kSideMinusX })
                if ((u.setbackSides & side) && (takes(side, u.stairCell) || takes(side, u.stairCell + u.stairOpen) || takes(side, u.elevatorCell) ||
                                              (u.elevatorCell.x >= 0 && takes(side, u.elevatorCell + u.elevatorOpen))))
                    u.setbackSides = static_cast<uint8_t>(u.setbackSides & ~side);
            if (u.setbackSides == 0) u.setbackFrom = 0;
        }
    }
}

std::vector<HouseLot> suburbBlockLots(khy::Rng& rng, const HouseRules& rules) {
    constexpr int lo = kBuildFirst, hi = kBuildFirst + kBuildCells, mid = (lo + hi) / 2;
    // The quarters (SW, SE, NE, NW) and the two streets each may face.
    struct Quarter {
        glm::ivec2 cell;
        glm::ivec2 faceA, faceB;
    };
    const std::array<Quarter, 4> q{ { { { lo, lo }, { 0, -1 }, { -1, 0 } },
                                      { { mid, lo }, { 0, -1 }, { 1, 0 } },
                                      { { mid, mid }, { 0, 1 }, { 1, 0 } },
                                      { { lo, mid }, { 0, 1 }, { -1, 0 } } } };
    std::vector<HouseLot> out;
    for (const Quarter& k : q) {
        HouseLot h;
        h.lotCell = k.cell;
        h.lotSize = glm::ivec2(mid - lo);
        h.face = rng.chance(0.5f) ? k.faceA : k.faceB;
        const int w = rng.chance(rules.wideChance) ? 3 : 2; // along the front
        h.storeys = rng.chance(w == 2 ? rules.twoStoreysNarrow : rules.twoStoreysWide) ? 2 : 1;
        // Front to back: the quarter's 4 cells hold a front garden, the house, a back garden.
        constexpr int d = 2;
        h.style = static_cast<uint8_t>(rng.below(kFacadeStyles));
        h.rhythm = static_cast<uint8_t>(rng.below(2)); // plain or alternating windows: a house, not an office
        h.look = static_cast<uint8_t>(rng.below(20));
        h.doorCell = w == 3 ? 1 : static_cast<int>(rng.below(2));
        // The house: a front garden of one cell, hugging the block's outside corner of its quarter, so
        // the gaps to its neighbours open towards the block's middle.
        const glm::ivec2 lotLo = h.lotCell, lotHi = h.lotCell + h.lotSize;
        const bool outerX = lotLo.x == lo; // the quarter's outside along x is at lo (else at hi)
        const bool outerZ = lotLo.y == lo;
        glm::ivec2 size = h.face.y != 0 ? glm::ivec2(w, d) : glm::ivec2(d, w);
        glm::ivec2 cell;
        if (h.face.y != 0) { // facing a street along x: one cell back from it, at the block's outer x
            cell.y = h.face.y < 0 ? lotLo.y + 1 : lotHi.y - 1 - size.y;
            cell.x = outerX ? lotLo.x : lotHi.x - size.x;
        } else {
            cell.x = h.face.x < 0 ? lotLo.x + 1 : lotHi.x - 1 - size.x;
            cell.y = outerZ ? lotLo.y : lotHi.y - size.y;
        }
        h.cell = cell;
        h.size = size;
        out.push_back(h);
    }
    return out;
}

KitPlan housePlan(const HouseLot& lot, glm::vec3 blockOrigin, const HouseRules& rules) {
    const float M = kKitModule;
    const glm::vec2 c0 = glm::vec2(lot.cell) * M, c1 = glm::vec2(lot.cell + lot.size) * M;
    KitPlan plan;
    plan.frontOnly = glm::ivec2(0, 1);
    // The plan's +z to the house's street: kitToWorld turns (x, z) by yaw to (x cos + z sin, -x sin + z cos).
    glm::vec2 origin;
    if (lot.face == glm::ivec2(0, 1)) {
        plan.yaw = 0.0f;
        origin = c0;
        plan.cells = lot.size;
    } else if (lot.face == glm::ivec2(0, -1)) {
        plan.yaw = 180.0f;
        origin = c1;
        plan.cells = lot.size;
    } else if (lot.face == glm::ivec2(1, 0)) {
        plan.yaw = 90.0f;
        origin = { c0.x, c1.y };
        plan.cells = { lot.size.y, lot.size.x };
    } else {
        plan.yaw = -90.0f;
        origin = { c1.x, c0.y };
        plan.cells = { lot.size.y, lot.size.x };
    }
    plan.origin = blockOrigin + glm::vec3(origin.x, 0.0f, origin.y);
    KitUnit u;
    u.size = plan.cells;
    u.storeys = lot.storeys;
    u.use = KitUse::House;
    u.style = lot.style;
    u.rhythm = lot.rhythm;
    u.look = lot.look;
    u.doorCell = lot.doorCell;
    // Task 156c: two storeys, a stair behind the front door, climbing from the hall to the back.
    // Task 156c: two storeys, a stair at the back, opening to the front row: right behind the front door
    // (HouseRules::stairBehindDoor), else in the back corner.
    if (lot.storeys >= 2) {
        u.stairCell = { rules.stairBehindDoor ? std::clamp(lot.doorCell, 0, plan.cells.x - 1) : 0, 0 };
        u.stairOpen = { 0, 1 };
    }
    plan.units.push_back(u);
    return plan;
}

std::vector<StoreyPlan> planUnit(const KitPlan& plan, size_t u, const ShopLot* lot, khy::Rng& rng, const std::vector<FlatType>* flatTypes) {
    const std::vector<FlatType>& types = flatTypes ? *flatTypes : defaultFlatTypes();
    const KitUnit& k = plan.units[u];
    std::vector<StoreyPlan> out(static_cast<size_t>(std::max(0, k.storeys)));
    const bool stair = k.stairCell.x >= 0;
    const bool lift = k.elevatorCell.x >= 0;
    const bool office = k.use == KitUse::Office;
    const glm::ivec2 front = lot ? glm::ivec2(0) : plan.frontOnly;
    // Another unit's cells beside this storey: the wall there is blank.
    auto blankBeyond = [&](int s) {
        std::vector<glm::ivec2> cells;
        for (size_t o = 0; o < plan.units.size(); ++o) {
            if (o == u) continue;
            for (const glm::ivec2 c : kitStoreyCells(plan.units[o], s)) cells.push_back(c);
        }
        return cells;
    };
    const auto inCore = [&](glm::ivec2 c) {
        return lot && lot->coreLo.x >= 0 && c.x >= lot->coreLo.x && c.y >= lot->coreLo.y && c.x < lot->coreHi.x && c.y < lot->coreHi.y;
    };
    // The street side of a shop's lot (its first, as addStairCores'), and the way from the core into the lot.
    const glm::ivec2 toStreet = lot ? lotStreetDir(lot->streetSides) : glm::ivec2(0, -1);
    for (int s = 0; s < k.storeys; ++s) {
        StoreyBrief brief;
        brief.cells = kitStoreyCells(k, s);
        brief.front = lot ? toStreet : front;
        brief.flat = s;
        if (lot) brief.blankBeyond = blankBeyond(s);
        std::vector<RoomWant> program;
        bool flatHere = false; // task 156m
        PlanRoom stairRoom;
        stairRoom.kind = RoomKind::Stair;
        if (stair) {
            stairRoom.cells.push_back(k.stairCell);
            brief.fixed.push_back(stairRoom);
            brief.forcedDoors.push_back({ k.stairCell, k.stairOpen, true, true }); // the stair's open side: no wall
        }
        // Task 156i: the lift's shaft on every storey, its door onto the landing (forced: never a wall).
        auto addLift = [&]() {
            if (!lift) return;
            PlanRoom shaft;
            shaft.kind = RoomKind::Elevator;
            shaft.cells.push_back(k.elevatorCell);
            brief.fixed.push_back(shaft);
            brief.forcedDoors.push_back({ k.elevatorCell, k.elevatorOpen, true, false, true });
        };
        if (!lot) {
            // A house: in by the front door (its module on the front row), up the stair to the landing.
            const glm::ivec2 door(std::clamp(k.doorCell, 0, k.size.x - 1) + k.cell.x, k.cell.y + k.size.y - 1);
            const int free = static_cast<int>(brief.cells.size()) - (stair ? 1 : 0);
            if (s == 0) {
                brief.entryCell = door;
                brief.outerDoors.push_back({ door, { 0, 1 }, true });
                program = roomProgram(k.storeys == 1 ? Program::HouseOnly : Program::HouseGround, free);
            } else {
                brief.entryCell = k.stairCell + k.stairOpen;
                program = roomProgram(Program::HouseUpper, free);
            }
        } else if (lot->coreLo.x >= 0) {
            // The core: the hall (ground) or the landing over it, then the shop (an office's lobby) or the
            // flat (the offices) beside them.
            PlanRoom core, rest;
            core.kind = s == 0 ? RoomKind::Hall : RoomKind::Landing;
            rest.kind = office ? RoomKind::Hall : RoomKind::Shop;
            for (const glm::ivec2 c : brief.cells) {
                if (c == k.stairCell || (lift && c == k.elevatorCell)) continue;
                // The core's column, and the lift's lobby cell in front of its door.
                if (inCore(c) || (office && s == 0) || (lift && c == k.elevatorCell + k.elevatorOpen)) core.cells.push_back(c);
                else if (s == 0) rest.cells.push_back(c);
            }
            brief.fixed.push_back(core);
            addLift();
            if (s == 0) {
                if (!office) brief.fixed.push_back(rest);
                brief.entryCell = office ? core.cells.front() : k.entryCell;
                if (k.entryCell.x >= 0 && !office) brief.outerDoors.push_back({ k.entryCell, toStreet, true });
            } else {
                // The flat's door off the landing: by the stair's top, or (with a lift there) the core's
                // street end, so the lift's door and the flat's never share a cell of the landing.
                const bool alongX = toStreet.y != 0; // the frontage runs along x: the core is a column of x
                const glm::ivec2 side = alongX ? glm::ivec2(lot->coreLo.x == k.cell.x ? 1 : -1, 0) : glm::ivec2(0, lot->coreLo.y == k.cell.y ? 1 : -1);
                glm::ivec2 landing = k.stairCell + k.stairOpen;
                if (lift || std::find(core.cells.begin(), core.cells.end(), landing) == core.cells.end()) {
                    // The landing cell nearest the street whose neighbour inwards is the flat's.
                    float most = -1e9f;
                    for (const glm::ivec2 c : core.cells) {
                        const glm::ivec2 in = c + side;
                        if (in == k.elevatorCell || std::find(core.cells.begin(), core.cells.end(), in) != core.cells.end() || std::find(brief.cells.begin(), brief.cells.end(), in) == brief.cells.end()) continue;
                        const float d = glm::dot(glm::vec2(c), glm::vec2(toStreet));
                        if (d > most) {
                            most = d;
                            landing = c;
                        }
                    }
                }
                brief.entryCell = landing + side;
                brief.entryFrom = 1;
                brief.forcedDoors.push_back({ landing, side, true });
                const int free = static_cast<int>(brief.cells.size() - core.cells.size()) - (stair ? 1 : 0) - (lift ? 1 : 0);
                // Task 156j: a mixed tower's top storeys are flats (KitUnit::flatsFrom).
                const bool officeHere = office && !(k.flatsFrom > 0 && s >= k.flatsFrom);
                program = officeHere ? roomProgram(Program::Office, free) : flatProgram(types, free);
                flatHere = !officeHere;
            }
        } else {
            if (s == 0) continue; // a shop with no core: its own furniture (Interiors.h), no plan
            // Task 156i: no core (the rules leave a lot without one): the flat over the whole floor, its
            // door on the street side's middle; validateCirculation says it can't be reached.
            glm::ivec2 entry = brief.cells[brief.cells.size() / 2];
            float most = -1e9f;
            for (const glm::ivec2 c : brief.cells) {
                const float d = glm::dot(glm::vec2(c), glm::vec2(toStreet)) * 10.0f - std::fabs(glm::dot(glm::vec2(c) - glm::vec2(k.cell) - glm::vec2(k.size - 1) * 0.5f, glm::vec2(toStreet.y, toStreet.x)));
                if (d > most) {
                    most = d;
                    entry = c;
                }
            }
            brief.entryCell = entry;
            program = flatProgram(types, static_cast<int>(brief.cells.size()));
            flatHere = true;
        }
        out[static_cast<size_t>(s)] = planStorey(brief, program, rng);
        // Task 156m: a flat whose bedroom could only be walked through (a row of cells off the landing: no bed fits it with
        // its doorways free) is planned again without it: its living room takes the cells, a studio.
        if (flatHere && passageBedrooms(out[static_cast<size_t>(s)]) > 0 && std::any_of(program.begin(), program.end(), [](const RoomWant& w) { return w.kind == RoomKind::Living; })) {
            std::vector<RoomWant> fewer;
            int spare = 0;
            for (const RoomWant& w : program) {
                if (w.kind == RoomKind::Bedroom && spare == 0) spare = w.target; // the first bedroom
                else fewer.push_back(w);
            }
            for (RoomWant& w : fewer)
                if (w.kind == RoomKind::Living) {
                    w.target += spare;
                    break;
                }
            StoreyPlan again = planStorey(brief, fewer, rng);
            if (passageBedrooms(again) < passageBedrooms(out[static_cast<size_t>(s)]) && roomsWithoutWayIn(again).empty() && planConnected(again))
                out[static_cast<size_t>(s)] = std::move(again);
        }
    }
    return out;
}

} // namespace khy_crowd
