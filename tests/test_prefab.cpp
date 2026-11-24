// Prefab files (task 158-5, kke/Prefab.h): read, written back the same, refused with a reason, parts placed on a copy.
#include "kke/Prefab.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <filesystem>
#include <fstream>

using namespace kke;

namespace {
const char* kTorch = R"({
  "model": "models/torch.obj",
  "parts": [
    { "name": "glow", "kind": "light", "pos": [0, 0.68, 0], "color": [1, 0.6, 0.3], "intensity": 3, "range": 6 },
    { "name": "flame", "kind": "effect", "pos": [0, 0.6, 0], "asset": "torch" },
    { "name": "grip", "kind": "socket", "pos": [0, 0.2, 0], "rot": [0, 90, 0] },
    { "kind": "origin", "pos": [0, 0.62, 0] }
  ]
})";
} // namespace

TEST(Prefab, AFileReadsWithItsPartsAndWritesBackTheSame) {
    prefab::Prefab p;
    p.name = "torch";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(kTorch, p, &why)) << why;
    EXPECT_EQ(p.model, "models/torch.obj");
    ASSERT_EQ(p.parts.size(), 4u);
    EXPECT_EQ(p.parts[0].kind, prefab::PartKind::Light);
    EXPECT_FLOAT_EQ(p.parts[0].range, 6.0f);
    EXPECT_EQ(p.parts[1].asset, "torch");
    EXPECT_EQ(p.parts[3].name, "origin"); // a part without a name gets its kind's
    EXPECT_EQ(p.find("grip"), 2);
    EXPECT_EQ(p.find("nope"), -1);
    EXPECT_EQ(p.uniqueName("grip"), "grip2");
    // Out and in again: the same prefab.
    prefab::Prefab again;
    again.name = "torch";
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    EXPECT_EQ(prefab::toJson(again), prefab::toJson(p));
    EXPECT_EQ(again.parts[2].rotationDegrees, glm::vec3(0.0f, 90.0f, 0.0f));
}

TEST(Prefab, ABadFileIsRefusedWithTheReason) {
    prefab::Prefab p;
    std::string why;
    EXPECT_FALSE(prefab::fromJson("[1, 2]", p, &why));
    EXPECT_FALSE(prefab::fromJson(R"({"parts": []})", p, &why));
    EXPECT_NE(why.find("model"), std::string::npos);
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "laser"}]})", p, &why));
    EXPECT_NE(why.find("laser"), std::string::npos);
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "effect"}]})", p, &why)); // no asset
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "origin"}, {"name": "x", "kind": "socket"}]})", p, &why));
    EXPECT_NE(why.find("two parts"), std::string::npos);
}

TEST(Prefab, PartsFollowTheCopyItsTurnAndPlace) {
    prefab::Part grip;
    grip.kind = prefab::PartKind::Socket;
    grip.position = glm::vec3(0.0f, 0.2f, 0.5f);
    // A copy at (10, 0, 0) turned 90 degrees about up: the part's +z becomes +x.
    const glm::mat4 copy = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f)), glm::radians(90.0f), glm::vec3(0, 1, 0));
    const glm::vec3 at = glm::vec3(prefab::partWorld(copy, grip)[3]);
    EXPECT_NEAR(at.x, 10.5f, 1e-4f);
    EXPECT_NEAR(at.y, 0.2f, 1e-4f);
    EXPECT_NEAR(at.z, 0.0f, 1e-4f);
}

TEST(Prefab, TheLibraryReadsAFolderSeesChangesAndSaves) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_prefab_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    { std::ofstream(dir / "torch.prefab.json") << kTorch; }
    { std::ofstream(dir / "broken.prefab.json") << "{"; }
    { std::ofstream(dir / "notes.txt") << "not a prefab"; }
    prefab::Library lib;
    lib.setFolder(dir);
    EXPECT_TRUE(lib.refresh());
    ASSERT_NE(lib.get("torch"), nullptr);
    EXPECT_EQ(lib.names().size(), 1u);
    EXPECT_EQ(lib.problems().count("broken.prefab.json"), 1u);
    EXPECT_FALSE(lib.refresh()); // nothing changed
    prefab::Prefab lamp = *lib.get("torch");
    lamp.name = "lamp";
    lamp.parts.resize(1);
    std::string why;
    ASSERT_TRUE(lib.save(lamp, &why)) << why;
    EXPECT_TRUE(std::filesystem::exists(dir / "lamp.prefab.json"));
    prefab::Library other;
    other.setFolder(dir);
    other.refresh();
    ASSERT_NE(other.get("lamp"), nullptr);
    EXPECT_EQ(other.get("lamp")->parts.size(), 1u);
    std::filesystem::remove(dir / "torch.prefab.json");
    EXPECT_TRUE(other.refresh());
    EXPECT_EQ(other.get("torch"), nullptr);
    std::filesystem::remove_all(dir);
}

TEST(Prefab, WiresInAPrefabReadAndWriteBack) {
    prefab::Prefab p;
    p.name = "torch";
    std::string why;
    const char* text = R"({ "model": "m.obj", "parts": [ { "name": "glow", "kind": "light" } ],
      "wires": [ { "from": "self", "output": "onUse", "to": "glow", "input": "toggle", "delay": 0.25, "once": true } ] })";
    ASSERT_TRUE(prefab::fromJson(text, p, &why)) << why;
    ASSERT_EQ(p.wires.size(), 1u);
    EXPECT_EQ(p.wires[0].to, "glow");
    EXPECT_FLOAT_EQ(p.wires[0].delay, 0.25f);
    EXPECT_TRUE(p.wires[0].once);
    prefab::Prefab again;
    again.name = "torch";
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    ASSERT_EQ(again.wires.size(), 1u);
    EXPECT_EQ(again.wires[0].input, "toggle");
}

TEST(Prefab, APrefabInsideAPrefabReadsAndWritesBack) {
    // Scenes in scenes (Kees 2026-11-24): a guard prefab holding the torch prefab, at its own place, turn and scale.
    const char* guard = R"({
      "model": "models/guard.glb",
      "parts": [ { "name": "torch", "kind": "prefab", "pos": [0.3, 1.1, 0.2], "rot": [0, 45, 0], "asset": "wall_torch", "scale": 0.8 } ]
    })";
    prefab::Prefab p;
    p.name = "guard";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(guard, p, &why)) << why;
    ASSERT_EQ(p.parts.size(), 1u);
    EXPECT_EQ(p.parts[0].kind, prefab::PartKind::Prefab);
    EXPECT_EQ(p.parts[0].asset, "wall_torch");
    EXPECT_FLOAT_EQ(p.parts[0].scale, 0.8f);
    prefab::Prefab again;
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    EXPECT_EQ(prefab::toJson(again), prefab::toJson(p));
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "prefab"}]})", p, &why)); // which prefab?
    EXPECT_NE(why.find("asset"), std::string::npos);
}
