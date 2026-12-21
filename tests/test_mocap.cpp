// Motion capture: BVH import and clean-up (khy/Mocap.h, ENG-F23).
#include "khy/AnimRig.h"
#include "khy/Steps.h"
#include "khy/Mocap.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <stdexcept>

using namespace khy;

namespace {

// A small CMU-style skeleton in centimetres: hips with a spine and head, a leg, 3 frames.
const char* kBvh = R"(HIERARCHY
ROOT Hips
{
  OFFSET 0.0 100.0 0.0
  CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
  JOINT Spine
  {
    OFFSET 0.0 20.0 0.0
    CHANNELS 3 Zrotation Xrotation Yrotation
    JOINT Head
    {
      OFFSET 0.0 40.0 0.0
      CHANNELS 3 Zrotation Xrotation Yrotation
      End Site
      {
        OFFSET 0.0 15.0 0.0
      }
    }
  }
  JOINT LeftUpLeg
  {
    OFFSET 10.0 -5.0 0.0
    CHANNELS 3 Xrotation Yrotation Zrotation
    End Site
    {
      OFFSET 0.0 -40.0 0.0
    }
  }
}
MOTION
Frames: 3
Frame Time: 0.0333333
0 0 0   0 0 0   0 0 0   0 0 0   0 0 0
10 5 -20   90 0 0   0 0 0   0 0 0   0 0 0
0 0 0   0 0 0   0 0 0   0 0 0   90 0 0
)";

glm::mat3 rotationOf(const glm::mat4& m) { return glm::mat3(m); }

void expectMat3(const glm::mat3& a, const glm::mat3& b, float eps = 1e-5f) {
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) EXPECT_NEAR(a[c][r], b[c][r], eps) << "[" << c << "][" << r << "]";
}

std::string writeTemp(const std::string& name, const std::string& text) {
    const std::string path = ::testing::TempDir() + name;
    std::ofstream(path) << text;
    return path;
}

} // namespace

TEST(Bvh, ParsesTheSkeletonAndTheMotion) {
    BvhMotion m;
    std::string error;
    ASSERT_TRUE(parseBvh(kBvh, m, &error)) << error;
    ASSERT_EQ(m.joints.size(), 4u);
    EXPECT_EQ(m.joints[0].name, "Hips");
    EXPECT_EQ(m.joints[0].parent, -1);
    EXPECT_EQ(m.joints[1].name, "Spine");
    EXPECT_EQ(m.joints[1].parent, 0);
    EXPECT_EQ(m.joints[2].name, "Head");
    EXPECT_EQ(m.joints[2].parent, 1);
    EXPECT_EQ(m.joints[3].name, "LeftUpLeg");
    EXPECT_EQ(m.joints[3].parent, 0);
    EXPECT_EQ(m.joints[0].offset, glm::vec3(0, 100, 0));
    EXPECT_EQ(m.joints[0].channels.size(), 6u);
    EXPECT_EQ(m.joints[0].channels[3], BvhChannel::Zrotation);
    EXPECT_TRUE(m.joints[2].hasEndSite);
    EXPECT_EQ(m.joints[2].endSite, glm::vec3(0, 15, 0));
    EXPECT_FALSE(m.joints[1].hasEndSite);
    EXPECT_EQ(m.channelCount, 15u);
    EXPECT_EQ(m.frameCount, 3u);
    EXPECT_NEAR(m.frameTime, 0.0333333f, 1e-6f);
    EXPECT_NEAR(m.rate(), 30.0f, 0.01f);
    EXPECT_EQ(m.joints[3].firstChannel, 12u);
    EXPECT_FLOAT_EQ(m.at(1, 0), 10.0f);
    EXPECT_FLOAT_EQ(m.at(1, 3), 90.0f);
    EXPECT_FLOAT_EQ(m.at(2, 12), 90.0f);
}

TEST(Bvh, ToleratesWindowsLineEndingsAndMixamoNames) {
    std::string text = kBvh;
    std::string crlf;
    for (char c : text) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    crlf.replace(crlf.find("Hips"), 4, "mixamorig:Hips"); // the root's name only
    BvhMotion m;
    std::string error;
    ASSERT_TRUE(parseBvh(crlf, m, &error)) << error;
    EXPECT_EQ(m.joints[0].name, "mixamorig:Hips") << "a colon inside a name stays";
    EXPECT_EQ(m.frameCount, 3u);
}

TEST(Bvh, RotationsApplyInTheOrderTheChannelsListThem) {
    BvhMotion m;
    ASSERT_TRUE(parseBvh(kBvh, m));
    const ModelData model = bvhToModel(m);
    ASSERT_EQ(model.animations.size(), 1u);
    const ModelAnimation& clip = model.animations[0];
    // Hips, frame 1: Zrotation 90 (the root's first listed rotation)
    expectMat3(rotationOf(clip.frames[1][0]), glm::mat3_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1))));
    // LeftUpLeg, frame 2: Xrotation 90 listed first
    expectMat3(rotationOf(clip.frames[2][3]), glm::mat3_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(1, 0, 0))));
    // and a rotation list in the other order gives the other product
    BvhMotion both;
    std::string text = kBvh;
    const size_t at = text.rfind("0 0 0   0 0 0   0 0 0   0 0 0   90 0 0");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, std::string("0 0 0   0 0 0   0 0 0   0 0 0   90 0 0").size(), "0 0 0   30 40 0   0 0 0   0 0 0   90 45 0");
    ASSERT_TRUE(parseBvh(text, both));
    const glm::mat4 hips = bvhToModel(both).animations[0].frames[2][0];
    // Zrotation 30, Xrotation 40, Yrotation 0: R = Rz * Rx
    const glm::mat3 want = glm::mat3_cast(glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 0, 1)) * glm::angleAxis(glm::radians(40.0f), glm::vec3(1, 0, 0)));
    expectMat3(rotationOf(hips), want);
    const glm::mat4 leg = bvhToModel(both).animations[0].frames[2][3];
    // Xrotation 90, Yrotation 45: R = Rx * Ry
    expectMat3(rotationOf(leg), glm::mat3_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(1, 0, 0)) * glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0))));
}

TEST(Bvh, CentimetresBecomeMetresAndTheRootMoves) {
    BvhMotion m;
    ASSERT_TRUE(parseBvh(kBvh, m));
    const ModelData model = bvhToModel(m);
    ASSERT_EQ(model.bones.size(), 4u);
    // a 1.2 m skeleton written in cm (the hips at 100) is guessed as cm
    EXPECT_NEAR(model.bones[0].localRest[3][1], 1.0f, 1e-5f);
    EXPECT_NEAR(model.bones[1].localRest[3][1], 0.2f, 1e-5f);
    const ModelAnimation& clip = model.animations[0];
    EXPECT_NEAR(clip.sampleRate, 30.0f, 0.01f);
    EXPECT_NEAR(clip.duration, 2.0f / 30.0f, 1e-3f) << "three frames span two frame times";
    // the root's position channels add to its offset
    EXPECT_NEAR(clip.frames[1][0][3][0], 0.10f, 1e-5f);
    EXPECT_NEAR(clip.frames[1][0][3][1], 1.05f, 1e-5f);
    EXPECT_NEAR(clip.frames[1][0][3][2], -0.20f, 1e-5f);
    // metres stay metres
    BvhImportOptions o;
    o.scale = 1.0f;
    EXPECT_NEAR(bvhToModel(m, o).bones[0].localRest[3][1], 100.0f, 1e-3f);
    BvhMotion small = m;
    for (BvhJoint& j : small.joints) j.offset *= 0.01f;
    EXPECT_NEAR(bvhToModel(small).bones[0].localRest[3][1], 1.0f, 1e-5f) << "a skeleton under 3 units tall is in metres";
}

TEST(Bvh, TheSkeletonIsAModelTheRetargeterTakes) {
    BvhMotion m;
    ASSERT_TRUE(parseBvh(kBvh, m));
    const ModelData model = bvhToModel(m);
    // parents first; bind and rest agree
    glm::mat4 world[4];
    for (size_t i = 0; i < 4; ++i) {
        ASSERT_LT(model.bones[i].parent, static_cast<int>(i));
        world[i] = (model.bones[i].parent >= 0 ? world[model.bones[i].parent] : glm::mat4(1.0f)) * model.bones[i].localRest;
        const glm::mat4 id = world[i] * model.bones[i].inverseBind;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) EXPECT_NEAR(id[c][r], c == r ? 1.0f : 0.0f, 1e-4f);
    }
    EXPECT_EQ(model.findBone("Head"), 2);
    const BoneMatch match = matchBones(model, model);
    EXPECT_EQ(match.matched, 4);
    const std::vector<ModelAnimation> clips = retargetAnimations(model, model, match);
    ASSERT_EQ(clips.size(), 1u);
    EXPECT_EQ(clips[0].frames.size(), 3u);
}

TEST(Bvh, ZUpFilesTurnToYUp) {
    BvhMotion m;
    ASSERT_TRUE(parseBvh(kBvh, m));
    // a Z-up skeleton: the spine goes up the Z axis
    for (BvhJoint& j : m.joints) j.offset = glm::vec3(j.offset.x, 0.0f, j.offset.y);
    BvhImportOptions o;
    o.zUp = true;
    o.scale = 0.01f;
    const ModelData model = bvhToModel(m, o);
    EXPECT_NEAR(model.bones[1].localRest[3][1], 0.2f, 1e-5f) << "up is Y now";
    EXPECT_NEAR(model.bones[1].localRest[3][2], 0.0f, 1e-5f);
    // a turn about the file's up axis (Z) is a turn about Y
    const glm::mat3 hips = rotationOf(model.animations[0].frames[1][0]);
    expectMat3(hips, glm::mat3_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0))));
}

TEST(Bvh, SaysWhatIsWrongWithALine) {
    BvhMotion m;
    std::string error;
    auto bad = [&](const std::string& text, const std::string& expect) {
        EXPECT_FALSE(parseBvh(text, m, &error)) << expect;
        EXPECT_NE(error.find(expect), std::string::npos) << "'" << error << "' should say '" << expect << "'";
    };
    bad("", "HIERARCHY");
    bad("HIERARCHY\nMOTION\n", "no ROOT");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 3 Xrotation Yrotation Wrotation\n}\n", "line 5: unknown channel 'Wrotation'");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 x\n}\n", "line 4: 'x' is not a number");
    bad("HIERARCHY\nROOT A\n{\nCHANNELS 3 Xrotation Yrotation Zrotation\n}\n", "has no OFFSET");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\n}\n", "has no CHANNELS");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 9 Xrotation\n}\n", "0 to 6 channels");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\n", "the file ends inside joint 'A'");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\nBOGUS\n}\n", "unexpected 'BOGUS'");
    const std::string head = "HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\n}\nMOTION\n";
    bad(head + "Frames: 2\nFrame Time: 0.03\n1\n", "the file ends in frame 1");
    bad(head + "Frames: 1\nFrame Time: 0.03\n1\n2\n", "more numbers than 1 frames");
    bad(head + "Frames: 1\nFrame Time: 0\n1\n", "frame time must be above 0");
    bad(head + "Frames: 1.5\nFrame Time: 0.03\n1\n", "0 to 200000 frames");
    bad(head + "Frames: 1\nFrame Time: 0.03\nabc\n", "'abc' is not a number (frame 0)");
    bad(head + "Frames: 1\nFrame Time: 0.03\nnan\n", "not a number");
    bad("HIERARCHY\nROOT A\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\n}\n", "MOTION");
    // too many joints
    std::string many = "HIERARCHY\nROOT J0\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\n";
    for (size_t i = 1; i <= kBvhMaxJoints + 1; ++i) many += "JOINT J" + std::to_string(i) + "\n{\nOFFSET 0 0 0\nCHANNELS 1 Xrotation\n}\n";
    many += "}\nMOTION\n";
    bad(many, "more than 512 joints");
    // no crash on chopped files at every length; most of them fail to parse, which is expected, so the answer is deliberately not looked at
    const std::string good = kBvh;
    for (size_t n = 0; n < good.size(); n += 7) EXPECT_NO_FATAL_FAILURE(static_cast<void>(parseBvh(good.substr(0, n), m, &error))) << n;
}

TEST(Bvh, LoadsThroughLoadModelAndReportsAMissingFile) {
    const std::string path = writeTemp("khy_walk.bvh", kBvh);
    const ModelData viaBvh = loadBvh(path);
    EXPECT_EQ(viaBvh.animations[0].name, "khy_walk") << "the clip is named for the file";
    EXPECT_EQ(viaBvh.bones.size(), 4u);
    EXPECT_EQ(viaBvh.sourcePath, path);
    const ModelData viaLoad = loadModel(path);
    EXPECT_EQ(viaLoad.bones.size(), 4u);
    EXPECT_EQ(viaLoad.animations.size(), 1u);
    EXPECT_TRUE(viaLoad.meshes.empty());
    EXPECT_THROW(loadBvh(::testing::TempDir() + "nope.bvh"), std::runtime_error);
    const std::string broken = writeTemp("khy_broken.bvh", "HIERARCHY\nnonsense");
    try {
        loadBvh(broken);
        FAIL() << "no error";
    } catch (const std::exception& e) {
        EXPECT_NE(std::string(e.what()).find("khy_broken.bvh"), std::string::npos) << e.what();
        EXPECT_NE(std::string(e.what()).find("line"), std::string::npos) << e.what();
    }
    std::filesystem::remove(path);
    std::filesystem::remove(broken);
}

// ---- clean-up ----------------------------------------------------------------------

namespace {

std::vector<Pose> bone(size_t frames, const std::function<void(size_t, BoneTRS&)>& fn) {
    std::vector<Pose> out(frames, Pose(2));
    for (size_t f = 0; f < frames; ++f) fn(f, out[f][0]);
    return out;
}

} // namespace

TEST(MocapClean, FlipsAreFixedAndNothingElseChanges) {
    auto frames = bone(20, [](size_t f, BoneTRS& b) {
        const glm::quat q = glm::angleAxis(0.05f * static_cast<float>(f), glm::vec3(0, 1, 0));
        b.r = f % 3 == 1 ? -q : q;
    });
    MotionCleanOptions o;
    const std::vector<Pose> out = cleanMotion(frames, 30.0f, o);
    ASSERT_EQ(out.size(), 20u);
    for (size_t f = 1; f < out.size(); ++f) EXPECT_GT(glm::dot(out[f - 1][0].r, out[f][0].r), 0.99f) << f;
    // a rotation is the same rotation
    for (size_t f = 0; f < out.size(); ++f) EXPECT_NEAR(std::abs(glm::dot(out[f][0].r, frames[f][0].r)), 1.0f, 1e-5f);
}

TEST(MocapClean, ASpikeGoesAndTheMotionStays) {
    auto frames = bone(30, [](size_t f, BoneTRS& b) {
        b.t = glm::vec3(0.01f * static_cast<float>(f), 1.0f, 0.0f);
        b.r = glm::angleAxis(0.02f * static_cast<float>(f), glm::vec3(1, 0, 0));
    });
    frames[10][0].r = glm::angleAxis(2.5f, glm::vec3(0, 0, 1)) * frames[10][0].r; // a glitch
    frames[20][0].t += glm::vec3(0, 0.8f, 0);                                     // and a jump of 80 cm
    MotionCleanOptions o;
    o.spikeDegrees = 30.0f;
    o.spikeMetres = 0.2f;
    MotionCleanReport report;
    const std::vector<Pose> out = cleanMotion(frames, 30.0f, o, &report);
    EXPECT_EQ(report.spikesFixed, 2u);
    const glm::quat want = glm::angleAxis(0.02f * 10.0f, glm::vec3(1, 0, 0));
    EXPECT_LT(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(out[10][0].r, want)))) * 57.3f, 0.5f);
    EXPECT_NEAR(out[20][0].t.y, 1.0f, 1e-4f);
    EXPECT_NEAR(out[5][0].t.x, 0.05f, 1e-6f) << "frames that were fine are untouched";
}

TEST(MocapClean, SmoothingTakesTheJitterAndKeepsTheMotion) {
    std::mt19937 rng(3);
    std::normal_distribution<float> noise(0.0f, 0.01f);
    auto frames = bone(150, [&](size_t f, BoneTRS& b) {
        const float t = static_cast<float>(f) / 30.0f;
        b.t = glm::vec3(std::sin(t), 1.0f + noise(rng), noise(rng));
        b.r = glm::angleAxis(0.4f * std::sin(t) + noise(rng), glm::vec3(0, 1, 0));
    });
    MotionCleanOptions o;
    o.smoothSeconds = 0.1f;
    const std::vector<Pose> out = cleanMotion(frames, 30.0f, o);
    ASSERT_EQ(out.size(), frames.size());
    double rawJitter = 0.0, cleanJitter = 0.0;
    for (size_t f = 10; f < 140; ++f) {
        rawJitter += static_cast<double>(std::abs(frames[f][0].t.y - 1.0f));
        cleanJitter += static_cast<double>(std::abs(out[f][0].t.y - 1.0f));
    }
    EXPECT_LT(cleanJitter, rawJitter * 0.5) << "the noise is much smaller";
    for (size_t f = 10; f < 140; ++f) {
        const float t = static_cast<float>(f) / 30.0f;
        EXPECT_NEAR(out[f][0].t.x, std::sin(t), 0.03f) << "the swing is kept";
    }
    // rotations stay unit
    for (const Pose& p : out) EXPECT_NEAR(glm::length(p[0].r), 1.0f, 1e-4f);
}

TEST(MocapClean, TrimAndResample) {
    auto frames = bone(61, [](size_t f, BoneTRS& b) { b.t = glm::vec3(static_cast<float>(f), 0, 0); }); // 2 s at 30 fps
    MotionCleanOptions trim;
    trim.trimStart = 0.5f;
    trim.trimEnd = 0.5f;
    const std::vector<Pose> cut = cleanMotion(frames, 30.0f, trim);
    ASSERT_EQ(cut.size(), 31u);
    EXPECT_FLOAT_EQ(cut.front()[0].t.x, 15.0f);
    EXPECT_FLOAT_EQ(cut.back()[0].t.x, 45.0f);
    MotionCleanOptions down;
    down.resampleRate = 15.0f;
    MotionCleanReport report;
    const std::vector<Pose> half = cleanMotion(frames, 30.0f, down, &report);
    ASSERT_EQ(half.size(), 31u);
    EXPECT_FLOAT_EQ(report.sampleRate, 15.0f);
    EXPECT_NEAR(half[3][0].t.x, 6.0f, 1e-4f) << "the same moment (0.2 s)";
    MotionCleanOptions up;
    up.resampleRate = 60.0f;
    const std::vector<Pose> twice = cleanMotion(frames, 30.0f, up);
    ASSERT_EQ(twice.size(), 121u);
    EXPECT_NEAR(twice[1][0].t.x, 0.5f, 1e-4f) << "halfway between two frames";
    // trimming everything away is refused (nothing is cut)
    MotionCleanOptions all;
    all.trimStart = 5.0f;
    EXPECT_EQ(cleanMotion(frames, 30.0f, all).size(), 61u);
}

TEST(MocapClean, InPlaceTakesTheHorizontalTravelOut) {
    auto frames = bone(30, [](size_t f, BoneTRS& b) { b.t = glm::vec3(0.1f + 0.03f * static_cast<float>(f), 1.0f + 0.01f * std::sin(static_cast<float>(f)), 0.2f + 0.02f * static_cast<float>(f)); });
    MotionCleanOptions o;
    o.inPlaceBone = 0;
    MotionCleanReport report;
    const std::vector<Pose> out = cleanMotion(frames, 30.0f, o, &report);
    EXPECT_NEAR(report.travel.x, 0.03f * 29.0f, 1e-5f);
    EXPECT_NEAR(report.travel.z, 0.02f * 29.0f, 1e-5f);
    EXPECT_EQ(report.travel.y, 0.0f);
    for (size_t f = 0; f < out.size(); ++f) {
        EXPECT_NEAR(out[f][0].t.x, 0.1f, 1e-6f);
        EXPECT_NEAR(out[f][0].t.z, 0.2f, 1e-6f);
        EXPECT_NEAR(out[f][0].t.y, frames[f][0].t.y, 1e-6f) << "the bounce stays";
    }
    MotionCleanOptions none;
    none.inPlaceBone = 5; // no such bone
    EXPECT_NO_FATAL_FAILURE(cleanMotion(frames, 30.0f, none));
}

TEST(MocapClean, LoopBlendMakesTheEndFlowIntoTheStart) {
    // a swing that does not come back: the end is far from the start
    auto frames = bone(61, [](size_t f, BoneTRS& b) { b.r = glm::angleAxis(0.02f * static_cast<float>(f), glm::vec3(0, 0, 1)); });
    MotionCleanOptions o;
    o.loopBlendSeconds = 0.5f; // 15 frames
    MotionCleanReport report;
    const std::vector<Pose> loop = cleanMotion(frames, 30.0f, o, &report);
    ASSERT_EQ(loop.size(), 61u - 15u);
    EXPECT_EQ(report.framesAfter, 46u);
    auto angle = [](const glm::quat& a, const glm::quat& b) {
        const glm::quat d = a * glm::conjugate(b);
        return 2.0f * std::atan2(glm::length(glm::vec3(d.x, d.y, d.z)), std::abs(d.w)) * 57.3f;
    };
    // consecutive frames differ by about the same small step everywhere, including from the last to the first
    const float step = angle(loop[10][0].r, loop[11][0].r);
    EXPECT_LT(angle(loop.back()[0].r, loop.front()[0].r), step * 3.0f) << "no jump at the join";
    // without it the join is a big jump
    const float jump = angle(frames.back()[0].r, frames.front()[0].r);
    EXPECT_GT(jump, 60.0f);
    // too short to blend: left alone
    MotionCleanOptions big;
    big.loopBlendSeconds = 5.0f;
    EXPECT_EQ(cleanMotion(frames, 30.0f, big).size(), 61u);
}

TEST(MocapClean, ACleanedModelClipKeepsItsShape) {
    BvhMotion m;
    ASSERT_TRUE(parseBvh(kBvh, m));
    const ModelData model = bvhToModel(m);
    MotionCleanOptions o;
    o.resampleRate = 60.0f;
    MotionCleanReport report;
    const ModelAnimation out = cleanAnimation(model.animations[0], o, &report);
    EXPECT_EQ(out.name, model.animations[0].name);
    EXPECT_FLOAT_EQ(out.sampleRate, 60.0f);
    EXPECT_EQ(out.frames.size(), 5u) << "three frames at 30 fps over 2/30 s: five at 60 fps";
    EXPECT_NEAR(out.duration, 4.0f / 60.0f, 1e-4f);
    ASSERT_EQ(out.frames[0].size(), 4u);
    // the first frame is the first frame
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(out.frames[0][0][c][r], model.animations[0].frames[0][0][c][r], 1e-5f);
    // a looped one: duration spans every frame
    MotionCleanOptions loopy;
    std::vector<Pose> many(40, Pose(1));
    ModelAnimation long_;
    long_.sampleRate = 30.0f;
    for (const Pose& p : many) {
        long_.frames.emplace_back();
        poseToLocals(p, long_.frames.back());
    }
    loopy.loopBlendSeconds = 0.2f;
    const ModelAnimation looped = cleanAnimation(long_, loopy);
    EXPECT_EQ(looped.frames.size(), 34u);
    EXPECT_NEAR(looped.duration, 34.0f / 30.0f, 1e-4f) << "a loop plays its last frame into its first";
}

// CMU-style BVH names (Mixamo's, without its prefix) match the engine's
// skeletons, so a capture retargets onto UAL and Synty characters.
TEST(Bvh, CmuNamesMatchTheEnginesBones) {
    EXPECT_EQ(khy::canonicalBoneName("Hips"), khy::canonicalBoneName("pelvis"));
    EXPECT_EQ(khy::canonicalBoneName("LeftUpLeg"), khy::canonicalBoneName("thigh_l"));
    EXPECT_EQ(khy::canonicalBoneName("RightLeg"), khy::canonicalBoneName("calf_r"));
    EXPECT_EQ(khy::canonicalBoneName("LeftForeArm"), khy::canonicalBoneName("lowerarm_l"));
    EXPECT_EQ(khy::canonicalBoneName("RightArm"), khy::canonicalBoneName("upperarm_r"));
    EXPECT_EQ(khy::canonicalBoneName("Spine1"), khy::canonicalBoneName("spine_02"));
    EXPECT_EQ(khy::canonicalBoneName("LeftToeBase"), khy::canonicalBoneName("ball_l"));
}

// ---- foot contacts ---------------------------------------------------------------------

namespace {

// A walker with CMU's leg names: hips, then thigh, calf and foot on each side
// (legs 0.88 m, hips 0.8 m up), walking 1 m/s along +Z, each foot on the ground 60 % of a
// one-second stride. While a foot is down the capture lets it skate 3 cm
// forward and wobble a millimetre, as a noisy suit does.
struct Walker {
    static constexpr float kRate = 60.0f, kSpeed = 1.0f, kSeconds = 3.0f;
    ModelData model;
    std::vector<Pose> frames;
    std::vector<TwoBoneChain> legs;

    static float offset(size_t foot) { return foot == 0 ? 0.0f : 0.5f; }
    // The stride phase (0-1) and whether the foot is down then.
    static float phase(size_t foot, float t) {
        const float c = t + offset(foot);
        return c - std::floor(c);
    }
    static bool stance(size_t foot, float t) { return phase(foot, t) < 0.6f; }

    Walker() {
        auto add = [&](const char* name, int parent, glm::vec3 t) {
            ModelBone b;
            b.name = name;
            b.parent = parent;
            b.localRest = glm::translate(glm::mat4(1.0f), t);
            model.bones.push_back(b);
        };
        add("Hips", -1, { 0.0f, 0.8f, 0.0f });
        add("LeftUpLeg", 0, { 0.1f, 0.0f, 0.0f });
        add("LeftLeg", 1, { 0.0f, -0.45f, 0.0f });
        add("LeftFoot", 2, { 0.0f, -0.43f, 0.0f });
        add("RightUpLeg", 0, { -0.1f, 0.0f, 0.0f });
        add("RightLeg", 4, { 0.0f, -0.45f, 0.0f });
        add("RightFoot", 5, { 0.0f, -0.43f, 0.0f });
        legs = { { 1, 2, 3 }, { 4, 5, 6 } };
        const size_t n = static_cast<size_t>(kSeconds * kRate) + 1;
        for (size_t i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / kRate;
            Pose p(model.bones.size());
            for (size_t b = 0; b < p.size(); ++b) p[b].t = glm::vec3(model.bones[b].localRest[3]);
            p[0].t.z = kSpeed * t;
            for (size_t k = 0; k < 2; ++k) {
                const float c = t + offset(k), u = c - std::floor(c);
                const float plant = kSpeed * (std::floor(c) - offset(k) + 0.3f); // under the hips mid-stance
                glm::vec3 foot(k == 0 ? 0.1f : -0.1f, 0.05f, plant);
                if (u < 0.6f) {
                    foot.z += 0.03f * (u / 0.6f) - 0.015f;
                    foot.x += 0.001f * std::sin(static_cast<float>(i) * 1.7f + static_cast<float>(k));
                    foot.y += 0.001f * std::sin(static_cast<float>(i) * 2.3f);
                } else {
                    const float s0 = (u - 0.6f) / 0.4f, s = s0 * s0 * (3.0f - 2.0f * s0);
                    foot.z = plant + 0.015f + (kSpeed - 0.03f) * s;
                    foot.y += 0.12f * std::sin(3.14159265f * s0);
                }
                const glm::vec3 hip(p[0].t + p[static_cast<size_t>(legs[k].upper)].t);
                solveTwoBone(model, p, legs[k], foot, hip + glm::vec3(0.0f, -0.4f, 0.5f));
            }
            frames.push_back(std::move(p));
        }
    }
    glm::vec3 footAt(const Pose& p, size_t k) const { return glm::vec3(poseToModel(model, p)[static_cast<size_t>(legs[k].end)][3]); }
    glm::quat footTurn(const Pose& p, size_t k) const { return glm::quat_cast(glm::mat3(poseToModel(model, p)[static_cast<size_t>(legs[k].end)])); }
    MotionCleanOptions options() const {
        MotionCleanOptions o;
        o.skeleton = &model;
        o.feet = legs;
        return o;
    }
};

} // namespace

TEST(MocapFeet, FootChainsFindAPersonsLegsByName) {
    const Walker w;
    const std::vector<TwoBoneChain> legs = footChains(w.model);
    ASSERT_EQ(legs.size(), 2u);
    EXPECT_EQ(legs[0].upper, 1);
    EXPECT_EQ(legs[0].lower, 2);
    EXPECT_EQ(legs[0].end, 3) << "left first";
    EXPECT_EQ(legs[1].end, 6);
    ModelData armless;
    armless.bones.resize(1);
    armless.bones[0].name = "Hips";
    EXPECT_TRUE(footChains(armless).empty());
}

TEST(MocapFeet, PlantedFeetStopSkatingAndTheSwingIsLeftAlone) {
    const Walker w;
    MotionCleanReport rep;
    const std::vector<Pose> out = cleanMotion(w.frames, Walker::kRate, w.options(), &rep);
    ASSERT_EQ(out.size(), w.frames.size());
    EXPECT_GE(rep.footContacts, 6u) << "three steps a foot in three seconds";
    EXPECT_LE(rep.footContacts, 8u);
    EXPECT_GT(rep.footSlideBefore, 0.012f) << "the capture skated about 1.5 cm either way";
    EXPECT_LT(rep.footSlideAfter, 0.001f);
    EXPECT_GT(rep.footFramesLocked, 150u);

    for (size_t k = 0; k < 2; ++k) {
        // each stance's middle: the foot stands on one spot (it skated 3 cm before)
        for (const float start : khy::stepsBelow<float>(-Walker::offset(k), Walker::kSeconds, 1.0f)) {
            const float a = std::max(start + 0.15f, 0.15f), b = std::min(start + 0.45f, Walker::kSeconds - 0.1f);
            if (b - a < 0.2f) continue;
            float spreadBefore = 0.0f, spreadAfter = 0.0f;
            const size_t i0 = static_cast<size_t>(a * Walker::kRate), i1 = static_cast<size_t>(b * Walker::kRate);
            const glm::vec3 first = w.footAt(out[i0], k), firstBefore = w.footAt(w.frames[i0], k);
            for (size_t i = i0; i <= i1; ++i) {
                spreadAfter = std::max(spreadAfter, glm::length(w.footAt(out[i], k) - first));
                spreadBefore = std::max(spreadBefore, glm::length(w.footAt(w.frames[i], k) - firstBefore));
                // the foot keeps the way it was turned (IK turned the leg, not the foot)
                EXPECT_GT(std::abs(glm::dot(w.footTurn(out[i], k), w.footTurn(w.frames[i], k))), 0.99999f) << "foot " << k << " frame " << i;
            }
            EXPECT_GT(spreadBefore, 0.01f) << "foot " << k << " stance at " << start;
            EXPECT_LT(spreadAfter, 0.001f) << "foot " << k << " stance at " << start;
        }
        // mid-swing, away from any contact and its blend: untouched
        for (size_t i = 0; i < out.size(); ++i) {
            const float u = Walker::phase(k, static_cast<float>(i) / Walker::kRate);
            if (u > 0.78f && u < 0.85f) {
                EXPECT_LT(glm::length(w.footAt(out[i], k) - w.footAt(w.frames[i], k)), 1e-5f) << "foot " << k << " frame " << i;
            }
        }
    }
    // IK only turns bones: every bone keeps its length and the hips their path
    for (size_t i = 0; i < out.size(); ++i)
        for (size_t b = 0; b < out[i].size(); ++b) EXPECT_LT(glm::length(out[i][b].t - w.frames[i][b].t), 1e-6f) << i << " " << b;
}

TEST(MocapFeet, NothingHappensWithoutLegsOrASkeleton) {
    const Walker w;
    MotionCleanOptions noLegs = w.options();
    noLegs.feet.clear();
    MotionCleanOptions noSkeleton = w.options();
    noSkeleton.skeleton = nullptr;
    MotionCleanOptions wrongSkeleton = w.options();
    ModelData small;
    small.bones.resize(2);
    small.bones[1].parent = 0;
    wrongSkeleton.skeleton = &small; // its legs are out of range: ignored
    for (const MotionCleanOptions& o : { noLegs, noSkeleton, wrongSkeleton }) {
        MotionCleanReport rep;
        const std::vector<Pose> out = cleanMotion(w.frames, Walker::kRate, o, &rep);
        EXPECT_EQ(rep.footContacts, 0u);
        for (size_t i = 0; i < out.size(); ++i)
            for (size_t b = 0; b < out[i].size(); ++b) EXPECT_GT(std::abs(glm::dot(out[i][b].r, w.frames[i][b].r)), 0.999999f);
    }
    // a foot that never stops (all swing) is never held
    MotionCleanOptions strict = w.options();
    strict.footSpeed = 0.001f;
    MotionCleanReport rep;
    cleanMotion(w.frames, Walker::kRate, strict, &rep);
    EXPECT_EQ(rep.footContacts, 0u);
}

TEST(MocapFeet, FeetLockOnTheWalkThenTheWalkComesOutInPlace) {
    const Walker w;
    // as a model clip, the way models.retarget{feet = true, inPlace = true} runs it
    ModelAnimation clip;
    clip.sampleRate = Walker::kRate;
    clip.duration = Walker::kSeconds;
    for (const Pose& p : w.frames) {
        clip.frames.emplace_back();
        poseToLocals(p, clip.frames.back());
    }
    MotionCleanOptions o = w.options();
    o.inPlaceBone = 0;
    MotionCleanReport rep;
    const ModelAnimation out = cleanAnimation(clip, o, &rep);
    EXPECT_LT(rep.footSlideAfter, 0.001f);
    EXPECT_NEAR(rep.travel.z, Walker::kSpeed * Walker::kSeconds, 1e-3f);
    // in place, a planted foot slides back under the body at exactly the walking speed
    const size_t i0 = static_cast<size_t>(1.15f * Walker::kRate), i1 = static_cast<size_t>(1.45f * Walker::kRate); // foot 0's second stance
    auto footZ = [&](size_t i) {
        Pose p(out.frames[i].size());
        for (size_t b = 0; b < p.size(); ++b) {
            p[b].t = glm::vec3(out.frames[i][b][3]);
            p[b].r = glm::quat_cast(glm::mat3(out.frames[i][b]));
        }
        return w.footAt(p, 0).z;
    };
    const float speed = (footZ(i0) - footZ(i1)) / (static_cast<float>(i1 - i0) / Walker::kRate);
    EXPECT_NEAR(speed, Walker::kSpeed, 0.01f);
}

// ---- G995: the body capture tool's clips ------------------------------------------------------------------------

// tools/body/capture_body.py writes the engine's own bone names, so a capture's clip goes onto any character by name.
// tests/data/capture_body_selftest.bvh is three frames of its --selftest (frames 0, 22 and 68 of the made-up motion):
// in frame 1 the left arm is raised 60 degrees and its fingers make a fist, in frame 2 it is out level, elbow bent,
// fingers open; the right arm stays raised (to 40-70 degrees). The file lists its joints depth first: a frame's numbers
// follow that order (the tool once wrote them in its own list order, and the right arm swung where it should rise).
TEST(Bvh, ABodyCaptureGoesOntoAUbcBodyWithItsArmsAndFingers) {
    namespace fs = std::filesystem;
    const fs::path source(KHY_SOURCE_DIR);
    const ModelData mocap = loadBvh((source / "tests/data/capture_body_selftest.bvh").string());
    ASSERT_EQ(mocap.bones.size(), 52u);
    ASSERT_EQ(mocap.animations.size(), 1u);
    ASSERT_EQ(mocap.animations[0].frames.size(), 3u);
    for (const auto& b : mocap.bones) EXPECT_TRUE(isHumanBoneName(canonicalBoneName(b.name))) << b.name << " is not one of the engine's bones";

    const fs::path bodyFile = source / "assets/bodies/ubc_female/Superhero_Female_FullBody.fbx";
    ASSERT_TRUE(fs::exists(bodyFile)) << bodyFile;
    const ModelData body = loadModel(bodyFile.string());
    const BoneMatch match = matchBones(mocap, body);
    // Every bone the body has that the capture has too is driven by it.
    int bodyHuman = 0;
    for (size_t i = 0; i < body.bones.size(); ++i) {
        const std::string name = canonicalBoneName(body.bones[i].name);
        if (!isHumanBoneName(name) || mocap.findBone(name) < 0) continue;
        ++bodyHuman;
        EXPECT_GE(match.sourceOf[i], 0) << body.bones[i].name << " found no bone in the capture";
    }
    EXPECT_GE(bodyHuman, 40) << "the UBC body should share the arms, legs, spine and fingers";
    const std::vector<ModelAnimation> clips = retargetAnimations(mocap, body, match);
    ASSERT_EQ(clips.size(), 1u);
    ASSERT_EQ(clips[0].frames.size(), 3u);

    // Where a bone of the body is in a frame of the clip (model space).
    auto at = [&](size_t frame, const char* key) {
        const int bone = boneOfKey(body, key);
        EXPECT_GE(bone, 0) << key;
        std::vector<glm::mat4> world(body.bones.size());
        for (size_t i = 0; i < body.bones.size(); ++i) {
            const int p = body.bones[i].parent;
            world[i] = (p >= 0 ? world[size_t(p)] : glm::mat4(1.0f)) * clips[0].frames[frame][i];
        }
        return bone >= 0 ? glm::vec3(world[size_t(bone)][3]) : glm::vec3(0.0f);
    };
    // Heights measured against the body's own size: the clip is centimetres, the body may be in other units.
    const float arm = glm::length(at(0, "hand_l") - at(0, "upperarm_l"));
    ASSERT_GT(arm, 0.0f);
    EXPECT_GT((at(1, "hand_l").y - at(1, "upperarm_l").y) / arm, 0.5f) << "frame 1: the left hand is raised";
    EXPECT_LT(std::fabs(at(2, "hand_l").y - at(2, "upperarm_l").y) / arm, 0.25f) << "frame 2: the left arm is out level";
    for (size_t f = 0; f < 3; ++f) EXPECT_GT((at(f, "hand_r").y - at(f, "upperarm_r").y) / arm, 0.4f) << "frame " << f << ": the right arm is raised";
    // The fist: the left index finger's last bone comes in towards the wrist.
    const float fist = glm::length(at(1, "index_03_l") - at(1, "hand_l")), open = glm::length(at(2, "index_03_l") - at(2, "hand_l"));
    EXPECT_LT(fist, open * 0.85f) << "frame 1 makes a fist, frame 2 opens the hand";
}
