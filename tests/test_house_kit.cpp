// khy/HouseKit.h (G433): a row of rijtjeshuizen, a twee-onder-een-kap and a villa with real proportions, livable: from the
// street a person walks to every room, stair, fixture, the garden, the shed and the brandgang (Kees 2026-12-08).
#include "khy/HouseKit.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace khy::housekit;

namespace {

House make(Type type, uint32_t seed, int units = 3) {
    Params p;
    p.type = type;
    p.seed = seed;
    p.units = units;
    return generate(p);
}

std::string why(const House& h) {
    std::string s = std::string(typeName(h.params.type)) + " seed " + std::to_string(h.params.seed) + "\n";
    for (const std::string& l : h.report.lines) s += l + "\n";
    return s;
}

// KHY_HOUSE_PICTURES=<folder>: each check's top-down picture as a PPM (the proof sheet converts them).
void pictures(const House& h, const std::string& name) {
    const char* dir = std::getenv("KHY_HOUSE_PICTURES");
    if (!dir || !*dir) return;
    std::filesystem::create_directories(dir);
    for (size_t i = 0; i < h.checks.size(); ++i) {
        const Check& c = h.checks[i];
        int w = 0, ht = 0;
        const std::vector<uint8_t> rgb = khy::walkreach::picture(c.result, c.plan, c.targets, 4, &w, &ht);
        std::ofstream f(std::string(dir) + "/" + name + "-" + std::to_string(i) + ".ppm", std::ios::binary);
        f << "P6\n" << w << " " << ht << "\n255\n";
        f.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    }
}

int count(const House& h, const std::string& kind) {
    int n = 0;
    for (const PlotArea& a : h.plotAreas) n += a.kind == kind ? 1 : 0;
    return n;
}

const PlotArea* area(const House& h, const std::string& kind) {
    for (const PlotArea& a : h.plotAreas)
        if (a.kind == kind) return &a;
    return nullptr;
}

bool overlap(const Rect& a, const Rect& b) { return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y; }

} // namespace

TEST(HouseKit, TypeNames) {
    Type t = Type::Villa;
    EXPECT_TRUE(typeFromName("row", &t));
    EXPECT_EQ(t, Type::Row);
    EXPECT_TRUE(typeFromName("twee-onder-een-kap", &t));
    EXPECT_EQ(t, Type::Semi);
    EXPECT_TRUE(typeFromName("villa", &t));
    EXPECT_EQ(t, Type::Villa);
    EXPECT_FALSE(typeFromName("castle", &t));
    EXPECT_STREQ(typeName(Type::Semi), "semi");
}

// The livable rule, every type over many seeds.
TEST(HouseKit, EveryRoomReachedFromTheStreet) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa })
        for (uint32_t seed = 1; seed <= 24; ++seed) {
            const House h = make(type, seed);
            EXPECT_TRUE(h.report.ok()) << why(h);
            EXPECT_GT(h.report.targets, 20);
            if (seed == 1) pictures(h, typeName(type));
        }
}

TEST(HouseKit, RowOfThreeHasDutchProportions) {
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        const House h = make(Type::Row, seed);
        ASSERT_EQ(h.unitRects.size(), 3u);
        EXPECT_GE(h.width, 5.1f);
        EXPECT_LE(h.width, 5.7f);
        EXPECT_GE(h.depth, 8.5f);
        EXPECT_LE(h.depth, 10.0f);
        EXPECT_EQ(h.storeys, 2);
        const float clear = h.params.storeyHeight - h.params.floorThick;
        EXPECT_GE(clear, 2.6f);
        EXPECT_LE(clear, 2.7f);
        EXPECT_NEAR(h.footprint.size().x, 3.0f * h.width, 1e-3f);
        EXPECT_EQ(count(h, "front_garden"), 3);
        EXPECT_EQ(count(h, "garden"), 3);
        EXPECT_EQ(count(h, "shed"), 3);
        const PlotArea* g = area(h, "garden");
        ASSERT_NE(g, nullptr);
        EXPECT_GE(g->rect.size().y, 8.0f);
        EXPECT_LE(g->rect.size().y, 12.0f);
        const PlotArea* b = area(h, "brandgang");
        ASSERT_NE(b, nullptr);
        EXPECT_GE(b->rect.size().y, 1.0f);
        EXPECT_LE(b->rect.size().y, 1.2f + 1e-3f);
        EXPECT_NEAR(b->rect.min.y, g->rect.max.y, 1e-3f); // right behind the gardens
        // Rooms with sensible sizes: living room 20 m^2 or more, three bedrooms of which one at least 10.
        for (int u = 0; u < 3; ++u) {
            const std::string t = "u" + std::to_string(u + 1);
            const Room* living = h.room(t + ".0.living");
            ASSERT_NE(living, nullptr);
            EXPECT_GE(living->area(), 20.0f);
            ASSERT_NE(h.room(t + ".1.bedroom1"), nullptr);
            EXPECT_GE(h.room(t + ".1.bedroom1")->area(), 10.0f);
            ASSERT_NE(h.room(t + ".1.bedroom2"), nullptr);
            ASSERT_NE(h.room(t + ".1.bedroom3"), nullptr);
            EXPECT_GE(h.room(t + ".1.bedroom3")->area(), 5.5f);
            ASSERT_NE(h.room(t + ".0.wc"), nullptr);
            ASSERT_NE(h.room(t + ".1.bath"), nullptr);
        }
    }
}

TEST(HouseKit, TweeOnderEenKapHasDrivesShedsAndGardens) {
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        const House h = make(Type::Semi, seed);
        ASSERT_EQ(h.unitRects.size(), 2u);
        EXPECT_GE(h.width, 7.0f);
        EXPECT_LE(h.width, 8.0f);
        EXPECT_GE(h.depth, 9.0f);
        EXPECT_LE(h.depth, 11.0f);
        EXPECT_EQ(count(h, "shed"), 2);
        EXPECT_EQ(count(h, "drive"), 2);
        EXPECT_EQ(count(h, "garden"), 2);
        // Mirrored about the party wall at x = 0.
        EXPECT_NEAR(h.unitRects[0].max.x, 0.0f, 1e-4f);
        EXPECT_NEAR(h.unitRects[1].min.x, 0.0f, 1e-4f);
        int party = 0;
        for (const Wall& w : h.walls) party += w.kind == Wall::Kind::Party ? 1 : 0;
        EXPECT_GE(party, 2); // a party wall on each storey
        for (int u = 0; u < 2; ++u) EXPECT_NE(h.room("u" + std::to_string(u + 1) + ".0.utility"), nullptr);
        // Bigger than a row home.
        EXPECT_GT(h.room("u1.0.living")->area(), make(Type::Row, seed).room("u1.0.living")->area());
    }
}

TEST(HouseKit, VillaHasABigGardenAndAPool) {
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        const House h = make(Type::Villa, seed);
        ASSERT_EQ(h.unitRects.size(), 1u);
        EXPECT_GE(h.width, 12.0f);
        EXPECT_LE(h.width, 15.0f);
        EXPECT_GE(h.depth, 9.6f);
        EXPECT_LE(h.depth, 14.0f);
        const PlotArea* pool = area(h, "pool");
        ASSERT_NE(pool, nullptr);
        EXPECT_NEAR(pool->rect.size().x, 8.0f, 1e-3f);
        EXPECT_NEAR(pool->rect.size().y, 4.0f, 1e-3f);
        const PlotArea* g = area(h, "garden");
        ASSERT_NE(g, nullptr);
        EXPECT_GE(g->rect.size().x, 29.0f); // about 30 x 40 m with the house and front garden
        EXPECT_GE(g->rect.size().y, 18.0f);
        int bedrooms = 0;
        for (const Room& r : h.rooms) bedrooms += r.kind == "bedroom" ? 1 : 0;
        EXPECT_EQ(bedrooms, 4);
        EXPECT_NE(h.room("u1.1.ensuite"), nullptr);
        EXPECT_EQ(count(h, "shed"), 1); // the pool house
        EXPECT_EQ(count(h, "terrace"), 1);
    }
}

// Doors stay clear: nothing stands within a walker's width in front of a doorway, on either side.
TEST(HouseKit, DoorsStayClear) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa })
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            const House h = make(type, seed);
            for (const Wall& w : h.walls)
                for (const Opening& o : w.openings) {
                    if (o.kind == Opening::Kind::Window) continue;
                    const glm::vec2 d = glm::normalize(w.b - w.a), n(-d.y, d.x);
                    const glm::vec2 c = w.a + d * o.at;
                    const glm::vec2 p0 = c - d * (0.5f * o.width) - n * 0.7f, p1 = c + d * (0.5f * o.width) + n * 0.7f;
                    const Rect swing{ glm::min(p0, p1), glm::max(p0, p1) };
                    for (const Fixture& f : h.fixtures) {
                        if (f.storey != w.storey && w.kind != Wall::Kind::Fence && w.kind != Wall::Kind::Shed) continue;
                        if (w.kind == Wall::Kind::Fence || w.kind == Wall::Kind::Shed) continue; // no furniture outside
                        EXPECT_FALSE(overlap(f.box, swing)) << typeName(type) << " seed " << seed << ": " << f.id << " in front of a door in " << w.id;
                    }
                }
        }
}

// Every opening sits inside its wall; doors 0.7 m wide or more; windows clear of the floor and the ceiling.
TEST(HouseKit, OpeningsFitTheirWalls) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const House h = make(type, 5);
        int doors = 0, windows = 0, outerDoors = 0;
        for (const Wall& w : h.walls)
            for (const Opening& o : w.openings) {
                EXPECT_GE(o.at - 0.5f * o.width, 0.0f) << w.id;
                EXPECT_LE(o.at + 0.5f * o.width, w.length() + 1e-3f) << w.id;
                if (o.kind == Opening::Kind::Window) {
                    ++windows;
                    EXPECT_GT(o.sill, 0.3f);
                    EXPECT_LT(o.top, w.height);
                } else {
                    EXPECT_GE(o.width, 0.7f) << w.id;
                    doors += o.kind == Opening::Kind::Door ? 1 : 0;
                    outerDoors += o.kind == Opening::Kind::OuterDoor ? 1 : 0;
                }
            }
        EXPECT_GT(windows, 4) << typeName(type);
        EXPECT_GT(doors, 4) << typeName(type);
        EXPECT_GE(outerDoors, static_cast<int>(h.unitRects.size()) * 2) << typeName(type); // front and back door per home
        EXPECT_EQ(h.frontDoors.size(), h.unitRects.size()) << typeName(type);
    }
}

// Layers and joints (G326): walls cut into their build-up, every material has a density, and every pair of materials in the
// house has a joint (or the "*" fallback).
TEST(HouseKit, LayersJointsAndMass) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const House h = make(type, 3);
        ASSERT_FALSE(h.pieces.empty());
        std::set<std::string> mats, roles;
        for (const Piece& p : h.pieces) {
            mats.insert(p.material);
            roles.insert(p.role);
            EXPECT_GT(p.size.x * p.size.y * p.size.z, 0.0f) << p.id;
            EXPECT_TRUE(std::isfinite(p.pos.x + p.pos.y + p.pos.z)) << p.id;
        }
        for (const std::string& m : mats) EXPECT_TRUE(h.materials.count(m)) << m;
        for (const char* r : { "wall", "inner", "floor", "roof", "gable", "lintel", "frame", "pane", "door", "stair" }) EXPECT_TRUE(roles.count(r)) << typeName(type) << " " << r;
        for (const char* m : { "brick", "insulation", "calcium_silicate", "plaster", "concrete", "screed", "timber", "roof_tile", "glass" }) EXPECT_TRUE(mats.count(m)) << m;
        EXPECT_TRUE(h.joints.count("brick|calcium_silicate"));
        EXPECT_EQ(h.joints.at("brick|calcium_silicate").front(), "bracket"); // cavity ties
        EXPECT_EQ(h.joints.at("brick|brick").front(), "mortar");
        EXPECT_EQ(h.joints.at("roof_tile|timber").front(), "nail");
        EXPECT_TRUE(h.joints.count("*"));
        // An outer wall: brick outside, plaster inside.
        EXPECT_EQ(h.layers.at("outer").front().first, "brick");
        EXPECT_EQ(h.layers.at("outer").back().first, "plaster");
        // Mass per home within a sane range (KD brief: row about 30 t, semi 45 t, villa 90 t; real houses weigh more,
        // these are the ranges a game can start from).
        const float perHome = h.mass / static_cast<float>(h.unitRects.size()) / 1000.0f;
        if (type == Type::Row) {
            EXPECT_GT(perHome, 40.0f);
            EXPECT_LT(perHome, 200.0f);
        } else if (type == Type::Semi) {
            EXPECT_GT(perHome, 60.0f);
            EXPECT_LT(perHome, 280.0f);
        } else {
            EXPECT_GT(perHome, 120.0f);
            EXPECT_LT(perHome, 600.0f);
        }
        float sum = 0.0f;
        const std::vector<Piece> again = buildPieces(h, &sum);
        EXPECT_EQ(again.size(), h.pieces.size());
        EXPECT_NEAR(sum, h.mass, h.mass * 1e-4f);
    }
}

TEST(HouseKit, SameParamsSameHouse) {
    const House a = make(Type::Row, 11), b = make(Type::Row, 11), c = make(Type::Row, 12);
    ASSERT_EQ(a.pieces.size(), b.pieces.size());
    for (size_t i = 0; i < a.pieces.size(); ++i) EXPECT_EQ(a.pieces[i].pos, b.pieces[i].pos);
    EXPECT_TRUE(a.width != c.width || a.depth != c.depth || a.pieces.size() != c.pieces.size());
}

TEST(HouseKit, RowLengthAndSizesFromParams) {
    Params p;
    p.type = Type::Row;
    p.units = 5;
    p.width = 5.4f;
    p.depth = 9.0f;
    p.brandgang = 0.0f;
    const House h = generate(p);
    EXPECT_EQ(h.unitRects.size(), 5u);
    EXPECT_FLOAT_EQ(h.width, 5.4f);
    EXPECT_FLOAT_EQ(h.depth, 9.0f);
    EXPECT_EQ(count(h, "brandgang"), 0);
    EXPECT_TRUE(h.report.ok()) << why(h);
}

// The sizes a type is built at (sizeRange) are the sizes generate builds: a width under the least is raised to it and over
// the most lowered, and the panel's fields use the same range (PC n125: a row's field said 4.00, the house was 4.80 wide).
TEST(HouseKit, SizeRangeIsWhatGenerateBuilds) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const SizeRange r = sizeRange(type);
        EXPECT_LT(r.widthLo, r.widthHi) << typeName(type);
        EXPECT_LT(r.depthLo, r.depthHi) << typeName(type);
        Params p;
        p.type = type;
        p.width = r.widthLo - 0.8f;
        p.depth = r.depthHi + 2.0f;
        const House small = generate(p);
        EXPECT_FLOAT_EQ(small.width, r.widthLo) << typeName(type);
        EXPECT_FLOAT_EQ(small.depth, r.depthHi) << typeName(type);
        EXPECT_FLOAT_EQ(small.params.width, r.widthLo) << typeName(type);
        p.width = r.widthHi + 3.0f;
        p.depth = r.depthLo - 1.0f;
        const House big = generate(p);
        EXPECT_FLOAT_EQ(big.width, r.widthHi) << typeName(type);
        EXPECT_FLOAT_EQ(big.depth, r.depthLo) << typeName(type);
        // Every size the range allows is livable: its corners and middle, two seeds each (n128: a row 7 m wide and 8 m
        // deep and every villa under 10 m deep left bedrooms upstairs unreached).
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                for (uint32_t seed = 1; seed <= 2; ++seed) {
                    Params q;
                    q.type = type;
                    q.seed = seed;
                    q.width = r.widthLo + (r.widthHi - r.widthLo) * 0.5f * float(i);
                    q.depth = r.depthLo + (r.depthHi - r.depthLo) * 0.5f * float(j);
                    const House h = generate(q);
                    EXPECT_TRUE(h.report.ok()) << q.width << " x " << q.depth << "\n" << why(h);
                }
    }
    EXPECT_FLOAT_EQ(sizeRange(Type::Row).widthLo, 4.8f);
    // The panel's field: auto stays auto, a slip under half the least goes back to auto, the rest is held to the range.
    EXPECT_FLOAT_EQ(sizeField(0.0f, 4.8f, 7.0f), 0.0f);
    EXPECT_FLOAT_EQ(sizeField(-1.0f, 4.8f, 7.0f), 0.0f);
    EXPECT_FLOAT_EQ(sizeField(2.0f, 4.8f, 7.0f), 0.0f);
    EXPECT_FLOAT_EQ(sizeField(4.0f, 4.8f, 7.0f), 4.8f);
    EXPECT_FLOAT_EQ(sizeField(5.5f, 4.8f, 7.0f), 5.5f);
    EXPECT_FLOAT_EQ(sizeField(9.0f, 4.8f, 7.0f), 7.0f);
}

// A wall in the way is found: block the hall of the first home and the check names it.
TEST(HouseKit, CheckFindsABlockedRoom) {
    House h = make(Type::Row, 2);
    ASSERT_TRUE(h.report.ok());
    const Room* hall = h.room("u1.0.hall");
    ASSERT_NE(hall, nullptr);
    Fixture block;
    block.id = "crate";
    block.kind = "crate";
    block.unit = 0;
    block.storey = 0;
    block.room = hall->id;
    block.box = hall->rects[0];
    block.box.min -= glm::vec2(0.2f);
    block.box.max += glm::vec2(0.2f);
    h.fixtures.push_back(block);
    const Report r = check(h);
    EXPECT_FALSE(r.ok());
    EXPECT_GT(r.unreached, 0);
}

TEST(HouseKit, RoutesWalkEveryRoom) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const House h = make(type, 1);
        const std::vector<Route> rs = routes(h);
        ASSERT_EQ(rs.size(), h.checks.size() - 1 + h.unitRects.size()); // the plot walked once per home
        std::set<std::string> rooms;
        for (const Route& r : rs) {
            EXPECT_GE(r.path.size(), 2u) << r.name;
            for (const std::string& s : r.stops) rooms.insert(s);
        }
        for (const Room& room : h.rooms) {
            if (room.kind != "stair") {
                EXPECT_TRUE(rooms.count(room.id)) << typeName(type) << " " << room.id;
            }
        }
    }
}

TEST(HouseKit, SimplifyKeepsCorners) {
    const std::vector<glm::vec2> p{ { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, 2 } };
    const std::vector<glm::vec2> s = simplifyPath(p);
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[1], glm::vec2(2, 0));
}

// The livable check's report for each type (seed 1), printed: the proof sheet quotes it.
TEST(HouseKit, PrintsTheReport) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const House h = make(type, 1);
        std::printf("house kit: %s seed 1: %.2f x %.2f m a home, %zu home(s), %d storeys, %zu rooms, %zu walls, %zu pieces, %.1f t, livable %s (%d of %d reached)\n",
                    typeName(type), h.width, h.depth, h.unitRects.size(), h.storeys, h.rooms.size(), h.walls.size(), h.pieces.size(), h.mass / 1000.0f,
                    h.report.ok() ? "yes" : "NO", h.report.targets - h.report.unreached, h.report.targets);
        for (const std::string& l : h.report.lines) std::printf("house kit:   %s\n", l.c_str());
        if (std::getenv("KHY_HOUSE_DUMP")) {
            for (const Room& r : h.rooms) std::printf("house kit:   room %s %.1f m2\n", r.id.c_str(), r.area());
            for (const Check& c : h.checks)
                for (const khy::walkreach::Target& t : c.targets)
                    std::printf("house kit:   target %s %s %s %.2f,%.2f..%.2f,%.2f\n", c.name.c_str(), t.id.c_str(), t.kind.c_str(), t.area.min.x, t.area.min.y, t.area.max.x, t.area.max.y);
        }
        EXPECT_TRUE(h.report.ok());
    }
}

// The editor's saved parameters: written, read back the same; a bad file is refused with a reason.
TEST(HouseKit, ParamsFileRoundTrip) {
    Params p;
    p.type = Type::Semi;
    p.seed = 42;
    p.width = 7.6f;
    p.backGarden = 14.0f;
    Params q;
    ASSERT_TRUE(paramsFromJson(paramsToJson(p), &q));
    EXPECT_EQ(q.type, Type::Semi);
    EXPECT_EQ(q.seed, 42u);
    EXPECT_FLOAT_EQ(q.width, 7.6f);
    EXPECT_FLOAT_EQ(q.backGarden, 14.0f);
    std::string why;
    EXPECT_FALSE(paramsFromJson("{}", &q, &why));
    EXPECT_NE(why.find("khymera.house"), std::string::npos);
    EXPECT_FALSE(paramsFromJson("not json", &q, &why));
    EXPECT_FALSE(paramsFromJson(R"({"format":"khymera.house","type":"castle"})", &q, &why));
    EXPECT_FALSE(paramsFromJson(R"({"format":"khymera.house","width":-3})", &q, &why));
    EXPECT_EQ(paramsPath("/g", "town1_row"), "/g/houses/town1_row.house.json");
    EXPECT_EQ(paramsPath("/g", "x/y.json"), "/g/x/y.json");
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "khy_house_kit_test";
    std::filesystem::create_directories(dir);
    const std::string path = (dir / "a.house.json").string();
    ASSERT_TRUE(saveParams(p, path, &why)) << why;
    ASSERT_TRUE(loadParams(path, &q, &why)) << why;
    EXPECT_EQ(q.seed, 42u);
    EXPECT_FALSE(loadParams((dir / "missing.house.json").string(), &q, &why));
}

// house.plan from Lua: the same house as C++, its pieces with quats, the report, routes; a file's params; bad input refused.
TEST(HouseKit, LuaPlan) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "khy_house_kit_lua";
    std::filesystem::create_directories(dir / "houses");
    Params saved;
    saved.type = Type::Villa;
    saved.seed = 9;
    ASSERT_TRUE(saveParams(saved, (dir / "houses" / "big.house.json").string()));
    khy::ScriptVM vm;
    const std::string folder = dir.string();
    bindLua(vm, [folder] { return folder; }, {});
    ASSERT_TRUE(vm.runString(R"(
      local h = house.plan { type = "row", units = 3, seed = 4 }
      rowOk = tostring(h.report.ok)
      rowPieces = #h.pieces
      rowRooms = #h.rooms
      local p = h.pieces[1]
      quatOk = tostring(p.quat.w ~= nil and p.size.x > 0)
      routes = #h.routes
      local walked = 0
      for _, r in ipairs(h.routes) do walked = walked + #r.path end
      routePoints = walked
      jointNail = h.joints["roof_tile|timber"][1]
      brick = h.materials.brick.density
      local v = house.plan { file = "big" }
      fileType = v.type
      local w = house.plan { file = "big", seed = 10 }
      overrideOk = tostring(w.type == "villa" and (w.width ~= v.width or w.depth ~= v.depth or #w.pieces ~= #v.pieces))
      badType = tostring(pcall(house.plan, { type = "castle" }))
      badUnits = tostring(pcall(house.plan, { type = "row", units = 40 }))
      badFile = tostring(pcall(house.plan, { file = "nothing" }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    const House c = make(Type::Row, 4);
    EXPECT_EQ(str("rowOk"), "true");
    EXPECT_EQ(str("rowPieces"), std::to_string(c.pieces.size()));
    EXPECT_EQ(str("rowRooms"), std::to_string(c.rooms.size()));
    EXPECT_EQ(str("quatOk"), "true");
    EXPECT_EQ(str("routes"), "6"); // the ground once per home (3) and each home's upstairs (3)
    EXPECT_GT(std::stoi(str("routePoints")), 20);
    EXPECT_EQ(str("jointNail"), "nail");
    EXPECT_EQ(std::stof(str("brick")), 1900.0f);
    EXPECT_EQ(str("fileType"), "villa");
    EXPECT_EQ(str("overrideOk"), "true");
    EXPECT_EQ(str("badType"), "false");
    EXPECT_EQ(str("badUnits"), "false");
    EXPECT_EQ(str("badFile"), "false");
}
