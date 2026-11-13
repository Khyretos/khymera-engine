#include "TownLayout.h"

#include "Interiors.h"

#include "kke/Index.h"
#include "kke/Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <glm/gtc/constants.hpp>
#include <utility>

namespace kke_crowd {

namespace {

constexpr int kBlockTiles = 6; // pavement ring + 4 x 4 inside
constexpr int kRoadTiles = 2;
constexpr float kPavementTop = 0.03f; // SM_Env_Sidewalk_01's top
constexpr float kRingInset = 2.7f;    // the pavement's walking line, from the kerb
constexpr float kRingWidth = 2.6f;    // walkers spread over this much of it
// Where the street lamp's bulb is in its pole's file (SM_Prop_LightPole_Base_01: 6.48 m high, its arm
// reaching 2.31 m along +z), and the rooms' lights under their ceilings, metres above the floor.
constexpr glm::vec3 kStreetBulb(0.0f, 6.15f, 2.05f);
constexpr float kRoomBulb = 2.55f;
constexpr float kPanelAt = 2.9f; // the ceiling's light panel (POLYGON Office, 3 cm thick) just under the ceiling

enum class Block : uint8_t { Shops, Tower, Hall, Park, Plaza };

// Degrees that turn a piece's front (+Z) to face `dir` (one of the four axes).
float facing(const glm::vec2& dir) { return glm::degrees(std::atan2(dir.x, dir.y)); }

struct Builder {
    TownLayout out;
    float T = 5.0f;
    int N = 0;          // tiles per side
    float half = 0.0f;
    kke::Rng rng;

    int nextUnit = 0;        // the kit's units so far (TownKit.h): every block's are numbered on
    bool furnishFlats = true;

    explicit Builder(const TownOptions& o) : T(o.tile), rng(o.seed), furnishFlats(o.furnishFlats) {}

    glm::vec3 tileCentre(int i, int j) const { return { -half + (static_cast<float>(i) + 0.5f) * T, 0.0f, -half + (static_cast<float>(j) + 0.5f) * T }; }
    int add(const std::string& model, glm::vec3 pos, float yaw = 0.0f, float scale = 1.0f) {
        TownPiece p;
        p.model = model;
        p.pos = pos;
        p.yaw = yaw;
        p.scale = scale;
        out.pieces.push_back(p);
        return static_cast<int>(out.pieces.size() - 1);
    }
    int tile(const std::string& model, int i, int j, float yaw = 0.0f) {
        const int k = add(model, tileCentre(i, j), yaw);
        out.pieces[static_cast<size_t>(k)].stretch = true;
        return k;
    }
    void spot(glm::vec3 pos, kke::CrowdAction action, float spread, int capacity, float minStay, float maxStay, float yaw = 0.0f,
              glm::vec3 lookAt = glm::vec3(0.0f), bool faceCentre = false) {
        kke::CrowdSpot s;
        s.pos = pos;
        s.pos.y = kPavementTop;
        s.action = action;
        s.spread = spread;
        s.capacity = capacity;
        s.minStay = minStay;
        s.maxStay = maxStay;
        s.yaw = yaw;
        s.lookAt = lookAt;
        s.faceCentre = faceCentre;
        out.spots.push_back(s);
    }
    // A bench at `pos` facing `dir`, and its two seats (the first's spot index is returned).
    int bench(glm::vec3 pos, glm::vec2 dir) {
        const float yaw = facing(dir);
        add("SM_Prop_ParkBench_01", pos, yaw);
        const glm::vec2 side(dir.y, -dir.x);
        for (float s : { -0.5f, 0.5f }) {
            const glm::vec3 seat = pos + glm::vec3(side.x * s + dir.x * 0.12f, 0.0f, side.y * s + dir.y * 0.12f);
            spot(seat, kke::CrowdAction::Sit, 0.0f, 1, 12.0f, 40.0f, glm::radians(yaw));
        }
        return static_cast<int>(out.spots.size()) - 2;
    }
    int lastSpot() const { return static_cast<int>(out.spots.size()) - 1; }
    // Furniture in room `room` (TownLayout::rooms), and its spots: the counter, tables and shelves
    // as `place`'s post and seats (no place: furniture only, a flat's).
    void furnish(TownPlace* place, const Interior& inside, int room) {
        const KitRoom& r = out.rooms[static_cast<size_t>(room)];
        const float yaw = roomYaw(r);
        for (const RoomPiece& rp : inside.pieces) {
            const int k = add(rp.model, roomPoint(r, rp.at, rp.lift), yaw + rp.turn);
            out.pieces[static_cast<size_t>(k)].room = room;
        }
        if (!place) return;
        for (const RoomSpot& rs : inside.spots) {
            out.spots.push_back(roomCrowdSpot(rs, r.mid, yaw));
            const int id = lastSpot();
            if (rs.use == RoomSpot::Use::Post) place->post = id;
            else place->seats.push_back(id);
        }
        place->interior = !inside.spots.empty();
        place->room = room;
    }
    TownPlace& place(kke::LifePlaceKind kind, glm::vec3 door, int block) {
        TownPlace p;
        p.kind = kind;
        p.door = door;
        p.door.y = kPavementTop;
        p.block = block;
        out.places.push_back(p);
        return out.places.back();
    }
};

} // namespace

TownLayout buildTown(const TownOptions& o) {
    Builder b(o);
    const int blocks = std::max(1, o.blocks);
    b.N = blocks * kBlockTiles + (blocks + 1) * kRoadTiles;
    b.out.extent = static_cast<float>(b.N) * b.T;
    b.half = b.out.extent * 0.5f;
    b.out.pavementY = kPavementTop;
    const float T = b.T;
    const int pitch = kBlockTiles + kRoadTiles;

    // Which block is what: the plaza in the middle, the hall and towers at the corners, parks between.
    std::vector<Block> kind(static_cast<size_t>(blocks * blocks), Block::Shops);
    auto kindAt = [&](int bx, int bz) -> Block& { return kind[kke::toIndex(bz * blocks + bx)]; };
    if (blocks >= 3) {
        kindAt(blocks / 2, blocks / 2) = Block::Plaza;
        kindAt(0, 0) = Block::Tower;
        kindAt(blocks - 1, blocks - 1) = Block::Tower;
        kindAt(blocks - 1, 0) = Block::Hall;
        kindAt(0, blocks - 1) = Block::Tower;
        kindAt(blocks / 2 - 1, blocks / 2 + 1) = Block::Park;
        kindAt(blocks / 2 + 1, blocks / 2 - 1) = Block::Park;
    }

    // ---- the ground: roads and pavements, tile by tile
    auto roadPos = [&](int i) { return i < kRoadTiles || (i - kRoadTiles) % pitch >= kBlockTiles; };
    auto local = [&](int i) { return (i - kRoadTiles) % pitch; }; // inside a block: 0..5
    // A crossing's road tiles: beside a block's first or last row (a corner of the block), between two blocks.
    auto crossingRow = [&](int j) { return !roadPos(j) && (local(j) == 0 || local(j) == kBlockTiles - 1); };
    auto innerRoad = [&](int i) { return roadPos(i) && i >= kRoadTiles && i < b.N - kRoadTiles; };
    for (int j = 0; j < b.N; ++j)
        for (int i = 0; i < b.N; ++i) {
            const bool ri = roadPos(i), rj = roadPos(j);
            if (!ri && !rj) {
                b.tile("SM_Env_Sidewalk_01", i, j);
                continue;
            }
            if (ri && rj) {
                b.tile("SM_Env_Road_Bare_01", i, j);
                continue;
            }
            // A road running along Z (ri) or along X (rj); zebra crossings where the pavements meet across it.
            if (ri && innerRoad(i) && crossingRow(j)) b.tile("SM_Env_Road_Crossing_01", i, j, 0.0f);
            else if (rj && innerRoad(j) && crossingRow(i)) b.tile("SM_Env_Road_Crossing_01", i, j, 90.0f);
            else b.tile("SM_Env_Road_01", i, j, ri ? 0.0f : 90.0f);
        }

    // ---- each block: its pavement ring's walking line, its buildings, its props and spots
    // Block-local position (metres from the block's corner) to the world.
    std::vector<std::array<uint32_t, 20>> rings(static_cast<size_t>(blocks * blocks));
    auto corner = [&](int bx, int bz) {
        const glm::vec3 c = b.tileCentre(kRoadTiles + bx * pitch, kRoadTiles + bz * pitch);
        return glm::vec3(c.x - T * 0.5f, 0.0f, c.z - T * 0.5f);
    };
    const float side = static_cast<float>(kBlockTiles) * T; // 30 m
    auto ringCoord = [&](int k) { return std::clamp(T * 0.5f + T * static_cast<float>(k), kRingInset, side - kRingInset); };
    auto at = [&](int bx, int bz, float lx, float lz) {
        const glm::vec3 c = corner(bx, bz);
        return glm::vec3(c.x + lx, kPavementTop, c.z + lz);
    };
    kke::CrowdWalkMap& map = b.out.map;
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            // The ring: 20 nodes, tile by tile round the block (south side west to east, then up the east...).
            std::array<uint32_t, 20>& ring = rings[kke::toIndex(bz * blocks + bx)];
            int n = 0;
            for (int k = 0; k < 6; ++k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, ringCoord(k), kRingInset), kRingWidth);
            for (int k = 1; k < 6; ++k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, side - kRingInset, ringCoord(k)), kRingWidth);
            for (int k = 4; k >= 0; --k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, ringCoord(k), side - kRingInset), kRingWidth);
            for (int k = 4; k >= 1; --k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, kRingInset, ringCoord(k)), kRingWidth);
            for (int k = 0; k < 20; ++k) map.link(ring[static_cast<size_t>(k)], ring[static_cast<size_t>((k + 1) % 20)]);
        }
    // Ring node at block-local tile (lx, lz) on the ring.
    auto ringNode = [&](int bx, int bz, int lx, int lz) -> uint32_t {
        const std::array<uint32_t, 20>& ring = rings[kke::toIndex(bz * blocks + bx)];
        if (lz == 0) return ring[static_cast<size_t>(lx)];
        if (lx == 5) return ring[kke::toIndex(5 + lz)];
        if (lz == 5) return ring[kke::toIndex(10 + (5 - lx))];
        return ring[kke::toIndex(15 + (5 - lz))];
    };
    // Crossings at every corner, to the next block east (walking along X: light group 0) and north (group 1).
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            if (bx + 1 < blocks)
                for (int lz : { 0, 5 }) map.link(ringNode(bx, bz, 5, lz), ringNode(bx + 1, bz, 0, lz), 0);
            if (bz + 1 < blocks)
                for (int lx : { 0, 5 }) map.link(ringNode(bx, bz, lx, 5), ringNode(bx, bz + 1, lx, 0), 1);
        }

    const std::array<const char*, 3> trees{ "SM_Env_Tree_01", "SM_Env_Tree_02", "SM_Env_Tree_03" };
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            const Block k = kindAt(bx, bz);
            const glm::vec3 mid = at(bx, bz, side * 0.5f, side * 0.5f);
            // The four sides: outward direction, and block-local point on the kerb line at distance d along it.
            struct Side {
                glm::vec2 out;
                std::function<glm::vec3(float along, float in)> p;
            };
            const std::array<Side, 4> sides{ {
                { { 0, -1 }, [&, bx, bz](float a, float in) { return at(bx, bz, a, in); } },
                { { 1, 0 }, [&, bx, bz](float a, float in) { return at(bx, bz, side - in, a); } },
                { { 0, 1 }, [&, bx, bz](float a, float in) { return at(bx, bz, side - a, side - in); } },
                { { -1, 0 }, [&, bx, bz](float a, float in) { return at(bx, bz, in, side - a); } },
            } };
            // Kerb-side props along the ring: lamps, trees, bins, a hydrant; benches facing the walkway.
            for (int s = 0; s < 4; ++s) {
                const Side& sd = sides[static_cast<size_t>(s)];
                const glm::vec2 in(-sd.out.x, -sd.out.y);
                for (float along : { 7.5f, 22.5f }) {
                    TownLamp lamp;
                    lamp.kind = TownLamp::Kind::Street;
                    lamp.piece = b.add("SM_Prop_LightPole_Base_01", sd.p(along, 0.45f), facing(sd.out) + 90.0f);
                    lamp.pos = kStreetBulb;
                    b.out.lamps.push_back(lamp);
                }
                if (k != Block::Plaza) b.add(trees[b.rng.below(3)], sd.p(15.0f, 0.8f), b.rng.range(0.0f, 360.0f));
                b.add(b.rng.chance(0.5f) ? "SM_Prop_Trashbin_01" : "SM_Prop_Trashbin_02", sd.p(10.6f, 0.5f), facing(in));
                if (s == 0 || s == 2) b.add("SM_Prop_Hydrant_01", sd.p(19.5f, 0.45f), facing(in));
                if (s == 1) b.add("SM_Prop_Mailbox_01", sd.p(12.0f, 0.5f), facing(in));
                b.bench(sd.p(18.0f, 0.62f), in);
                // Crossing lights at the corners where people cross.
                // Crossing lights at the corners: a pole, its walk-light box and the lens that turns red or green.
                // Sides 0 and 2 face roads along X (crossed walking along Z: group 1), sides 1 and 3 the others.
                {
                    const glm::vec3 pole = sd.p(2.0f, 0.35f);
                    const float yaw = facing(sd.out);
                    b.add("SM_Prop_LightPole_Base_02", pole, yaw);
                    const int box = b.add("SM_Prop_LightPole_CrossLights_01", pole + glm::vec3(0.0f, kPavementTop, 0.0f), yaw);
                    b.out.pieces[static_cast<size_t>(box)].keepPivot = true;
                    // From its pivot the box's face (0.46 x 0.40) is at x 0.24, y 2.65, facing +z at
                    // z 0.28 (its clamp round the pole at z 0): the lens sits on that face.
                    const float r = glm::radians(yaw);
                    const glm::vec2 faceAt(0.24f, 0.292f); // x, z
                    const glm::vec3 lens(faceAt.x * std::cos(r) + faceAt.y * std::sin(r), 2.65f + kPavementTop, -faceAt.x * std::sin(r) + faceAt.y * std::cos(r));
                    b.out.signals.push_back({ pole + lens, yaw, (s == 0 || s == 2) ? 1 : 0 });
                }
                // A chat on the pavement now and then.
                b.spot(sd.p(5.0f, kRingInset), kke::CrowdAction::Talk, 0.7f, 3, 10.0f, 30.0f, 0.0f, glm::vec3(0.0f), true);
                if (s == 0 && (bx + bz) % 2 == 0) {
                    b.add("SM_Prop_BusStop_01", sd.p(25.0f, 0.75f), facing(in));
                    b.spot(sd.p(25.0f, 2.3f), kke::CrowdAction::Idle, 1.4f, 5, 15.0f, 45.0f, 0.0f, sd.p(25.0f, -3.0f));
                    b.place(kke::LifePlaceKind::BusStop, sd.p(25.0f, kRingInset), bz * blocks + bx);
                }
            }
            switch (k) {
            case Block::Shops: {
                // A ring of twelve buildings round a courtyard, each a 5 x 5 m shop with flats over it, built
                // from the modular kit (TownKit.h): glass and a door to the street, plain walls at the back,
                // windows all round the flats, a flat roof. Every building in a block is as high as the
                // others (one roofline). Each side has two shops and the corner shop at its end (its first
                // tile is the side before's corner).
                const int floors = b.rng.range(1, 4);
                // What each shop sells: its own generator, so the town's buildings stay as they were.
                kke::Rng trade(o.seed * 7919u + static_cast<uint64_t>(bz * blocks + bx));
                KitPlan plan;
                plan.origin = at(bx, bz, 0.0f, 0.0f);
                plan.origin.y = kPavementTop;
                plan.cells = glm::ivec2(static_cast<int>(side / kKitModule + 0.5f));
                plan.inside = glm::vec2(side * 0.5f);
                struct Unit {
                    kke::LifePlaceKind sells;
                    glm::vec3 front; // its middle at the pavement's walking line
                    glm::vec2 out;
                    bool corner;
                };
                std::vector<Unit> units;
                for (int s = 0; s < 4; ++s) {
                    const Side& sd = sides[static_cast<size_t>(s)];
                    for (int t = 2; t <= 4; ++t) {
                        const float along = T * (static_cast<float>(t) + 0.5f);
                        const glm::vec3 mid = sd.p(along, T * 1.5f);
                        const glm::vec3 local = mid - plan.origin; // block-local, the tile's middle
                        KitUnit u;
                        u.cell = glm::ivec2(static_cast<int>(std::floor(local.x / kKitModule)) - 1, static_cast<int>(std::floor(local.z / kKitModule)) - 1);
                        u.size = glm::ivec2(2);
                        u.storeys = floors + 1;
                        u.use = KitUse::Shop;
                        u.look = static_cast<uint8_t>(b.rng.below(20));
                        u.doorCell = static_cast<int>(b.rng.below(2));
                        plan.units.push_back(u);
                        const bool cornerTile = t == 4; // each side owns the corner at its end
                        const uint32_t roll = trade.below(100);
                        const kke::LifePlaceKind sells = cornerTile ? kke::LifePlaceKind::CornerShop
                                                         : roll < 55     ? kke::LifePlaceKind::Shop
                                                         : roll < 72     ? kke::LifePlaceKind::Bakery
                                                                         : kke::LifePlaceKind::Cafe;
                        units.push_back({ sells, sd.p(along, kRingInset), sd.out, cornerTile });
                        // People stop to look in the window.
                        if (!cornerTile && b.rng.chance(0.6f))
                            b.spot(sd.p(along, kRingInset + 1.0f), kke::CrowdAction::Idle, 0.6f, 2, 5.0f, 18.0f, 0.0f, sd.p(along, T + 0.3f) + glm::vec3(0, 1.4f, 0));
                    }
                }
                const int firstUnit = b.nextUnit;
                b.nextUnit += static_cast<int>(plan.units.size());
                KitBuilt built = buildKit(plan, firstUnit);
                const int firstRoom = static_cast<int>(b.out.rooms.size());
                b.out.kit.insert(b.out.kit.end(), built.pieces.begin(), built.pieces.end());
                b.out.rooms.insert(b.out.rooms.end(), built.rooms.begin(), built.rooms.end());
                for (size_t u = 0; u < units.size(); ++u) {
                    // The shop's door: on the pavement's walking line in front of its door's wall.
                    glm::vec3 door = units[u].front;
                    for (const KitPiece& kp : built.pieces)
                        if (kp.unit == firstUnit + static_cast<int>(u) && kp.role == KitRole::ShopGlassDoor) {
                            const float a = glm::radians(kp.yaw);
                            const glm::vec3 wallMid = kp.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (kKitModule * 0.5f);
                            const glm::vec3 n(std::sin(a), 0.0f, std::cos(a));
                            door = wallMid + n * (T - kRingInset);
                            break;
                        }
                    const int shopRoom = firstRoom + static_cast<int>(u) * (floors + 1);
                    const uint32_t placeIndex = static_cast<uint32_t>(b.out.places.size());
                    {
                        TownPlace& sold = b.place(units[u].sells, door, bz * blocks + bx);
                        b.furnish(&sold, shopInterior(units[u].sells), shopRoom);
                    }
                    TownLamp shopLight;
                    shopLight.kind = TownLamp::Kind::Shop;
                    shopLight.room = shopRoom;
                    shopLight.place = static_cast<int>(placeIndex);
                    shopLight.pos = roomPoint(b.out.rooms[static_cast<size_t>(shopRoom)], { 0.0f, 0.0f }, kRoomBulb);
                    b.out.lamps.push_back(shopLight);
                    b.add("SM_Bld_Ceiling_Panel_Light_01", roomPoint(b.out.rooms[static_cast<size_t>(shopRoom)], { 0.0f, 0.0f }, kPanelAt), roomYaw(b.out.rooms[static_cast<size_t>(shopRoom)]));
                    b.out.pieces.back().room = shopRoom;
                    // The flats over it: a household a floor (and their share of the block), lit in the evening.
                    TownPlace& home = b.place(kke::LifePlaceKind::Home, units[u].front + glm::vec3(units[u].out.y, 0.0f, -units[u].out.x) * 1.2f, bz * blocks + bx);
                    home.homes = floors * 3;
                    for (int f = 1; f <= floors; ++f) {
                        const int room = shopRoom + f;
                        if (b.furnishFlats) b.furnish(nullptr, flatInterior(b.rng.below(1000)), room);
                        TownLamp flat;
                        flat.kind = TownLamp::Kind::Flat;
                        flat.room = room;
                        flat.pos = roomPoint(b.out.rooms[static_cast<size_t>(room)], { 0.0f, 0.0f }, kRoomBulb);
                        flat.on = b.rng.range(16.5f, 19.5f);
                        flat.off = std::fmod(b.rng.range(21.5f, 25.5f), 24.0f);
                        b.out.lamps.push_back(flat);
                    }
                }
                // The courtyard: a tree in each corner of it, out of the walkers' way (nobody goes in).
                for (const glm::vec2& c : { glm::vec2(12.0f, 12.0f), glm::vec2(18.0f, 18.0f) }) b.add(trees[b.rng.below(3)], at(bx, bz, c.x, c.y), b.rng.range(0.0f, 360.0f));
                break;
            }
            case Block::Tower: {
                glm::vec3 pos = mid;
                pos.y = kPavementTop;
                b.add(b.rng.chance(0.5f) ? "SM_Bld_OfficeSquare_01" : "SM_Bld_OfficeOld_Large_01", pos, 90.0f * static_cast<float>(b.rng.below(4)), 100.0f);
                b.place(kke::LifePlaceKind::Office, sides[0].p(15.0f, kRingInset), bz * blocks + bx);
                for (int s = 0; s < 4; ++s) {
                    const Side& sd = sides[static_cast<size_t>(s)];
                    b.add("SM_Prop_Planter_01", sd.p(10.0f, 5.6f), facing(sd.out));
                    b.add("SM_Prop_Planter_01", sd.p(20.0f, 5.6f), facing(sd.out));
                    b.spot(sd.p(15.0f, 4.2f), kke::CrowdAction::Talk, 0.9f, 4, 10.0f, 30.0f, 0.0f, glm::vec3(0.0f), true);
                }
                break;
            }
            case Block::Hall: {
                glm::vec3 pos = mid;
                pos.y = kPavementTop;
                b.add("SM_Bld_CityHall_01", pos, 0.0f, 100.0f);
                b.place(kke::LifePlaceKind::CityHall, sides[0].p(15.0f, kRingInset), bz * blocks + bx);
                b.spot(sides[0].p(15.0f, 4.0f), kke::CrowdAction::Cheer, 2.0f, 10, 10.0f, 30.0f, 0.0f, mid + glm::vec3(0, 3.0f, 0));
                break;
            }
            case Block::Park:
            case Block::Plaza: {
                // Paths: a 4 x 4 grid of nodes inside, joined to the ring.
                std::array<std::array<uint32_t, 4>, 4> inner{};
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i)
                        inner[static_cast<size_t>(j)][static_cast<size_t>(i)] =
                            map.addNode(at(bx, bz, T * (static_cast<float>(i) + 1.5f), T * (static_cast<float>(j) + 1.5f)), 3.0f);
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        const uint32_t n = inner[static_cast<size_t>(j)][static_cast<size_t>(i)];
                        if (i + 1 < 4) map.link(n, inner[static_cast<size_t>(j)][kke::toIndex(i + 1)]);
                        if (j + 1 < 4) map.link(n, inner[kke::toIndex(j + 1)][static_cast<size_t>(i)]);
                    }
                for (int t = 0; t < 4; ++t) {
                    map.link(inner[0][static_cast<size_t>(t)], ringNode(bx, bz, t + 1, 0));
                    map.link(inner[3][static_cast<size_t>(t)], ringNode(bx, bz, t + 1, 5));
                    map.link(inner[static_cast<size_t>(t)][0], ringNode(bx, bz, 0, t + 1));
                    map.link(inner[static_cast<size_t>(t)][3], ringNode(bx, bz, 5, t + 1));
                }
                if (k == Block::Park) {
                    // Trees between the paths, benches facing them, a few groups chatting on the grass.
                    for (float tx : { 10.0f, 20.0f })
                        for (float tz : { 10.0f, 20.0f }) b.add(trees[b.rng.below(3)], at(bx, bz, tx, tz), b.rng.range(0.0f, 360.0f));
                    // (The paths run along 7.5, 12.5, 17.5 and 22.5 m: everything else stands between them.)
                    const int b1 = b.bench(at(bx, bz, 10.0f, 15.0f), { 1, 0 });
                    const int b2 = b.bench(at(bx, bz, 20.0f, 15.0f), { -1, 0 });
                    b.add("SM_Prop_PotPlant_02", at(bx, bz, 15.0f, 15.0f), 0.0f);
                    b.spot(at(bx, bz, 15.0f, 10.0f), kke::CrowdAction::Talk, 1.0f, 4, 10.0f, 35.0f, 0.0f, glm::vec3(0.0f), true);
                    const int chat = b.lastSpot();
                    b.spot(at(bx, bz, 15.0f, 20.0f), kke::CrowdAction::Dance, 1.6f, 6, 10.0f, 30.0f);
                    TownPlace& park = b.place(kke::LifePlaceKind::Park, at(bx, bz, 7.5f, 7.5f), bz * blocks + bx);
                    park.seats = { b1, b1 + 1, b2, b2 + 1, chat, b.lastSpot() };
                } else {
                    // The plaza: a busker and an audience, a hot dog stand, tables under umbrellas, benches.
                    b.out.plaza = mid;
                    const glm::vec3 busker = at(bx, bz, 15.0f, 15.0f);
                    // The busker's pitch is the busker's (kke::LifeSim sends them at noon); the audience gathers while they play.
                    b.spot(busker, kke::CrowdAction::Dance, 0.0f, 1, 30.0f, 90.0f, 0.0f);
                    const int pitchSpot = b.lastSpot();
                    b.out.spots.back().staffOnly = true;
                    b.spot(busker + glm::vec3(0, 0, -4.5f), kke::CrowdAction::Cheer, 2.6f, 16, 10.0f, 40.0f, 0.0f, busker + glm::vec3(0, 1.2f, 0));
                    b.out.spots.back().needs = pitchSpot;
                    const int audience = b.lastSpot();
                    b.add("SM_Prop_HotdogStand_01", at(bx, bz, 8.0f, 22.0f), 180.0f);
                    // Behind the stand, its vendor; in front, the queue (only while someone is serving).
                    b.spot(at(bx, bz, 8.0f, 23.4f), kke::CrowdAction::Idle, 0.0f, 1, 30.0f, 90.0f, 0.0f, at(bx, bz, 8.0f, 19.0f) + glm::vec3(0, 1.6f, 0));
                    const int vendor = b.lastSpot();
                    b.out.spots.back().staffOnly = true;
                    b.spot(at(bx, bz, 8.0f, 19.0f), kke::CrowdAction::Idle, 1.0f, 4, 6.0f, 20.0f, 0.0f, at(bx, bz, 8.0f, 22.0f) + glm::vec3(0, 1.2f, 0));
                    b.out.spots.back().needs = vendor;
                    TownPlace& stand = b.place(kke::LifePlaceKind::Plaza, at(bx, bz, 7.5f, 17.5f), bz * blocks + bx);
                    stand.post = vendor;
                    stand.seats = { b.lastSpot() };
                    TownPlace& plaza = b.place(kke::LifePlaceKind::Plaza, at(bx, bz, 15.0f, 12.5f), bz * blocks + bx);
                    plaza.post = pitchSpot;
                    plaza.seats = { audience };
                    for (const glm::vec2& p : { glm::vec2(20.5f, 21.0f), glm::vec2(23.0f, 9.0f) }) {
                        const glm::vec3 c = at(bx, bz, p.x, p.y);
                        b.add("SM_Prop_PicnicTable_01", c, 0.0f);
                        // A café parasol (POLYGON Shops) through the table, 2.6 m tall. Without that pack,
                        // City's walking umbrella (1.6 m across, its crook at the bottom), open and upright
                        // at 1.8x: a 2.9 m parasol whose stick stands on the table, its rim about 2.8 m up.
                        const int parasol = b.add("SM_Prop_Cafe_Parasol_01", c, 0.0f);
                        TownPiece& pp = b.out.pieces[static_cast<size_t>(parasol)];
                        pp.fitHeight = 2.6f;
                        pp.fallback = "SM_Prop_Umbrella_01";
                        pp.fallbackScale = 1.8f;
                        pp.fallbackLift = 1.01f;
                        // People out for lunch or a coffee sit here (the plaza's seats, kke::LifeSim).
                        for (float sx : { -0.55f, 0.55f })
                            for (float sz : { -0.62f, 0.62f }) {
                                b.spot(c + glm::vec3(sx, 0.0f, sz), kke::CrowdAction::SitTalk, 0.0f, 1, 15.0f, 45.0f, sz > 0.0f ? glm::pi<float>() : 0.0f);
                                b.out.places.back().seats.push_back(b.lastSpot());
                            }
                    }
                    for (const int seat : { b.bench(at(bx, bz, 7.5f, 9.0f), { 0, 1 }), b.bench(at(bx, bz, 22.5f, 15.5f), { -1, 0 }) })
                        for (int half = 0; half < 2; ++half) b.out.places.back().seats.push_back(seat + half);
                    for (float t : { 6.5f, 23.5f }) b.add("SM_Prop_Planter_02", at(bx, bz, t, 6.5f), 0.0f);
                    b.add("SM_Prop_PotPlant_01", at(bx, bz, 6.5f, 23.5f), 0.0f);
                    b.add("SM_Prop_PotPlant_01", at(bx, bz, 23.5f, 23.5f), 0.0f);
                }
                break;
            }
            }
        }

    // The street-level camera: along the pavement of the road north of the second row, west to east, and back along the next.
    const int row = std::min(1, blocks - 1);
    // In the first lane (3.5 m from the kerb): clear of the lamps' arms and the corner poles.
    const float zA = corner(0, row).z + side + 3.5f;
    const float zB = corner(0, std::min(row + 1, blocks - 1)).z + side + 3.5f;
    b.out.streetPath = { glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zA), glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zA),
                         glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zB), glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zB) };
    if (blocks < 3) b.out.plaza = glm::vec3(0.0f, kPavementTop, 0.0f);
    return std::move(b.out);
}

} // namespace kke_crowd
