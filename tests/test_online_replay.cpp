// Replays of online games (ENG-F54, docs/DETERMINISM.md "Online games"):
// a TapeTransport records what a session received, and plays it back with
// no network so the session runs exactly as it did.

#include "backends/sdl/TestHarness.h"
#include "khy/net/NetSession.h"
#include "khy/net/TapeTransport.h"
#include "khy/net/Transport.h"

#include <gtest/gtest.h>

#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "TestOptional.h"

using namespace khy::net;

namespace {

// A replay's "net" stream in a vector: lines made on a frame, handed back
// on that frame or later (what Application does with a replay's data lines).
struct VectorTape {
    struct Line {
        uint64_t frame = 0;
        std::string text;
    };
    std::vector<Line> lines;
    uint64_t frame = 0;
    size_t next = 0;

    TapeIo recorder() {
        TapeIo io;
        io.write = [this](const std::string& l) { lines.push_back({ frame, l }); };
        return io;
    }
    TapeIo player() {
        TapeIo io;
        io.next = [this]() -> const std::string* { return next < lines.size() && lines[next].frame <= frame ? &lines[next].text : nullptr; };
        io.take = [this] { ++next; };
        return io;
    }
};

NetPlayerState walking(double t, float x0) {
    NetPlayerState s;
    s.position = glm::vec3(x0, 0.0f, static_cast<float>(-3.0 * t));
    s.velocity = glm::vec3(0, 0, -3);
    s.yaw = 180.0f;
    s.speed = 3.0f;
    return s;
}

// What a session saw, frame by frame, as text: every bit of every
// position (as hex floats) and every event, so "the same" means identical.
std::string describe(const std::vector<RemotePlayer>& players) {
    std::ostringstream o;
    o << std::hexfloat;
    for (const RemotePlayer& p : players) {
        o << int(p.id) << ' ' << p.name << ' ' << p.hasState;
        if (p.hasState) o << ' ' << p.state.position.x << ' ' << p.state.position.y << ' ' << p.state.position.z << ' ' << p.state.yaw;
        o << ';';
    }
    return o.str();
}

std::string describe(const GameEventMsg& e) {
    std::ostringstream o;
    o << "event " << int(e.fromPlayer) << ' ' << e.kind << ':';
    for (uint8_t b : e.payload) o << ' ' << int(b);
    return o.str();
}

constexpr double kDt = 1.0 / 60.0;
constexpr int kFrames = 240;

// A host and two guests on a bad simulated line (lag, jitter, loss: what
// arrives when is random). Guest 1 is recorded through a TapeTransport;
// the other guest leaves halfway. Returns guest 1's trace.
std::string playRecordedGuest(VectorTape& tape) {
    LoopbackNetwork net(7);
    net.conditions.latencyMs = 40.0f;
    net.conditions.jitterMs = 15.0f;
    net.conditions.lossPercent = 10.0f;
    LoopbackTransport hostT(net), aT(net), bT(net);
    NetServer host(hostT);
    EXPECT_TRUE(host.start(6000, "Host", ""));
    TapeTransport recorded(aT, tape.recorder());
    NetClient a(recorded), b(bT);
    std::string trace;
    a.onEvent = [&](const GameEventMsg& e) { trace += describe(e) + "\n"; };
    a.onPlayer = [&](uint8_t id, bool joined) { trace += "player " + std::to_string(id) + (joined ? " joined\n" : " left\n"); };
    EXPECT_TRUE(a.connect("localhost", 6000, "A", ""));
    EXPECT_TRUE(b.connect("localhost", 6000, "B", ""));
    double now = 0.0;
    for (int f = 0; f < kFrames; ++f) {
        tape.frame = static_cast<uint64_t>(f);
        now += kDt;
        net.advance(kDt);
        host.setLocalState(walking(now, 0.0f));
        a.setLocalState(walking(now, 5.0f));
        if (f < kFrames / 2) b.setLocalState(walking(now, 10.0f));
        if (f == kFrames / 2) b.disconnect();
        if (f % 30 == 10) host.sendEvent(7, { static_cast<uint8_t>(f), 42 });
        host.update(now);
        a.update(now);
        b.update(now);
        trace += std::to_string(f) + " " + std::to_string(int(a.status())) + " " + std::to_string(a.playerId()) + " " + describe(a.players(now)) + "\n";
    }
    return trace;
}

// The same guest from the tape alone: no host, no network.
std::string playGuestFromTape(VectorTape& tape, TapeTransport& played) {
    NetClient a(played);
    std::string trace;
    a.onEvent = [&](const GameEventMsg& e) { trace += describe(e) + "\n"; };
    a.onPlayer = [&](uint8_t id, bool joined) { trace += "player " + std::to_string(id) + (joined ? " joined\n" : " left\n"); };
    EXPECT_TRUE(a.connect("the address doesn't matter", 1, "A", ""));
    double now = 0.0;
    for (int f = 0; f < kFrames; ++f) {
        tape.frame = static_cast<uint64_t>(f);
        now += kDt;
        a.setLocalState(walking(now, 5.0f));
        a.update(now);
        trace += std::to_string(f) + " " + std::to_string(int(a.status())) + " " + std::to_string(a.playerId()) + " " + describe(a.players(now)) + "\n";
    }
    return trace;
}

} // namespace

TEST(OnlineReplay, Base64RoundTripsEveryLengthAndRefusesJunk) {
    std::vector<uint8_t> bytes;
    for (int n = 0; n < 70; ++n) {
        bytes.push_back(static_cast<uint8_t>(n * 37 + 11));
        const std::string text = TapeTransport::base64(bytes.data(), bytes.size());
        std::vector<uint8_t> back;
        ASSERT_TRUE(TapeTransport::unbase64(text, back)) << text;
        EXPECT_EQ(back, bytes);
        EXPECT_EQ(text.find(' '), std::string::npos);
    }
    std::vector<uint8_t> out;
    EXPECT_EQ(TapeTransport::base64(nullptr, 0), "-");
    EXPECT_TRUE(TapeTransport::unbase64("-", out));
    EXPECT_TRUE(out.empty());
    EXPECT_EQ(TapeTransport::base64(reinterpret_cast<const uint8_t*>("Man"), 3), "TWFu");
    for (const char* bad : { "", "abc", "ab!d", "=AAA", "A=AA", "AA=A", "AA==AAAA" }) EXPECT_FALSE(TapeTransport::unbase64(bad, out)) << bad;
}

TEST(OnlineReplay, EventLinesRoundTrip) {
    NetEvent r;
    r.type = NetEvent::Type::Received;
    r.peer = 3;
    r.channel = Channel::Unreliable;
    r.data = { 0, 255, 7 };
    uint64_t poll = 0;
    auto back = TapeTransport::parseEventLine(TapeTransport::eventLine(41, r), poll);
    KHY_ASSERT_HAS_VALUE(back);
    EXPECT_EQ(poll, 41u);
    EXPECT_EQ(back->type, NetEvent::Type::Received);
    EXPECT_EQ(back->peer, 3u);
    EXPECT_EQ(back->channel, Channel::Unreliable);
    EXPECT_EQ(back->data, r.data);
    NetEvent c;
    c.type = NetEvent::Type::Connected;
    c.peer = 9;
    back = TapeTransport::parseEventLine(TapeTransport::eventLine(0, c), poll);
    KHY_ASSERT_HAS_VALUE(back);
    EXPECT_EQ(back->type, NetEvent::Type::Connected);
    EXPECT_EQ(back->peer, 9u);
    EXPECT_FALSE(TapeTransport::parseEventLine("e 1 r 2 3 AAAA", poll)) << "channel 3";
    EXPECT_FALSE(TapeTransport::parseEventLine("e 1 x 2", poll));
    EXPECT_FALSE(TapeTransport::parseEventLine("h 27960 1", poll));
}

TEST(OnlineReplay, AGuestPlaysBackExactlyWithNoNetwork) {
    VectorTape tape;
    const std::string live = playRecordedGuest(tape);
    ASSERT_NE(live.find("event 0 7: 10 42"), std::string::npos) << "the host's events arrived";
    ASSERT_NE(live.find(" left"), std::string::npos) << "the other guest left";
    ASSERT_NE(live.find(" B 1 "), std::string::npos) << "and was seen moving first";
    ASSERT_FALSE(tape.lines.empty());
    for (const auto& l : tape.lines) EXPECT_EQ(l.text.find('\n'), std::string::npos);

    TapeTransport played(tape.player());
    const std::string replayed = playGuestFromTape(tape, played);
    EXPECT_EQ(replayed, live) << "every frame, every remote player's position to the bit, every event";
    EXPECT_EQ(played.mismatch(), "");
    EXPECT_EQ(tape.next, tape.lines.size()) << "the whole tape was used";
}

TEST(OnlineReplay, AGuestThatTakesAnotherPathIsTold) {
    VectorTape tape;
    playRecordedGuest(tape);
    TapeTransport played(tape.player());
    std::string err;
    EXPECT_FALSE(played.host(6000, 4, &err)) << "the recording connected, it never hosted";
    EXPECT_NE(played.mismatch().find("no host here"), std::string::npos) << played.mismatch();
}

TEST(OnlineReplay, AHostPlaysBackItsGuestsWithNoNetwork) {
    // Record the host's side: its guests' moves and events come back from the tape.
    auto run = [](VectorTape& tape, bool live) {
        LoopbackNetwork net(3);
        net.conditions.latencyMs = 30.0f;
        net.conditions.jitterMs = 10.0f;
        net.conditions.lossPercent = 5.0f;
        LoopbackTransport hostT(net), aT(net);
        std::unique_ptr<TapeTransport> t = live ? std::make_unique<TapeTransport>(hostT, tape.recorder()) : std::make_unique<TapeTransport>(tape.player());
        NetServer host(*t);
        std::string trace;
        host.onEvent = [&](const GameEventMsg& e) { trace += describe(e) + "\n"; };
        host.onPlayer = [&](uint8_t id, bool joined) { trace += "player " + std::to_string(id) + (joined ? " joined\n" : " left\n"); };
        EXPECT_TRUE(host.start(6100, "Host", ""));
        std::unique_ptr<NetClient> a;
        if (live) {
            a = std::make_unique<NetClient>(aT);
            EXPECT_TRUE(a->connect("localhost", 6100, "A", ""));
        }
        double now = 0.0;
        for (int f = 0; f < kFrames; ++f) {
            tape.frame = static_cast<uint64_t>(f);
            now += kDt;
            net.advance(kDt);
            host.setLocalState(walking(now, 0.0f));
            if (a) {
                a->setLocalState(walking(now, 4.0f));
                if (f % 40 == 20) a->sendEvent(3, { static_cast<uint8_t>(f) });
                a->update(now);
            }
            host.update(now);
            trace += std::to_string(f) + " " + describe(host.players(now)) + "\n";
        }
        if (!live) {
            EXPECT_EQ(t->mismatch(), "");
        }
        return trace;
    };
    VectorTape tape;
    const std::string live = run(tape, true);
    ASSERT_NE(live.find("event 1 3: 20"), std::string::npos) << "the guest's events reached the host";
    const std::string replayed = run(tape, false);
    EXPECT_EQ(replayed, live);
    EXPECT_EQ(tape.next, tape.lines.size());
}

TEST(OnlineReplay, DataLinesSurviveTheReplayFile) {
    khy::Replay r;
    r.seed = 5;
    r.dts = { 0.016f, 0.016f, 0.017f };
    r.data.push_back({ 0, "net", "env join:K7M-Q2P" });
    r.data.push_back({ 1, "net", "e 0 r 1 0 TWFu" });
    r.data.push_back({ 1, "other", "  starts with spaces" });
    r.data.push_back({ 2, "net", "" });
    khy::Replay back;
    std::string err;
    ASSERT_TRUE(back.parse(r.serialize(), &err)) << err;
    EXPECT_EQ(back.data, r.data);
    EXPECT_FALSE(back.parse("khy-replay 1\ndata 1 Bad!Stream x\ntape\nkhy-input-tape 1\n", &err));
    EXPECT_FALSE(back.parse("khy-replay 1\ndata 5 net a\ndata 4 net b\ntape\nkhy-input-tape 1\n", &err)) << "out of frame order";
}
