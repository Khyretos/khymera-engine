#include "TownBlueprint.h"

#include <algorithm>
#include <map>
#include <set>

namespace kke_crowd {

namespace {

using kke::blueprint::Edge;
using kke::blueprint::EdgeKind;
using kke::blueprint::Side;

// An edge of the plan, named from its west or north cell.
struct Place {
    glm::ivec2 cell{ 0 };
    bool east = true; // true: the edge to the cell at +x, false: to the cell at +z
};

bool placeOf(const PlanWall& w, Place& out) {
    if (w.dir == glm::ivec2(1, 0)) out = { w.cell, true };
    else if (w.dir == glm::ivec2(-1, 0)) out = { w.cell + w.dir, true };
    else if (w.dir == glm::ivec2(0, 1)) out = { w.cell, false };
    else if (w.dir == glm::ivec2(0, -1)) out = { w.cell + w.dir, false };
    else return false;
    return true;
}

Edge edgeOf(int storey, const Place& p, EdgeKind kind) {
    Edge e;
    e.storey = storey;
    e.cell = p.cell;
    e.side = p.east ? Side::East : Side::South;
    e.kind = kind;
    return e;
}

PlanWall wallOf(const Edge& e) {
    PlanWall w;
    w.cell = e.cell;
    w.dir = e.side == Side::East ? glm::ivec2(1, 0) : glm::ivec2(0, 1);
    w.door = e.kind == EdgeKind::Door;
    w.open = e.kind == EdgeKind::Open;
    return w;
}

// Walls that are never wall places: a stair's open side, a lift's door.
bool fixedWall(const PlanWall& w) { return w.lift || (w.open && w.door); }

} // namespace

kke::blueprint::Document buildingBlueprint(const std::vector<StoreyPlan>& plans, uint64_t seed, float cellMetres) {
    kke::blueprint::Document doc;
    doc.generator = "city";
    doc.seed = seed;
    doc.cell = cellMetres;
    int maxX = 0, maxY = 0;
    for (size_t s = 0; s < plans.size(); ++s) {
        std::set<std::string> seen;
        for (const PlanWall& w : plans[s].walls) {
            Place p;
            if (fixedWall(w) || !placeOf(w, p)) continue;
            Edge e = edgeOf(int(s), p, w.open ? EdgeKind::Open : w.door ? EdgeKind::Door : EdgeKind::Wall);
            if (!seen.insert(e.key()).second) continue;
            maxX = std::max(maxX, p.cell.x + 2);
            maxY = std::max(maxY, p.cell.y + 2);
            doc.edges.push_back(e);
        }
    }
    doc.width = maxX;
    doc.height = maxY;
    return doc;
}

int applyBlueprintEdits(std::vector<StoreyPlan>& plans, uint64_t seed, float cellMetres, const kke::blueprint::Edits& edits) {
    if (edits.empty() || plans.empty()) return 0;
    const kke::blueprint::Document base = buildingBlueprint(plans, seed, cellMetres);
    const kke::blueprint::Document now = kke::blueprint::apply(base, edits);
    // Which wall places each side has, as the document now says.
    std::map<std::string, const Edge*> after;
    for (const Edge& e : now.edges) after[e.key()] = &e;
    int changed = 0;
    for (size_t s = 0; s < plans.size(); ++s) {
        std::vector<PlanWall> walls;
        std::set<std::string> kept;
        for (const PlanWall& w : plans[s].walls) {
            Place p;
            if (fixedWall(w) || !placeOf(w, p)) {
                walls.push_back(w);
                continue;
            }
            const std::string key = edgeOf(int(s), p, EdgeKind::Wall).key();
            const auto it = after.find(key);
            if (it == after.end()) {
                ++changed; // taken out: the edge is open floor now (the rooms are still two rooms)
                continue;
            }
            if (!kept.insert(key).second) continue;
            PlanWall n = wallOf(*it->second);
            if (n.door != w.door || n.open != w.open) ++changed;
            walls.push_back(n);
        }
        // Walls added by hand to this storey.
        for (const auto& [key, e] : after) {
            if (e->storey != int(s) || kept.count(key) || base.edge(key)) continue;
            // Only a place between two cells of this storey is this building's.
            const glm::ivec2 other = e->cell + (e->side == Side::East ? glm::ivec2(1, 0) : glm::ivec2(0, 1));
            if (plans[s].roomAt(e->cell) < 0 && plans[s].roomAt(other) < 0) continue;
            walls.push_back(wallOf(*e));
            ++changed;
        }
        plans[s].walls = std::move(walls);
    }
    return changed;
}

} // namespace kke_crowd
