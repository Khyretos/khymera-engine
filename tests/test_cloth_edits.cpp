// The editor's Cloth panel underneath (khy/ClothEdits.h, RigidWorld's tool
// calls): saved tunes by name, the C++ it copies, a live retune that keeps
// the cloth where it is, the clipping count, and the worlds the panel lists.
#include "TestEnv.h"
#include "khy/ClothEdits.h"
#include "khy/LiveWatch.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void run(khy::RigidWorld& w, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) w.step(1.0f / 60.0f);
}

khy::ClothDesc hangingBanner(const std::string& name) {
    khy::ClothDesc d;
    d.name = name;
    d.mesh = khy::clothGrid(glm::vec3(0, 2, 0), 1.0f, 1.0f, 10, 10, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1)); // flat: it swings down
    d.fabric = khy::clothFabric("cotton");
    for (int x = 0; x < d.mesh.columns; ++x) d.pinned.push_back(khy::clothGridIndex(d.mesh, x, 0));
    return d;
}

// Every test leaves the project's cloth edits as it found them: none.
struct NoEdits {
    ~NoEdits() { khy::watch::setClothEdits(nullptr); }
};

} // namespace

TEST(ClothEdits, ATuneGoesToJsonAndBackWhole) {
    khy::ClothEdits e;
    khy::ClothTune t;
    t.fabric = khy::clothFabric("silk");
    t.fabric.bend = 321.5f;
    t.fabric.iterations = 9;
    t.fabric.weave = 3;
    t.fabric.color = glm::vec3(0.1f, 0.2f, 0.3f);
    t.fabric.sheenColor = glm::vec3(0.9f, 0.8f, 0.7f);
    t.gravity = 0.5f;
    t.wind = 0.25f;
    t.backStop = 0.004f;
    e.cloths["cape"] = t;
    e.cloths["wool blanket"] = khy::ClothTune{};
    khy::ClothEdits back;
    std::string why;
    ASSERT_TRUE(back.fromJson(e.toJson(), &why)) << why;
    ASSERT_EQ(back.cloths.size(), 2u);
    EXPECT_TRUE(back.cloths.at("cape") == t);
    EXPECT_TRUE(back.cloths.at("wool blanket") == khy::ClothTune{});
}

TEST(ClothEdits, AFileFromBeforeAFieldKeepsThePresetsValue) {
    khy::ClothEdits e;
    ASSERT_TRUE(e.fromJson(R"({"cloths": {"sheet": {"fabric": {"name": "denim", "bend": 3}, "wind": 0}}})"));
    const khy::ClothTune& t = e.cloths.at("sheet");
    EXPECT_EQ(t.fabric.name, "denim");
    EXPECT_FLOAT_EQ(t.fabric.bend, 3.0f);
    EXPECT_FLOAT_EQ(t.fabric.density, khy::clothFabric("denim").density); // not in the file: the preset's
    EXPECT_FLOAT_EQ(t.wind, 0.0f);
    EXPECT_FLOAT_EQ(t.gravity, 1.0f);
    EXPECT_FALSE(e.fromJson("[1, 2]"));
    EXPECT_FALSE(e.fromJson("not json"));
}

TEST(ClothEdits, SavedAndLoadedThroughAFileAndAMissingFileIsNoEdits) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_cloth_edits_test";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = khy::ClothEdits::fileIn(dir);
    std::filesystem::remove(file);
    khy::ClothEdits none;
    none.cloths["x"] = khy::ClothTune{};
    ASSERT_TRUE(none.load(file));
    EXPECT_TRUE(none.cloths.empty());
    khy::ClothEdits e;
    e.cloths["curtain left"].fabric = khy::clothFabric("linen");
    std::string why;
    ASSERT_TRUE(e.save(file, &why)) << why;
    khy::ClothEdits back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    EXPECT_EQ(back.cloths.at("curtain left").fabric.name, "linen");
    std::filesystem::remove_all(dir);
}

TEST(ClothEdits, ApplyFindsTheClothByNameOnly) {
    khy::ClothEdits e;
    khy::ClothTune t;
    t.fabric = khy::clothFabric("leather");
    t.gravity = 0.3f;
    e.cloths["cape"] = t;
    khy::ClothDesc cape;
    cape.name = "cape";
    EXPECT_TRUE(e.apply(cape));
    EXPECT_EQ(cape.fabric.name, "leather");
    EXPECT_FLOAT_EQ(cape.gravity, 0.3f);
    khy::ClothDesc other, unnamed;
    other.name = "flag";
    EXPECT_FALSE(e.apply(other));
    EXPECT_FALSE(e.apply(unnamed));
    EXPECT_EQ(other.fabric.name, "cotton");
}

TEST(ClothEdits, CopyAsCppHasOnlyWhatDiffersFromThePreset) {
    khy::ClothTune t;
    t.fabric = khy::clothFabric("wool");
    EXPECT_EQ(khy::clothTuneCpp(t), "d.fabric = khy::clothFabric(\"wool\");\n");
    t.fabric.bend = 77.0f; // wool's own is 12
    t.wind = 0.0f;
    const std::string cpp = khy::clothTuneCpp(t, "cape");
    EXPECT_NE(cpp.find("cape.fabric.bend = 77.0f;"), std::string::npos) << cpp;
    EXPECT_NE(cpp.find("cape.wind = 0.0f;"), std::string::npos) << cpp;
    EXPECT_EQ(cpp.find("density"), std::string::npos) << cpp;
    EXPECT_EQ(cpp.find("gravity"), std::string::npos) << cpp;
}

// A live change of stiffness doesn't send the cloth back to its rest pose:
// it goes on from where it hung, under the same id, with the new fabric.
TEST(ClothEdits, ARetuneKeepsTheClothWhereItIs) {
    khy::RigidWorld w(single());
    const auto id = w.addCloth(hangingBanner("banner"));
    run(w, 1.5f);
    std::vector<glm::vec3> before, after;
    ASSERT_TRUE(w.clothPositions(id, before));
    const khy::ClothDesc* made = w.clothDesc(id);
    ASSERT_NE(made, nullptr);
    const float hung = before[khy::clothGridIndex(made->mesh, 5, 9)].y;
    EXPECT_LT(hung, 1.5f); // it swung down from the flat start at y = 2
    khy::ClothDesc next = *w.clothDesc(id);
    next.fabric = khy::clothFabric("denim");
    next.fabric.color = glm::vec3(0.2f, 0.3f, 0.6f);
    ASSERT_TRUE(w.retuneCloth(id, next));
    ASSERT_TRUE(w.clothPositions(id, after));
    ASSERT_EQ(after.size(), before.size());
    float most = 0.0f;
    for (size_t i = 0; i < after.size(); ++i) most = std::max(most, glm::length(after[i] - before[i]));
    EXPECT_LT(most, 0.03f); // where it was (drawn positions lift off corners by millimetres at most)
    ASSERT_NE(w.clothDesc(id), nullptr);
    EXPECT_EQ(w.clothDesc(id)->fabric.name, "denim");
    EXPECT_EQ(w.clothIds(), std::vector<khy::RigidWorld::ClothId>{ id });
    run(w, 1.0f); // and it goes on hanging, not falling or exploding
    ASSERT_TRUE(w.clothPositions(id, after));
    for (const glm::vec3& p : after) {
        EXPECT_GT(p.y, 0.5f);
        EXPECT_LT(p.y, 2.1f);
    }
    khy::ClothDesc wrong = next;
    wrong.mesh = khy::clothGrid(glm::vec3(0), 1.0f, 1.0f, 4, 4);
    EXPECT_FALSE(w.retuneCloth(id, wrong)); // another mesh: not a retune
    EXPECT_FALSE(w.retuneCloth(id + 100, next));
}

// The panel's Clipping column: vertices inside a solid. A sheet made through
// the middle of a box, before any step pushes it out, has exactly the 3 x 3
// vertices that are inside it.
TEST(ClothEdits, InsideSolidsCountsTheVerticesInABox) {
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc box;
    box.motion = khy::RigidWorld::Motion::Static;
    box.halfExtents = glm::vec3(0.3f);
    box.position = glm::vec3(0.0f, 0.3f, 0.0f);
    w.add(box);
    khy::ClothDesc d;
    d.name = "through the box";
    d.mesh = khy::clothGrid(glm::vec3(0, 0.3f, 0), 1.2f, 1.2f, 7, 7, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1)); // 0.2 m apart
    const auto id = w.addCloth(d);
    std::vector<uint32_t> inside;
    EXPECT_EQ(w.clothInsideSolids(id, &inside), 9u);
    ASSERT_EQ(inside.size(), 9u);
    for (const uint32_t v : inside) {
        const glm::vec3 p = d.mesh.positions[v];
        EXPECT_LT(std::max(std::abs(p.x), std::abs(p.z)), 0.3f);
    }
    // Cloth isn't a solid: a second sheet on the first counts nothing.
    khy::ClothDesc top;
    top.mesh = khy::clothGrid(glm::vec3(0, 2.0f, 0), 0.5f, 0.5f, 4, 4, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    EXPECT_EQ(w.clothInsideSolids(w.addCloth(top)), 0u);
    EXPECT_EQ(w.clothInsideSolids(9999), 0u);
}

// Saved edits reach a cloth as the game adds it, by its name.
TEST(ClothEdits, AddClothLaysTheProjectsEditsOverANamedCloth) {
    NoEdits restore;
    auto e = std::make_shared<khy::ClothEdits>();
    khy::ClothTune t;
    t.fabric = khy::clothFabric("silk");
    t.wind = 0.0f;
    e->cloths["banner"] = t;
    khy::watch::setClothEdits(e);
    khy::RigidWorld w(single());
    const auto named = w.addCloth(hangingBanner("banner"));
    const auto other = w.addCloth(hangingBanner("flag"));
    ASSERT_NE(w.clothDesc(named), nullptr);
    EXPECT_EQ(w.clothDesc(named)->fabric.name, "silk");
    EXPECT_FLOAT_EQ(w.clothDesc(named)->wind, 0.0f);
    EXPECT_EQ(w.clothDesc(other)->fabric.name, "cotton");
}

// The worlds the panel lists: added by name, gone when the world goes.
TEST(ClothEdits, AWorldLeavesTheListWhenItGoes) {
    const size_t before = khy::watch::worlds().size();
    {
        khy::RigidWorld w(single());
        khy::watch::add("test world", w);
        khy::watch::add("renamed", w); // the same world again: renamed, not twice
        ASSERT_EQ(khy::watch::worlds().size(), before + 1);
        EXPECT_EQ(khy::watch::worlds().back().name, "renamed");
    }
    EXPECT_EQ(khy::watch::worlds().size(), before);
}
