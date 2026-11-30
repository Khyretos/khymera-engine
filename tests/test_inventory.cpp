#include "khy/Inventory.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

// khy::Inventory: a Tarkov-style grid of items that take several cells,
// turn to fit, stack, weigh something, and go into equipment slots.

namespace {

using khy::EquipSlot;
using khy::Inventory;
using khy::ItemCatalog;

ItemCatalog catalog() {
    ItemCatalog c;
    std::string error;
    const bool ok = c.load(nlohmann::json::parse(R"({ "items": [
        { "id": "rifle", "name": "Rifle", "size": [4, 1], "weight": 3.5, "equip": ["RightHand", "Back"] },
        { "id": "axe", "size": [1, 3], "weight": 1.6, "equip": ["RightHand", "Back"] },
        { "id": "ammo", "size": [1, 1], "weight": 0.02, "stack": 30 },
        { "id": "box", "size": [2, 2], "weight": 5 }
    ] })"),
                           &error);
    EXPECT_TRUE(ok) << error;
    return c;
}

TEST(Inventory, CatalogRejectsBadItems) {
    ItemCatalog c;
    std::string error;
    EXPECT_FALSE(c.load(nlohmann::json::parse(R"({ "items": [ { "name": "no id" } ] })"), &error));
    EXPECT_FALSE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "a", "equip": ["Pocket"] } ] })"), &error));
    EXPECT_NE(error.find("Pocket"), std::string::npos);
    EXPECT_TRUE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "b" } ] })")));
    EXPECT_FALSE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "b" } ] })"), &error)); // twice
}

TEST(Inventory, ItemsTakeTheirCellsAndNeverOverlap) {
    const ItemCatalog c = catalog();
    Inventory inv(6, 3);
    EXPECT_EQ(inv.add(c, "rifle"), 0);
    EXPECT_EQ(inv.add(c, "box"), 0);
    // The rifle along the top row, the box in the two columns after it.
    const khy::InventoryItem* rifle = inv.at(0, 0);
    ASSERT_NE(rifle, nullptr);
    EXPECT_EQ(rifle->id, "rifle");
    EXPECT_EQ(inv.at(3, 0), rifle);
    const khy::InventoryItem* box = inv.at(4, 0);
    ASSERT_NE(box, nullptr);
    EXPECT_EQ(box->id, "box");
    EXPECT_EQ(inv.at(5, 1), box);
    // Every cell is covered at most once.
    for (int y = 0; y < inv.rows(); ++y)
        for (int x = 0; x < inv.columns(); ++x) {
            int covering = 0;
            for (const auto& it : inv.items())
                covering += it.slot < 0 && x >= it.x && x < it.x + it.w && y >= it.y && y < it.y + it.h;
            EXPECT_LE(covering, 1) << x << "," << y;
        }
}

TEST(Inventory, TurnsAnItemThatOnlyFitsTurned) {
    const ItemCatalog c = catalog();
    Inventory inv(3, 4); // a rifle (4 x 1) only fits standing up
    EXPECT_EQ(inv.add(c, "rifle"), 0);
    ASSERT_EQ(inv.items().size(), 1u);
    EXPECT_TRUE(inv.items()[0].rotated);
    EXPECT_EQ(inv.items()[0].w, 1);
    EXPECT_EQ(inv.items()[0].h, 4);
}

TEST(Inventory, StacksAndReportsWhatDidNotFit) {
    const ItemCatalog c = catalog();
    Inventory inv(2, 1);
    EXPECT_EQ(inv.add(c, "ammo", 45), 0); // 30 + 15 in two cells
    EXPECT_EQ(inv.items().size(), 2u);
    EXPECT_EQ(inv.add(c, "ammo", 20), 5); // 15 fit on the second stack
    EXPECT_EQ(inv.count("ammo"), 60);
    EXPECT_EQ(inv.removeById("ammo", 40), 40);
    EXPECT_EQ(inv.count("ammo"), 20);
    EXPECT_EQ(inv.add(c, "nothing"), 1); // unknown: not added
}

TEST(Inventory, MovesOnlyWhereThereIsRoom) {
    const ItemCatalog c = catalog();
    Inventory inv(4, 4);
    inv.add(c, "box");
    inv.add(c, "axe");
    const uint32_t box = inv.at(0, 0)->uid;
    const uint32_t axe = inv.at(2, 0)->uid;
    EXPECT_FALSE(inv.move(c, box, 1, 0, false)); // onto the axe
    EXPECT_FALSE(inv.move(c, box, 3, 0, false)); // off the edge
    EXPECT_TRUE(inv.move(c, box, 0, 2, false));
    EXPECT_TRUE(inv.move(c, axe, 0, 1, true)); // lying down: 3 x 1
    EXPECT_EQ(inv.at(2, 1)->uid, axe);
    EXPECT_EQ(inv.at(0, 3)->uid, box);
}

TEST(Inventory, EquipsOutOfTheGridAndSwaps) {
    const ItemCatalog c = catalog();
    Inventory inv(6, 3);
    inv.add(c, "rifle");
    inv.add(c, "axe");
    inv.add(c, "box");
    const uint32_t rifle = inv.at(0, 0)->uid;
    EXPECT_FALSE(inv.equip(c, rifle, EquipSlot::Head)); // not allowed there
    EXPECT_TRUE(inv.equip(c, rifle, EquipSlot::RightHand));
    EXPECT_EQ(inv.at(0, 0), nullptr); // its cells are free
    ASSERT_NE(inv.equipped(EquipSlot::RightHand), nullptr);
    // The axe into the same hand: the rifle goes back into the grid.
    uint32_t axe = 0;
    for (const auto& it : inv.items())
        if (it.id == "axe") axe = it.uid;
    EXPECT_TRUE(inv.equip(c, axe, EquipSlot::RightHand));
    EXPECT_EQ(inv.equipped(EquipSlot::RightHand)->id, "axe");
    EXPECT_GE(inv.find(rifle)->x, 0);
    EXPECT_TRUE(inv.unequip(c, EquipSlot::RightHand));
    EXPECT_EQ(inv.equipped(EquipSlot::RightHand), nullptr);
    EXPECT_NEAR(inv.weight(c), 3.5f + 1.6f + 5.0f, 1e-4f);
}

TEST(Inventory, SortsBiggestFirstAndSavesAndLoads) {
    const ItemCatalog c = catalog();
    Inventory inv(6, 4);
    inv.add(c, "ammo", 10);
    inv.add(c, "axe");
    inv.add(c, "box");
    EXPECT_TRUE(inv.sort(c));
    EXPECT_EQ(inv.at(0, 0)->id, "box"); // 4 cells, then the axe's 3, then the ammo
    const nlohmann::json saved = inv.save();
    Inventory back(6, 4);
    EXPECT_EQ(back.load(c, saved), 0);
    EXPECT_EQ(back.count("ammo"), 10);
    EXPECT_EQ(back.count("axe"), 1);
    EXPECT_EQ(back.count("box"), 1);
    Inventory small(2, 2); // the axe (1 x 3) no longer fits where it was
    EXPECT_GE(small.load(c, saved), 1);
}

TEST(Inventory, HeavyLoadsSlowYouDown) {
    EXPECT_FLOAT_EQ(khy::loadSpeedFactor(5.0f, 30.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::loadSpeedFactor(15.0f, 30.0f), 1.0f);
    EXPECT_NEAR(khy::loadSpeedFactor(30.0f, 30.0f), 0.6f, 1e-5f);
    EXPECT_LT(khy::loadSpeedFactor(22.5f, 30.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::loadSpeedFactor(40.0f, 30.0f), 0.35f);
}

} // namespace

// items.json "hold": where the palm goes, which way the working end points and which way the palm faces.
TEST(Inventory, HoldSaysHowAHandHoldsAnItem) {
    ItemCatalog c;
    std::string error;
    ASSERT_TRUE(c.load(nlohmann::json::parse(R"({ "items": [
        { "id": "rifle", "equip": ["RightHand"], "hold": { "point": [0.02, 0.07, 0], "forward": "+X", "palm": "+Z", "radius": 0.02, "length": 0.05 } },
        { "id": "axe", "equip": ["RightHand"] }
    ] })"), &error)) << error;
    const khy::ItemDef* rifle = c.find("rifle");
    ASSERT_NE(rifle, nullptr);
    EXPECT_TRUE(rifle->hold.set);
    EXPECT_FLOAT_EQ(rifle->hold.point.y, 0.07f);
    const glm::mat4 f = rifle->hold.frame();
    EXPECT_NEAR(f[1].x, 1.0f, 1e-5f); // +Y of the grip runs along the barrel (+X of the item)
    EXPECT_NEAR(f[2].z, 1.0f, 1e-5f); // the palm faces +Z
    EXPECT_NEAR(f[3].y, 0.07f, 1e-5f);
    EXPECT_FALSE(c.find("axe")->hold.set); // not said: the old default (origin, +Y, +Z)
    EXPECT_EQ(khy::holdAxisName(glm::vec3(-1, 0, 0)), "-X");
    EXPECT_EQ(khy::holdAxisName(glm::vec3(0.5f, 0.5f, 0)), "");
}

TEST(Inventory, HoldRefusesWhatItCannotRead) {
    ItemCatalog c;
    std::string error;
    EXPECT_FALSE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "a", "hold": { "forward": "up" } } ] })"), &error));
    EXPECT_NE(error.find("forward"), std::string::npos);
    EXPECT_FALSE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "b", "hold": { "point": [1, 2] } } ] })"), &error));
    EXPECT_NE(error.find("point"), std::string::npos);
    // The palm may be given along the handle: it is made square to forward, never a flat frame.
    khy::ItemHold h;
    h.forward = glm::vec3(0, 1, 0);
    h.palm = glm::vec3(0, 1, 0);
    const glm::mat4 f = h.frame();
    EXPECT_NEAR(glm::dot(glm::vec3(f[1]), glm::vec3(f[2])), 0.0f, 1e-5f);
}

TEST(Inventory, HoldKindAndBoxesAreRead) {
    ItemCatalog c;
    std::string error;
    ASSERT_TRUE(c.load(nlohmann::json::parse(R"({ "items": [ { "id": "gun", "equip": ["RightHand"],
        "hold": { "forward": "+X", "palm": "-Z", "kind": "trigger", "boxes": [ { "centre": [0, 0.02, 0], "half": [0.05, 0.02, 0.01] } ] } } ] })"),
                       &error))
        << error;
    const khy::ItemDef* d = c.find("gun");
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->hold.kind, khy::ItemGrip::Kind::Trigger);
    ASSERT_EQ(d->hold.boxes.size(), 1u);
    EXPECT_FLOAT_EQ(d->hold.boxes[0].half.x, 0.05f);
    ItemCatalog bad;
    EXPECT_FALSE(bad.load(nlohmann::json::parse(R"({ "items": [ { "id": "a", "hold": { "kind": "fist" } } ] })"), &error));
    EXPECT_NE(error.find("power"), std::string::npos) << error;
    EXPECT_FALSE(bad.load(nlohmann::json::parse(R"({ "items": [ { "id": "b", "hold": { "boxes": [ { "centre": [0, 0, 0], "half": [0, 1, 1] } ] } } ] })"), &error));
    EXPECT_NE(error.find("half"), std::string::npos) << error;
}

// The editor's Items (Animation Studio): the hand's turn and the worn places are read, and written back into the
// file keeping its hand-written layout (nothing else in it changes).
TEST(Inventory, ItemPlacementReadsAndWritesKeepingTheLayout) {
    const std::string file = R"({
  "_comment": "items",
  "items": [
    {
      "id": "axe",
      "name": "Wood axe",
      "size": [1, 3],
      "equip": ["RightHand", "Back"],
      "hold": { "forward": [0.5, 0.87, 0.0], "palm": "-Z" },
      "description": "A short felling axe."
    },
    {
      "id": "apple",
      "name": "Apple"
    }
  ]
}
)";
    std::string text = file;
    ItemCatalog cat;
    ASSERT_TRUE(cat.load(nlohmann::json::parse(text)));
    khy::ItemDef axe = *cat.find("axe");
    ASSERT_TRUE(khy::writeItemPlacement(text, axe));
    EXPECT_EQ(text, file); // nothing changed: the file as it was, layout and all

    axe.hold.turn = glm::vec3(0.0f, 15.0f, 0.0f);
    axe.worn[static_cast<size_t>(EquipSlot::Back)] = { true, glm::vec3(0.0f, 0.05f, 0.0f), glm::vec3(0.0f, 0.0f, -20.0f) };
    ASSERT_TRUE(khy::writeItemPlacement(text, axe));
    EXPECT_NE(text.find(R"("worn": { "Back": { "move": [0.0, 0.05, 0.0], "turn": [0.0, 0.0, -20.0] } })"), std::string::npos) << text;
    EXPECT_NE(text.find(R"("hold": { "forward": [0.5, 0.87, 0.0], "palm": "-Z", "turn": [0.0, 15.0, 0.0] })"), std::string::npos) << text;
    ItemCatalog again;
    ASSERT_TRUE(again.load(nlohmann::json::parse(text)));
    const khy::ItemDef* back = again.find("axe");
    ASSERT_NE(back, nullptr);
    EXPECT_NEAR(back->hold.turn.y, 15.0f, 1e-5f);
    const khy::ItemPlace& place = back->worn[static_cast<size_t>(EquipSlot::Back)];
    EXPECT_TRUE(place.set);
    EXPECT_NEAR(place.move.y, 0.05f, 1e-5f);
    // Laid before the game's own worn frame: the item moves 5 cm along the socket's Y.
    const glm::mat4 m = back->wornFrame(EquipSlot::Back, glm::mat4(1.0f));
    EXPECT_NEAR(m[3].y, 0.05f, 1e-5f);
    // Put back to nothing: the keys go again.
    khy::ItemDef reset = *back;
    reset.hold.turn = glm::vec3(0.0f);
    reset.worn = {};
    ASSERT_TRUE(khy::writeItemPlacement(text, reset));
    EXPECT_EQ(text, file);
    std::string bad = "{}";
    std::string why;
    EXPECT_FALSE(khy::writeItemPlacement(bad, reset, &why));
    EXPECT_FALSE(why.empty());
}
