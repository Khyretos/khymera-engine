// The game test harness (ENG-F69, khy/TestHarness.h): tapes, shot plans,
// fixed frame time and picture comparison.

#include "khy/InputDevices.h"
#include "backends/sdl/TestHarness.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>
#include "TestOptional.h"
#include <SDL3/SDL.h>

using namespace khy::harness;

namespace {

SDL_Event keyEvent(bool down, SDL_Scancode sc, SDL_Keycode key) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.key = key;
    e.key.mod = SDL_KMOD_LSHIFT;
    e.key.down = down;
    return e;
}

// Leaves non-zero bytes where the next call's locals will be.
void scribbleOnTheStack() {
    volatile unsigned char bytes[4096];
    for (volatile unsigned char& b : bytes) b = 0xAB;
}

// Every byte of an event, to compare two of them whole.
std::array<unsigned char, sizeof(SDL_Event)> bytesOf(const SDL_Event& e) {
    std::array<unsigned char, sizeof(SDL_Event)> out{};
    std::memcpy(out.data(), &e, sizeof e);
    return out;
}

} // namespace

// A played key must be exactly the key: `SDL_Event e{}` zeroed only the
// type on clang, the keyboard id was then whatever was in memory, and the
// key's release went to another keyboard, so the key stayed held.
TEST(TestHarness, APlayedKeyHasNothingButItsFields) {
    void (*volatile scribble)() = scribbleOnTheStack; // called through a pointer: not inlined away
    scribble();
    InputTape tape;
    std::string error;
    ASSERT_TRUE(tape.parse("khy-input-tape 1\n5 keydown 17 110 0 0\n11 keyup 17 110 0 0\n", &error)) << error;
    ASSERT_EQ(tape.events().size(), 2u);
    for (const TapeEvent& t : tape.events()) {
        SDL_Event want;
        SDL_zero(want);
        want.type = t.event.type;
        want.key.scancode = SDL_SCANCODE_N;
        want.key.key = SDLK_N;
        want.key.down = t.event.type == SDL_EVENT_KEY_DOWN;
        EXPECT_EQ(t.event.key.which, 0u);
        EXPECT_TRUE(bytesOf(t.event) == bytesOf(want)) << "frame " << t.frame << ": a byte other than the key's own fields is set";
    }
}

TEST(TestHarness, EveryInputKindSurvivesATape) {
    InputTape tape;
    tape.record(3, keyEvent(true, SDL_SCANCODE_W, SDLK_W));
    SDL_Event text;
    SDL_zero(text);
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = "hi there\\x";
    tape.record(3, text);
    SDL_Event motion;
    SDL_zero(motion);
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.x = 10.5f;
    motion.motion.y = 20.25f;
    motion.motion.xrel = -1.5f;
    motion.motion.yrel = 2.0f;
    motion.motion.state = SDL_BUTTON_LMASK;
    tape.record(4, motion);
    SDL_Event click;
    SDL_zero(click);
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_RIGHT;
    click.button.clicks = 2;
    click.button.x = 7.0f;
    click.button.y = 8.0f;
    tape.record(5, click);
    SDL_Event wheel;
    SDL_zero(wheel);
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.y = -1.0f;
    tape.record(6, wheel);
    SDL_Event finger;
    SDL_zero(finger);
    finger.type = SDL_EVENT_FINGER_MOTION;
    finger.tfinger.fingerID = 2;
    finger.tfinger.x = 0.25f;
    finger.tfinger.y = 0.75f;
    finger.tfinger.pressure = 1.0f;
    tape.record(7, finger);
    tape.record(8, keyEvent(false, SDL_SCANCODE_W, SDLK_W));
    SDL_Event resize;
    SDL_zero(resize);
    resize.type = SDL_EVENT_WINDOW_RESIZED;
    tape.record(8, resize); // not input: left out
    ASSERT_EQ(tape.events().size(), 7u);

    InputTape back;
    std::string error;
    ASSERT_TRUE(back.parse(tape.serialize(), &error)) << error;
    ASSERT_EQ(back.events().size(), 7u);
    EXPECT_EQ(back.lastFrame(), 8u);
    const auto& ev = back.events();
    EXPECT_EQ(ev[0].event.type, SDL_EVENT_KEY_DOWN);
    EXPECT_EQ(ev[0].event.key.scancode, SDL_SCANCODE_W);
    EXPECT_EQ(ev[0].event.key.key, SDLK_W);
    EXPECT_EQ(ev[0].event.key.mod, SDL_KMOD_LSHIFT);
    EXPECT_TRUE(ev[0].event.key.down);
    EXPECT_EQ(ev[1].text, "hi there\\x");
    EXPECT_FLOAT_EQ(ev[2].event.motion.x, 10.5f);
    EXPECT_FLOAT_EQ(ev[2].event.motion.xrel, -1.5f);
    EXPECT_EQ(ev[2].event.motion.state, SDL_BUTTON_LMASK);
    EXPECT_EQ(ev[3].event.button.button, SDL_BUTTON_RIGHT);
    EXPECT_EQ(ev[3].event.button.clicks, 2);
    EXPECT_TRUE(ev[3].event.button.down);
    EXPECT_FLOAT_EQ(ev[4].event.wheel.y, -1.0f);
    EXPECT_EQ(ev[5].event.tfinger.fingerID, 2u);
    EXPECT_FLOAT_EQ(ev[5].event.tfinger.y, 0.75f);
    EXPECT_EQ(ev[6].event.type, SDL_EVENT_KEY_UP);
}

TEST(TestHarness, PlaybackHandsOutEachFrameOnce) {
    InputTape tape;
    std::string error;
    ASSERT_TRUE(tape.parse("khy-input-tape 1\n# a comment\n10 keyup 26 119 0 0\n2 keydown 26 119 0 0\n2 text w\n", &error)) << error;
    EXPECT_TRUE(tape.due(0).empty());
    auto two = tape.due(2);
    ASSERT_EQ(two.size(), 2u) << "hand-written tapes are sorted, same-frame order kept";
    EXPECT_EQ(two[0]->event.type, SDL_EVENT_KEY_DOWN);
    EXPECT_STREQ(two[1]->event.text.text, "w") << "text points at the tape's copy";
    EXPECT_TRUE(tape.due(2).empty());
    EXPECT_FALSE(tape.finished());
    EXPECT_EQ(tape.due(50).size(), 1u) << "late frames still get their events";
    EXPECT_TRUE(tape.finished());
}

TEST(TestHarness, BadTapesSayWhy) {
    InputTape tape;
    std::string error;
    EXPECT_FALSE(tape.parse("3 keydown 1 2 3 0\n", &error));
    EXPECT_NE(error.find("not an input tape"), std::string::npos);
    EXPECT_FALSE(tape.parse("khy-input-tape 1\n3 jump 1\n", &error));
    EXPECT_NE(error.find("line 2"), std::string::npos);
    EXPECT_NE(error.find("jump"), std::string::npos);
    EXPECT_FALSE(tape.parse("khy-input-tape 1\n3 keydown 1\n", &error));
    EXPECT_NE(error.find("missing fields"), std::string::npos);
}

TEST(TestHarness, TapeFilesRoundTrip) {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "khy_test_harness.tape";
    InputTape tape;
    tape.record(1, keyEvent(true, SDL_SCANCODE_SPACE, SDLK_SPACE));
    ASSERT_TRUE(tape.save(path.string()));
    InputTape back;
    std::string error;
    ASSERT_TRUE(back.load(path.string(), &error)) << error;
    EXPECT_EQ(back.events().size(), 1u);
    std::filesystem::remove(path);
    EXPECT_FALSE(back.load(path.string(), &error));
}

TEST(TestHarness, ShotPlans) {
    std::string error;
    auto plan = parseShotPlan("300:b.png,120:shots/a.png,", &error);
    KHY_ASSERT_HAS_VALUE(plan) << error;
    ASSERT_EQ(plan->size(), 2u);
    EXPECT_EQ((*plan)[0].frame, 120u);
    EXPECT_EQ((*plan)[0].path, "shots/a.png");
    EXPECT_EQ((*plan)[1].frame, 300u);
    EXPECT_FALSE(parseShotPlan("a.png", &error));
    EXPECT_FALSE(parseShotPlan("12x:a.png", &error));
    EXPECT_FALSE(parseShotPlan("12:", &error));
    EXPECT_TRUE(khy::test::must(parseShotPlan("")).empty());
}

// Task 122e: a long tour's 3800 shot paths are more than one environment variable may hold
// (128 KiB on Linux, "Argument list too long"): KHY_SHOTS=@<file> reads the list from a file.
TEST(TestHarness, ShotPlansFromAFile) {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "khy_shot_list_test.txt";
    std::string list;
    for (int f = 3; f < 11400; f += 3) list += std::to_string(f) + ":/media/development/Software/khymera-engine/showcase/route/png/" + std::to_string(f) + ".png,";
    ASSERT_GT(list.size(), 131072u); // past MAX_ARG_STRLEN: it could not go in the variable
    {
        std::ofstream out(path, std::ios::binary);
        out << list << "\n";
    }
    std::string error;
    const std::optional<std::string> spec = shotSpecFrom("@" + path.string(), &error);
    KHY_ASSERT_HAS_VALUE(spec) << error;
    auto plan = parseShotPlan(*spec, &error);
    KHY_ASSERT_HAS_VALUE(plan) << error;
    EXPECT_EQ(plan->size(), 3799u);
    EXPECT_EQ(plan->front().frame, 3u);
    EXPECT_EQ(plan->back().frame, 11397u);
    // Not a file: the value itself is the list.
    EXPECT_EQ(khy::test::must(shotSpecFrom("12:a.png")), "12:a.png");
    std::filesystem::remove(path);
    EXPECT_FALSE(shotSpecFrom("@" + path.string(), &error));
}

// The PNG writer of a recording (KHY_SHOTS): pictures are packed on its own threads.
namespace {
ShotWriter::Shot testShot(const std::filesystem::path& dir, int i, uint32_t size = 16) {
    ShotWriter::Shot s;
    s.frame = static_cast<uint64_t>(i);
    s.path = (dir / ("f" + std::to_string(i) + ".png")).string();
    s.width = s.height = size;
    s.rgba.assign(static_cast<size_t>(size) * size * 4, static_cast<uint8_t>(40 + i));
    return s;
}
} // namespace

TEST(TestHarness, ShotWriterPacksEveryPictureBeforeFinishReturns) {
    for (int threads : { 0, 1, 3 }) {
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("khy_shot_writer_" + std::to_string(threads));
        std::filesystem::remove_all(dir);
        ShotWriter w(threads);
        EXPECT_EQ(w.threads(), threads);
        // More pictures than may wait (kWaitingPerThread a thread): write() holds the caller, none is dropped.
        const int count = 40;
        for (int i = 0; i < count; ++i) w.write(testShot(dir, i));
        w.finish();
        EXPECT_EQ(w.saved(), static_cast<size_t>(count)) << threads << " thread(s)";
        EXPECT_EQ(w.failed(), 0u);
        for (int i = 0; i < count; ++i) {
            const std::filesystem::path file = dir / ("f" + std::to_string(i) + ".png");
            ASSERT_TRUE(std::filesystem::exists(file)) << file;
            EXPECT_GT(std::filesystem::file_size(file), 60u); // a whole PNG, not a started one
        }
        std::filesystem::remove_all(dir);
    }
}

// Task 133e: a .ppm shot with the deep copy is a 16-bit PPM (ffmpeg makes a 10-bit video of it), and
// without it an 8-bit one.
TEST(TestHarness, ShotWriterWritesPpmSixteenBitsWhenDeep) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "khy_shot_writer_ppm";
    std::filesystem::remove_all(dir);
    EXPECT_TRUE(ShotWriter::deepPath("a/b/f00001.ppm"));
    EXPECT_FALSE(ShotWriter::deepPath("a/b/f00001.png"));
    ShotWriter w(0);
    ShotWriter::Shot deep = testShot(dir, 0, 4);
    deep.path = (dir / "deep.ppm").string();
    deep.rgb16.assign(4 * 4 * 3, 0x1234);
    ShotWriter::Shot flat = testShot(dir, 1, 4);
    flat.path = (dir / "flat.ppm").string();
    w.write(deep);
    w.write(flat);
    w.finish();
    EXPECT_EQ(w.saved(), 2u);
    auto read = [](const std::filesystem::path& f) {
        std::ifstream in(f, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    const std::string d = read(dir / "deep.ppm"), f = read(dir / "flat.ppm");
    const std::string dh = "P6\n4 4\n65535\n", fh = "P6\n4 4\n255\n";
    ASSERT_EQ(d.substr(0, dh.size()), dh);
    EXPECT_EQ(d.size(), dh.size() + 4 * 4 * 3 * 2);
    EXPECT_EQ(static_cast<unsigned char>(d[dh.size()]), 0x12u); // big-endian
    EXPECT_EQ(static_cast<unsigned char>(d[dh.size() + 1]), 0x34u);
    ASSERT_EQ(f.substr(0, fh.size()), fh);
    EXPECT_EQ(f.size(), fh.size() + 4 * 4 * 3);
    EXPECT_EQ(static_cast<unsigned char>(f[fh.size()]), 41u);
    std::filesystem::remove_all(dir);
}

TEST(TestHarness, ShotWriterHandsOverWithoutPackingOnTheCaller) {
    // One large picture takes the writer tens of milliseconds; handing it over must not.
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "khy_shot_writer_hand";
    std::filesystem::remove_all(dir);
    ShotWriter w(1);
    ShotWriter::Shot big = testShot(dir, 0, 1024);
    for (size_t i = 0; i < big.rgba.size(); ++i) big.rgba[i] = static_cast<uint8_t>((i * 2654435761u) >> 13); // noise: slow to pack
    const auto before = std::chrono::steady_clock::now(); // determinism: ok (a test timing the hand-over)
    w.write(std::move(big));
    const double handMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
    const auto packStart = std::chrono::steady_clock::now(); // determinism: ok (a test timing the writer)
    w.finish();
    const double packMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - packStart).count();
    EXPECT_EQ(w.saved(), 1u);
    EXPECT_LT(handMs, packMs) << "hand-over " << handMs << " ms, packing " << packMs << " ms";
    std::filesystem::remove_all(dir);
}

TEST(TestHarness, ShotWriterCountsAFileItCannotWrite) {
    // A folder that can't be made on any platform: one inside a file (/proc/... could be made on Windows: C:/proc).
    const std::filesystem::path blocker = std::filesystem::temp_directory_path() / "khy_shot_writer_blocker";
    std::filesystem::remove_all(blocker);
    std::ofstream(blocker) << "a file, not a folder\n";
    ShotWriter w(1);
    ShotWriter::Shot s = testShot(blocker / "sub", 0);
    w.write(std::move(s));
    ShotWriter::Shot empty;
    empty.path = (std::filesystem::temp_directory_path() / "khy_shot_writer_empty.png").string();
    w.write(std::move(empty)); // no pixels
    w.finish();
    EXPECT_EQ(w.saved(), 0u);
    EXPECT_EQ(w.failed(), 2u);
    w.finish(); // twice is fine
    std::filesystem::remove(blocker);
}

TEST(TestHarness, ShotWriterThreadsFollowTheCores) {
    EXPECT_EQ(ShotWriter::defaultThreads(0), 1); // unknown
    EXPECT_EQ(ShotWriter::defaultThreads(4), 1);
    EXPECT_EQ(ShotWriter::defaultThreads(8), 2);
    EXPECT_EQ(ShotWriter::defaultThreads(16), 4);
    EXPECT_EQ(ShotWriter::defaultThreads(64), 4);
}

TEST(TestHarness, FixedFrameTime) {
    EXPECT_FLOAT_EQ(khy::test::must(parseFixedDt("60")), 1.0f / 60.0f);
    EXPECT_FLOAT_EQ(khy::test::must(parseFixedDt("0.02")), 0.02f);
    EXPECT_FALSE(parseFixedDt("0"));
    EXPECT_FALSE(parseFixedDt("-5"));
    EXPECT_FALSE(parseFixedDt("fast"));
    EXPECT_FALSE(parseFixedDt("60fps"));
}

TEST(TestHarness, ComparingPictures) {
    const uint32_t w = 10, h = 10;
    std::vector<uint8_t> a(size_t{w} * h * 4, 100), b = a;
    ImageDiff same = compareImages(a, w, h, b, w, h);
    EXPECT_TRUE(same.sameSize);
    EXPECT_EQ(same.maxAbs, 0);
    EXPECT_TRUE(std::isinf(same.psnr));
    EXPECT_TRUE(imagesMatch(same));

    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<uint8_t>(100 + 5); // under the tolerance everywhere
    ImageDiff noise = compareImages(a, w, h, b, w, h, 8);
    EXPECT_EQ(noise.differingFraction, 0.0);
    EXPECT_NEAR(noise.meanAbs, 5.0, 1e-9);
    EXPECT_TRUE(imagesMatch(noise));

    b = a;
    b[(3 * w + 4) * 4 + 1] = 200; // one pixel's green way off
    ImageDiff one = compareImages(a, w, h, b, w, h, 8);
    EXPECT_DOUBLE_EQ(one.differingFraction, 0.01);
    EXPECT_EQ(one.maxAbs, 100);
    EXPECT_FALSE(imagesMatch(one, 0.002));
    EXPECT_TRUE(imagesMatch(one, 0.02));
    const std::vector<uint8_t> pic = diffImage(a, b, w, h);
    ASSERT_EQ(pic.size(), a.size());
    EXPECT_EQ(pic[(3 * w + 4) * 4 + 0], 255);
    EXPECT_EQ(pic[(3 * w + 4) * 4 + 1], 0);
    EXPECT_EQ(pic[0], 25) << "the rest is the reference, dimmed";

    ImageDiff sizes = compareImages(a, w, h, a, 5, 20);
    EXPECT_FALSE(sizes.sameSize);
    EXPECT_FALSE(imagesMatch(sizes));
}

TEST(Replay, RoundTripsSeedTimeStepsAndInput) {
    khy::Replay r;
    r.seed = 0xfedcba9876543210ull;
    r.game = "Starter Game";
    r.dts = { 0.016f, 0.016f, 0.016f, 0.033f, 0.0125f };
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_W;
    e.key.key = SDLK_W;
    r.tape.record(2, e);
    const std::string text = r.serialize();
    EXPECT_NE(text.find("dt 3 0.0160000008"), std::string::npos) << "equal steps run-length: " << text;
    khy::Replay back;
    std::string error;
    ASSERT_TRUE(back.parse(text, &error)) << error;
    EXPECT_EQ(back.seed, r.seed);
    EXPECT_EQ(back.game, r.game);
    EXPECT_EQ(back.dts, r.dts) << "time steps survive exactly";
    ASSERT_EQ(back.tape.events().size(), 1u);
    EXPECT_EQ(back.tape.events()[0].frame, 2u);
    EXPECT_NEAR(back.seconds(), 0.0935, 1e-6);
    EXPECT_FALSE(back.parse("khy-input-tape 1\n", &error));
    EXPECT_FALSE(back.parse("khy-replay 1\nseed 1\ndt x\ntape\nkhy-input-tape 1\n", &error));
}

TEST(Replay, RoundTripsCutTicksAndStateChecks) {
    khy::Replay r;
    r.seed = 7;
    r.dts = { 0.016f, 0.016f };
    r.cutTicks = { 3, 90 };
    r.checks = { { 60, "RigidBodies", 0x0123456789abcdefull }, { 60, "Lua creatures", 0xfedcba9876543210ull }, { 120, "RigidBodies", 1 } };
    const std::string text = r.serialize();
    khy::Replay back;
    std::string error;
    ASSERT_TRUE(back.parse(text, &error)) << error << "\n" << text;
    EXPECT_EQ(back.cutTicks, r.cutTicks);
    EXPECT_EQ(back.checks, r.checks) << "hashes in full, names with spaces";

    // A replay from before these lines existed still loads.
    ASSERT_TRUE(back.parse("khy-replay 1\nseed 5\ndt 2 0.016\ntape\nkhy-input-tape 1\n", &error)) << error;
    EXPECT_TRUE(back.cutTicks.empty());
    EXPECT_TRUE(back.checks.empty());

    // Out of order, unreadable or nameless: refused, not half read.
    for (const char* bad : { "cut 9\ncut 3\n", "cut x\n", "check 120 ff A\ncheck 60 ff A\n", "check 60 zz A\n", "check 60 ff\n" }) {
        const std::string text2 = std::string("khy-replay 1\nseed 5\n") + bad + "tape\nkhy-input-tape 1\n";
        EXPECT_FALSE(back.parse(text2, &error)) << bad;
    }
}

namespace {
khy::Replay recordedRun() {
    khy::Replay r;
    r.dts.assign(300, 1.0f / 60.0f);
    r.checks = { { 60, "RigidBodies", 11 }, { 60, "Horde", 12 }, { 120, "RigidBodies", 21 }, { 120, "Horde", 22 } };
    r.claims = { { 100, "lap", "61.402" }, { 290, "score", "1234" } };
    return r;
}
void replayAll(khy::ReplayCheck& c, uint64_t horde120 = 22, const std::string& score = "1234") {
    c.state(60, "RigidBodies", 11);
    c.state(60, "Horde", 12);
    c.claim(100, "lap", "61.402");
    c.state(120, "RigidBodies", 21);
    c.state(120, "Horde", horde120);
    c.claim(290, "score", score);
    c.ended();
}
} // namespace

TEST(ReplayCheck, AFaithfulReplayIsVerified) {
    const khy::Replay r = recordedRun();
    khy::ReplayCheck c(r);
    replayAll(c);
    const auto v = c.verdict(300);
    EXPECT_TRUE(v.verified) << ::testing::PrintToString(v.problems);
    EXPECT_EQ(v.checksCompared, 4u);
    ASSERT_EQ(v.claims.size(), 2u);
    EXPECT_TRUE(v.claims[0].confirmed && v.claims[1].confirmed);
    EXPECT_NE(v.toJson("run.khyreplay").find("\"verified\": true"), std::string::npos);
}

TEST(ReplayCheck, ADifferentStateIsCaughtAtItsTickAndModule) {
    const khy::Replay r = recordedRun();
    khy::ReplayCheck c(r);
    replayAll(c, 99);
    ASSERT_TRUE(c.divergence());
    EXPECT_EQ(khy::test::must(c.divergence()).tick, 120u);
    EXPECT_EQ(khy::test::must(c.divergence()).module, "Horde");
    EXPECT_FALSE(c.verdict(300).verified);
}

TEST(ReplayCheck, AClaimTheReplayDoesNotEarnIsRejected) {
    const khy::Replay r = recordedRun();
    {
        khy::Replay doctored = r; // a doctored score: the run gives 1234, the file says 9999
        doctored.claims[1].value = "9999";
        khy::ReplayCheck d(doctored);
        replayAll(d);
        const auto v = d.verdict(300);
        EXPECT_FALSE(v.verified);
        EXPECT_FALSE(v.claims[1].confirmed);
        ASSERT_FALSE(v.problems.empty());
        EXPECT_NE(v.problems[0].find("9999"), std::string::npos) << v.problems[0];
    }
    {
        khy::Replay extra = r; // a claim added to the file that the game never makes
        extra.claims.push_back({ 299, "bonus", "1" });
        khy::ReplayCheck c(extra);
        replayAll(c);
        EXPECT_FALSE(c.verdict(300).verified);
    }
}

TEST(ReplayCheck, ACutShortOrUncheckedReplayIsNotVerified) {
    const khy::Replay r = recordedRun();
    khy::ReplayCheck early(r); // the game stopped half way
    early.state(60, "RigidBodies", 11);
    early.state(60, "Horde", 12);
    EXPECT_FALSE(early.verdict(150).verified);
    khy::ReplayCheck blind(r); // played to the end, but a module never reported (stateHash 0 now)
    blind.state(60, "RigidBodies", 11);
    blind.state(120, "RigidBodies", 21);
    blind.claim(100, "lap", "61.402");
    blind.claim(290, "score", "1234");
    blind.ended();
    const auto v = blind.verdict(300);
    EXPECT_FALSE(v.verified);
    EXPECT_EQ(v.checksCompared, 2u);
}

// soucouyant, 2026-10-31: racing left on its title menu "verified" with 0 of 0 checks.
TEST(ReplayCheck, AReplayWithNothingToCheckIsNotVerified) {
    khy::Replay menuOnly;
    menuOnly.dts.assign(300, 1.0f / 60.0f);
    khy::ReplayCheck check(menuOnly);
    check.ended();
    const auto v = check.verdict(300);
    EXPECT_FALSE(v.verified);
    ASSERT_EQ(v.problems.size(), 1u);
    EXPECT_NE(v.problems[0].find("nothing was checked"), std::string::npos) << v.problems[0];
}

TEST(Replay, ClaimsRoundTripAndBadOnesAreRefused) {
    khy::Replay r = recordedRun();
    r.claims.push_back({ 299, "name", "Kees de Vries" });
    khy::Replay back;
    std::string error;
    ASSERT_TRUE(back.parse(r.serialize(), &error)) << error;
    EXPECT_EQ(back.claims, r.claims);
    EXPECT_TRUE(khy::Replay::validClaimKey("best.lap_2"));
    for (const char* key : { "", "Score", "a b", "x/y", "123456789012345678901234567890123" }) EXPECT_FALSE(khy::Replay::validClaimKey(key)) << key;
    EXPECT_FALSE(back.parse("khy-replay 1\nclaim 5 Bad 1\ntape\nkhy-input-tape 1\n", &error));
    EXPECT_FALSE(back.parse("khy-replay 1\nclaim 9 a 1\nclaim 3 b 2\ntape\nkhy-input-tape 1\n", &error));
}

// ENG-F54: pads and sticks in tapes.
TEST(TestHarness, PadChangesSurviveATape) {
    using khy::harness::PadTapeChange;
    const PadTapeChange in{ 0xBEEF1234u, PadTapeChange::JoyAxis, 3, -0.123456789f, false };
    const std::string line = khy::harness::encodeEvent(42, khy::harness::padTapeEvent(in));
    EXPECT_EQ(line.rfind("42 pad ", 0), 0u) << line;
    const auto back = khy::harness::decodeEvent(line);
    KHY_ASSERT_HAS_VALUE(back);
    EXPECT_EQ(back->frame, 42u);
    PadTapeChange out;
    ASSERT_TRUE(khy::harness::padTapeChange(back->event, out));
    EXPECT_EQ(out.ref, in.ref);
    EXPECT_EQ(out.what, in.what);
    EXPECT_EQ(out.index, in.index);
    EXPECT_EQ(out.value, in.value); // exactly: a replay must read what the game read
    EXPECT_FALSE(out.gamepad);
    EXPECT_FALSE(khy::harness::decodeEvent("1 pad 5 9 0 1 0").has_value()); // no such control kind
}

// Phone n109: a menu's finger drags are SDL's mouse copies of a finger (fromTouch): a tape can play them.
TEST(TestHarness, ATapeKeepsAFingersMouseCopy) {
    for (const char* line : { "7 mousedown 1 1 120 300 touch", "8 motion 120 250 0 -50 1 touch", "9 mouseup 1 1 120 250 touch" }) {
        const auto e = khy::harness::decodeEvent(line);
        KHY_ASSERT_HAS_VALUE(e);
        EXPECT_EQ(khy::harness::encodeEvent(e->frame, e->event), line);
    }
    const auto plain = khy::harness::decodeEvent("7 mousedown 1 1 120 300");
    KHY_ASSERT_HAS_VALUE(plain);
    EXPECT_EQ(khy::harness::encodeEvent(plain->frame, plain->event), "7 mousedown 1 1 120 300"); // a real mouse stays one
}

TEST(TestHarness, ATapePlaysPadsOnAStandInDevice) {
    using khy::harness::PadTapeChange;
    khy::InputDevices devices;
    devices.setTapePlayback(true);
    devices.handleEvent(khy::harness::padTapeEvent({ 77u, PadTapeChange::PadButton, 0, 1.0f, true }));
    devices.handleEvent(khy::harness::padTapeEvent({ 77u, PadTapeChange::PadAxis, 1, -0.5f, true }));
    devices.handleEvent(khy::harness::padTapeEvent({ 88u, PadTapeChange::JoyHat, 0, 1.0f, false })); // up on a HOTAS hat
    khy::InputSource south{ khy::SourceKind::GamepadButton, 0, 0, 0 };
    khy::InputSource leftY{ khy::SourceKind::GamepadAxis, 0, 1, 0 };
    khy::InputSource hatUp{ khy::SourceKind::JoyHat, 88u, 0, 0 };
    EXPECT_EQ(devices.value(south, nullptr), 1.0f);
    EXPECT_EQ(devices.value(leftY, nullptr), -0.5f);
    EXPECT_EQ(devices.value(hatUp, nullptr), 1.0f);
    // What the tape recorded comes back out the same when recording again.
    std::vector<SDL_Event> events;
    devices.takeTapeEvents(events);
    EXPECT_EQ(events.size(), 3u);
}

// A replay hears only its tape: a real mouse, key or focus change while it
// plays would make the run differ from the recording (soucouyant, 2026-10-31:
// an honest drive failed to verify when the window lost focus mid-run).
TEST(TestHarness, AFocusLossIsTaped) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    const std::string line = khy::harness::encodeEvent(7, e);
    EXPECT_EQ(line, "7 focuslost");
    const auto back = khy::harness::decodeEvent(line);
    KHY_ASSERT_HAS_VALUE(back);
    EXPECT_EQ(back->event.type, static_cast<uint32_t>(SDL_EVENT_WINDOW_FOCUS_LOST));
}

TEST(TestHarness, WhileATapePlaysOnlyItsEventsGetThrough) {
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_EVENTS)) << SDL_GetError();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    auto key = [](SDL_Scancode s) {
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = s;
        e.key.down = true;
        return e;
    };
    auto drain = [] {
        std::vector<SDL_Scancode> keys;
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_KEY_DOWN) keys.push_back(e.key.scancode);
        return keys;
    };
    SDL_Event live = key(SDL_SCANCODE_S); // someone's hand on the keyboard
    SDL_PushEvent(&live);                 // already queued when the tape starts
    khy::harness::setLiveInputBlocked(true);
    SDL_PushEvent(&live);
    khy::harness::pushTapeEvent(key(SDL_SCANCODE_W), 0);
    EXPECT_EQ(drain(), std::vector<SDL_Scancode>{ SDL_SCANCODE_W });
    khy::harness::setLiveInputBlocked(false); // the tape ended: the player takes over
    SDL_PushEvent(&live);
    EXPECT_EQ(drain(), std::vector<SDL_Scancode>{ SDL_SCANCODE_S });
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
}
