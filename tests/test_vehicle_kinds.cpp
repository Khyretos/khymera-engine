// G942: a game's vehicles as data (data/vehicles.json, khy/VehicleKinds.h).
#include "khy/DataFile.h"
#include "khy/VehicleKinds.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace {

khy::VehicleKinds loadGame(const char* game, std::vector<std::string>* warnings = nullptr) {
    khy::VehicleKinds kinds;
    khy::datafile::Loaded loaded;
    std::string why;
    const std::filesystem::path folder = std::filesystem::path(KHY_SOURCE_DIR) / "games" / game / "data";
    EXPECT_TRUE(khy::datafile::load(folder, "vehicles", loaded, &why)) << game << ": " << why;
    EXPECT_TRUE(kinds.load(loaded.data, &why, warnings)) << game << ": " << why;
    return kinds;
}

} // namespace

TEST(VehicleKinds, ReadsKindsModelsOptionsAndTheGamesOwnFields) {
    const nlohmann::json doc = nlohmann::json::parse(R"([
        { "kind": "van", "label": "Van", "model": "POLYGON_City/SM_Veh_Van_01", "standin": "models/van.obj",
          "vehicle": { "mass": 2200, "// note": "left out", "torq": 9 }, "cost": 40 },
        { "id": "cart", "model": "models/cart.obj", "vehicle": { "trailer": true } },
        { "kind": "dummy" }
    ])");
    khy::VehicleKinds kinds;
    std::string why;
    std::vector<std::string> warnings;
    ASSERT_TRUE(kinds.load(doc, &why, &warnings)) << why;
    ASSERT_EQ(kinds.all().size(), 3u);
    const khy::VehicleKind* van = kinds.find("van");
    ASSERT_NE(van, nullptr);
    EXPECT_EQ(van->label, "Van");
    EXPECT_EQ(van->model, "POLYGON_City/SM_Veh_Van_01");
    EXPECT_EQ(van->standin, "models/van.obj");
    EXPECT_EQ(van->options.value("mass", 0), 2200);
    EXPECT_FALSE(van->options.contains("// note"));
    EXPECT_EQ(van->entry.value("cost", 0), 40); // the game's own field, kept
    ASSERT_EQ(warnings.size(), 1u);             // "torq": a typo
    EXPECT_NE(warnings[0].find("torq"), std::string::npos);
    ASSERT_NE(kinds.find("cart"), nullptr);     // "id" names it when there is no "kind"
    EXPECT_TRUE(kinds.find("cart")->options.value("trailer", false));
    EXPECT_EQ(kinds.find("dummy")->model, "");
    EXPECT_EQ(kinds.find("truck"), nullptr);
    EXPECT_TRUE(khy::VehicleKinds::spawnOption("arcadeGrip"));
    EXPECT_FALSE(khy::VehicleKinds::spawnOption("cost"));

    // A wrong file leaves what was read.
    for (const char* bad : { R"({"kind": "van"})", R"([1])", R"([{"label": "no name"}])", R"([{"kind": "a"}, {"kind": "a"}])",
                             R"([{"kind": "a", "model": 3}])", R"([{"kind": "a", "vehicle": [1]}])" }) {
        EXPECT_FALSE(kinds.load(nlohmann::json::parse(bad), &why)) << bad;
        EXPECT_FALSE(why.empty()) << bad;
        EXPECT_NE(kinds.find("van"), nullptr) << bad;
    }
}

// Proof row G942: both games' vehicles read from their data files.
TEST(VehicleKinds, KreativeDestructionsCatalogueReadsAsIs) {
    // KD's yard catalogue (KD's own shape, left as it is): kinds and its own fields, no models yet (KD moves its
    // builds over in its own patch; until then vehicle.spawnKind says so).
    const khy::VehicleKinds kd = loadGame("kreative_destruction");
    ASSERT_FALSE(kd.all().empty());
    ASSERT_NE(kd.find("pickup"), nullptr);
    EXPECT_TRUE(kd.find("pickup")->entry.contains("capacity"));
    for (const khy::VehicleKind& k : kd.all()) EXPECT_FALSE(k.kind.empty());
}

TEST(VehicleKinds, ChaosBuddiesVehiclesAreDataOnly) {
    std::vector<std::string> warnings;
    const khy::VehicleKinds cb = loadGame("chaos_buddies", &warnings);
    EXPECT_TRUE(warnings.empty()) << warnings.front();
    for (const char* name : { "pickup_truck", "motorbike" }) {
        const khy::VehicleKind* k = cb.find(name);
        ASSERT_NE(k, nullptr) << name;
        EXPECT_FALSE(k->model.empty()) << name;
        EXPECT_FALSE(k->standin.empty()) << name;
        EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(KHY_SOURCE_DIR) / "games/chaos_buddies" / k->standin)) << k->standin;
    }
    EXPECT_EQ(cb.find("pickup_truck")->options.value("arcadeGrip", 0), 12);
    EXPECT_TRUE(cb.find("motorbike")->options.value("arcade", false));
    // items.json's vehicle items name their kind
    nlohmann::json items;
    std::string why;
    ASSERT_TRUE(khy::datafile::loadFile(std::filesystem::path(KHY_SOURCE_DIR) / "games/chaos_buddies/data/items.json", items, &why)) << why;
    for (const auto& [key, it] : items.items()) {
        if (!it.is_object() || it.value("class", std::string()) != "VEHICLE") continue;
        ASSERT_TRUE(it.contains("vehicle") && it["vehicle"].is_string()) << key;
        EXPECT_NE(cb.find(it["vehicle"].get<std::string>()), nullptr) << key;
    }
}
