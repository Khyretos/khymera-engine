#include "khy/FaceCapture.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

// A model with `bones` bones and nothing else (faceClip only reads the bones' rest pose).
khy::ModelData boneModel(size_t bones) {
    khy::ModelData m;
    m.bones.resize(bones);
    for (size_t b = 0; b < bones; ++b) m.bones[b].localRest[3] = glm::vec4(0.0f, float(b), 0.0f, 1.0f);
    return m;
}

float shape(const std::array<float, khy::kFaceShapes>& w, const char* name) {
    const int i = khy::faceShapeIndex(name);
    EXPECT_GE(i, 0) << name;
    return i >= 0 ? w[size_t(i)] : -1.0f;
}

const khy::FaceRetarget::Row* rowFor(const khy::FaceRetarget& t, const std::string& from) {
    for (const khy::FaceRetarget::Row& r : t.rows)
        if (r.from == from) return &r;
    return nullptr;
}

} // namespace

// The 68 shapes of XR_ANDROID_face_tracking, in the spec's order: each once, found by name however it is spelt.
TEST(FaceCapture, The68OpenXrShapesInTheSpecsOrder) {
    const auto& names = khy::faceShapeNames();
    ASSERT_EQ(names.size(), 68u);
    EXPECT_STREQ(names[0], "browLowererL");
    EXPECT_STREQ(names[24], "jawDrop");
    EXPECT_STREQ(names[50], "lipsToward");
    EXPECT_STREQ(names[63], "tongueOut");
    EXPECT_STREQ(names[67], "tongueDown");
    std::set<std::string> seen(names.begin(), names.end());
    EXPECT_EQ(seen.size(), 68u);
    for (size_t i = 0; i < names.size(); ++i) EXPECT_EQ(khy::faceShapeIndex(names[i]), int(i)) << names[i];
    EXPECT_EQ(khy::faceShapeIndex("JAW_DROP"), 24);
    EXPECT_EQ(khy::faceShapeIndex("jaw-drop"), 24);
    EXPECT_EQ(khy::faceShapeIndex("jawOpen"), -1); // ARKit's name, not OpenXR's
    // Regions: the spec's three.
    EXPECT_EQ(khy::faceShapeRegion(size_t(khy::faceShapeIndex("eyesClosedL"))), khy::FaceRegion::UpperLeft);
    EXPECT_EQ(khy::faceShapeRegion(size_t(khy::faceShapeIndex("browLowererR"))), khy::FaceRegion::UpperRight);
    EXPECT_EQ(khy::faceShapeRegion(size_t(khy::faceShapeIndex("jawDrop"))), khy::FaceRegion::Lower);
    // The mirror: each shape's other side, middle ones themselves, and twice is back.
    auto mirrorOf = [](const char* n) { return std::string(khy::faceShapeNames()[khy::faceShapeMirror(size_t(khy::faceShapeIndex(n)))]); };
    EXPECT_EQ(mirrorOf("eyesClosedL"), "eyesClosedR");
    EXPECT_EQ(mirrorOf("eyesLookLeftL"), "eyesLookRightR");
    EXPECT_EQ(mirrorOf("lipFunnelerLB"), "lipFunnelerRB");
    EXPECT_EQ(mirrorOf("jawSidewaysLeft"), "jawSidewaysRight");
    EXPECT_EQ(mirrorOf("mouthRight"), "mouthLeft");
    EXPECT_EQ(mirrorOf("chinRaiserB"), "chinRaiserB");
    EXPECT_EQ(mirrorOf("jawDrop"), "jawDrop");
    for (size_t i = 0; i < khy::kFaceShapes; ++i) EXPECT_EQ(khy::faceShapeMirror(khy::faceShapeMirror(i)), i) << names[i];
}

// MediaPipe's and Apple's 52 names become the OpenXR shapes they stand for.
TEST(FaceCapture, ArkitNamesBecomeOpenXrShapes) {
    std::array<float, khy::kFaceShapes> w{};
    EXPECT_TRUE(khy::addArkitShape("jawOpen", 0.6f, w));
    EXPECT_TRUE(khy::addArkitShape("browInnerUp", 0.4f, w));
    EXPECT_TRUE(khy::addArkitShape("mouthFunnel", 0.3f, w));
    EXPECT_TRUE(khy::addArkitShape("eye_blink_left", 1.0f, w)); // spelling ignored
    EXPECT_TRUE(khy::addArkitShape("_neutral", 1.0f, w));       // known, moves nothing
    EXPECT_FALSE(khy::addArkitShape("smile", 1.0f, w));
    EXPECT_FLOAT_EQ(shape(w, "jawDrop"), 0.6f);
    EXPECT_FLOAT_EQ(shape(w, "innerBrowRaiserL"), 0.4f);
    EXPECT_FLOAT_EQ(shape(w, "innerBrowRaiserR"), 0.4f);
    for (const char* n : { "lipFunnelerLB", "lipFunnelerLT", "lipFunnelerRB", "lipFunnelerRT" }) EXPECT_FLOAT_EQ(shape(w, n), 0.3f) << n;
    EXPECT_FLOAT_EQ(shape(w, "eyesClosedL"), 1.0f);
    EXPECT_FLOAT_EQ(shape(w, "eyesClosedR"), 0.0f);
    float sum = 0.0f;
    for (const float v : w) sum += v;
    EXPECT_NEAR(sum, 0.6f + 0.8f + 1.2f + 1.0f, 1e-5f); // nothing else moved
}

// A take file: columns by name (OpenXR or ARKit, others ignored), frames resampled from a time column, and the
// confidences read; written back and read again it is the same text.
TEST(FaceCapture, ReadsATakeByColumnNameAndWritesItBackTheSame) {
    const std::string csv =
        "# khy face take 1, rate 10, source mediapipe\n"
        "time,jawOpen,eyesClosedL,somethingElse,confLower,confUpperL,confUpperR\n"
        "0.00,0.0,1.0,7,1,1,1\n"
        "0.05,0.5,1.0,7,1,1,1\n" // between frames: resampled away
        "0.10,1.0,0.0,7,0.2,1,1\n"
        "0.20,0.4,0.0,7,1,1,1\n";
    khy::FaceTake take;
    std::string error;
    ASSERT_TRUE(khy::readFaceTake(csv, take, &error)) << error;
    EXPECT_EQ(take.source, "mediapipe");
    EXPECT_FLOAT_EQ(take.rate, 10.0f);
    ASSERT_EQ(take.frames.size(), 3u); // 0, 0.1, 0.2 s
    EXPECT_NEAR(take.duration(), 0.2f, 1e-6f);
    EXPECT_NEAR(shape(take.frames[0], "jawDrop"), 0.0f, 1e-5f);
    EXPECT_NEAR(shape(take.frames[1], "jawDrop"), 1.0f, 1e-5f);
    EXPECT_NEAR(shape(take.frames[2], "jawDrop"), 0.4f, 1e-5f);
    EXPECT_NEAR(shape(take.frames[0], "eyesClosedL"), 1.0f, 1e-5f);
    ASSERT_EQ(take.confidence.size(), 3u);
    EXPECT_NEAR(take.confidence[1][0], 0.2f, 1e-5f);
    // Holding: frame 1's lower face is unsure, so it keeps frame 0's (the jaw stays shut); the eyes are sure.
    khy::FaceTake held = take;
    khy::holdUnconfidentFaceRegions(held, 0.3f);
    EXPECT_NEAR(shape(held.frames[1], "jawDrop"), 0.0f, 1e-5f);
    EXPECT_NEAR(shape(held.frames[1], "eyesClosedL"), 0.0f, 1e-5f);
    EXPECT_NEAR(shape(held.frames[2], "jawDrop"), 0.4f, 1e-5f);
    // Round trip.
    const std::string written = khy::writeFaceTake(take);
    khy::FaceTake again;
    ASSERT_TRUE(khy::readFaceTake(written, again, &error)) << error;
    EXPECT_EQ(khy::writeFaceTake(again), written);
    // No time column: one frame per line at the rate. No shape column: refused.
    khy::FaceTake plain;
    ASSERT_TRUE(khy::readFaceTake("jawDrop\n0.1\n0.2\n", plain, &error)) << error;
    EXPECT_EQ(plain.frames.size(), 2u);
    EXPECT_FLOAT_EQ(plain.rate, 30.0f);
    EXPECT_FALSE(khy::readFaceTake("time,foo\n0,1\n", plain, &error));
    EXPECT_FALSE(error.empty());
}

// The guess finds each shape on a character by the names its rig uses: OpenXR, ARKit (half of each side for a
// two-to-one shape) or VRoid.
TEST(FaceCapture, GuessFindsTheShapesUnderTheRigsOwnNames) {
    const khy::FaceRetarget openXr = khy::guessFaceRetarget({ "jawDrop", "eyesClosedL", "eyesClosedR" });
    ASSERT_NE(rowFor(openXr, "jawDrop"), nullptr);
    EXPECT_EQ(rowFor(openXr, "jawDrop")->to, "jawDrop");
    EXPECT_EQ(khy::faceShapesUnmapped(openXr).size(), 65u);

    const khy::FaceRetarget arkit = khy::guessFaceRetarget({ "jawOpen", "browInnerUp", "EyeBlink_Left", "mouthSmileLeft" });
    ASSERT_NE(rowFor(arkit, "jawDrop"), nullptr);
    EXPECT_EQ(rowFor(arkit, "jawDrop")->to, "jawOpen");
    EXPECT_FLOAT_EQ(rowFor(arkit, "jawDrop")->scale, 1.0f);
    ASSERT_NE(rowFor(arkit, "innerBrowRaiserL"), nullptr);
    EXPECT_EQ(rowFor(arkit, "innerBrowRaiserL")->to, "browInnerUp");
    EXPECT_FLOAT_EQ(rowFor(arkit, "innerBrowRaiserL")->scale, 0.5f);
    EXPECT_FLOAT_EQ(rowFor(arkit, "innerBrowRaiserR")->scale, 0.5f);
    ASSERT_NE(rowFor(arkit, "eyesClosedL"), nullptr);
    EXPECT_EQ(rowFor(arkit, "eyesClosedL")->to, "EyeBlink_Left"); // the model's own spelling
    EXPECT_EQ(rowFor(arkit, "eyesClosedR"), nullptr);

    // A VRoid file's own spelling: the mesh and material before the Fcl_ name (assets/anime/HairSample_Female.vrm).
    const khy::FaceRetarget prefixed = khy::guessFaceRetarget(
        { "Face.M_F00_000_00_Fcl_EYE_Close_L", "Face.M_F00_000_00_Fcl_EYE_Close_R", "Face.M_F00_000_00_Fcl_MTH_A", "Face.M_F00_000_00_Fcl_MTH_Joy" });
    ASSERT_NE(rowFor(prefixed, "jawDrop"), nullptr);
    EXPECT_EQ(rowFor(prefixed, "jawDrop")->to, "Face.M_F00_000_00_Fcl_MTH_A");
    ASSERT_NE(rowFor(prefixed, "eyesClosedL"), nullptr);
    EXPECT_EQ(rowFor(prefixed, "eyesClosedL")->to, "Face.M_F00_000_00_Fcl_EYE_Close_L");
    ASSERT_NE(rowFor(prefixed, "lipCornerPullerR"), nullptr);
    EXPECT_EQ(rowFor(prefixed, "lipCornerPullerR")->to, "Face.M_F00_000_00_Fcl_MTH_Joy");

    const khy::FaceRetarget vroid = khy::guessFaceRetarget({ "Fcl_EYE_Close_L", "Fcl_EYE_Close_R", "Fcl_MTH_A", "Fcl_MTH_U" });
    EXPECT_EQ(rowFor(vroid, "eyesClosedR")->to, "Fcl_EYE_Close_R");
    EXPECT_EQ(rowFor(vroid, "jawDrop")->to, "Fcl_MTH_A");
    EXPECT_FLOAT_EQ(rowFor(vroid, "lipPuckerL")->scale, 0.5f);
    const std::vector<std::string> morphs = khy::faceRetargetMorphs(vroid);
    EXPECT_EQ(morphs, (std::vector<std::string>{ "Fcl_EYE_Close_L", "Fcl_EYE_Close_R", "Fcl_MTH_A", "Fcl_MTH_U" }));

    // One frame: both puckers half each make the whole U; sums clamp at 1; mirror swaps the eyes.
    std::array<float, khy::kFaceShapes> w{};
    w[size_t(khy::faceShapeIndex("lipPuckerL"))] = 1.0f;
    w[size_t(khy::faceShapeIndex("lipPuckerR"))] = 1.0f;
    w[size_t(khy::faceShapeIndex("eyesClosedL"))] = 0.8f;
    w[size_t(khy::faceShapeIndex("jawDrop"))] = 0.5f;
    khy::FaceRetarget twice = vroid;
    twice.rows.push_back({ "jawDrop", "Fcl_MTH_A", 3.0f });
    std::vector<float> f = khy::retargetFaceFrame(w, twice, morphs);
    EXPECT_FLOAT_EQ(f[0], 0.8f);
    EXPECT_FLOAT_EQ(f[1], 0.0f);
    EXPECT_FLOAT_EQ(f[2], 1.0f); // 0.5 + 1.5, clamped
    EXPECT_FLOAT_EQ(f[3], 1.0f);
    twice.mirror = true;
    f = khy::retargetFaceFrame(w, twice, morphs);
    EXPECT_FLOAT_EQ(f[0], 0.0f);
    EXPECT_FLOAT_EQ(f[1], 0.8f);
}

// The table saved as JSON reads back the same; rows naming no OpenXR shape are dropped, spellings made canonical.
TEST(FaceCapture, RetargetTableRoundTrips) {
    khy::FaceRetarget t = khy::guessFaceRetarget({ "jawOpen", "eyeBlinkLeft", "eyeBlinkRight" });
    t.mirror = true;
    t.smoothing = 0.1f;
    const std::string json = khy::writeFaceRetarget(t);
    khy::FaceRetarget back;
    std::string error;
    ASSERT_TRUE(khy::readFaceRetarget(json, back, &error)) << error;
    EXPECT_EQ(khy::writeFaceRetarget(back), json);
    EXPECT_TRUE(back.mirror);
    ASSERT_TRUE(khy::readFaceRetarget(R"({"rows":[{"from":"JAW_DROP","to":"A"},{"from":"nope","to":"B"},{"from":"jawThrust","to":""}]})", back, &error));
    ASSERT_EQ(back.rows.size(), 1u);
    EXPECT_EQ(back.rows[0].from, "jawDrop");
    EXPECT_FLOAT_EQ(back.rows[0].scale, 1.0f);
    EXPECT_FALSE(khy::readFaceRetarget("[1,2]", back, &error));
    EXPECT_FALSE(khy::readFaceRetarget("not json", back, &error));
}

// The baked clip: the character's morphs per frame (smoothed with no lag: a step stays centred), the rest pose for
// every bone, and saved and read back as a face clip it is the same.
TEST(FaceCapture, BakesATakeIntoAClipThatSavesAndLoads) {
    khy::FaceTake take;
    take.rate = 30.0f;
    take.frames.resize(61);
    for (size_t f = 30; f < take.frames.size(); ++f) take.frames[f][size_t(khy::faceShapeIndex("jawDrop"))] = 1.0f; // the jaw drops at 1 s
    const khy::ModelData model = boneModel(3);
    khy::FaceRetarget table = khy::guessFaceRetarget({ "jawOpen", "eyeBlinkLeft" });
    table.smoothing = 0.0f;
    const khy::ModelAnimation raw = khy::faceClip(take, table, model, "talk");
    EXPECT_EQ(raw.name, "talk");
    EXPECT_FLOAT_EQ(raw.sampleRate, 30.0f);
    EXPECT_NEAR(raw.duration, 2.0f, 1e-5f);
    ASSERT_EQ(raw.morphNames, (std::vector<std::string>{ "eyeBlinkLeft", "jawOpen" })); // the rows' order: OpenXR order
    ASSERT_EQ(raw.morphFrames.size(), 61u);
    ASSERT_EQ(raw.frames.size(), 61u);
    for (const auto& bones : raw.frames) {
        ASSERT_EQ(bones.size(), 3u);
        EXPECT_EQ(bones[2], model.bones[2].localRest);
    }
    EXPECT_FLOAT_EQ(raw.morphFrames[29][1], 0.0f);
    EXPECT_FLOAT_EQ(raw.morphFrames[30][1], 1.0f);
    table.smoothing = 0.05f;
    const khy::ModelAnimation smooth = khy::faceClip(take, table, model, "talk");
    EXPECT_GT(smooth.morphFrames[29][1], 0.05f); // eased before the step ...
    EXPECT_LT(smooth.morphFrames[30][1], 0.95f); // ... and after it
    EXPECT_NEAR(smooth.morphFrames[29][1] + smooth.morphFrames[30][1], 1.0f, 0.1f); // centred on it: no lag
    EXPECT_NEAR(smooth.morphFrames[60][1], 1.0f, 0.01f);
    // Save and load.
    const std::string csv = khy::writeFaceClip(smooth);
    khy::ModelAnimation loaded;
    std::string error;
    ASSERT_TRUE(khy::readFaceClip(csv, model, "talk2", loaded, &error)) << error;
    EXPECT_EQ(loaded.name, "talk2");
    EXPECT_EQ(loaded.morphNames, smooth.morphNames);
    ASSERT_EQ(loaded.morphFrames.size(), smooth.morphFrames.size());
    EXPECT_NEAR(loaded.morphFrames[30][1], smooth.morphFrames[30][1], 1e-4f);
    EXPECT_EQ(loaded.frames.size(), smooth.frames.size());
    EXPECT_EQ(khy::writeFaceClip(loaded), csv);
    // A take is not a clip.
    EXPECT_FALSE(khy::readFaceClip(khy::writeFaceTake(take), model, "x", loaded, &error));
}

// G893 round 3 (BUILD on b6f744455 with a real face): a closed-lip smile opened the VRoid mouth wide, and blinks shut
// the eyes only part way.
TEST(FaceCapture, ASmileKeepsTheLipsAndABlinkShutsTheEyes) {
    // VRoid has both: Fun is the closed smile (it lifts the lower lip), Joy opens the mouth wider than A.
    const khy::FaceRetarget vroid = khy::guessFaceRetarget({ "Fcl_EYE_Close_L", "Fcl_EYE_Close_R", "Fcl_MTH_A", "Fcl_MTH_Joy", "Fcl_MTH_Fun" });
    ASSERT_NE(rowFor(vroid, "lipCornerPullerL"), nullptr);
    EXPECT_EQ(rowFor(vroid, "lipCornerPullerL")->to, "Fcl_MTH_Fun");
    EXPECT_EQ(rowFor(vroid, "lipCornerPullerR")->to, "Fcl_MTH_Fun");
    // A rig with only Joy still smiles with it.
    EXPECT_EQ(rowFor(khy::guessFaceRetarget({ "Fcl_MTH_Joy" }), "lipCornerPullerL")->to, "Fcl_MTH_Joy");

    // A MediaPipe take: open eyes score up to 0.2, a blink 0.86 for two frames (as the real take did).
    std::string csv = "# khy face take 1, rate 30, source mediapipe\ntime,eyeBlinkLeft,eyeBlinkRight,mouthSmileLeft\n";
    const float blink[] = { 0.05f, 0.1f, 0.2f, 0.05f, 0.3f, 0.7f, 0.86f, 0.86f, 0.6f, 0.25f, 0.05f, 0.05f, 0.1f, 0.05f };
    for (size_t f = 0; f < std::size(blink); ++f) csv += std::to_string(float(f) / 30.0f) + "," + std::to_string(blink[f]) + "," + std::to_string(blink[f] * 0.9f) + ",0.4\n";
    khy::FaceTake take;
    std::string error;
    ASSERT_TRUE(khy::readFaceTake(csv, take, &error)) << error;
    const size_t eyeL = size_t(khy::faceShapeIndex("eyesClosedL")), smile = size_t(khy::faceShapeIndex("lipCornerPullerL"));
    EXPECT_FLOAT_EQ(take.frames[2][eyeL], 0.0f);  // open: 0.2 is still open
    EXPECT_FLOAT_EQ(take.frames[6][eyeL], 1.0f);  // 0.86: shut
    EXPECT_NEAR(take.frames[0][smile], 0.4f, 1e-4f); // the other scores as they were
    // Baked with the usual smoothing, the blink still shuts the eye; an open eye stays open.
    const khy::ModelAnimation clip = khy::faceClip(take, vroid, boneModel(1), "blink");
    const size_t closeL = size_t(std::find(clip.morphNames.begin(), clip.morphNames.end(), "Fcl_EYE_Close_L") - clip.morphNames.begin());
    ASSERT_LT(closeL, clip.morphNames.size());
    float peak = 0.0f;
    for (const auto& f : clip.morphFrames) peak = std::max(peak, f[closeL]);
    EXPECT_GT(peak, 0.95f);
    EXPECT_LT(clip.morphFrames[1][closeL], 0.05f);
    // A take written back (OpenXR columns) reads the same: its blinks are not spread a second time.
    khy::FaceTake again;
    ASSERT_TRUE(khy::readFaceTake(khy::writeFaceTake(take), again, &error)) << error;
    EXPECT_NEAR(again.frames[5][eyeL], take.frames[5][eyeL], 1e-3f);
}
