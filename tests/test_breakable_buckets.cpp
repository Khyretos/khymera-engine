// ScriptBreakables::meshBuckets: the pieces in small groups, each handed out again only when one of its pieces
// changed (CB on heavy rubble 2026-11-26: every break re-sent one 868 000-vertex list of all the standing walls).
#include "kke/MaterialLibrary.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace {

kke::RigidWorld::Settings single() {
    kke::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

// A wall of 225 bricks (9 rows of 25) on a steel footing, 250 parts (the most a structure takes): two buckets.
const char* kWall = R"(
        local parts = {}
        for i = 0, 24 do
          local x = -3.125 + 0.25 * i + 0.125
          parts[#parts + 1] = { pos = Vec(x, 0.1, 0), size = Vec(0.25, 0.2, 0.3), material = "steel", chunk = 0, anchor = true }
          for r = 0, 8 do
            parts[#parts + 1] = { pos = Vec(x, 0.2 + 0.3 * r + 0.15, 0), size = Vec(0.25, 0.3, 0.3), material = "brick", chunk = 0 }
          end
        end
        wall = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false }
)";

struct Scene {
    kke::RigidWorld w{ single() };
    kke::ScriptBreakables sb{ w };
    kke::ScriptVM vm;
    std::map<uint64_t, size_t> shown; // what a renderer per bucket would hold: key -> vertices
    Scene() {
        kke::RigidWorld::BodyDesc g;
        g.shape = kke::RigidWorld::Shape::Box;
        g.motion = kke::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        sb.bind(vm);
    }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    }
    std::vector<kke::ScriptBreakables::BucketChange> changed;
    // Hands the changes to `shown`, as ScriptModule does; returns how many buckets changed.
    size_t take() {
        if (sb.meshBuckets(changed)) shown.clear();
        for (const auto& c : changed) {
            if (!c.verts || c.verts->empty()) shown.erase(c.key);
            else shown[c.key] = c.verts->size();
        }
        return changed.size();
    }
    size_t total() const {
        size_t n = 0;
        for (const auto& [k, v] : shown) n += v;
        return n;
    }
};

} // namespace

TEST(BreakableBuckets, TheBucketsHoldEveryPieceAndOnlyChangedOnesComeAgain) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << (s.vm.errors().empty() ? std::string("no error") : s.vm.errors().back().message + " kind " + std::to_string(int(s.vm.errors().back().kind)));
    s.step(60);
    const size_t first = s.take();
    EXPECT_GT(first, 1u) << "the wall comes in several buckets";
    // The whole lists, from a second scene built the same way: the same number of vertices.
    Scene t;
    ASSERT_TRUE(t.vm.runString(kWall, "level.lua"));
    t.step(60);
    const std::vector<kke::Vertex>*held = nullptr, *loose = nullptr, *rest = nullptr, *glass = nullptr;
    t.sb.meshLists(held, loose, rest, glass);
    EXPECT_EQ(s.total(), held->size() + loose->size() + rest->size() + glass->size());
    // Standing still: nothing comes again.
    s.step(10);
    EXPECT_EQ(s.take(), 0u) << "a wall standing still sends nothing";
    // A small blast on one corner: some buckets change, not all.
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(2.9, 2.4, 0.3), 0.45, 400000, 4) > 0)", "level.lua"));
    s.step(2);
    const size_t after = s.take();
    size_t heldChanged = 0;
    for (const auto& c : s.changed) heldChanged += c.list == 0 ? 1u : 0u;
    std::printf("[ buckets ] %zu buckets, %zu changed after a small blast (%zu of the %zu standing)\n", s.shown.size(), after,
                heldChanged, first);
    EXPECT_GT(after, 0u);
    EXPECT_LT(heldChanged, first) << "the far end of the wall is not sent again";
    // Still every piece, after the pieces flew and landed: the same as the whole lists of the same blast.
    ASSERT_TRUE(t.vm.runString("assert(breakable.blast(Vec(2.9, 2.4, 0.3), 0.45, 400000, 4) > 0)", "level.lua"));
    t.step(2);
    s.step(120);
    t.step(120);
    s.take();
    t.sb.meshLists(held, loose, rest, glass);
    EXPECT_EQ(s.total(), held->size() + loose->size() + rest->size() + glass->size());
}

TEST(BreakableBuckets, APictureOnAMaterialGoesOnTheOuterFacesInBucketsOfItsOwn) {
    kke::MaterialLibrary& library = kke::MaterialLibrary::shared();
    library.reset();
    Scene s;
    s.sb.textured = true;
    s.sb.textureFound = [](const std::string& path) { return path != "gone.png"; };
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    s.step(60);
    s.take();
    const size_t plain = s.total();
    for (const auto& c : s.changed) EXPECT_EQ(c.texture, 0u) << "no material has a picture yet";
    // A picture put on the bricks while the wall stands: its outer faces come again with it, 2 m a repeat.
    kke::MaterialLook look;
    look.texture = "textures/brick.png";
    look.textureSize = 2.0f;
    look.textureTint = glm::vec3(1.0f, 0.5f, 0.25f);
    library.setLook("brick", look);
    s.take();
    size_t pictured = 0;
    for (const auto& c : s.changed) {
        if (!c.texture || !c.verts || c.verts->empty()) continue;
        EXPECT_EQ(s.sb.texturePath(c.texture), "textures/brick.png");
        pictured += c.verts->size();
        for (const kke::Vertex& v : *c.verts) {
            EXPECT_NEAR(v.color.g, 0.5f, 1e-5f) << "the tint is the vertex colour";
            // On a face looking along z the picture runs along x and up y (structure frame = world here).
            if (std::abs(v.normal.z) > 0.99f) {
                EXPECT_NEAR(std::abs(v.uv.x), std::abs(v.position.x) / 2.0f, 0.01f);
                EXPECT_NEAR(v.uv.y, -v.position.y / 2.0f, 0.01f);
            }
        }
    }
    EXPECT_GT(pictured, 0u);
    EXPECT_EQ(s.total(), plain) << "every triangle once: with the picture or without";
    const std::vector<std::string> made = s.sb.materialsOfBody(s.sb.rigid().bodyOf(s.sb.ids().front(), 1));
    EXPECT_FALSE(made.empty());
    // A missing file: the colour again.
    look.texture = "gone.png";
    library.setLook("brick", look);
    s.take();
    for (const auto& [key, n] : s.shown) EXPECT_EQ((key >> 16) & 0xffu, 0u);
    EXPECT_EQ(s.total(), plain);
    library.reset();
}

TEST(BreakableBuckets, AModelsPictureStaysOnItWholeAndOnItsPieces) {
    // A 1 x 1 x 0.3 m box model with its own picture: the front face's picture runs 0.25..0.75, the rest 0.9.
    auto look = std::make_shared<kke::BreakableLook>();
    look->size = glm::vec3(1.0f, 1.0f, 0.3f);
    look->textures = { "/art/atlas.png" };
    const glm::vec3 h = look->size * 0.5f;
    const glm::vec3 p[8] = { { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { -h.x, h.y, -h.z }, { h.x, h.y, -h.z },
                             { -h.x, -h.y, h.z },  { h.x, -h.y, h.z },  { -h.x, h.y, h.z },  { h.x, h.y, h.z } };
    const uint32_t idx[36] = { 4, 5, 6, 5, 7, 6, 0, 2, 1, 1, 2, 3, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    for (size_t i = 0; i < 36; ++i) {
        kke::Vertex v{};
        v.position = p[idx[i]];
        v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        v.color = glm::vec3(0.5f);
        look->corners.push_back(v);
        const bool front = i < 6;
        look->uv.push_back(front ? glm::vec2(0.5f + 0.5f * v.position.x, 0.5f - 0.5f * v.position.y) : glm::vec2(0.9f));
    }
    look->triangleTexture.assign(12, 1);
    look->triangleTint.assign(12, glm::vec3(1.0f));
    Scene s;
    s.sb.textured = true;
    s.sb.modelLook = [look](long long) { return look; };
    ASSERT_TRUE(s.vm.runString("crate = breakable.box { pos = Vec(0, 0.5, 0), size = Vec(1, 1, 0.3), model = 1, material = 'wood', arm = 0 }", "level.lua"));
    s.step(30);
    s.take();
    size_t whole = 0;
    for (const auto& c : s.changed)
        if (c.texture && c.verts) whole += c.verts->size();
    EXPECT_EQ(whole, 36u) << "whole: the model's own triangles, with its picture";
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(0, 0.5, 0.2), 1.0, 400000, 3) > 0)", "level.lua"));
    s.step(60);
    s.take();
    size_t pictured = 0, front = 0;
    for (const auto& c : s.changed) {
        if (!c.texture || !c.verts) continue;
        EXPECT_EQ(s.sb.texturePath(c.texture), "/art/atlas.png");
        for (const kke::Vertex& v : *c.verts) {
            ++pictured;
            EXPECT_GE(v.uv.x, -1e-3f);
            EXPECT_LE(v.uv.x, 1.001f);
            front += std::abs(v.uv.x - 0.9f) > 1e-3f ? 1u : 0u;
        }
    }
    EXPECT_GT(pictured, 36u) << "pieces: their outer faces wear it";
    EXPECT_GT(front, 0u) << "the front's faces take the front's part of the picture";
}
