// khy/HouseStatic.h (G430): a house's pieces as one static model, for the dormant look of a house nobody is near.
#include "TestEnv.h"
#include "khy/HouseStatic.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace khy;

namespace {

housekit::House make(housekit::Type type, uint32_t seed, int units = 3) {
    housekit::Params p;
    p.type = type;
    p.seed = seed;
    p.units = units;
    return housekit::generate(p);
}

} // namespace

TEST(HouseStatic, OnePartAMaterialKindAndHiddenFacesLeftOut) {
    const housekit::House h = make(housekit::Type::Row, 4);
    housestatic::Options all;
    all.dropHidden = false;
    const ModelData full = housestatic::model(h, all);
    const ModelData lean = housestatic::model(h);
    EXPECT_EQ(full.triangleCount(), h.pieces.size() * 12) << "every box face when nothing is dropped";
    EXPECT_LT(lean.triangleCount(), full.triangleCount());
    EXPECT_GT(lean.triangleCount(), h.pieces.size()) << "the outside of every wall is still there";
    EXPECT_LE(lean.meshes.size(), 7u) << "one mesh a kind of material";
    EXPECT_EQ(lean.meshes.size(), lean.materials.size());
    // The model fills the house: its box covers the footprint.
    EXPECT_LE(lean.boundsMin.x, h.footprint.min.x + 0.1f);
    EXPECT_GE(lean.boundsMax.x, h.footprint.max.x - 0.1f);
    EXPECT_GT(lean.boundsMax.y, 4.0f) << "storeys and a roof";
    std::printf("[house static] row house: %zu pieces, %zu triangles with every box face, %zu with the hidden faces left out, %zu meshes\n",
                h.pieces.size(), full.triangleCount(), lean.triangleCount(), lean.meshes.size());
}

TEST(HouseStatic, BakedWhereTheLotIsTurnedAndSimplifiedForFar) {
    const housekit::House h = make(housekit::Type::Villa, 3, 1);
    const HlodResult near = housestatic::bake(h, {}, glm::vec3(100.0f, 0.0f, 50.0f), 0.0f);
    EXPECT_GT(near.model.boundsMin.x, 90.0f) << "moved to the lot";
    EXPECT_GT(near.model.boundsMin.z, 40.0f);
    const HlodResult turned = housestatic::bake(h, {}, glm::vec3(0.0f), 3.14159265f);
    EXPECT_NEAR(turned.model.boundsMax.x, -near.model.boundsMin.x + 100.0f, 0.05f) << "180 degrees flips x";
    EXPECT_NEAR(turned.model.boundsMax.z, -near.model.boundsMin.z + 50.0f, 0.05f);
    housestatic::Options far;
    far.ratio = 0.3f;
    const HlodResult stand = housestatic::bake(h, far, glm::vec3(0.0f), 0.0f);
    EXPECT_LT(stand.trianglesAfter, stand.trianglesBefore);
    EXPECT_GT(stand.trianglesAfter, 0u);
    std::printf("[house static] villa: %zu pieces, %zu triangles as one static mesh, %zu as a far stand-in (ratio 0.3), %zu parts\n", h.pieces.size(),
                near.trianglesAfter, stand.trianglesAfter, stand.partsAfter);
}

TEST(HouseStatic, HousePlanBakeWritesTheObjAndRefusesBadNames) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_house_static_lua";
    std::filesystem::create_directories(dir);
    ScriptVM vm;
    const std::string folder = dir.string();
    housekit::bindLua(vm, [folder] { return std::string(folder); }, {});
    ASSERT_TRUE(vm.runString(R"(
      local h = house.plan { type = "row", units = 3, seed = 4, bake = { file = "dormant/lot1", ratio = 0.5, pos = Vec(10, 0, 20), yaw = 90 } }
      file = h.static.file
      tris = h.static.triangles
      before = h.static.trianglesBefore
      noBake = tostring(house.plan { type = "row", seed = 4 }.static)
      badName = tostring(pcall(house.plan, { type = "row", bake = { file = "../out" } }))
      badRatio = tostring(pcall(house.plan, { type = "row", bake = { file = "x", ratio = 2 } }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("file"), "dormant/lot1.obj");
    EXPECT_TRUE(std::filesystem::exists(dir / "dormant" / "lot1.obj"));
    EXPECT_TRUE(std::filesystem::exists(dir / "dormant" / "lot1.mtl"));
    EXPECT_LT(std::stoul(str("tris")), std::stoul(str("before")));
    EXPECT_EQ(str("noBake"), "nil");
    EXPECT_EQ(str("badName"), "false");
    EXPECT_EQ(str("badRatio"), "false");
    std::filesystem::remove_all(dir);
}
