// The shared materials (khy/MaterialLibrary.h, task 220): built in, read from data, used by structures and Lua.
#include "TestEnv.h"
#include "khy/MaterialLibrary.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"
#include "khy/Index.h"

#include <cmath>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace khy;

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
    // Steel no longer only holds: a big enough hit bends it (task 27), a bond between two pieces of it has its bend strength for health.
    RigidFracture::Material m;
    ASSERT_TRUE(structureMaterial("steel", m));
    EXPECT_FLOAT_EQ(m.bend, 15000.0f);
    ASSERT_TRUE(structureMaterial("stone", m));
    EXPECT_EQ(m.bend, 0.0f);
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
    const auto file = khy_test::tempRoot() / "khy_materials_test.yml";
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

// G542 (Kees 10 Dec: "it feels very plastic-y how it breaks. It should break like actual concrete"): concrete, stone,
// brick and wood rubble grips, thuds down and stops tumbling as its material says; a material that says nothing (plastic)
// keeps the breakable's own friction and bounce, as before.
TEST(MaterialLibrary, RubbleMovesAsItsMaterialSays) {
    MaterialLibrary lib;
    const MaterialInfo concrete = *lib.find("concrete");
    EXPECT_GE(concrete.rubbleFriction, 0.8f);
    EXPECT_GE(concrete.rubbleBounce, 0.0f);
    EXPECT_LE(concrete.rubbleBounce, 0.05f);
    EXPECT_GT(concrete.rubbleSpinLoss, 0.05f) << "more than the automatic spin loss";
    EXPECT_FLOAT_EQ(concrete.rubbleWeight, 1.0f) << "the game's own piece gravity stays as it is";
    for (const char* heavy : { "stone", "brick", "wood" }) EXPECT_GE(lib.find(heavy)->rubbleFriction, 0.0f) << heavy;
    EXPECT_LT(lib.find("plastic")->rubbleBounce, 0.0f) << "plastic says nothing: the breakable's own";
    std::string error;
    EXPECT_FALSE(lib.add(nlohmann::json::parse(R"({ "x": { "rubble_bounce": 2 } })"), &error));
    EXPECT_NE(error.find("rubble_bounce"), std::string::npos) << error;
    ASSERT_TRUE(lib.add(nlohmann::json::parse(R"({ "heavy": { "like": "concrete", "rubble_weight": 1.5 } })"), &error)) << error;
    EXPECT_FLOAT_EQ(lib.find("heavy")->rubbleWeight, 1.5f);
    EXPECT_FLOAT_EQ(lib.find("heavy")->rubbleFriction, concrete.rubbleFriction) << "like = concrete keeps its rubble";
    RigidFracture::Material m;
    ASSERT_TRUE(structureMaterial(concrete, m));
    EXPECT_FLOAT_EQ(m.friction, concrete.rubbleFriction);
    EXPECT_FLOAT_EQ(m.restitution, concrete.rubbleBounce);
    EXPECT_FLOAT_EQ(m.spinLoss, concrete.rubbleSpinLoss);
    EXPECT_FLOAT_EQ(m.weight, 1.0f);

    // The bodies: a concrete wall's has concrete's friction and bounce, the same wall of plastic the breakable's own.
    RigidWorld w;
    float x = 0.0f;
    for (const char* name : { "concrete", "plastic" }) {
        std::vector<RigidFracture::Material> mats(1);
        ASSERT_TRUE(structureMaterial(*lib.find(name), mats[0])) << name;
        StructurePart wall;
        wall.centre = glm::vec3(0.0f, 0.5f, 0.0f);
        wall.size = glm::vec3(1.0f, 1.0f, 0.2f);
        wall.chunk = 0.5f;
        RigidBreakables br(w);
        RigidBreakables::Options o;
        o.friction = 0.6f;
        o.restitution = 0.1f;
        const auto id = br.add(makeStructure({ wall }, mats, StructureOptions{}), glm::vec3(x, 0.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
        x += 5.0f;
        ASSERT_NE(id, 0u) << name;
        const RigidWorld::Surface s = w.surface(br.bodyOf(id, 0));
        const bool rubble = std::string(name) == "concrete";
        EXPECT_NEAR(s.friction, rubble ? concrete.rubbleFriction : 0.6f, 1e-4f) << name;
        EXPECT_NEAR(s.restitution, rubble ? concrete.rubbleBounce : 0.1f, 1e-4f) << name;
    }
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

TEST(MaterialLibrary, WoodSplitsAlongItsGrainIntoLongPieces) {
    const MaterialInfo* wood = MaterialLibrary::shared().find("wood");
    ASSERT_NE(wood, nullptr);
    EXPECT_GT(wood->grain, 1.0f);
    std::vector<RigidFracture::Material> mats(1);
    ASSERT_TRUE(structureMaterial("wood", mats[0]));
    StructurePart p;
    p.size = glm::vec3(1.2f, 2.0f, 0.2f);
    p.chunk = 0.15f;
    p.grainAxis = 1; // planks standing up
    StructureOptions so;
    so.exact = true;
    so.maxPiecesPerPart = 160;
    auto lengthRatio = [&](const RigidFracture& f) {
        double sum = 0.0;
        for (const RigidFracture::Chunk& c : f.chunks) {
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& q : c.hull) {
                lo = glm::min(lo, q);
                hi = glm::max(hi, q);
            }
            sum += double((hi.y - lo.y) / std::max(hi.x - lo.x, 1e-4f));
        }
        return sum / double(std::max<size_t>(f.chunks.size(), 1));
    };
    const RigidFracture grained = makeStructure({ p }, mats, so);
    mats[0].grain = 1.0f;
    const RigidFracture plain = makeStructure({ p }, mats, so);
    const double rg = lengthRatio(grained), rp = lengthRatio(plain);
    std::printf("[ grain ] pieces %zu, tall/wide %.2f with grain, %.2f without\n", grained.chunks.size(), rg, rp);
    EXPECT_GT(rg, 2.0 * rp) << "wood's pieces are long along the grain";
    // A bond joining splinters end to end takes more than one joining them side by side.
    float along = 0.0f, across = 1e30f;
    for (const RigidFracture::Bond& b : grained.bonds) {
        const float ny = std::fabs(glm::normalize(b.normal).y);
        if (ny > 0.9f) along = std::max(along, b.health);
        if (ny < 0.1f) across = std::min(across, b.health);
    }
    EXPECT_GT(along, 2.0f * across);
}

namespace {

// A 1.6 x 2 m pane of glass in a steel frame (two posts in the ground, a beam on top) hit by a 30 kg ball at 16 m/s;
// returns how many of its pieces are more than half a metre from where they were 3 s later, and the joints the world holds.
size_t framedPaneFallen(const char* material, size_t* joints, size_t* pieces) {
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
    std::vector<RigidFracture::Material> mats(2);
    structureMaterial(material, mats[0]);
    structureMaterial("steel", mats[1]);
    std::vector<StructurePart> parts(4);
    parts[0].centre = glm::vec3(0.0f, 1.0f, 0.0f);
    parts[0].size = glm::vec3(1.6f, 2.0f, 0.06f);
    parts[0].chunk = 0.2f;
    for (int s = 0; s < 2; ++s) {
        parts[khy::toIndex(1 + s)].centre = glm::vec3((s ? 1.0f : -1.0f) * 0.88f, 1.0f, 0.0f);
        parts[khy::toIndex(1 + s)].size = glm::vec3(0.16f, 2.0f, 0.16f);
        parts[khy::toIndex(1 + s)].material = 1;
        parts[khy::toIndex(1 + s)].anchor = true;
    }
    parts[3].centre = glm::vec3(0.0f, 2.08f, 0.0f);
    parts[3].size = glm::vec3(1.92f, 0.16f, 0.16f);
    parts[3].material = 1;
    StructureOptions so;
    so.exact = true;
    so.maxPiecesPerPart = 160;
    RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = -1.0f;
    o.armAfterSeconds = 0.0f;
    const uint32_t id = rb.add(makeStructure(parts, mats, so), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    RigidWorld::BodyDesc b;
    b.shape = RigidWorld::Shape::Sphere;
    b.radius = 0.2f;
    b.mass = 30.0f;
    b.position = glm::vec3(0.0f, 1.0f, 1.0f);
    b.velocity = glm::vec3(0.0f, 0.0f, -16.0f);
    w.add(b);
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    const RigidFracture& f = *rb.fracture(id);
    size_t fallen = 0;
    *pieces = 0;
    for (uint32_t c = 0; c < f.chunks.size(); ++c) {
        if (f.chunks[c].material != 0) continue;
        ++*pieces;
        if (!rb.chunkPresent(id, c)) continue;
        const glm::vec3 at = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f.chunks[c].centre, 1.0f));
        if (glm::length(at - f.chunks[c].centre) > 0.5f) ++fallen;
    }
    *joints = w.jointCount();
    return fallen;
}

} // namespace

TEST(MaterialLibrary, LaminatedGlassHangsTogetherPlainGlassFallsOut) {
    RigidFracture::Material m;
    ASSERT_TRUE(structureMaterial("car_glass", m));
    EXPECT_TRUE(m.laminated);
    size_t plainJoints = 0, carJoints = 0, plainPieces = 0, carPieces = 0;
    const size_t plain = framedPaneFallen("glass", &plainJoints, &plainPieces);
    const size_t car = framedPaneFallen("car_glass", &carJoints, &carPieces);
    std::printf("[ laminated ] glass: %zu of %zu pieces fell out; car glass: %zu of %zu, %zu joints\n", plain, plainPieces, car, carPieces,
                carJoints);
    EXPECT_EQ(plainJoints, 0u);
    EXPECT_GT(carJoints, 0u) << "the film holds the broken pieces together";
    EXPECT_GT(plain, 0u) << "plain glass falls out of the frame where the ball went through";
    EXPECT_LT(car * 3, plain) << "laminated glass mostly hangs in the frame";
}

TEST(MaterialLibrary, SteelAndAluminiumDentKevlarLessStoneNot) {
    const MaterialLibrary& lib = MaterialLibrary::shared();
    const MaterialInfo& steel = *lib.find("steel");
    const MaterialInfo& alu = *lib.find("aluminium");
    const MaterialInfo& stone = *lib.find("stone");
    const float e = 7260.0f; // a 30 kg ball at 22 m/s
    EXPECT_NEAR(steel.dentDepth(e), 0.06f, 0.005f);
    EXPECT_GT(alu.dentDepth(1000.0f), 2.0f * steel.dentDepth(1000.0f)) << "aluminium is about a third as stiff";
    EXPECT_LE(alu.dentDepth(1.0e7f), alu.dent);
    EXPECT_EQ(stone.dentDepth(e), 0.0f);
    EXPECT_GT(lib.find("kevlar")->dent, 0.0f);
}

// The editor's "Made of" section (task 220): what a body is made of, and live edits to a material.
TEST(MaterialLibrary, BodiesSayWhatTheyAreMadeOfAndEditsAreLive) {
    MaterialLibrary lib;
    EXPECT_EQ(lib.madeOf(7), "") << "nothing known yet";
    lib.setBodyLookup([](uint32_t body) { return body == 7 ? std::string("brick") : std::string(); });
    EXPECT_EQ(lib.madeOf(7), "brick");
    lib.tagBody(7, "steel");
    EXPECT_EQ(lib.madeOf(7), "steel") << "a tag wins over the game's lookup";
    lib.tagBody(7, "");
    EXPECT_EQ(lib.madeOf(7), "brick");
    lib.setBodyLookup({});
    EXPECT_EQ(lib.madeOf(7), "");

    MaterialInfo steel = *lib.find("steel");
    steel.density = 1234.0f;
    const size_t count = lib.names().size();
    lib.set(steel);
    EXPECT_EQ(lib.find("steel")->density, 1234.0f);
    EXPECT_EQ(lib.names().size(), count) << "replacing one adds none";
    MaterialInfo foam = steel;
    foam.id = "foam";
    lib.set(foam);
    EXPECT_TRUE(lib.has("foam"));
    EXPECT_EQ(lib.names().back(), "foam");
}

// Pictures on materials (material_looks.json, the editor's "Made of" section): kept through redefinitions.
TEST(MaterialLibrary, LooksAreLaidOverWhateverDefinesTheMaterial) {
    MaterialLibrary lib;
    std::string why;
    // A look for a material no script has made yet, and one for brick.
    ASSERT_TRUE(lib.addLooks({ { "house", { { "texture", "textures/paint.png" } } }, { "brick", { { "texture", "textures/brick.png" }, { "texture_size", 1.5 } } } }, &why))
        << why;
    EXPECT_EQ(lib.find("brick")->texture, "textures/brick.png");
    EXPECT_EQ(lib.find("brick")->textureSize, 1.5f);
    // A script redefines brick and makes variants: brick keeps the look, a coloured variant is painted its colour.
    ASSERT_TRUE(lib.add({ { "brick", { { "color", { 0.6, 0.6, 0.58 } } } } }, &why)) << why;
    EXPECT_EQ(lib.find("brick")->texture, "textures/brick.png");
    EXPECT_EQ(lib.find("brick")->textureTint, glm::vec3(1.0f)) << "a colour on brick itself doesn't paint its picture";
    ASSERT_TRUE(lib.add({ { "red", { { "like", "brick" }, { "color", { 1.0, 0.0, 0.0 } } } }, { "house", { { "like", "brick" } } } }, &why)) << why;
    EXPECT_EQ(lib.find("red")->texture, "textures/brick.png");
    EXPECT_EQ(lib.find("red")->textureTint, glm::vec3(1.0f, 0.0f, 0.0f));
    EXPECT_EQ(lib.find("house")->texture, "textures/paint.png");
    // Written out and read back.
    MaterialLibrary again;
    ASSERT_TRUE(again.addLooks(lib.looksJson(), &why)) << why;
    EXPECT_EQ(again.find("brick")->texture, "textures/brick.png");
    EXPECT_FALSE(lib.addLooks({ { "brick", { { "shine", 2 } } } }, &why));
    EXPECT_FALSE(why.empty());
}
