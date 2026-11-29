// khy/BreakablePin.h: a point pinned to a piece of a breakable rides it when the wall breaks (CB TASKS 1.28/1.29:
// the C4 stuck on a wall falls with the brick it is on instead of hanging in the air).
#include "khy/BreakablePin.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <cstdio>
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

// A Chaos Buddies wall: a brick panel between two steel posts, a beam on top.
const char* kWall = R"(
        local parts = {}
        for _, x in ipairs({ -2, 2 }) do
          parts[#parts + 1] = { pos = Vec(x, 0.15, 0), size = Vec(0.3, 0.3, 0.3), material = "steel", chunk = 0, anchor = true }
          parts[#parts + 1] = { pos = Vec(x, 0.3 + 1.35, 0), size = Vec(0.3, 2.7, 0.3), material = "steel", chunk = 0.9 }
        end
        parts[#parts + 1] = { pos = Vec(0, 1.5, 0), size = Vec(3.7, 3.0, 0.3), material = "brick", chunk = 0.45 }
        parts[#parts + 1] = { pos = Vec(0, 3.125, 0), size = Vec(4.3, 0.25, 0.3), material = "steel", chunk = 2.0 }
        wall = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false }
)";

struct Scene {
    khy::RigidWorld w{ single() };
    khy::ScriptBreakables sb{ w };
    khy::ScriptVM vm;
    Scene() {
        ground(w);
        sb.bind(vm);
    }
    std::string err() { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    }
};

} // namespace

// Stuck on the panel's face, the pin stays put while the wall stands, then goes with the piece a blast throws.
TEST(BreakablePin, APinRidesThePieceWhenTheWallBreaks) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
    s.step(90);
    const glm::vec3 face(0.6f, 1.0f, -0.15f); // on the -z face, low on the panel
    khy::BreakablePin pin;
    ASSERT_TRUE(khy::pinBreakableNear(s.sb.rigid(), face, glm::vec3(0, 0, -1), 0.3f, pin));
    s.step(30);
    khy::PinPose p = khy::followPin(s.sb.rigid(), pin);
    EXPECT_LT(glm::length(p.point - face), 0.01f) << "the standing wall holds it where it was";
    EXPECT_FALSE(p.loose);
    EXPECT_FALSE(p.gone);
    EXPECT_LT(p.normal.z, -0.9f) << "it still faces out of the wall";
    // A charge on the panel's middle, the other side: the pieces round it are thrown out.
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(0.4, 1.1, 0.2), 2.4, 3000000, 9) > 0)", "level.lua")) << s.err();
    bool everLoose = false;
    for (int i = 0; i < 120; ++i) {
        s.step(1);
        p = khy::followPin(s.sb.rigid(), pin);
        everLoose = everLoose || p.loose;
    }
    std::printf("[ pin ] after the blast: %.2f m from where it was pinned, loose %d, gone %d\n", double(glm::length(p.point - face)),
                int(p.loose), int(p.gone));
    EXPECT_TRUE(everLoose) << "its piece broke out";
    EXPECT_GT(glm::length(p.point - face), 0.1f) << "and it went with the piece";
    if (!p.gone) {
        // still on that piece: the same point of it
        const glm::vec3 onPiece = glm::vec3(s.sb.rigid().chunkTransform(pin.object, pin.chunk) * glm::vec4(pin.local, 1.0f));
        EXPECT_LT(glm::length(onPiece - p.point), 1e-3f);
    }
}

// Lua: breakable.pin(point, normal) -> a pin; breakable.pinned(pin) -> pos, normal, loose, gone; unpin.
TEST(BreakablePin, LuaPinsFollowAndUnpin) {
    Scene s;
    ASSERT_TRUE(s.vm.runString(kWall, "level.lua")) << s.err();
    s.step(90);
    ASSERT_TRUE(s.vm.runString(R"(
        pin = breakable.pin(Vec(0.6, 1.0, -0.15), Vec(0, 0, -1))
        assert(pin, "a pin on the wall")
        local p, n, loose, gone = breakable.pinned(pin)
        assert((p - Vec(0.6, 1.0, -0.15)):length() < 0.01, "where it was put")
        assert(n.z < -0.9 and not loose and not gone)
        assert(breakable.pin(Vec(10, 1, 10)) == nil, "nothing to pin to out in the open")
    )", "pin.lua")) << s.err();
    ASSERT_TRUE(s.vm.runString("assert(breakable.blast(Vec(0.4, 1.1, 0.2), 2.4, 3000000, 9) > 0)", "level.lua")) << s.err();
    s.step(60);
    ASSERT_TRUE(s.vm.runString(R"(
        local p, n, loose, gone = breakable.pinned(pin)
        assert(loose, "its piece flew")
        assert((p - Vec(0.6, 1.0, -0.15)):length() > 0.1, "and it went along")
        breakable.unpin(pin)
        assert(breakable.pinned(pin) == nil, "unpinned")
    )", "pin.lua")) << s.err();
}
