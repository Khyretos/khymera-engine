// The game's changes to its models' own materials (kke/ModelMaterialOverrides.h): laid over by name, kept as data.
#include "kke/ModelMaterialOverrides.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using namespace kke;

namespace {
std::vector<ModelMaterial> fileMaterials() {
    ModelMaterial wood;
    wood.name = "Wood";
    wood.baseColor = glm::vec3(0.5f, 0.3f, 0.1f);
    wood.roughness = 0.9f;
    wood.albedoTexture = "/packs/wood.png";
    ModelMaterial metal;
    metal.name = "Metal";
    metal.metallic = 1.0f;
    return { wood, metal };
}
} // namespace

TEST(ModelMaterialOverrides, LaysOnlyTheSetFieldsOverTheNamedMaterial) {
    ModelMaterialOverrides all;
    ModelMaterialOverride o;
    o.color = glm::vec3(0.8f, 0.1f, 0.1f);
    o.roughness = 0.3f;
    o.albedo = std::string(); // "" takes the map off
    all.set("models/crate.glb", "Wood", o);
    std::vector<ModelMaterial> mats = fileMaterials();
    EXPECT_EQ(all.apply("models/crate.glb", mats), 1);
    EXPECT_FLOAT_EQ(mats[0].baseColor.x, 0.8f);
    EXPECT_FLOAT_EQ(mats[0].roughness, 0.3f);
    EXPECT_TRUE(mats[0].albedoTexture.empty());
    EXPECT_FLOAT_EQ(mats[0].metallic, 0.0f); // not set: the file's
    EXPECT_FLOAT_EQ(mats[1].metallic, 1.0f); // another material: untouched
    std::vector<ModelMaterial> other = fileMaterials();
    EXPECT_EQ(all.apply("models/barrel.glb", other), 0); // another model
}

TEST(ModelMaterialOverrides, RoundTripsAsDataAndAnEmptyOneIsRemoved) {
    ModelMaterialOverrides all;
    ModelMaterialOverride o;
    o.metallic = 0.25f;
    o.emissive = glm::vec3(2.0f, 0.0f, 0.0f);
    o.normal = std::string("textures/n.png");
    o.alphaTest = true;
    all.set("m.glb", "Metal", o);
    const nlohmann::json j = all.toJson();
    EXPECT_DOUBLE_EQ(j["m.glb"]["Metal"]["metallic"].get<double>(), 0.25);
    EXPECT_EQ(j["m.glb"]["Metal"]["normal"], "textures/n.png");
    EXPECT_FALSE(j["m.glb"]["Metal"].contains("color"));
    ModelMaterialOverrides back;
    ASSERT_TRUE(back.fromJson(j));
    EXPECT_EQ(back.toJson(), j);
    ASSERT_NE(back.find("m.glb", "Metal"), nullptr);
    back.set("m.glb", "Metal", ModelMaterialOverride{});
    EXPECT_TRUE(back.empty());
}

TEST(ModelMaterialOverrides, AWrongFileIsRefusedWithAReasonAndNothingTaken) {
    ModelMaterialOverrides all;
    ModelMaterialOverride o;
    o.roughness = 0.5f;
    all.set("a.glb", "A", o);
    std::string why;
    EXPECT_FALSE(all.fromJson(nlohmann::json::parse(R"({"a.glb":{"A":{"colour":[1,0,0]}}})"), &why));
    EXPECT_NE(why.find("unknown field \"colour\""), std::string::npos) << why;
    EXPECT_FALSE(all.fromJson(nlohmann::json::parse(R"({"a.glb":{"A":{"color":[1,0]}}})"), &why));
    EXPECT_NE(all.find("a.glb", "A"), nullptr); // the old ones stay
}

TEST(ModelMaterialOverrides, AStoredMapIsResolvedToAFile) {
    ModelMaterialOverrides all;
    ModelMaterialOverride o;
    o.albedo = std::string("textures/red.png");
    all.set("a.glb", "Wood", o);
    std::vector<ModelMaterial> mats = fileMaterials();
    all.apply("a.glb", mats, [](const std::string& s) { return "/game/" + s; });
    EXPECT_EQ(mats[0].albedoTexture, "/game/textures/red.png");
}
