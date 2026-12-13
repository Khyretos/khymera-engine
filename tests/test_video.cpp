// AV1 WebM video (khy/Video.h). tests/data/red-blue-1s.webm is 64x48, 10 frames at 10 fps, red on the left half and
// blue on the right, with a 440 Hz mono Opus sound track; made with ffmpeg (libaom-av1, libopus) from lavfi colours.

#include "khy/AssetImport.h"
#include "khy/Platform.h"
#include "khy/Video.h"

#include "TestEnv.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>

using namespace khy;

#if KHY_TEST_VIDEO

namespace {
const std::string kRedBlue = std::string(KHY_SOURCE_DIR) + "/tests/data/red-blue-1s.webm";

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
#if KHY_TEST_OPUS_FILES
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
    EXPECT_FALSE(video::Player::open(std::string(KHY_SOURCE_DIR) + "/tests/data/no-such-video.webm", &err));
    EXPECT_NE(err.find("can't open"), std::string::npos);
}

// Kees's support matrix, video 2, as Kees corrected it (2026-11-26): a video is imported as it is, never re-encoded on
// its own; the Inspector shows its details and Encode to AV1 makes a copy the game plays. The input is made here by
// FFmpeg itself (FFV1 in .mkv, which keeps an odd size): skipped where there is no FFmpeg.
TEST(Video, AVideoIsImportedAsItIsAndEncodedToAv1OnlyWhenAsked) {
    const std::string ffmpeg = video::ffmpegProgram();
    if (ffmpeg.empty()) GTEST_SKIP() << "no FFmpeg on this computer";
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::ownTemp("video-import"); // this process's own (G630: shards share the temp folder)
    std::error_code gone;
    fs::remove_all(dir, gone);
    const fs::path game = dir / "game", mp4 = dir / "clip.mkv";
    fs::create_directories(game);
    platform::ProcessSpec spec;
    spec.args = { ffmpeg, "-v", "error", "-nostdin", "-y", "-f", "lavfi", "-i",
                  "color=c=red:s=63x47:r=10:d=1,format=bgr0,drawbox=x=32:y=0:w=31:h=47:color=blue:t=fill", "-c:v", "ffv1",
                  mp4.string() };
    spec.outputFile = (dir / "make.log").string();
    auto maker = platform::Process::start(spec);
    ASSERT_TRUE(maker);
    int code = -1;
    while (!maker->finished(&code)) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    ASSERT_EQ(code, 0);

    // Imported: copied as it is.
    const assetimport::Plan plan = assetimport::plan(mp4, game);
    ASSERT_TRUE(plan.problem.empty()) << plan.problem;
    EXPECT_EQ(plan.target, game / "assets" / "videos" / "clip.mkv");
    EXPECT_TRUE(plan.webm.empty());
    EXPECT_NE(plan.note.find("Encode to AV1"), std::string::npos) << plan.note;
    std::string why;
    ASSERT_TRUE(assetimport::run(plan, &why)) << why;
    EXPECT_FALSE(fs::exists(game / "assets" / "videos" / "clip.webm"));

    // Its details, and why it doesn't play.
    const video::Details d = video::describe(plan.target);
    EXPECT_FALSE(d.plays);
    EXPECT_EQ(d.videoCodec, "ffv1");
    EXPECT_EQ(d.width, 63);
    EXPECT_EQ(d.height, 47);
    EXPECT_NEAR(d.fps, 10.0, 0.01);
    EXPECT_NEAR(d.seconds, 1.0, 0.05);
    EXPECT_GT(d.bitrateKbps, 0);
    EXPECT_EQ(d.pixelFormat, "bgr0");
    EXPECT_TRUE(d.sound.empty());
    EXPECT_NE(d.why.find("Encode to AV1"), std::string::npos) << d.why;

    // Encode to AV1, as the Inspector's button does it.
    const fs::path webm = game / "assets" / "videos" / "clip.webm";
    double lastDone = 0.0, lastTotal = 0.0;
    ASSERT_TRUE(video::convertToWebm(plan.target, webm, &why, [&](double done, double total) {
        lastDone = done;
        lastTotal = total;
        return true;
    })) << why;
    EXPECT_NEAR(lastTotal, 1.0, 0.1);
    EXPECT_EQ(lastDone, lastTotal);
    EXPECT_FALSE(fs::exists(webm.string() + ".part.webm"));
    EXPECT_TRUE(fs::exists(plan.target)); // the original stays
    EXPECT_TRUE(assetimport::engineReads(webm));
    const video::Details e = video::describe(webm);
    EXPECT_TRUE(e.plays);
    EXPECT_EQ(e.videoCodec, "av1");

    auto p = video::Player::open(webm, &why);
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

#if KHY_TEST_VIDEO_RECORDING
// Kees's support matrix, video 3: recording AV1 WebM. A second of a red square moving right over blue at 30 fps, with
// a 440 Hz tone, recorded and played back by the engine itself.
TEST(Video, ARecordingPlaysBackWithItsPicturesSoundAndTimes) {
    namespace fs = std::filesystem;
    ASSERT_TRUE(video::recordingAvailable());
    const fs::path file = fs::temp_directory_path() / ("khy-record-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".webm");
    std::string err;
    video::RecordOptions o;
    o.fps = 30;
    o.quality = 20;
    o.speed = 10;
    auto rec = video::Recorder::start(file, 129, 96, o, &err); // an odd width is made even
    ASSERT_TRUE(rec) << err;
    EXPECT_EQ(rec->width(), 128);
    std::vector<uint8_t> px(129u * 96u * 4u);
    for (int i = 0; i < 30; ++i) {
        for (int y = 0; y < 96; ++y)
            for (int x = 0; x < 129; ++x) {
                uint8_t* p = &px[(size_t(y) * 129u + size_t(x)) * 4u];
                const bool square = x >= i * 3 && x < i * 3 + 24 && y >= 36 && y < 60;
                p[0] = square ? 230 : 20;
                p[1] = 20;
                p[2] = square ? 20 : 220;
                p[3] = 255;
            }
        ASSERT_TRUE(rec->add(px.data(), 129, 96, i / 30.0)) << rec->error();
    }
    std::vector<float> tone(48000u * 2u);
    for (size_t i = 0; i < 48000; ++i) tone[i * 2] = tone[i * 2 + 1] = 0.25f * std::sin(6.2831853f * 440.0f * float(i) / 48000.0f);
    rec->setSound(tone);
    EXPECT_EQ(rec->frames(), 30);
    ASSERT_TRUE(rec->finish(&err)) << err;

    auto p = video::Player::open(file, &err);
    ASSERT_TRUE(p) << err;
    EXPECT_EQ(p->info().width, 128);
    EXPECT_EQ(p->info().height, 96);
    EXPECT_EQ(p->info().frames, 30);
    EXPECT_NEAR(p->info().fps, 30.0, 1.0);
    video::Frame f;
    int n = 0;
    while (p->next(f)) {
        EXPECT_NEAR(f.seconds, n / 30.0, 0.002);
        const Rgb sq = at(f, n * 3 + 12, 48), bg = at(f, 120, 10);
        EXPECT_GT(sq.r, 180) << "frame " << n;
        EXPECT_LT(sq.b, 80) << "frame " << n;
        EXPECT_GT(bg.b, 180) << "frame " << n;
        EXPECT_LT(bg.r, 60) << "frame " << n;
        ++n;
    }
    EXPECT_EQ(n, 30);
    ASSERT_TRUE(p->info().hasSound);
    EXPECT_EQ(p->info().soundChannels, 2);
    const std::vector<float> pcm = p->sound();
    EXPECT_NEAR(double(pcm.size()) / 2.0 / 48000.0, 1.0, 0.05);
    int crossings = 0;
    for (size_t i = 2; i < pcm.size(); i += 2) crossings += (pcm[i - 2] < 0.0f) != (pcm[i] < 0.0f);
    EXPECT_NEAR(crossings, 880, 30);
    std::error_code ec;
    fs::remove(file, ec);
}

TEST(Video, ARecordingRefusesATinyPicture) {
    std::string err;
    EXPECT_FALSE(video::Recorder::start(std::filesystem::temp_directory_path() / "khy-tiny.webm", 32, 32, {}, &err));
    EXPECT_NE(err.find("64"), std::string::npos) << err;
}
#endif

#else

TEST(Video, ThisBuildSaysItPlaysNoVideo) {
    EXPECT_FALSE(video::available());
    std::string err;
    EXPECT_FALSE(video::Player::openMemory({1, 2, 3}, &err));
    EXPECT_FALSE(err.empty());
}

#endif
