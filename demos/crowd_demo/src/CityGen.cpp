// The crowd demo's town as a world generator (CityGen.h, task 170).
#include "CityGen.h"

#include "CityKit.h"
#include "TownLayout.h"

#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace khy_crowd {

namespace {

// recentCityKit's store: generators run on workers, so it is guarded.
struct RecentKits {
    std::mutex lock;
    std::deque<std::pair<std::string, std::shared_ptr<const std::vector<KitPiece>>>> towns; // newest last
};
RecentKits& recent() {
    static RecentKits r;
    return r;
}

TownLayout& townOf(khy::gen::Context& ctx) {
    if (!ctx.scratch) ctx.scratch = std::make_shared<TownLayout>();
    return *static_cast<TownLayout*>(ctx.scratch.get());
}

void build(khy::gen::Context& ctx) {
    const khy::gen::Params& p = ctx.params();
    TownOptions o;
    o.seed = p.seed();
    o.blocks = p.integer("blocks");
    o.varied = p.flag("varied");
    o.suburb = p.flag("suburb");
    o.plans = p.flag("plans");
    o.dress = p.flag("dress");
    o.furnishFlats = p.flag("furnishFlats");
    townOf(ctx) = buildTown(o);
    // Kept for city.kit (recentCityKit): the command is the one the layout reports (toCommand).
    static const khy::gen::Generator self = cityGenerator();
    auto kit = std::make_shared<const std::vector<KitPiece>>(townOf(ctx).kit);
    RecentKits& r = recent();
    const std::lock_guard<std::mutex> hold(r.lock);
    r.towns.emplace_back(khy::gen::toCommand(self, p), std::move(kit));
    while (r.towns.size() > 3) r.towns.pop_front();
}

void collect(khy::gen::Context& ctx) {
    const TownLayout& t = townOf(ctx);
    khy::gen::Layout& l = ctx.layout();
    l.cell = 2.5f; // the kit's module
    int stacked = 0;
    for (const TownPiece& piece : t.pieces) {
        // Floors stacked on another piece take their height from it when the demo places them:
        // the layout keeps the ground pieces and counts the rest.
        if (piece.stackOn >= 0) {
            ++stacked;
            continue;
        }
        khy::gen::Placement pl;
        pl.asset = piece.model;
        pl.pos = piece.pos + piece.nudge;
        pl.yaw = piece.yaw;
        pl.scale = glm::vec3(piece.scale);
        pl.collide = !piece.interior;
        l.placements.push_back(pl);
    }
    for (const KitPiece& k : t.kit) l.markers.push_back({ std::string("kit.") + kitRoleName(k.role), k.pos, k.yaw, k.unit });
    for (size_t i = 0; i < t.places.size(); ++i) {
        const TownPlace& pl = t.places[i];
        l.markers.push_back({ std::string("door.") + khy::lifePlaceKindName(pl.kind), pl.door, 0.0f, static_cast<int>(i) });
        khy::gen::Node n;
        n.kind = khy::lifePlaceKindName(pl.kind);
        n.cell = { pl.block, 0 };
        if (pl.interior) n.tags.push_back("interior");
        if (pl.homes > 0) n.tags.push_back("homes");
        l.nodes.push_back(n);
    }
    for (const TownLamp& lamp : t.lamps)
        if (lamp.kind != TownLamp::Kind::Street) l.markers.push_back({ lamp.kind == TownLamp::Kind::Shop ? "lamp.shop" : "lamp.flat", lamp.pos, 0.0f, lamp.room });
    l.packs = { "POLYGON_City", "POLYGON_Town" };
    if (!t.streetPath.empty()) {
        l.hasSpawn = true;
        l.spawn = t.streetPath.front();
    }
    l.stats["extent-m"] = double(t.extent);
    l.stats["pieces"] = static_cast<double>(t.pieces.size());
    l.stats["stacked-pieces"] = stacked;
    l.stats["kit-pieces"] = static_cast<double>(t.kit.size());
    l.stats["rooms"] = static_cast<double>(t.rooms.size());
    l.stats["places"] = static_cast<double>(t.places.size());
    l.stats["lamps"] = static_cast<double>(t.lamps.size());
    l.stats["spots"] = static_cast<double>(t.spots.size());
    l.stats["buildings"] = t.check.buildings;
    l.stats["shell-problems"] = t.check.shellProblems;
    l.stats["plan-problems"] = t.check.planProblems;
    l.stats["furniture-dropped"] = t.check.furnitureDropped;
    l.stats["clutter-placed"] = t.check.clutterPlaced;
    for (const std::string& n : t.check.notes) l.notes.push_back(n);
    // Task 171: the street pieces come from POLYGON_City's kit tags (CityKit.h).
    std::string kitPack;
    const int picks = cityKitPicks(&kitPack);
    l.stats["kit-picks"] = picks;
    ctx.note(kitPack.empty() ? std::string("no kit file for POLYGON_City: the built-in street piece names (./khy kit report POLYGON_City)")
                             : "street pieces from the kit tags of " + kitPack + ": " + std::to_string(picks) + " of " +
                                   std::to_string(static_cast<int>(CityThing::Count)) + " things picked by role and tag");
    ctx.note("the buildings' kit pieces are markers (kit.*): the crowd demo (and city.kit in the worlds demo) picks their models; a scene file made from this holds the street pieces only");
    if (t.check.shellProblems + t.check.planProblems > 0) ctx.note("the town's checks found problems: see the stats");
}

} // namespace

std::shared_ptr<const std::vector<KitPiece>> recentCityKit(const std::string& command) {
    RecentKits& r = recent();
    const std::lock_guard<std::mutex> hold(r.lock);
    for (auto it = r.towns.rbegin(); it != r.towns.rend(); ++it)
        if (it->first == command) return it->second;
    return nullptr;
}

khy::gen::Generator cityGenerator() {
    using khy::gen::Param;
    khy::gen::Generator g;
    g.name = "city";
    g.title = "Living town (crowd demo)";
    g.tip = "city blocks of POLYGON City shops and flats, a suburb of houses, rooms planned and furnished";
    g.version = 1;
    g.params = {
        Param::integer("seed", 11, 0, 2147483647, "which shop where, how many floors"),
        Param::integer("blocks", 5, 2, 12, "blocks per side"),
        Param::flag("varied", true, "lots of their own widths, depths and heights (false: task 133's ring of alike shops)"),
        Param::flag("suburb", true, "detached houses with gardens along the south edge"),
        Param::flag("plans", true, "houses and flats split into rooms with walls, doors and a stair"),
        Param::flag("dress", true, "small things in the rooms by WFC, pictures, garden things"),
        Param::flag("furnishFlats", true, "the flats' living rooms furnished"),
    };
    g.stages = {
        { "town", "blocks, lots, buildings, floor plans and dressing (buildTown)", build },
        { "layout", "the town's pieces, doors, lamps and checks as the layout", collect },
    };
    return g;
}

} // namespace khy_crowd
