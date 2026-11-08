// Rollback over a connection (kke/net/RollbackLink.h, ENG-F55): players and
// spectators on the loopback network with lag, jitter and loss.
#include "kke/net/RollbackLink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <random>

using namespace kke;
using namespace kke::net;

namespace {

constexpr int kSeats = 4;

// A deterministic toy: up to four players push themselves around and bump
// into each other; a generator in the state decides who gets thrown.
struct Toy {
    struct State {
        int32_t frame = 0;
        int32_t pos[kSeats] = {};
        int32_t vel[kSeats] = {};
        uint32_t rng = 12345;
        int32_t hits = 0;
    } s;
    std::vector<uint64_t> history; // spectators: the checksum after each frame (they never roll back)

    void step(const std::vector<Bytes>& in) {
        for (size_t p = 0; p < in.size() && p < kSeats; ++p) {
            const int push = in[p][0] < 128 ? int{ in[p][0] } : int{ in[p][0] } - 256; // the byte as a signed push
            s.vel[p] = std::clamp(s.vel[p] + push, -10, 10);
            s.pos[p] += s.vel[p];
            if (in[p][1] & 1) s.vel[p] = 0;
        }
        s.rng = s.rng * 1664525u + 1013904223u;
        for (size_t a = 0; a < in.size(); ++a)
            for (size_t b = a + 1; b < in.size(); ++b)
                if (s.pos[a] == s.pos[b]) {
                    s.hits += 1;
                    s.pos[(s.rng >> 16) & 1 ? a : b] += 3;
                }
        ++s.frame;
        history.push_back(fnv1a(save()));
    }
    Bytes save() const {
        Bytes b(sizeof s);
        std::memcpy(b.data(), &s, sizeof s);
        return b;
    }
    void load(const Bytes& b) { std::memcpy(&s, b.data(), sizeof s); }
    RollbackGame game() {
        RollbackGame g;
        g.save = [this] { return save(); };
        g.load = [this](const Bytes& b) {
            load(b);
            history.resize(static_cast<size_t>(s.frame));
        };
        g.advance = [this](const std::vector<Bytes>& in) { step(in); };
        return g;
    }
};

Bytes pressed(int player, int frame) {
    const int push = ((frame * 7 + player * 13 + frame / 5) % 5) - 2;
    const int button = ((frame / 9 + player) % 3 == 0) ? 1 : 0;
    return { static_cast<uint8_t>(static_cast<int8_t>(push)), static_cast<uint8_t>(button) };
}

// The match run straight through on a recording: what every machine must end up with.
Toy::State replay(const std::vector<std::vector<Bytes>>& log, int frames) {
    Toy t;
    for (int f = 0; f < frames && f < static_cast<int>(log.size()); ++f) t.step(log[static_cast<size_t>(f)]);
    return t.s;
}

bool same(const Toy::State& a, const Toy::State& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// A spectator keeps a few frames in hand, so it ends just behind the players: compare the newest frame
// it watched with the host's state at that frame.
void expectWatched(const Toy& spectator, const Toy& host, int frames, const char* who) {
    ASSERT_GE(spectator.history.size() + 8, static_cast<size_t>(frames)) << who << " fell behind";
    ASSERT_FALSE(spectator.history.empty()) << who;
    const size_t at = std::min(spectator.history.size(), host.history.size()) - 1;
    EXPECT_EQ(spectator.history[at], host.history[at]) << who << " at frame " << at + 1;
}

RollbackLinkConfig config(int players) {
    RollbackLinkConfig c;
    c.rollback.players = players;
    c.rollback.inputSize = 2;
    c.rollback.inputDelay = 2;
    c.rollback.maxPrediction = 8;
    c.rollback.checksumInterval = 10;
    c.game = "test.toy";
    c.gameVersion = 3;
    c.seed = 0xC0FFEE;
    return c;
}

struct Machine {
    Toy toy;
    LoopbackTransport transport;
    RollbackLink link;
    std::vector<RollbackLinkEvent> events;
    Machine(LoopbackNetwork& net, const RollbackLinkConfig& c) : transport(net), link(transport, toy.game(), c) {}
    void update() {
        link.update();
        for (auto& e : link.takeEvents()) events.push_back(e);
    }
    int count(RollbackLinkEvent::Kind kind) const {
        return static_cast<int>(std::count_if(events.begin(), events.end(), [kind](const RollbackLinkEvent& e) { return e.kind == kind; }));
    }
};

constexpr uint16_t kPort = 7100;
constexpr double kDt = 1.0 / 60.0;

struct World {
    LoopbackNetwork net{ 5 };
    std::vector<std::unique_ptr<Machine>> m;
    Machine& add(const RollbackLinkConfig& c) {
        m.push_back(std::make_unique<Machine>(net, c));
        return *m.back();
    }
    // One 60 Hz tick of the world. Players stop at `frames` and hold (keep sending) after that.
    void tick(int frames) {
        net.advance(kDt);
        for (auto& x : m) x->update();
        for (auto& x : m) {
            RollbackLink& l = x->link;
            if (l.phase() == RollbackLink::Phase::Playing) {
                if (l.frame() < frames) l.tick(pressed(l.seat(), l.frame()));
                else l.hold();
            } else if (l.phase() == RollbackLink::Phase::Spectating || l.phase() == RollbackLink::Phase::Ended) {
                if (l.frame() < frames) l.tick({});
            }
        }
    }
    void run(int ticks, int frames) {
        for (int i = 0; i < ticks; ++i) tick(frames);
    }
};

} // namespace

TEST(RollbackLink, TwoPlayersOnABadNetworkEndUpInTheSameState) {
    World w;
    w.net.conditions.latencyMs = 40.0f;
    w.net.conditions.jitterMs = 15.0f;
    w.net.conditions.lossPercent = 10.0f;
    Machine& host = w.add(config(2));
    Machine& guest = w.add(config(2));
    ASSERT_TRUE(host.link.host(kPort, "Kees"));
    ASSERT_TRUE(guest.link.join("localhost", kPort, "Mayi"));
    EXPECT_EQ(host.link.phase(), RollbackLink::Phase::Lobby);
    const int frames = 600;
    w.run(1200, frames);

    ASSERT_EQ(host.link.phase(), RollbackLink::Phase::Playing);
    ASSERT_EQ(guest.link.phase(), RollbackLink::Phase::Playing);
    EXPECT_EQ(host.link.seat(), 0);
    EXPECT_EQ(guest.link.seat(), 1);
    EXPECT_EQ(guest.link.seed(), 0xC0FFEEu) << "the host's seed reaches the guest";
    ASSERT_EQ(guest.link.names().size(), 2u);
    EXPECT_EQ(guest.link.names()[0], "Kees");
    EXPECT_EQ(host.link.names()[1], "Mayi");
    EXPECT_EQ(host.link.frame(), frames);
    EXPECT_EQ(guest.link.frame(), frames);
    EXPECT_TRUE(same(host.toy.s, guest.toy.s)) << "both machines ran the same match";
    ASSERT_GE(host.link.loggedFrames(), frames);
    EXPECT_TRUE(same(host.toy.s, replay(host.link.inputLog(), frames))) << "the recording replays to the same state";
    EXPECT_EQ(host.link.inputLog()[300], guest.link.inputLog()[300]);
    EXPECT_GT(host.link.stats()->rollbacks + guest.link.stats()->rollbacks, 0u) << "with 40 ms of lag, guesses were wrong sometimes";
    EXPECT_EQ(host.count(RollbackLinkEvent::Kind::Desync) + guest.count(RollbackLinkEvent::Kind::Desync), 0);
    EXPECT_GT(host.link.rttMs(), 0.0f);
}

TEST(RollbackLink, SpectatorsWatchTheSameMatchEvenWhenTheyComeLate) {
    World w;
    w.net.conditions.latencyMs = 25.0f;
    w.net.conditions.lossPercent = 5.0f;
    Machine& host = w.add(config(2));
    Machine& early = w.add(config(2));
    ASSERT_TRUE(host.link.host(kPort, "Host"));
    ASSERT_TRUE(early.link.join("localhost", kPort, "Early", /*spectate=*/true));
    w.run(20, 0);
    EXPECT_EQ(early.link.phase(), RollbackLink::Phase::Lobby) << "a spectator does not take the seat";
    Machine& guest = w.add(config(2));
    ASSERT_TRUE(guest.link.join("localhost", kPort, "Guest"));
    const int frames = 900;
    w.run(400, frames);
    ASSERT_EQ(host.link.phase(), RollbackLink::Phase::Playing);
    ASSERT_GT(host.link.frame(), 300);
    Machine& late = w.add(config(2));
    ASSERT_TRUE(late.link.join("localhost", kPort, "Late")); // no spectate flag: the match runs, so it watches
    w.run(900, frames);

    EXPECT_EQ(early.link.phase(), RollbackLink::Phase::Spectating);
    EXPECT_EQ(late.link.phase(), RollbackLink::Phase::Spectating);
    EXPECT_EQ(late.link.seat(), -1);
    EXPECT_EQ(host.link.spectators(), 2);
    ASSERT_EQ(host.link.frame(), frames);
    expectWatched(early.toy, host.toy, frames, "the early spectator");
    expectWatched(late.toy, host.toy, frames, "the late spectator"); // it caught up
    EXPECT_EQ(late.link.seed(), host.link.seed());
}

TEST(RollbackLink, FourPlayersThroughTheHostConverge) {
    World w;
    w.net.conditions.latencyMs = 30.0f;
    w.net.conditions.jitterMs = 10.0f;
    w.net.conditions.lossPercent = 8.0f;
    Machine& host = w.add(config(4));
    ASSERT_TRUE(host.link.host(kPort, "P1"));
    for (int i = 0; i < 3; ++i) ASSERT_TRUE(w.add(config(4)).link.join("localhost", kPort, "P" + std::to_string(i + 2)));
    const int frames = 500;
    w.run(1200, frames);
    for (auto& m : w.m) {
        ASSERT_EQ(m->link.phase(), RollbackLink::Phase::Playing);
        EXPECT_EQ(m->link.frame(), frames);
        EXPECT_TRUE(same(m->toy.s, host.toy.s)) << "seat " << m->link.seat();
        EXPECT_EQ(m->count(RollbackLinkEvent::Kind::Desync), 0);
    }
    std::vector<int> seats;
    seats.reserve(w.m.size());
    for (auto& m : w.m) seats.push_back(m->link.seat());
    std::sort(seats.begin(), seats.end());
    EXPECT_EQ(seats, (std::vector<int>{ 0, 1, 2, 3 }));
}

TEST(RollbackLink, APlayerWhoLeavesPlaysZerosOnEveryMachine) {
    World w;
    w.net.conditions.latencyMs = 20.0f;
    Machine& host = w.add(config(3));
    ASSERT_TRUE(host.link.host(kPort, "A"));
    Machine& b = w.add(config(3));
    Machine& c = w.add(config(3));
    Machine& watcher = w.add(config(3));
    ASSERT_TRUE(b.link.join("localhost", kPort, "B"));
    w.run(10, 0);
    ASSERT_TRUE(c.link.join("localhost", kPort, "C"));
    ASSERT_TRUE(watcher.link.join("localhost", kPort, "W", true));
    const int frames = 700;
    w.run(300, frames);
    ASSERT_EQ(c.link.phase(), RollbackLink::Phase::Playing);
    const int cSeat = c.link.seat();
    c.link.leave();
    w.run(900, frames);

    ASSERT_EQ(host.count(RollbackLinkEvent::Kind::Left), 1);
    ASSERT_EQ(b.count(RollbackLinkEvent::Kind::Left), 1);
    const auto leftOf = [](const Machine& m) {
        for (const auto& e : m.events)
            if (e.kind == RollbackLinkEvent::Kind::Left) return e;
        return RollbackLinkEvent{};
    };
    EXPECT_EQ(leftOf(host).seat, cSeat);
    EXPECT_EQ(leftOf(b).frame, leftOf(host).frame) << "everyone uses the host's frame";
    EXPECT_EQ(leftOf(watcher).frame, leftOf(host).frame);
    EXPECT_EQ(host.link.frame(), frames);
    EXPECT_EQ(b.link.frame(), frames);
    EXPECT_TRUE(same(host.toy.s, b.toy.s));
    expectWatched(watcher.toy, host.toy, frames, "the spectator");
    const auto& log = host.link.inputLog();
    EXPECT_EQ(log[static_cast<size_t>(frames - 1)][static_cast<size_t>(cSeat)], (Bytes{ 0, 0 }));
    EXPECT_TRUE(same(host.toy.s, replay(log, frames)));
}

TEST(RollbackLink, TheGuestHearsWhenTheHostIsGone) {
    World w;
    Machine& host = w.add(config(2));
    Machine& guest = w.add(config(2));
    ASSERT_TRUE(host.link.host(kPort, "H"));
    ASSERT_TRUE(guest.link.join("localhost", kPort, "G"));
    w.run(120, 1000);
    ASSERT_EQ(guest.link.phase(), RollbackLink::Phase::Playing);
    host.link.leave();
    w.run(120, 1000);
    EXPECT_EQ(guest.link.phase(), RollbackLink::Phase::Ended);
    EXPECT_EQ(guest.count(RollbackLinkEvent::Kind::HostLost), 1);
    EXPECT_EQ(guest.link.tick(pressed(1, 0)), RollbackLink::Tick::NotRunning);
}

TEST(RollbackLink, AnotherGameAFullMatchAndNoRoomToWatchAreRefused) {
    World w;
    RollbackLinkConfig c = config(2);
    c.maxSpectators = 1;
    Machine& host = w.add(c);
    ASSERT_TRUE(host.link.host(kPort, "H"));
    RollbackLinkConfig other = config(2);
    other.gameVersion = 4;
    Machine& wrong = w.add(other);
    ASSERT_TRUE(wrong.link.join("localhost", kPort, "Old"));
    Machine& guest = w.add(c);
    ASSERT_TRUE(guest.link.join("localhost", kPort, "G"));
    w.run(30, 100);
    EXPECT_EQ(wrong.link.phase(), RollbackLink::Phase::Ended);
    ASSERT_EQ(wrong.count(RollbackLinkEvent::Kind::Refused), 1);
    EXPECT_NE(wrong.events.back().name.find("version"), std::string::npos) << wrong.events.back().name;
    EXPECT_EQ(guest.link.phase(), RollbackLink::Phase::Playing);
    Machine& watcher = w.add(c);
    Machine& extra = w.add(c);
    ASSERT_TRUE(watcher.link.join("localhost", kPort, "W"));
    w.run(10, 100);
    ASSERT_TRUE(extra.link.join("localhost", kPort, "X"));
    w.run(30, 100);
    EXPECT_EQ(watcher.link.phase(), RollbackLink::Phase::Spectating);
    EXPECT_EQ(extra.link.phase(), RollbackLink::Phase::Ended);
    EXPECT_EQ(extra.count(RollbackLinkEvent::Kind::Refused), 1);
}

TEST(RollbackLink, GarbageFromAPeerChangesNothing) {
    World w;
    Machine& host = w.add(config(2));
    Machine& guest = w.add(config(2));
    ASSERT_TRUE(host.link.host(kPort, "H"));
    ASSERT_TRUE(guest.link.join("localhost", kPort, "G"));
    w.run(60, 300);
    ASSERT_EQ(host.link.phase(), RollbackLink::Phase::Playing);
    // a third peer that never says hello, then throws noise on both channels; and a forged packet
    LoopbackTransport noise(w.net);
    const PeerId toHost = noise.connect("localhost", kPort);
    std::mt19937 rng(3);
    std::vector<NetEvent> ignored;
    for (int i = 0; i < 400; ++i) {
        Bytes junk(rng() % 80);
        for (auto& b : junk) b = static_cast<uint8_t>(rng());
        if (!junk.empty() && i % 3 == 0) junk[0] = static_cast<uint8_t>(1 + rng() % 7); // looks like a message
        if (junk.size() > 3 && i % 5 == 0) {
            junk[0] = 'R';
            junk[2] = 1; // claims to be seat 1
        }
        noise.send(toHost, i % 2 ? Channel::Reliable : Channel::Unreliable, junk);
        noise.poll(ignored);
        w.tick(300);
    }
    w.run(400, 300);
    EXPECT_EQ(host.link.frame(), 300);
    EXPECT_EQ(guest.link.frame(), 300);
    EXPECT_TRUE(same(host.toy.s, guest.toy.s));
    EXPECT_TRUE(same(host.toy.s, replay(host.link.inputLog(), 300)));
    EXPECT_EQ(host.count(RollbackLinkEvent::Kind::Desync), 0);
}

TEST(RollbackLink, ThePlayerAheadGivesUpTicksSoTheOtherCatchesUp) {
    World w;
    w.net.conditions.latencyMs = 50.0f;
    Machine& host = w.add(config(2));
    Machine& guest = w.add(config(2));
    ASSERT_TRUE(host.link.host(kPort, "H"));
    ASSERT_TRUE(guest.link.join("localhost", kPort, "G"));
    // the guest's game hitches: it misses ticks now and then, so the host runs ahead
    for (int i = 0; i < 900; ++i) {
        w.net.advance(kDt);
        host.update();
        guest.update();
        if (host.link.phase() == RollbackLink::Phase::Playing) host.link.tick(pressed(0, host.link.frame()));
        if (guest.link.phase() == RollbackLink::Phase::Playing && i % 7 != 0) guest.link.tick(pressed(1, guest.link.frame()));
    }
    EXPECT_GT(host.link.skippedTicks(), 10u) << "the host waited for the slower machine";
    EXPECT_LE(std::abs(host.link.frame() - guest.link.frame()), 8) << "and they stayed close";
}
