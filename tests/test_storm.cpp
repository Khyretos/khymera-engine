// Row 80: the network storm test's pure logic (khy/net/Storm.h): what a bot
// does, the tick meter, junk datagrams and report lines, plus a handful of
// bots on a real DedicatedServer over the loopback network.

#include "TestEnv.h"
#include "khy/Steps.h"
#include "khy/net/Storm.h"
#if KHY_ENABLE_NET
#include "khy/net/NetSession.h"
#include "khy/net/SecureTransport.h"
#include "khy/net/Transport.h"
#include "khy/server/DedicatedServer.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace khy::net;

TEST(Storm, ABotIsTheSameEveryRunAndMovesAsFastAsItSays) {
    StormBotSettings s;
    s.extraBytes = 12;
    const double dt = 1.0 / 60.0;
    float fastest = 0.0f;
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        NetPlayerState before = stormBotState(seed, 0.0, s);
        for (int i = 1; i <= 60 * 120; ++i) { // two minutes each
            const double t = i * dt;
            const NetPlayerState now = stormBotState(seed, t, s);
            const NetPlayerState again = stormBotState(seed, t, s);
            ASSERT_EQ(now.position, again.position);
            ASSERT_EQ(now.extra, again.extra);
            ASSERT_EQ(now.extra.size(), 12u);
            ASSERT_GE(now.position.y, 0.0f);
            const glm::vec3 d = now.position - before.position;
            const float horizontal = std::sqrt(d.x * d.x + d.z * d.z) / static_cast<float>(dt);
            fastest = std::max(fastest, horizontal);
            // The server's check: 15 m/s across, 12 up; bots stay at run pace.
            ASSERT_LE(horizontal, s.runSpeed + 0.01f) << "seed " << seed << " at " << t;
            ASSERT_LE(d.y / static_cast<float>(dt), s.jumpSpeed + 0.01f);
            ASSERT_LE(glm::length(glm::vec2(now.position.x, now.position.z)), s.areaRadius + 0.01f);
            before = now;
        }
    }
    EXPECT_GT(fastest, s.walkSpeed); // somebody ran
}

TEST(Storm, BotsWalkRunJumpStandAndEmote) {
    std::set<uint8_t> states;
    bool jumped = false;
    for (uint32_t seed = 1; seed <= 20; ++seed)
        for (int i = 0; i < 600; ++i) {
            const NetPlayerState p = stormBotState(seed, i * 0.1);
            states.insert(p.state);
            if (p.flags & kStormJumped) {
                jumped = true;
                EXPECT_EQ(p.state, static_cast<uint8_t>(StormAnim::Jump));
            }
        }
    EXPECT_TRUE(jumped);
    for (StormAnim a : { StormAnim::Idle, StormAnim::Walk, StormAnim::Run, StormAnim::Jump, StormAnim::Emote })
        EXPECT_TRUE(states.count(static_cast<uint8_t>(a))) << "never played state " << int(a);
}

TEST(Storm, TheTickMeterSumsUpAWindowAgainstItsBudget) {
    TickMeter m(1000.0 / 60.0);
    for (int i = 100; i >= 1; --i) m.add(static_cast<double>(i));
    const TickMeter::Summary s = m.take();
    EXPECT_EQ(s.ticks, 100u);
    EXPECT_DOUBLE_EQ(s.averageMs, 50.5);
    EXPECT_DOUBLE_EQ(s.p50Ms, 50.0);
    EXPECT_DOUBLE_EQ(s.p99Ms, 99.0);
    EXPECT_DOUBLE_EQ(s.maxMs, 100.0);
    EXPECT_EQ(s.overBudget, 84u); // 17..100 ms
    EXPECT_EQ(m.take().ticks, 0u); // a new window
}

TEST(Storm, JunkHitsEveryFirstByteAndStaysInOneDatagram) {
    std::set<uint8_t> first;
    for (uint32_t n = 0; n < 8 * 256; ++n) {
        const std::vector<uint8_t> g = stormGarbage(7, n, 1, 5000);
        ASSERT_GE(g.size(), 1u);
        ASSERT_LE(g.size(), 1400u);
        if (n % 8 == 0) {
            for (uint8_t b : g) ASSERT_EQ(b, 0);
        } else if (n % 8 > 1) {
            first.insert(g[0]);
        }
    }
    EXPECT_EQ(first.size(), 256u);
    EXPECT_EQ(stormGarbage(7, 42), stormGarbage(7, 42));
}

TEST(Storm, ReportLinesAreJsonWithNoAddresses) {
    StormBotWindow w;
    w.bots = 10;
    w.connected = 5;
    w.seconds = 2.0;
    w.bytesUp = 1000;
    w.bytesDown = 20000;
    const std::string j = stormBotJson("rung \"1k\"", 12.0, w);
    EXPECT_EQ(j.front(), '{');
    EXPECT_EQ(j.back(), '}');
    EXPECT_NE(j.find("\"label\":\"rung \\\"1k\\\"\""), std::string::npos);
    EXPECT_NE(j.find("\"upBytesPerPlayerPerSec\":100.0"), std::string::npos);
    EXPECT_NE(j.find("\"downBytesPerPlayerPerSec\":2000.0"), std::string::npos);
    StormServerWindow sw;
    sw.players = 254;
    TickMeter m(16.67);
    m.add(20.0);
    sw.ticks = m.take();
    const std::string sj = stormServerJson("x", 1.0, sw);
    EXPECT_NE(sj.find("\"overBudget\":1"), std::string::npos);
    EXPECT_NE(stormServerText(sw).find("254 players"), std::string::npos);
}

#if KHY_ENABLE_NET
namespace {

// Twelve bots for 30 s on a real DedicatedServer over the loopback network: in, never corrected, all shown each other.
void runBots(khy::server::ServerConfig c, const char* dirName) {
    using namespace khy::server;
    const auto dir = khy_test::tempRoot() / dirName;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    c.port = 6100;
    c.maxPlayers = 12;
    c.saveDir = dir.string();
    c.backups = 0;
    LoopbackNetwork net;
    LoopbackTransport serverT{ net };
    DedicatedServer server(c, serverT);
    std::vector<std::string> errors;
    ASSERT_TRUE(server.start(errors)) << (errors.empty() ? "" : errors.front());

    constexpr int kBots = 12;
    StormBotSettings s;
    s.extraBytes = 8;
    std::vector<std::unique_ptr<LoopbackTransport>> sockets;
    std::vector<std::unique_ptr<SecureTransport>> secure;
    std::vector<std::unique_ptr<NetClient>> bots;
    std::vector<double> joined(kBots, -1.0);
    for (int i = 0; i < kBots; ++i) {
        sockets.push_back(std::make_unique<LoopbackTransport>(net));
        secure.push_back(std::make_unique<SecureTransport>(*sockets.back()));
        bots.push_back(std::make_unique<NetClient>(*secure.back()));
        ASSERT_TRUE(bots.back()->connect("localhost", c.port, "bot" + std::to_string(i), ""));
    }
    double now = 0.0;
    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, 30.0, 1.0 / 60.0)) {
        now += 1.0 / 60.0;
        net.advance(1.0 / 60.0);
        server.update(now);
        for (int i = 0; i < kBots; ++i) {
            NetClient& b = *bots[size_t(i)];
            if (b.status() == NetClient::Status::Connected) {
                if (joined[size_t(i)] < 0) joined[size_t(i)] = now;
                NetPlayerState st = stormBotState(static_cast<uint32_t>(i + 1), now - joined[size_t(i)], s);
                if (now == joined[size_t(i)]) st.flags |= kPlayerTeleported;
                b.setLocalState(st);
            }
            b.update(now);
        }
    }
    ASSERT_NE(server.game(), nullptr);
    EXPECT_EQ(server.game()->clientCount(), static_cast<size_t>(kBots));
    EXPECT_EQ(server.game()->corrections(), 0u);
    EXPECT_EQ(server.game()->badPackets(), 0u);
    for (int i = 0; i < kBots; ++i) {
        EXPECT_EQ(bots[static_cast<size_t>(i)]->status(), NetClient::Status::Connected) << i;
        EXPECT_EQ(bots[static_cast<size_t>(i)]->players(now).size(), static_cast<size_t>(kBots - 1)) << i;
    }
    server.stop();
}

} // namespace

TEST(Storm, BotsOnARealServerAreNeverCorrectedAndSeeEachOther) {
    runBots({}, "khy_storm_test_server");
}

// Row 81's savers from the server's settings (the storm test's --interest and --deltas): with a radius wider than the bots'
// area and players as deltas, the same twelve bots still see everyone.
TEST(Storm, RowEightyOneSaversFromServerSettingsKeepEveryoneInSight) {
    khy::server::ServerConfig c;
    std::vector<std::string> errors;
    EXPECT_TRUE(c.applyArgs({ "--interest-radius", "1000", "--player-deltas" }, errors));
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(c.interestRadius, 1000);
    EXPECT_TRUE(c.playerDeltas);
    khy::server::ServerConfig file;
    EXPECT_TRUE(file.loadJson(R"({"interestRadius":250,"playerDeltas":true})", errors));
    EXPECT_EQ(file.interestRadius, 250);
    EXPECT_TRUE(file.playerDeltas);
    EXPECT_FALSE(c.applyArgs({ "--interest-radius", "20000" }, errors));
    runBots(c, "khy_storm_test_server_81");
}
#endif
