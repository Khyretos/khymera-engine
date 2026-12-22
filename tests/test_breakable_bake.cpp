// A baked wreck (G331, khy/BreakableBake.h): breakable.save keeps a broken structure and its crumbs as they lie, and
// breakable.load in a fresh world puts back every piece where it was, the same bonds broken, the joints still holding,
// all asleep; with a position the whole wreck moves there. KD: the meteorite house was simulated at every start.
#include "khy/Parse.h"
#include "khy/BreakableBake.h"
#include "khy/MaterialLibrary.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

// A wall on two posts with a beam on top and a board nailed to its face; cut where it is hit (fracture).
const char* kWall = R"(
        local parts = {}
        for _, x in ipairs({ -2, 2 }) do
          parts[#parts + 1] = { pos = Vec(x, 0.15, 0), size = Vec(0.3, 0.3, 0.3), material = "steel", chunk = 0, anchor = true }
          parts[#parts + 1] = { pos = Vec(x, 0.3 + 1.35, 0), size = Vec(0.3, 2.7, 0.3), material = "steel", chunk = 0.9 }
        end
        parts[#parts + 1] = { pos = Vec(0, 1.5, 0), size = Vec(3.7, 3.0, 0.3), material = "brick", chunk = 0.45 }
        parts[#parts + 1] = { pos = Vec(0, 3.125, 0), size = Vec(4.3, 0.25, 0.3), material = "steel", chunk = 2.0 }
        parts[#parts + 1] = { pos = Vec(1.2, 2.2, -0.2), size = Vec(1.0, 0.2, 0.1), material = "wood", chunk = 0, touching = true }
        wall = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false, fracture = true }
        nail = breakable.joint(wall, { type = "nail", a = 5, b = 7, pos = Vec(1.2, 2.2, -0.15), count = 4 })
)";

struct Scene {
    khy::RigidWorld w{ single() };
    khy::ScriptBreakables sb{ w };
    khy::ScriptVM vm;
    explicit Scene(const std::string& folder) {
        ground(w);
        sb.writeFolder = [folder] { return folder; };
        sb.readFolder = [folder] { return folder; };
        sb.bind(vm);
        vm.registerFunction("test", "out", [this](lua_State* L) {
            probed = lua_tonumber(L, 1);
            return 0;
        });
    }
    std::string err() { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    }
    // The value of a Lua expression in level.lua's globals (each script has its own).
    double probed = 0.0;
    double number(const char* expr) {
        probed = 0.0;
        EXPECT_TRUE(vm.runString(std::string("test.out(") + expr + ")", "level.lua")) << err();
        return probed;
    }
};

// What a breakable looks like now: where each piece is (gone pieces: nothing), its broken bonds and joints.
struct Pose {
    std::vector<glm::mat4> at;
    std::vector<uint8_t> present;
    size_t broken = 0, bodies = 0, joints = 0, chunks = 0;
};
Pose poseOf(const khy::RigidBreakables& rb, uint32_t id) {
    Pose p;
    const khy::RigidFracture* f = rb.fracture(id);
    if (!f) return p;
    p.chunks = f->chunks.size();
    p.broken = f->brokenCount();
    p.bodies = rb.bodyCount(id);
    p.joints = rb.joints(id).size();
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        p.present.push_back(rb.chunkPresent(id, c) ? 1 : 0);
        p.at.push_back(p.present.back() ? rb.chunkTransform(id, c) : glm::mat4(0.0f));
    }
    return p;
}
float farthest(const Pose& a, const Pose& b, const glm::vec3& shift = glm::vec3(0.0f)) {
    float most = 0.0f;
    for (size_t c = 0; c < a.at.size() && c < b.at.size(); ++c) {
        if (!a.present[c]) continue;
        for (const glm::vec3 corner : { glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f) }) {
            const glm::vec3 pa = glm::vec3(a.at[c] * glm::vec4(corner, 1.0f)) + shift;
            const glm::vec3 pb = glm::vec3(b.at[c] * glm::vec4(corner, 1.0f));
            most = std::max(most, glm::length(pa - pb));
        }
    }
    return most;
}

std::string folder() {
    const std::filesystem::path f = std::filesystem::path(::testing::TempDir()) / "khy_bake_test";
    std::filesystem::create_directories(f / "levels");
    return f.string();
}

} // namespace

TEST(BreakableBake, AWreckFileNameLandsInTheGamesLevelsFolder) {
    namespace fs = std::filesystem;
    const fs::path game = fs::path("games") / "kd";
    // A bare name: <game>/levels/<name>.json.
    EXPECT_EQ(fs::path(khy::wreckFilePath(game.string(), "street_after")), game / "levels" / "street_after.json");
    // A relative path (a folder or an extension in it): under the game's folder as given.
    EXPECT_EQ(fs::path(khy::wreckFilePath(game.string(), "scenes/parts/house_3.json")), game / "scenes" / "parts" / "house_3.json");
    EXPECT_EQ(fs::path(khy::wreckFilePath(game.string(), "wall.json")), game / "wall.json");
    // An absolute path stays as it is.
    const fs::path absolute = fs::absolute("wreck_elsewhere.json"); // a name only: nothing is written
    EXPECT_EQ(fs::path(khy::wreckFilePath(game.string(), absolute.string())), absolute);
    // No folder: the current one.
    EXPECT_EQ(fs::path(khy::wreckFilePath("", "w")), fs::current_path() / "levels" / "w.json");
}

TEST(BreakableBake, Base64RoundTripsEveryLength) {
    for (size_t n = 0; n < 9; ++n) {
        std::vector<uint8_t> in(n);
        for (size_t i = 0; i < n; ++i) in[i] = uint8_t(i * 37 + 200);
        std::vector<uint8_t> out;
        ASSERT_TRUE(khy::bakeUnbase64(khy::bakeBase64(in.data(), in.size()), out));
        EXPECT_EQ(in, out) << n << " bytes";
    }
    std::vector<uint8_t> out;
    EXPECT_FALSE(khy::bakeUnbase64("abc", out)) << "not a multiple of four";
    EXPECT_FALSE(khy::bakeUnbase64("a=bc", out)) << "padding in the middle";
}

TEST(BreakableBake, ABlownUpWallLoadsBackPieceForPieceAsleep) {
    const std::string dir = folder();
    Pose before;
    size_t crumbChunks = 0;
    double simulatedMs = 0.0;
    {
        Scene s(dir);
        ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
        ASSERT_GT(s.number("nail or 0"), 0.0) << "the board is nailed on";
        s.step(70); // armed
        const auto t0 = std::chrono::steady_clock::now();
        ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(-0.6, 1.0, 0.2), 2.0, 3000000, 6) > 0)", "level.lua")) << s.err();
        s.step(150);
        simulatedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const uint32_t wall = uint32_t(s.number("wall"));
        // A loose piece crumbled into crumbs: they are saved with the wall.
        const khy::RigidFracture* f = s.sb.rigid().fracture(wall);
        ASSERT_NE(f, nullptr);
        for (uint32_t c = 0; c < f->chunks.size() && !crumbChunks; ++c)
            if (s.sb.rigid().chunkPresent(wall, c) && !s.sb.rigid().chunkHeld(wall, c)) {
                if (const uint32_t crumbs = s.sb.crumble(wall, c, 0.1f)) crumbChunks = s.sb.rigid().fracture(crumbs)->chunks.size();
            }
        s.step(60);
        ASSERT_TRUE(s.vm.runString("breakable.sleep(wall)", "level.lua")) << s.err();
        before = poseOf(s.sb.rigid(), wall);
        EXPECT_GT(before.broken, 0u) << "the blast broke bonds";
        EXPECT_GT(before.bodies, 2u) << "the wall is in pieces";
        ASSERT_EQ(s.number("breakable.save(wall, 'wreck')"), crumbChunks ? 2.0 : 1.0) << s.err() << ": the wall and its crumbs";
    }
    ASSERT_TRUE(std::filesystem::exists(std::filesystem::path(dir) / "levels" / "wreck.json"));

    Scene s(dir);
    const auto t0 = std::chrono::steady_clock::now();
    ASSERT_TRUE(s.vm.runString("ids, ms = breakable.load('wreck')", "level.lua")) << s.err();
    const double loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("bake: simulated blast + settle %.1f ms, load %.1f ms (%zu pieces, %zu bodies)\n", simulatedMs, loadMs, before.chunks, before.bodies);
    const uint32_t wall = uint32_t(s.number("ids[1]"));
    ASSERT_GT(wall, 0u);
    EXPECT_EQ(s.number("#ids"), crumbChunks ? 2.0 : 1.0);
    if (crumbChunks) {
        EXPECT_EQ(s.sb.rigid().fracture(uint32_t(s.number("ids[2]")))->chunks.size(), crumbChunks);
    }
    Pose after = poseOf(s.sb.rigid(), wall);
    EXPECT_EQ(after.chunks, before.chunks) << "the cut pieces are back too";
    EXPECT_EQ(after.broken, before.broken);
    EXPECT_EQ(after.bodies, before.bodies);
    EXPECT_EQ(after.joints, before.joints) << "the nails still hold";
    EXPECT_EQ(after.present, before.present);
    EXPECT_LT(farthest(before, after), 1e-4f) << "every piece where it was";
    EXPECT_TRUE(s.sb.rigid().asleep(wall)) << "it loads asleep";
    // Asleep and held off: a second of physics moves nothing and breaks nothing.
    s.step(60);
    Pose later = poseOf(s.sb.rigid(), wall);
    EXPECT_LT(farthest(before, later), 2e-3f);
    EXPECT_EQ(later.broken, before.broken);
    // Hit again, it breaks on: a baked wreck is still a breakable.
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(1.0, 2.0, 0.2), 2.0, 3000000, 6) >= 0)", "level.lua")) << s.err();
    s.step(30);
    EXPECT_GT(poseOf(s.sb.rigid(), wall).broken, before.broken);

    // With a position the whole wreck goes there, the same shape.
    Scene moved(dir);
    ASSERT_TRUE(moved.vm.runString("ids2 = breakable.load('wreck', Vec(10, 0, 5))", "level.lua")) << moved.err();
    const Pose there = poseOf(moved.sb.rigid(), uint32_t(moved.number("ids2[1]")));
    EXPECT_LT(farthest(before, there, glm::vec3(10.0f, 0.0f, 5.0f)), 1e-4f);
}

TEST(BreakableBake, ABadFileSaysWhy) {
    const std::string dir = folder();
    std::ofstream(std::filesystem::path(dir) / "levels" / "notawreck.json") << R"({"kind":"something else"})";
    Scene s(dir);
    ASSERT_TRUE(s.vm.runString("local a, why = breakable.load('notawreck'); assert(a == nil and why:find('not a baked wreck'), why)\n"
                               "local b, why2 = breakable.load('missing'); assert(b == nil and why2:find('no baked wreck'), why2)", "level.lua")) << s.err();
    std::vector<khy::BakedBreakable> out;
    std::string why;
    EXPECT_FALSE(khy::readBakedBreakables(R"({"kind":"khymera.wreck","version":1,"breakables":[{"rigid":{"fracture":{"chunks":[]},"bodies":[{"chunks":"AAAAAA=="}]}}]})", out, &why));
    EXPECT_FALSE(why.empty());
    khy::RigidWorld w{ single() };
    khy::RigidBreakables rb(w);
    khy::RigidBreakables::Snapshot snap;
    std::string reason;
    EXPECT_EQ(rb.restore(snap, glm::vec3(0.0f), 0, &reason), 0u);
    EXPECT_EQ(reason, "it has no pieces");
}

// KD 2026-12-07: a wreck baked on the PC kept its textures as /media/... paths, so on the phone the house walls came
// out white. The file keeps them from the assets folder on; relative ones stay as they are.
TEST(BreakableBake, TexturesAreKeptFromTheAssetsFolder) {
    auto look = std::make_shared<khy::BreakableLook>();
    look->textures = { "/media/gaming-1/builds/play/runtime/assets/synty/PolygonTown/Textures/Town_01.png",
                       "assets/textures/brick.png", "C:\\games\\kd\\assets\\synty\\x.png", "/somewhere/else/y.png" };
    khy::BakedBreakable b;
    b.model = look;
    const std::string text = khy::bakedBreakablesJson({ b }, "t");
    EXPECT_NE(text.find("\"assets/synty/PolygonTown/Textures/Town_01.png\""), std::string::npos) << text.substr(0, 400);
    EXPECT_EQ(text.find("/media/"), std::string::npos);
    EXPECT_NE(text.find("\"assets/textures/brick.png\""), std::string::npos);
    EXPECT_NE(text.find("\"assets/synty/x.png\""), std::string::npos);
    EXPECT_NE(text.find("\"/somewhere/else/y.png\""), std::string::npos); // no assets folder in it: as it was
}

// breakable.char (Kees 2026-12-08 22:53, KD: the tutorial starts from a wreck that is already burnt, no fire): the pieces
// round a spot go dark, charcoal at the middle and less out to the edge, a piece keeps its most, and breakable.save / load keeps it.
TEST(BreakableBake, CharIsKeptWhereTheFireWentAndLoadsBack) {
    const std::string dir = folder();
    double burnt = 0.0;
    {
        Scene s(dir);
        ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
        s.step(70);
        ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(-0.6, 1.0, 0.2), 2.0, 3000000, 6) > 0)", "level.lua")) << s.err();
        s.step(90);
        EXPECT_EQ(s.number("breakable.char(wall)"), 0.0) << "nothing burnt yet";
        EXPECT_GT(s.number("breakable.char(wall, Vec(-1.5, 1.0, 0), 1.5, 0.9)"), 0.0) << s.err() << ": the pieces in reach darken";
        EXPECT_EQ(s.number("breakable.char(wall, Vec(-1.5, 1.0, 0), 1.5, 0.5)"), 0.0) << "less than they have changes nothing";
        burnt = s.number("breakable.char(wall)");
        EXPECT_GT(burnt, 0.0);
        ASSERT_TRUE(s.vm.runString("breakable.sleep(wall)", "level.lua")) << s.err();
        ASSERT_GT(s.number("breakable.save(wall, 'burnt')"), 0.0) << s.err();
    }
    Scene s(dir);
    ASSERT_TRUE(s.vm.runString("ids = breakable.load('burnt')", "level.lua")) << s.err();
    EXPECT_EQ(s.number("breakable.char(ids[1])"), burnt) << "the burnt pieces load burnt";
    // drawn darker: a burnt piece's colours are near charcoal
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    s.sb.appendMeshes(v, idx, gv, gidx);
    ASSERT_FALSE(v.empty());
    size_t dark = 0;
    for (const khy::Vertex& x : v) dark += x.color.r + x.color.g + x.color.b < 0.3f;
    EXPECT_GT(dark, 0u) << "some of it is drawn charred";
}

// G430: a wrecked wall written as one static OBJ gives the triangles the drawing makes, where the pieces lie.
TEST(BreakableBake, BakeStaticWritesTheWreckAsDrawnAsOneObj) {
    Scene s(folder());
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
    s.step(70);
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(-0.6, 1.0, 0.2), 2.0, 3000000, 6) > 0)", "level.lua")) << s.err();
    s.step(150);
    // Not drawn yet: nothing to write, and it says so.
    ASSERT_TRUE(s.vm.runString("local n, why = breakable.bakeStatic(nil, 'hlod/none'); test.out(n == nil and #why > 0 and 1 or 0)", "level.lua")) << s.err();
    EXPECT_EQ(s.probed, 1.0);
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    s.sb.appendMeshes(v, idx, gv, gidx); // drawn once
    const size_t drawn = (v.size() + gv.size()) / 3;
    ASSERT_GT(drawn, 12u);
    ASSERT_TRUE(s.vm.runString("tris, pieces = breakable.bakeStatic({ wall }, 'hlod/wall_wreck')", "level.lua")) << s.err();
    EXPECT_EQ(size_t(s.number("tris")), drawn);
    EXPECT_GT(s.number("pieces"), 3.0);
    const std::filesystem::path obj = std::filesystem::path(folder()) / "hlod" / "wall_wreck.obj";
    ASSERT_TRUE(std::filesystem::exists(obj));
    std::ifstream in(obj);
    std::string line;
    size_t faces = 0;
    float top = -1e9f;
    while (std::getline(in, line)) {
        if (line.rfind("f ", 0) == 0) ++faces;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (line.rfind("v ", 0) == 0 && khy::readNumbers(std::string_view(line).substr(2), ' ', x, y, z) == 3) top = std::max(top, y);
    }
    EXPECT_EQ(faces, drawn);
    EXPECT_LT(top, 3.5f) << "no vertex above the wall's top (3.25 m)";
    // A far stand-in: fewer triangles, still written.
    ASSERT_TRUE(s.vm.runString("far = breakable.bakeStatic({ wall }, 'hlod/wall_far', 0.3)", "level.lua")) << s.err();
    EXPECT_LT(s.number("far"), double(drawn));
    EXPECT_GT(s.number("far"), 0.0);
    EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(folder()) / "hlod" / "wall_far.obj"));
    // Names outside the game's folder are refused.
    ASSERT_FALSE(s.vm.runString("breakable.bakeStatic({ wall }, '../escape')", "level.lua"));
}

// G430a (BUILD phone 355c830fe): a textured house baked to its window panes alone (144 triangles a row house), because the
// pictured triangles (bricks, roof tiles) are kept apart from the plain ones. They are baked too, with their picture.
TEST(BreakableBake, BakeStaticKeepsThePicturedTrianglesWithTheirPicture) {
    khy::MaterialLibrary& library = khy::MaterialLibrary::shared();
    library.reset();
    khy::MaterialLook look;
    look.texture = "textures/brick.png";
    look.textureSize = 2.0f;
    library.setLook("brick", look);
    Scene s(folder());
    s.sb.textured = true;
    s.sb.textureFound = [](const std::string&) { return true; };
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
    s.step(30);
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    s.sb.appendMeshes(v, idx, gv, gidx); // drawn once
    const size_t plain = (v.size() + gv.size()) / 3;
    std::vector<khy::Vertex> tris;
    std::vector<std::string> pictures;
    ASSERT_GT(s.sb.worldTriangles({}, tris, &pictures), 0u);
    ASSERT_EQ(pictures.size() * 3, tris.size());
    const size_t brick = size_t(std::count(pictures.begin(), pictures.end(), std::string("textures/brick.png")));
    EXPECT_GT(brick, 0u) << "the wall's bricks are in it";
    EXPECT_EQ(tris.size() / 3, plain + brick) << "every triangle once: the plain ones and the pictured ones";
    ASSERT_TRUE(s.vm.runString("tris = breakable.bakeStatic({ wall }, 'hlod/wall_bricks')", "level.lua")) << s.err();
    EXPECT_EQ(size_t(s.number("tris")), tris.size() / 3);
    std::ifstream mtl(std::filesystem::path(folder()) / "hlod" / "wall_bricks.mtl");
    std::stringstream text;
    text << mtl.rdbuf();
    EXPECT_NE(text.str().find("map_Kd brick.png"), std::string::npos) << text.str();
    library.reset();
}
