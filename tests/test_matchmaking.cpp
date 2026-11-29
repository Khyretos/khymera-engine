// Matchmaking on the relay (khy/net/Matchmaking.h, khy/server/Matchmaker.h,
// ENG-F58) and rollback matches over real UDP (khy/net/RollbackOnline.h,
// ENG-F55): by address, by join code with a spectator, and by "find a match".
#include "khy/net/Matchmaking.h"
#include "khy/Steps.h"
#include "khy/net/Relay.h"

#if KHY_ENABLE_NET
#include "khy/net/RollbackOnline.h"
#include "khy/server/RelayService.h"
#endif

#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <functional>
#include <map>
#include <thread>
#include "TestOptional.h"

using namespace khy;
using namespace khy::net;

TEST(MatchDatagrams, RoundTripAndRefuseJunk) {
    relay::Queue q;
    q.game = "local.rollback_duel";
    q.mode = "ranked";
    q.ticket.fill(7);
    q.players = 2;
    q.rating = 1234;
    q.name = "Kees";
    q.hostCode = "K7MQ2P";
    const auto qd = relay::encode(q);
    EXPECT_GE(qd.size(), relay::kLookupSize) << "padded, like a Lookup: an answer is never bigger";
    const auto q2 = relay::decodeQueue(qd);
    KHY_ASSERT_HAS_VALUE(q2);
    EXPECT_EQ(q2->rating, 1234);
    EXPECT_EQ(q2->hostCode, "K7MQ2P");
    EXPECT_EQ(q2->name, "Kees");
    auto shortQ = qd;
    shortQ.resize(60);
    EXPECT_FALSE(relay::decodeQueue(shortQ)) << "unpadded";
    relay::Queue bad = q;
    bad.players = 9;
    EXPECT_FALSE(relay::decodeQueue(relay::encode(bad)));

    relay::Matched m;
    m.ticket.fill(1);
    m.match.fill(2);
    m.seat = 1;
    m.names = { "A", "B" };
    const auto m2 = relay::decodeMatched(relay::encode(m));
    KHY_ASSERT_HAS_VALUE(m2);
    EXPECT_EQ(m2->seat, 1);
    EXPECT_EQ(m2->names, (std::vector<std::string>{ "A", "B" }));
    m.seat = 2; // no such seat
    EXPECT_FALSE(relay::decodeMatched(relay::encode(m)));
    EXPECT_TRUE(relay::decodeLeave(relay::encode(relay::Leave{})));
    EXPECT_FALSE(relay::decodeQueued(relay::encode(relay::Leave{})));
}

#if KHY_ENABLE_NET

namespace {

using khy::server::RelayCore;

// A relay core and players on a fake network: a player's socket hands what
// it sends straight to the core, and the core's answers to the player.
struct FakeNet {
    RelayCore core;
    double now = 0;
    struct Socket : RawSocket {
        FakeNet* net = nullptr;
        std::string host;
        uint16_t port = 0;
        bool sendRaw(const std::string& h, uint16_t p, const std::vector<uint8_t>& d) override {
            (void)h;
            (void)p;
            net->core.receive(0, host, port, d.data(), d.size(), net->now);
            return true;
        }
    };
    std::map<std::pair<std::string, uint16_t>, std::function<void(const std::vector<uint8_t>&)>> to;
    FakeNet() {
        core.send = [this](size_t, const std::string& h, uint16_t p, const std::vector<uint8_t>& d) {
            auto it = to.find({ h, p });
            if (it != to.end()) it->second(d);
        };
    }
};

struct Player {
    FakeNet::Socket socket;
    MatchSearch search{ socket };
    Player(FakeNet& net, const std::string& host, uint16_t port) {
        socket.net = &net;
        socket.host = host;
        socket.port = port;
        net.to[{ host, port }] = [this](const std::vector<uint8_t>& d) { search.onDatagram("relay", kDefaultRelayPort, d); };
    }
    void start(const std::string& name, int rating, const std::string& mode = "casual", int players = 2) {
        MatchRequest r;
        r.relay = "relay";
        r.game = "test.game";
        r.mode = mode;
        r.players = players;
        r.rating = rating;
        r.name = name;
        std::string error;
        ASSERT_TRUE(search.start(r, socket.net->now, &error)) << error;
    }
};

void run(FakeNet& net, const std::vector<Player*>& players, double seconds) {
    for ([[maybe_unused]] const double t : khy::stepsBelow<double>(0, seconds, 0.1)) {
        net.now += 0.1;
        net.core.update(net.now);
        for (Player* p : players) p->search.update(net.now);
    }
}

} // namespace

TEST(Matchmaker, PairsCloseRatingsFirstAndTheHostsCodeReachesTheOthers) {
    FakeNet net;
    Player a(net, "198.51.100.1", 5000), b(net, "198.51.100.2", 5000), c(net, "198.51.100.3", 5000);
    a.start("A", 1000);
    run(net, { &a }, 0.3);
    c.start("C", 1900); // far from A
    b.start("B", 1050); // close to A
    run(net, { &a, &b, &c }, 0.3);
    ASSERT_EQ(a.search.state(), MatchSearch::State::Matched);
    ASSERT_EQ(b.search.state(), MatchSearch::State::Matched);
    EXPECT_EQ(c.search.state(), MatchSearch::State::Searching) << "1900 is too far from both, for now";
    EXPECT_EQ(a.search.seat(), 0) << "the one who waited longest hosts";
    EXPECT_EQ(b.search.seat(), 1);
    EXPECT_EQ(b.search.names(), (std::vector<std::string>{ "A", "B" }));

    a.search.setHostCode("K7M-Q2P");
    run(net, { &a, &b, &c }, 1.5);
    ASSERT_EQ(b.search.state(), MatchSearch::State::Ready);
    EXPECT_EQ(b.search.hostCode(), "K7MQ2P");
    EXPECT_EQ(b.search.joinText(), "K7M-Q2P@relay");
    EXPECT_EQ(net.core.matchmaker().matchesMade(), 1u);
}

TEST(Matchmaker, TheWindowWidensSoNobodyWaitsForever) {
    FakeNet net;
    Player a(net, "198.51.100.1", 5000), b(net, "198.51.100.2", 5000);
    a.start("A", 1000);
    b.start("B", 1600); // 600 apart: 100 + 50/s, so after about 10 s
    run(net, { &a, &b }, 5.0);
    EXPECT_EQ(a.search.state(), MatchSearch::State::Searching);
    EXPECT_EQ(a.search.searching(), 2);
    run(net, { &a, &b }, 7.0);
    EXPECT_EQ(a.search.state(), MatchSearch::State::Matched);
    EXPECT_EQ(b.search.state(), MatchSearch::State::Matched);
}

TEST(Matchmaker, ModesSizesAndGamesStayApart) {
    FakeNet net;
    Player a(net, "198.51.100.1", 5000), b(net, "198.51.100.2", 5000), c(net, "198.51.100.3", 5000), d(net, "198.51.100.4", 5000);
    a.start("A", 1000, "ranked");
    b.start("B", 1000, "casual");
    c.start("C", 1000, "ranked", 4);
    run(net, { &a, &b, &c }, 1.0);
    EXPECT_EQ(a.search.state(), MatchSearch::State::Searching);
    EXPECT_EQ(b.search.state(), MatchSearch::State::Searching);
    EXPECT_EQ(c.search.state(), MatchSearch::State::Searching);
    d.start("D", 1000, "ranked");
    run(net, { &a, &b, &c, &d }, 0.5);
    EXPECT_EQ(a.search.state(), MatchSearch::State::Matched);
    EXPECT_EQ(d.search.state(), MatchSearch::State::Matched);
    EXPECT_EQ(c.search.state(), MatchSearch::State::Searching);
}

TEST(Matchmaker, AHostWhoNeverHostsOrLeavesSendsTheOthersBackToTheQueue) {
    FakeNet net;
    Player a(net, "198.51.100.1", 5000), b(net, "198.51.100.2", 5000), c(net, "198.51.100.3", 5000);
    a.start("A", 1000);
    run(net, { &a }, 0.2);
    b.start("B", 1000);
    run(net, { &a, &b }, 0.3);
    ASSERT_EQ(b.search.state(), MatchSearch::State::Matched);
    a.search.cancel(); // the host gives up before it has a code
    run(net, { &b }, 1.5);
    EXPECT_EQ(b.search.state(), MatchSearch::State::Searching) << "back in the queue";
    c.start("C", 1000);
    run(net, { &b, &c }, 1.5);
    ASSERT_EQ(b.search.state(), MatchSearch::State::Matched);
    EXPECT_EQ(b.search.seat(), 0) << "B waited longest, so B hosts now";
    // B never reports a code: after hostTimeout C is queued again
    run(net, { &c }, 20.0);
    EXPECT_EQ(c.search.state(), MatchSearch::State::Searching);
}

TEST(Matchmaker, TicketsBelongToTheirAddressAndAreCapped) {
    FakeNet net;
    Player a(net, "198.51.100.1", 5000);
    a.start("A", 1000);
    run(net, { &a }, 0.3);
    // somebody else replays A's ticket from another address, and cancels it
    relay::Queue q;
    q.game = "test.game";
    q.mode = "casual";
    q.players = 2;
    q.name = "evil";
    net.core.matchmaker().onLeave("203.0.113.9", 6000, relay::Leave{}, net.now);
    EXPECT_EQ(net.core.matchmaker().searching(), 1u);
    // one address can't flood the queue
    for (int i = 0; i < 30; ++i) {
        q.ticket.fill(static_cast<uint8_t>(i + 10));
        net.core.matchmaker().onQueue("203.0.113.9", 6000, q, net.now + i);
    }
    EXPECT_LE(net.core.matchmaker().searching(), 1u + net.core.matchmaker().settings().ticketsPerAddress);
    // silent tickets are forgotten
    run(net, {}, 8.5);
    EXPECT_EQ(net.core.matchmaker().searching(), 0u);
}

TEST(Matchmaker, NoAnswerFailsTheSearch) {
    struct Void : RawSocket {
        bool sendRaw(const std::string&, uint16_t, const std::vector<uint8_t>&) override { return true; }
    } socket;
    MatchSearch s(socket);
    MatchRequest r;
    r.relay = "nowhere.example";
    r.game = "g";
    ASSERT_TRUE(s.start(r, 0.0));
    for (const double t : khy::stepsBelow<double>(0, 6.0, 0.5)) s.update(t);
    EXPECT_EQ(s.state(), MatchSearch::State::Failed);
    EXPECT_NE(s.error().find("no answer"), std::string::npos) << s.error();
    MatchRequest none;
    none.game = "g";
    std::string error;
    EXPECT_FALSE(s.start(none, 0.0, &error));
    EXPECT_NE(error.find("relay"), std::string::npos);
}

// ---------------------------------------------------------------- over this machine's UDP

namespace {

struct Counter {
    struct State {
        int32_t sum[2] = { 0, 0 };
        uint32_t mix = 1;
        int32_t frame = 0;
    } s;
    RollbackGame game() {
        RollbackGame g;
        g.save = [this] {
            Bytes b(sizeof s);
            std::memcpy(b.data(), &s, sizeof s);
            return b;
        };
        g.load = [this](const Bytes& b) { std::memcpy(&s, b.data(), sizeof s); };
        g.advance = [this](const std::vector<Bytes>& in) {
            for (size_t p = 0; p < 2; ++p) {
                s.sum[p] += static_cast<int8_t>(in[p][0]);
                s.mix = s.mix * 2654435761u + static_cast<uint8_t>(in[p][0]) + static_cast<uint32_t>(p);
            }
            ++s.frame;
        };
        return g;
    }
};

Bytes press(int seat, int frame) { return { static_cast<uint8_t>(static_cast<int8_t>(((frame / 3 + seat * 5) % 7) - 3)) }; }

RollbackOnlineConfig onlineConfig(uint16_t firstPort, const std::string& relay = {}) {
    RollbackOnlineConfig c;
    c.link.rollback.players = 2;
    c.link.rollback.inputSize = 1;
    c.link.game = "test.counter";
    c.relay = relay;
    c.firstPort = firstPort;
    return c;
}

struct Peer {
    Counter game;
    RollbackOnline online;
    explicit Peer(const RollbackOnlineConfig& c) : online(game.game(), c) {}
};

struct Clock {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    double t() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }
};

// Every few ms: the relay, then each peer: update, and one tick while it is below `frames`.
bool pump(khy::server::RelayService* relay, const std::vector<Peer*>& peers, int frames, const std::function<bool()>& done, double seconds) {
    Clock clock;
    while (clock.t() < seconds) {
        const double now = clock.t();
        if (relay) relay->update(now);
        for (Peer* p : peers) {
            p->online.update(now);
            RollbackLink* l = p->online.link();
            if (!l) continue;
            if (l->phase() == RollbackLink::Phase::Playing) {
                if (l->frame() < frames) l->tick(press(l->seat(), l->frame()));
                else l->hold();
            } else if (l->phase() == RollbackLink::Phase::Spectating) {
                l->tick({});
            }
        }
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
    return false;
}

bool same(const Counter& a, const Counter& b) { return std::memcmp(&a.s, &b.s, sizeof a.s) == 0; }

} // namespace

TEST(RollbackOnline, TwoPlayersByAddressOverUdp) {
    Peer host(onlineConfig(39400)), guest(onlineConfig(39400));
    std::string error;
    ASSERT_TRUE(host.online.host("Host", &error)) << error;
    ASSERT_TRUE(guest.online.join("127.0.0.1:" + std::to_string(host.online.port()), "Guest", false, &error)) << error;
    const int frames = 240;
    ASSERT_TRUE(pump(nullptr, { &host, &guest }, frames,
                     [&] { return host.game.s.frame == frames && guest.game.s.frame == frames && same(host.game, guest.game); }, 20.0))
        << host.online.status() << " / " << guest.online.status();
    EXPECT_EQ(guest.online.link()->names()[0], "Host");
}

TEST(RollbackOnline, ByJoinCodeWithASpectatorAndByFindAMatch) {
    const uint16_t relayPort = 39570;
    khy::server::RelayService relay;
    std::string error;
    ASSERT_TRUE(relay.start(relayPort, 4, &error)) << error;
    const std::string relayAddr = "127.0.0.1:" + std::to_string(relayPort);

    {
        Peer host(onlineConfig(39600, relayAddr)), guest(onlineConfig(39600, relayAddr)), watcher(onlineConfig(39600, relayAddr));
        ASSERT_TRUE(host.online.host("Host", &error)) << error;
        ASSERT_TRUE(pump(&relay, { &host }, 0, [&] { return !host.online.joinCode().empty(); }, 5.0)) << "no join code: " << host.online.status();
        const std::string code = host.online.joinCode();
        ASSERT_TRUE(guest.online.join(code, "Guest", false, &error)) << error;
        ASSERT_TRUE(watcher.online.join(code, "Watcher", true, &error)) << error;
        const int frames = 240;
        ASSERT_TRUE(pump(&relay, { &host, &guest, &watcher }, frames,
                         [&] { return host.game.s.frame == frames && guest.game.s.frame == frames && watcher.game.s.frame >= frames - 8; }, 30.0))
            << host.online.status() << " / " << guest.online.status() << " / " << watcher.online.status();
        EXPECT_TRUE(same(host.game, guest.game));
        EXPECT_EQ(watcher.online.link()->phase(), RollbackLink::Phase::Spectating);
        EXPECT_EQ(host.online.link()->spectators(), 1);
    }

    {
        Peer a(onlineConfig(39700, relayAddr)), b(onlineConfig(39700, relayAddr));
        ASSERT_TRUE(a.online.findMatch("A", 1000, &error)) << error;
        ASSERT_TRUE(b.online.findMatch("B", 1100, &error)) << error;
        const int frames = 240;
        ASSERT_TRUE(pump(&relay, { &a, &b }, frames, [&] { return a.game.s.frame == frames && b.game.s.frame == frames && same(a.game, b.game); }, 30.0))
            << a.online.status() << " / " << b.online.status();
        EXPECT_FALSE(a.online.searching()) << "the matchmaker is let go once the match runs";
        EXPECT_NE(a.online.link()->seat(), b.online.link()->seat());
        EXPECT_EQ(relay.core()->matchmaker().matchesMade(), 1u);
    }
}

#endif
