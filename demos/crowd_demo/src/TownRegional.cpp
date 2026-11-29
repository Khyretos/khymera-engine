#include "TownRegional.h"

#include "TownKit.h"

#include "khy/RuleBook.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace khy_crowd {

namespace {

// The road between two blocks: two tiles of 5 m (TownLayout.h). Each block's bike path takes its side of it; the carriageway keeps
// at least two lanes of 3 m (CROW's residential road: 2 x 3.0 m is a comfortable meeting width for cars, [theory] as a reading).
constexpr float kRoadWidth = 10.0f;
constexpr float kLaneWidth = 3.0f;

const std::vector<RegionalPack>& packs() {
    static const std::vector<RegionalPack> p = [] {
        RegionalPack none;
        RegionalPack dutch;
        dutch.name = "dutch";
        return std::vector<RegionalPack>{ none, dutch };
    }();
    return p;
}

void registerRegionalBook() {
    using namespace khy::rulebook;
    auto fail = [](Finding& f, std::string why) {
        f.ok = false;
        f.why = std::move(why);
    };
    addRule({ "street-reaches-every-house", "from the street every house, its front yard and its back garden can be reached",
              [fail](const Map& m, const Book&, const Analysis&, const Analysis& alone, Finding& f) {
                  std::vector<uint8_t> seen(static_cast<size_t>(std::max(m.places, 0)), 0);
                  for (const Analysis::State& st : alone.states) seen[static_cast<size_t>(st.place)] = 1;
                  for (int p = 0; p < m.places; ++p)
                      if (!seen[static_cast<size_t>(p)]) return fail(f, m.placeName(p) + " can't be reached from the street");
              } });
    addRule({ "bike-path-reaches-every-house", "from a bike path every front yard and house can be reached without using the street",
              [fail](const Map& m, const Book&, const Analysis&, const Analysis&, Finding& f) {
                  std::vector<uint8_t> seen(static_cast<size_t>(std::max(m.places, 0)), 0);
                  std::vector<int> todo;
                  for (int p = 0; p < m.places; ++p)
                      if (m.placeName(p).rfind("bike path", 0) == 0) {
                          seen[static_cast<size_t>(p)] = 1;
                          todo.push_back(p);
                      }
                  while (!todo.empty()) {
                      const int p = todo.back();
                      todo.pop_back();
                      for (const Way& w : m.ways) {
                          if (w.kind == "gate") continue; // the street's gate: not a bike way
                          const int q = w.a == p ? w.b : (w.b == p ? w.a : -1);
                          if (q >= 0 && !seen[static_cast<size_t>(q)] && m.placeName(q) != "the street") {
                              seen[static_cast<size_t>(q)] = 1;
                              todo.push_back(q);
                          }
                      }
                  }
                  for (int p = 0; p < m.places; ++p)
                      if (m.placeName(p) != "the street" && !seen[static_cast<size_t>(p)]) return fail(f, m.placeName(p) + " can't be reached from a bike path");
              } });
    Book b;
    b.name = "regional-dutch";
    b.title = "Dutch block";
    b.tip = "every house is reached from the street and from a bike path, with a front yard and a back garden";
    b.rules = { "start-and-end", "end-reachable", "can-leave", "street-reaches-every-house", "bike-path-reaches-every-house" };
    b.keys = 0;
    b.cracked = 0;
    b.shortcuts = 0;
    addBook(b);
}

} // namespace

const std::vector<std::string>& regionNames() {
    static const std::vector<std::string> n = [] {
        std::vector<std::string> out;
        for (const RegionalPack& p : packs()) out.push_back(p.name);
        return out;
    }();
    return n;
}

const RegionalPack* findRegionalPack(const std::string& name) {
    for (const RegionalPack& p : packs())
        if (p.name == name) return &p;
    return nullptr;
}

RegionalBlock regionalBlock(const RegionalPack& pack, khy::Rng& rng, float side) {
    RegionalBlock out;
    constexpr int lo = kBuildFirst;
    const int lotDepth = pack.frontYard + pack.houseDepth + pack.backGarden;
    const int length = std::min(pack.rowLength, kBuildCells / std::max(1, pack.houseWidth));
    for (int row = 0; row < 2; ++row) {
        // One style and window rhythm for the whole row: a rijtje is built at once, from one plan.
        const uint8_t style = static_cast<uint8_t>(rng.below(kFacadeStyles));
        const uint8_t rhythm = static_cast<uint8_t>(rng.below(2));
        for (int i = 0; i < length; ++i) {
            RegionalHouse h;
            h.row = row;
            h.index = i;
            h.mirrored = i % 2 == 1;
            h.parking = rng.chance(pack.parkingChance);
            HouseLot& l = h.lot;
            l.face = row == 0 ? glm::ivec2(0, -1) : glm::ivec2(0, 1);
            l.lotSize = { pack.houseWidth, lotDepth };
            l.lotCell = { lo + i * pack.houseWidth, row == 0 ? lo : lo + lotDepth };
            l.size = { pack.houseWidth, pack.houseDepth };
            l.cell.x = l.lotCell.x;
            l.cell.y = row == 0 ? l.lotCell.y + pack.frontYard : l.lotCell.y + lotDepth - pack.frontYard - pack.houseDepth;
            l.storeys = pack.storeys;
            l.style = style;
            l.rhythm = rhythm;
            l.look = static_cast<uint8_t>(rng.below(static_cast<uint32_t>(std::max(1, pack.lookVariants))));
            l.doorCell = i % 2 == 0 ? 0 : pack.houseWidth - 1; // the doors of a pair side by side
            out.houses.push_back(h);
        }
    }
    const float w = pack.bikePathWidth;
    out.bikePaths.push_back({ { 0.0f, -0.5f * w }, { side, -0.5f * w }, { 0, -1 }, w });
    out.bikePaths.push_back({ { side + 0.5f * w, 0.0f }, { side + 0.5f * w, side }, { 1, 0 }, w });
    out.bikePaths.push_back({ { side, side + 0.5f * w }, { 0.0f, side + 0.5f * w }, { 0, 1 }, w });
    out.bikePaths.push_back({ { -0.5f * w, side }, { -0.5f * w, 0.0f }, { -1, 0 }, w });
    return out;
}

std::vector<TownProblem> validateRegionalBlock(const RegionalPack& pack, const RegionalBlock& block, float side) {
    std::vector<TownProblem> out;
    auto problem = [&](const char* check, std::string detail) { out.push_back({ check, std::move(detail), -1, -1 }); };
    registerRegionalBook();
    // The map: the street, the four bike paths, then each house's front yard, house and back garden.
    khy::rulebook::Map map;
    map.names.push_back("the street");
    for (size_t i = 0; i < block.bikePaths.size(); ++i) map.names.push_back("bike path " + std::to_string(i));
    auto way = [&](int a, int b, const char* kind) {
        khy::rulebook::Way w;
        w.a = a;
        w.b = b;
        w.kind = kind;
        map.ways.push_back(w);
    };
    for (int i = 1; i <= static_cast<int>(block.bikePaths.size()); ++i) way(0, i, "kerb crossing"); // bikes join the street
    auto sideOf = [&](glm::ivec2 face) {
        for (size_t i = 0; i < block.bikePaths.size(); ++i)
            if (block.bikePaths[i].out == face) return static_cast<int>(i);
        return -1;
    };
    for (const RegionalHouse& h : block.houses) {
        const std::string name = "house " + std::to_string(h.row) + "." + std::to_string(h.index);
        const int yard = static_cast<int>(map.names.size());
        map.names.push_back("the front yard of " + name);
        const int house = yard + 1;
        map.names.push_back(name);
        const int garden = yard + 2;
        map.names.push_back("the back garden of " + name);
        const int path = sideOf(h.lot.face);
        way(0, yard, "gate");
        if (path >= 0) way(1 + path, yard, "bike gate");
        way(yard, house, "front door");
        way(house, garden, "back door");
        if (h.lot.lotSize.y < 3) problem("yards", name + ": the lot is too shallow for a front yard, a house and a back garden");
    }
    map.places = static_cast<int>(map.names.size());
    map.start = 0;
    map.exit = 0;
    map.end = map.places - 1;
    const khy::rulebook::Book* book = khy::rulebook::findBook("regional-dutch");
    const khy::rulebook::Report report = khy::rulebook::check(map, *book);
    for (const khy::rulebook::Finding& f : report.findings)
        if (!f.ok) problem("regional rule", f.rule + ": " + f.why);

    // Rows alike: the same size, storeys, style and rhythm along one row; neighbours touch (a party wall).
    std::set<int> rows;
    for (const RegionalHouse& h : block.houses) rows.insert(h.row);
    for (const int row : rows) {
        const RegionalHouse* first = nullptr;
        const RegionalHouse* before = nullptr;
        for (const RegionalHouse& h : block.houses) {
            if (h.row != row) continue;
            if (!first) first = &h;
            if (h.lot.size != first->lot.size || h.lot.storeys != first->lot.storeys || h.lot.style != first->lot.style || h.lot.rhythm != first->lot.rhythm)
                problem("rijtje", "row " + std::to_string(row) + ": house " + std::to_string(h.index) + " is not built from the same plan as its row");
            if (before && h.lot.cell.x != before->lot.cell.x + before->lot.size.x) problem("rijtje", "row " + std::to_string(row) + ": house " + std::to_string(h.index) + " does not touch its neighbour");
            before = &h;
        }
        if (first && pack.rowLength > 1 && before == first) problem("rijtje", "row " + std::to_string(row) + " is one house, not a row");
    }
    // Yards and gardens: a front yard and a back garden of the pack's depth, and every house inside the block.
    for (const RegionalHouse& h : block.houses) {
        const HouseLot& l = h.lot;
        const int frontGap = l.face.y < 0 ? l.cell.y - l.lotCell.y : (l.lotCell.y + l.lotSize.y) - (l.cell.y + l.size.y);
        const int backGap = l.face.y < 0 ? (l.lotCell.y + l.lotSize.y) - (l.cell.y + l.size.y) : l.cell.y - l.lotCell.y;
        if (frontGap < std::max(1, pack.frontYard)) problem("front yard", "house " + std::to_string(h.row) + "." + std::to_string(h.index) + " has no front yard for a garden or a parking spot");
        if (backGap < std::max(1, pack.backGarden)) problem("back garden", "house " + std::to_string(h.row) + "." + std::to_string(h.index) + " has no back garden");
        if (l.lotCell.x < kBuildFirst || l.lotCell.x + l.lotSize.x > kBuildFirst + kBuildCells || l.lotCell.y < kBuildFirst || l.lotCell.y + l.lotSize.y > kBuildFirst + kBuildCells)
            problem("lot", "house " + std::to_string(h.row) + "." + std::to_string(h.index) + " lies outside the buildable square");
    }
    for (size_t a = 0; a < block.houses.size(); ++a)
        for (size_t b = a + 1; b < block.houses.size(); ++b) {
            const HouseLot& p = block.houses[a].lot;
            const HouseLot& q = block.houses[b].lot;
            const bool apart = p.lotCell.x + p.lotSize.x <= q.lotCell.x || q.lotCell.x + q.lotSize.x <= p.lotCell.x || p.lotCell.y + p.lotSize.y <= q.lotCell.y ||
                               q.lotCell.y + q.lotSize.y <= p.lotCell.y;
            if (!apart) problem("lot", "two houses share a lot");
        }
    // A bike path within reach of every house (Alexander, 56), and room left on the road for the cars.
    for (const RegionalHouse& h : block.houses) {
        const glm::vec2 mid = (glm::vec2(h.lot.cell) + glm::vec2(h.lot.size) * 0.5f) * kKitModule;
        float best = 1e9f;
        for (const RegionalBikePath& p : block.bikePaths) {
            // Distance to the strip's centre line (axis-aligned).
            const glm::vec2 lo(std::min(p.from.x, p.to.x), std::min(p.from.y, p.to.y)), hi(std::max(p.from.x, p.to.x), std::max(p.from.y, p.to.y));
            const glm::vec2 c = glm::clamp(mid, lo, hi);
            best = std::min(best, glm::length(mid - c));
        }
        if (best > pack.maxBikeDistance) problem("bike path", "house " + std::to_string(h.row) + "." + std::to_string(h.index) + " is " + std::to_string(static_cast<int>(best)) + " m from a bike path");
    }
    if (block.bikePaths.empty()) problem("bike path", "the block has no bike path");
    for (const RegionalBikePath& p : block.bikePaths) {
        if (p.width < 1.5f) problem("bike path", "a bike path narrower than 1.5 m (CROW's lowest width, for a quiet recreational path)");
        if (2.0f * p.width + 2.0f * kLaneWidth > kRoadWidth + 1e-3f) problem("bike path", "the road keeps less than two lanes of 3 m beside two bike paths");
        if (std::max(std::abs(p.from.x - p.to.x), std::abs(p.from.y - p.to.y)) < side - 1e-3f) problem("bike path", "a bike path does not run the whole side of its block");
    }
    return out;
}

} // namespace khy_crowd
