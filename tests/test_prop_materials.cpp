// What props are made of (khy/PropMaterials.h): from the art packs' names, with a project's own choices.
#include "khy/PropMaterials.h"

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <string>

TEST(PropMaterials, NamesSayWhatSyntyPropsAreMadeOf) {
    const std::pair<const char*, const char*> cases[] = {
        { "POLYGON_Construction/SM_Prop_CardboardBox_01", "cardboard" },
        { "POLYGON_Street_Racer/SM_Prop_Barrier_CrashBarrel_01", "plastic" },
        { "POLYGON_Construction/SM_Prop_Barrier_Plastic_01", "plastic" },
        { "POLYGON_Construction/SM_Prop_Cone_01", "plastic" },
        { "POLYGON_Construction/SM_Prop_Pipe_Concrete_Large_01", "concrete" },
        { "POLYGON_Construction/SM_Prop_Barricade_Concrete_01", "concrete" },
        { "POLYGON_Construction/SM_Prop_Pipe_01", "steel" },
        { "POLYGON_Construction/SM_Prop_Barrel_Oil_01", "steel" },
        { "POLYGON_Construction/SM_Prop_Barrel_01", "steel" },
        { "POLYGON_Construction/SM_Prop_Traffic_Barrel_01", "plastic" },
        { "POLYGON_Construction/SM_Prop_Barrel_Water_01", "plastic" },
        { "POLYGON_Dungeon/SM_Prop_Barrel_01", "wood" },
        { "POLYGON_Construction/SM_Prop_Brick_Stack_01", "brick" },
        { "POLYGON_Construction/SM_Prop_Crate_01", "wood" },
        { "SM_Prop_Bottle_02.fbx", "glass" },
        { "POLYGON_Town/SM_Env_Grass_01", "" },
    };
    for (const auto& [asset, material] : cases) EXPECT_EQ(khy::guessPropMaterial(asset), material) << asset;
}

TEST(PropMaterials, AProjectsChoiceWinsAndIsKeptAsData) {
    khy::PropMaterials props;
    const std::string asset = "POLYGON_Construction/SM_Prop_Crate_01";
    EXPECT_EQ(props.of(asset), "wood");
    props.set(asset, "steel");
    EXPECT_EQ(props.of(asset), "steel");
    khy::PropMaterials again;
    std::string why;
    ASSERT_TRUE(again.add(props.toJson(), &why)) << why;
    EXPECT_EQ(again.of(asset), "steel");
    again.set(asset, "");
    EXPECT_EQ(again.of(asset), "wood") << "back to its name";
    EXPECT_FALSE(again.add(nlohmann::json::array({ 1 }), &why));
    EXPECT_FALSE(why.empty());
}
