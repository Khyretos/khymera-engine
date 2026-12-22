// Row 81, the engine side of the network scale-up: the interest grid (each player is sent only the players near it), player
// deltas (snapshots that send only what changed, in fewer bits) and per-connection limits (a flood costs a counter, and a
// connection that keeps flooding is dropped). The storm test (row 80, tools/khy_storm) measures the same on real sockets.
#include "khy/net/FloodGuard.h"
#include "khy/net/InterestGrid.h"
#include "khy/net/NetSession.h"
#include "khy/net/PlayerDeltas.h"
#include "khy/net/Protocol.h"
#include "khy/net/Transport.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace khy::net;

namespace {

// A server and its clients on one loopback network (as tests/test_net.cpp's Match).
struct Room {
    LoopbackNetwork net;
    LoopbackTransport serverT{ net };
    NetConfig config;
    NetServer server;
    std::vector<std::unique_ptr<LoopbackTransport>> clientT;
    std::vector<std::unique_ptr<NetClient>> clients;
    double now = 0.0;

    explicit Room(size_t n, const NetConfig& cfg) : config(cfg), server(serverT, cfg) {
        EXPECT_TRUE(server.start(5000, "Host", "SK_Host"));
        for (size_t i = 0; i < n; ++i) {
            clientT.push_back(std::make_unique<LoopbackTransport>(net));
            clients.push_back(std::make_unique<NetClient>(*clientT.back(), config));
            EXPECT_TRUE(clients.back()->connect("localhost", 5000, "P" + std::to_string(i), ""));
        }
    }
    void step(double dt = 1.0 / 60.0) {
        now += dt;
        net.advance(dt);
        server.update(now);
        for (auto& c : clients) c->update(now);
    }
    void run(double seconds) {
        const int steps = static_cast<int>(std::lround(seconds * 60.0));
        for (int i = 0; i < steps; ++i) step();
    }
    // What client `i` shows of player `id` (nullptr: hidden or unknown).
    bool sees(size_t i, uint8_t id, NetPlayerState* state = nullptr) const {
        for (const RemotePlayer& r : clients[i]->players(now))
            if (r.id == id && r.hasState) {
                if (state) *state = r.state;
                return true;
            }
        return false;
    }
};

NetPlayerState standing(float x, float z) {
    NetPlayerState s;
    s.position = glm::vec3(x, 0.0f, z);
    s.yaw = 90.0f;
    return s;
}

NetPlayerState running(double t, float x0, float z0, float speed) {
    NetPlayerState s;
    const float a = static_cast<float>(t) * 0.4f + x0 * 0.01f;
    s.position = glm::vec3(x0 + std::cos(a) * speed * 3.0f, 0.5f * std::sin(a * 3.0f), z0 + std::sin(a) * speed * 3.0f);
    s.velocity = glm::vec3(-std::sin(a), 0.0f, std::cos(a)) * speed * 1.2f;
    s.yaw = std::fmod(static_cast<float>(t) * 23.0f + x0, 360.0f);
    s.speed = speed;
    s.state = 2;
    s.extra = { 1, 2, 3, 4 };
    return s;
}

} // namespace

// ---------------------------------------------------------------- interest grid

TEST(NetScale, TheInterestGridFindsTheSameThingsAsALoopOverEveryone) {
    std::mt19937 rng(81);
    std::uniform_real_distribution<float> where(-600.0f, 600.0f), height(-5.0f, 40.0f);
    std::vector<glm::vec3> at(700);
    InterestGrid grid(24.0f);
    for (size_t i = 0; i < at.size(); ++i) {
        at[i] = glm::vec3(where(rng), height(rng), where(rng));
        grid.add(static_cast<uint16_t>(i), at[i]);
    }
    ASSERT_EQ(grid.size(), at.size());
    for (int q = 0; q < 60; ++q) {
        const glm::vec3 from(where(rng), height(rng), where(rng));
        const float radius = q % 3 == 0 ? 5.0f : q % 3 == 1 ? 60.0f : 900.0f; // inside a cell, a few cells, wider than the world
        std::vector<InterestGrid::Hit> hits;
        grid.within(from, radius, hits);
        std::vector<uint16_t> got, want;
        for (const InterestGrid::Hit& h : hits) {
            got.push_back(h.id);
            EXPECT_NEAR(h.distance, glm::length(at[h.id] - from), 1e-3f);
        }
        for (size_t i = 0; i < at.size(); ++i)
            if (glm::length(at[i] - from) <= radius) want.push_back(static_cast<uint16_t>(i));
        std::sort(got.begin(), got.end());
        EXPECT_EQ(got, want) << "query " << q << " radius " << radius;
    }
    grid.clear();
    std::vector<InterestGrid::Hit> none;
    grid.within(glm::vec3(0.0f), 1e4f, none);
    EXPECT_TRUE(none.empty()) << "cleared";
    grid.add(7, glm::vec3(NAN, 0.0f, 1e30f)); // a broken position lands somewhere, never crashes
    grid.within(glm::vec3(0.0f), 10.0f, none);
}

// ---------------------------------------------------------------- flood limits

TEST(NetScale, ALegalClientNeverLosesAPacketToTheFloodLimits) {
    FloodGuard g;
    const FloodLimits limits;
    // Eight players on one screen: 8 x 30 states, 60 inputs, 50 voice frames, 30 + 30 acks, a few events: ~420 a second.
    size_t refused = 0;
    for (int frame = 0; frame < 60 * 20; ++frame) {
        const double t = frame / 60.0;
        for (int k = 0; k < 7; ++k) refused += g.admit(t, k == 0 ? 220 : 90, limits) ? 0 : 1;
    }
    EXPECT_EQ(refused, 0u);
    EXPECT_EQ(g.dropped(), 0u);
    EXPECT_FALSE(g.persistent(limits));
}

TEST(NetScale, AFloodKeepsAboutItsAllowanceAndIsKickedWhenItKeepsOn) {
    FloodGuard g;
    const FloodLimits limits;
    size_t in = 0, sent = 0;
    bool kickedAt5 = false;
    // 100 times the packet rate for 8 seconds, small packets (the packet bucket runs out first).
    for (int frame = 0; frame < 60 * 8; ++frame) {
        const double t = frame / 60.0;
        for (int k = 0; k < 1000; ++k, ++sent) in += g.admit(t, 40, limits) ? 1 : 0;
        if (!kickedAt5 && g.persistent(limits)) {
            kickedAt5 = true;
            EXPECT_NEAR(t, limits.kickAfterSeconds, 0.1) << "kicked after kickAfterSeconds of flooding";
        }
    }
    EXPECT_TRUE(kickedAt5);
    // A second's burst plus 8 seconds at the rate, nothing more.
    EXPECT_LE(in, static_cast<size_t>(limits.packetsPerSecond * (8.0 + limits.burstSeconds)) + 2);
    EXPECT_GE(in, static_cast<size_t>(limits.packetsPerSecond * 8.0) - 2);
    EXPECT_EQ(g.dropped(), sent - in);
    // A calm second ends the flood: back to normal.
    FloodGuard h;
    for (int k = 0; k < 2000; ++k) h.admit(0.0, 40, limits);
    EXPECT_GT(h.dropped(), 0u);
    EXPECT_TRUE(h.admit(1.5, 40, limits));
    EXPECT_TRUE(h.admit(3.0, 40, limits));
    EXPECT_FALSE(h.persistent(limits));
    // Big packets: the byte bucket runs out before the packet one.
    FloodGuard b;
    size_t bigIn = 0;
    for (int k = 0; k < 400; ++k) bigIn += b.admit(0.0, 1200, limits) ? 1 : 0;
    EXPECT_LE(bigIn, static_cast<size_t>(limits.bytesPerSecond * limits.burstSeconds / 1200.0) + 1);
}

TEST(NetScale, AFloodingConnectionIsDroppedAndTheOthersPlayOn) {
    NetConfig cfg;
    Room room(1, cfg);
    room.run(0.5);
    ASSERT_EQ(room.server.clientCount(), 1u);
    // A connection that said hello properly, then floods well-formed acks (cheap to make, legal one by one).
    LoopbackTransport rogue(room.net);
    const PeerId toServer = rogue.connect("localhost", 5000);
    std::vector<NetEvent> ev;
    for (int i = 0; i < 5; ++i) { room.step(); rogue.poll(ev); }
    HelloMsg h{ kProtocolVersion, "khy", "Rogue", "" };
    rogue.send(toServer, Channel::Reliable, encode(MessageType::Hello, h));
    for (int i = 0; i < 5; ++i) { room.step(); rogue.poll(ev); }
    ASSERT_EQ(room.server.clientCount(), 2u);
    PlayerAckMsg ack{ 1 };
    const std::vector<uint8_t> packet = encode(MessageType::PlayerAck, ack);
    bool kicked = false;
    for (int frame = 0; frame < 60 * 8 && !kicked; ++frame) {
        for (int k = 0; k < 200; ++k) rogue.send(toServer, Channel::Unreliable, packet); // 12000 a second: 20 times the allowance
        room.clients[0]->setLocalState(standing(3.0f, 0.0f));
        room.step();
        rogue.poll(ev);
        for (const NetEvent& e : ev) kicked |= e.type == NetEvent::Type::Disconnected;
    }
    EXPECT_TRUE(kicked) << "a connection that keeps flooding ends in a Disconnected event";
    EXPECT_GT(room.server.floodDropped(), 40000u);
    EXPECT_EQ(room.server.badPackets(), 0u) << "dropped unread, not counted as bad";
    room.run(0.5);
    EXPECT_EQ(room.server.clientCount(), 1u);
    EXPECT_EQ(room.clients[0]->status(), NetClient::Status::Connected) << "the real client is untouched";
}

// ---------------------------------------------------------------- player deltas

TEST(NetScale, PlayerDeltasCarryOnlyWhatChangedAndArriveExactThroughLoss) {
    std::mt19937 rng(7);
    PlayerDeltaWriter w;
    PlayerDeltaReader r;
    std::vector<std::pair<std::vector<uint8_t>, uint32_t>> inFlight; // packets on their way, with when they land
    size_t deltaBytes = 0, wholeBytes = 0, packets = 0, read = 0;
    for (uint32_t tick = 1; tick <= 300; ++tick) {
        const double t = tick / 30.0;
        std::vector<SnapshotMsg::Player> players;
        for (uint8_t id = 1; id <= 40; ++id) {
            // Half run about, half stand still (a lobby, a crowd watching).
            NetPlayerState s = id % 2 ? running(t, float(id) * 3.0f, -float(id) * 2.0f, 4.0f + float(id % 5)) : standing(float(id) * 3.0f, 10.0f);
            players.push_back({ id, s });
        }
        const std::vector<uint8_t> bytes = w.write(tick, players, {});
        deltaBytes += bytes.size();
        SnapshotMsg whole;
        whole.players = players;
        wholeBytes += encode(MessageType::Snapshot, whole).size();
        ++packets;
        // 10% lost; the rest land 1-3 ticks later, so some arrive out of order.
        if (rng() % 10 != 0) inFlight.push_back({ bytes, tick + 1 + static_cast<uint32_t>(rng() % 3) });
        for (size_t i = 0; i < inFlight.size();) {
            if (inFlight[i].second > tick) { ++i; continue; }
            std::vector<SnapshotMsg::Player> got;
            std::vector<uint8_t> present;
            uint32_t at = 0;
            if (r.read(inFlight[i].first.data(), inFlight[i].first.size(), got, present, at)) {
                ++read;
                // What the reader holds for that tick is the writer's players at that tick, to the snapshot's steps.
                EXPECT_EQ(got.size(), 40u);
                EXPECT_TRUE(present.empty());
                const double ta = at / 30.0;
                for (const SnapshotMsg::Player& p : got) {
                    const NetPlayerState want = p.id % 2 ? running(ta, float(p.id) * 3.0f, -float(p.id) * 2.0f, 4.0f + float(p.id % 5)) : standing(float(p.id) * 3.0f, 10.0f);
                    EXPECT_LE(glm::length(p.state.position - want.position), 0.001f) << int(p.id);
                    EXPECT_LE(glm::length(p.state.velocity - want.velocity), 0.01f) << int(p.id);
                    const float dyaw = std::fabs(std::remainder(p.state.yaw - want.yaw, 360.0f));
                    EXPECT_LE(dyaw, 0.2f) << int(p.id);
                    EXPECT_EQ(p.state.state, want.state);
                    EXPECT_EQ(p.state.extra, want.extra);
                }
            }
            // The ack comes back (10% lost too).
            if (rng() % 10 != 0) w.ack(r.newestTick());
            inFlight.erase(inFlight.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    EXPECT_GT(read, 200u) << "most packets are read: their baselines were still held";
    // Fewer bits: the still half costs a few bits each, the running half less than whole.
    std::printf("player deltas: %.0f bytes a packet, whole snapshot players %.0f bytes (40 players, half running)\n",
                double(deltaBytes) / double(packets), double(wholeBytes) / double(packets));
    EXPECT_LT(deltaBytes * 2, wholeBytes) << "less than half of the whole snapshot's players";
}

TEST(NetScale, AStillPlayerCostsItsIdAndTwoBits) {
    PlayerDeltaWriter w;
    const SnapshotMsg::Player still{ 5, standing(1.0f, 2.0f) };
    const std::vector<uint8_t> first = w.write(1, { still }, {});
    EXPECT_GT(w.bits(still), 60) << "nothing acked yet: whole";
    w.ack(1);
    EXPECT_TRUE(w.holds(5));
    EXPECT_FALSE(w.holds(6));
    // gamma(6) is 5 bits, then 2.
    EXPECT_EQ(w.bits(still), 7);
    const std::vector<uint8_t> second = w.write(2, { still }, {});
    EXPECT_LE(second.size(), 8u) << "a 48-bit head and one 7-bit player";
    PlayerDeltaReader r;
    std::vector<SnapshotMsg::Player> got;
    std::vector<uint8_t> present;
    uint32_t tick = 0;
    ASSERT_TRUE(r.read(first.data(), first.size(), got, present, tick));
    ASSERT_TRUE(r.read(second.data(), second.size(), got, present, tick));
    EXPECT_EQ(tick, 2u);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_NEAR(got[0].state.position.x, 1.0f, 0.001f);
    EXPECT_FALSE(r.read(second.data(), second.size(), got, present, tick)) << "a copy is read once";
}

// Row 81 round 2: players quantized once a round (writeQuantized, bits of a QuantPlayer) write the same bytes and costs as
// the plain calls, and a copied writer (a server's clients live in a vector) keeps its own baseline when the first is gone.
TEST(NetScale, QuantizedOnceWritesTheSameBytesAndACopyKeepsItsBaseline) {
    PlayerDeltaWriter plain, once;
    std::vector<SnapshotMsg::Player> players;
    for (uint8_t id = 1; id <= 20; ++id) players.push_back({ id, standing(float(id), float(id) * 0.5f) });
    for (uint32_t tick = 1; tick <= 70; ++tick) {
        for (SnapshotMsg::Player& p : players)
            if (p.id % 3 == tick % 3) p.state.position.x += 0.25f; // some move, some stand
        std::vector<QuantPlayer> q;
        for (auto it = players.rbegin(); it != players.rend(); ++it) q.push_back(quantizePlayer(it->id, it->state)); // any order
        for (size_t i = 0; i < players.size(); ++i)
            ASSERT_EQ(plain.bits(players[i]), once.bits(quantizePlayer(players[i].id, players[i].state))) << tick;
        const std::vector<uint8_t> present{ uint8_t(21 + tick % 2) };
        ASSERT_EQ(plain.write(tick, players, present), once.writeQuantized(tick, std::move(q), present)) << tick;
        if (tick % 2 == 0) { // acks come late and not every round; past kKeep ticks the old baselines are gone
            plain.ack(tick - 1);
            once.ack(tick - 1);
        }
    }
    auto original = std::make_unique<PlayerDeltaWriter>(plain);
    const PlayerDeltaWriter copy = *original;
    const int64_t before = original->bits(players[0]);
    original.reset();
    EXPECT_EQ(copy.bits(players[0]), before);
    EXPECT_EQ(copy.baseline(), plain.baseline());
    EXPECT_LT(before, 60) << "against the baseline, not whole";
}

TEST(NetScale, PresentPlayersKeepWhatTheClientHeldAndUnlistedOnesAreHidden) {
    PlayerDeltaWriter w;
    PlayerDeltaReader r;
    std::vector<SnapshotMsg::Player> got;
    std::vector<uint8_t> present;
    uint32_t tick = 0;
    const std::vector<uint8_t> a = w.write(1, { { 1, standing(1, 1) }, { 2, standing(2, 2) }, { 3, standing(3, 3) } }, {});
    ASSERT_TRUE(r.read(a.data(), a.size(), got, present, tick));
    w.ack(1);
    // 1 moved, 2 left out by the budget (present), 3 hidden (not listed), 9 present but never sent: left out.
    const std::vector<uint8_t> b = w.write(2, { { 1, standing(5, 1) } }, { 2, 9 });
    ASSERT_TRUE(r.read(b.data(), b.size(), got, present, tick));
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].id, 1);
    EXPECT_NEAR(got[0].state.position.x, 5.0f, 0.001f);
    EXPECT_EQ(present, std::vector<uint8_t>{ 2 });
    w.ack(2);
    // 2 comes back unchanged against tick 2's baseline, which kept its tick 1 state.
    const std::vector<uint8_t> c = w.write(3, { { 2, standing(2, 2) } }, {});
    ASSERT_TRUE(r.read(c.data(), c.size(), got, present, tick));
    ASSERT_EQ(got.size(), 1u);
    EXPECT_NEAR(got[0].state.position.z, 2.0f, 0.001f);
    EXPECT_LE(c.size(), 8u) << "unchanged against the kept state";
}

TEST(NetScale, DamagedOrUnknownPlayerDeltasAreRefusedAndChangeNothing) {
    PlayerDeltaWriter w;
    std::vector<SnapshotMsg::Player> players;
    players.reserve(30);
    for (uint8_t id = 0; id < 30; ++id) players.push_back({ id, running(1.0, float(id) * 4.0f, 0.0f, 5.0f) });
    const std::vector<uint8_t> one = w.write(1, players, {});
    w.ack(1);
    for (auto& p : players) p.state = running(1.2, float(p.id) * 4.0f, 0.0f, 5.0f);
    const std::vector<uint8_t> two = w.write(2, players, {});
    PlayerDeltaReader fresh;
    std::vector<SnapshotMsg::Player> got;
    std::vector<uint8_t> present;
    uint32_t tick = 0;
    EXPECT_FALSE(fresh.read(two.data(), two.size(), got, present, tick)) << "its baseline (tick 1) was never read";
    EXPECT_EQ(fresh.newestTick(), 0u);
    std::vector<uint8_t> cut(one.begin(), one.begin() + static_cast<std::ptrdiff_t>(one.size() / 2));
    EXPECT_FALSE(fresh.read(cut.data(), cut.size(), got, present, tick)) << "cut short";
    EXPECT_EQ(fresh.newestTick(), 0u);
    std::mt19937 rng(3);
    for (int i = 0; i < 3000; ++i) { // garbage never crashes nor reads past its end
        std::vector<uint8_t> junk(rng() % 300);
        for (uint8_t& b : junk) b = static_cast<uint8_t>(rng());
        PlayerDeltaReader any;
        (void)any.read(junk.data(), junk.size(), got, present, tick);
        (void)fresh.read(junk.data(), junk.size(), got, present, tick);
    }
}

// ---------------------------------------------------------------- in a session

TEST(NetScale, EachClientIsSentOnlyThePlayersNearItAndTheEdgeDoesNotFlicker) {
    NetConfig cfg;
    cfg.interestRadius = 30.0f;
    cfg.interestKeep = 1.25f;
    cfg.playerDeltas = true;
    Room room(3, cfg);
    room.run(0.5);
    ASSERT_EQ(room.server.clientCount(), 3u);
    const uint8_t away = room.clients[2]->playerId();
    const uint8_t mid = room.clients[1]->playerId();
    // Client 1 walks (10 m/s: the server refuses faster moves) toward `midTo`; the others stand.
    float midX = 70.0f, midTo = 70.0f;
    auto place = [&](double seconds) {
        const int steps = static_cast<int>(seconds * 60.0);
        for (int i = 0; i < steps; ++i) {
            midX += std::clamp(midTo - midX, -10.0f / 60.0f, 10.0f / 60.0f);
            room.server.setLocalState(standing(0.0f, 0.0f));
            room.clients[0]->setLocalState(standing(5.0f, 0.0f));
            room.clients[1]->setLocalState(standing(midX, 0.0f));
            room.clients[2]->setLocalState(standing(500.0f, 0.0f));
            room.step();
        }
    };
    place(1.5);
    EXPECT_TRUE(room.sees(0, 0)) << "the host is 5 m away";
    EXPECT_FALSE(room.sees(0, mid)) << "65 m away";
    EXPECT_FALSE(room.sees(0, away));
    EXPECT_FALSE(room.sees(2, 0)) << "the far player is sent no one";
    midTo = 25.0f; // walks in
    place(5.0);
    NetPlayerState s;
    ASSERT_TRUE(room.sees(0, mid, &s));
    EXPECT_NEAR(s.position.x, 25.0f, 0.01f);
    midTo = 40.0f; // 35 m from client 0: past the radius (30) but inside radius x keep (37.5)
    place(2.0);
    EXPECT_TRUE(room.sees(0, mid)) << "once sent, it stays until interestKeep times as far";
    midTo = 60.0f; // 55 m: past the keep distance
    place(2.5);
    EXPECT_FALSE(room.sees(0, mid));
    EXPECT_EQ(room.server.floodDropped(), 0u) << "ordinary play never touches the flood limits";
}

TEST(NetScale, PlayerDeltasShowTheSameAndCostFewerBytesInASession) {
    auto play = [](bool deltas, size_t& bytes, float& worst) {
        NetConfig cfg;
        cfg.playerDeltas = deltas;
        Room room(12, cfg);
        room.net.conditions.lossPercent = 10.0f;
        room.run(0.5);
        const size_t before = room.server.snapshotBytes();
        worst = 0.0f;
        for (int i = 0; i < 60 * 6; ++i) {
            room.server.setLocalState(running(room.now, 0.0f, 0.0f, 5.0f));
            for (size_t k = 0; k < room.clients.size(); ++k)
                room.clients[k]->setLocalState(k % 3 == 0 ? running(room.now, float(k) * 4.0f, 6.0f, 3.0f) : standing(float(k) * 4.0f, 9.0f));
            room.step();
            if (i > 60 * 2 && i % 30 == 0) {
                // Client 1 shows the host about interpolationDelay behind: compare with where it was then.
                NetPlayerState s;
                if (room.sees(1, 0, &s)) {
                    const NetPlayerState then = running(room.now - cfg.interpolationDelay, 0.0f, 0.0f, 5.0f);
                    worst = std::max(worst, glm::length(s.position - then.position));
                }
            }
        }
        bytes = room.server.snapshotBytes() - before;
    };
    size_t plainBytes = 0, deltaBytes = 0;
    float plainWorst = 0.0f, deltaWorst = 0.0f;
    play(false, plainBytes, plainWorst);
    play(true, deltaBytes, deltaWorst);
    std::printf("12 clients + host, 6 s, 10%% loss: snapshots %zu bytes whole, %zu with player deltas; host shown within %.3f / %.3f m\n",
                plainBytes, deltaBytes, double(plainWorst), double(deltaWorst));
    EXPECT_LT(deltaBytes * 10, plainBytes * 6) << "at least 40% fewer snapshot bytes";
    EXPECT_LE(deltaWorst, plainWorst + 0.05f) << "and the players look the same";
    EXPECT_LT(deltaWorst, 0.2f);
}
