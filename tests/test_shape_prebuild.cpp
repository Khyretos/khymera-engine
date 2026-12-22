// ENG-F64: collision shapes built off the main thread. RigidWorld::buildShape makes the shape of a shareKey mesh without touching the
// world, from other threads at once; adoptShape hands it over so add() builds nothing; the body then collides exactly like one that built
// its own.
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

namespace {

// A bumpy sheet of n x n quads: enough triangles for the tree build to take real time.
khy::RigidWorld::BodyDesc bumpy(const char* key, int n) {
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Mesh;
    d.motion = khy::RigidWorld::Motion::Static;
    d.shareKey = key;
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x)
            d.points.emplace_back(static_cast<float>(x) * 0.1f, 0.15f * std::sin(static_cast<float>(x) * 0.7f) * std::cos(static_cast<float>(z) * 0.5f), static_cast<float>(z) * 0.1f);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const uint32_t a = static_cast<uint32_t>(z * (n + 1) + x), b = a + 1, c = a + static_cast<uint32_t>(n + 1), e = c + 1;
            d.indices.insert(d.indices.end(), { a, c, b, b, c, e });
        }
    return d;
}

float groundBelow(khy::RigidWorld& w, float x, float z) {
    const khy::RigidWorld::RayHit h = w.raycast(glm::vec3(x, 10.0f, z), glm::vec3(0, -1, 0), 50.0f);
    return h.hit ? 10.0f - h.distance : -999.0f;
}

} // namespace

TEST(ShapePrebuild, AShapeBuiltOnAWorkerThreadIsTheShapeAddWouldHaveBuilt) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld inline_(s), prebuilt(s);
    const khy::RigidWorld::BodyDesc d = bumpy("test/sheet", 120);

    // The way it was: add() builds the tree.
    inline_.add(d);

    // Built on another thread while the main thread is free, then adopted.
    std::shared_ptr<const void> shape;
    std::thread worker([&] { shape = prebuilt.buildShape(d); });
    worker.join();
    ASSERT_TRUE(shape != nullptr);
    EXPECT_FALSE(prebuilt.hasSharedShape(d));
    EXPECT_TRUE(prebuilt.adoptShape(d, shape));
    EXPECT_TRUE(prebuilt.hasSharedShape(d));
    EXPECT_FALSE(prebuilt.adoptShape(d, shape)) << "a key already known is not adopted twice";
    // add() now needs no points: the shape is the world's.
    khy::RigidWorld::BodyDesc again = d;
    again.points.clear();
    again.indices.clear();
    EXPECT_NE(prebuilt.add(again), khy::RigidWorld::kNoBody);
    EXPECT_EQ(prebuilt.sharedShapeCount(), 1u);

    float worst = 0.0f;
    for (int xStep = 0; 0.3f + float(xStep) * 0.37f < 11.5f; ++xStep) {
        const float x = 0.3f + float(xStep) * 0.37f;
        for (int zStep = 0; 0.2f + float(zStep) * 0.41f < 11.5f; ++zStep) {
            const float z = 0.2f + float(zStep) * 0.41f;
            worst = std::max(worst, std::fabs(groundBelow(inline_, x, z) - groundBelow(prebuilt, x, z)));
        }
    }
    EXPECT_LT(worst, 1e-4f) << "the two worlds' ground differs by this much";
}

TEST(ShapePrebuild, SeveralShapesBuildAtOnceAndOnlyTheMainThreadPaysForAdding) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld w(s);
    std::vector<khy::RigidWorld::BodyDesc> descs;
    descs.reserve(4);
    for (int i = 0; i < 4; ++i) descs.push_back(bumpy(("test/sheet" + std::to_string(i)).c_str(), 160));
    std::vector<std::shared_ptr<const void>> shapes(descs.size());
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> threads;
    threads.reserve(descs.size());
    for (size_t i = 0; i < descs.size(); ++i) threads.emplace_back([&, i] { shapes[i] = w.buildShape(descs[i]); });
    for (std::thread& t : threads) t.join();
    const double builtMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    for (size_t i = 0; i < descs.size(); ++i) ASSERT_TRUE(shapes[i] != nullptr) << i;

    // What the main thread then spends: adopting + adding vs adding with the tree built inline.
    const auto a0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < descs.size(); ++i) {
        ASSERT_TRUE(w.adoptShape(descs[i], shapes[i]));
        khy::RigidWorld::BodyDesc light = descs[i];
        light.points.clear();
        light.indices.clear();
        ASSERT_NE(w.add(light), khy::RigidWorld::kNoBody);
    }
    const double adoptMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a0).count();

    khy::RigidWorld cold(s);
    const auto c0 = std::chrono::steady_clock::now();
    for (const auto& d : descs) ASSERT_NE(cold.add(d), khy::RigidWorld::kNoBody);
    const double inlineMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
    std::printf("[ prebuild ] 4 sheets of 51200 triangles: built on 4 worker threads in %.0f ms; the main thread then spends %.1f ms (adopt + add) instead of %.0f ms (add builds)\n", builtMs, adoptMs, inlineMs);
    EXPECT_LT(adoptMs * 5.0, inlineMs) << "adopting must be much cheaper than building";
}

TEST(ShapePrebuild, WhatCannotBePrebuiltIsRefused) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld w(s);
    khy::RigidWorld::BodyDesc box;
    box.shape = khy::RigidWorld::Shape::Box;
    box.shareKey = "x";
    EXPECT_TRUE(w.buildShape(box) == nullptr);
    khy::RigidWorld::BodyDesc noKey = bumpy("", 4);
    EXPECT_TRUE(w.buildShape(noKey) == nullptr);
    EXPECT_FALSE(w.adoptShape(noKey, std::shared_ptr<const void>()));
}
