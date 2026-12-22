#include "khy/net/BitStream.h"
#include "khy/Steps.h"
#include "khy/net/NetSession.h"
#include "khy/net/Protocol.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/net/Transport.h"
#if KHY_ENABLE_NET
#include "khy/net/EnetTransport.h"
#include "khy/net/LocalNetworks.h"
#include <enet/enet.h>
#endif

#include <gtest/gtest.h>

#include <glm/gtc/quaternion.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <thread>
#include <algorithm>
#include "TestOptional.h"

using namespace khy::net;
namespace script_net = khy::script_net;

// ---------------------------------------------------------------- bit stream

TEST(NetBitStream, RoundTripsEveryKindOfValue) {
    std::vector<uint8_t> buf;
    {
        WriteStream w(buf);
        uint32_t a = 5, big = 0xdeadbeef;
        int16_t neg = -300;
        bool yes = true;
        float f = 3.14159f;
        glm::vec3 v(1.5f, -2.25f, 1000.0f);
        glm::quat q = glm::normalize(glm::quat(0.3f, -0.5f, 0.7f, 0.1f));
        std::string name = "Kees";
        std::vector<uint8_t> bytes{ 1, 2, 3, 250 };
        w.integer(a, 0, 7);
        w.bits(big, 32);
        w.integer(neg, -1000, 1000);
        w.boolean(yes);
        w.real(f, -10.0f, 10.0f, 0.001f);
        w.vec3(v, 4096.0f, 1.0f / 1024.0f);
        w.quat(q);
        w.string(name, 24);
        w.bytes(bytes, 16);
    }
    ReadStream r(buf.data(), buf.size());
    uint32_t a = 0, big = 0;
    int16_t neg = 0;
    bool yes = false;
    float f = 0;
    glm::vec3 v(0.0f);
    glm::quat q;
    std::string name;
    std::vector<uint8_t> bytes;
    r.integer(a, 0, 7);
    r.bits(big, 32);
    r.integer(neg, -1000, 1000);
    r.boolean(yes);
    r.real(f, -10.0f, 10.0f, 0.001f);
    r.vec3(v, 4096.0f, 1.0f / 1024.0f);
    r.quat(q);
    r.string(name, 24);
    r.bytes(bytes, 16);
    ASSERT_TRUE(r.ok());
    EXPECT_EQ(a, 5u);
    EXPECT_EQ(big, 0xdeadbeefu);
    EXPECT_EQ(neg, -300);
    EXPECT_TRUE(yes);
    EXPECT_NEAR(f, 3.14159f, 0.0006f);
    EXPECT_NEAR(glm::length(v - glm::vec3(1.5f, -2.25f, 1000.0f)), 0.0f, 1e-3f);
    const glm::quat expect = glm::normalize(glm::quat(0.3f, -0.5f, 0.7f, 0.1f));
    EXPECT_GT(std::fabs(glm::dot(q, expect)), 0.9999f); // q and -q are the same rotation
    EXPECT_EQ(name, "Kees");
    EXPECT_EQ(bytes, (std::vector<uint8_t>{ 1, 2, 3, 250 }));
    EXPECT_LT(r.bitsLeft(), 8u);
}

TEST(NetBitStream, PacksIntoTheBitsTheRangeNeeds) {
    EXPECT_EQ(bitsRequired(0), 0);
    EXPECT_EQ(bitsRequired(1), 1);
    EXPECT_EQ(bitsRequired(7), 3);
    EXPECT_EQ(bitsRequired(8), 4);
    EXPECT_EQ(bitsRequired(0xffffffffu), 32);
    std::vector<uint8_t> buf;
    WriteStream w(buf);
    for (int i = 0; i < 8; ++i) { uint8_t x = static_cast<uint8_t>(i); w.integer(x, 0, 7); }
    w.flush();
    EXPECT_EQ(buf.size(), 3u); // 8 x 3 bits
}

TEST(NetBitStream, ReadingPastTheEndFailsSafely) {
    const uint8_t one[1] = { 0xff };
    ReadStream r(one, 1);
    EXPECT_EQ(r.readBits(8), 0xffu);
    EXPECT_EQ(r.readBits(1), 0u);
    EXPECT_FALSE(r.ok());
    uint32_t x = 99;
    r.bits(x, 4); // everything after a failure is a no-op
    EXPECT_EQ(x, 0u);
}

TEST(NetBitStream, OutOfRangeAndLyingLengthsAreRejected) {
    std::vector<uint8_t> buf;
    { WriteStream w(buf); w.bits(7, 3); } // 7 in a field whose range is 0..5
    ReadStream r(buf.data(), buf.size());
    int v = 42;
    r.integer(v, 0, 5);
    EXPECT_FALSE(r.ok());
    EXPECT_EQ(v, 0);
    // A string claiming 200 characters in a 3-byte packet: refused before
    // reading or allocating them.
    std::vector<uint8_t> lie;
    { WriteStream w(lie); w.bits(200, 8); w.bits(0x41, 8); }
    ReadStream r2(lie.data(), lie.size());
    std::string s;
    r2.string(s, 255);
    EXPECT_FALSE(r2.ok());
    EXPECT_TRUE(s.empty());
}

TEST(NetBitStream, NonFiniteValuesAreClampedNotSent) {
    std::vector<uint8_t> buf;
    {
        WriteStream w(buf);
        float nan = std::nanf(""), inf = INFINITY;
        w.real(nan, -1.0f, 1.0f, 0.01f);
        w.real(inf, -1.0f, 1.0f, 0.01f);
    }
    ReadStream r(buf.data(), buf.size());
    float a = 0, b = 0;
    r.real(a, -1.0f, 1.0f, 0.01f);
    r.real(b, -1.0f, 1.0f, 0.01f);
    EXPECT_TRUE(r.ok());
    EXPECT_TRUE(std::isfinite(a));
    EXPECT_TRUE(std::isfinite(b));
}

// ---------------------------------------------------------------- protocol

TEST(NetProtocol, SnapshotRoundTripWithinQuantization) {
    SnapshotMsg s;
    s.serverTimeMs = 123456;
    NetPlayerState p;
    p.position = glm::vec3(12.345f, 1.5f, -300.25f);
    p.velocity = glm::vec3(5.5f, -9.0f, 0.25f);
    p.yaw = 271.0f;
    p.state = 3;
    p.flags = 0x05;
    p.speed = 6.2f;
    p.progress = 0.5f;
    p.aux = 1.25f;
    s.players.push_back({ 2, p });
    for (uint16_t i = 0; i < 40; ++i) {
        NetBodyState b;
        b.id = static_cast<uint16_t>(i * 37);
        const float fi = static_cast<float>(i);
        b.position = glm::vec3(fi * 0.7f, 0.3f + fi, -3.0f);
        b.rotation = glm::angleAxis(0.1f * fi, glm::normalize(glm::vec3(1, 2, 3)));
        b.velocity = glm::vec3(0.0f, -1.0f * fi, 0.5f);
        b.sleeping = i % 3 == 0;
        s.bodies.push_back(b);
    }
    const std::vector<uint8_t> bytes = encode(MessageType::Snapshot, s);
    EXPECT_LT(bytes.size(), kMaxUnreliableBytes) << "40 bodies + a player fit one packet";
    EXPECT_EQ(peekType(bytes.data(), bytes.size()), MessageType::Snapshot);
    auto r = decode<SnapshotMsg>(MessageType::Snapshot, bytes.data(), bytes.size());
    KHY_ASSERT_HAS_VALUE(r);
    EXPECT_EQ(r->serverTimeMs, 123456u);
    ASSERT_EQ(r->players.size(), 1u);
    const NetPlayerState& q = r->players[0].state;
    EXPECT_EQ(r->players[0].id, 2);
    EXPECT_LT(glm::length(q.position - p.position), 2e-3f);
    EXPECT_LT(glm::length(q.velocity - p.velocity), 1e-2f);
    EXPECT_NEAR(q.yaw, 271.0f, 0.4f);
    EXPECT_EQ(q.state, 3);
    EXPECT_EQ(q.flags, 0x05);
    EXPECT_TRUE(q.extra.empty());
    ASSERT_EQ(r->bodies.size(), 40u);
    const auto& rb = r->bodies;
    for (size_t i = 0; i < 40; ++i) {
        EXPECT_EQ(rb[i].id, s.bodies[i].id);
        EXPECT_EQ(rb[i].sleeping, s.bodies[i].sleeping);
        EXPECT_LT(glm::length(rb[i].position - s.bodies[i].position), 2e-3f);
        EXPECT_GT(std::fabs(glm::dot(rb[i].rotation, s.bodies[i].rotation)), 0.9995f);
        if (!s.bodies[i].sleeping) {
            EXPECT_LT(glm::length(rb[i].velocity - s.bodies[i].velocity), 1e-2f);
        }
    }
}

TEST(NetProtocol, SnapshotSaysWhoIsThereButNotInIt) {
    SnapshotMsg s;
    s.present = { 3, 7, 200, kMaxPlayers };
    const std::vector<uint8_t> bytes = encode(MessageType::Snapshot, s);
    auto r = decode<SnapshotMsg>(MessageType::Snapshot, bytes.data(), bytes.size());
    KHY_ASSERT_HAS_VALUE(r);
    EXPECT_EQ(r->present, s.present);
    SnapshotMsg none;
    const std::vector<uint8_t> small = encode(MessageType::Snapshot, none);
    auto n = decode<SnapshotMsg>(MessageType::Snapshot, small.data(), small.size());
    KHY_ASSERT_HAS_VALUE(n);
    EXPECT_TRUE(n->present.empty());
    EXPECT_LT(small.size(), bytes.size()) << "nobody left out costs one bit";
}

TEST(NetProtocol, WrongTypeTruncatedAndTrailingJunkAreRejected) {
    HelloMsg h{ kProtocolVersion, "khy", "Kees", "SK_Character_Dummy" };
    std::vector<uint8_t> bytes = encode(MessageType::Hello, h);
    EXPECT_TRUE(decode<HelloMsg>(MessageType::Hello, bytes.data(), bytes.size()).has_value());
    EXPECT_FALSE(decode<WelcomeMsg>(MessageType::Welcome, bytes.data(), bytes.size()).has_value());
    EXPECT_FALSE(decode<HelloMsg>(MessageType::Hello, bytes.data(), bytes.size() - 2).has_value());
    bytes.push_back(0);
    bytes.push_back(0);
    EXPECT_FALSE(decode<HelloMsg>(MessageType::Hello, bytes.data(), bytes.size()).has_value());
    const uint8_t zero[1] = { 0 };
    EXPECT_FALSE(peekType(zero, 1).has_value());
    EXPECT_FALSE(peekType(nullptr, 0).has_value());
}

// Random bytes, random bit flips of real messages, random truncations:
// every decoder must refuse or accept without crashing, reading out of
// bounds (run under ASan in CI's sanitizer job) or allocating wildly.
TEST(NetProtocol, FuzzedPacketsNeverCrashTheDecoders) {
    std::mt19937 rng(1234);
    std::vector<std::vector<uint8_t>> seeds;
    {
        HelloMsg h{ kProtocolVersion, "khy", "Name", "Char" };
        seeds.push_back(encode(MessageType::Hello, h));
        SnapshotMsg s;
        s.players.push_back({ 1, NetPlayerState{} });
        s.bodies.resize(5);
        seeds.push_back(encode(MessageType::Snapshot, s));
        GameEventMsg e{ 0, 7, { 1, 2, 3 } };
        seeds.push_back(encode(MessageType::GameEvent, e));
        PlayerStateMsg p{ 99, NetPlayerState{} };
        seeds.push_back(encode(MessageType::PlayerState, p));
        SpawnMsg sp{ 0x8001, 0x4C01, script_net::encode(script_net::BodySpawn{}) };
        seeds.push_back(encode(MessageType::Spawn, sp));
        BreakMsg br{ 3, 77, { { 1, 2 }, { 2, 5 }, { 9, 40 } } };
        seeds.push_back(encode(MessageType::Break, br));
        GuestMsg g{ 2, true, "Guest", "Char" };
        seeds.push_back(encode(MessageType::Guest, g));
        GuestAckMsg ga{ 2, 7, "full" };
        seeds.push_back(encode(MessageType::GuestAck, ga));
        ProfileMsg pr{ 1, "Kees", "look:2.4|cpu,#5aa6ff" };
        seeds.push_back(encode(MessageType::Profile, pr));
        NetPlayerState withExtra;
        withExtra.extra = { 1, 2, 3, 4, 5, 6 };
        PlayerStateMsg pe{ 5, withExtra, 3 };
        seeds.push_back(encode(MessageType::PlayerState, pe));
    }
    size_t accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        std::vector<uint8_t> pkt;
        if (i % 2 == 0) {
            pkt.resize(rng() % 64);
            for (uint8_t& b : pkt) b = static_cast<uint8_t>(rng());
        } else {
            pkt = seeds[rng() % seeds.size()];
            const int flips = 1 + static_cast<int>(rng() % 4);
            for (int f = 0; f < flips && !pkt.empty(); ++f) pkt[rng() % pkt.size()] ^= static_cast<uint8_t>(1u << (rng() % 8));
            if (rng() % 4 == 0 && !pkt.empty()) pkt.resize(rng() % pkt.size());
        }
        const uint8_t* d = pkt.data();
        const size_t n = pkt.size();
        accepted += decode<HelloMsg>(MessageType::Hello, d, n).has_value();
        accepted += decode<WelcomeMsg>(MessageType::Welcome, d, n).has_value();
        accepted += decode<RejectMsg>(MessageType::Reject, d, n).has_value();
        accepted += decode<PlayerInfoMsg>(MessageType::PlayerInfo, d, n).has_value();
        accepted += decode<CorrectionMsg>(MessageType::Correction, d, n).has_value();
        accepted += decode<GameEventMsg>(MessageType::GameEvent, d, n).has_value();
        if (auto ps = decode<PlayerStateMsg>(MessageType::PlayerState, d, n)) {
            ++accepted;
            EXPECT_LE(ps->state.extra.size(), kMaxPlayerExtraBytes);
            EXPECT_LT(ps->slot, kMaxLocalPlayers);
        }
        if (auto g = decode<GuestMsg>(MessageType::Guest, d, n)) {
            ++accepted;
            EXPECT_GE(g->slot, 1);
            EXPECT_LT(g->slot, kMaxLocalPlayers);
        }
        accepted += decode<GuestAckMsg>(MessageType::GuestAck, d, n).has_value();
        if (auto pr = decode<ProfileMsg>(MessageType::Profile, d, n)) {
            EXPECT_LT(pr->slot, kMaxLocalPlayers);
            EXPECT_LE(pr->character.size(), kMaxCharacterLength);
            ++accepted;
        }
        if (auto s = decode<SnapshotMsg>(MessageType::Snapshot, d, n)) {
            ++accepted;
            EXPECT_LE(s->bodies.size(), kMaxBodiesPerSnapshot);
            EXPECT_LE(s->players.size(), kMaxPlayers);
        }
        if (auto sp = decode<SpawnMsg>(MessageType::Spawn, d, n)) {
            ++accepted;
            EXPECT_LE(sp->desc.size(), kMaxSpawnBytes);
            if (auto body = script_net::decodeBody(sp->desc)) {
                EXPECT_TRUE(std::isfinite(body->position.x));
            }
        }
        accepted += decode<DespawnMsg>(MessageType::Despawn, d, n).has_value();
        if (auto br = decode<BreakMsg>(MessageType::Break, d, n)) {
            ++accepted;
            EXPECT_LE(br->borders.size(), kMaxBordersPerBreak);
        }
        if (auto eb = decode<EventBatchMsg>(MessageType::EventBatch, d, n)) { // G807
            ++accepted;
            EXPECT_LE(eb->hits.size(), kMaxBatchHits);
            EXPECT_LE(eb->breaks.size(), kMaxBatchBreaks);
        }
        if (auto bd = decode<BodyDeltasMsg>(MessageType::BodyDeltas, d, n)) {
            ++accepted;
            BodyDeltaReader reader; // never crashes on whatever it holds
            (void)reader.read(bd->data.data(), bd->data.size());
        }
        accepted += decode<BodyAckMsg>(MessageType::BodyAck, d, n).has_value();
        BodyDeltaReader raw;
        (void)raw.read(d, n);
    }
    EXPECT_GT(accepted, 0u); // some flips land in don't-care bits: still valid messages
}

TEST(NetProtocol, SpawnDespawnAndBreakRoundTrip) {
    SpawnMsg sp{ 0x8123, 0x4C02, { 1, 2, 3, 4, 5 } };
    auto bytes = encode(MessageType::Spawn, sp);
    auto sp2 = decode<SpawnMsg>(MessageType::Spawn, bytes.data(), bytes.size());
    KHY_ASSERT_HAS_VALUE(sp2);
    EXPECT_EQ(sp2->id, 0x8123);
    EXPECT_EQ(sp2->kind, 0x4C02);
    EXPECT_EQ(sp2->desc, sp.desc);

    DespawnMsg de{ 0x8123 };
    bytes = encode(MessageType::Despawn, de);
    auto de2 = decode<DespawnMsg>(MessageType::Despawn, bytes.data(), bytes.size());
    KHY_ASSERT_HAS_VALUE(de2);
    EXPECT_EQ(de2->id, 0x8123);

    BreakMsg br{ 7, 0xCAFEBABE, {} };
    for (uint16_t i = 0; i < kMaxBordersPerBreak; ++i) br.borders.push_back({ i, static_cast<uint16_t>(i + 1) });
    bytes = encode(MessageType::Break, br);
    auto br2 = decode<BreakMsg>(MessageType::Break, bytes.data(), bytes.size());
    KHY_ASSERT_HAS_VALUE(br2);
    EXPECT_EQ(br2->id, 7);
    EXPECT_EQ(br2->seed, 0xCAFEBABEu);
    EXPECT_EQ(br2->borders, br.borders);
    // A border count the packet can't hold is refused before allocating.
    bytes.resize(bytes.size() / 2);
    EXPECT_FALSE(decode<BreakMsg>(MessageType::Break, bytes.data(), bytes.size()));
}

TEST(NetScriptSpawns, DescriptionsRoundTripAndDamagedOnesAreRefused) {
    script_net::BodySpawn body;
    body.shape = script_net::BodySpawn::Shape::Sphere;
    body.position = glm::vec3(1.5f, 20.0f, -3.25f);
    body.velocity = glm::vec3(0.0f, 4.0f, 0.0f);
    body.radius = 0.4f;
    body.density = 750.0f;
    body.material = 3;
    body.color = glm::vec3(0.2f, 0.4f, 0.9f);
    auto b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->shape, script_net::BodySpawn::Shape::Sphere);
    EXPECT_FALSE(b->isStatic);
    EXPECT_EQ(b->position, body.position);
    EXPECT_EQ(b->velocity, body.velocity);
    EXPECT_EQ(b->radius, body.radius);
    EXPECT_EQ(b->material, 3u);
    EXPECT_EQ(b->color, body.color);
    EXPECT_EQ(b->look, script_net::BodySpawn::Solid);
    body.look = script_net::BodySpawn::Glass;
    body.cloudy = 0.25f;
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->look, script_net::BodySpawn::Glass);
    EXPECT_EQ(b->cloudy, 0.25f);
    body.rotation = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 1, 0)); // a turned wall (blockout.boxes)
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_NEAR(glm::dot(b->rotation, body.rotation), 1.0f, 1e-6f);
    body.rotation = glm::quat(0.0f, 0.0f, 0.0f, 0.0f); // no turn at all: damaged
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    body.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    // G266: ground to the horizon (a static box 4 km wide) goes over the wire; a moving one that big is damaged.
    body.shape = script_net::BodySpawn::Shape::Box;
    body.halfExtents = glm::vec3(2000.0f, 0.25f, 2000.0f);
    body.isStatic = true;
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->halfExtents, body.halfExtents);
    body.isStatic = false;
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    body.halfExtents = glm::vec3(0.5f);
    // G42: a hull's corners round-trip; fewer than 4, or corners on another shape, are refused.
    body.shape = script_net::BodySpawn::Shape::Hull;
    body.points = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } };
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->points, body.points);
    body.points.pop_back();
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    body.shape = script_net::BodySpawn::Shape::Capsule;
    body.halfHeight = 0.7f;
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body))) << "corners on a capsule";
    body.points.clear();
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->halfHeight, 0.7f);
    // Collision layers travel as bit masks (b40): every bit of both, and the defaults.
    EXPECT_EQ(b->layers, 1u);
    EXPECT_EQ(b->collidesWith, ~0u);
    body.layers = 0x80000002u;
    body.collidesWith = 0x00000006u;
    b = script_net::decodeBody(script_net::encode(body));
    KHY_ASSERT_HAS_VALUE(b);
    EXPECT_EQ(b->layers, 0x80000002u);
    EXPECT_EQ(b->collidesWith, 0x00000006u);
    body.shape = script_net::BodySpawn::Shape::Sphere;
    body.cloudy = 7.0f; // past 1: damaged
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    body.cloudy = 0.0f;

    script_net::BreakableBoxSpawn box;
    box.cells = glm::ivec3(8, 6, 2);
    box.size = glm::vec3(1.4f, 1.0f, 0.25f);
    box.position = glm::vec3(3, 0.5f, -2);
    box.material.density = 2500.0f;
    box.material.textureId = 1;
    box.pattern = 1;
    box.chunk = 0.3f;
    box.seed = 123456789u;
    auto x = script_net::decodeBreakableBox(script_net::encode(box));
    KHY_ASSERT_HAS_VALUE(x);
    EXPECT_EQ(x->cells, box.cells);
    EXPECT_EQ(x->size, box.size);
    EXPECT_EQ(x->material.density, 2500.0f);
    EXPECT_EQ(x->material.textureId, 1);
    EXPECT_EQ(x->pattern, 1);
    EXPECT_EQ(x->seed, 123456789u);

    script_net::BallSpawn ball;
    ball.radius = 0.15f;
    ball.velocity = glm::vec3(0, 0, -22);
    auto y = script_net::decodeBall(script_net::encode(ball));
    KHY_ASSERT_HAS_VALUE(y);
    EXPECT_EQ(y->velocity, ball.velocity);

    // Not finite, out of range, truncated, or someone else's kind: refused.
    body.position.x = std::nanf("");
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    body.position.x = 1e9f;
    EXPECT_FALSE(script_net::decodeBody(script_net::encode(body)));
    box.size = glm::vec3(500.0f);
    EXPECT_FALSE(script_net::decodeBreakableBox(script_net::encode(box)));
    auto bytes = script_net::encode(ball);
    bytes.pop_back();
    EXPECT_FALSE(script_net::decodeBall(bytes));
    EXPECT_FALSE(script_net::decodeBreakableBox(script_net::encode(ball)));
}

// ---------------------------------------------------------------- loopback transport

TEST(NetLoopback, ConnectsSendsBothChannelsAndDisconnects) {
    LoopbackNetwork net;
    LoopbackTransport server(net), client(net);
    ASSERT_TRUE(server.host(4000, 4));
    std::string err;
    EXPECT_FALSE(LoopbackTransport(net).host(4000, 4, &err)) << "port taken";
    EXPECT_NE(err.find("taken"), std::string::npos);
    const PeerId toServer = client.connect("localhost", 4000);
    ASSERT_NE(toServer, kNoPeer);
    std::vector<NetEvent> se, ce;
    server.poll(se);
    client.poll(ce);
    ASSERT_EQ(se.size(), 1u);
    EXPECT_EQ(se[0].type, NetEvent::Type::Connected);
    ASSERT_EQ(ce.size(), 1u);
    EXPECT_EQ(ce[0].type, NetEvent::Type::Connected);
    const PeerId toClient = se[0].peer;
    client.send(toServer, Channel::Reliable, std::vector<uint8_t>{ 1, 2 });
    server.send(toClient, Channel::Unreliable, std::vector<uint8_t>{ 9 });
    se.clear();
    ce.clear();
    server.poll(se);
    client.poll(ce);
    ASSERT_EQ(se.size(), 1u);
    EXPECT_EQ(se[0].data, (std::vector<uint8_t>{ 1, 2 }));
    ASSERT_EQ(ce.size(), 1u);
    EXPECT_EQ(ce[0].channel, Channel::Unreliable);
    client.disconnect(toServer);
    se.clear();
    server.poll(se);
    ASSERT_EQ(se.size(), 1u);
    EXPECT_EQ(se[0].type, NetEvent::Type::Disconnected);
}

TEST(NetLoopback, LossDelaysAndReordersOnlyWhatUdpWould) {
    LoopbackNetwork net(42);
    net.conditions.latencyMs = 50.0f;
    net.conditions.jitterMs = 30.0f;
    net.conditions.lossPercent = 20.0f;
    LoopbackTransport server(net), client(net);
    ASSERT_TRUE(server.host(4001, 4));
    const PeerId toServer = client.connect("localhost", 4001);
    std::vector<NetEvent> se, ce;
    for (int i = 0; i < 20; ++i) { net.advance(0.01); server.poll(se); client.poll(ce); }
    ASSERT_FALSE(ce.empty());
    se.clear();
    for (uint32_t i = 0; i < 200; ++i) {
        const uint8_t b = static_cast<uint8_t>(i);
        client.send(toServer, Channel::Reliable, &b, 1);
        client.send(toServer, Channel::Unreliable, &b, 1);
        net.advance(0.002);
        server.poll(se);
    }
    for (int i = 0; i < 100; ++i) { net.advance(0.01); server.poll(se); }
    std::vector<int> reliable;
    size_t unreliable = 0;
    bool reordered = false;
    int lastUnreliable = -1;
    for (const NetEvent& e : se) {
        if (e.type != NetEvent::Type::Received) continue;
        if (e.channel == Channel::Reliable) reliable.push_back(e.data[0]);
        else {
            ++unreliable;
            if (e.data[0] < lastUnreliable) reordered = true;
            lastUnreliable = e.data[0];
        }
    }
    ASSERT_EQ(reliable.size(), 200u) << "reliable: all of them";
    for (int i = 0; i < 200; ++i) EXPECT_EQ(reliable[static_cast<size_t>(i)], i) << "reliable: in order";
    EXPECT_GT(unreliable, 120u);
    EXPECT_LT(unreliable, 190u) << "unreliable: about 20% lost";
    EXPECT_TRUE(reordered) << "30 ms of jitter reorders 2 ms-apart packets";
}

// ---------------------------------------------------------------- sessions

namespace {

// A server and N clients on one LoopbackNetwork, stepped together at 60 Hz.
struct Match {
    LoopbackNetwork net;
    LoopbackTransport serverT{ net };
    NetServer server{ serverT };
    std::vector<std::unique_ptr<LoopbackTransport>> clientT;
    std::vector<std::unique_ptr<NetClient>> clients;
    double now = 0.0;

    NetConfig config;

    explicit Match(size_t n, const NetConfig& cfg = {}) : server(serverT, cfg), config(cfg) {
        EXPECT_TRUE(server.start(5000, "Host", "SK_Host"));
        for (size_t i = 0; i < n; ++i) addClient();
    }
    NetClient& addClient() {
        clientT.push_back(std::make_unique<LoopbackTransport>(net));
        clients.push_back(std::make_unique<NetClient>(*clientT.back(), config));
        EXPECT_TRUE(clients.back()->connect("localhost", 5000, "P" + std::to_string(clients.size() - 1), ""));
        return *clients.back();
    }
    void step(double dt = 1.0 / 60.0) {
        now += dt;
        net.advance(dt);
        server.update(now);
        for (auto& c : clients) c->update(now);
    }
    void run(double seconds) {
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 1.0 / 60.0)) step();
    }
};

NetPlayerState walking(double t, float x0) {
    NetPlayerState s;
    s.position = glm::vec3(x0, 0.0f, static_cast<float>(-3.0 * t)); // 3 m/s toward -Z
    s.velocity = glm::vec3(0, 0, -3);
    s.yaw = 180.0f;
    s.speed = 3.0f;
    return s;
}

} // namespace

TEST(NetSession, ClientsJoinSeeEachOtherAndTheHost) {
    Match m(2);
    std::vector<std::pair<int, bool>> joins;
    m.server.onPlayer = [&](uint8_t id, bool j) { joins.push_back({ id, j }); };
    m.run(0.5);
    ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    ASSERT_EQ(m.clients[1]->status(), NetClient::Status::Connected);
    EXPECT_NE(m.clients[0]->playerId(), m.clients[1]->playerId());
    EXPECT_EQ(m.server.clientCount(), 2u);
    EXPECT_EQ(joins.size(), 2u);
    // Everyone moves; everyone sees the others.
    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 2.0, 1.0 / 60.0)) {
        m.server.setLocalState(walking(m.now, 0.0f));
        m.clients[0]->setLocalState(walking(m.now, 5.0f));
        m.clients[1]->setLocalState(walking(m.now, 10.0f));
        m.step();
    }
    const auto seen = m.clients[0]->players(m.now);
    ASSERT_EQ(seen.size(), 2u); // the host and the other client
    for (const RemotePlayer& p : seen) {
        ASSERT_TRUE(p.hasState) << p.name;
        const float x = p.id == 0 ? 0.0f : 10.0f;
        EXPECT_NEAR(p.state.position.x, x, 0.01f) << p.name;
        // ~100 ms behind (the interpolation delay): 0.3 m back at 3 m/s.
        EXPECT_NEAR(p.state.position.z, -3.0 * m.now, 0.6) << p.name;
    }
    EXPECT_EQ(seen[0].name, "Host");
    const auto onHost = m.server.players(m.now);
    ASSERT_EQ(onHost.size(), 2u);
    EXPECT_TRUE(onHost[0].hasState);
}

// G1047: the packets' times are 32 bits of milliseconds, back at 0 after 49.7 days. A server that ran that long froze
// everyone for the players connected then; now nobody notices, on either side.
TEST(NetSession, PlayersKeepMovingWhenTheServersClockStartsAgainAfter49Days) {
    Match m(0);
    m.step();
    m.now += 4294967.296 - 3.0; // 3 s before it wraps
    m.addClient();
    float worstJump = 0.0f, worstError = 0.0f;
    glm::vec3 last(0.0f);
    int seenFrames = 0;
    const double from = m.now;
    auto place = [&] { NetPlayerState s = walking(m.now - from, 0.0f); return s; }; // (near the origin: floats)
    for (int i = 0; i < 60 * 8; ++i) {
        m.server.setLocalState(place());
        m.clients[0]->setLocalState(place());
        m.step();
        const auto seen = m.clients[0]->players(m.now);
        if (seen.empty() || !seen[0].hasState) continue;
        const glm::vec3 p = seen[0].state.position;
        if (seenFrames++) worstJump = std::max(worstJump, glm::length(p - last));
        last = p;
        if (seenFrames > 30) worstError = std::max(worstError, std::fabs(p.z - static_cast<float>(-3.0 * (m.now - from))));
    }
    EXPECT_GT(seenFrames, 60 * 7);
    EXPECT_LT(worstJump, 0.12f) << "3 m/s at 60 fps is 5 cm a frame";
    EXPECT_LT(worstError, 0.6f) << "the interpolation delay behind, never frozen";
}

// The count both sides use (a client's states on the host too).
TEST(NetSession, MsClockCountsOnPastThe32Bits) {
    MsClock clock;
    EXPECT_DOUBLE_EQ(clock.seconds(4294965296u), 4294965.296);
    EXPECT_DOUBLE_EQ(clock.seconds(0xFFFFFFFFu), 4294967.295);
    EXPECT_DOUBLE_EQ(clock.seconds(20u), 4294967.316);
    EXPECT_DOUBLE_EQ(clock.seconds(0xFFFFFFF0u), 4294967.280) << "a late packet from before the wrap";
    EXPECT_DOUBLE_EQ(clock.seconds(40u), 4294967.336);
    clock.reset();
    EXPECT_DOUBLE_EQ(clock.seconds(40u), 0.040);
}

TEST(NetSession, SmoothUnderLossLatencyAndJitter) {
    Match m(1);
    m.net.conditions = { 80.0f, 25.0f, 10.0f, 2.0f }; // 80 ms +-25, 10% loss, 2% duplicates
    m.run(1.0);
    ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    float worstJump = 0.0f, worstError = 0.0f;
    glm::vec3 last(0.0f);
    bool haveLast = false;
    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 4.0, 1.0 / 60.0)) {
        m.server.setLocalState(walking(m.now, 0.0f));
        m.step();
        const auto seen = m.clients[0]->players(m.now);
        if (seen.empty() || !seen[0].hasState) continue;
        const glm::vec3 p = seen[0].state.position;
        if (haveLast) worstJump = std::max(worstJump, glm::length(p - last));
        last = p;
        haveLast = true;
        // Where the host really was ~(latency + delay) ago.
        worstError = std::max(worstError, std::fabs(p.z - static_cast<float>(-3.0 * m.now)));
    }
    ASSERT_TRUE(haveLast);
    // 3 m/s at 60 fps = 5 cm a frame; interpolation keeps every frame's
    // step close to that despite lost and late packets.
    EXPECT_LT(worstJump, 0.12f);
    EXPECT_LT(worstError, 1.0f); // ~0.2 s behind at worst
    EXPECT_GT(m.net.packetsDropped(), 0u);
}

TEST(NetSession, BodiesArriveByPriorityWithinOnePacket) {
    NetConfig cfg;
    cfg.snapshotBytes = 600; // room for ~25 bodies a packet
    Match m(1, cfg);
    std::vector<NetBodyState> bodies;
    for (uint16_t i = 0; i < 200; ++i) {
        NetBodyState b;
        b.id = i;
        b.position = glm::vec3(i, 0.5f, 0);
        b.sleeping = i >= 10; // 10 awake, 190 asleep
        bodies.push_back(b);
    }
    m.server.setBodies(bodies);
    m.run(0.5);
    for (int f = 0; f < 60; ++f) {
        for (uint16_t i = 0; i < 10; ++i) bodies[i].position.y = 0.5f + 0.01f * static_cast<float>(f); // the awake ones move
        m.server.setBodies(bodies);
        m.step();
    }
    const auto ids = m.clients[0]->bodyIds();
    EXPECT_EQ(ids.size(), 200u) << "every body arrived within a second";
    NetBodyState b;
    ASSERT_TRUE(m.clients[0]->body(3, m.now, b));
    EXPECT_NEAR(b.position.x, 3.0f, 0.01f);
    EXPECT_GT(b.position.y, 0.9f) << "awake bodies are fresh";
    ASSERT_TRUE(m.clients[0]->body(150, m.now, b));
    EXPECT_NEAR(b.position.x, 150.0f, 0.01f);
}

TEST(NetSession, ServerCorrectsImpossibleMovesAndAllowsARealTeleport) {
    Match m(1);
    glm::vec3 corrected(-1.0f);
    int corrections = 0;
    m.clients[0]->onCorrection = [&](const glm::vec3& p) { corrected = p; ++corrections; };
    m.run(0.5);
    NetPlayerState s;
    s.position = glm::vec3(1, 0, 1);
    m.clients[0]->setLocalState(s);
    m.run(0.5);
    // 100 m in one step: refused, and the client is told where it is.
    s.position = glm::vec3(101, 0, 1);
    m.clients[0]->setLocalState(s);
    m.run(0.5);
    EXPECT_GE(corrections, 1);
    EXPECT_NEAR(corrected.x, 1.0f, 0.01f);
    EXPECT_GE(m.server.corrections(), 1u);
    auto onHost = m.server.players(m.now);
    ASSERT_EQ(onHost.size(), 1u);
    EXPECT_NEAR(onHost[0].state.position.x, 1.0f, 0.01f) << "the host still sees it where it was allowed to be";
    // A flagged teleport (respawn, scene change) is accepted.
    s.position = glm::vec3(200, 0, 1);
    s.flags = kPlayerTeleported;
    m.clients[0]->setLocalState(s);
    m.run(0.5);
    onHost = m.server.players(m.now);
    EXPECT_NEAR(onHost[0].state.position.x, 200.0f, 0.01f);
}

// Code review 22 Dec 2026, R2: every state could claim a quarter second more than passed and got the slack again, so a client
// that only sent more states went faster: 141 m/s at 30 a second, 282 m/s at 60, with a limit of 15 m/s and no correction.
TEST(NetSession, SendingMoreStatesDoesNotBuySpeed) {
    for (const int perSecond : { 30, 60 }) {
        SCOPED_TRACE(perSecond);
        Match m(1);
        m.run(0.5);
        ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
        const PeerId toServer = 1; // the one connection this transport made
        PlayerStateMsg msg;
        msg.timeMs = static_cast<uint32_t>(m.now * 1000.0);
        auto send = [&] { m.clientT[0]->send(toServer, Channel::Unreliable, encode(MessageType::PlayerState, msg)); };
        send();
        m.run(0.1);
        constexpr double kSeconds = 10.0;
        const int every = 60 / perSecond;
        for (int f = 0; f < static_cast<int>(kSeconds * 60.0); ++f) {
            if (f % every == 0) {
                // As far as one state may go, claiming a quarter second more than passed.
                msg.timeMs += 250 + 1000u / static_cast<uint32_t>(perSecond);
                msg.state.position.x += 4.7f;
                send();
            }
            m.step();
            // Refused: it starts again from the place it was put back to.
            if (m.server.corrections() > 0) {
                const auto seen = m.server.players(m.now);
                if (!seen.empty() && msg.state.position.x - seen[0].state.position.x > 4.7f) msg.state.position.x = seen[0].state.position.x;
            }
        }
        const auto seen = m.server.players(m.now);
        ASSERT_EQ(seen.size(), 1u);
        const double limit = static_cast<double>(m.server.limits.horizontalSpeed);
        EXPECT_LE(static_cast<double>(seen[0].state.position.x), limit * (kSeconds + m.server.limits.budgetSeconds + 0.5));
        EXPECT_GT(static_cast<double>(seen[0].state.position.x), limit * 1.0) << "it still moves, no faster than anyone may";
        EXPECT_GE(m.server.corrections(), 1u);
    }
}

// An honest player is never put back: at a sprint, with two seconds of states arriving at once after a stall, and thrown by a blast
// a little faster than the limit for a moment.
TEST(NetSession, AnHonestPlayerIsNotCorrectedAfterAStallOrAShove) {
    Match m(1);
    m.run(0.5);
    ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    const PeerId toServer = 1;
    PlayerStateMsg msg;
    std::vector<std::vector<uint8_t>> held;
    auto go = [&](double seconds, float speed, bool stalled) {
        for (int f = 0; f < static_cast<int>(seconds * 60.0); ++f) {
            m.step();
            msg.state.position.x += speed / 60.0f;
            if (f % 2) continue; // 30 states a second
            msg.timeMs = static_cast<uint32_t>(m.now * 1000.0);
            held.push_back(encode(MessageType::PlayerState, msg));
            if (stalled) continue;
            for (const auto& data : held) m.clientT[0]->send(toServer, Channel::Unreliable, data);
            held.clear();
        }
    };
    go(5.0, 6.5f, false);
    go(2.0, 6.5f, true);  // nothing gets through...
    go(2.0, 6.5f, false); // ...then all of it at once
    go(0.5, 20.0f, false);
    go(3.0, 14.9f, false); // close to the limit for long
    m.run(0.2);
    EXPECT_EQ(m.server.corrections(), 0u);
    const auto seen = m.server.players(m.now);
    ASSERT_EQ(seen.size(), 1u);
    EXPECT_NEAR(seen[0].state.position.x, msg.state.position.x, 0.7f);
}

TEST(NetSession, WrongVersionWrongGameAndFullServerAreTurnedAway) {
    NetConfig cfg;
    cfg.maxPlayers = 2; // the host + one
    Match m(2, cfg);
    m.run(0.5);
    int connected = 0, rejected = 0;
    for (auto& c : m.clients) {
        if (c->status() == NetClient::Status::Connected) ++connected;
        if (c->status() == NetClient::Status::Rejected) {
            ++rejected;
            EXPECT_NE(c->statusText().find("full"), std::string::npos) << c->statusText();
        }
    }
    EXPECT_EQ(connected, 1);
    EXPECT_EQ(rejected, 1);

    LoopbackTransport other(m.net);
    NetConfig otherGame;
    otherGame.gameId = "another_game";
    NetClient stranger(other, otherGame);
    ASSERT_TRUE(stranger.connect("localhost", 5000, "X", ""));
    for (int i = 0; i < 30; ++i) { m.step(); stranger.update(m.now); }
    EXPECT_EQ(stranger.status(), NetClient::Status::Rejected);
    EXPECT_NE(stranger.statusText().find("another_game"), std::string::npos) << stranger.statusText();
}

// G813 (docs/NETWORKING.md "Same shapes everywhere"): the shipped shapes number goes along in the Hello and the Welcome.
// Other shapes are only told about by default (both sides log it, the joiner can ask); a server with sameShapes turns
// such a joiner away; a game without shipped shapes (0) is never compared.
TEST(NetSession, AJoinerWithOtherShapesIsToldAndTurnedAwayOnlyWhenTheServerAsks) {
    HelloMsg h{ kProtocolVersion, "khy", "Kees", "", "", 0x1234abcdu };
    const std::vector<uint8_t> hb = encode(MessageType::Hello, h);
    auto hd = decode<HelloMsg>(MessageType::Hello, hb.data(), hb.size());
    KHY_ASSERT_HAS_VALUE(hd);
    EXPECT_EQ(hd->shapes, 0x1234abcdu);
    WelcomeMsg w{ 1, 8, 20, 0, false, 60, 0xfeedbeefu };
    const std::vector<uint8_t> wb = encode(MessageType::Welcome, w);
    auto wd = decode<WelcomeMsg>(MessageType::Welcome, wb.data(), wb.size());
    KHY_ASSERT_HAS_VALUE(wd);
    EXPECT_EQ(wd->shapes, 0xfeedbeefu);

    NetConfig host;
    host.shapes = 0x11111111u;
    Match m(0, host);
    NetConfig same = host, other = host, none = host;
    other.shapes = 0x22222222u;
    none.shapes = 0;
    LoopbackTransport t1(m.net), t2(m.net), t3(m.net);
    NetClient a(t1, same), b(t2, other), c(t3, none);
    ASSERT_TRUE(a.connect("localhost", 5000, "Same", ""));
    ASSERT_TRUE(b.connect("localhost", 5000, "Other", ""));
    ASSERT_TRUE(c.connect("localhost", 5000, "None", ""));
    for (int i = 0; i < 30; ++i) { m.step(); a.update(m.now); b.update(m.now); c.update(m.now); }
    EXPECT_EQ(a.status(), NetClient::Status::Connected);
    EXPECT_EQ(b.status(), NetClient::Status::Connected) << "only told, not turned away: " << b.statusText();
    EXPECT_EQ(c.status(), NetClient::Status::Connected);
    EXPECT_FALSE(a.shapesDiffer());
    EXPECT_TRUE(b.shapesDiffer());
    EXPECT_FALSE(c.shapesDiffer()) << "no shipped shapes here: nothing to compare";
    EXPECT_EQ(b.hostShapes(), 0x11111111u);
    EXPECT_EQ(m.server.shapesDiffered(), 1u);

    NetConfig strict = host;
    strict.sameShapes = true;
    Match s(0, strict);
    LoopbackTransport t4(s.net), t5(s.net);
    NetClient d(t4, other), e(t5, none);
    ASSERT_TRUE(d.connect("localhost", 5000, "Other", ""));
    ASSERT_TRUE(e.connect("localhost", 5000, "None", ""));
    for (int i = 0; i < 30; ++i) { s.step(); d.update(s.now); e.update(s.now); }
    EXPECT_EQ(d.status(), NetClient::Status::Rejected);
    EXPECT_NE(d.statusText().find("collision shapes"), std::string::npos) << d.statusText();
    EXPECT_NE(d.statusText().find("22222222"), std::string::npos) << d.statusText();
    EXPECT_EQ(e.status(), NetClient::Status::Connected) << "a game without shipped shapes is let in";
}

TEST(NetSession, GarbageFromAPeerGetsItKickedNotTheServerCrashed) {
    Match m(1);
    m.run(0.5);
    ASSERT_EQ(m.server.clientCount(), 1u);
    // A raw transport next to the real client, speaking nonsense.
    LoopbackTransport rogue(m.net);
    const PeerId toServer = rogue.connect("localhost", 5000);
    std::vector<NetEvent> ev;
    for (int i = 0; i < 5; ++i) { m.step(); rogue.poll(ev); }
    std::mt19937 rng(9);
    for (int i = 0; i < 50; ++i) {
        std::vector<uint8_t> junk(1 + rng() % 40);
        for (uint8_t& b : junk) b = static_cast<uint8_t>(rng());
        rogue.send(toServer, i % 2 ? Channel::Reliable : Channel::Unreliable, junk);
        m.step();
        rogue.poll(ev);
    }
    EXPECT_GE(m.server.badPackets(), 20u);
    bool kicked = false;
    for (const NetEvent& e : ev) kicked |= e.type == NetEvent::Type::Disconnected;
    EXPECT_TRUE(kicked);
    EXPECT_EQ(m.server.clientCount(), 1u) << "the real client is untouched";
    EXPECT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
}

TEST(NetSession, EventsReachTheServerAndAreRelayedWithTheSender) {
    Match m(2);
    m.run(0.5);
    std::vector<GameEventMsg> onServer, onOther, onSender;
    m.server.onEvent = [&](const GameEventMsg& e) { onServer.push_back(e); m.server.relayEvent(e); };
    m.clients[0]->onEvent = [&](const GameEventMsg& e) { onSender.push_back(e); };
    m.clients[1]->onEvent = [&](const GameEventMsg& e) { onOther.push_back(e); };
    m.clients[0]->sendEvent(12, { 4, 5, 6 });
    m.server.sendEvent(13, { 7 });
    m.run(0.3);
    ASSERT_EQ(onServer.size(), 1u);
    EXPECT_EQ(onServer[0].kind, 12);
    EXPECT_EQ(onServer[0].fromPlayer, m.clients[0]->playerId());
    ASSERT_EQ(onOther.size(), 2u);
    ASSERT_EQ(onSender.size(), 1u) << "not its own event back, only the host's";
    EXPECT_EQ(onSender[0].kind, 13);
    EXPECT_EQ(onSender[0].fromPlayer, 0);
}

TEST(NetSession, AHundredPlayersAllKeepMovingForEveryone) {
    NetConfig cfg;
    cfg.maxPlayers = 128;
    cfg.dedicated = true;
    Match m(100, cfg);
    m.run(1.0);
    for (auto& c : m.clients) ASSERT_EQ(c->status(), NetClient::Status::Connected);
    // Not every player fits a snapshot: each still arrives often, and a
    // player left out of one snapshot is never shown as hidden.
    size_t flickers = 0;
    for (int f = 0; f < 120; ++f) {
        for (size_t i = 0; i < m.clients.size(); ++i) m.clients[i]->setLocalState(walking(m.now, float(i)));
        m.step();
        if (f < 60) continue;
        for (const RemotePlayer& p : m.clients[0]->players(m.now)) flickers += p.hasState ? 0 : 1;
    }
    const auto seen = m.clients[0]->players(m.now);
    ASSERT_EQ(seen.size(), 99u);
    EXPECT_EQ(flickers, 0u);
    for (const RemotePlayer& p : seen) {
        ASSERT_TRUE(p.hasState) << p.name;
        EXPECT_NEAR(p.state.position.z, -3.0 * m.now, 0.9) << p.name << " is fresh";
    }
}

TEST(NetSession, GroupsKeepCourtsApartAndSpectatorsWatch) {
    NetConfig cfg;
    cfg.dedicated = true;
    Match m(3, cfg);
    m.run(0.5);
    const uint8_t a = m.clients[0]->playerId(), b = m.clients[1]->playerId(), fan = m.clients[2]->playerId();
    m.server.setGroup(a, 1); // court 1
    m.server.setGroup(b, 2); // court 2
    m.server.setGroup(fan, 9); // the lobby
    m.server.showGroups(fan, { 1 });
    std::vector<NetBodyState> bodies(2);
    bodies[0].id = 1; // court 1's ball
    bodies[1].id = 2; // court 2's ball
    m.server.setBodies(bodies);
    m.server.setBodyGroup(1, 1);
    m.server.setBodyGroup(2, 2);
    m.server.setSolid(fan, false);
    for (int f = 0; f < 60; ++f) {
        for (size_t i = 0; i < 3; ++i) m.clients[i]->setLocalState(walking(m.now, float(i)));
        m.step();
    }
    auto shown = [&](size_t viewer, uint8_t id) {
        for (const RemotePlayer& p : m.clients[viewer]->players(m.now))
            if (p.id == id) return p.hasState;
        return false;
    };
    EXPECT_FALSE(shown(0, b)) << "another court";
    EXPECT_FALSE(shown(0, fan)) << "the lobby";
    EXPECT_TRUE(shown(2, a)) << "the spectator watches court 1";
    EXPECT_FALSE(shown(2, b));
    NetBodyState got;
    EXPECT_TRUE(m.clients[0]->body(1, m.now, got));
    EXPECT_FALSE(m.clients[0]->body(2, m.now, got)) << "court 2's ball";
    EXPECT_TRUE(m.clients[2]->body(1, m.now, got));
    EXPECT_FALSE(m.server.solid(fan)) << "spectators don't touch the ball";
    EXPECT_TRUE(m.server.solid(a));
    // Moving b to court 1 shows it there; leaving forgets its group.
    m.server.setGroup(b, 1);
    m.run(0.3);
    EXPECT_TRUE(shown(0, b));
    m.clients[2]->disconnect();
    m.run(0.3);
    EXPECT_EQ(m.server.group(fan), 0);
    EXPECT_TRUE(m.server.solid(fan));
}

TEST(NetSession, LeavingIsSeenByEveryone) {
    Match m(2);
    m.run(0.5);
    std::vector<std::pair<int, bool>> seen;
    m.clients[1]->onPlayer = [&](uint8_t id, bool j) { seen.push_back({ id, j }); };
    const uint8_t leaver = m.clients[0]->playerId();
    m.clients[0]->disconnect();
    m.run(0.3);
    EXPECT_EQ(m.server.clientCount(), 1u);
    ASSERT_FALSE(seen.empty());
    EXPECT_EQ(seen.back().first, leaver);
    EXPECT_FALSE(seen.back().second);
    EXPECT_EQ(m.clients[1]->players(m.now).size(), 1u); // only the host left
}

// The host closing the game says so: a player can tell that from a lost
// connection (the one gets an info line, the other a warning).
TEST(NetSession, TheHostEndingTheGameIsToldNotLost) {
    Match m(1);
    m.run(0.5);
    ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    EXPECT_FALSE(m.clients[0]->endedByServer());
    m.server.stop();
    m.run(0.3);
    EXPECT_EQ(m.clients[0]->status(), NetClient::Status::Rejected);
    EXPECT_TRUE(m.clients[0]->endedByServer());
    EXPECT_EQ(m.clients[0]->statusText(), "the host ended the game");
}

// Split screen online: a client with two guests (three players on one
// connection) and a host with one. Everyone sees everyone else, nobody is
// sent the players on their own screen, the game's extra bytes arrive,
// and a guest leaving or its connection going takes only what it should.
TEST(NetSession, SeveralPlayersOnOneConnection) {
    Match m(2);
    std::vector<std::pair<uint8_t, uint8_t>> acks; // slot, id
    m.clients[0]->onGuest = [&](uint8_t slot, uint8_t id, const std::string&) { acks.push_back({ slot, id }); };
    m.clients[0]->addGuest(1, "Couch 2", ""); // before the Welcome: joins right after it
    m.run(0.3);
    m.clients[0]->addGuest(2, "Couch 3", "");
    const uint8_t hostGuest = m.server.addLocalGuest(1, "Host 2", "");
    m.run(0.3);
    ASSERT_EQ(acks.size(), 2u);
    const uint8_t g1 = m.clients[0]->guestId(1), g2 = m.clients[0]->guestId(2);
    ASSERT_NE(g1, 0);
    ASSERT_NE(g2, 0);
    ASSERT_NE(hostGuest, 0);
    const std::set<uint8_t> ids{ m.clients[0]->playerId(), m.clients[1]->playerId(), g1, g2, hostGuest };
    EXPECT_EQ(ids.size(), 5u) << "every player has an id of its own";
    EXPECT_EQ(m.server.clientCount(), 4u); // two clients, two guests (the host's own aren't clients)

    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 1.5, 1.0 / 60.0)) {
        m.server.setLocalState(walking(m.now, 0.0f));
        m.server.setLocalGuestState(1, walking(m.now, 2.0f));
        m.clients[0]->setLocalState(walking(m.now, 5.0f));
        NetPlayerState s1 = walking(m.now, 6.0f);
        s1.extra = { 11, 22, 33 };
        m.clients[0]->setGuestState(1, s1);
        m.clients[0]->setGuestState(2, walking(m.now, 7.0f));
        m.clients[1]->setLocalState(walking(m.now, 10.0f));
        m.step();
    }
    // The other client sees all six others: host, host guest, client 0 and its two guests.
    const auto seen = m.clients[1]->players(m.now);
    ASSERT_EQ(seen.size(), 5u);
    for (const RemotePlayer& p : seen) {
        ASSERT_TRUE(p.hasState) << p.name;
        if (p.id == g1) {
            EXPECT_EQ(p.name, "Couch 2");
            EXPECT_NEAR(p.state.position.x, 6.0f, 0.01f);
            EXPECT_EQ(p.state.extra, (std::vector<uint8_t>{ 11, 22, 33 }));
        }
        if (p.id == g2) {
            EXPECT_NEAR(p.state.position.x, 7.0f, 0.01f);
        }
        if (p.id == hostGuest) {
            EXPECT_NEAR(p.state.position.x, 2.0f, 0.01f);
        }
    }
    // Client 0 is never shown its own screen's players.
    const auto own = m.clients[0]->players(m.now);
    EXPECT_EQ(own.size(), 3u); // host, host guest, the other client
    for (const RemotePlayer& p : own) EXPECT_TRUE(p.id != g1 && p.id != g2) << p.name;
    // The host sees the clients and their guests.
    EXPECT_EQ(m.server.players(m.now).size(), 4u);

    // A guest leaves: only it goes.
    std::vector<std::pair<int, bool>> changes;
    m.clients[1]->onPlayer = [&](uint8_t id, bool j) { changes.push_back({ id, j }); };
    m.clients[0]->removeGuest(2);
    m.run(0.3);
    ASSERT_EQ(changes.size(), 1u);
    EXPECT_EQ(changes[0].first, g2);
    EXPECT_FALSE(changes[0].second);
    EXPECT_EQ(m.server.clientCount(), 3u);
    EXPECT_EQ(m.clients[0]->status(), NetClient::Status::Connected);

    // The connection goes: its own player and its guest with it.
    changes.clear();
    m.clients[0]->disconnect();
    m.run(0.3);
    EXPECT_EQ(m.server.clientCount(), 1u);
    EXPECT_EQ(changes.size(), 2u);
    EXPECT_EQ(m.clients[1]->players(m.now).size(), 2u); // the host and its guest
}

// A look picked after joining (a lobby's colour, car, outfit): the host's,
// a client's and a guest's reach everyone, nobody gets a new id, and it
// isn't news of a player joining.
TEST(NetSession, ALookPickedInTheGameReachesEveryone) {
    Match m(2);
    m.clients[0]->addGuest(1, "Couch", "look:0.1");
    m.run(0.3);
    const uint8_t me = m.clients[0]->playerId(), guest = m.clients[0]->guestId(1);
    ASSERT_NE(guest, 0);
    int joins = 0;
    std::vector<uint8_t> changed;
    m.clients[1]->onPlayer = [&](uint8_t, bool) { ++joins; };
    m.clients[1]->onPlayerChanged = [&](uint8_t id) { changed.push_back(id); };
    std::vector<uint8_t> hostSaw;
    m.server.onProfile = [&](uint8_t id) { hostSaw.push_back(id); };

    m.clients[0]->setProfile("P0", "look:3.2|#ff0000");
    m.clients[0]->addGuest(1, "Couch", "look:0.5");
    m.server.setLocalProfile(0, "Host", "look:7.7");
    m.run(0.3);

    EXPECT_EQ(m.clients[0]->playerId(), me);
    EXPECT_EQ(m.clients[0]->guestId(1), guest) << "the same player, the same id";
    EXPECT_EQ(joins, 0) << "a new look is not a new player";
    EXPECT_EQ(changed.size(), 3u);
    EXPECT_EQ(hostSaw.size(), 2u);
    for (const RemotePlayer& p : m.clients[1]->players(m.now)) {
        if (p.id == me) {
            EXPECT_EQ(p.character, "look:3.2|#ff0000");
        }
        if (p.id == guest) {
            EXPECT_EQ(p.character, "look:0.5");
        }
        if (p.id == 0) {
            EXPECT_EQ(p.character, "look:7.7");
        }
    }
    for (const RemotePlayer& p : m.server.players(m.now))
        if (p.id == me) {
            EXPECT_EQ(p.character, "look:3.2|#ff0000");
        }
    // The host's look reaches the client that changed its own too.
    for (const RemotePlayer& p : m.clients[0]->players(m.now))
        if (p.id == 0) {
            EXPECT_EQ(p.character, "look:7.7");
        }

    // The same look again is no news.
    changed.clear();
    m.clients[0]->setProfile("P0", "look:3.2|#ff0000");
    m.run(0.2);
    EXPECT_TRUE(changed.empty());
    // A client that joins later gets everyone's newest look.
    NetClient& late = m.addClient();
    m.run(0.3);
    for (const RemotePlayer& p : late.players(m.now))
        if (p.id == me) {
            EXPECT_EQ(p.character, "look:3.2|#ff0000");
        }
}

TEST(NetSession, GuestsCountTowardAFullServerAndAKickedGuestIsTold) {
    NetConfig cfg;
    cfg.maxPlayers = 3; // the host + two
    Match m(1, cfg);
    std::string refused;
    std::vector<uint8_t> ids;
    m.clients[0]->onGuest = [&](uint8_t, uint8_t id, const std::string& why) {
        ids.push_back(id);
        if (!id) refused = why;
    };
    m.clients[0]->addGuest(1, "Two", "");
    m.clients[0]->addGuest(2, "Three", "");
    m.run(0.5);
    ASSERT_EQ(ids.size(), 2u);
    EXPECT_NE(m.clients[0]->guestId(1), 0);
    EXPECT_EQ(m.clients[0]->guestId(2), 0);
    EXPECT_NE(refused.find("full"), std::string::npos) << refused;
    // A late joiner finds no room either.
    NetClient& late = m.addClient();
    m.run(0.5);
    EXPECT_EQ(late.status(), NetClient::Status::Rejected);
    // Kick the guest: its owner is told, the connection stays.
    const uint8_t guest = m.clients[0]->guestId(1);
    m.server.kick(guest, "kicked");
    m.run(0.3);
    EXPECT_EQ(m.clients[0]->guestId(1), 0);
    EXPECT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    EXPECT_EQ(m.server.clientCount(), 1u);
}

TEST(NetSession, GuestsAreRefusedUnderInputReplay) {
    NetConfig cfg;
    cfg.inputReplay = true;
    Match m(1, cfg);
    std::string refused;
    m.clients[0]->onGuest = [&](uint8_t, uint8_t id, const std::string& why) { if (!id) refused = why; };
    m.clients[0]->addGuest(1, "Two", "");
    m.run(0.5);
    EXPECT_EQ(m.clients[0]->guestId(1), 0);
    EXPECT_NE(refused.find("input replay"), std::string::npos) << refused;
    EXPECT_EQ(m.server.clientCount(), 1u);
}

// A guest's move is checked like anyone's: the correction names its slot.
TEST(NetSession, AGuestsImpossibleMoveIsCorrectedByItsSlot) {
    Match m(1);
    m.clients[0]->addGuest(1, "Two", "");
    m.run(0.3);
    ASSERT_NE(m.clients[0]->guestId(1), 0);
    int mainCorrections = 0;
    std::vector<uint8_t> slots;
    m.clients[0]->onCorrection = [&](const glm::vec3&) { ++mainCorrections; };
    m.clients[0]->onGuestCorrection = [&](uint8_t slot, const glm::vec3&) { slots.push_back(slot); };
    for (const double t : khy::stepsBelow<double>(0, 1.0, 1.0 / 60.0)) {
        m.clients[0]->setLocalState(walking(m.now, 0.0f));
        NetPlayerState s = walking(m.now, 3.0f);
        if (t > 0.5) s.position.x += 50.0f; // 50 m in a frame
        m.clients[0]->setGuestState(1, s);
        m.step();
    }
    EXPECT_EQ(mainCorrections, 0);
    ASSERT_FALSE(slots.empty());
    EXPECT_EQ(slots.front(), 1);
}

#if KHY_ENABLE_NET
namespace {
// Every test's sockets bind to loopback only: nothing a test opens is
// reachable from the network, so the Windows build PC never asks to let
// khy_tests through its firewall.
class LoopbackOnly : public ::testing::Environment {
public:
    void SetUp() override { khy::net::setBindAddress("127.0.0.1"); }
};
const ::testing::Environment* const g_loopbackOnly = ::testing::AddGlobalTestEnvironment(new LoopbackOnly);
} // namespace

TEST(NetEnet, SocketsBindToTheSetAddress) {
    EnetTransport host, client;
    std::string err;
    ASSERT_TRUE(host.host(0, 2, &err)) << err;
    EXPECT_EQ(host.boundAddress(), "127.0.0.1");
    ASSERT_TRUE(client.open(&err)) << err;
    EXPECT_EQ(client.boundAddress(), "127.0.0.1");
    EXPECT_NE(khy::net::bindHost(), 0u);
}

// The real thing on this machine's UDP: two hosts on different ports (two
// games on one PC), a client finds both by LAN discovery, joins one,
// and states flow.
TEST(NetEnet, TwoHostsOnOnePcDiscoveredAndJoined) {
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    EnetTransport t1, t2, tc;
    NetServer s1(t1), s2(t2);
    std::string err;
    uint16_t p1 = 0, p2 = 0;
    for (uint16_t p = 38400; p < 38420 && !p1; ++p) if (s1.start(p, "Alpha", "", &err)) p1 = p;
    for (uint16_t p = static_cast<uint16_t>(p1 + 1); p < 38420 && !p2; ++p) if (s2.start(p, "Beta", "", &err)) p2 = p;
    if (!p1 || !p2) GTEST_SKIP() << "no free UDP ports here: " << err;
    t1.setDiscoveryInfo("Alpha");
    t2.setDiscoveryInfo("Beta");
    ASSERT_TRUE(tc.discover(38400, 38420));
    std::vector<NetEvent> none;
    for (int i = 0; i < 100 && tc.lanGames().size() < 2; ++i) {
        s1.update(now());
        s2.update(now());
        tc.poll(none);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_GE(tc.lanGames().size(), 2u) << "both hosts answered";
    std::vector<std::string> infos;
    for (const auto& g : tc.lanGames()) infos.push_back(g.info);
    EXPECT_NE(std::find(infos.begin(), infos.end(), "Alpha"), infos.end());
    EXPECT_NE(std::find(infos.begin(), infos.end(), "Beta"), infos.end());

    NetClient client(tc);
    ASSERT_TRUE(client.connect("127.0.0.1", p2, "Joiner", "", &err)) << err;
    NetPlayerState hostState;
    hostState.position = glm::vec3(3, 0, 4);
    s2.setLocalState(hostState);
    for (int i = 0; i < 300; ++i) {
        const double t = now();
        s1.update(t);
        s2.update(t);
        client.update(t);
        if (client.status() == NetClient::Status::Connected && !client.players(t).empty() && client.players(t)[0].hasState) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_EQ(client.status(), NetClient::Status::Connected) << client.statusText();
    EXPECT_EQ(s2.clientCount(), 1u);
    EXPECT_EQ(s1.clientCount(), 0u);
    const auto ps = client.players(now());
    ASSERT_FALSE(ps.empty());
    EXPECT_EQ(ps[0].name, "Beta");
    ASSERT_TRUE(ps[0].hasState);
    EXPECT_NEAR(ps[0].state.position.x, 3.0f, 0.01f);
    // G854: the transport counts packets beside the bytes, both ways (the [lanes] line splits its bytes with them).
    const PeerStats cs = client.stats();
    EXPECT_GT(cs.packetsReceived, 0u);
    EXPECT_GT(cs.packetsSent, 0u);
    EXPECT_GE(cs.bytesReceived, cs.packetsReceived);
}

// G1044: anyone can send "I host a game" answers. A host that never searched keeps none, and a searching game keeps at
// most kMaxLanGames.
TEST(NetEnet, AFloodOfHostAnswersGrowsNoList) {
    EnetTransport host, searcher;
    host.setDiscoveryInfo("Alpha");
    std::string err;
    uint16_t hp = 0;
    for (uint16_t p = 38480; p < 38500 && !hp; ++p)
        if (host.host(p, 4, &err)) hp = p;
    if (!hp) GTEST_SKIP() << "no free UDP ports here: " << err;
    ASSERT_TRUE(searcher.discover(38501, 38501));
    std::vector<NetEvent> none;
    const size_t many = EnetTransport::kMaxLanGames + 60;
    for (size_t i = 0; i < many; ++i) {
        // The list tells games apart by address and port: each answer comes from a port of its own.
        EnetTransport one;
        ASSERT_TRUE(one.open(&err)) << err;
        std::vector<uint8_t> answer = { 'K', 'H', 'Y', '!', 'l', 'a', 'n', '1' }; // EnetTransport.cpp kAnswer
        const std::string info = "fake" + std::to_string(i);
        answer.insert(answer.end(), info.begin(), info.end());
        ASSERT_TRUE(one.sendRaw("127.0.0.1", hp, answer));
        ASSERT_TRUE(one.sendRaw("127.0.0.1", searcher.port(), answer));
        host.poll(none);
        searcher.poll(none);
    }
    for (int i = 0; i < 20; ++i) {
        host.poll(none);
        searcher.poll(none);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_EQ(host.lanGames().size(), 0u) << "a host that never asked";
    EXPECT_EQ(searcher.lanGames().size(), EnetTransport::kMaxLanGames);
}

// G1009: a connection from a faked address never answers the host's greeting, and ENet keeps its place for up to 30 s.
TEST(NetEnet, ConnectionsThatNeverAnswerMakePlaceForAPlayer) {
    EnetTransport host;
    std::string err;
    uint16_t port = 0;
    for (uint16_t p = 38510; p < 38530 && !port; ++p)
        if (host.host(p, 16, &err)) port = p;
    if (!port) GTEST_SKIP() << "no free UDP ports here: " << err;
    std::vector<NetEvent> none, heard;
    std::vector<std::unique_ptr<EnetTransport>> silent;
    for (int i = 0; i < 40; ++i) {
        silent.push_back(std::make_unique<EnetTransport>());
        ASSERT_NE(silent.back()->connect("127.0.0.1", port, &err), kNoPeer) << err;
        silent.back()->poll(none); // the request goes out; the host's greeting is never read
        host.poll(heard);
    }
    EXPECT_TRUE(heard.empty()) << "none of them connected";
    EnetTransport player;
    const PeerId id = player.connect("127.0.0.1", port, &err);
    ASSERT_NE(id, kNoPeer) << err;
    std::vector<NetEvent> got;
    for (int i = 0; i < 600 && got.empty(); ++i) { // 3 s at most: ENet asks again by itself
        host.poll(heard);
        player.poll(got);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_FALSE(got.empty()) << "the player never got in";
    EXPECT_EQ(got.front().type, NetEvent::Type::Connected);
}

// Code review 22 Dec 2026, R63 and R64: what a stranger or a silent player can make the other side keep in memory has an end.
TEST(NetEnet, APlayerWhoConfirmsNothingIsHungUpOn) {
    EnetTransport host, player;
    std::string err;
    uint16_t port = 0;
    for (uint16_t p = 38540; p < 38560 && !port; ++p)
        if (host.host(p, 2, &err)) port = p;
    if (!port) GTEST_SKIP() << "no free UDP ports here: " << err;
    ASSERT_NE(player.connect("127.0.0.1", port, &err), kNoPeer) << err;
    std::vector<NetEvent> atHost, atPlayer;
    for (int i = 0; i < 600 && (atHost.empty() || atPlayer.empty()); ++i) {
        player.poll(atPlayer);
        host.poll(atHost);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_FALSE(atHost.empty());
    const PeerId id = atHost.front().peer;
    atHost.clear();
    // The player reads all it gets: far more than the limit goes over in turns, and it stays.
    const std::vector<uint8_t> big(256 * 1024, 7);
    size_t got = 0;
    const size_t turns = 2 * EnetTransport::kMaxWaiting / big.size();
    for (size_t sent = 0, i = 0; got < turns * big.size() && i < 20000; ++i) {
        if (sent < turns && sent * big.size() < got + EnetTransport::kMaxWaiting / 4) {
            host.send(id, Channel::Reliable, big);
            ++sent;
        }
        host.poll(atHost);
        atPlayer.clear();
        player.poll(atPlayer);
        for (const NetEvent& e : atPlayer) got += e.data.size();
        if (atPlayer.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(got, turns * big.size());
    EXPECT_TRUE(atHost.empty()) << "a player who keeps up is not hung up on";
    // Now it reads nothing.
    for (size_t i = 0; i < EnetTransport::kMaxWaiting / big.size() + 8; ++i) host.send(id, Channel::Reliable, big);
    host.poll(atHost);
    ASSERT_EQ(atHost.size(), 1u);
    EXPECT_EQ(atHost[0].type, NetEvent::Type::Disconnected);
    EXPECT_EQ(atHost[0].peer, id);
    host.poll(atHost);
    EXPECT_EQ(atHost.size(), 1u) << "said once";
}

TEST(NetEnet, AMessageOverTheLimitIsNotTaken) {
    EnetTransport host;
    std::string err;
    uint16_t port = 0;
    for (uint16_t p = 38560; p < 38580 && !port; ++p)
        if (host.host(p, 2, &err)) port = p;
    if (!port) GTEST_SKIP() << "no free UDP ports here: " << err;
    // A stranger with an ENet of its own, which has no such limit.
    ASSERT_TRUE(enetRetain());
    ENetHost* stranger = enet_host_create(nullptr, 1, 2, 0, 0);
    ASSERT_NE(stranger, nullptr);
    ENetAddress to{};
    ASSERT_EQ(enet_address_set_host_ip(&to, "127.0.0.1"), 0);
    to.port = port;
    ENetPeer* peer = enet_host_connect(stranger, &to, 2, 0);
    ASSERT_NE(peer, nullptr);
    std::vector<NetEvent> heard;
    ENetEvent e;
    bool up = false;
    for (int i = 0; i < 600 && !up; ++i) {
        host.poll(heard);
        up = enet_host_service(stranger, &e, 5) > 0 && e.type == ENET_EVENT_TYPE_CONNECT;
    }
    ASSERT_TRUE(up);
    heard.clear();
    const std::vector<uint8_t> fits(EnetTransport::kMaxMessage, 1), over(EnetTransport::kMaxMessage + 1, 2);
    const auto deliver = [&](const std::vector<uint8_t>& data, enet_uint8 channel) {
        enet_peer_send(peer, channel, enet_packet_create(data.data(), data.size(), ENET_PACKET_FLAG_RELIABLE));
        size_t bytes = 0;
        for (int i = 0; i < 1500 && !bytes; ++i) {
            enet_host_service(stranger, &e, 1);
            heard.clear();
            host.poll(heard);
            for (const NetEvent& h : heard) bytes += h.data.size();
        }
        return bytes;
    };
    EXPECT_EQ(deliver(fits, 0), fits.size());
    EXPECT_EQ(deliver(over, 1), 0u);
    enet_host_destroy(stranger);
    enetRelease();
}

// VPN tunnels (docs/NETWORKING.md "Finding games"): a host announces
// itself to every address of a tunnel, and a client's socket waits in
// the discovery range, so it lists the host without asking (a firewall
// can drop its questions) and the host's firewall has seen it first.
TEST(NetEnet, HostAnnouncesItselfOnATunnel) {
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    // A pretend tunnel: 127.0.0.0/30 without broadcast, so 127.0.0.1 is asked.
    auto tunnel = [] { return std::vector<LocalNetwork>{ { "wg-test", 0x7F000002u, 30, false } }; };
    EnetTransport th, tc;
    th.listNetworks = tunnel;
    tc.listNetworks = tunnel;
    constexpr uint16_t first = 38440, last = 38455;
    th.setDiscoveryPorts(first, last);
    tc.setDiscoveryPorts(first, last);
    NetServer server(th);
    std::string err;
    uint16_t hosted = 0;
    for (uint16_t p = first; p < first + EnetTransport::kSweepPorts - 1 && !hosted; ++p)
        if (server.start(p, "Kees", "", &err)) hosted = p;
    if (!hosted) GTEST_SKIP() << "no free UDP ports here: " << err;
    th.setDiscoveryInfo("Kees|1/8|test");
    ASSERT_TRUE(tc.open(&err)) << err;
    ASSERT_GE(tc.port(), first) << "the client waits in the discovery range";
    ASSERT_LE(tc.port(), first + EnetTransport::kSweepPorts - 1);
    std::vector<NetEvent> none;
    for (int i = 0; i < 100 && tc.lanGames().empty(); ++i) {
        server.update(now()); // polls: the first announcement goes out
        tc.poll(none);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_EQ(tc.lanGames().size(), 1u) << "the announcement arrived without a search";
    EXPECT_EQ(tc.lanGames()[0].info, "Kees|1/8|test");
    EXPECT_EQ(tc.lanGames()[0].port, hosted);
}

// G862 (Windows client, 6bf8a6347): a game killed and started again at once took the same client port, and the host, still
// holding the killed run's session, sent it there; in 2 of 3 re-joins those packets got into the new join. A client socket
// now starts at a random one of the first ports of the range and goes round from there (each port once), and a join that
// failed tries again from another port: the avoided one is taken only when nothing else is free.
TEST(NetEnet, AClientPortGoesRoundTheRangeAndAvoidsTheOneAFailedTryUsed) {
    constexpr uint16_t first = 38460, last = 38463;
    for (uint32_t start : { 0u, 1u, 3u, 4u, 1001u }) {
        std::vector<uint16_t> seen;
        seen.reserve(4);
        for (uint32_t i = 0; i < 4; ++i) seen.push_back(khy::net::clientDiscoveryPort(first, last, start, i));
        EXPECT_EQ(seen.front(), first + start % 4u) << "start " << start;
        std::sort(seen.begin(), seen.end());
        EXPECT_EQ(seen, (std::vector<uint16_t>{ 38460, 38461, 38462, 38463 })) << "every port once, start " << start;
    }
    EXPECT_EQ(khy::net::clientDiscoveryPort(5, 5, 7, 3), 5) << "a range of one port";
    for (uint16_t avoid = first; avoid <= last; ++avoid) {
        EnetTransport t;
        t.setDiscoveryPorts(first, last);
        t.avoidClientPort(avoid);
        std::string err;
        ASSERT_TRUE(t.open(&err)) << err;
        if (t.port() < first || t.port() > last) continue; // the range is busy on this machine: any free port, nothing to check
        EXPECT_NE(t.port(), avoid) << "another port of the range was free";
    }
}

TEST(LocalNetworks, TunnelSweepAddresses) {
    const auto ip = [](int a, int b, int c, int d) { return static_cast<uint32_t>(a << 24 | b << 16 | c << 8 | d); };
    // WireGuard's usual 10.8.0.2/24: everyone else on it.
    LocalNetwork wg{ "wg0", ip(10, 8, 0, 2), 24, false };
    std::vector<uint32_t> all = sweepAddresses(wg);
    EXPECT_EQ(all.size(), 253u);
    EXPECT_EQ(all.front(), ip(10, 8, 0, 1));
    EXPECT_EQ(all.back(), ip(10, 8, 0, 254));
    EXPECT_EQ(std::count(all.begin(), all.end(), wg.address), 0);
    EXPECT_EQ(directedBroadcast(wg), ip(10, 8, 0, 255));
    // A /32 (Tailscale, some WireGuard setups) and a /16: the /24 around us.
    for (uint8_t prefix : { uint8_t(32), uint8_t(16) }) {
        LocalNetwork n{ "tun", ip(100, 64, 7, 9), prefix, false };
        all = sweepAddresses(n);
        EXPECT_EQ(all.size(), 253u) << int(prefix);
        EXPECT_EQ(all.front(), ip(100, 64, 7, 1));
    }
    EXPECT_EQ(directedBroadcast(LocalNetwork{ "tun", ip(100, 64, 7, 9), 32, false }), 0u);
    // A /30: the one other address.
    all = sweepAddresses(LocalNetwork{ "p2p", ip(10, 0, 0, 1), 30, false });
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0], ip(10, 0, 0, 2));
    EXPECT_EQ(ipv4Text(ip(10, 8, 0, 2)), "10.8.0.2");
}
#endif

// ---------------------------------------------------------------- networking v2 (#28)

namespace {
// What a client saw of spawns and breaks.
struct Seen {
    std::map<uint16_t, SpawnMsg> spawns;
    std::vector<uint16_t> despawns;
    std::map<uint16_t, std::set<std::pair<uint16_t, uint16_t>>> borders;
    size_t breakMessages = 0;
    void watch(NetClient& c) {
        c.onSpawn = [this](const SpawnMsg& m) { spawns[m.id] = m; };
        c.onDespawn = [this](uint16_t id) { despawns.push_back(id); spawns.erase(id); };
        c.onBreak = [this](const BreakMsg& m) {
            ++breakMessages;
            for (const auto& b : m.borders) borders[m.id].insert(b);
        };
    }
};
} // namespace

TEST(NetSession, SpawnsReachEveryoneAndLateJoinersGetTheOnesStillThere) {
    Match m(1);
    Seen early;
    early.watch(*m.clients[0]);
    m.run(0.5);
    m.server.spawn({ 0x8000, 0x4C01, { 1, 2, 3 } });           // a script's crate
    m.server.spawn({ 0x8001, 0x4C03, { 9 } }, false);          // a thrown ball: not for late joiners
    m.server.spawn({ 0x8002, 0x4C01, { 4 } });
    m.run(0.3);
    ASSERT_EQ(early.spawns.size(), 3u);
    EXPECT_EQ(early.spawns[0x8000].desc, (std::vector<uint8_t>{ 1, 2, 3 }));
    m.server.despawn(0x8002);
    m.run(0.3);
    EXPECT_EQ(early.despawns, std::vector<uint16_t>{ 0x8002 });
    EXPECT_EQ(m.server.spawnCount(), 1u);

    Seen late;
    late.watch(m.addClient());
    m.run(0.5);
    ASSERT_EQ(m.clients[1]->status(), NetClient::Status::Connected);
    ASSERT_EQ(late.spawns.size(), 1u) << "the crate, not the old throw nor the removed one";
    EXPECT_TRUE(late.spawns.count(0x8000));
}

TEST(NetSession, BreaksAreSentOnceAndReplayedToLateJoiners) {
    Match m(1);
    Seen early;
    early.watch(*m.clients[0]);
    m.run(0.5);
    m.server.breakBorders(4, 99, { { 1, 2 }, { 3, 2 } });
    m.run(0.2);
    // The whole set again plus one new border: only the new one goes out.
    m.server.breakBorders(4, 99, { { 1, 2 }, { 2, 3 }, { 5, 6 } });
    m.run(0.2);
    EXPECT_EQ(early.breakMessages, 2u);
    const std::set<std::pair<uint16_t, uint16_t>> want{ { 1, 2 }, { 2, 3 }, { 5, 6 } };
    EXPECT_EQ(early.borders[4], want);
    // A big break is split over several messages.
    std::vector<std::pair<uint16_t, uint16_t>> many;
    many.reserve(2500);
    for (uint16_t i = 0; i < 2500; ++i) many.push_back({ i, static_cast<uint16_t>(i + 1) });
    m.server.breakBorders(9, 5, many);
    m.run(0.3);
    EXPECT_EQ(early.borders[9].size(), 2500u);

    Seen late;
    late.watch(m.addClient());
    m.run(0.5);
    EXPECT_EQ(late.borders[4], want);
    EXPECT_EQ(late.borders[9].size(), 2500u);
    // Forgotten (the breakable was rebuilt): the next joiner hears nothing of it.
    m.server.forgetBreaks(9);
    Seen later;
    later.watch(m.addClient());
    m.run(0.5);
    EXPECT_EQ(later.borders.count(9), 0u);
    EXPECT_EQ(later.borders[4], want);
}

TEST(NetSession, ClientsCantSpawnOrBreak) {
    Match m(1);
    m.run(0.5);
    // A client that said hello properly, then sends server-only messages.
    LoopbackTransport rogue(m.net);
    const PeerId toServer = rogue.connect("localhost", 5000);
    std::vector<NetEvent> ev;
    for (int i = 0; i < 5; ++i) { m.step(); rogue.poll(ev); }
    HelloMsg h{ kProtocolVersion, "khy", "Rogue", "" };
    rogue.send(toServer, Channel::Reliable, encode(MessageType::Hello, h));
    for (int i = 0; i < 5; ++i) { m.step(); rogue.poll(ev); }
    ASSERT_EQ(m.server.clientCount(), 2u);
    SpawnMsg sp{ 0x8000, 1, {} };
    BreakMsg br{ 1, 1, { { 1, 2 } } };
    for (int i = 0; i < 15; ++i) {
        rogue.send(toServer, Channel::Reliable, encode(MessageType::Spawn, sp));
        rogue.send(toServer, Channel::Reliable, encode(MessageType::Break, br));
        m.step();
        rogue.poll(ev);
    }
    EXPECT_GE(m.server.badPackets(), 20u);
    EXPECT_EQ(m.server.clientCount(), 1u) << "kicked for sending server-only messages";
    EXPECT_EQ(m.server.spawnCount(), 0u);
}

TEST(NetSession, TheGamesMoveCheckRefusesAndCorrects) {
    Match m(1);
    // "No going past x = 5" (a wall, in a real game: WorldMoveCheck).
    std::vector<double> dts;
    m.server.checkMove = [&](uint8_t, const NetPlayerState&, const NetPlayerState& to, double dt) {
        if (to.position.x >= 5.0f) return false;
        dts.push_back(dt); // between accepted states: one state interval
        return true;
    };
    glm::vec3 corrected(-1.0f);
    m.clients[0]->onCorrection = [&](const glm::vec3& p) { corrected = p; };
    m.run(0.5);
    NetPlayerState s;
    for (int i = 0; i <= 40; ++i) { // 6 m/s, well inside the speed limits
        s.position = glm::vec3(1.0f + 0.1f * static_cast<float>(i), 0, 0);
        m.clients[0]->setLocalState(s);
        m.step();
    }
    m.run(0.3);
    EXPECT_GE(m.server.refusedMoves(), 1u);
    EXPECT_GE(m.server.corrections(), 1u);
    EXPECT_LT(corrected.x, 5.0f);
    EXPECT_GT(corrected.x, 4.0f);
    ASSERT_FALSE(dts.empty());
    for (double dt : dts) EXPECT_NEAR(dt, 1.0 / 30.0, 0.02);
    const auto onHost = m.server.players(m.now);
    ASSERT_EQ(onHost.size(), 1u);
    EXPECT_LT(onHost[0].state.position.x, 5.0f);
}

// physics.setPosition on the server: a client shows the body there at once, not sliding across the gap between the
// two snapshots; a fast body (a rocket) that really flew the distance still slides.
TEST(NetSession, ABodyPutSomewhereElseJumpsThereAndAFastOneStillSlides) {
    Timeline<NetBodyState> put, rocket;
    NetBodyState a, b;
    a.position = glm::vec3(0.0f, 1.0f, 0.0f);
    b.position = glm::vec3(30.0f, 1.0f, 0.0f); // 30 m in one 50 ms snapshot gap, standing still
    put.push(1.0, a);
    put.push(1.05, b);
    EXPECT_NEAR(interpolate(put, 1.02, 0.1).position.x, 0.0f, 1e-4f) << "still the old place before the new snapshot";
    EXPECT_NEAR(interpolate(put, 1.05, 0.1).position.x, 30.0f, 1e-4f) << "then the new one, nothing in between";
    a.velocity = b.velocity = glm::vec3(600.0f, 0.0f, 0.0f); // flies the 30 m in the gap
    rocket.push(1.0, a);
    rocket.push(1.05, b);
    EXPECT_NEAR(interpolate(rocket, 1.025, 0.1).position.x, 15.0f, 0.01f) << "half way: it slides";
}

// G807 before/after: the bodies' bytes are counted on whichever path carries them, so a run with deltas off compares with one
// with deltas on ("bodies all" in the [lanes] line: deltas + the bodies inside snapshots), on the host and on the client.
TEST(NetSession, BodyBytesCountOnTheSnapshotPathAndTheDeltaLaneAlike) {
    auto bodyBytesPerSecond = [](bool deltas, size_t* clientBodies, size_t* snapshots) {
        NetConfig cfg;
        cfg.bodyDeltas = deltas;
        Match m(1, cfg);
        m.run(1.0);
        std::vector<NetBodyState> bodies(28);
        const size_t d0 = m.server.bodyDeltaBytes(), s0 = m.server.snapshotBodyBytes(), all0 = m.server.snapshotBytes();
        const size_t c0 = m.clients[0]->bodyDeltaBytes() + m.clients[0]->snapshotBodyBytes();
        const double start = m.now;
        for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 2.0, 1.0 / 60.0)) {
            for (size_t i = 0; i < bodies.size(); ++i) {
                bodies[i].id = static_cast<uint16_t>(10 + i);
                bodies[i].position = glm::vec3(static_cast<float>(i) + static_cast<float>(m.now), 1.0f, 0.0f);
            }
            m.server.setBodies(bodies);
            m.step();
        }
        const double seconds = m.now - start;
        if (deltas) EXPECT_EQ(m.server.snapshotBodyBytes(), s0) << "with deltas on, no bodies ride in the snapshots";
        else EXPECT_EQ(m.server.bodyDeltaBytes(), d0) << "with deltas off, nothing on the delta lane";
        *clientBodies = m.clients[0]->bodyDeltaBytes() + m.clients[0]->snapshotBodyBytes() - c0;
        *snapshots = m.server.snapshotBytes() - all0;
        return static_cast<double>(m.server.bodyDeltaBytes() - d0 + m.server.snapshotBodyBytes() - s0) / seconds;
    };
    size_t clientOff = 0, clientOn = 0, snapOff = 0, snapOn = 0;
    const double off = bodyBytesPerSecond(false, &clientOff, &snapOff);
    const double on = bodyBytesPerSecond(true, &clientOn, &snapOn);
    std::printf("[ lanes ] 28 moving bodies: snapshots %.0f B/s of bodies, deltas %.0f B/s\n", off, on);
    EXPECT_GT(off, 1000.0) << "28 moving bodies in the snapshots are counted";
    EXPECT_GT(on, 100.0);
    EXPECT_GT(clientOff, 0u) << "the client counts what it got too";
    EXPECT_GT(clientOn, 0u);
    EXPECT_GT(snapOff, snapOn) << "the snapshots without the bodies are smaller";
}

TEST(NetSession, BodiesAsDeltasAndEventBatchesReachAClientThroughLoss) {
    // The Kontact lanes (G807): bodies as deltas against the client's ack, a net tick's hits and dents in one reliable batch.
    NetConfig cfg;
    cfg.bodyDeltas = true;
    cfg.eventHz = 60;
    Match m(1, cfg);
    m.net.conditions = { 40.0f, 10.0f, 10.0f, 0.0f }; // 40 ms +-10, 10% loss
    std::vector<EventBatchMsg> got;
    m.clients[0]->onEventBatch = [&](const EventBatchMsg& b) { got.push_back(b); };
    m.run(1.0);
    ASSERT_EQ(m.clients[0]->status(), NetClient::Status::Connected);
    std::vector<NetBodyState> bodies(48);
    auto place = [&](double t) {
        for (size_t i = 0; i < bodies.size(); ++i) {
            bodies[i].id = static_cast<uint16_t>(10 + 2 * i);
            bodies[i].position = glm::vec3(static_cast<float>(i) + static_cast<float>(t), 1.0f, 0.0f); // 1 m/s along x
            bodies[i].rotation = glm::angleAxis(static_cast<float>(t), glm::vec3(0.0f, 1.0f, 0.0f));
        }
        m.server.setBodies(bodies);
    };
    const size_t bytes0 = m.server.bodyDeltaBytes();
    size_t hitsSent = 0;
    const double start = m.now;
    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 3.0, 1.0 / 60.0)) {
        place(m.now);
        for (int k = 0; k < 2; ++k) { // two hits a frame (a heap landing)
            NetHit h;
            h.body = static_cast<uint16_t>(10 + 2 * (hitsSent % 48));
            h.at = glm::vec3(0.1f, 0.2f, 0.3f);
            h.impulse = 5.0f + static_cast<float>(hitsSent % 7);
            m.server.batchHit(h);
            ++hitsSent;
        }
        if (hitsSent % 40 == 0) m.server.batchDent({ 12, glm::vec3(0.0f, 0.5f, 0.0f), 0.1f });
        m.step();
    }
    const double seconds = m.now - start;
    const size_t bytes = m.server.bodyDeltaBytes() - bytes0;
    m.run(1.0); // the last batches resent through the loss
    size_t hitsGot = 0, dentsGot = 0;
    for (const EventBatchMsg& b : got) {
        hitsGot += b.hits.size();
        dentsGot += b.dents.size();
    }
    std::printf("[ lanes ] 48 bodies as deltas: %.0f bytes/s (%.0f a snapshot at 30 Hz); %zu hits in %zu batches, %.0f bytes/s\n",
                static_cast<double>(bytes) / seconds, static_cast<double>(bytes) / (seconds * 30.0), hitsSent, m.server.eventBatches(),
                static_cast<double>(m.server.eventBatchBytes()) / seconds);
    EXPECT_EQ(hitsGot, hitsSent) << "every hit, once";
    EXPECT_EQ(dentsGot, hitsSent / 40);
    EXPECT_LE(m.server.eventBatches(), static_cast<size_t>(60.0 * seconds) + 2) << "one batch a net tick";
    EXPECT_LE(static_cast<double>(bytes) / (seconds * 30.0), 460.0) << "48 moving bodies in <= 450 bytes a snapshot (+ the message head)";
    EXPECT_EQ(m.clients[0]->bodyIds().size(), 48u);
    NetBodyState b;
    ASSERT_TRUE(m.clients[0]->body(14, m.now, b));
    EXPECT_NEAR(b.position.x, 2.0f + static_cast<float>(m.now - 1.0), 0.5f) << "where it was a few frames ago (it stopped moving a second ago)";
}
