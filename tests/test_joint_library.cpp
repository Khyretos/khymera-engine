// The joint library (khy/JointLibrary.h) and joints on a structure's bonds (RigidBreakables::addJoint): a board
// that only touches its studs holds by its nails and plaster, and falls without them.
#include "khy/JointLibrary.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {

// Three anchored studs (parts 1-3, z = -0.5, 0, 0.5) and a 1.2 x 1.4 m board (part 4, about 13 kg) against their
// faces. touching: the board only touches (holds by joints); otherwise it is bonded to the studs like any wood.
struct Wall {
    khy::RigidWorld world;
    khy::ScriptBreakables sb;
    khy::RigidBreakables& rb;
    uint32_t id = 0;
    Wall(bool touching, bool sheet = false) : world([] {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }()), sb(world), rb(sb.rigid()) {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        khy::RigidFracture::Material wood;
        EXPECT_TRUE(khy::structureMaterial("wood", wood));
        std::vector<khy::StructurePart> parts;
        for (float z : { -0.5f, 0.0f, 0.5f }) {
            khy::StructurePart stud;
            stud.centre = glm::vec3(0.0f, 1.2f, z);
            stud.size = glm::vec3(0.05f, 2.4f, 0.1f);
            stud.anchor = true;
            parts.push_back(stud);
        }
        khy::StructurePart board;
        board.centre = glm::vec3(0.03125f, 1.7f, 0.0f);
        board.size = glm::vec3(0.0125f, 1.4f, 1.2f); // hangs 1 m above the ground
        board.touching = touching;
        parts.push_back(board);
        if (sheet) { // a plasterboard sheet lying on the board's far face, it too only touching (part 4)
            khy::StructurePart s;
            s.centre = glm::vec3(0.03125f + 0.00625f + 0.0075f, 1.7f, 0.0f);
            s.size = glm::vec3(0.015f, 1.4f, 1.2f);
            s.touching = true;
            parts.push_back(s);
        }
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.anchorBottom = -1.0f;
        o.armAfterSeconds = 0.2f;
        khy::RigidFracture f = khy::makeStructure(parts, { wood }, khy::StructureOptions{});
        std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.6f));
        id = sb.makeStructure(std::move(f), glm::vec3(0.0f), o, std::move(colours), "wall");
    }
    void run(float seconds) {
        for (int i = 0; i < int(seconds * 60.0f); ++i) {
            world.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, world.takeContacts());
        }
    }
    // How far the board (part index 3) has dropped, m.
    float boardDrop() const {
        const khy::RigidFracture* f = rb.fracture(id);
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            if (f->partOf(c) == 3 && rb.chunkPresent(id, c))
                return 1.7f - glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y;
        return 99.0f;
    }
    std::vector<khy::RigidBreakables::JointId> nailRow(const char* type = "nail") {
        std::vector<khy::RigidBreakables::JointId> out;
        for (uint32_t stud = 0; stud < 3; ++stud)
            for (float y : { 1.2f, 2.2f }) {
                khy::RigidBreakables::JointDesc d;
                d.type = type;
                d.partA = 3;
                d.partB = stud;
                d.point = glm::vec3(0.03f, y, -0.5f + 0.5f * float(stud));
                const auto j = rb.addJoint(id, d);
                EXPECT_NE(j, 0u);
                out.push_back(j);
            }
        return out;
    }
};

} // namespace

TEST(JointLibrary, StartsWithTheSevenTypesAndTakesDataRows) {
    khy::JointLibrary lib;
    ASSERT_NE(lib.find("nail"), nullptr);
    EXPECT_EQ(lib.find("nail")->undo, "pull");
    EXPECT_EQ(lib.find("screw")->undo, "twist");
    EXPECT_EQ(lib.find("bracket")->undo, "pry");
    EXPECT_EQ(lib.find("rebar")->undo, "cut");
    EXPECT_EQ(lib.find("plaster")->kind, khy::JointKind::Surface);
    EXPECT_EQ(lib.types().size(), 7u);
    const uint64_t v = lib.version();
    std::string err;
    ASSERT_TRUE(lib.parseJson(R"({"joints":[{"name":"nail","pull":300,"tool":"pliers"},{"name":"staple","pull":80,"shear":120,"undo":"pry","tie":"hammer","tieTool":"stapler"}]})", &err)) << err;
    EXPECT_GT(lib.version(), v);
    EXPECT_FLOAT_EQ(lib.find("nail")->pull, 300.0f);
    EXPECT_FLOAT_EQ(lib.find("nail")->shear, 900.0f); // a row changes only what it names
    EXPECT_EQ(lib.find("nail")->tool, "pliers");
    ASSERT_NE(lib.find("staple"), nullptr);
    EXPECT_EQ(lib.types().size(), 8u);
    EXPECT_FALSE(lib.parseJson(R"({"joints":[{"name":"bad","undo":"wiggle"}]})", &err));
    EXPECT_NE(err.find("undo"), std::string::npos);
    EXPECT_FALSE(lib.parseJson(R"({"joints":[{"pull":1}]})", &err)); // no name
    // Round trip through a file.
    const std::string path = ::testing::TempDir() + "joints_test.json";
    ASSERT_TRUE(lib.saveJson(path, &err)) << err;
    khy::JointLibrary again;
    ASSERT_TRUE(again.loadJson(path, &err)) << err;
    EXPECT_EQ(again.toJson(), lib.toJson());
    std::remove(path.c_str());
}

TEST(JointLibrary, ABoardThatOnlyTouchesFallsWithoutJoints) {
    Wall w(true);
    w.run(2.0f);
    EXPECT_GT(w.boardDrop(), 0.5f) << "a touching board with nothing tying it stays up";
}

TEST(JointLibrary, TheSameBoardBondedLikeAnyWoodStaysWithoutJoints) {
    Wall w(false);
    w.run(2.0f);
    EXPECT_LT(w.boardDrop(), 0.01f);
}

TEST(JointLibrary, NailsHoldItAndPullingThemOneByOneDropsItAtTheLast) {
    Wall w(true);
    const auto nails = w.nailRow();
    ASSERT_EQ(nails.size(), 6u);
    EXPECT_EQ(w.rb.joints(w.id).size(), 6u);
    w.run(2.0f);
    EXPECT_LT(w.boardDrop(), 0.01f) << "six nails hold a 13 kg board";
    int heard = 0;
    std::string lastReason;
    w.rb.onJointLetGo = [&](const khy::RigidBreakables::JointInfo& info, const std::string& why) {
        ++heard;
        lastReason = why;
        EXPECT_EQ(info.type, "nail");
    };
    EXPECT_FALSE(w.rb.unjoint(nails[0], "twist")) << "a nail does not come out by twisting";
    EXPECT_EQ(w.rb.joints(w.id).size(), 6u);
    // Pull them one by one, a second and a half apart. A board with a single nail left swings off its pivot (the rest of
    // its weight is a torque one nail cannot take), so it drops by the last one at the latest: the test checks that it
    // holds while at least two nails are in (four pulled) and that no nail is left when it is down.
    size_t pulled = 0;
    for (size_t i = 0; i < nails.size(); ++i) {
        khy::RigidBreakables::JointInfo info;
        if (w.rb.joint(nails[i], info)) {
            EXPECT_TRUE(w.rb.unjoint(nails[i], "pull"));
            ++pulled;
        }
        w.run(1.5f);
        if (i < 4) {
            EXPECT_LT(w.boardDrop(), 0.01f) << "still held after " << i + 1 << " nails pulled";
        }
    }
    std::printf("nails pulled by hand before it dropped: %zu of 6 (the rest let go by overload)\n", pulled);
    EXPECT_GT(w.boardDrop(), 0.5f) << "no nail left";
    EXPECT_EQ(heard, 6) << "every nail lets go once, by hand or by overload";
    EXPECT_FALSE(lastReason.empty());
    EXPECT_TRUE(w.rb.joints(w.id).empty());
}

TEST(JointLibrary, PlasterHoldsTheBoardAsAFaceNotAtPoints) {
    Wall w(true);
    khy::RigidBreakables::JointDesc d;
    d.type = "plaster";
    d.partA = 3;
    d.partB = 0;
    ASSERT_NE(w.rb.addJoint(w.id, d), 0u);
    d.partB = 1;
    const auto mid = w.rb.addJoint(w.id, d);
    d.partB = 2;
    ASSERT_NE(w.rb.addJoint(w.id, d), 0u);
    w.run(2.0f);
    EXPECT_LT(w.boardDrop(), 0.01f);
    // Plaster is undone by prying, not pulling.
    EXPECT_FALSE(w.rb.unjoint(mid, "pull"));
    EXPECT_TRUE(w.rb.unjoint(mid, "pry"));
}

TEST(JointLibrary, ANailThatCannotCarryItsShareLetsGoByOverloadAndTheBoardFalls) {
    Wall w(true);
    w.rb.jointTypes().set([&] {
        khy::JointType t = *w.rb.jointTypes().find("nail");
        t.shear = 5.0f; // six nails carry 30 N, the board weighs 124 N
        t.pull = 5.0f;
        return t;
    }());
    w.nailRow();
    std::vector<std::string> reasons;
    w.rb.onJointLetGo = [&](const khy::RigidBreakables::JointInfo&, const std::string& why) { reasons.push_back(why); };
    w.run(3.0f);
    EXPECT_GT(w.boardDrop(), 0.5f);
    ASSERT_EQ(reasons.size(), 6u);
    for (const std::string& r : reasons) EXPECT_EQ(r, "overload");
}

TEST(JointLibrary, EditingATypeChangesTheJointsAlreadyMade) {
    Wall w(true);
    const auto nails = w.nailRow();
    w.run(1.0f);
    ASSERT_LT(w.boardDrop(), 0.01f);
    khy::JointType t = *w.rb.jointTypes().find("nail");
    t.shear = 5.0f;
    ASSERT_TRUE(w.rb.jointTypes().set(t));
    w.rb.jointTypesChanged();
    w.run(3.0f);
    EXPECT_GT(w.boardDrop(), 0.5f) << "the nails got weaker";
    (void)nails;
}

TEST(JointLibrary, JointsNeedRealPartsThatTouch) {
    Wall w(true);
    khy::RigidBreakables::JointDesc d;
    d.partA = 3;
    d.partB = 3;
    EXPECT_EQ(w.rb.addJoint(w.id, d), 0u); // a part to itself
    d.partB = 9;
    EXPECT_EQ(w.rb.addJoint(w.id, d), 0u); // no such part
    d.partB = 0;
    d.type = "teleport";
    EXPECT_EQ(w.rb.addJoint(w.id, d), 0u); // no such type
    d.type = "nail";
    d.partA = 0;
    d.partB = 1; // two studs: no face shared
    EXPECT_EQ(w.rb.addJoint(w.id, d), 0u);
    EXPECT_EQ(w.rb.addJoint(999, d), 0u);
}

TEST(JointLibrary, AJointKnowsWhereItSitsAndNoLongerOnceItIsGone) {
    Wall w(true);
    const auto nails = w.nailRow();
    w.run(1.0f);
    khy::RigidBreakables::JointAnchor held;
    ASSERT_TRUE(w.rb.jointAnchor(nails[0], held));
    EXPECT_NEAR(held.position.x, 0.025f, 0.02f);    // on the stud's face
    EXPECT_NEAR(std::fabs(held.normal.x), 1.0f, 0.01f); // the face stands in x
    EXPECT_GT(held.area, 0.0f);
    // Plaster: the middle of the face it covers.
    khy::RigidBreakables::JointDesc d;
    d.type = "plaster";
    d.partA = 3;
    d.partB = 1;
    const auto plaster = w.rb.addJoint(w.id, d);
    ASSERT_NE(plaster, 0u);
    khy::RigidBreakables::JointAnchor face;
    ASSERT_TRUE(w.rb.jointAnchor(plaster, face));
    EXPECT_NEAR(face.position.z, 0.0f, 0.05f); // the middle stud
    // Let every nail and the plaster go: the board falls, and the joints are gone.
    for (auto j : nails) w.rb.unjoint(j, "pull");
    w.rb.unjoint(plaster, "pry");
    khy::RigidBreakables::JointAnchor gone;
    EXPECT_FALSE(w.rb.jointAnchor(nails[0], gone));
}

TEST(JointLibrary, PlasterBetweenTwoPartsThatBothOnlyTouchStillTiesThem) {
    Wall w(true, true);
    khy::RigidBreakables::JointDesc d;
    d.type = "plaster";
    d.partA = 4;
    d.partB = 3;
    EXPECT_NE(w.rb.addJoint(w.id, d), 0u) << "face to face parts get a bond even when both are 'touching'";
}

TEST(JointLibrary, TwoNailsOnTheSameBondEachShowWhereTheyWereDriven) {
    Wall w(true);
    khy::RigidBreakables::JointDesc a, b;
    a.partA = b.partA = 3;
    a.partB = b.partB = 1;
    a.point = glm::vec3(0.025f, 1.2f, 0.0f);
    b.point = glm::vec3(0.025f, 2.0f, 0.0f);
    const auto ja = w.rb.addJoint(w.id, a), jb = w.rb.addJoint(w.id, b);
    ASSERT_NE(ja, 0u);
    ASSERT_NE(jb, 0u);
    khy::RigidBreakables::JointAnchor pa, pb;
    ASSERT_TRUE(w.rb.jointAnchor(ja, pa));
    ASSERT_TRUE(w.rb.jointAnchor(jb, pb));
    EXPECT_NEAR(pa.position.y, 1.2f, 0.01f);
    EXPECT_NEAR(pb.position.y, 2.0f, 0.01f);
}

// G822 (Windows 9f0c6592f): the editor's click lands on the outside of the board; the screw sits on the face the board
// and the stud share (x 0.025 here), not on the board's outer face (x 0.0375), at the height clicked.
TEST(JointLibrary, APointJointSitsOnTheFaceThePartsShare) {
    Wall w(true);
    khy::RigidBreakables::JointDesc d;
    d.type = "screw";
    d.partA = 3;
    d.partB = 1;
    d.point = glm::vec3(0.0375f, 1.5f, 0.0f); // the board's outer face, where the editor's click lands
    const auto j = w.rb.addJoint(w.id, d);
    ASSERT_NE(j, 0u);
    khy::RigidBreakables::JointAnchor at;
    ASSERT_TRUE(w.rb.jointAnchor(j, at));
    EXPECT_NEAR(at.position.x, 0.025f, 0.004f);
    EXPECT_NEAR(at.position.y, 1.5f, 0.06f);
}

// A game author's table (breakable.structure, chunk 0.4): two boards thinner than the 0.1 m cell, face to face in z.
TEST(JointLibrary, PlasterBetweenTwoThinBoardsThinnerThanTheCell) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld world(s);
    khy::ScriptBreakables sb(world);
    khy::RigidFracture::Material wood;
    ASSERT_TRUE(khy::structureMaterial("wood", wood));
    auto part = [](glm::vec3 c, glm::vec3 size, bool anchor, bool touching) {
        khy::StructurePart p;
        p.centre = c;
        p.size = size;
        p.anchor = anchor;
        p.touching = touching;
        p.chunk = 0.4f;
        return p;
    };
    std::vector<khy::StructurePart> parts = { part({ -0.6f, 1.2f, 0.0f }, { 0.1f, 2.4f, 0.1f }, true, false),
                                              part({ 0.6f, 1.2f, 0.0f }, { 0.1f, 2.4f, 0.1f }, true, false),
                                              part({ 0.0f, 1.2f, 0.075f }, { 1.4f, 2.0f, 0.05f }, false, true),
                                              part({ 0.0f, 1.2f, 0.12f }, { 1.2f, 1.6f, 0.04f }, false, true) };
    khy::RigidFracture f = khy::makeStructure(parts, { wood }, khy::StructureOptions{});
    khy::RigidBreakables::Options o;
    o.structural = true;
    std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.6f));
    const uint32_t id = sb.makeStructure(std::move(f), glm::vec3(0.0f), o, std::move(colours), "wall");
    khy::RigidBreakables::JointDesc d;
    d.type = "plaster";
    d.partA = 3;
    d.partB = 2;
    EXPECT_NE(sb.rigid().addJoint(id, d), 0u);
    d.partA = 2;
    d.partB = 0;
    EXPECT_NE(sb.rigid().addJoint(id, d), 0u) << "the board on a stud";
}

// Joints at town scale (G326e): a structure with many boards, each nailed to three studs. Adding joints, stepping at rest
// and letting a row go cost about the same per joint at 200 boards as at 25 (they used to walk every joint per bond).
namespace {
struct Town {
    khy::RigidWorld world;
    khy::ScriptBreakables sb;
    khy::RigidBreakables& rb;
    uint32_t id = 0;
    std::vector<khy::RigidBreakables::JointId> joints;
    double addSeconds = 0.0;
    explicit Town(int boards) : world([] {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }()), sb(world), rb(sb.rigid()) {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        khy::RigidFracture::Material wood;
        EXPECT_TRUE(khy::structureMaterial("wood", wood));
        std::vector<khy::StructurePart> parts;
        for (float z : { -0.5f, 0.0f, 0.5f }) {
            khy::StructurePart stud;
            stud.centre = glm::vec3(0.0f, float(boards) * 0.05f, z);
            stud.size = glm::vec3(0.05f, float(boards) * 0.1f, 0.1f);
            stud.anchor = true;
            parts.push_back(stud);
        }
        for (int b = 0; b < boards; ++b) {
            khy::StructurePart board;
            board.centre = glm::vec3(0.03125f, 0.05f + 0.1f * float(b), 0.0f);
            board.size = glm::vec3(0.0125f, 0.09f, 1.2f);
            board.touching = true;
            parts.push_back(board);
        }
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.anchorBottom = 0.2f;
        khy::RigidFracture f = khy::makeStructure(parts, { wood }, khy::StructureOptions{});
        std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.6f));
        id = sb.makeStructure(std::move(f), glm::vec3(0.0f), o, std::move(colours), "town");
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < boards; ++b)
            for (uint32_t stud = 0; stud < 3; ++stud)
                for (int n = 0; n < 4; ++n) {
                    khy::RigidBreakables::JointDesc d;
                    d.partA = 3 + uint32_t(b);
                    d.partB = stud;
                    d.point = glm::vec3(0.03f, 0.05f + 0.1f * float(b) + 0.01f * float(n), -0.5f + 0.5f * float(stud));
                    if (const auto j = rb.addJoint(id, d)) joints.push_back(j);
                }
        addSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    double stepSeconds(int steps) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < steps; ++i) {
            world.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, world.takeContacts());
        }
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
};
} // namespace

TEST(JointLibrary, JointsCostTheSamePerJointAtTownScale) {
    Town small(25), big(200);
    ASSERT_GT(small.joints.size(), 200u);
    ASSERT_GT(big.joints.size(), small.joints.size() * 6);
    const double perSmall = small.addSeconds / double(small.joints.size()), perBig = big.addSeconds / double(big.joints.size());
    small.stepSeconds(30); // settle, then asleep
    big.stepSeconds(30);
    const double restSmall = small.stepSeconds(120), restBig = big.stepSeconds(120);
    // Letting a row of joints go one by one, by their ids.
    const auto u0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < big.joints.size(); i += 2) big.rb.unjoint(big.joints[i], "pull", true);
    const double unjointBig = std::chrono::duration<double>(std::chrono::steady_clock::now() - u0).count();
    std::printf("joints: %zu -> %zu; add per joint %.1f -> %.1f us; 120 steps at rest %.1f -> %.1f ms; unjoint half of the big one %.1f ms\n", small.joints.size(),
                big.joints.size(), perSmall * 1e6, perBig * 1e6, restSmall * 1e3, restBig * 1e3, unjointBig * 1e3);
    EXPECT_LT(perBig, perSmall * 4.0 + 20e-6) << "adding a joint must not walk every joint";
    EXPECT_EQ(big.rb.joints(big.id).size(), big.joints.size() - (big.joints.size() + 1) / 2);
    khy::RigidBreakables::JointInfo gone;
    EXPECT_FALSE(big.rb.joint(big.joints[0], gone));
    EXPECT_TRUE(big.rb.joint(big.joints[1], gone));
}

// The editor's Add a joint and breakable.joint say why no joint was made, from one place (RigidBreakables::whyNoJoint),
// and say nothing when addJoint will make one.
TEST(JointLibrary, WhyNoJointSaysWhatToChangeAndNothingWhenItWorks) {
    Wall w(true);
    khy::RigidBreakables::JointDesc d;
    d.type = "nail";
    d.partA = 3; // the board
    d.partB = 1; // the middle stud it touches
    d.point = glm::vec3(0.03f, 1.5f, 0.0f);
    EXPECT_EQ(w.rb.whyNoJoint(w.id, d), "");
    const auto made = w.rb.addJoint(w.id, d);
    EXPECT_NE(made, 0u);
    khy::RigidBreakables::JointDesc same = d;
    same.partB = 3;
    EXPECT_EQ(w.rb.whyNoJoint(w.id, same), "a and b are the same part");
    khy::RigidBreakables::JointDesc apart = d;
    apart.partA = 0; // two studs 0.5 m apart share no face
    apart.partB = 2;
    EXPECT_NE(w.rb.whyNoJoint(w.id, apart).find("share no face"), std::string::npos);
    EXPECT_EQ(w.rb.addJoint(w.id, apart), 0u); // and addJoint agrees
    khy::RigidBreakables::JointDesc typo = d;
    typo.type = "nial";
    EXPECT_NE(w.rb.whyNoJoint(w.id, typo).find("no joint type 'nial'"), std::string::npos);
    khy::RigidBreakables::JointDesc far = d;
    far.partB = 9;
    EXPECT_NE(w.rb.whyNoJoint(w.id, far).find("has 4 parts"), std::string::npos);
    EXPECT_NE(w.rb.whyNoJoint(w.id + 99, d).find("no breakable.structure"), std::string::npos);
    // An added joint is in the structure's snapshot, so Bake wreck keeps it.
    khy::RigidBreakables::Snapshot snap;
    ASSERT_TRUE(w.rb.snapshot(w.id, snap));
    ASSERT_EQ(snap.joints.size(), 1u);
    EXPECT_EQ(snap.joints[0].type, "nail");
    EXPECT_EQ(snap.joints[0].partA, 3u);
    EXPECT_EQ(snap.joints[0].partB, 1u);
}
