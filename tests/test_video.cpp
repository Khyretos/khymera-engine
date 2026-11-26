// AV1 WebM video (kke/Video.h). tests/data/red-blue-1s.webm is 64x48, 10 frames at 10 fps, red on the left half and
// blue on the right, with a 440 Hz mono Opus sound track; made with ffmpeg (libaom-av1, libopus) from lavfi colours.

#include "kke/AssetImport.h"
#include "kke/Platform.h"
#include "kke/Video.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>
#include <string>

using namespace kke;

#if KKE_TEST_VIDEO

namespace {
const std::string kRedBlue = std::string(KKE_SOURCE_DIR) + "/tests/data/red-blue-1s.webm";

// The colour at (x, y) of a frame.
struct Rgb {
    int r, g, b;
};
Rgb at(const video::Frame& f, int x, int y) {
    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(f.width) + static_cast<size_t>(x)) * 4u;
    return {f.rgba[i], f.rgba[i + 1], f.rgba[i + 2]};
}
} // namespace

TEST(Video, AnAv1WebmShowsItsPicturesInTheirColours) {
    ASSERT_TRUE(video::available());
    std::string err;
    auto p = video::Player::open(kRedBlue, &err);
    ASSERT_TRUE(p) << err;
    EXPECT_EQ(p->info().width, 64);
    EXPECT_EQ(p->info().height, 48);
    EXPECT_EQ(p->info().frames, 10);
    EXPECT_NEAR(p->info().fps, 10.0, 0.5);
    EXPECT_NEAR(p->info().seconds, 1.0, 0.1);

    video::Frame f;
    int shown = 0;
    double last = -1.0;
    while (p->next(f)) {
        ASSERT_EQ(f.width, 64);
        ASSERT_EQ(f.rgba.size(), 64u * 48u * 4u);
        EXPECT_GT(f.seconds, last); // in showing order
        last = f.seconds;
        const Rgb left = at(f, 8, 24), right = at(f, 56, 24);
        EXPECT_GT(left.r, 220) << "frame " << shown;
        EXPECT_LT(left.g, 40);
        EXPECT_LT(left.b, 40);
        EXPECT_LT(right.r, 40);
        EXPECT_LT(right.g, 40);
        EXPECT_GT(right.b, 220);
        ++shown;
    }
    EXPECT_TRUE(p->lastError().empty()) << p->lastError();
    EXPECT_EQ(shown, 10);
}

TEST(Video, SeekingShowsThePictureAtThatTime) {
    auto p = video::Player::open(kRedBlue);
    ASSERT_TRUE(p);
    ASSERT_TRUE(p->seek(0.75));
    video::Frame f;
    ASSERT_TRUE(p->next(f));
    EXPECT_NEAR(f.seconds, 0.7, 0.01);
    int rest = 1;
    while (p->next(f)) ++rest;
    EXPECT_EQ(rest, 3); // 0.7, 0.8, 0.9
    ASSERT_TRUE(p->seek(0.0));
    ASSERT_TRUE(p->next(f));
    EXPECT_NEAR(f.seconds, 0.0, 0.01);
}

TEST(Video, ItsOpusSoundTrackIsReadAt48kHz) {
    auto p = video::Player::open(kRedBlue);
    ASSERT_TRUE(p);
#if KKE_TEST_OPUS_FILES
    ASSERT_TRUE(p->info().hasSound);
    EXPECT_EQ(p->info().soundChannels, 1);
    const std::vector<float> pcm = p->sound();
    EXPECT_NEAR(static_cast<double>(pcm.size()) / 48000.0, 1.0, 0.05);
    double sum = 0.0;
    for (float v : pcm) sum += static_cast<double>(v) * static_cast<double>(v);
    const double rms = std::sqrt(sum / static_cast<double>(pcm.size()));
    EXPECT_GT(rms, 0.05); // ffmpeg's sine is at 1/8 of full scale: about 0.088
    // 440 Hz: about 880 zero crossings in a second
    int crossings = 0;
    for (size_t i = 1; i < pcm.size(); ++i) crossings += (pcm[i - 1] < 0.0f) != (pcm[i] < 0.0f);
    EXPECT_NEAR(crossings, 880, 30);
#endif
}

TEST(Video, AFileThatIsNotAv1WebmSaysWhy) {
    std::string err;
    EXPECT_FALSE(video::Player::openMemory({'h', 'e', 'l', 'l', 'o'}, &err));
    EXPECT_FALSE(err.empty());
    EXPECT_FALSE(video::Player::open(std::string(KKE_SOURCE_DIR) + "/tests/data/no-such-video.webm", &err));
    EXPECT_NE(err.find("can't open"), std::string::npos);
}

// Kees's support matrix, video 2: any video imported in the editor is made into AV1 WebM by FFmpeg. The input is made
// here by FFmpeg itself (MPEG-4 in .mp4, an odd size): skipped where there is no FFmpeg.
TEST(Video, ImportMakesAnyVideoAnAv1WebmThatPlays) {
    const std::string ffmpeg = video::ffmpegProgram();
    if (ffmpeg.empty()) GTEST_SKIP() << "no FFmpeg on this computer";
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("kke-video-import-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path game = dir / "game", mp4 = dir / "clip.mp4";
    fs::create_directories(game);
    platform::ProcessSpec spec;
    spec.args = { ffmpeg, "-v", "error", "-nostdin", "-y", "-f", "lavfi", "-i",
                  "color=c=red:s=63x47:r=10:d=1,drawbox=x=32:y=0:w=31:h=47:color=blue:t=fill", "-c:v", "mpeg4", "-q:v", "2",
                  mp4.string() };
    spec.outputFile = (dir / "make.log").string();
    auto maker = platform::Process::start(spec);
    ASSERT_TRUE(maker);
    int code = -1;
    while (!maker->finished(&code)) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    ASSERT_EQ(code, 0);

    const assetimport::Plan plan = assetimport::plan(mp4, game);
    ASSERT_TRUE(plan.problem.empty()) << plan.problem;
    EXPECT_EQ(plan.target, game / "assets" / "videos" / "clip.webm");
    EXPECT_EQ(plan.webm, plan.target);
    EXPECT_TRUE(plan.copies.empty()); // the original stays where it is
    EXPECT_NE(plan.note.find("FFmpeg"), std::string::npos) << plan.note;
    uint64_t lastDone = 0, lastTotal = 0;
    std::string why;
    ASSERT_TRUE(assetimport::run(plan, &why, [&](uint64_t done, uint64_t total) {
        lastDone = done;
        lastTotal = total;
        return true;
    })) << why;
    EXPECT_NEAR(double(lastTotal), 1000.0, 100.0); // milliseconds of video
    EXPECT_EQ(lastDone, lastTotal);
    EXPECT_FALSE(fs::exists(plan.target.string() + ".part.webm"));
    EXPECT_TRUE(assetimport::engineReads(plan.target));

    auto p = video::Player::open(plan.target, &why);
    ASSERT_TRUE(p) << why;
    EXPECT_EQ(p->info().width, 62); // made even
    EXPECT_EQ(p->info().height, 46);
    video::Frame f;
    ASSERT_TRUE(p->next(f));
    EXPECT_GT(at(f, 8, 20).r, 200);
    EXPECT_GT(at(f, 54, 20).b, 200);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

#else

TEST(Video, ThisBuildSaysItPlaysNoVideo) {
    EXPECT_FALSE(video::available());
    std::string err;
    EXPECT_FALSE(video::Player::openMemory({1, 2, 3}, &err));
    EXPECT_FALSE(err.empty());
}

#endif
