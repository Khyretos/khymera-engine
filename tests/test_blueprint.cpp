// One building model (task 158-9, khy/Blueprint.h, docs/EDITOR.md "One building model"): the generators'
// blueprint document, hand edits laid over it, and those edits surviving a second run of the same seed.
#include "khy/Blueprint.h"
#include "khy/BlueprintHost.h"
#include "khy/Gen.h"

#include <gtest/gtest.h>

#include <cmath>
#include <set>
#include <string>

using namespace khy;
namespace bp = khy::blueprint;

namespace {
gen::Result make(const std::string& name, const std::string& seed) {
    const gen::Generator* g = gen::registry().find(name);
    if (!g) {
        gen::Result r;
        r.error = "no generator " + name;
        return r;
    }
    return gen::run(*g, { { "seed", seed } });
}

bp::Document square() { // a 2x2 room with walls all round
    bp::Document d;
    d.generator = "test";
    d.seed = 3;
    d.width = 2;
    d.height = 2;
    d.cell = 4.0f;
    d.wallPiece = "SM_Wall";
    d.doorPiece = "SM_Door";
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x) {
            bp::Edge e;
            e.cell = { x, y };
            e.side = y == 0 ? bp::Side::North : bp::Side::South;
            d.edges.push_back(e);
            e.side = x == 0 ? bp::Side::West : bp::Side::East;
            d.edges.push_back(e);
        }
    d.items.push_back({ "torch@0,0", "torch", "SM_Torch", 0, { -2.0f, 0.0f, -2.0f }, 0.0f });
    return d;
}
} // namespace

TEST(Blueprint, EdgeKeysReadBack) {
    bp::Edge e;
    e.storey = 1;
    e.cell = { 3, 12 };
    e.side = bp::Side::West;
    EXPECT_EQ(e.key(), "e:1:3,12:w");
    bp::Edge back;
    ASSERT_TRUE(bp::parseEdgeKey(e.key(), back));
    EXPECT_EQ(back.storey, 1);
    EXPECT_EQ(back.cell, glm::ivec2(3, 12));
    EXPECT_EQ(back.side, bp::Side::West);
    EXPECT_FALSE(bp::parseEdgeKey("i:torch@1,2", back));
    EXPECT_FALSE(bp::parseEdgeKey("e:0:1,2:x", back));
    EXPECT_FALSE(bp::parseEdgeKey("e:0:1,2:nn", back));
    EXPECT_EQ(bp::editsFile("wfc", 7), "blueprints/wfc-7.json");
    EXPECT_EQ(bp::editsFile("my gen/x", 1), "blueprints/my_gen_x-1.json");
}

TEST(Blueprint, HandEditsLayOverTheDocument) {
    const bp::Document d = square();
    bp::Edits ed;
    const std::string north = "e:0:0,0:n", west = "e:0:0,0:w", added = "e:0:1,0:w"; // added: between the two top cells
    ASSERT_TRUE(bp::edit(d, ed, north, bp::Change::Remove));
    ASSERT_TRUE(bp::edit(d, ed, west, bp::Change::Door));
    ASSERT_TRUE(bp::edit(d, ed, added, bp::Change::Wall));
    std::string why;
    EXPECT_FALSE(bp::edit(d, ed, "e:0:5,0:n", bp::Change::Wall, &why)) << "off the grid";
    EXPECT_NE(why.find("off the blueprint's grid"), std::string::npos);
    EXPECT_FALSE(bp::edit(d, ed, "nothing", bp::Change::Remove, &why));
    EXPECT_FALSE(bp::edit(d, ed, "i:torch@0,0", bp::Change::Door, &why)) << "an item is not a wall";

    bp::Document now = bp::apply(d, ed);
    EXPECT_EQ(now.edge(north), nullptr);
    ASSERT_NE(now.edge(west), nullptr);
    EXPECT_EQ(now.edge(west)->kind, bp::EdgeKind::Door);
    EXPECT_EQ(now.pieceFor(*now.edge(west)), "SM_Door");
    ASSERT_NE(now.edge(added), nullptr);
    EXPECT_EQ(now.pieceFor(*now.edge(added)), "SM_Wall");
    EXPECT_EQ(now.edges.size(), d.edges.size()); // one out, one in
    EXPECT_EQ(bp::stateOf(d, ed, north), 0);
    EXPECT_EQ(bp::stateOf(d, ed, west), 2);
    EXPECT_EQ(bp::stateOf(d, ed, added), 2);
    EXPECT_EQ(bp::stateOf(d, ed, "e:0:1,1:e"), 1);

    // An added wall taken out again just goes: nothing about it is left.
    ASSERT_TRUE(bp::edit(d, ed, added, bp::Change::Remove));
    EXPECT_FALSE(ed.removed.count(added));
    EXPECT_FALSE(ed.edges.count(added));
    // A door made a wall again is as made: no edit left.
    ASSERT_TRUE(bp::edit(d, ed, west, bp::Change::Wall));
    EXPECT_FALSE(ed.edges.count(west));
    // Restore drops the removal; the item comes out and back too.
    ASSERT_TRUE(bp::edit(d, ed, "i:torch@0,0", bp::Change::Remove));
    EXPECT_EQ(bp::apply(d, ed).items.size(), 0u);
    ASSERT_TRUE(bp::edit(d, ed, north, bp::Change::Restore));
    ASSERT_TRUE(bp::edit(d, ed, "i:torch@0,0", bp::Change::Restore));
    EXPECT_TRUE(ed.empty());
    now = bp::apply(d, ed);
    EXPECT_EQ(now.edges.size(), d.edges.size());
    EXPECT_EQ(now.items.size(), 1u);
}

TEST(Blueprint, DocumentAndEditsReadBackFromJson) {
    const bp::Document d = square();
    bp::Document back;
    std::string error;
    ASSERT_TRUE(bp::fromJson(bp::toJson(d), back, &error)) << error;
    EXPECT_EQ(bp::toJson(back), bp::toJson(d));
    EXPECT_EQ(back.edges.size(), 8u);
    EXPECT_EQ(back.items[0].key(), "i:torch@0,0");

    bp::Edits ed;
    ASSERT_TRUE(bp::edit(d, ed, "e:0:0,0:n", bp::Change::Remove));
    ASSERT_TRUE(bp::edit(d, ed, "e:0:1,1:e", bp::Change::Door));
    bp::Edits edBack;
    ASSERT_TRUE(bp::editsFromJson(bp::editsToJson(ed), edBack, &error)) << error;
    EXPECT_EQ(edBack.removed, ed.removed);
    ASSERT_EQ(edBack.edges.size(), 1u);
    EXPECT_EQ(edBack.edges.begin()->second.kind, bp::EdgeKind::Door);
    EXPECT_FALSE(bp::fromJson("[1, 2]", back, &error));
    EXPECT_FALSE(bp::editsFromJson("{\"edges\": [{\"side\": \"n\"}]}", edBack, &error)) << "an edge needs its cell";
}

TEST(Blueprint, PlanFindsTheWallPlaceUnderTheMouse) {
    const bp::Document d = square(); // cells 4 m, the grid centred: cell (0,0) spans x and z from -4 to 0
    EXPECT_EQ(bp::edgeKeyAt(d, { -2.0f, -3.8f }), "e:0:0,0:n");
    EXPECT_EQ(bp::edgeKeyAt(d, { -3.9f, -2.0f }), "e:0:0,0:w");
    EXPECT_EQ(bp::edgeKeyAt(d, { -2.0f, -2.0f }), "") << "a cell's middle is no wall place";
    EXPECT_EQ(bp::edgeKeyAt(d, { 9.0f, 0.0f }), "") << "off the grid";
    // The line between the two top cells: the left cell's east side (no wall on either side yet).
    EXPECT_EQ(bp::edgeKeyAt(d, { -0.2f, -2.0f }), "e:0:0,0:e");
    glm::vec2 a, b;
    bp::edgeLine(d, d.edges[0], a, b); // cell (0,0) north
    EXPECT_FLOAT_EQ(a.y, -4.0f);
    EXPECT_FLOAT_EQ(b.y, -4.0f);
    EXPECT_FLOAT_EQ(std::abs(b.x - a.x), 4.0f);
}

TEST(Blueprint, GeneratorsWriteAnEdgeForEveryWallPiece) {
    for (const char* name : { "dungeon", "wfc" }) {
        const gen::Result r = make(name, "7");
        ASSERT_TRUE(r.ok) << name << ": " << r.error;
        const bp::Document& d = r.layout.blueprint;
        EXPECT_EQ(d.generator, name);
        EXPECT_EQ(d.seed, 7u);
        EXPECT_EQ(d.width, r.layout.width);
        EXPECT_EQ(d.wallPiece, "SM_Env_Wall_01");
        EXPECT_FALSE(d.rooms.empty()) << name;
        size_t walls = 0, items = 0;
        std::set<std::string> keys;
        for (const gen::Placement& p : r.layout.placements) {
            if (p.rule.rfind("wall:", 0) == 0) {
                ++walls;
                ASSERT_FALSE(p.blueprint.empty()) << name << ": " << p.rule;
                const bp::Edge* e = d.edge(p.blueprint);
                ASSERT_NE(e, nullptr) << p.blueprint;
                // The document says where the piece stands: the same place and turn as the placement.
                const glm::vec3 at = d.edgePos(*e);
                EXPECT_NEAR(at.x, p.pos.x, 1e-4f) << p.blueprint;
                EXPECT_NEAR(at.z, p.pos.z, 1e-4f) << p.blueprint;
                EXPECT_FLOAT_EQ(bp::sideYaw(e->side), p.yaw) << p.blueprint;
            } else if (p.blueprint.rfind("i:", 0) == 0) {
                ++items;
                ASSERT_NE(d.item(p.blueprint), nullptr) << p.blueprint;
            }
            if (!p.blueprint.empty()) {
                EXPECT_TRUE(keys.insert(p.blueprint).second) << "keys are unique: " << p.blueprint;
            }
        }
        EXPECT_EQ(walls, d.edges.size()) << name;
        EXPECT_EQ(items, d.items.size()) << name;
        EXPECT_GT(items, 0u) << name << ": torches at least";
        EXPECT_EQ(gen::toJson(r.layout).find("\"blueprint\""), std::string::npos) << "the document is not part of the layout's bytes";
    }
}

// Kees's check: a wall removed in 2D disappears in 3D and stays removed after regenerating.
TEST(Blueprint, RemovedWallStaysRemovedAfterRegenerating) {
    const gen::Result first = make("wfc", "7");
    ASSERT_TRUE(first.ok) << first.error;
    const bp::Document& d = first.layout.blueprint;
    ASSERT_FALSE(d.edges.empty());
    const std::string wall = d.edges[d.edges.size() / 2].key();
    bp::Edits ed;
    ASSERT_TRUE(bp::edit(d, ed, wall, bp::Change::Remove));
    ASSERT_TRUE(bp::edit(d, ed, d.edges.front().key(), bp::Change::Door));
    const std::string saved = bp::editsToJson(ed); // the editor saves this; the next run reads it

    const gen::Result again = make("wfc", "7"); // regenerate: the generator makes the world anew
    ASSERT_TRUE(again.ok) << again.error;
    EXPECT_EQ(gen::fingerprintHex(again.layout), gen::fingerprintHex(first.layout));
    bp::Edits loaded;
    ASSERT_TRUE(bp::editsFromJson(saved, loaded));
    ASSERT_NE(again.layout.blueprint.edge(wall), nullptr) << "the same seed makes the same wall places";
    // What gen.place puts down: every placement whose key is not taken out or changed by hand.
    size_t standing = 0, wallsStanding = 0;
    bool removedStands = false;
    for (const gen::Placement& p : again.layout.placements) {
        if (!p.blueprint.empty() && (loaded.removed.count(p.blueprint) || loaded.edges.count(p.blueprint))) continue;
        ++standing;
        wallsStanding += p.rule.rfind("wall:", 0) == 0;
        removedStands = removedStands || p.blueprint == wall;
    }
    EXPECT_FALSE(removedStands);
    EXPECT_EQ(standing, again.layout.placements.size() - 2);
    const bp::Document now = bp::apply(again.layout.blueprint, loaded);
    EXPECT_EQ(now.edge(wall), nullptr);
    ASSERT_NE(now.edge(d.edges.front().key()), nullptr);
    EXPECT_EQ(now.edge(d.edges.front().key())->kind, bp::EdgeKind::Door);
    EXPECT_EQ(wallsStanding, now.edges.size() - 1); // the door stands as its own piece (spawned from the edits), the removed wall not at all
}

// The City plans window draws each building's plan in the town's frame (task 158-9b): cell (0, 0)'s corner at the
// origin, turned by the yaw the way kitToWorld does it, and back again.
TEST(Blueprint, ABuildingsPlanStandsInTheWorldAtItsOriginAndYaw) {
    khy::BlueprintBuilding b;
    b.doc.width = 4;
    b.doc.height = 2;
    b.doc.cell = 2.0f;
    b.origin = glm::vec3(10.0f, 0.0f, 20.0f);
    b.yaw = 0.0f;
    // Cell (0, 0)'s corner is the document's (-w/2, -h/2) cell lengths.
    const glm::vec2 corner = blueprintDocToWorld(b, glm::vec2(-4.0f, -2.0f));
    EXPECT_NEAR(corner.x, 10.0f, 1e-4f);
    EXPECT_NEAR(corner.y, 20.0f, 1e-4f);
    b.yaw = 90.0f; // +x of the plan turns to -z in the world
    const glm::vec2 along = blueprintDocToWorld(b, glm::vec2(0.0f, -2.0f)); // 4 m along the plan's x from the corner
    EXPECT_NEAR(along.x, 10.0f, 1e-3f);
    EXPECT_NEAR(along.y, 16.0f, 1e-3f);
    const glm::vec2 back = blueprintWorldToDoc(b, along);
    EXPECT_NEAR(back.x, 0.0f, 1e-3f);
    EXPECT_NEAR(back.y, -2.0f, 1e-3f);
}
