// khy/HouseKit.h (G433): a row of rijtjeshuizen, a twee-onder-een-kap and a villa with real proportions, livable: from the
// street a person walks to every room, stair, fixture, the garden, the shed and the brandgang (Kees 2026-12-08).
#include "TestEnv.h"
#include "khy/HouseKit.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace khy::housekit;

namespace {

House make(Type type, uint32_t seed, int units = 3, Roof roof = Roof::Loft) {
    Params p;
    p.type = type;
    p.seed = seed;
    p.units = units;
    p.roof = roof;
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
        EXPECT_NEAR(b->rect.size().y, 2.4f, 1e-3f); // 2-3 people side by side (Kees 2026-12-08: "double as wide at least")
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
    for (const auto& [type, roof] : { std::pair{ Type::Row, Roof::Loft }, std::pair{ Type::Semi, Roof::Loft }, std::pair{ Type::Villa, Roof::Loft },
                                      std::pair{ Type::Row, Roof::Attic }, std::pair{ Type::Semi, Roof::Attic } }) {
        const House h = make(type, 1, 3, roof);
        const std::vector<Route> rs = routes(h);
        // The plot walked once per home; with an attic each home also walks from its landing to the attic stair's foot.
        ASSERT_EQ(rs.size(), h.checks.size() - 1 + h.unitRects.size() * (h.attic ? 2 : 1));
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

// The livable check's report for each type and roof (seed 1), printed: the proof sheet quotes it.
TEST(HouseKit, PrintsTheReport) {
    for (const auto& [type, roof] : { std::pair{ Type::Row, Roof::Loft }, std::pair{ Type::Semi, Roof::Loft }, std::pair{ Type::Villa, Roof::Loft },
                                      std::pair{ Type::Row, Roof::Attic }, std::pair{ Type::Semi, Roof::Attic }, std::pair{ Type::Row, Roof::Flat } }) {
        const House h = make(type, 1, 3, roof);
        std::printf("house kit: %s %s roof seed 1: %.2f x %.2f m a home, %zu home(s), %d storeys, %zu rooms, %zu walls, %zu pieces, %.1f t, livable %s (%d of %d reached)\n",
                    typeName(type), roofName(roof), double(h.width), double(h.depth), h.unitRects.size(), h.storeys, h.rooms.size(), h.walls.size(), h.pieces.size(), double(h.mass / 1000.0f),
                    h.report.ok() ? "yes" : "NO", h.report.targets - h.report.unreached, h.report.targets);
        for (const std::string& l : h.report.lines) std::printf("house kit:   %s\n", l.c_str());
        if (std::getenv("KHY_HOUSE_DUMP")) {
            for (const Room& r : h.rooms) std::printf("house kit:   room %s %.1f m2\n", r.id.c_str(), double(r.area()));
            for (const Check& c : h.checks)
                for (const khy::walkreach::Target& t : c.targets)
                    std::printf("house kit:   target %s %s %s %.2f,%.2f..%.2f,%.2f\n", c.name.c_str(), t.id.c_str(), t.kind.c_str(), double(t.area.min.x), double(t.area.min.y), double(t.area.max.x), double(t.area.max.y));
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
    EXPECT_FALSE(paramsFromJson(R"({"format":"khymera.house","roof":"dome"})", &q, &why));
    EXPECT_NE(why.find("loft, attic or flat"), std::string::npos);
    p.roof = Roof::Attic;
    p.headroom = 2.05f;
    ASSERT_TRUE(paramsFromJson(paramsToJson(p), &q));
    EXPECT_EQ(q.roof, Roof::Attic);
    EXPECT_FLOAT_EQ(q.headroom, 2.05f);
    p.roof = Roof::Loft;
    p.headroom = 1.9f;
    EXPECT_EQ(paramsPath("/g", "town1_row"), "/g/houses/town1_row.house.json");
    EXPECT_EQ(paramsPath("/g", "x/y.json"), "/g/x/y.json");
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_house_kit_test";
    std::filesystem::create_directories(dir);
    const std::string path = (dir / "a.house.json").string();
    ASSERT_TRUE(saveParams(p, path, &why)) << why;
    ASSERT_TRUE(loadParams(path, &q, &why)) << why;
    EXPECT_EQ(q.seed, 42u);
    EXPECT_FALSE(loadParams((dir / "missing.house.json").string(), &q, &why));
}

// house.plan from Lua: the same house as C++, its pieces with quats, the report, routes; a file's params; bad input refused.
TEST(HouseKit, LuaPlan) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_house_kit_lua";
    std::filesystem::create_directories(dir / "houses");
    Params saved;
    saved.type = Type::Villa;
    saved.seed = 9;
    ASSERT_TRUE(saveParams(saved, (dir / "houses" / "big.house.json").string()));
    khy::ScriptVM vm;
    const std::string folder = dir.string();
    bindLua(vm, [folder] { return std::string(folder); }, {});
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
      local a = house.plan { type = "row", units = 2, seed = 4, roof = "attic", headroom = 2.0 }
      local toStairs, atticRoutes = 0, 0
      for _, r in ipairs(a.routes) do
        if r.toStairs then toStairs = toStairs + 1 end
        if r.storey == a.storeys then atticRoutes = atticRoutes + 1 end
      end
      attic = string.format("%s %s %s %d %d", a.roof, tostring(a.attic), tostring(a.report.ok), toStairs, atticRoutes)
      flat = house.plan { type = "row", units = 2, roof = "flat" }.roof .. " " .. tostring(house.plan { type = "villa", roof = "attic" }.attic)
      badRoof = tostring(pcall(house.plan, { type = "row", roof = "dome" }))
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
    EXPECT_EQ(str("attic"), "attic true true 2 2");
    EXPECT_EQ(str("flat"), "flat false");
    EXPECT_EQ(str("badRoof"), "false");
}

// G482 (Kees 2026-12-08: a row "with and without an attic, and a slanted roof that gives a room a sloped ceiling"): an attic
// row and semi go up a second stair over the main one to a room under the slopes, livable over the whole size range and
// many seeds; the attic has no walls of its own outside (the roof and the gables are them), its balustrade stays under
// the roof, and its floor has the stairwell cut out.
TEST(HouseKit, AtticRowAndSemiAreLivableUpToTheirAttic) {
    for (Type type : { Type::Row, Type::Semi }) {
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            const House h = make(type, seed, 3, Roof::Attic);
            ASSERT_TRUE(h.attic);
            EXPECT_EQ(h.storeys, 2);
            EXPECT_EQ(h.levels(), 3);
            EXPECT_TRUE(h.report.ok()) << why(h);
            const float H = h.params.storeyHeight;
            for (size_t u = 0; u < h.unitRects.size(); ++u) {
                const std::string tag = "u" + std::to_string(u + 1);
                const Room* attic = h.room(tag + ".2.attic");
                ASSERT_NE(attic, nullptr) << tag;
                EXPECT_GT(attic->area(), 0.8f * h.width * h.depth);
                int flights = 0;
                for (const Stair& st : h.stairs)
                    if (st.unit == static_cast<int>(u)) {
                        ++flights;
                        if (st.fromStorey == 1) {
                            // Stacked over the main flight, the same way up: its top lands where a person stands upright.
                            EXPECT_GE(roofClearance(h, st.top.y + 0.45f * (st.top.y > st.bottom.y ? 1.0f : -1.0f)), h.params.headroom) << tag;
                        }
                    }
                EXPECT_EQ(flights, 2) << tag;
                bool checked = false;
                for (const Check& c : h.checks)
                    if (c.unit == static_cast<int>(u) && c.storey == 2) {
                        checked = true;
                        EXPECT_EQ(c.name, tag + " attic");
                        int beds = 0;
                        for (size_t i = 0; i < c.targets.size(); ++i) {
                            // Every place walked to is under the high part of the slopes.
                            EXPECT_GE(roofClearance(h, c.targets[i].area.min.y), h.params.headroom - 0.31f) << c.targets[i].id;
                            EXPECT_GE(roofClearance(h, c.targets[i].area.max.y), h.params.headroom - 0.31f) << c.targets[i].id;
                            beds += c.targets[i].kind == "bed" && c.result.targets[i].reached ? 1 : 0;
                        }
                        EXPECT_EQ(beds, 1) << tag;
                    }
                EXPECT_TRUE(checked) << tag;
            }
            for (const Wall& w : h.walls) {
                if (w.storey != 2 || w.kind == Wall::Kind::Fence || w.kind == Wall::Kind::Shed) continue;
                EXPECT_EQ(w.kind, Wall::Kind::Rail) << w.id;
                EXPECT_LE(w.height, std::min(roofClearance(h, w.a.y), roofClearance(h, w.b.y)) - 0.049f) << w.id;
            }
            // The attic floor (storey 2) is cut round the stairs up to it; the stairs' top step is one riser under it.
            float topStep = 0.0f;
            for (const Piece& p : h.pieces) {
                if (p.role == "stair") topStep = std::max(topStep, p.pos.y + 0.5f * p.size.y);
                if (p.role != "floor" || p.storey != 2) continue;
                for (const Stair& st : h.stairs)
                    if (st.fromStorey == 1) {
                        const Rect box{ { p.pos.x - 0.5f * p.size.x + 0.01f, p.pos.z - 0.5f * p.size.z + 0.01f }, { p.pos.x + 0.5f * p.size.x - 0.01f, p.pos.z + 0.5f * p.size.z - 0.01f } };
                        EXPECT_FALSE(overlap(box, st.rect)) << p.id;
                    }
            }
            EXPECT_NEAR(topStep, 2.0f * H - H / static_cast<float>(h.stairs.back().risers), 1e-3f) << why(h);
        }
        // The whole size range: its corners and middle, two seeds each.
        const SizeRange r = sizeRange(type);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                for (uint32_t seed = 1; seed <= 2; ++seed) {
                    Params q;
                    q.type = type;
                    q.seed = seed;
                    q.roof = Roof::Attic;
                    q.width = r.widthLo + (r.widthHi - r.widthLo) * 0.5f * float(i);
                    q.depth = r.depthLo + (r.depthHi - r.depthLo) * 0.5f * float(j);
                    const House h = generate(q);
                    EXPECT_TRUE(h.report.ok()) << q.width << " x " << q.depth << "\n" << why(h);
                }
    }
    pictures(make(Type::Row, 1, 3, Roof::Attic), "row-attic");
}

// The sloped ceiling: 0 over the eaves' wall line, rising at the pitch to the ridge; the attic is walked only where it is
// at least the headroom high, so a headroom the roof never gives leaves the attic unreached (and the house not livable).
TEST(HouseKit, AtticCeilingSlopesAndTheHeadroomRuleBites) {
    House h = make(Type::Row, 1, 3, Roof::Attic);
    const float d = h.depth;
    EXPECT_NEAR(roofClearance(h, 0.0f), 0.0f, 1e-5f);
    EXPECT_NEAR(roofClearance(h, 1.0f), 1.0f, 1e-4f); // 45 degrees
    EXPECT_NEAR(roofClearance(h, 0.5f * d), 0.5f * d, 1e-4f);
    EXPECT_NEAR(roofClearance(h, d - 1.0f), 1.0f, 1e-4f);
    EXPECT_NEAR(roofClearance(h, -2.0f), 0.0f, 1e-5f);
    // Every walk in the attic keeps its walker's middle where it stands upright.
    for (const Route& r : routes(h))
        if (r.storey == 2) {
            for (const glm::vec2& p : r.path) EXPECT_GE(roofClearance(h, p.y), h.params.headroom - 0.05f) << r.name << " " << p.y;
            // It crosses the room to its middle and its bed (not just a step off the stairs) and comes back.
            float length = 0.0f;
            for (size_t i = 1; i < r.path.size(); ++i) length += glm::length(r.path[i] - r.path[i - 1]);
            EXPECT_GT(length, 4.0f) << r.name;
            bool bed = false;
            for (const std::string& stop : r.stops) bed |= stop.find(".bed-") != std::string::npos;
            EXPECT_TRUE(bed) << r.name;
            EXPECT_LT(glm::length(r.path.back() - r.path.front()), 0.3f) << r.name;
        }
    Params p = h.params;
    p.roofPitch = 30.0f;
    p.headroom = 2.6f;
    const House low = generate(p);
    EXPECT_FALSE(low.report.ok());
    bool atticLine = false;
    for (const std::string& l : low.report.lines) atticLine |= l.find("attic") != std::string::npos && l.find("not reached") != std::string::npos;
    EXPECT_TRUE(atticLine) << why(low);
    // The plan with a lower roof's balustrade: it stops under the roof.
    p.roofPitch = 25.0f;
    p.headroom = 1.6f;
    const House lowRail = generate(p);
    for (const Wall& w : lowRail.walls)
        if (w.storey == 2) {
            EXPECT_LT(w.height, 1.0f) << w.id;
        }
    // A flat roof has no space under it.
    EXPECT_EQ(roofClearance(make(Type::Row, 1, 3, Roof::Flat), 0.5f * d), 0.0f);
}

// Without an attic: Loft is the house as it always was; Flat has no gables or tiles, a bitumen roof on its deck and a
// parapet round it; a villa asked for an attic builds a loft (its plan has no stair up), and can be flat too.
TEST(HouseKit, LoftAndFlatRoofsHaveNoAttic) {
    for (Type type : { Type::Row, Type::Semi, Type::Villa }) {
        const House loft = make(type, 2, 3, Roof::Loft);
        EXPECT_FALSE(loft.attic);
        EXPECT_EQ(loft.levels(), 2);
        const House flat = make(type, 2, 3, Roof::Flat);
        EXPECT_FALSE(flat.attic);
        EXPECT_TRUE(flat.report.ok()) << why(flat);
        EXPECT_EQ(flat.rooms.size(), loft.rooms.size());
        std::set<std::string> roles, mats;
        float top = 0.0f;
        int parapets = 0;
        for (const Piece& p : flat.pieces) {
            roles.insert(p.role);
            mats.insert(p.material);
            if (p.role == "roof" || p.role == "parapet") top = std::max(top, p.pos.y + 0.5f * p.size.y);
            parapets += p.role == "parapet" ? 1 : 0;
        }
        EXPECT_FALSE(roles.count("gable")) << typeName(type);
        EXPECT_FALSE(mats.count("roof_tile")) << typeName(type);
        EXPECT_TRUE(mats.count("bitumen")) << typeName(type);
        EXPECT_EQ(parapets, 4) << typeName(type);
        const float deck = static_cast<float>(flat.storeys) * flat.params.storeyHeight + 0.13f;
        EXPECT_NEAR(top, deck + 0.5f, 1e-3f) << typeName(type);
        EXPECT_EQ(flat.layers.at("roof").front().first, "bitumen");
        EXPECT_EQ(flat.joints.at("bitumen|insulation").front(), "glue");
        // The deck sits on the walls: its underside at the top floor's height less a floor's build-up.
        for (const Piece& p : flat.pieces)
            if (p.role == "roof" && p.material == "concrete") {
                EXPECT_NEAR(p.pos.y - 0.5f * p.size.y, deck - 0.38f, 1e-3f);
            }
        // Parapets do not overlap each other at the corners.
        std::vector<Rect> ps;
        for (const Piece& p : flat.pieces)
            if (p.role == "parapet") // 1 mm in: boxes that only touch
                ps.push_back(Rect{ { p.pos.x - 0.5f * p.size.x + 1e-3f, p.pos.z - 0.5f * p.size.z + 1e-3f }, { p.pos.x + 0.5f * p.size.x - 1e-3f, p.pos.z + 0.5f * p.size.z - 1e-3f } });
        for (size_t i = 0; i < ps.size(); ++i)
            for (size_t j = i + 1; j < ps.size(); ++j) EXPECT_FALSE(overlap(ps[i], ps[j])) << i << " " << j;
    }
    // Loft is the default: the same house as the params' default.
    const House a = make(Type::Row, 3), b = make(Type::Row, 3, 3, Roof::Loft);
    EXPECT_EQ(a.pieces.size(), b.pieces.size());
    const House villa = make(Type::Villa, 1, 1, Roof::Attic);
    EXPECT_FALSE(villa.attic);
    EXPECT_EQ(villa.params.roof, Roof::Loft);
    EXPECT_STREQ(roofName(Roof::Attic), "attic");
    EXPECT_STREQ(roofName(Roof::Flat), "flat");
    EXPECT_STREQ(roofName(Roof::Loft), "loft");
    Roof r = Roof::Loft;
    EXPECT_TRUE(roofFromName("zolder", &r));
    EXPECT_EQ(r, Roof::Attic);
    EXPECT_TRUE(roofFromName("flat", &r));
    EXPECT_TRUE(roofFromName("loft", &r));
    EXPECT_FALSE(roofFromName("dome", &r));
}

// G483 (Kees 2026-12-08: "a villa with a driveway, a parking spot or a small garage; garages on the end houses of a
// row"): the car fits (its doors' room, the garage door, the walk past it), the walker reaches its side, and every room
// and garden is still reached, over many seeds and the size range.
TEST(HouseKit, GaragesAndParkingSpotsHoldTheCarAndStayLivable) {
    for (const Garage g : { Garage::Garage, Garage::Parking })
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            Params p;
            p.type = Type::Villa;
            p.seed = seed;
            p.garage = g;
            const House v = generate(p);
            ASSERT_EQ(v.bays.size(), 1u) << why(v);
            const Bay& b = v.bays[0];
            EXPECT_TRUE(b.fits) << why(v);
            EXPECT_EQ(b.covered, g == Garage::Garage);
            EXPECT_TRUE(v.report.ok()) << why(v);
            // beside the house on the drive's side, the drive running up to it from the street
            EXPECT_GT(b.rect.min.x, v.footprint.max.x);
            const PlotArea* drive = area(v, "drive");
            ASSERT_NE(drive, nullptr);
            EXPECT_NEAR(drive->rect.max.y, g == Garage::Garage ? b.rect.min.y - 0.1f : b.rect.min.y, 0.11f);
            EXPECT_GE(b.car.min.x, b.rect.min.x + 0.5f);
            EXPECT_LE(b.car.max.y, b.rect.max.y);
            for (const Fixture& f : v.fixtures) EXPECT_FALSE(f.storey == 0 && overlap(f.box, b.car)) << f.id;

            p.type = Type::Row;
            p.units = 1 + static_cast<int>(seed % 5);
            const House r = generate(p);
            ASSERT_EQ(r.bays.size(), p.units > 1 ? 2u : 1u) << why(r);
            EXPECT_TRUE(r.report.ok()) << why(r);
            for (const Bay& rb : r.bays) {
                EXPECT_TRUE(rb.fits) << why(r);
                const Rect& ur = r.unitRects[static_cast<size_t>(rb.unit)];
                // an end house's, against its side
                EXPECT_TRUE(std::abs(ur.min.x - r.footprint.min.x) < 1e-3f || std::abs(ur.max.x - r.footprint.max.x) < 1e-3f);
                EXPECT_FALSE(overlap(rb.rect, r.footprint));
                EXPECT_LT(std::min(std::abs(rb.rect.max.x - r.footprint.min.x), std::abs(rb.rect.min.x - r.footprint.max.x)), 0.6f);
            }
            // the end garden runs on behind the garage or spot; the side path moved out past it
            const PlotArea* path = nullptr;
            for (const PlotArea& a : r.plotAreas)
                if (a.id == "path-left") path = &a;
            ASSERT_NE(path, nullptr);
            EXPECT_LE(path->rect.max.x, r.bays[0].rect.min.x + 0.2f);
        }
    // the semi keeps its drive and shed: no bay
    Params s;
    s.type = Type::Semi;
    s.garage = Garage::Garage;
    EXPECT_TRUE(generate(s).bays.empty());
    // a garage's walls, door and roof are built; a spot's only paving
    Params gp;
    gp.type = Type::Villa;
    gp.garage = Garage::Garage;
    const House gv = generate(gp);
    int garageWalls = 0, roofs = 0, doors = 0;
    for (const Wall& w : gv.walls)
        if (w.kind == Wall::Kind::Garage) {
            ++garageWalls;
            for (const Opening& o : w.openings) doors += o.kind == Opening::Kind::OuterDoor ? 1 : 0;
        }
    for (const Piece& q : gv.pieces) roofs += q.role == "garage_roof" ? 1 : 0;
    EXPECT_EQ(garageWalls, 4);
    EXPECT_EQ(doors, 2); // the garage door and the one to the garden
    EXPECT_EQ(roofs, 1);
    EXPECT_GT(gv.bays[0].doorWidth, gp.carWidth + 0.4f);
    EXPECT_EQ(gv.layers.count("garage"), 1u);
    bool line = false;
    for (const std::string& l : gv.report.lines) line = line || l.find("u1.garage: car 4.6 x 1.9 m fits") == 0;
    EXPECT_TRUE(line) << why(gv);
}

TEST(HouseKit, ACarTooBigForTheGarageFailsTheCheck) {
    Params p;
    p.type = Type::Villa;
    p.garage = Garage::Garage;
    p.carWidth = 2.5f; // a van: no room for its doors, nor through the door
    const House v = generate(p);
    ASSERT_EQ(v.bays.size(), 1u);
    EXPECT_FALSE(v.bays[0].fits);
    EXPECT_FALSE(v.report.ok());
    bool line = false;
    for (const std::string& l : v.report.lines) line = line || l.find("does not fit") != std::string::npos;
    EXPECT_TRUE(line) << why(v);
    p.carWidth = 1.9f;
    p.carLength = 6.4f; // longer than the garage less the walk behind it
    EXPECT_FALSE(generate(p).bays[0].fits);
    p.garage = Garage::Parking;
    p.carLength = 5.6f;
    EXPECT_FALSE(generate(p).bays[0].fits);
}

TEST(HouseKit, GarageNamesFileAndLua) {
    Garage g = Garage::Garage;
    EXPECT_TRUE(garageFromName("parking", &g));
    EXPECT_EQ(g, Garage::Parking);
    EXPECT_TRUE(garageFromName("parkeerplaats", &g));
    EXPECT_TRUE(garageFromName("garage", &g));
    EXPECT_EQ(g, Garage::Garage);
    EXPECT_TRUE(garageFromName("none", &g));
    EXPECT_EQ(g, Garage::None);
    EXPECT_FALSE(garageFromName("carport", &g));
    EXPECT_STREQ(garageName(Garage::Parking), "parking");
    EXPECT_STREQ(garageName(Garage::Garage), "garage");
    EXPECT_STREQ(garageName(Garage::None), "none");
    Params p;
    p.garage = Garage::Garage;
    p.carLength = 4.2f;
    p.carWidth = 1.8f;
    Params back;
    ASSERT_TRUE(paramsFromJson(paramsToJson(p), &back));
    EXPECT_EQ(back.garage, Garage::Garage);
    EXPECT_FLOAT_EQ(back.carLength, 4.2f);
    EXPECT_FLOAT_EQ(back.carWidth, 1.8f);
    std::string reason;
    EXPECT_FALSE(paramsFromJson(R"({"format": "khymera.house", "garage": "carport"})", &back, &reason));
    EXPECT_NE(reason.find("garage"), std::string::npos);

    khy::ScriptVM vm;
    bindLua(vm, [] { return std::string(); }, {});
    ASSERT_TRUE(vm.runString(R"(
      local v = house.plan { type = "villa", garage = "garage" }
      local b = v.bays[1]
      bay = string.format("%s %s %d %s %s %.1f", v.garage, b.id, b.unit, tostring(b.covered), tostring(b.fits), b.car.max.z - b.car.min.z)
      local r = house.plan { type = "row", units = 3, garage = "parking", carLength = 4.2 }
      row = string.format("%d %d %d %s", #r.bays, r.bays[1].unit, r.bays[2].unit, tostring(r.report.ok))
      none = #house.plan { type = "villa" }.bays
      badGarage = tostring(pcall(house.plan, { type = "villa", garage = "carport" }))
      badCar = tostring(pcall(house.plan, { type = "villa", garage = "garage", carWidth = -1 }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("bay"), "garage u1.garage 1 true true 4.6");
    const House r = [] {
        Params q;
        q.units = 3;
        q.garage = Garage::Parking;
        q.carLength = 4.2f;
        return generate(q);
    }();
    EXPECT_EQ(str("row"), "2 " + std::to_string(r.bays[0].unit + 1) + " " + std::to_string(r.bays[1].unit + 1) + " true");
    EXPECT_EQ(str("none"), "0");
    EXPECT_EQ(str("badGarage"), "false");
    EXPECT_EQ(str("badCar"), "false");
}

// --- Changes by hand (G484) -------------------------------------------------------------------------------------------

namespace {
const Room* roomOf(const House& h, int unit, int storey, const std::string& name) {
    return h.room("u" + std::to_string(unit + 1) + "." + std::to_string(storey) + "." + name);
}
Edit edit(Edit::Op op, int storey, const char* a, const char* b = "", float by = 0.0f, const char* kind = "") {
    Edit e;
    e.op = op;
    e.storey = storey;
    e.a = a;
    e.b = b;
    e.by = by;
    e.kind = kind;
    return e;
}
} // namespace

TEST(HouseKit, AMovedWallGrowsOneRoomInEveryHomeAndStaysLivable) {
    for (Type type : { Type::Villa, Type::Row }) {
        Params p;
        p.type = type;
        p.units = 3;
        const House before = generate(p);
        p.edits.push_back(edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", 0.3f));
        const House after = generate(p);
        EXPECT_TRUE(after.editNotes.empty()) << (after.editNotes.empty() ? "" : after.editNotes.front());
        EXPECT_TRUE(after.report.ok()) << typeName(type);
        for (int u = 0; u < static_cast<int>(after.unitRects.size()); ++u) {
            const Room* b2 = roomOf(after, u, 1, "bedroom2");
            const Room* b3 = roomOf(after, u, 1, "bedroom3");
            ASSERT_TRUE(b2 && b3);
            const float wall = type == Type::Villa ? b2->rects[0].size().x : b2->rects[0].size().y; // the wall's run
            EXPECT_NEAR(b2->area() - roomOf(before, u, 1, "bedroom2")->area(), 0.3f * wall, 1e-3f) << typeName(type) << " unit " << u;
            EXPECT_NEAR(b3->area() - roomOf(before, u, 1, "bedroom3")->area(), -0.3f * wall, 1e-3f);
        }
        // Back the other way (negative: into a) and a second move of the same wall add up.
        p.edits.push_back(edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", -0.3f));
        const House back = generate(p);
        EXPECT_NEAR(roomOf(back, 0, 1, "bedroom2")->area(), roomOf(before, 0, 1, "bedroom2")->area(), 1e-3f);
    }
}

TEST(HouseKit, AMovedWallTakesItsDoorAlong) {
    Params p;
    p.type = Type::Villa;
    p.edits = { edit(Edit::Op::Move, 1, "landing", "bath", 0.4f) };
    const House h = generate(p);
    EXPECT_TRUE(h.editNotes.empty()) << (h.editNotes.empty() ? "" : h.editNotes.front());
    EXPECT_TRUE(h.report.ok());
    const float line = roomOf(h, 0, 1, "bath")->rects[0].min.y;
    Params plainParams;
    plainParams.type = Type::Villa;
    const House plain = generate(plainParams);
    EXPECT_NEAR(line - roomOf(plain, 0, 1, "bath")->rects[0].min.y, 0.4f, 1e-4f);
    int doors = 0; // the landing -> bath doorway in the wall on the new line
    for (const Wall& w : h.walls)
        if (w.storey == 1 && std::abs(w.a.y - line) < 1e-4f && std::abs(w.b.y - line) < 1e-4f)
            for (const Opening& o : w.openings) doors += o.kind == Opening::Kind::Door;
    EXPECT_EQ(doors, 1);
}

TEST(HouseKit, AnEditThatCantBeMadeIsSaidAndLeftOut) {
    Params p;
    p.type = Type::Villa;
    const House plain = generate(p);
    p.edits = { edit(Edit::Op::Move, 0, "hall", "living", 0.5f),       // the stairwell's wall
                edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", 8.0f), // past bedroom 3 and the outside wall
                edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", 0.0f),
                edit(Edit::Op::Move, 1, "bedroom2", "kitchen", 0.3f),  // no such room upstairs
                edit(Edit::Op::Door, 1, "bedroom2", "bath"),           // not next to each other
                edit(Edit::Op::Open, 0, "kitchen", "dining"),          // already open
                edit(Edit::Op::Close, 1, "bedroom2", "bedroom3"),      // a wall already
                edit(Edit::Op::Door, 1, "landing", "bath"),            // a door already
                edit(Edit::Op::NoDoor, 1, "bedroom2", "bedroom3"),     // no door there
                edit(Edit::Op::Kind, 0, "stair", "", 0.0f, "bedroom"), edit(Edit::Op::Kind, 0, "study"),
                edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", -5.0f) }; // a room under 0.9 m
    const House h = generate(p);
    ASSERT_EQ(h.editNotes.size(), p.edits.size());
    const char* why[] = { "stairwell", "bedroom3 would be narrower", "by 0", "no room kitchen", "not next to", "already open", "a wall already",
                          "a door already", "no door", "stairwell", "no kind", "narrower than 0.9" };
    for (size_t i = 0; i < h.editNotes.size(); ++i) {
        EXPECT_NE(h.editNotes[i].find(why[i]), std::string::npos) << h.editNotes[i];
        EXPECT_NE(h.editNotes[i].find("edit " + std::to_string(i + 1) + " ("), std::string::npos) << h.editNotes[i];
    }
    // Nothing changed, the house as generated; the notes are in the report too.
    EXPECT_EQ(h.walls.size(), plain.walls.size());
    EXPECT_EQ(h.pieces.size(), plain.pieces.size());
    EXPECT_TRUE(h.report.ok());
    EXPECT_EQ(h.report.lines.back(), h.editNotes.back());
}

TEST(HouseKit, OpenCloseDoorsAndKindsByHand) {
    Params p;
    p.type = Type::Villa;
    const House plain = generate(p);
    // Bedrooms 2 and 3 as one room: a wall fewer; a wall between kitchen and dining again, with a door.
    p.edits = { edit(Edit::Op::Open, 1, "bedroom2", "bedroom3"), edit(Edit::Op::Close, 0, "kitchen", "dining"),
                edit(Edit::Op::Door, 0, "kitchen", "dining"), edit(Edit::Op::Kind, 0, "study", "", 0.0f, "bedroom") };
    const House h = generate(p);
    EXPECT_TRUE(h.editNotes.empty()) << (h.editNotes.empty() ? "" : h.editNotes.front());
    EXPECT_TRUE(h.report.ok());
    auto between = [](const House& x, int storey, const char* a, const char* b) {
        const Room* ra = roomOf(x, 0, storey, a);
        const Room* rb = roomOf(x, 0, storey, b);
        int n = 0, doors = 0;
        for (const Wall& w : x.walls) {
            if (w.storey != storey || w.kind != Wall::Kind::Inner) continue;
            const glm::vec2 m = 0.5f * (w.a + w.b), d = glm::normalize(w.b - w.a), side(-d.y, d.x);
            std::string sa, sb, ta, tb;
            roomsAt(x, storey, m + side * 0.2f, &sa, &sb);
            roomsAt(x, storey, m - side * 0.2f, &ta, &tb);
            const std::string na = ra->id.substr(ra->id.rfind('.') + 1), nb = rb->id.substr(rb->id.rfind('.') + 1);
            if ((sa == na && ta == nb) || (sa == nb && ta == na)) {
                ++n;
                for (const Opening& o : w.openings) doors += o.kind == Opening::Kind::Door;
            }
        }
        return std::pair<int, int>(n, doors);
    };
    EXPECT_GT(between(plain, 1, "bedroom2", "bedroom3").first, 0);
    EXPECT_EQ(between(h, 1, "bedroom2", "bedroom3").first, 0);
    EXPECT_EQ(between(plain, 0, "kitchen", "dining").first, 0);
    EXPECT_GT(between(h, 0, "kitchen", "dining").first, 0);
    EXPECT_EQ(between(h, 0, "kitchen", "dining").second, 1);
    EXPECT_EQ(roomOf(h, 0, 0, "study")->kind, "bedroom");
    // A wall without its door: the room behind it can't be reached and the check says so.
    p.edits = { edit(Edit::Op::NoDoor, 1, "landing", "bath") };
    const House shut = generate(p);
    EXPECT_TRUE(shut.editNotes.empty());
    EXPECT_FALSE(shut.report.ok());
    p.edits.push_back(edit(Edit::Op::Door, 1, "landing", "bath"));
    EXPECT_TRUE(generate(p).report.ok());
}

TEST(HouseKit, PickedRoomsEditsFileAndLua) {
    Params p;
    p.type = Type::Villa;
    const House h = generate(p);
    // A point in bedroom 2 near its wall with bedroom 3.
    const Room* b2 = roomOf(h, 0, 1, "bedroom2");
    const Rect& r = b2->rects[0];
    std::string a, b;
    ASSERT_TRUE(roomsAt(h, 1, { 0.5f * (r.min.x + r.max.x), r.max.y - 0.2f }, &a, &b));
    EXPECT_EQ(a, "bedroom2");
    EXPECT_EQ(b, "bedroom3");
    ASSERT_TRUE(roomsAt(h, 1, { r.min.x + 0.1f, 0.5f * (r.min.y + r.max.y) }, &a, &b)); // by the outside wall
    EXPECT_EQ(b, "");
    EXPECT_FALSE(roomsAt(h, 1, { -50.0f, -50.0f }, &a, &b));
    for (Edit::Op op : { Edit::Op::Move, Edit::Op::Open, Edit::Op::Close, Edit::Op::Door, Edit::Op::NoDoor, Edit::Op::Kind }) {
        Edit::Op back = Edit::Op::Move;
        EXPECT_TRUE(editOpFromName(editOpName(op), &back));
        EXPECT_EQ(back, op);
    }
    Edit::Op none = Edit::Op::Door;
    EXPECT_FALSE(editOpFromName("paint", &none));
    EXPECT_EQ(none, Edit::Op::Door);
    p.edits = { edit(Edit::Op::Move, 1, "bedroom2", "bedroom3", 0.25f), edit(Edit::Op::Kind, 0, "study", "", 0.0f, "bedroom") };
    Params q;
    ASSERT_TRUE(paramsFromJson(paramsToJson(p), &q));
    ASSERT_EQ(q.edits.size(), 2u);
    EXPECT_EQ(q.edits[0].op, Edit::Op::Move);
    EXPECT_EQ(q.edits[0].b, "bedroom3");
    EXPECT_FLOAT_EQ(q.edits[0].by, 0.25f);
    EXPECT_EQ(q.edits[1].kind, "bedroom");
    EXPECT_EQ(q.edits[1].storey, 0);
    std::string why;
    EXPECT_FALSE(paramsFromJson(R"({"format": "khymera.house", "edits": {}})", &q, &why));
    EXPECT_NE(why.find("list"), std::string::npos);
    EXPECT_FALSE(paramsFromJson(R"({"format": "khymera.house", "edits": [{"op": "paint"}]})", &q, &why));
    EXPECT_NE(why.find("op"), std::string::npos);
    EXPECT_FALSE(paramsFromJson(R"({"format": "khymera.house", "edits": [{"op": "move", "by": 99}]})", &q, &why));
    EXPECT_NE(why.find("by"), std::string::npos);

    khy::ScriptVM vm;
    bindLua(vm, [] { return std::string(); }, {});
    ASSERT_TRUE(vm.runString(R"(
      local v = house.plan { type = "villa", edits = { { op = "move", storey = 1, a = "bedroom2", b = "bedroom3", by = 0.25 },
                                                        { op = "door", storey = 1, a = "bedroom2", b = "bath" } } }
      got = string.format("%d %d %s %s", v.edits, #v.editNotes, tostring(v.report.ok), v.editNotes[1] or "")
      badOp = tostring(pcall(house.plan, { type = "villa", edits = { { op = "paint" } } }))
      badBy = tostring(pcall(house.plan, { type = "villa", edits = { { op = "move", by = 50 } } }))
      badList = tostring(pcall(house.plan, { type = "villa", edits = 3 }))
      badItem = tostring(pcall(house.plan, { type = "villa", edits = { 3 } }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("got"), "2 1 true edit 2 (door bedroom2|bath): bedroom2 and bath are not next to each other");
    EXPECT_EQ(str("badOp"), "false");
    EXPECT_EQ(str("badBy"), "false");
    EXPECT_EQ(str("badList"), "false");
    EXPECT_EQ(str("badItem"), "false");
}
