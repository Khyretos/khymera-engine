#include "TownGrammar.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kke_crowd {

float blockDensity(glm::vec2 block, glm::vec2 centre, float radius) {
    const float d = glm::length(block - centre) / std::max(radius, 0.001f);
    return std::clamp(1.0f - d, 0.0f, 1.0f);
}

namespace {

// The old town's ring (task 133): three 2 x 2 shops a side, each side owning the corner at its end.
std::vector<ShopLot> ring(kke::Rng& rng, int floors) {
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
std::vector<int> splitFrontage(kke::Rng& rng, int length) {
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

std::vector<ShopLot> shopsBlockLots(kke::Rng& rng, float density, bool varied, int floors) {
    if (!varied) return ring(rng, floors);
    constexpr int lo = kBuildFirst, hi = kBuildFirst + kBuildCells; // the buildable cells [lo, hi)
    // The four corners (SW, SE, NE, NW): each 2 or 3 cells along x and along z, on its own.
    std::array<glm::ivec2, 4> c{};
    for (glm::ivec2& k : c) k = glm::ivec2(rng.chance(0.45f) ? 3 : 2, rng.chance(0.45f) ? 3 : 2);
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
    const float base = 2.0f + 3.0f * std::clamp(density, 0.0f, 1.0f);
    for (ShopLot& l : out) {
        KitUnit& u = l.unit;
        u.storeys = std::clamp(static_cast<int>(std::lround(base + rng.range(-0.9f, 0.9f))) + (l.corner ? 1 : 0), 2, 6);
        u.look = static_cast<uint8_t>(rng.below(20));
        u.style = static_cast<uint8_t>(rng.below(kFacadeStyles));
        u.rhythm = static_cast<uint8_t>(rng.below(kKitRhythms));
        // Five storeys and up: the top floor steps back from each street side the lot is 3 cells deep
        // from (2 cells stay: a flat's room), over a terrace with its parapet.
        if (u.storeys >= 5) {
            uint8_t sides = 0;
            if ((l.streetSides & (kSideMinusZ | kSidePlusZ)) && u.size.y >= 3) sides |= l.streetSides & (kSideMinusZ | kSidePlusZ);
            if ((l.streetSides & (kSideMinusX | kSidePlusX)) && u.size.x >= 3) sides |= l.streetSides & (kSideMinusX | kSidePlusX);
            if (sides) {
                u.setbackFrom = u.storeys - 1;
                u.setbackSides = sides;
            }
        }
        u.doorCell = static_cast<int>(rng.below(static_cast<uint32_t>(std::min(streetEdges(l), 3))));
    }
    return out;
}

std::vector<HouseLot> suburbBlockLots(kke::Rng& rng) {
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
        const int w = rng.chance(0.6f) ? 3 : 2; // along the front
        constexpr int d = 2;                    // front to back
        h.storeys = rng.chance(w == 2 ? 0.75f : 0.45f) ? 2 : 1;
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

KitPlan housePlan(const HouseLot& lot, glm::vec3 blockOrigin) {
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
    plan.units.push_back(u);
    return plan;
}

} // namespace kke_crowd
