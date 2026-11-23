// The shared materials (kke/MaterialLibrary.h, task 220): built in, read from data, used by structures and Lua.
#include "kke/MaterialLibrary.h"
#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace kke;

TEST(MaterialLibrary, EveryMaterialOfTheRangeIsBuiltIn) {
    MaterialLibrary lib;
    const auto names = lib.names();
    for (const char* id : { "stone", "concrete", "brick", "wood", "steel", "glass", "aluminium", "car_glass", "tempered_glass", "ice", "kevlar", "adamantium" })
        EXPECT_TRUE(lib.has(id)) << id;
    EXPECT_EQ(names.front(), "stone"); // the built-in order
    const MaterialInfo* steel = lib.find("steel");
    ASSERT_NE(steel, nullptr);
    EXPECT_FLOAT_EQ(steel->density, 7850.0f);
    EXPECT_EQ(steel->breaks, BreakStyle::Bend);
    EXPECT_EQ(steel->label, "Steel");
    EXPECT_TRUE(lib.find("adamantium")->indestructible());
    EXPECT_FALSE(lib.find("glass")->indestructible());
    EXPECT_EQ(lib.find("wood")->breaks, BreakStyle::Splinter);
    EXPECT_EQ(lib.find("tempered_glass")->breaks, BreakStyle::Burst);
    EXPECT_EQ(lib.find("car_glass")->breaks, BreakStyle::Crack);
    EXPECT_EQ(lib.find("brick")->sign(), "Brick: 1900 kg/m3. Crumbles brick by brick; the mortar gives first.");
    EXPECT_EQ(lib.find("cheese"), nullptr);
    // Every built-in material says what it is and how it sounds.
    for (const std::string& id : names) {
        const MaterialInfo& m = *lib.find(id);
        EXPECT_FALSE(m.about.empty()) << id;
        EXPECT_FALSE(m.sound.empty()) << id;
    }
}

TEST(MaterialLibrary, StructuresKeepTheirNumbers) {
    // The six structure materials from before the library, unchanged (name, density, hit strength, MPa x3, GPa).
    struct Old {
        const char* name;
        float density, strength, compression, tension, shear, young;
        ImpactPatternKind pattern;
    };
    const Old old[] = {
        { "stone", 2500, 1500, 20, 1, 2, 50, ImpactPatternKind::Shards },     { "concrete", 2400, 1200, 25, 1.2f, 2.5f, 30, ImpactPatternKind::Shards },
        { "brick", 1900, 900, 10, 0.4f, 0.8f, 15, ImpactPatternKind::Shards }, { "wood", 600, 400, 10, 20, 1.5f, 11, ImpactPatternKind::Splinters },
        { "steel", 7850, 1e9f, 250, 250, 150, 200, ImpactPatternKind::Shards }, { "glass", 2500, 120, 50, 3, 3, 70, ImpactPatternKind::Web },
    };
    for (const Old& o : old) {
        RigidFracture::Material m;
        ASSERT_TRUE(structureMaterial(o.name, m)) << o.name;
        EXPECT_EQ(m.name, o.name);
        EXPECT_FLOAT_EQ(m.density, o.density) << o.name;
        EXPECT_FLOAT_EQ(m.strength, o.strength) << o.name;
        EXPECT_FLOAT_EQ(m.limits.compression, o.compression * 1e6f) << o.name;
        EXPECT_FLOAT_EQ(m.limits.tension, o.tension * 1e6f) << o.name;
        EXPECT_FLOAT_EQ(m.limits.shear, o.shear * 1e6f) << o.name;
        EXPECT_FLOAT_EQ(m.young, o.young * 1e9f) << o.name;
        EXPECT_EQ(m.pattern, o.pattern) << o.name;
    }
    RigidFracture::Material m;
    EXPECT_TRUE(structureMaterial("adamantium", m)); // the new ones build too
    EXPECT_FALSE(structureMaterial("cheese", m));
}

TEST(MaterialLibrary, GamesAddAndChangeMaterialsAsData) {
    MaterialLibrary lib;
    std::string error;
    // A match setting: the base is a tougher brick; and a new material that starts from steel.
    ASSERT_TRUE(lib.add(nlohmann::json::parse(R"({
        "brick": { "hit_strength": 9000 },
        "rusty_steel": { "like": "steel", "label": "Rusty steel", "hit_strength": 20000, "breaks": "tear", "color": [0.45, 0.25, 0.15] }
    })"), &error)) << error;
    EXPECT_FLOAT_EQ(lib.find("brick")->hitStrength, 9000.0f);
    EXPECT_FLOAT_EQ(lib.find("brick")->density, 1900.0f) << "fields left out keep the built-in value";
    const MaterialInfo* rusty = lib.find("rusty_steel");
    ASSERT_NE(rusty, nullptr);
    EXPECT_FLOAT_EQ(rusty->density, 7850.0f);
    EXPECT_EQ(rusty->breaks, BreakStyle::Tear);
    EXPECT_EQ(lib.names().back(), "rusty_steel");

    // Anything wrong: refused with the reason, and nothing from that file is added.
    const size_t before = lib.names().size();
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "fine": { "density": 500 }, "bad": { "density": -3 } })"), &error));
    EXPECT_NE(error.find("bad"), std::string::npos) << error;
    EXPECT_FALSE(lib.has("fine"));
    EXPECT_EQ(lib.names().size(), before);
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "x": { "breaks": "explodes" } })"), &error));
    EXPECT_NE(error.find("breaks"), std::string::npos) << error;
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "x": { "densty": 5 } })"), &error));
    EXPECT_NE(error.find("densty"), std::string::npos) << error;
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "Bad Id": { } })"), &error));
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "x": { "like": "cheese" } })"), &error));

    // A YAML file, and back to the built-in ones.
    const auto file = std::filesystem::temp_directory_path() / "kke_materials_test.yml";
    std::ofstream(file) << "foam:\n  label: Foam\n  density: 30\n  breaks: tear\n";
    ASSERT_TRUE(lib.load(file, &error)) << error;
    EXPECT_FLOAT_EQ(lib.find("foam")->density, 30.0f);
    std::filesystem::remove(file);
    lib.reset();
    EXPECT_FALSE(lib.has("foam"));
    EXPECT_FLOAT_EQ(lib.find("brick")->hitStrength, 900.0f);

    // What toJson writes reads back the same.
    MaterialLibrary again;
    nlohmann::json one;
    one["copy"] = MaterialLibrary::toJson(*lib.find("kevlar"));
    ASSERT_TRUE(again.add(one, &error)) << error;
    EXPECT_EQ(MaterialLibrary::toJson(*again.find("copy")), MaterialLibrary::toJson(*lib.find("kevlar")));
}

TEST(MaterialLibrary, CellsOfAWallAreNotAllAlikeStrong) {
    std::vector<RigidFracture::Material> mats(1);
    ASSERT_TRUE(structureMaterial("brick", mats[0]));
    StructurePart wall;
    wall.centre = glm::vec3(0.0f, 1.0f, 0.0f);
    wall.size = glm::vec3(3.0f, 2.0f, 0.3f);
    wall.chunk = 0.3f;
    StructureOptions so;
    const RigidFracture a = makeStructure({ wall }, mats, so);
    const RigidFracture b = makeStructure({ wall }, mats, so);
    ASSERT_GT(a.bonds.size(), 10u);
    float lo = 1e30f, hi = 0.0f;
    std::set<float> kinds;
    for (size_t i = 0; i < a.bonds.size(); ++i) {
        lo = std::min(lo, a.bonds[i].health);
        hi = std::max(hi, a.bonds[i].health);
        kinds.insert(a.bonds[i].health);
        EXPECT_FLOAT_EQ(a.bonds[i].health, b.bonds[i].health) << "the same wall the same way every time";
    }
    const float spread = MaterialLibrary::shared().find("brick")->cellSpread;
    EXPECT_GE(lo, 900.0f * (1.0f - spread) - 1e-3f);
    EXPECT_LE(hi, 900.0f * (1.0f + spread) + 1e-3f);
    EXPECT_GT(hi - lo, 900.0f * spread * 0.5f) << "some bonds are weaker than others";
    EXPECT_GT(kinds.size(), a.bonds.size() / 2);

    mats[0].cellSpread = 0.0f; // and none at all
    for (const RigidFracture::Bond& bond : makeStructure({ wall }, mats, so).bonds) EXPECT_FLOAT_EQ(bond.health, 900.0f);
}

TEST(MaterialLibrary, LuaReadsAndDefinesMaterials) {
    RigidWorld w;
    ScriptBreakables sb(w);
    ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(R"(
        local steel = materials.get("steel")
        assert(steel.density == 7850 and steel.breaks == "bend" and steel.label == "Steel")
        assert(steel.sign:find("Steel: 7850 kg/m3") == 1)
        assert(materials.get("adamantium").indestructible)
        assert(materials.get("cheese") == nil)
        local seen = {}
        for _, id in ipairs(materials.names()) do seen[id] = true end
        assert(seen.brick and seen.kevlar)
        assert(materials.define{ lua_wood = { like = "wood", label = "Oak", density = 750 } })
        local ok, why = materials.define{ broken = { breaks = "melts" } }
        assert(ok == nil and why:find("breaks"))
        oak = breakable.structure{ parts = { { pos = Vec(0, 0.5, 0), size = Vec(1, 1, 0.2), material = "lua_wood" } } }
        assert(oak)
    )", "level.lua")) << err();
    EXPECT_FLOAT_EQ(MaterialLibrary::shared().find("lua_wood")->density, 750.0f);
    MaterialLibrary::shared().reset(); // the other tests see the built-in ones
}

namespace {

// A 1.6 m pane of a material, standing on the ground, hit by a 20 kg ball at 12 m/s; returns the bonds broken.
size_t paneHit(const char* material, size_t* bonds) {
    RigidWorld::Settings settings;
    settings.threads = 0;
    RigidWorld w(settings);
    RigidWorld::BodyDesc g;
    g.shape = RigidWorld::Shape::Box;
    g.motion = RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    RigidBreakables rb(w);
    std::vector<RigidFracture::Material> mats(1);
    structureMaterial(material, mats[0]);
    StructurePart p;
    p.centre = glm::vec3(0.0f, 1.0f, 0.0f);
    p.size = glm::vec3(1.6f, 2.0f, 0.06f);
    p.chunk = 0.15f;
    StructureOptions so;
    so.cell = 0.03f;
    RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.0f;
    const uint32_t id = rb.add(makeStructure({ p }, mats, so), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    RigidWorld::BodyDesc b;
    b.shape = RigidWorld::Shape::Sphere;
    b.radius = 0.2f;
    b.mass = 20.0f;
    b.position = glm::vec3(0.0f, 1.0f, 1.0f);
    b.velocity = glm::vec3(0.0f, 0.0f, -12.0f);
    w.add(b);
    for (int i = 0; i < 30; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    *bonds = rb.fracture(id)->bonds.size();
    return rb.fracture(id)->brokenCount();
}

} // namespace

TEST(MaterialLibrary, TemperedGlassBurstsAllAtOncePlainGlassBreaksWhereHit) {
    RigidFracture::Material m;
    ASSERT_TRUE(structureMaterial("tempered_glass", m));
    EXPECT_TRUE(m.burst);
    ASSERT_TRUE(structureMaterial("glass", m));
    EXPECT_FALSE(m.burst);
    size_t plainBonds = 0, temperedBonds = 0;
    const size_t plain = paneHit("glass", &plainBonds);
    const size_t tempered = paneHit("tempered_glass", &temperedBonds);
    std::printf("[ burst ] glass %zu of %zu bonds broken, tempered glass %zu of %zu\n", plain, plainBonds, tempered, temperedBonds);
    EXPECT_GT(plain, 0u);
    EXPECT_LT(plain, plainBonds) << "plain glass keeps what the ball missed";
    EXPECT_EQ(tempered, temperedBonds) << "tempered glass lets go of every piece";
    size_t steelBonds = 0;
    EXPECT_EQ(paneHit("adamantium", &steelBonds), 0u) << "adamantium never breaks";
}
