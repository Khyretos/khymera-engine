// Row 82: one animation sync for multiplayer (khy/net/AnimSync.h). Two animators of the same character: the
// sender's, and a remote machine's fed only the bytes, through 100 ms of lag and 5% loss.
#include "khy/AnimPlayer.h"
#include "khy/net/AnimSync.h"
#include "khy/net/Protocol.h"
#include "khy/modules/NetModule.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <deque>

namespace {

// One bone turned about Y by each clip (as tests/test_anim_player.cpp): Idle 0, Walk 60, Sweep 0 -> 90 over 1 s,
// Long 30 (2 s), Run 0 -> 360 over 0.7 s (a loop whose place shows in the pose).
khy::ModelData model() {
    khy::ModelData m;
    khy::ModelBone root;
    root.name = "root";
    m.bones.push_back(root);
    auto clip = [](const char* name, float duration, auto degreesAt) {
        khy::ModelAnimation a;
        a.name = name;
        a.duration = duration;
        a.sampleRate = 30.0f;
        const int n = static_cast<int>(std::lround(duration * 30.0f)) + 1;
        for (int f = 0; f < n; ++f) {
            const float t = static_cast<float>(f) / 30.0f;
            a.frames.push_back({ glm::rotate(glm::mat4(1.0f), glm::radians(degreesAt(t)), glm::vec3(0, 1, 0)) });
        }
        return a;
    };
    m.animations.push_back(clip("Idle", 1.0f, [](float) { return 0.0f; }));
    m.animations.push_back(clip("Walk", 1.0f, [](float) { return 60.0f; }));
    m.animations.push_back(clip("Sweep", 1.0f, [](float t) { return 90.0f * t; }));
    m.animations.push_back(clip("Long", 2.0f, [](float) { return 30.0f; }));
    m.animations.push_back(clip("Run", 0.7f, [](float t) { return 360.0f * t / 0.7f; }));
    return m;
}

const khy::net::AnimSync& animSync() {
    static const khy::net::AnimSync s({ "Idle", "Walk", "Sweep", "Long", "Run" }, { "speed", "aim" });
    return s;
}

// How far apart two places are, in seconds of the clip (the short way round a loop).
float apart(float a, float b, float length, bool loop) {
    float d = a - b;
    if (loop) d -= std::round(d);
    return std::fabs(d) * length;
}

} // namespace

TEST(AnimSync, BytesRoundTripAndStaySmall) {
    khy::net::AnimSyncState s;
    s.layers.push_back({ 0, 4, false, true, 1234.5678, 1.0f / 0.7f, 1.0f });
    s.layers.push_back({ 1, 2, true, false, 0.25, 0.0f, 0.5f });
    s.parameters.push_back({ 0, 3.5f });
    s.parameters.push_back({ 1, -0.75f });
    const std::vector<uint8_t> bytes = animSync().write(s);
    EXPECT_LE(bytes.size(), 16u) << "two layers and two parameters";
    khy::net::AnimSyncState back;
    ASSERT_TRUE(animSync().read(bytes, 1240.0, back)); // read 5.4 s later: the start comes back whole
    ASSERT_EQ(back.layers.size(), 2u);
    EXPECT_NEAR(back.layers[0].start, 1234.5678, 0.001);
    EXPECT_NEAR(back.layers[0].rate, 1.0f / 0.7f, 1.0f / 512.0f);
    EXPECT_TRUE(back.layers[1].frozen);
    EXPECT_NEAR(back.layers[1].start, 0.25, 1.0 / 1023.0);
    EXPECT_NEAR(back.layers[1].weight, 0.5f, 1.0f / 127.0f);
    ASSERT_EQ(back.parameters.size(), 2u);
    EXPECT_NEAR(back.parameters[1].value, -0.75f, 1.0f / 64.0f);
    // The most it can be: 4 layers and 8 parameters fit in NetPlayerState::anim.
    khy::net::AnimSyncState most;
    for (uint8_t i = 0; i < 4; ++i) most.layers.push_back({ i, 3, false, true, 99.0, -2.0f, 0.3f });
    const khy::net::AnimSync wide({ "a", "b", "c", "d" }, { "p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7" });
    for (uint8_t i = 0; i < 8; ++i) most.parameters.push_back({ i, 1.0f });
    EXPECT_LE(wide.write(most).size(), khy::net::kMaxPlayerAnimBytes);
    static_assert(khy::net::kMaxAnimBytes == khy::net::kMaxPlayerAnimBytes);
}

TEST(AnimSync, BadBytesAreRefused) {
    khy::net::AnimSyncState out;
    EXPECT_FALSE(animSync().read({}, 0.0, out));
    khy::net::AnimSyncState s;
    s.layers.push_back({ 0, 40, false, true, 1.0, 1.0f, 1.0f }); // a state past the five names
    const khy::net::AnimSync more({ std::vector<std::string>(50, "x") });
    EXPECT_FALSE(animSync().read(more.write(s), 1.0, out));
    EXPECT_TRUE(out.layers.empty());
    std::vector<uint8_t> junk(3, 0xff);
    EXPECT_FALSE(animSync().read(junk, 1.0, out));
}

TEST(AnimSync, ItTravelsInThePlayersState) {
    khy::net::NetPlayerState p;
    p.anim = { 1, 2, 3, 4, 5 };
    p.extra = { 9 };
    std::vector<uint8_t> buf;
    {
        khy::net::WriteStream w(buf);
        khy::net::serialize(w, p);
    }
    khy::net::NetPlayerState back;
    khy::net::ReadStream r(buf.data(), buf.size());
    khy::net::serialize(r, back);
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(back.anim, p.anim);
    EXPECT_EQ(back.extra, p.extra);
}

// The goal of the row: at 100 ms of lag and 5% of the packets lost, the remote copy shows the same state at the
// same place within one frame (1/60 s), drawn 150 ms behind as remote players are (lag plus the interpolation
// delay). Through clip changes and a speed change: for a quarter second after each, the change may show a packet
// (or a lost packet) late and settle; those frames are counted apart and must stay under a tenth of a second off.
TEST(AnimSync, TwoMachinesShowTheSameClipWithinAFrameAt100msLagAnd5PercentLoss) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer sender(set), remote(set);
    const double lag = 0.1, behind = 0.15, frame = 1.0 / 60.0;
    struct Packet {
        double arrives, sent;
        std::vector<uint8_t> bytes;
    };
    std::deque<Packet> wire;
    std::vector<std::pair<double, khy::net::AnimSyncState>> history; // what the sender showed, for the check
    uint32_t rng = 82u;
    auto lost = [&] {
        rng = rng * 1664525u + 1013904223u;
        return (rng >> 8) % 100u < 5u;
    };
    khy::net::AnimSyncState last;
    bool haveLast = false;
    int checked = 0, lostCount = 0;
    float worst = 0.0f, worstSettling = 0.0f;
    const double changes[] = { 102.0, 104.0, 105.0, 106.0 + 20.0 * frame };
    auto settling = [&](double t) {
        for (double c : changes)
            if (t >= c - 1e-9 && t < c + 0.25) return true;
        return false;
    };
    sender.play("Walk", 0.0f);
    for (int f = 0; f < 60 * 8; ++f) {
        const double now = 100.0 + f * frame; // the shared clock
        if (f == 60 * 2) sender.play("Run", 0.2f);
        if (f == 60 * 4) sender.find("Run")->speed = 1.6f;
        if (f == 60 * 5) sender.play("Long", 0.2f);
        if (f == 60 * 6 + 20) sender.play("Run", 0.1f);
        sender.update(static_cast<float>(frame));
        const khy::net::AnimSyncState shown = animSync().capture(sender, now);
        history.push_back({ now, shown });
        if (f % 2 == 0) { // 30 states a second, as NetClient sends them
            if (lost()) ++lostCount;
            else wire.push_back({ now + lag, now, animSync().write(shown) });
        }
        // The remote machine: the newest state sent at or before the time it draws the player at.
        const double drawAt = now - behind;
        while (!wire.empty() && wire.front().arrives <= now) {
            khy::net::AnimSyncState got;
            if (wire.front().sent <= drawAt + 1e-9 && animSync().read(wire.front().bytes, now, got)) {
                last = got;
                haveLast = true;
                wire.pop_front();
            } else {
                break;
            }
        }
        if (!haveLast) continue;
        animSync().apply(remote, last, drawAt, static_cast<float>(frame));
        remote.update(static_cast<float>(frame));
        // What the sender showed at drawAt: its state then, and its place.
        const auto& then = history[static_cast<size_t>(std::lround((drawAt - 100.0) / frame))];
        ASSERT_FALSE(then.second.layers.empty());
        const khy::net::AnimSyncLayer& want = then.second.layers[0];
        const khy::AnimState* cur = remote.layer(0).current();
        ASSERT_NE(cur, nullptr);
        if (cur->key() != animSync().states()[want.state]) {
            EXPECT_TRUE(settling(drawAt)) << "a different clip outside a change, at " << drawAt;
            continue;
        }
        const float length = cur->length();
        const float d = apart(cur->normalizedTime(), khy::net::AnimSync::placeAt(want, drawAt), length, want.loop);
        if (settling(drawAt)) {
            worstSettling = std::max(worstSettling, d);
        } else {
            worst = std::max(worst, d);
            ++checked;
        }
    }
    EXPECT_GT(lostCount, 3) << "the loss really happened";
    EXPECT_GT(checked, 60 * 6) << "steady play checked for most of the 8 s";
    EXPECT_LE(worst, static_cast<float>(frame)) << "within one frame";
    EXPECT_LE(worstSettling, 0.1f) << "a change settles without a jump";
}

// A clip changes on the remote copy no later than one packet after the drawn time reaches the change.
TEST(AnimSync, ASwitchArrivesWithinOnePacket) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer sender(set), remote(set);
    sender.play("Idle", 0.0f);
    sender.update(0.01f);
    animSync().apply(remote, animSync().capture(sender, 10.0), 10.0);
    remote.update(0.0f);
    EXPECT_EQ(remote.layer(0).current()->key(), "Idle");
    sender.play("Sweep", 0.0f);
    sender.update(0.25f); // a quarter in
    khy::net::AnimSyncState got;
    ASSERT_TRUE(animSync().read(animSync().write(animSync().capture(sender, 10.25)), 10.25, got));
    animSync().apply(remote, got, 10.25, 0.0f, 0.0f);
    remote.update(0.0f);
    ASSERT_EQ(remote.layer(0).current()->key(), "Sweep");
    EXPECT_NEAR(remote.layer(0).current()->normalizedTime(), 0.25f, 0.01f);
    // Later on the remote clock the same bytes still say where it is: no packet needed to keep going.
    animSync().apply(remote, got, 10.5, 0.0f, 0.0f);
    remote.update(0.0f);
    EXPECT_NEAR(remote.layer(0).current()->normalizedTime(), 0.5f, 0.02f);
}

TEST(AnimSync, ParametersAndUpperLayersFollow) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer sender(set), remote(set);
    sender.play("Walk", 0.0f);
    khy::AnimPlay upper;
    upper.fade = 0.0f;
    upper.layer = 1;
    sender.play("Sweep", upper);
    sender.layer(1).setWeight(0.4f);
    sender.setParameter("speed", 4.25f);
    sender.update(0.1f);
    khy::net::AnimSyncState got;
    ASSERT_TRUE(animSync().read(animSync().write(animSync().capture(sender, 5.0)), 5.0, got));
    animSync().apply(remote, got, 5.0, 0.0f, 0.0f);
    remote.update(0.0f);
    ASSERT_NE(remote.layer(1).current(), nullptr);
    EXPECT_EQ(remote.layer(1).current()->key(), "Sweep");
    EXPECT_NEAR(remote.layer(1).weight(), 0.4f, 0.01f);
    EXPECT_NEAR(remote.parameter("speed"), 4.25f, 1.0f / 64.0f);
}

// Step 2: the clock a remote player's animator is applied at (Climb Race, PlayerBody::showRemoteAnim) is the one its
// state is drawn at: the shared clock less the interpolation delay.
TEST(AnimSync, RemotePlayersAreAnimatedAtTheClockTheyAreDrawnAt) {
    khy::net::NetConfig config;
    config.interpolationDelay = 0.25;
    khy::NetModule net(config);
    const double shared = net.sharedTime();
    const double drawn = net.remoteDrawTime();
    EXPECT_NEAR(shared - drawn, 0.25, 0.01);
}
