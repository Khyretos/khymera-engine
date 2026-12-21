// ScriptBreakables::meshBuckets: the pieces in small groups, each handed out again only when one of its pieces
// changed (CB on heavy rubble 2026-11-26: every break re-sent one 868 000-vertex list of all the standing walls).
#include "khy/MaterialLibrary.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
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
    khy::RigidWorld w{ single() };
    khy::ScriptBreakables sb{ w };
    khy::ScriptVM vm;
    std::map<uint64_t, size_t> shown; // what a renderer per bucket would hold: key -> vertices
    Scene() {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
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
    std::vector<khy::ScriptBreakables::BucketChange> changed;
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
    const std::vector<khy::Vertex>*held = nullptr, *loose = nullptr, *rest = nullptr, *glass = nullptr;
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
    khy::MaterialLibrary& library = khy::MaterialLibrary::shared();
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
    khy::MaterialLook look;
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
        for (const khy::Vertex& v : *c.verts) {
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
    auto look = std::make_shared<khy::BreakableLook>();
    look->size = glm::vec3(1.0f, 1.0f, 0.3f);
    look->textures = { "/art/atlas.png" };
    const glm::vec3 h = look->size * 0.5f;
    const glm::vec3 p[8] = { { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { -h.x, h.y, -h.z }, { h.x, h.y, -h.z },
                             { -h.x, -h.y, h.z },  { h.x, -h.y, h.z },  { -h.x, h.y, h.z },  { h.x, h.y, h.z } };
    const uint32_t idx[36] = { 4, 5, 6, 5, 7, 6, 0, 2, 1, 1, 2, 3, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    for (size_t i = 0; i < 36; ++i) {
        khy::Vertex v{};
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
        for (const khy::Vertex& v : *c.verts) {
            ++pictured;
            EXPECT_GE(v.uv.x, -1e-3f);
            EXPECT_LE(v.uv.x, 1.001f);
            front += std::abs(v.uv.x - 0.9f) > 1e-3f ? 1u : 0u;
        }
    }
    EXPECT_GT(pictured, 36u) << "pieces: their outer faces wear it";
    EXPECT_GT(front, 0u) << "the front's faces take the front's part of the picture";
}

namespace {
// A box model `size` with each side cut into n x n squares (two triangles each), its picture running over it: a dense
// model like a Synty wall or a carved door, whose pieces each find the triangles they wear (G475).
std::shared_ptr<khy::BreakableLook> denseBox(const glm::vec3& size, int n) {
    auto look = std::make_shared<khy::BreakableLook>();
    look->size = size;
    look->textures = { "/art/atlas.png" };
    const glm::vec3 h = size * 0.5f;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            auto at = [&](float a, float b) {
                glm::vec3 p(0.0f);
                p[axis] = float(side) * h[axis];
                p[u] = -h[u] + 2.0f * h[u] * a;
                p[v] = -h[v] + 2.0f * h[v] * b;
                return p;
            };
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const float a0 = float(i) / float(n), a1 = float(i + 1) / float(n), b0 = float(j) / float(n), b1 = float(j + 1) / float(n);
                    glm::vec3 q[6] = { at(a0, b0), at(a1, b0), at(a1, b1), at(a0, b0), at(a1, b1), at(a0, b1) };
                    if (side < 0) {
                        std::swap(q[1], q[2]);
                        std::swap(q[4], q[5]);
                    }
                    for (const glm::vec3& p : q) {
                        khy::Vertex x{};
                        x.position = p;
                        x.normal = glm::vec3(0.0f);
                        x.normal[axis] = float(side);
                        x.color = glm::vec3(0.5f);
                        look->corners.push_back(x);
                        look->uv.push_back(glm::vec2(p[u] / size[u] + 0.5f, p[v] / size[v] + 0.5f));
                    }
                }
        }
    look->triangleTexture.assign(look->corners.size() / 3, 1);
    look->triangleTint.assign(look->corners.size() / 3, glm::vec3(1.0f));
    return look;
}
} // namespace

// G474/G475: every piece of a dense model drawn on the frame it breaks. Prints the time and a sum of every vertex, so
// two builds can be compared on the same test: the same sum means the same pieces, colours and pictures.
TEST(BreakableBuckets, ADenseModelBrokenIntoItsPiecesAtOnce) {
    auto look = denseBox(glm::vec3(2.0f, 2.0f, 0.3f), 48);
    Scene s;
    s.sb.textured = true;
    s.sb.rigid().maxDebris = 100000;
    s.sb.rigid().maxBodiesPerObject = 0;
    s.sb.modelLook = [look](long long) { return look; };
    // Eight walls of it (a small house's worth), all broken on the same frame.
    ASSERT_TRUE(s.vm.runString("for i = 0, 7 do breakable.box { pos = Vec(i * 3 - 10.5, 1.0, 0), size = Vec(2, 2, 0.3), model = 1, material = 'wood', arm = 0, chunk = 0.12, seed = 3 + i } end",
                               "level.lua"));
    s.step(2);
    // Behind the load screen (as ScriptModule does when the scripts have started), then the first frame drawn.
    const auto tLoad = std::chrono::steady_clock::now();
    s.sb.prepareMeshes();
    const auto tFirst = std::chrono::steady_clock::now();
    s.take();
    const auto tDrawn = std::chrono::steady_clock::now();
    std::printf("piece mesh cost, load: %.1f ms, first frame (whole): %.1f ms\n", std::chrono::duration<double, std::milli>(tFirst - tLoad).count(),
                std::chrono::duration<double, std::milli>(tDrawn - tFirst).count());
    ASSERT_TRUE(s.vm.runString("for i = 0, 7 do assert(breakable.blast(Vec(i * 3 - 10.5, 1.0, 0.2), 2.0, 4000000, 3) > 0) end", "level.lua"));
    s.step(1);
    const auto t0 = std::chrono::steady_clock::now();
    s.take();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::map<uint64_t, const std::vector<khy::Vertex>*> byKey;
    for (const auto& c : s.changed)
        if (c.verts) byKey[c.key] = c.verts;
    uint64_t sum = 1469598103934665603ull;
    size_t verts = 0;
    for (const auto& [key, vs] : byKey)
        for (const khy::Vertex& v : *vs) {
            const float f[11] = { v.position.x, v.position.y, v.position.z, v.normal.x, v.normal.y, v.normal.z, v.color.x, v.color.y, v.color.z, v.uv.x, v.uv.y };
            for (const float x : f) { // to 0.1 mm (or 1e-4 of a colour or picture): two builds may fuse a multiply-add differently
                const int64_t q = std::llround(double(x) * 1e4);
                sum = (sum ^ uint64_t(q)) * 1099511628211ull;
            }
            ++verts;
        }
    size_t pieces = 0;
    for (const uint32_t id : s.sb.ids()) pieces += s.sb.rigid().bodyCount(id);
    std::printf("piece mesh cost: %zu model triangles, %zu bodies, %zu vertices, %.1f ms, sum %016llx\n", look->corners.size() / 3, pieces, verts,
                ms, static_cast<unsigned long long>(sum));
    // The next frame every piece has moved: drawn again, but what a piece wears is already known.
    s.step(1);
    const auto t1 = std::chrono::steady_clock::now();
    s.take();
    std::printf("piece mesh cost, next frame: %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count());
    EXPECT_GT(pieces, 600u);
    EXPECT_GT(verts, 100000u);
}

// G474: the looks found ahead (prepareMeshes, on workers) are the looks found while drawing: every vertex the same.
TEST(BreakableBuckets, LooksFoundAheadAreTheLooksFoundWhenDrawn) {
    auto look = denseBox(glm::vec3(2.0f, 2.0f, 0.3f), 24);
    auto broken = [&](bool ahead) {
        auto s = std::make_unique<Scene>();
        s->sb.textured = true;
        s->sb.rigid().maxDebris = 100000;
        s->sb.rigid().maxBodiesPerObject = 0;
        s->sb.modelLook = [look](long long) { return look; };
        EXPECT_TRUE(s->vm.runString("for i = 0, 1 do breakable.box { pos = Vec(i * 3, 1.0, 0), size = Vec(2, 2, 0.3), model = 1, arm = 0, chunk = 0.12, seed = 5 + i } end", "level.lua"));
        s->step(2);
        if (ahead) s->sb.prepareMeshes();
        s->take();
        EXPECT_TRUE(s->vm.runString("for i = 0, 1 do assert(breakable.blast(Vec(i * 3, 1.0, 0.2), 2.0, 4000000, 3) > 0) end", "level.lua"));
        s->step(1);
        s->take();
        std::map<uint64_t, std::vector<khy::Vertex>> out;
        for (const auto& c : s->changed)
            if (c.verts) out[c.key] = *c.verts;
        return out;
    };
    const auto a = broken(true), b = broken(false);
    ASSERT_EQ(a.size(), b.size());
    size_t verts = 0;
    for (const auto& [key, vs] : a) {
        const auto it = b.find(key);
        ASSERT_NE(it, b.end());
        ASSERT_EQ(vs.size(), it->second.size());
        for (size_t i = 0; i < vs.size(); ++i) {
            EXPECT_EQ(vs[i].position, it->second[i].position);
            EXPECT_EQ(vs[i].uv, it->second[i].uv);
            EXPECT_EQ(vs[i].color, it->second[i].color);
        }
        verts += vs.size();
    }
    EXPECT_GT(verts, 10000u);
    // No model, nothing to find; and nothing textured, nothing done.
    Scene plain;
    ASSERT_TRUE(plain.vm.runString("breakable.box { pos = Vec(0, 1, 0), size = Vec(1, 1, 0.2), arm = 0 }", "level.lua"));
    plain.sb.prepareMeshes();
    plain.sb.textured = true;
    plain.sb.prepareMeshes();
    plain.step(1);
    EXPECT_GT(plain.take(), 0u);
}

// G474 and the PC n128 question "the wreck lands differently": finding the looks and pictures ahead (prepareMeshes,
// pictures) touches nothing the physics reads. The same walls blasted and left 5 s to fall land on the very same spot,
// piece by piece, with and without it.
TEST(BreakableBuckets, AWreckLandsTheSameWithLooksFoundAhead) {
    auto look = denseBox(glm::vec3(2.0f, 2.0f, 0.3f), 24);
    auto wreck = [&](bool ahead) {
        auto s = std::make_unique<Scene>();
        s->sb.textured = true;
        s->sb.textureFound = [](const std::string&) { return true; };
        s->sb.rigid().maxDebris = 100000;
        s->sb.rigid().maxBodiesPerObject = 0;
        s->sb.modelLook = [look](long long) { return look; };
        EXPECT_TRUE(s->vm.runString("for i = 0, 1 do breakable.box { pos = Vec(i * 3, 1.0, 0), size = Vec(2, 2, 0.3), model = 1, material = 'wood', arm = 0, chunk = 0.12, seed = 5 + i } end",
                                    "level.lua"));
        if (ahead) {
            EXPECT_FALSE(s->sb.pictures().empty());
            s->sb.prepareMeshes();
        }
        s->step(2);
        s->take();
        EXPECT_TRUE(s->vm.runString("for i = 0, 1 do assert(breakable.blast(Vec(i * 3, 1.0, 0.2), 2.0, 4000000, 3) > 0) end", "level.lua"));
        std::vector<glm::vec3> at;
        for (int f = 0; f < 300; ++f) {
            s->step(1);
            s->take();
        }
        for (const uint32_t id : s->sb.ids()) {
            const khy::RigidFracture* fr = s->sb.rigid().fracture(id);
            for (uint32_t c = 0; fr && c < fr->chunks.size(); ++c) {
                const auto b = s->sb.rigid().bodyOf(id, c);
                at.push_back(b == khy::RigidWorld::kNoBody ? glm::vec3(-1e9f) : s->w.position(b));
            }
        }
        return at;
    };
    const std::vector<glm::vec3> a = wreck(true), b = wreck(false);
    ASSERT_EQ(a.size(), b.size());
    ASSERT_GT(a.size(), 200u);
    size_t moved = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i], b[i]) << "piece " << i;
        moved += a[i].y < 0.9f ? 1 : 0;
    }
    EXPECT_GT(moved, 50u) << "the blast threw pieces down";
}

// KHY_PIECE_TREE=0 (ScriptBreakables::pieceTrees false, G475 switch for the PC wreck bisect): every model triangle looked
// at in turn gives the pieces the same looks as the tree, and the wreck lands the same.
TEST(BreakableBuckets, PiecesWearTheSameLooksWithAndWithoutTheModelTree) {
    auto look = denseBox(glm::vec3(2.0f, 2.0f, 0.3f), 16);
    auto run = [&](bool trees, std::vector<glm::vec3>& at) {
        auto s = std::make_unique<Scene>();
        s->sb.textured = true;
        s->sb.pieceTrees = trees;
        s->sb.rigid().maxDebris = 100000;
        s->sb.rigid().maxBodiesPerObject = 0;
        s->sb.modelLook = [look](long long) { return look; };
        EXPECT_TRUE(s->vm.runString("breakable.box { pos = Vec(0, 1.0, 0), size = Vec(2, 2, 0.3), model = 1, material = 'wood', arm = 0, chunk = 0.15, seed = 9 }",
                                    "level.lua"));
        s->sb.prepareMeshes();
        s->step(2);
        s->take();
        EXPECT_TRUE(s->vm.runString("assert(breakable.blast(Vec(0, 1.0, 0.2), 2.0, 4000000, 3) > 0)", "level.lua"));
        std::vector<khy::Vertex> verts;
        for (int f = 0; f < 60; ++f) {
            s->step(1);
            s->take();
        }
        for (const auto& c : s->changed)
            if (c.verts) verts.insert(verts.end(), c.verts->begin(), c.verts->end());
        for (const uint32_t id : s->sb.ids()) {
            const khy::RigidFracture* fr = s->sb.rigid().fracture(id);
            for (uint32_t c = 0; fr && c < fr->chunks.size(); ++c) {
                const auto b = s->sb.rigid().bodyOf(id, c);
                at.push_back(b == khy::RigidWorld::kNoBody ? glm::vec3(-1e9f) : s->w.position(b));
            }
        }
        return verts;
    };
    std::vector<glm::vec3> atTree, atAll;
    const std::vector<khy::Vertex> tree = run(true, atTree), all = run(false, atAll);
    ASSERT_GT(tree.size(), 100u);
    ASSERT_EQ(tree.size(), all.size());
    for (size_t i = 0; i < tree.size(); ++i) {
        ASSERT_EQ(tree[i].position, all[i].position) << "vertex " << i;
        ASSERT_EQ(tree[i].uv, all[i].uv) << "vertex " << i;
    }
    ASSERT_EQ(atTree.size(), atAll.size());
    for (size_t i = 0; i < atTree.size(); ++i) EXPECT_EQ(atTree[i], atAll[i]) << "piece " << i;
    EXPECT_TRUE(khy::ScriptBreakables::pieceTreesFromEnvironment()); // the test runs without KHY_PIECE_TREE
}

// pictures(firstItem) (G474c): only the breakables made from that one on, so ScriptModule can queue each script's
// pictures as it runs without going over the earlier ones again.
TEST(BreakableBuckets, PicturesFromAnItemOnHoldOnlyTheLaterOnes) {
    auto look = denseBox(glm::vec3(2.0f, 2.0f, 0.3f), 4);
    Scene s;
    s.sb.textured = true;
    s.sb.modelLook = [look](long long) { return look; };
    EXPECT_EQ(s.sb.itemCount(), 0u);
    ASSERT_TRUE(s.vm.runString("breakable.box { pos = Vec(0, 1, 0), size = Vec(2, 2, 0.3), model = 1, material = 'wood', arm = 0, chunk = 0.5, seed = 1 }", "a.lua"));
    const size_t first = s.sb.itemCount();
    EXPECT_EQ(first, 1u);
    EXPECT_FALSE(s.sb.pictures().empty());
    EXPECT_TRUE(s.sb.pictures(first).empty()) << "nothing made after it";
    ASSERT_TRUE(s.vm.runString("breakable.box { pos = Vec(3, 1, 0), size = Vec(2, 2, 0.3), model = 1, material = 'wood', arm = 0, chunk = 0.5, seed = 2 }", "b.lua"));
    EXPECT_EQ(s.sb.itemCount(), 2u);
    EXPECT_EQ(s.sb.pictures(first), s.sb.pictures()); // the same pictures, all of them from the second one
}

// G678 guard: a whole part's piece fills only the faces its model really is open at. A board model with its four long
// sides but no ends (as a Synty wall plank, or a wall cut out of a whole shed at its part's box) outlines its end face:
// that face is capped. A crown's bounding box, its leaf card meeting a side at one corner, is not outlined: no green box
// side. An untouched face is 0.
TEST(BreakableBuckets, OnlyFacesTheModelIsOpenAtAreOutlined) {
    using khy::BreakableOwnTriangle;
    // A board 0.2 x 0.05 across, 1 m long along z (z 0..1), its four long sides as triangles, no end faces.
    const float w = 0.1f, h = 0.025f;
    const glm::vec3 c[4] = { { -w, -h, 0.0f }, { w, -h, 0.0f }, { w, h, 0.0f }, { -w, h, 0.0f } };
    std::vector<BreakableOwnTriangle> board;
    for (int k = 0; k < 4; ++k) {
        const glm::vec3 a0 = c[k], b0 = c[(k + 1) % 4];
        const glm::vec3 a1 = a0 + glm::vec3(0, 0, 1), b1 = b0 + glm::vec3(0, 0, 1);
        board.push_back({ { a0, b0, b1 }, 0 });
        board.push_back({ { a0, b1, a1 }, 0 });
    }
    // The end face at z = 0, outward -z, as two triangles of the part's box (the box as wide as the board).
    const float share0 = khy::outlinedShare(c[0], c[3], c[2], board);
    const float share1 = khy::outlinedShare(c[0], c[2], c[1], board);
    EXPECT_GE(share0, khy::kOutlinedFace) << "the board's open end is outlined by its sides: capped";
    EXPECT_GE(share1, khy::kOutlinedFace);

    // A 6 m crown box; one leaf card 1 m across whose corner just meets the box's side at x = 3.
    const std::vector<BreakableOwnTriangle> card{ { { glm::vec3(3.0f, 2.0f, 0.0f), glm::vec3(2.2f, 2.6f, 0.3f), glm::vec3(2.3f, 1.5f, -0.4f) }, 0 } };
    const glm::vec3 s0(3.0f, -3.0f, -3.0f), s1(3.0f, 3.0f, -3.0f), s2(3.0f, 3.0f, 3.0f);
    EXPECT_LT(khy::outlinedShare(s0, s1, s2, card), khy::kOutlinedFace) << "a crown's side its leaves only touch: not filled";
    EXPECT_EQ(khy::outlinedShare(s0, s1, s2, {}), 0.0f);
}

// The editor's eye on a breakable (the real KD check, 19 Dec: hiding the breakables woke 13 -> 324 bodies, and what stood
// on them fell): hidden is only not drawn. Every body stays in the physics, none wakes; shown again, it is all drawn.
TEST(BreakableBuckets, AHiddenBreakableIsNotDrawnButKeepsItsPhysicsAsleep) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    s.step(120);
    s.take();
    const size_t whole = s.total();
    ASSERT_GT(whole, 0u);
    auto bodies = [&s](size_t& awake) {
        std::vector<khy::RigidWorld::BodyBox> all;
        s.w.bodiesInBox(glm::vec3(-100.0f), glm::vec3(100.0f), all);
        awake = 0;
        for (const auto& b : all) awake += s.w.isActive(b.id) ? 1u : 0u;
        return all.size();
    };
    size_t awakeBefore = 0;
    const size_t inWorld = bodies(awakeBefore);
    const std::vector<uint32_t> ids = s.sb.ids();
    ASSERT_EQ(ids.size(), 1u);
    const std::string key = s.sb.keyOf(ids[0]);
    ASSERT_FALSE(key.empty());
    s.sb.setEdits({}, { key }, {});
    s.step(2);
    s.take();
    EXPECT_EQ(s.total(), 0u) << "a hidden breakable is not drawn";
    size_t awakeHidden = 0;
    EXPECT_EQ(bodies(awakeHidden), inWorld) << "its bodies stay in the physics";
    EXPECT_LE(awakeHidden, awakeBefore) << "hiding wakes nothing";
    s.sb.setEdits({}, {}, {});
    s.step(2);
    s.take();
    EXPECT_EQ(s.total(), whole) << "shown again: every piece drawn";
    // Deleted: out of the physics too.
    s.sb.setEdits({ key }, {}, {});
    size_t awakeGone = 0;
    EXPECT_LT(bodies(awakeGone), inWorld);
}

// G906 (dbd4c24c8): a breakable at rest that is taken out of the physics and put back (the undo of a delete or of Move
// into Scene) is at rest again, not "awake" next to what it stood in.
TEST(BreakableBuckets, ABreakablePutBackAtRestStaysAsleep) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    const std::vector<uint32_t> ids = s.sb.ids();
    ASSERT_EQ(ids.size(), 1u);
    const std::string key = s.sb.keyOf(ids[0]);
    s.sb.rigid().sleep(ids[0]);
    ASSERT_TRUE(s.sb.rigid().asleep(ids[0]));
    s.sb.setEdits({ key }, {}, {}); // deleted (or moved into the scene)
    s.sb.setEdits({}, {}, {});      // and back
    EXPECT_TRUE(s.sb.rigid().asleep(ids[0])) << "put back where it rested, it rests";
    EXPECT_EQ(s.sb.ids(), ids);
}

// G906: the undo of Move into Scene takes the scene's copy away where the original goes back: what was at rest beside
// it (the hut it stood in) is not woken by that.
TEST(BreakableBuckets, TakingACopyAwayAtRestWakesNothingBesideIt) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    std::string beside = kWall;
    const std::string from = "pos = Vec(0, 0, 0)", to = "pos = Vec(0, 0, 0.3)"; // touching the first one's back
    ASSERT_NE(beside.find(from), std::string::npos);
    beside.replace(beside.find(from), from.size(), to);
    ASSERT_TRUE(s.vm.runString(beside, "copy.lua"));
    const std::vector<uint32_t> ids = s.sb.ids();
    ASSERT_EQ(ids.size(), 2u);
    for (const uint32_t id : ids) s.sb.rigid().sleep(id);
    s.sb.removeAtRest({ ids[1] });
    EXPECT_EQ(s.sb.ids(), std::vector<uint32_t>{ ids[0] });
    EXPECT_TRUE(s.sb.rigid().asleep(ids[0])) << "the one beside it rests on";
}

// G1014 (40992f280, KD in a running editor): Move into Scene takes the script's breakable out while the scene's copy
// stands in for it. A blast there (or the weight solver, with nothing under it out of the world) broke the original
// while it was out, and the undo put it back in pieces: 1,030 bodies where there had been 1,015. Out, it takes no
// damage; back, it is whole, and breaks again as before.
TEST(BreakableBuckets, ABreakableTakenOutTakesNoDamageAndComesBackWhole) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    const std::vector<uint32_t> ids = s.sb.ids();
    ASSERT_EQ(ids.size(), 1u);
    const std::string key = s.sb.keyOf(ids[0]);
    const size_t whole = s.sb.rigid().bodyCount(ids[0]);
    s.sb.setEdits({ key }, {}, {}); // taken out (deleted, or moved into the scene)
    EXPECT_TRUE(s.sb.rigid().parked(ids[0]));
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(0, 1.0, 0.2), 2.0, 4000000, 3) == 0)", "level.lua"))
        << "a blast where it stood breaks nothing of it while it is out";
    s.step(120); // nor does the weight solver or anything else in a running game
    EXPECT_EQ(s.sb.rigid().bodyCount(ids[0]), whole);
    s.sb.setEdits({}, {}, {}); // the undo: back
    EXPECT_FALSE(s.sb.rigid().parked(ids[0]));
    EXPECT_EQ(s.sb.rigid().bodyCount(ids[0]), whole) << "it comes back as it went";
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(0, 1.0, 0.2), 2.0, 4000000, 3) > 0)", "level.lua"))
        << "back in the world it breaks again";
    s.step(5);
    EXPECT_GT(s.sb.rigid().bodyCount(ids[0]), whole);
}

// The editor's cut-away (see inside a house): pieces whose middle is over the height are not drawn, the rest are; off,
// all of them again. The physics keeps every piece.
TEST(BreakableBuckets, TheCutAwayDrawsOnlyThePiecesUnderItsHeight) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    s.step(120);
    s.take();
    const size_t whole = s.total();
    std::vector<khy::RigidWorld::BodyBox> before;
    s.w.bodiesInBox(glm::vec3(-100.0f), glm::vec3(100.0f), before);
    s.sb.setCutAbove(1.0f); // the footing and the bottom rows (middles 0.1 .. 0.95 m) stay
    s.step(1);
    s.take();
    const size_t cut = s.total();
    EXPECT_GT(cut, 0u);
    EXPECT_LT(cut, whole / 2) << "the rows over 1 m are not drawn";
    std::vector<khy::RigidWorld::BodyBox> during;
    s.w.bodiesInBox(glm::vec3(-100.0f), glm::vec3(100.0f), during);
    EXPECT_EQ(during.size(), before.size()) << "only the picture is cut";
    s.sb.setCutAbove(khy::ScriptBreakables::kNoCut);
    s.step(1);
    s.take();
    EXPECT_EQ(s.total(), whole);
}

// G943: one piece of a breakable edited on its own (Kees 19 Dec: "everything can be selected and manipulated"; a wall
// panel or a post of a house). Its key is the breakable's with "/<piece>"; hidden is only not drawn, deleted takes it
// out with its bonds, moved breaks its bonds and takes it that far; taking an edit back makes the breakable again as it
// was, with the same id. A level started again with the same edits gets the same result, and the rest still breaks.
TEST(BreakableBuckets, OnePieceIsHiddenDeletedOrMovedAloneAndComesBack) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua"));
    s.step(120);
    s.take();
    const size_t whole = s.total();
    ASSERT_GT(whole, 0u);
    const std::vector<uint32_t> ids = s.sb.ids();
    ASSERT_EQ(ids.size(), 1u);
    const uint32_t id = ids[0];
    ASSERT_TRUE(s.sb.isStructure(id));
    EXPECT_EQ(s.sb.pieceCount(id), 250u);
    // The brick in the middle column (x 0), top row (y 2.75): part 12 * 10 + 1 + 8.
    const uint32_t brick = 129;
    float along = 0.0f;
    EXPECT_EQ(s.sb.pieceOnRay(id, glm::vec3(0.0f, 2.75f, 5.0f), glm::vec3(0.0f, 0.0f, -1.0f), &along), brick);
    EXPECT_NEAR(along, 4.85f, 0.02f) << "the ray meets its front face";
    const std::string key = s.sb.pieceKey(id, brick);
    ASSERT_EQ(key, s.sb.keyOf(id) + "/129");
    std::string home;
    uint32_t piece = 0;
    ASSERT_TRUE(khy::ScriptBreakables::splitPieceKey(key, home, piece));
    EXPECT_EQ(home, s.sb.keyOf(id));
    EXPECT_EQ(piece, brick);
    EXPECT_FALSE(khy::ScriptBreakables::splitPieceKey(s.sb.keyOf(id), home, piece)) << "a whole breakable's key is no piece's";
    const khy::RigidFracture* f = s.sb.rigid().fracture(id);
    ASSERT_NE(f, nullptr);
    auto bonded = [&s, id](uint32_t part) { // how many bonds of that part still hold
        const khy::RigidFracture* fr = s.sb.rigid().fracture(id);
        size_t n = 0;
        for (uint32_t c = 0; c < fr->chunks.size(); ++c)
            if (fr->partOf(c) == part)
                for (const uint32_t k : fr->bondsOfChunk[c]) n += fr->bonds[k].broken() ? 0u : 1u;
        return n;
    };
    const size_t bondsBefore = bonded(brick);
    ASSERT_GT(bondsBefore, 0u);
    glm::vec3 lo, hi;
    ASSERT_TRUE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_NEAR((lo.z + hi.z) * 0.5f, 0.0f, 0.01f);
    EXPECT_NEAR((lo.y + hi.y) * 0.5f, 2.75f, 0.01f);
    std::vector<khy::RigidWorld::BodyBox> all;
    s.w.bodiesInBox(glm::vec3(-100.0f), glm::vec3(100.0f), all);
    const size_t inWorld = all.size();

    // Hidden: not drawn, a click goes through it, the physics as it was.
    s.sb.setEdits({}, { key }, {});
    s.take();
    EXPECT_LT(s.total(), whole);
    EXPECT_GT(s.total(), whole * 9 / 10) << "only the one brick is not drawn";
    EXPECT_EQ(s.sb.pieceOnRay(id, glm::vec3(0.0f, 2.75f, 5.0f), glm::vec3(0.0f, 0.0f, -1.0f)), khy::ScriptBreakables::kNoPiece);
    EXPECT_EQ(bonded(brick), bondsBefore);
    all.clear(); // bodiesInBox adds to the list
    s.w.bodiesInBox(glm::vec3(-100.0f), glm::vec3(100.0f), all);
    EXPECT_EQ(all.size(), inWorld);
    s.sb.setEdits({}, {}, {});
    s.take();
    EXPECT_EQ(s.total(), whole) << "shown again";

    // Deleted: gone with its bonds; the rest stays one breakable.
    s.sb.setEdits({ key }, {}, {});
    s.take();
    EXPECT_FALSE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_EQ(bonded(brick), 0u) << "a deleted piece's bonds go with it";
    EXPECT_LT(s.total(), whole);
    // Taken back: the same id, the brick and its bonds again.
    s.sb.setEdits({}, {}, {});
    s.take();
    EXPECT_EQ(s.sb.ids(), ids);
    ASSERT_TRUE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_EQ(bonded(brick), bondsBefore);
    EXPECT_EQ(s.total(), whole);

    // Moved 1 m out, then 2 m: loose from the rest, the brick under it where it was.
    glm::vec3 underLo, underHi;
    ASSERT_TRUE(s.sb.pieceBounds(id, brick - 1, underLo, underHi));
    s.sb.setEdits({}, {}, { { key, { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f } } });
    ASSERT_TRUE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_NEAR((lo.z + hi.z) * 0.5f, 1.0f, 0.01f);
    EXPECT_EQ(bonded(brick), 0u) << "a moved piece is loose from the rest";
    s.sb.setEdits({}, {}, { { key, { 0.0f, 0.0f, 2.0f, 1.0f, 0.0f, 0.0f, 0.0f } } });
    ASSERT_TRUE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_NEAR((lo.z + hi.z) * 0.5f, 2.0f, 0.01f);
    glm::vec3 nowLo, nowHi;
    ASSERT_TRUE(s.sb.pieceBounds(id, brick - 1, nowLo, nowHi));
    EXPECT_NEAR(glm::distance(nowLo, underLo) + glm::distance(nowHi, underHi), 0.0f, 1e-3f);
    // Put back (the editor's Ctrl+Z, or Put back): where it was made, bonded again.
    s.sb.setEdits({}, {}, {});
    ASSERT_TRUE(s.sb.pieceBounds(id, brick, lo, hi));
    EXPECT_NEAR((lo.z + hi.z) * 0.5f, 0.0f, 0.01f);
    EXPECT_EQ(bonded(brick), bondsBefore);

    // The level started again with one piece deleted and another moved (Save, then a restart): the same keys, the same result.
    Scene again;
    ASSERT_TRUE(again.vm.runString(kWall, "level.lua"));
    again.step(120);
    const uint32_t id2 = again.sb.ids().front();
    ASSERT_EQ(again.sb.keyOf(id2), s.sb.keyOf(id));
    const std::string moved = again.sb.pieceKey(id2, brick - 10); // the brick beside it
    again.sb.setEdits({ again.sb.pieceKey(id2, brick) }, {}, { { moved, { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f } } });
    EXPECT_FALSE(again.sb.pieceBounds(id2, brick, lo, hi));
    ASSERT_TRUE(again.sb.pieceBounds(id2, brick - 10, lo, hi));
    EXPECT_NEAR((lo.z + hi.z) * 0.5f, 1.0f, 0.01f);
    // And the rest still breaks as before round the gap.
    const size_t brokenBefore = again.sb.rigid().brokenBorderCount(id2);
    ASSERT_TRUE(again.vm.runString("assert(breakable.blast(Vec(-2.0, 1.0, 0.3), 0.45, 400000, 4) > 0)", "level.lua"));
    again.step(10);
    EXPECT_GT(again.sb.rigid().brokenBorderCount(id2), brokenBefore);
}
