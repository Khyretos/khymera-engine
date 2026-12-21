// The engine's own world generators (khy/Gen.h, docs/WORLD_GENERATORS.md, task 170):
//
// "dungeon": rooms and corridors with a graph. Rooms are dropped on the grid without touching
//   (rejection sampling), joined by a minimum spanning tree over their middles (Prim) plus a few
//   extra links for loops, carved as L-shaped corridors. The entrance is the room nearest the
//   bottom edge; the boss room the one most steps away from it (breadth-first); each room's
//   intensity is its steps over the most. Task 172 replaces the graph stage with the lock-and-key
//   graph (key levels, one-way doors) and keeps the rest. Learned from the usual roguelike
//   rooms-and-corridors recipe (RogueBasin, "Grid based dungeon generation"; Bob Nystrom 2014,
//   "Rooms and mazes"), written anew.
//
// "wfc": the corridors-and-rooms Wave Function Collapse dungeon of task 162's world builder
//   demo (demos/wfc_demo/scripts/wfc_world.lua), the same tiles and rules, as a level.
//
// Both write the same glyph grid ('#' rock, '.' room floor, ',' corridor, '+' doorway) and share
// dress(): POLYGON_Dungeon pieces on it (floor tiles, walls on every side that faces rock,
// torches, chests), one collider per run of wall cells, markers for a game or a theme to use.
// The pieces come from the pack's kit tags (khy/Kit.h, task 171): a floor is "the plainest
// floor", a locked door "a door with bars", a torch "a torch that is not hand-held". The grid's
// cell is the kit's module (the plainest wall's width: 5 m in POLYGON_Dungeon), and a measured
// piece that is not one cell wide is scaled to it, so walls neither overlap nor leave gaps.

#include "khy/MissionSpace.h"
#include "khy/DungeonRules.h"
#include "khy/DungeonTheme.h"
#include "khy/Gen.h"
#include "khy/Kit.h"
#include "khy/Wfc.h"
#include "khy/WfcModels.h"
#include "khy/WfcRecipe.h"

#include <algorithm>
#include <map>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <string>
#include <vector>

namespace khy::gen {

namespace {

constexpr const char* kDungeonPack = "POLYGON_Dungeon";
constexpr const char* kLegend = "# rock  . room floor  , corridor  + doorway  S entrance  B boss  C chest  t torch  1-9 locked door  K key  = cracked wall  b bombs  f bomb flower  o crawl hole  % outside-item gate";

bool open(char c) { return c != '#'; }

// The four sides, in the order walls and torches look for them: -z, +z, -x, +x. Yaw is the turn
// that makes a piece's front (+z) face into the cell from that side, as wfc_world.lua's SIDES.
struct Side {
    int dx, dy;
    float yaw;
};
constexpr std::array<Side, 4> kSides{ { { 0, -1, 0.0f }, { 0, 1, 180.0f }, { -1, 0, 90.0f }, { 1, 0, 270.0f } } };

// The pieces a dungeon is dressed with, picked from the kit by role and tags (names: the
// built-in ones of task 170 when the pack has no kit file or no piece for a want).
struct Pieces {
    std::string floor = "SM_Env_Tiles_01", wall = "SM_Env_Wall_01";
    std::string lockedDoor = "SM_Env_Door_Bars_01", outsideGate = "SM_Env_Door_Large_Stone_01", cracked = "SM_Env_CrackedRock_01";
    std::string torch = "SM_Prop_Torch_Ornate_01", key = "SM_Env_Gem_Large_01", bombs = "SM_Item_Chr_Bags_01";
    std::string flower = "SM_Env_Flowers_01", crawl = "SM_Env_Rubble_01", chest = "SM_Prop_Chest_01", boss = "SM_Prop_Brazier_01";
    // Measured sizes (x, z; 0 unknown) of the floor and the wall, to scale them to the cell.
    glm::vec2 floorSize{ 0.0f }, wallSize{ 0.0f };
    std::string kit;        // the kit's pack ("" none found: built-in names)
    int fromTags = 0, builtIn = 0;
    std::vector<std::string> misses; // wants the kit had no piece for
};

struct Theme {
    bool pieces = true; // false: markers and colliders only
    float cell = 4.0f, wallHeight = 4.0f;
    Pieces use;
};

Pieces piecesFrom(const std::string& pack) {
    Pieces u;
    const kit::Kit* k = pack.empty() ? nullptr : kit::find(pack);
    if (!k) return u;
    u.kit = k->pack;
    using kit::Role;
    auto take = [&](std::string& out, const char* what, const kit::Want& want, glm::vec2* size = nullptr) {
        if (const kit::Piece* p = kit::pick(*k, want)) {
            out = p->name;
            ++u.fromTags;
            if (size && p->bounds.known) *size = { p->bounds.size().x, p->bounds.size().z };
        } else {
            ++u.builtIn;
            u.misses.push_back(what);
        }
    };
    // The plain pieces leave out another look of the same (texture-variant), two-sided copies and caves.
    const std::vector<std::string> plain = { "texture-variant", "double-sided", "cave", "broken", "alt" };
    take(u.floor, "floor", { Role::Floor, {}, plain, false }, &u.floorSize);
    take(u.wall, "wall", { Role::Wall, {}, plain, false }, &u.wallSize);
    take(u.lockedDoor, "locked door (door, bars)", { Role::Door, { "bars" }, {}, false });
    take(u.outsideGate, "outside gate (door, large, stone)", { Role::Door, { "large", "stone" }, { "frame" }, false });
    take(u.cracked, "cracked wall (rock, cracked)", { Role::Rock, { "cracked" }, {}, false });
    take(u.torch, "torch (light, torch, not handheld)", { Role::Light, { "torch" }, { "handheld" }, false });
    take(u.key, "key stand-in (prop, gem, large)", { Role::Prop, { "gem", "large" }, {}, false });
    take(u.bombs, "bombs (container, bags)", { Role::Container, { "bags" }, {}, false });
    take(u.flower, "bomb flower (plant, flowers)", { Role::Plant, { "flowers" }, {}, false });
    take(u.crawl, "crawl hole (rock, rubble)", { Role::Rock, { "rubble" }, {}, false });
    take(u.chest, "chest (container, chest)", { Role::Container, { "chest" }, { "wood" }, false });
    take(u.boss, "boss marker (light, brazier)", { Role::Light, { "brazier" }, {}, false });
    return u;
}

const std::string& kitPackOf(const Params& p) { return p.text("kit"); }

Theme themeOf(const Params& p) {
    Theme t;
    t.pieces = p.text("theme") != "none";
    const std::string& pack = kitPackOf(p);
    t.use = piecesFrom(pack == "none" ? std::string() : pack);
    const kit::Kit* k = t.use.kit.empty() ? nullptr : kit::find(t.use.kit);
    const double cell = p.real("cell"), wall = p.real("wallHeight");
    // 0: the kit's module and storey (the plainest wall's width and height), else task 170's 4 m.
    t.cell = cell > 0.0 ? static_cast<float>(cell) : (k && k->module > 0.0f ? k->module : 4.0f);
    t.wallHeight = wall > 0.0 ? static_cast<float>(wall) : (k && k->height > 0.0f ? k->height : 4.0f);
    return t;
}

void addThemeParams(Generator& g) {
    g.params.push_back(Param::real("cell", 0.0, 0.0, 10.0, "metres a grid cell; 0: the kit's module (POLYGON_Dungeon's walls are 5 m), 4 without a kit"));
    g.params.push_back(Param::real("wallHeight", 0.0, 0.0, 10.0, "metres, for the walls' colliders; 0: the kit's wall height"));
    g.params.push_back(Param::choice("theme", { "polygon-dungeon", "none" }, "polygon-dungeon", "which pieces dress it (none: markers and colliders only)"));
    g.params.push_back(Param::text("dressing", "", "marker themes (task 173, assets/themes/<name>.theme.json), comma separated: one dresses every room, several make a theme graph (the entrance the first, the boss room the last, the rest by depth); empty: none"));
    g.params.push_back(Param::text("kit", "POLYGON_Dungeon", "the pack whose kit tags pick the pieces (assets/kits/<pack>.kit.json; none: built-in names)"));
}

// The scale that makes a measured piece exactly `cell` across (x, and z for a floor), within 3%: as it is.
glm::vec3 fitScale(glm::vec2 size, float cell, bool both) {
    glm::vec3 s{ 1.0f };
    if (size.x > 0.5f && std::abs(size.x / cell - 1.0f) > 0.03f) s.x = cell / size.x;
    if (both && size.y > 0.5f && std::abs(size.y / cell - 1.0f) > 0.03f) s.z = cell / size.y;
    return s;
}

// One torch: on a wall of cell (x, y), facing into the cell.
void torchAt(Layout& l, int x, int y, int node) {
    for (const Side& s : kSides) {
        if (open(l.at(x + s.dx, y + s.dy))) continue;
        Marker m;
        m.kind = "torch";
        m.pos = l.cellPos(x, y, 2.0f) + glm::vec3(static_cast<float>(s.dx), 0.0f, static_cast<float>(s.dy)) * (l.cell * 0.5f - 0.12f);
        m.yaw = s.yaw;
        m.node = node;
        l.markers.push_back(m);
        if (l.at(x, y) == '.' || l.at(x, y) == ',') l.set(x, y, 't');
        return;
    }
}

// Pieces, colliders and the counts, from the glyph grid and the markers.
void dress(Context& ctx, const Theme& theme) {
    Layout& l = ctx.layout();
    l.cell = theme.cell;
    // Colliders: each run of rock cells along a row that touches an open cell (8 neighbours).
    int wallCells = 0;
    for (int y = 0; y < l.height; ++y) {
        int runStart = -1;
        for (int x = 0; x <= l.width; ++x) {
            bool wall = false;
            if (x < l.width && !open(l.at(x, y))) {
                for (int dy = -1; dy <= 1 && !wall; ++dy)
                    for (int dx = -1; dx <= 1 && !wall; ++dx) wall = open(l.at(x + dx, y + dy));
            }
            if (wall) {
                ++wallCells;
                if (runStart < 0) runStart = x;
            } else if (runStart >= 0) {
                const glm::vec3 a = l.cellPos(runStart, y), b = l.cellPos(x - 1, y);
                Collider c;
                c.centre = (a + b) * 0.5f + glm::vec3(0.0f, theme.wallHeight * 0.5f, 0.0f);
                c.half = { (b.x - a.x) * 0.5f + l.cell * 0.5f, theme.wallHeight * 0.5f, l.cell * 0.5f };
                l.colliders.push_back(c);
                runStart = -1;
            }
        }
    }
    // Gates the rule book put on the way (task 195): each holds the way shut with its own collider
    // (a game removes it when the door opens or the wall is blown) and looks different.
    int gates = 0;
    for (int y = 0; y < l.height; ++y)
        for (int x = 0; x < l.width; ++x) {
            const char c = l.at(x, y);
            const bool door = c >= '1' && c <= '9';
            if (!door && c != '=' && c != '%') continue;
            const bool alongX = l.at(x - 1, y) != '#' && l.at(x + 1, y) != '#';
            Collider g;
            g.centre = l.cellPos(x, y, theme.wallHeight * 0.5f);
            g.half = alongX ? glm::vec3(0.3f, theme.wallHeight * 0.5f, l.cell * 0.5f) : glm::vec3(l.cell * 0.5f, theme.wallHeight * 0.5f, 0.3f);
            g.gate = door ? "door:" + std::string(1, c) : (c == '=' ? std::string("cracked") : std::string("outside:hookshot"));
            l.colliders.push_back(g);
            ++gates;
            if (!theme.pieces) continue;
            Placement piece;
            piece.asset = door ? theme.use.lockedDoor : (c == '=' ? theme.use.cracked : theme.use.outsideGate);
            piece.pack = kDungeonPack;
            piece.pos = l.cellPos(x, y);
            piece.yaw = alongX ? 90.0f : 0.0f;
            piece.collide = false; // the gate collider above
            piece.stage = ctx.stage();
            piece.rule = door ? "gate: the rule book's level " + std::string(1, c) + " door on a narrow cell (its key lies before it)"
                              : (c == '=' ? std::string("gate: the rule book's cracked wall, opened by a bomb (with its fallback)")
                                          : std::string("gate: the rule book's outside gate (needs an item from outside)"));
            piece.cell = { x, y };
            piece.node = l.nodeAt(x, y);
            piece.source = l.sourceAt(x, y);
            l.placements.push_back(piece);
        }
    l.stats["gates"] = gates;
    // The one building model (task 158-9, khy/Blueprint.h): the walls and items below, as a document the
    // editor edits; its rooms are the generator's nodes.
    l.blueprint = {};
    l.blueprint.generator = l.generator;
    l.blueprint.seed = l.seed;
    l.blueprint.width = l.width;
    l.blueprint.height = l.height;
    l.blueprint.cell = l.cell;
    l.blueprint.storeyHeight = theme.wallHeight;
    if (theme.pieces) {
        l.blueprint.pack = kDungeonPack;
        l.blueprint.wallPiece = "SM_Env_Wall_01";
        l.blueprint.doorPiece = "SM_Env_Door_Bars_01";
    }
    for (const Node& n : l.nodes) {
        khy::blueprint::Room r;
        r.kind = n.kind;
        for (int y = n.cell.y; y < n.cell.y + n.size.y; ++y)
            for (int x = n.cell.x; x < n.cell.x + n.size.x; ++x)
                if (x >= 0 && y >= 0 && x < l.width && y < l.height && open(l.at(x, y))) r.cells.emplace_back(x, y);
        l.blueprint.rooms.push_back(std::move(r));
    }
    int floors = 0, walls = 0;
    const glm::vec3 floorScale = fitScale(theme.use.floorSize, l.cell, true);
    const glm::vec3 wallScale = fitScale(theme.use.wallSize, l.cell, false);
    for (int y = 0; y < l.height; ++y) {
        for (int x = 0; x < l.width; ++x) {
            if (!open(l.at(x, y))) continue;
            ++floors;
            if (!theme.pieces) continue;
            Placement f;
            f.asset = theme.use.floor;
            f.pack = kDungeonPack;
            f.pos = l.cellPos(x, y);
            f.scale = floorScale;
            f.stage = ctx.stage();
            f.rule = "floor: an open cell gets the kit's plainest floor";
            f.cell = { x, y };
            f.node = l.nodeAt(x, y);
            f.source = l.sourceAt(x, y);
            l.placements.push_back(f);
            for (const Side& s : kSides) {
                if (open(l.at(x + s.dx, y + s.dy))) continue;
                Placement w;
                w.asset = theme.use.wall;
                w.scale = wallScale;
                w.pack = kDungeonPack;
                w.pos = l.cellPos(x, y) + glm::vec3(static_cast<float>(s.dx), 0.0f, static_cast<float>(s.dy)) * (l.cell * 0.5f);
                w.yaw = s.yaw;
                w.collide = false; // the run colliders above hold the walls
                w.stage = ctx.stage();
                w.rule = std::string("wall: rock on the ") + (s.dx > 0 ? "east" : s.dx < 0 ? "west" : s.dy > 0 ? "south" : "north") + " side of an open cell";
                w.cell = { x, y };
                w.node = f.node;
                w.source = f.source;
                khy::blueprint::Edge edge;
                edge.cell = { x, y };
                edge.side = s.dx > 0 ? khy::blueprint::Side::East : s.dx < 0 ? khy::blueprint::Side::West : s.dy > 0 ? khy::blueprint::Side::South : khy::blueprint::Side::North;
                w.blueprint = edge.key();
                l.blueprint.edges.push_back(edge);
                l.placements.push_back(w);
                ++walls;
            }
        }
    }
    if (theme.pieces) {
        for (const Marker& m : l.markers) {
            const std::string* asset = nullptr;
            if (m.kind == "torch") asset = &theme.use.torch;
            else if (m.kind == "key") asset = &theme.use.key;
            else if (m.kind == "bombs") asset = &theme.use.bombs;
            else if (m.kind == "bomb-flower") asset = &theme.use.flower;
            else if (m.kind == "crawl-hole") asset = &theme.use.crawl;
            else if (m.kind == "chest") asset = &theme.use.chest;
            else if (m.kind == "boss") asset = &theme.use.boss;
            if (!asset) continue;
            Placement p;
            p.asset = *asset;
            p.pack = kDungeonPack;
            p.pos = m.pos;
            p.yaw = m.yaw;
            p.collide = m.kind == "chest" || m.kind == "boss"; // task 195: only the chest and the boss marker block the way
            p.stage = ctx.stage();
            p.rule = "a " + m.kind + " marker gets its kit piece";
            p.node = m.node;
            p.cell = { std::clamp(static_cast<int>(std::floor(m.pos.x / l.cell + static_cast<float>(l.width) * 0.5f)), 0, l.width - 1),
                       std::clamp(static_cast<int>(std::floor(m.pos.z / l.cell + static_cast<float>(l.height) * 0.5f)), 0, l.height - 1) };
            p.source = l.sourceAt(p.cell.x, p.cell.y);
            khy::blueprint::Item item;
            item.kind = m.kind;
            item.id = m.kind + "@" + std::to_string(p.cell.x) + "," + std::to_string(p.cell.y);
            for (int n = 2; l.blueprint.item(item.key()); ++n) item.id = m.kind + "@" + std::to_string(p.cell.x) + "," + std::to_string(p.cell.y) + "#" + std::to_string(n);
            item.asset = *asset;
            item.pos = m.pos;
            item.yaw = m.yaw;
            p.blueprint = item.key();
            l.blueprint.items.push_back(item);
            l.placements.push_back(p);
        }
        l.packs = { kDungeonPack };
        if (theme.use.kit.empty()) ctx.note("no kit file for the pack: the built-in piece names of task 170 (./khy kit report POLYGON_Dungeon)");
        else {
            ctx.note("pieces from the kit tags of " + theme.use.kit + ": " + std::to_string(theme.use.fromTags) + " of " +
                     std::to_string(theme.use.fromTags + theme.use.builtIn) + " wants picked by role and tag");
            for (const std::string& miss : theme.use.misses) ctx.note("the kit has no " + miss + ": its built-in name stands in");
        }
        l.stats["kit-picks"] = theme.use.fromTags;
        l.stats["kit-misses"] = theme.use.builtIn;
    }
    l.legend = std::string(kLegend) + l.legend; // the rule book's glyphs (puzzles stage, before dress) stay
    l.stats["floor-cells"] = floors;
    l.stats["wall-pieces"] = walls;
    l.stats["wall-cells"] = wallCells;
    l.stats["colliders"] = static_cast<double>(l.colliders.size());
    l.stats["torches"] = static_cast<double>(l.count("torch"));
    l.stats["placements"] = static_cast<double>(l.placements.size());
}

// Task 173: the marker themes named by the "dressing" parameter, laid over the dressed layout.
void applyThemes(Context& ctx) {
    std::vector<std::string> names;
    std::string cur;
    for (char c : ctx.params().text("dressing") + ",") {
        if (c == ',') {
            while (!cur.empty() && cur.back() == ' ') cur.pop_back();
            if (!cur.empty()) names.push_back(cur);
            cur.clear();
        } else if (!(c == ' ' && cur.empty())) {
            cur += c;
        }
    }
    if (!names.empty()) theme::dress(ctx, names);
}

// ---------------------------------------------------------------- "dungeon"

struct Rooms {
    struct Room {
        glm::ivec2 lo, size;
        glm::ivec2 mid() const { return lo + size / 2; }
        bool inside(int x, int y) const { return x >= lo.x && y >= lo.y && x < lo.x + size.x && y < lo.y + size.y; }
    };
    std::vector<Room> rooms;
    int entrance = 0, boss = 0;
    // Task 213c: when the mission grammar made the rooms and doors, the space it laid out (room i is rooms[i]).
    std::shared_ptr<dep::mission::Space> space;
    std::shared_ptr<dep::mission::Mission> mission;
    std::map<std::string, int> lockLevel; // mission lock node id -> key level 1..9
};

Rooms& roomsOf(Context& ctx) {
    if (!ctx.scratch) ctx.scratch = std::make_shared<Rooms>();
    return *static_cast<Rooms*>(ctx.scratch.get());
}

int manhattan(glm::ivec2 a, glm::ivec2 b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }

// Task 213c: the rooms and doors from the mission grammar (khy/MissionSpace.h) instead of dropped rooms and a tree.
// Each cell of the mission's space is a patch of the grid as wide as the biggest room plus its rock; a room sits at a
// random spot inside its patch, so doors between neighbouring patches line up with a short corridor.
bool placeFromMission(Context& ctx) {
    const Params& p = ctx.params();
    Layout& l = ctx.layout();
    Rooms& rs = roomsOf(ctx);
    const rules::Wanted tier = rules::wanted(p);
    dep::mission::Options mo;
    mo.tier = tier.tier;
    mo.players = tier.players;
    mo.seed = static_cast<uint64_t>(p.integer("seed")) + (ctx.attempt() > 0 ? 7919u * static_cast<uint64_t>(ctx.attempt()) : 0u);
    // Two mission steps to each room the tier (or the "rooms" parameter) asks for: a key, an item or the goal shares a room.
    mo.target = (tier.rooms > 0 ? tier.rooms : p.integer("rooms")) * 2;
    // Task 172c: the harder the tier, the more the way forks (side rooms: dead ends off each act) and loops back on itself.
    const int sideRooms = tier.tier == "medium" ? 1 : tier.tier == "hard" ? 2 : tier.tier == "epic" ? 2 : 0;
    const int minLoops = tier.tier == "medium" ? 1 : tier.tier == "hard" ? 2 : tier.tier == "epic" ? 3 : 0;
    mo.sideRooms = sideRooms;
    const dep::mission::Mission mission = dep::mission::generate(dep::mission::defaultGrammar(), mo);
    if (!mission.ok) { ctx.fail("the mission grammar made no mission: " + mission.error); return false; }
    dep::mission::SpaceOptions so;
    so.seed = mo.seed;
    so.loops = static_cast<float>(p.real("loops") == 0.25 ? 0.5 : p.real("loops"));
    so.oneWays = static_cast<float>(p.real("oneWays"));
    so.minLoops = minLoops;
    auto space = std::make_shared<dep::mission::Space>(dep::mission::mapMission(mission, so));
    if (!space->ok) { ctx.fail("the mission could not be laid out: " + space->error); return false; }
    // The locks get key levels 1..9 in the order of play (more than nine share levels: a key then opens more than one door).
    std::vector<std::string> lockOrder;
    for (int n : mission.report.order)
        if (mission.graph.node(n).kind == dep::NodeKind::Lock) lockOrder.push_back(mission.graph.node(n).id);
    for (size_t i = 0; i < lockOrder.size(); ++i) rs.lockLevel[lockOrder[i]] = static_cast<int>(i % 9) + 1;
    if (lockOrder.size() > 9) ctx.note(std::to_string(lockOrder.size()) + " locks but nine key levels: some keys open more than one door");
    rs.mission = std::make_shared<dep::mission::Mission>(mission);
    int lo = p.integer("roomMin"), hi = p.integer("roomMax");
    if (hi < lo) std::swap(lo, hi);
    const int pitch = hi + 3;
    int minX = 1 << 30, maxX = -(1 << 30), minY = 1 << 30, maxY = -(1 << 30);
    for (const auto& r : space->rooms) { minX = std::min(minX, r.x); maxX = std::max(maxX, r.x); minY = std::min(minY, r.y); maxY = std::max(maxY, r.y); }
    const int w = (maxX - minX + 1) * pitch + 2, h = (maxY - minY + 1) * pitch + 2;
    l.cell = themeOf(p).cell;
    l.fill(w, h, '#');
    Rng rng = ctx.rng();
    for (const auto& r : space->rooms) {
        Rooms::Room room;
        room.size = { rng.range(lo, hi), rng.range(lo, hi) };
        room.lo = { 1 + (r.x - minX) * pitch + rng.range(0, pitch - 2 - room.size.x), 1 + (r.y - minY) * pitch + rng.range(0, pitch - 2 - room.size.y) };
        rs.rooms.push_back(room);
        for (int y = room.lo.y; y < room.lo.y + room.size.y; ++y)
            for (int x = room.lo.x; x < room.lo.x + room.size.x; ++x) l.set(x, y, '.');
        Node n;
        n.kind = "room";
        n.cell = room.lo;
        n.size = room.size;
        // What the mission has in this room: the key it holds (its level), and the challenge its steps make
        // (a fight, the torches, the plate), for the puzzles stage to set as the room's clear condition.
        const size_t roomIndex = l.nodes.size();
        for (const std::string& id : space->rooms[roomIndex].nodes) {
            const dep::Node& step = mission.graph.node(mission.graph.find(id));
            if (step.kind == dep::NodeKind::Key) {
                for (int e : mission.graph.out(mission.graph.find(id))) {
                    const dep::Edge& edge = mission.graph.edges()[static_cast<size_t>(e)];
                    if (edge.kind == dep::EdgeKind::Unlocks) n.tags.push_back("key:" + std::to_string(rs.lockLevel[mission.graph.node(edge.to).id]));
                }
            }
            if (static_cast<int>(roomIndex) == space->boss || step.optional) continue;
            if (step.kind == dep::NodeKind::Slay) n.tags.push_back("mission:slay");
            else if (step.kind == dep::NodeKind::Puzzle) n.tags.push_back("mission:torches");
            else if (step.kind == dep::NodeKind::Button) n.tags.push_back("mission:button");
        }
        l.nodes.push_back(n);
    }
    rs.space = space;
    rs.entrance = 0;
    rs.boss = space->boss;
    l.stats["rooms"] = static_cast<double>(rs.rooms.size());
    l.stats["mission-steps"] = static_cast<double>(mission.graph.size());
    l.stats["mission-acts"] = mission.levels;
    l.stats["mission-locks"] = static_cast<double>(lockOrder.size());
    // Task 172c: the side rooms the mission hangs off its acts are where the way forks (the rules stage adds them to "forks").
    int sideRoomsMade = 0;
    for (int i = 0; i < static_cast<int>(mission.graph.size()); ++i) {
        const std::vector<std::string>& tags = mission.graph.node(i).tags;
        sideRoomsMade += std::find(tags.begin(), tags.end(), "side") != tags.end() ? 1 : 0;
    }
    l.stats["side-rooms"] = sideRoomsMade;
    l.notes.push_back("mission grammar: " + std::to_string(mission.graph.size()) + " steps in " + std::to_string(mission.levels) + " acts, laid out in " + std::to_string(space->attempts) + " try(s)");
    return true;
}

void placeRooms(Context& ctx) {
    if (ctx.params().text("mission") == "grammar") { placeFromMission(ctx); return; }
    const Params& p = ctx.params();
    Layout& l = ctx.layout();
    // The cell size from the first stage on: the rule book's keys and gates (task 195) are placed
    // before dress, and were put on a 1 m grid while the pieces stood on 4 m (task 171).
    l.cell = themeOf(p).cell;
    Rooms& rs = roomsOf(ctx);
    int w = p.integer("width"), h = p.integer("height");
    int lo = p.integer("roomMin"), hi = p.integer("roomMax");
    if (hi < lo) std::swap(lo, hi);
    int want = p.integer("rooms");
    // Task 210: a tier sets the rooms (players included) and a grid they fit on; a parameter set to
    // something other than its default still wins.
    const rules::Wanted tier = rules::wanted(p);
    if (tier.rooms > 0 && want == 10) want = tier.rooms;
    if (tier.rooms > 0) {
        const double side = (lo + hi) * 0.5 + 2.0;
        const int needW = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(want) * side * side * 2.4 * 4.0 / 3.0)));
        if (w == 48 && h == 36) {
            w = std::max(24, needW);
            h = std::max(18, needW * 3 / 4);
        }
    }
    l.cell = themeOf(p).cell; // markers made before dress (doors, the rule book's) are in metres too
    l.fill(w, h, '#');
    Rng rng = ctx.rng();
    const int tries = want * 60;
    for (int t = 0; t < tries && static_cast<int>(rs.rooms.size()) < want; ++t) {
        Rooms::Room r;
        r.size = { rng.range(lo, hi), rng.range(lo, hi) };
        if (r.size.x + 2 > w || r.size.y + 2 > h) continue;
        r.lo = { rng.range(1, w - r.size.x - 1), rng.range(1, h - r.size.y - 1) };
        bool clear = true;
        for (const Rooms::Room& o : rs.rooms) {
            // A cell of rock between any two rooms, so each keeps its own walls.
            if (r.lo.x <= o.lo.x + o.size.x + 1 && o.lo.x <= r.lo.x + r.size.x + 1 && r.lo.y <= o.lo.y + o.size.y + 1 && o.lo.y <= r.lo.y + r.size.y + 1) {
                clear = false;
                break;
            }
        }
        if (clear) rs.rooms.push_back(r);
    }
    if (rs.rooms.size() < 2) {
        ctx.fail("only " + std::to_string(rs.rooms.size()) + " room fits: make the grid bigger or the rooms smaller");
        return;
    }
    if (static_cast<int>(rs.rooms.size()) < want) ctx.note(std::to_string(rs.rooms.size()) + " of " + std::to_string(want) + " rooms fit on the grid");
    for (const Rooms::Room& r : rs.rooms) {
        for (int y = r.lo.y; y < r.lo.y + r.size.y; ++y)
            for (int x = r.lo.x; x < r.lo.x + r.size.x; ++x) l.set(x, y, '.');
        Node n;
        n.kind = "room";
        n.cell = r.lo;
        n.size = r.size;
        l.nodes.push_back(n);
    }
    l.stats["rooms"] = static_cast<double>(rs.rooms.size());
}

void linkRooms(Context& ctx) {
    Layout& l = ctx.layout();
    Rooms& rs = roomsOf(ctx);
    const int n = static_cast<int>(rs.rooms.size());
    // Prim's minimum spanning tree over the rooms' middles (ties: the lower index).
    std::vector<bool> in(static_cast<size_t>(n), false);
    std::vector<int> best(static_cast<size_t>(n), std::numeric_limits<int>::max()), from(static_cast<size_t>(n), -1);
    best[0] = 0;
    std::vector<std::vector<int>> adj(static_cast<size_t>(n));
    auto linked = [&](int a, int b) { return std::find(adj[static_cast<size_t>(a)].begin(), adj[static_cast<size_t>(a)].end(), b) != adj[static_cast<size_t>(a)].end(); };
    auto link = [&](int a, int b, bool loop, bool oneWay = false) {
        Link k;
        // A one-way door keeps its direction (a to b); the rest are kept with the lower room first.
        k.a = oneWay ? a : std::min(a, b);
        k.b = oneWay ? b : std::max(a, b);
        k.loop = loop;
        k.oneWay = oneWay;
        l.links.push_back(k);
        adj[static_cast<size_t>(a)].push_back(b);
        adj[static_cast<size_t>(b)].push_back(a);
    };
    const bool fromMission = rs.space != nullptr;
    for (int step = 0; step < (fromMission ? 0 : n); ++step) {
        int u = -1;
        for (int i = 0; i < n; ++i)
            if (!in[static_cast<size_t>(i)] && (u < 0 || best[static_cast<size_t>(i)] < best[static_cast<size_t>(u)])) u = i;
        in[static_cast<size_t>(u)] = true;
        if (from[static_cast<size_t>(u)] >= 0) link(from[static_cast<size_t>(u)], u, false);
        for (int v = 0; v < n; ++v) {
            if (in[static_cast<size_t>(v)]) continue;
            const int d = manhattan(rs.rooms[static_cast<size_t>(u)].mid(), rs.rooms[static_cast<size_t>(v)].mid());
            if (d < best[static_cast<size_t>(v)]) {
                best[static_cast<size_t>(v)] = d;
                from[static_cast<size_t>(v)] = u;
            }
        }
    }
    if (fromMission) {
        // Task 213c: the doors are the mission space's (its loops included); the entrance and the closed boss room are its.
        for (const dep::mission::Door& d : rs.space->doors) {
            link(d.a, d.b, d.loop, d.oneWay);
            if (!d.lock.empty()) l.links.back().lock = rs.lockLevel[d.lock]; // the mission's lock: the rules stage puts the door on its corridor
        }
    }
    // Loops: each room may also join one of its two nearest rooms it isn't joined to yet.
    double loops = ctx.params().real("loops");
    // Task 210: a tiered dungeon keeps few loops of its own (each loop takes away a narrow room a
    // section can close); its forks add the loops it wants.
    if (rules::wanted(ctx.params()).active && loops == 0.25) loops = 0.08;
    Rng rng = ctx.rng();
    for (int a = 0; a < (fromMission ? 0 : n); ++a) {
        std::vector<std::pair<int, int>> near;
        for (int b = 0; b < n; ++b)
            if (b != a) near.emplace_back(manhattan(rs.rooms[static_cast<size_t>(a)].mid(), rs.rooms[static_cast<size_t>(b)].mid()), b);
        std::sort(near.begin(), near.end());
        for (size_t k = 0; k < std::min<size_t>(2, near.size()); ++k) {
            const int b = near[k].second;
            if (linked(a, b)) continue;
            if (double(rng.unit()) < loops) link(a, b, true);
            break;
        }
    }
    // The entrance: the room nearest the bottom edge (the largest y), then the leftmost.
    for (int i = 1; i < (fromMission ? 0 : n); ++i) {
        const glm::ivec2 m = rs.rooms[static_cast<size_t>(i)].mid(), e = rs.rooms[static_cast<size_t>(rs.entrance)].mid();
        if (m.y > e.y || (m.y == e.y && m.x < e.x)) rs.entrance = i;
    }
    // Steps from it (breadth-first); the boss room is the farthest, the biggest on a tie.
    std::vector<int> depth(static_cast<size_t>(n), -1);
    std::deque<int> queue{ rs.entrance };
    depth[static_cast<size_t>(rs.entrance)] = 0;
    while (!queue.empty()) {
        const int u = queue.front();
        queue.pop_front();
        std::vector<int> next = adj[static_cast<size_t>(u)];
        std::sort(next.begin(), next.end());
        for (int v : next) {
            if (depth[static_cast<size_t>(v)] >= 0) continue;
            depth[static_cast<size_t>(v)] = depth[static_cast<size_t>(u)] + 1;
            queue.push_back(v);
        }
    }
    int maxDepth = 1;
    if (!fromMission) rs.boss = rs.entrance;
    for (int i = 0; i < n; ++i) {
        const int d = depth[static_cast<size_t>(i)];
        maxDepth = std::max(maxDepth, d);
        if (fromMission) continue;
        const int bd = depth[static_cast<size_t>(rs.boss)];
        const auto area = [&](int r) { return rs.rooms[static_cast<size_t>(r)].size.x * rs.rooms[static_cast<size_t>(r)].size.y; };
        if (d > bd || (d == bd && area(i) > area(rs.boss))) rs.boss = i;
    }
    for (int i = 0; i < n; ++i) {
        Node& node = l.nodes[static_cast<size_t>(i)];
        node.depth = depth[static_cast<size_t>(i)];
        node.intensity = static_cast<float>(node.depth) / static_cast<float>(maxDepth);
        if (i == rs.entrance) {
            node.kind = "entrance";
            node.tags.push_back("torch-room");
        } else if (i == rs.boss) {
            node.kind = "boss";
            node.tags.push_back("boss");
        } else if (adj[static_cast<size_t>(i)].size() == 1) {
            node.tags.push_back("chest"); // a dead end pays for the walk
        }
        if (i != rs.entrance && i != rs.boss && node.intensity >= 0.5f) node.tags.push_back("kill-quota");
        if (node.intensity >= 0.75f) node.tags.push_back("mist");
    }
    l.startCell = rs.rooms[static_cast<size_t>(rs.entrance)].mid();
    l.endCell = rs.rooms[static_cast<size_t>(rs.boss)].mid();
    l.stats["links"] = static_cast<double>(l.links.size());
    if (fromMission) {
        l.stats["linearity"] = double(rs.space->linearity);
        l.stats["oneWayDoors"] = static_cast<double>(std::count_if(l.links.begin(), l.links.end(), [](const Link& k) { return k.oneWay; }));
    }
    l.stats["loops"] = static_cast<double>(std::count_if(l.links.begin(), l.links.end(), [](const Link& k) { return k.loop; }));
    l.stats["depth"] = maxDepth;
}

void carveCorridors(Context& ctx) {
    Layout& l = ctx.layout();
    Rooms& rs = roomsOf(ctx);
    auto inRoom = [&](int x, int y) {
        return std::any_of(rs.rooms.begin(), rs.rooms.end(), [&](const Rooms::Room& r) { return r.inside(x, y); });
    };
    auto dig = [&](int x, int y) {
        if (l.at(x, y) == '#') l.set(x, y, ',');
    };
    for (size_t i = 0; i < l.links.size(); ++i) {
        const Link& k = l.links[i];
        glm::ivec2 a = rs.rooms[static_cast<size_t>(k.a)].mid(), b = rs.rooms[static_cast<size_t>(k.b)].mid();
        Rng rng = ctx.rng(i);
        const bool xFirst = rng.chance(0.5f);
        const glm::ivec2 bend = xFirst ? glm::ivec2(b.x, a.y) : glm::ivec2(a.x, b.y);
        for (glm::ivec2 p = a; p != bend; p += glm::sign(bend - p)) dig(p.x, p.y);
        for (glm::ivec2 p = bend; p != b; p += glm::sign(b - p)) dig(p.x, p.y);
    }
    // Doorways: a corridor cell with a room on one side and more corridor right across from it.
    int doors = 0, corridor = 0;
    for (int y = 0; y < l.height; ++y) {
        for (int x = 0; x < l.width; ++x) {
            if (l.at(x, y) != ',') continue;
            ++corridor;
            for (const Side& s : kSides) {
                const int rx = x + s.dx, ry = y + s.dy;
                if (!inRoom(rx, ry)) continue;
                const char across = l.at(x - s.dx, y - s.dy);
                if (across != ',' && across != '+') continue;
                l.set(x, y, '+');
                Marker m;
                m.kind = "door";
                m.pos = l.cellPos(x, y);
                m.yaw = s.yaw;
                for (size_t r = 0; r < rs.rooms.size(); ++r)
                    if (rs.rooms[r].inside(rx, ry)) m.node = static_cast<int>(r);
                l.markers.push_back(m);
                ++doors;
                break;
            }
        }
    }
    l.stats["corridor-cells"] = corridor;
    l.stats["doors"] = doors;
}

void dressDungeon(Context& ctx) {
    const Theme theme = themeOf(ctx.params());
    Layout& l = ctx.layout();
    l.cell = theme.cell;
    Rooms& rs = roomsOf(ctx);
    // The entrance and the boss.
    const Rooms::Room& e = rs.rooms[static_cast<size_t>(rs.entrance)];
    const Rooms::Room& b = rs.rooms[static_cast<size_t>(rs.boss)];
    l.set(e.mid().x, e.mid().y, 'S');
    l.hasSpawn = true;
    l.spawn = l.cellPos(e.mid().x, e.mid().y, 0.1f);
    l.spawnYaw = 180.0f; // facing -z: up the map, into the dungeon
    l.markers.push_back({ "spawn", l.spawn, l.spawnYaw, rs.entrance });
    const rules::Wanted want = rules::wanted(ctx.params());
    if (want.active && want.goal == "treasure") {
        l.set(b.mid().x, b.mid().y, 'C'); // task 210: the end is the treasure
        l.markers.push_back({ "treasure", l.cellPos(b.mid().x, b.mid().y), 0.0f, rs.boss });
    } else {
        l.set(b.mid().x, b.mid().y, 'B');
        l.markers.push_back({ "boss", l.cellPos(b.mid().x, b.mid().y), 0.0f, rs.boss });
    }
    // Chests in the dead ends, against the far wall.
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const Node& n = l.nodes[i];
        if (std::find(n.tags.begin(), n.tags.end(), "chest") == n.tags.end()) continue;
        const glm::ivec2 c{ n.cell.x + n.size.x / 2, n.cell.y };
        if (l.at(c.x, c.y) != '.') continue; // the rule book put a key, a door or bombs there
        l.set(c.x, c.y, 'C');
        l.markers.push_back({ "chest", l.cellPos(c.x, c.y), 180.0f, static_cast<int>(i) });
    }
    // Torches: two in each room (on opposite walls), then one every `torchEvery` corridor cells.
    const int every = ctx.params().integer("torchEvery");
    for (size_t i = 0; i < rs.rooms.size(); ++i) {
        const Rooms::Room& r = rs.rooms[i];
        torchAt(l, r.lo.x, r.lo.y + r.size.y / 2, static_cast<int>(i));
        torchAt(l, r.lo.x + r.size.x - 1, r.lo.y + r.size.y / 2, static_cast<int>(i));
    }
    if (every > 0) {
        int run = 0;
        for (int y = 0; y < l.height; ++y)
            for (int x = 0; x < l.width; ++x)
                if (l.at(x, y) == ',' && ++run % every == 0) torchAt(l, x, y, -1);
    }
    dress(ctx, theme);
    applyThemes(ctx);
}

void spawnDungeon(Context& ctx) {
    if (rules::wanted(ctx.params()).active) {
        rules::populateStage().run(ctx); // task 210: by the rules
        return;
    }
    Layout& l = ctx.layout();
    Rooms& rs = roomsOf(ctx);
    int enemies = 0;
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        const Node& n = l.nodes[i];
        const bool quota = std::find(n.tags.begin(), n.tags.end(), "kill-quota") != n.tags.end();
        if (!quota && n.kind != "boss") continue;
        Rng rng = ctx.rng(i);
        const int count = n.kind == "boss" ? 1 : 1 + static_cast<int>(std::lround(n.intensity * 3.0f));
        const Rooms::Room& r = rs.rooms[i];
        for (int k = 0; k < count; ++k) {
            const int x = rng.range(r.lo.x, r.lo.x + r.size.x - 1), y = rng.range(r.lo.y, r.lo.y + r.size.y - 1);
            l.markers.push_back({ n.kind == "boss" ? "boss-spawn" : "enemy", l.cellPos(x, y, 0.1f), static_cast<float>(rng.range(0, 3) * 90), static_cast<int>(i) });
            ++enemies;
        }
    }
    l.stats["enemies"] = enemies;
}

// ---------------------------------------------------------------- "wfc"

// wfc_world.lua's DUNGEON_TILES, EXITS and BLOCKS (task 162), written down here once.
struct WfcPiece {
    const char* name;
    const char* glyph;
    double weight;
    const char* symmetry;
    std::array<const char*, 4> sides; // +x, +y, -x, -y
    std::array<const char*, 3> block; // 3 x 3 map cells, rows from -y to +y
    std::vector<int> exits;           // solver dirs (0 +x, 1 -x, 2 +y, 3 -y) of copy 0
};

const std::vector<WfcPiece>& wfcPieces() {
    static const std::vector<WfcPiece> pieces = {
        { "rock", "#", 3.0, "X", { "w", "w", "w", "w" }, { "###", "###", "###" }, {} },
        { "hall", "-", 2.0, "I", { "f", "w", "f", "w" }, { "###", "...", "###" }, { 0, 1 } },
        { "bend", "+", 1.0, "L", { "f", "f", "w", "w" }, { "###", "#..", "#.#" }, { 0, 2 } },
        { "fork", "T", 0.6, "T", { "f", "f", "f", "w" }, { "###", "...", "#.#" }, { 0, 2, 1 } },
        { "cross", "x", 0.25, "X", { "f", "f", "f", "f" }, { "#.#", "...", "#.#" }, { 0, 1, 2, 3 } },
        { "dead", "d", 0.35, "L", { "f", "w", "w", "w" }, { "###", "#..", "###" }, { 0 } },
        { "room", "r", 1.6, "X", { "w", "w", "w", "w" }, { "...", "...", "..." }, { 0, 1, 2, 3 } },
        { "door", "D", 0.5, "L", { "f", "w", "w", "w" }, { "...", "...", "..." }, { 0, 1, 2, 3 } },
    };
    return pieces;
}

struct WfcScratch {
    wfc::Built built;
    wfc::Outcome out;
    int W = 0, H = 0, mid = 0;
};

WfcScratch& wfcOf(Context& ctx) {
    if (!ctx.scratch) ctx.scratch = std::make_shared<WfcScratch>();
    return *static_cast<WfcScratch*>(ctx.scratch.get());
}

void wfcSolve(Context& ctx) {
    const Params& p = ctx.params();
    WfcScratch& s = wfcOf(ctx);
    // A ring of rock round the grid, so no corridor runs into the edge; the entrance at the bottom.
    ctx.layout().cell = themeOf(p).cell; // the rule book's markers come before dress
    s.W = p.integer("width") + 2;
    s.H = p.integer("height") + 2;
    s.mid = s.W / 2; // 0-based column of the entrance and the far room
    wfc::Recipe r;
    r.name = "dungeon";
    r.width = s.W;
    r.height = s.H;
    for (const WfcPiece& piece : wfcPieces()) {
        wfc::Recipe::Tile t;
        t.def.name = piece.name;
        t.def.weight = piece.weight;
        t.def.symmetry = wfc::symmetryFromName(piece.symmetry);
        t.def.sides.assign(piece.sides.begin(), piece.sides.end());
        t.glyph = piece.glyph;
        r.tiles.push_back(std::move(t));
    }
    r.border = { "rock" };
    r.fixed.push_back({ s.mid, s.H - 2, 0, "dead@3" }); // the entrance opens north
    r.fixed.push_back({ s.mid, 1, 0, "room" });         // a room at the far end
    wfc::Recipe::Path path;
    path.tiles = { "hall", "bend", "fork", "cross", "dead", "room", "door" };
    path.ends = { { s.mid, s.H - 2, 0, "" }, { s.mid, 1, 0, "" } };
    for (const WfcPiece& piece : wfcPieces())
        if (!piece.exits.empty()) path.exits.emplace_back(piece.name, piece.exits);
    std::sort(path.exits.begin(), path.exits.end());
    r.path = std::move(path);
    r.counts.push_back({ { "room", "door" }, p.integer("minRooms"), -1 });
    r.counts.push_back({ { "cross" }, -1, p.integer("maxCross") });
    r.options.seed = ctx.seed() == 0 ? 1 : ctx.seed();
    r.options.maxTries = p.integer("tries");
    std::string error;
    if (!wfc::build(r, s.built, error)) {
        ctx.fail(error);
        return;
    }
    s.out = wfc::solve(s.built);
    Layout& l = ctx.layout();
    l.stats["wfc-tries"] = s.out.stats.tries;
    l.stats["wfc-backtracks"] = s.out.stats.backtracks;
    l.stats["wfc-decisions"] = s.out.stats.decisions;
    if (s.out.status != wfc::Status::Done) ctx.reject("no dungeon after " + std::to_string(s.out.stats.tries) + " tries (" + s.out.failure + "): try another seed or fewer minRooms");
}

void wfcMap(Context& ctx) {
    WfcScratch& s = wfcOf(ctx);
    Layout& l = ctx.layout();
    l.cell = themeOf(ctx.params()).cell; // before the rule book places its markers (as placeRooms)
    l.fill(s.W * 3, s.H * 3, '#');
    l.cellSource.assign(static_cast<size_t>(l.width) * static_cast<size_t>(l.height), std::string()); // which tile made each cell (158-8)
    const wfc::TileSet& set = *s.built.tiles;
    const auto& pieces = wfcPieces();
    int rooms = 0;
    for (int by = 0; by < s.H; ++by) {
        for (int bx = 0; bx < s.W; ++bx) {
            const int v = s.out.tiles[static_cast<size_t>(bx) + static_cast<size_t>(by) * static_cast<size_t>(s.W)];
            if (v < 0) continue;
            const wfc::Variant& var = set.variants()[static_cast<size_t>(v)];
            const WfcPiece& piece = pieces[static_cast<size_t>(var.tile)];
            const bool room = std::string(piece.name) == "room" || std::string(piece.name) == "door";
            // The block turned var.turn quarter turns (+x towards +y), as wfc_world.lua's turned().
            std::array<std::array<char, 3>, 3> b{};
            for (size_t y = 0; y < 3; ++y)
                for (size_t x = 0; x < 3; ++x) b[y][x] = piece.block[y][x];
            for (int t = 0; t < var.turn % 4; ++t) {
                std::array<std::array<char, 3>, 3> n{};
                for (size_t y = 0; y < 3; ++y)
                    for (size_t x = 0; x < 3; ++x) n[x][2 - y] = b[y][x];
                b = n;
            }
            const std::string source = std::string("WFC tile '") + piece.name + "'" + (var.turn % 4 ? ", turned " + std::to_string(var.turn % 4 * 90) + " deg" : std::string()) +
                                       " at block (" + std::to_string(bx) + ", " + std::to_string(by) + ")";
            for (int y = 0; y < 3; ++y)
                for (int x = 0; x < 3; ++x) {
                    const char c = b[static_cast<size_t>(y)][static_cast<size_t>(x)];
                    l.set(bx * 3 + x, by * 3 + y, c == '#' ? '#' : (room ? '.' : ','));
                    l.cellSource[static_cast<size_t>(bx * 3 + x) + static_cast<size_t>(by * 3 + y) * static_cast<size_t>(l.width)] = source;
                }
            if (room) ++rooms;
        }
    }
    // The graph: the entrance and the far room the setup fixed, joined by the path.
    Node e;
    e.kind = "entrance";
    e.cell = { s.mid * 3, (s.H - 2) * 3 };
    e.size = { 3, 3 };
    e.tags = { "torch-room" };
    Node far;
    far.kind = "boss";
    far.cell = { s.mid * 3, 3 };
    far.size = { 3, 3 };
    far.depth = 1;
    far.intensity = 1.0f;
    far.tags = { "boss", "chest" };
    l.nodes = { e, far };
    l.links = { Link{ 0, 1, 0, false, false } };
    l.startCell = { s.mid * 3 + 1, (s.H - 2) * 3 + 1 };
    l.endCell = { s.mid * 3 + 1, 4 };
    l.stats["room-blocks"] = rooms;
}

void wfcDress(Context& ctx) {
    const Theme theme = themeOf(ctx.params());
    WfcScratch& s = wfcOf(ctx);
    Layout& l = ctx.layout();
    l.cell = theme.cell;
    const int sx = s.mid * 3 + 1, sy = (s.H - 2) * 3 + 1;
    l.set(sx, sy, 'S');
    l.hasSpawn = true;
    l.spawn = l.cellPos(sx, sy, 0.1f);
    l.spawnYaw = 180.0f;
    l.markers.push_back({ "spawn", l.spawn, l.spawnYaw, 0 });
    torchAt(l, sx, sy - 1, 0); // a torch just ahead, so you start in its light
    const int cx = s.mid * 3 + 1, cy = 4;
    l.set(cx, cy, 'C');
    l.markers.push_back({ "chest", l.cellPos(cx, cy), 90.0f, 1 });
    // Torches on about one corridor cell in three that has a wall beside it (at most 16).
    Rng rng = ctx.rng();
    int lamps = 0;
    for (int y = 0; y < l.height && lamps < 16; ++y)
        for (int x = 0; x < l.width && lamps < 16; ++x) {
            if (l.at(x, y) != ',' || (x % 3) != 1 || (y % 3) != 1) continue;
            if (rng.unit() < 0.4f) {
                torchAt(l, x, y, -1);
                ++lamps;
            }
        }
    dress(ctx, theme);
    applyThemes(ctx);
}

} // namespace

Generator dungeonGenerator() {
    Generator g;
    g.name = "dungeon";
    g.title = "Rooms and corridors dungeon";
    g.tip = "rooms joined as a tree with a few loops; entrance at the bottom, the boss room the most steps away";
    g.version = 3; // 2: the rule book (task 195); 3: pieces from the kit tags, the cell from the kit (task 171); tiers, sections, forks, floors, the dep check (task 210)
    g.params = {
        Param::integer("seed", 1, 0, 2147483647, "the same seed always makes the same dungeon"),
        Param::integer("width", 48, 16, 256, "grid cells across"),
        Param::integer("height", 36, 16, 256, "grid cells deep"),
        Param::integer("rooms", 10, 2, 80, "rooms wanted (fewer when they don't fit)"),
        Param::integer("roomMin", 4, 2, 30, "smallest room side, cells"),
        Param::integer("roomMax", 8, 2, 30, "largest room side, cells"),
        Param::real("oneWays", 0.0, 0.0, 1.0, "with the mission grammar: chance a loop door is one-way, a drop back towards the entrance (task 172)"),
        Param::real("loops", 0.25, 0.0, 1.0, "chance a room also joins a near room: 0 a tree, 1 many ways round"),
        Param::integer("torchEvery", 6, 0, 64, "a torch every this many corridor cells (0 none)"),
    };
    g.params.push_back(Param::choice("mission", { "none", "grammar" }, "none", "grammar: the rooms and doors come from the mission grammar (task 213): acts, keys behind tests, a closed boss room"));
    addThemeParams(g);
    addRuleParams(g);
    rules::addParams(g); // task 210: tier, players, sections, goal, forks, style, floors, ...
    g.stages = {
        { "rooms", "drop the rooms on the grid, a cell of rock between any two", placeRooms },
        { "graph", "join them: spanning tree + loops; entrance, boss, depth, intensity, room tags", linkRooms },
        rules::missionStage(),
        { "corridors", "carve each link as an L-shaped corridor; doorways where one enters a room", carveCorridors },
        rulesStage(),
        rules::puzzlesStage(),
        { "dress", "entrance, boss, chests, torches; kit pieces and wall colliders", dressDungeon },
        { "spawns", "enemies in the kill-quota rooms, the boss in its room (task 210: by the rules, with props and a fortress's heights)", spawnDungeon },
        rules::checkStage(),
    };
    return g;
}

Generator wfcDungeonGenerator() {
    Generator g;
    g.name = "wfc";
    g.title = "Wave Function Collapse dungeon";
    g.tip = "corridors and rooms from task 162's WFC tiles; the entrance at the bottom joined to the far room";
    g.version = 3; // 2: the rule book (task 195); 3: pieces from the kit tags, the cell from the kit (task 171)
    g.params = {
        Param::integer("seed", 162, 0, 2147483647, "the same seed always makes the same dungeon"),
        Param::integer("width", 9, 3, 40, "blocks across (3 x 3 cells each, a ring of rock round them)"),
        Param::integer("height", 7, 3, 40, "blocks deep"),
        Param::integer("minRooms", 8, 0, 400, "room blocks at least"),
        Param::integer("maxCross", 2, 0, 400, "crossings at most"),
        Param::integer("tries", 4, 1, 64, "fresh starts with a new seed before it gives up"),
    };
    addThemeParams(g);
    addRuleParams(g);
    g.stages = {
        { "solve", "Wave Function Collapse over the blocks, path from the entrance to the far room", wfcSolve },
        { "map", "each block as 3 x 3 cells; entrance and far room as the graph", wfcMap },
        rulesStage(),
        { "dress", "entrance torch, chest, corridor torches; kit pieces and wall colliders", wfcDress },
    };
    return g;
}

} // namespace khy::gen
