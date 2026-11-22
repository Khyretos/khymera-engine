// The editor's Hair panel underneath (kke/HairEdits.h, RigidWorld's tool
// calls): saved tunes by name, the C++ it copies, a live retune that keeps
// the strands where they are.
#include "kke/HairEdits.h"
#include "kke/LiveWatch.h"
#include "kke/RigidWorld.h"
#include "kke/RuntimeFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

kke::RigidWorld::Settings single() {
    kke::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void run(kke::RigidWorld& w, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) w.step(1.0f / 60.0f);
}

kke::HairDesc hairOnAHead(const std::string& name) {
    kke::HairDesc d;
    d.name = name;
    d.style = kke::hairStyle("long");
    kke::hairScalp(d, glm::vec3(0.0f, 1.62f, 0.0f), 0.1f, 40);
    return d;
}

// Every test leaves the project's hair edits as it found them: none.
struct NoEdits {
    ~NoEdits() { kke::watch::setHairEdits(nullptr); }
};

} // namespace

TEST(HairEdits, ATuneGoesToJsonAndBackWhole) {
    kke::HairEdits e;
    kke::HairTune t;
    t.stretch = 0.5f;
    t.bend = 17.5f;
    t.iterations = 9;
    t.hold = 0.4f;
    t.volume = 0.3f;
    t.cohesion = 0.2f;
    t.wind = 0.25f;
    e.hairs["afro"] = t;
    e.hairs["plain"] = kke::HairTune{};
    kke::HairEdits back;
    std::string why;
    ASSERT_TRUE(back.fromJson(e.toJson(), &why)) << why;
    ASSERT_EQ(back.hairs.size(), 2u);
    EXPECT_TRUE(back.hairs.at("afro") == t);
    EXPECT_TRUE(back.hairs.at("plain") == kke::HairTune{});
}

TEST(HairEdits, AFileFromBeforeAFieldKeepsTheDefault) {
    kke::HairEdits e;
    ASSERT_TRUE(e.fromJson(R"({"hairs": {"bob": {"bend": 3, "wind": 0}}})"));
    const kke::HairTune& t = e.hairs.at("bob");
    EXPECT_FLOAT_EQ(t.bend, 3.0f);
    EXPECT_FLOAT_EQ(t.wind, 0.0f);
    EXPECT_FLOAT_EQ(t.damping, kke::HairTune{}.damping); // not in the file: the default
    EXPECT_FALSE(e.fromJson("[1, 2]"));
    EXPECT_FALSE(e.fromJson("not json"));
}

TEST(HairEdits, SavedAndLoadedThroughAFileAndAMissingFileIsNoEdits) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_hair_edits_test";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = kke::HairEdits::fileIn(dir);
    std::filesystem::remove(file);
    kke::HairEdits none;
    none.hairs["x"] = kke::HairTune{};
    ASSERT_TRUE(none.load(file));
    EXPECT_TRUE(none.hairs.empty());
    kke::HairEdits e;
    e.hairs["ponytail"].bend = 33.0f;
    std::string why;
    ASSERT_TRUE(e.save(file, &why)) << why;
    kke::HairEdits back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    EXPECT_FLOAT_EQ(back.hairs.at("ponytail").bend, 33.0f);
    std::filesystem::remove_all(dir);
}

TEST(HairEdits, ApplyFindsTheHairByNameOnly) {
    kke::HairEdits e;
    kke::HairTune t;
    t.bend = 55.0f;
    t.wind = 0.3f;
    e.hairs["afro"] = t;
    kke::HairDesc afro = hairOnAHead("afro");
    EXPECT_TRUE(e.apply(afro));
    EXPECT_FLOAT_EQ(afro.style.bend, 55.0f);
    EXPECT_FLOAT_EQ(afro.wind, 0.3f);
    kke::HairDesc other = hairOnAHead("fade"), unnamed = hairOnAHead("");
    const float was = other.style.bend;
    EXPECT_FALSE(e.apply(other));
    EXPECT_FALSE(e.apply(unnamed));
    EXPECT_FLOAT_EQ(other.style.bend, was);
}

TEST(HairEdits, CopyAsCppHasOnlyWhatDiffersFromTheDefaults) {
    kke::HairTune t;
    EXPECT_NE(kke::hairTuneCpp(t).find("nothing to set"), std::string::npos);
    t.bend = 77.0f;
    t.wind = 0.0f;
    const std::string cpp = kke::hairTuneCpp(t, "hair");
    EXPECT_NE(cpp.find("hair.style.bend = 77.0f;"), std::string::npos) << cpp;
    EXPECT_NE(cpp.find("hair.wind = 0.0f;"), std::string::npos) << cpp;
    EXPECT_EQ(cpp.find("damping"), std::string::npos) << cpp;
}

TEST(HairEdits, AHairAddedWithAnEditedNameGetsTheTune) {
    NoEdits cleanup;
    auto edits = std::make_shared<kke::HairEdits>();
    edits->hairs["afro"].bend = 61.0f;
    kke::watch::setHairEdits(edits);
    kke::RigidWorld w(single());
    const auto id = w.addHair(hairOnAHead("afro"));
    const auto plain = w.addHair(hairOnAHead("other"));
    ASSERT_NE(id, 0u);
    EXPECT_FLOAT_EQ(w.hairDesc(id)->style.bend, 61.0f);
    EXPECT_NE(w.hairDesc(plain)->style.bend, 61.0f);
}

TEST(HairEdits, TheWorldListsItsHairInOrderWithTheirDescriptions) {
    kke::RigidWorld w(single());
    EXPECT_TRUE(w.hairIds().empty());
    EXPECT_EQ(w.hairDesc(7), nullptr);
    const auto a = w.addHair(hairOnAHead("first"));
    const auto b = w.addHair(hairOnAHead("second"));
    ASSERT_EQ(w.hairIds().size(), 2u);
    EXPECT_EQ(w.hairIds()[0], a);
    EXPECT_EQ(w.hairIds()[1], b);
    EXPECT_EQ(w.hairDesc(b)->name, "second");
    w.removeHair(a);
    ASSERT_EQ(w.hairIds().size(), 1u);
    EXPECT_EQ(w.hairDesc(a), nullptr);
}

// A live change of stiffness doesn't send the hair back to its rest pose.
TEST(HairEdits, ARetuneKeepsTheStrandsWhereTheyAre) {
    kke::RigidWorld w(single());
    const kke::HairDesc d = hairOnAHead("long");
    const auto id = w.addHair(d);
    run(w, 1.5f);
    std::vector<glm::vec3> before, after;
    ASSERT_TRUE(w.hairPositions(id, before));
    kke::HairDesc next = *w.hairDesc(id);
    next.style.bend = 40.0f;
    ASSERT_TRUE(w.retuneHair(id, next));
    ASSERT_TRUE(w.hairPositions(id, after));
    ASSERT_EQ(before.size(), after.size());
    float worst = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) worst = std::max(worst, glm::length(before[i] - after[i]));
    EXPECT_LT(worst, 0.01f);
    EXPECT_FLOAT_EQ(w.hairDesc(id)->style.bend, 40.0f);
    EXPECT_EQ(w.hairIds().size(), 1u);
    run(w, 0.5f); // and it goes on
    EXPECT_TRUE(w.hairPositions(id, after));
}

TEST(HairEdits, ARetuneRefusesADifferentNumberOfStrandsOrAnUnknownHair) {
    kke::RigidWorld w(single());
    const auto id = w.addHair(hairOnAHead("long"));
    kke::HairDesc fewer = hairOnAHead("long");
    fewer.roots.pop_back();
    fewer.directions.pop_back();
    EXPECT_FALSE(w.retuneHair(id, fewer));
    kke::HairDesc longer = hairOnAHead("long");
    longer.style.segments += 3;
    EXPECT_FALSE(w.retuneHair(id, longer));
    EXPECT_FALSE(w.retuneHair(id + 99, hairOnAHead("long")));
    EXPECT_EQ(w.hairIds().size(), 1u);
}

// Where the editor keeps a game's edits when it has no scripts: the project's own folder.
TEST(HairEdits, TheProjectFolderIsTheOneTheProjectWasOpenedFrom) {
    const char* was = std::getenv("KKE_PROJECT_DIR");
    const std::string saved = was ? was : "";
    kke::setEnvironment("KKE_PROJECT_DIR", "/some/project");
    EXPECT_EQ(kke::currentProjectFolder(), std::filesystem::path("/some/project"));
    kke::setEnvironment("KKE_PROJECT_DIR", saved);
}
