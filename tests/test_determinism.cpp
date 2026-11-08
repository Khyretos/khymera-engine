// docs/DETERMINISM.md: the same seed and the same inputs give the same run.
// Each test runs a small simulation twice from one seed and compares a hash
// of the whole state, tick by tick: a difference names the first tick that
// diverged. A third run from another seed must differ (the seed is used).

#include "kke/Random.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <cstdint>
#include <algorithm>
#include <string>
#include <vector>

using namespace kke;

namespace {

constexpr int kTicks = 600; // ten seconds at 60 Hz
constexpr float kDt = 1.0f / 60.0f;

// FNV-1a over raw bytes: bit-exact, so any float that differs in its last
// bit changes the hash.
struct Hash {
    uint64_t h = 0xcbf29ce484222325ull;
    void bytes(const void* p, size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 0x100000001b3ull;
        }
    }
    template <typename T> void add(const T& v) { bytes(&v, sizeof v); }
};

// A pile of boxes and spheres dropped at seeded places, pushed by seeded
// impulses now and then: per tick, the hash of every body's state.
std::vector<uint64_t> physicsRun(uint64_t seed, int threads) {
    RigidWorld::Settings settings;
    settings.threads = threads;
    RigidWorld world(settings);
    RigidWorld::BodyDesc g;
    g.shape = RigidWorld::Shape::Box;
    g.motion = RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);

    Rng rng(deriveSeed(seed, "physics"));
    std::vector<RigidWorld::BodyId> bodies;
    for (int i = 0; i < 64; ++i) {
        RigidWorld::BodyDesc d;
        d.shape = rng.chance(0.5f) ? RigidWorld::Shape::Box : RigidWorld::Shape::Sphere;
        d.halfExtents = glm::vec3(rng.range(0.2f, 0.6f), rng.range(0.2f, 0.6f), rng.range(0.2f, 0.6f));
        d.radius = rng.range(0.2f, 0.5f);
        d.position = glm::vec3(rng.range(-4.0f, 4.0f), rng.range(1.0f, 12.0f), rng.range(-4.0f, 4.0f));
        bodies.push_back(world.add(d));
    }
    std::vector<uint64_t> hashes;
    hashes.reserve(kTicks);
    for (int tick = 0; tick < kTicks; ++tick) {
        if (tick % 30 == 0) { // an "input": a seeded shove
            const RigidWorld::BodyId b = bodies.at(rng.below(static_cast<uint32_t>(bodies.size())));
            world.addImpulse(b, glm::vec3(rng.range(-3.0f, 3.0f), rng.range(0.0f, 5.0f), rng.range(-3.0f, 3.0f)), world.position(b));
        }
        world.step(kDt);
        Hash h;
        for (RigidWorld::BodyId b : bodies) {
            h.add(world.position(b));
            h.add(world.rotation(b));
            h.add(world.velocity(b));
            h.add(world.angularVelocity(b));
        }
        hashes.push_back(h.h);
    }
    return hashes;
}

// Index of the first tick whose hashes differ, or -1.
int firstDifference(const std::vector<uint64_t>& a, const std::vector<uint64_t>& b) {
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        if (a.at(i) != b.at(i)) return static_cast<int>(i);
    return a.size() == b.size() ? -1 : static_cast<int>(std::min(a.size(), b.size()));
}

// A script that wanders creatures with math.random each tick: per tick, the
// hash of its state (read back as text, so the hash covers what Lua holds).
std::vector<std::string> scriptRun(uint64_t seed) {
    setSessionSeed(seed);
    ScriptVM vm;
    EXPECT_TRUE(vm.runString(R"(
        creatures = {}
        for i = 1, 20 do creatures[i] = { x = math.random() * 10, z = math.random() * 10, hp = math.random(50, 100) } end
        hook.Add("Tick", "wander", function()
            for _, c in ipairs(creatures) do
                c.x = c.x + (math.random() - 0.5)
                c.z = c.z + (math.random() - 0.5)
                if math.random(1, 10) == 1 then c.hp = c.hp - math.random(1, 5) end
            end
            local parts = {}
            for i, c in ipairs(creatures) do parts[i] = string.format("%.17g,%.17g,%d", c.x, c.z, c.hp) end
            state = table.concat(parts, ";")
        end)
    )", "wander"));
    std::vector<std::string> states;
    for (int tick = 0; tick < kTicks; ++tick) {
        vm.callHook("Tick");
        vm.pushEnv("wander");
        lua_getfield(vm.state(), -1, "state");
        states.emplace_back(lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "");
        lua_pop(vm.state(), 2);
    }
    EXPECT_TRUE(vm.errors().empty());
    return states;
}

} // namespace

TEST(Determinism, PhysicsRepeatsTickForTickFromTheSameSeed) {
    const auto a = physicsRun(1234, 0);
    const auto b = physicsRun(1234, 0);
    EXPECT_EQ(firstDifference(a, b), -1) << "the same seed diverged at this tick";
    EXPECT_NE(firstDifference(a, physicsRun(4321, 0)), -1) << "another seed gave the same run";
}

TEST(Determinism, PhysicsDoesNotDependOnTheThreadCount) {
    // Jolt is deterministic for the same build whatever the worker count, so
    // a server and a client with different cores agree.
    EXPECT_EQ(firstDifference(physicsRun(77, 0), physicsRun(77, 3)), -1) << "1 vs 4 threads diverged at this tick";
}

TEST(Determinism, LuaRepeatsTickForTickFromTheSameSessionSeed) {
    const auto a = scriptRun(99);
    const auto b = scriptRun(99);
    ASSERT_EQ(a.size(), static_cast<size_t>(kTicks));
    EXPECT_FALSE(a.back().empty());
    for (size_t i = 0; i < a.size(); ++i) ASSERT_EQ(a.at(i), b.at(i)) << "the same seed diverged at tick " << i;
    EXPECT_NE(a.back(), scriptRun(100).back());
}
