// WebSocket transport (browser players, cross-play): the RFC 6455 pieces,
// then real sockets on 127.0.0.1, then a game session with a PC player
// on ENet and a browser-style player on WebSocket in the same match.

#include "khy/net/NetSession.h"
#include "khy/net/WebSocketTransport.h"
#if KHY_ENABLE_NET
#include "khy/net/EnetTransport.h"
#endif

#include <gtest/gtest.h>

#if KHY_ENABLE_NET && !defined(_WIN32)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <thread>

using namespace khy::net;

namespace {

std::string hex(const std::array<uint8_t, 20>& d) {
    static const char* digits = "0123456789abcdef";
    std::string s;
    for (uint8_t b : d) {
        s += digits[b >> 4];
        s += digits[b & 15];
    }
    return s;
}

std::vector<uint8_t> bytes(std::initializer_list<int> list) {
    std::vector<uint8_t> v;
    for (int b : list) v.push_back(static_cast<uint8_t>(b));
    return v;
}

} // namespace

TEST(WebSocketRfc, Sha1MatchesTheStandardsVectors) {
    EXPECT_EQ(hex(ws::sha1("abc", 3)), "a9993e364706816aba3e25717850c26c9cd0d89d");
    EXPECT_EQ(hex(ws::sha1("", 0)), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    const std::string two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"; // 448 bits: padding spills into a second block
    EXPECT_EQ(hex(ws::sha1(two.data(), two.size())), "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
}

TEST(WebSocketRfc, AcceptKeyIsTheRfcExample) {
    EXPECT_EQ(ws::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="); // RFC 6455 section 1.3
    const uint8_t f[] = { 'f', 'o', 'o', 'b' };
    EXPECT_EQ(ws::base64(f, 1), "Zg==");
    EXPECT_EQ(ws::base64(f, 2), "Zm8=");
    EXPECT_EQ(ws::base64(f, 3), "Zm9v");
    EXPECT_EQ(ws::base64(f, 4), "Zm9vYg==");
}

TEST(WebSocketRfc, FramesAreTheRfcExamples) {
    const uint8_t hello[] = { 'H', 'e', 'l', 'l', 'o' };
    std::vector<uint8_t> out;
    ws::encodeFrame(out, ws::Opcode::Text, hello, 5, false);
    EXPECT_EQ(out, bytes({ 0x81, 0x05, 0x48, 0x65, 0x6c, 0x6c, 0x6f })); // RFC 6455 5.7, unmasked
    out.clear();
    ws::encodeFrame(out, ws::Opcode::Text, hello, 5, true, 0x37fa213d);
    EXPECT_EQ(out, bytes({ 0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58 })); // masked

    // The server's reader takes the masked one, fed a byte at a time.
    ws::FrameReader server(true, 1 << 20);
    std::vector<ws::Message> got;
    for (uint8_t b : out) ASSERT_TRUE(server.feed(&b, 1, got));
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].op, ws::Opcode::Text);
    EXPECT_EQ(std::string(got[0].payload.begin(), got[0].payload.end()), "Hello");

    // A fragmented "Hello" with a ping in the middle (RFC 5.4 and 5.5).
    ws::FrameReader client(false, 1 << 20);
    got.clear();
    const auto frag = bytes({ 0x01, 0x03, 'H', 'e', 'l', 0x89, 0x00, 0x80, 0x02, 'l', 'o' });
    ASSERT_TRUE(client.feed(frag.data(), frag.size(), got));
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0].op, ws::Opcode::Ping);
    EXPECT_EQ(got[1].op, ws::Opcode::Text);
    EXPECT_EQ(std::string(got[1].payload.begin(), got[1].payload.end()), "Hello");
}

TEST(WebSocketRfc, EveryLengthEncodingRoundTrips) {
    for (size_t size : { size_t(0), size_t(1), size_t(125), size_t(126), size_t(65535), size_t(65536), size_t(200000) }) {
        std::vector<uint8_t> payload(size);
        for (size_t i = 0; i < size; ++i) payload[i] = static_cast<uint8_t>(i * 7);
        for (bool mask : { false, true }) {
            std::vector<uint8_t> wire;
            ws::encodeFrame(wire, ws::Opcode::Binary, payload.data(), payload.size(), mask, 0xa1b2c3d4);
            ws::FrameReader r(mask, 1 << 20);
            std::vector<ws::Message> got;
            // Two slices cut inside the header.
            const size_t cut = std::min<size_t>(3, wire.size());
            ASSERT_TRUE(r.feed(wire.data(), cut, got));
            ASSERT_TRUE(r.feed(wire.data() + cut, wire.size() - cut, got));
            ASSERT_EQ(got.size(), 1u) << size;
            EXPECT_EQ(got[0].payload, payload) << size << " mask " << mask;
        }
    }
}

TEST(WebSocketRfc, BrokenFramesAreRefused) {
    std::string why;
    std::vector<ws::Message> got;
    const uint8_t hi[] = { 'h', 'i' };
    std::vector<uint8_t> unmasked;
    ws::encodeFrame(unmasked, ws::Opcode::Binary, hi, 2, false);
    ws::FrameReader server(true, 1024);
    EXPECT_FALSE(server.feed(unmasked.data(), unmasked.size(), got, &why)); // clients must mask
    EXPECT_NE(why.find("mask"), std::string::npos);

    ws::FrameReader small(false, 100);
    std::vector<uint8_t> big;
    std::vector<uint8_t> payload(101);
    ws::encodeFrame(big, ws::Opcode::Binary, payload.data(), payload.size(), false);
    EXPECT_FALSE(small.feed(big.data(), big.size(), got)); // over the limit

    ws::FrameReader reserved(false, 1024);
    const auto rsv = bytes({ 0xC2, 0x00 });
    EXPECT_FALSE(reserved.feed(rsv.data(), rsv.size(), got));

    ws::FrameReader control(false, 1024);
    const auto fragPing = bytes({ 0x09, 0x00 }); // a ping without FIN
    EXPECT_FALSE(control.feed(fragPing.data(), fragPing.size(), got));

    ws::FrameReader orphan(false, 1024);
    const auto cont = bytes({ 0x80, 0x00 }); // continues nothing
    EXPECT_FALSE(orphan.feed(cont.data(), cont.size(), got));
}

TEST(WebSocketRfc, HeadersAndAddresses) {
    const std::string head = "GET / HTTP/1.1\r\nHost: x\r\nupgrade:  WebSocket \r\nConnection: keep-alive, Upgrade\r\n";
    EXPECT_EQ(ws::headerValue(head, "Upgrade"), "WebSocket");
    EXPECT_TRUE(ws::headerHasToken(ws::headerValue(head, "connection"), "upgrade"));
    EXPECT_EQ(ws::headerValue(head, "Missing"), "");
    EXPECT_TRUE(ws::isUrl("ws://a"));
    EXPECT_TRUE(ws::isUrl("WSS://a/b"));
    EXPECT_FALSE(ws::isUrl("192.168.1.2"));
    EXPECT_EQ(ws::urlFor("192.168.1.2", 27960, false), "ws://192.168.1.2:27960/");
    EXPECT_EQ(ws::urlFor("game.example", 443, true), "wss://game.example:443/");
    EXPECT_EQ(ws::urlFor("::1", 27960, false), "ws://[::1]:27960/");
    EXPECT_EQ(ws::urlFor("wss://play.example/kk", 1, false), "wss://play.example/kk");
}

#if KHY_ENABLE_NET

namespace {

using Clock = std::chrono::steady_clock;
double now() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

// Polls the transports until `done` or ten seconds pass.
template <class Done>
bool pump(std::initializer_list<ITransport*> ts, std::vector<std::vector<NetEvent>>& events, Done done) {
    events.resize(ts.size());
    // Ten seconds by the clock, not a number of rounds: Windows takes over two seconds to say that nobody listens on a port.
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < until) {
        size_t k = 0;
        for (ITransport* t : ts) t->poll(events[k++]);
        if (done()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

size_t count(const std::vector<NetEvent>& es, NetEvent::Type type) {
    return static_cast<size_t>(std::count_if(es.begin(), es.end(), [type](const NetEvent& e) { return e.type == type; }));
}

} // namespace

TEST(WebSocketTransport, ConnectsSendsBothChannelsAndHangsUp) {
    WebSocketTransport host, client;
    std::string err;
    ASSERT_TRUE(host.host(0, 4, &err)) << err;
    ASSERT_NE(host.port(), 0);
    const PeerId server = client.connect("127.0.0.1", host.port(), &err);
    ASSERT_NE(server, kNoPeer) << err;
    std::vector<std::vector<NetEvent>> ev;
    ASSERT_TRUE(pump({ &host, &client }, ev, [&] { return count(ev[0], NetEvent::Type::Connected) == 1 && count(ev[1], NetEvent::Type::Connected) == 1; }));
    const PeerId joiner = ev[0][0].peer;
    EXPECT_EQ(host.address(joiner), "127.0.0.1");

    const std::vector<uint8_t> a = { 1, 2, 3 }, b(3000, 9);
    client.send(server, Channel::Reliable, a);
    client.send(server, Channel::Unreliable, b);
    host.send(joiner, Channel::Reliable, b);
    ev.assign(2, {});
    ASSERT_TRUE(pump({ &host, &client }, ev, [&] { return count(ev[0], NetEvent::Type::Received) == 2 && count(ev[1], NetEvent::Type::Received) == 1; }));
    EXPECT_EQ(ev[0][0].channel, Channel::Reliable);
    EXPECT_EQ(ev[0][0].data, a);
    EXPECT_EQ(ev[0][1].channel, Channel::Unreliable);
    EXPECT_EQ(ev[0][1].data, b);
    EXPECT_EQ(ev[1][0].data, b);
    EXPECT_GT(host.stats(joiner).bytesReceived, 3000u);

    // Pings measure the round trip.
    ev.assign(2, {});
    pump({ &host, &client }, ev, [&] { return client.stats(server).rttMs > 0.0f; });
    EXPECT_GT(client.stats(server).rttMs, 0.0f);
    EXPECT_LT(client.stats(server).rttMs, 500.0f);

    client.disconnect(server);
    ev.assign(2, {});
    ASSERT_TRUE(pump({ &host, &client }, ev, [&] { return count(ev[0], NetEvent::Type::Disconnected) == 1; }));
    EXPECT_EQ(ev[0].back().peer, joiner);
    EXPECT_EQ(count(ev[1], NetEvent::Type::Disconnected), 0u) << "hanging up yourself isn't news";
}

TEST(WebSocketTransport, NobodyListeningEndsInADisconnect) {
    WebSocketTransport probe, client;
    std::string err;
    ASSERT_TRUE(probe.host(0, 1, &err)) << err;
    const uint16_t port = probe.port();
    probe.close(); // the port is free again: nobody answers there
    const PeerId p = client.connect("127.0.0.1", port, &err);
    if (p == kNoPeer) SUCCEED() << "refused at once: " << err;
    else {
        std::vector<std::vector<NetEvent>> ev;
        ASSERT_TRUE(pump({ &client }, ev, [&] { return count(ev[0], NetEvent::Type::Disconnected) == 1; }));
        EXPECT_EQ(count(ev[0], NetEvent::Type::Connected), 0u);
    }
}

TEST(WebSocketTransport, AFullHostTurnsTheNextPlayerAway) {
    WebSocketTransport host;
    std::string err;
    ASSERT_TRUE(host.host(0, 1, &err)) << err;
    WebSocketTransport first, second;
    const PeerId a = first.connect("127.0.0.1", host.port(), &err);
    ASSERT_NE(a, kNoPeer) << err;
    std::vector<std::vector<NetEvent>> ev;
    ASSERT_TRUE(pump({ &host, &first }, ev, [&] { return count(ev[1], NetEvent::Type::Connected) == 1; }));
    second.connect("127.0.0.1", host.port(), &err);
    ev.assign(3, {});
    ASSERT_TRUE(pump({ &host, &first, &second }, ev, [&] { return count(ev[2], NetEvent::Type::Disconnected) == 1; }));
    EXPECT_EQ(count(ev[2], NetEvent::Type::Connected), 0u) << "one seat, taken";
    EXPECT_EQ(count(ev[0], NetEvent::Type::Connected), 0u);
}

#if !defined(_WIN32)
// A raw TCP client, as a web proxy (Caddy) or a browser would talk.
TEST(WebSocketTransport, AWebProxysForwardedAddressNamesThePlayerAndPlainHttpIsRefused) {
    WebSocketTransport host;
    std::string err;
    ASSERT_TRUE(host.host(0, 4, &err)) << err;
    auto rawRequest = [&](const std::string& request) {
        const int s = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(host.port());
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        EXPECT_EQ(::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
        EXPECT_EQ(::send(s, request.data(), request.size(), 0), static_cast<ssize_t>(request.size()));
        return s;
    };
    const int proxied = rawRequest("GET /kk HTTP/1.1\r\nHost: play.example.org\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                   "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                                   "X-Forwarded-For: 8.8.8.8, 203.0.113.7 \r\n\r\n"); // the player sent "8.8.8.8" itself; the proxy added what it saw
    std::vector<std::vector<NetEvent>> ev;
    ASSERT_TRUE(pump({ &host }, ev, [&] { return count(ev[0], NetEvent::Type::Connected) == 1; }));
    EXPECT_EQ(host.address(ev[0][0].peer), "203.0.113.7");
    char reply[512] = {};
    ASSERT_GT(::recv(proxied, reply, sizeof reply - 1, 0), 0);
    EXPECT_NE(std::string(reply).find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="), std::string::npos);
    ::close(proxied);
    // G1043: a last entry that is no address (any text a player likes) never becomes theirs; an IPv6 one does.
    for (const auto& [sent, shown] : { std::pair<std::string, std::string>{ "203.0.113.7, <not an address>", "127.0.0.1" }, { "8.8.8.8, 2001:db8::7", "2001:db8::7" } }) {
        const int s = rawRequest("GET /kk HTTP/1.1\r\nHost: play.example.org\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                 "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\nX-Forwarded-For: " + sent + "\r\n\r\n");
        std::vector<std::vector<NetEvent>> more;
        ASSERT_TRUE(pump({ &host }, more, [&] { return count(more[0], NetEvent::Type::Connected) == 1; })) << sent;
        for (const NetEvent& e : more[0])
            if (e.type == NetEvent::Type::Connected) {
                EXPECT_EQ(host.address(e.peer), shown) << sent;
            }
        ::close(s);
    }

    const int plain = rawRequest("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
    ev.assign(1, {});
    std::string answer;
    for (int i = 0; i < 200 && answer.find("\r\n\r\n") == std::string::npos; ++i) {
        host.poll(ev[0]);
        char buf[256];
        const ssize_t n = ::recv(plain, buf, sizeof buf, MSG_DONTWAIT);
        if (n > 0) answer.append(buf, static_cast<size_t>(n));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(answer.rfind("HTTP/1.1 426", 0), 0u) << answer;
    EXPECT_EQ(count(ev[0], NetEvent::Type::Connected), 0u);
    ::close(plain);
}
#endif

#if !defined(_WIN32)
namespace {

// A raw TCP client that finished its WebSocket handshake with `host` and doesn't read again unless the test does. Its peer id in `peer`.
int stubbornPlayer(WebSocketTransport& host, PeerId& peer) {
    const int s = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(host.port());
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    EXPECT_EQ(::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
    const std::string hello = "GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                              "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    EXPECT_EQ(::send(s, hello.data(), hello.size(), 0), static_cast<ssize_t>(hello.size()));
    std::vector<std::vector<NetEvent>> ev;
    EXPECT_TRUE(pump({ &host }, ev, [&] { return count(ev[0], NetEvent::Type::Connected) == 1; }));
    peer = ev[0].empty() ? kNoPeer : ev[0][0].peer;
    return s;
}

} // namespace

// Code review 22 Dec 2026, R3: every ping was answered into a queue without a limit, so one player who pings and never reads
// took a server from 6 MB to 642 MB in a second, without joining.
TEST(WebSocketTransport, APlayerWhoPingsAndNeverReadsGetsNoPileOfAnswers) {
    WebSocketTransport host;
    std::string err;
    ASSERT_TRUE(host.host(0, 4, &err)) << err;
    PeerId peer = kNoPeer;
    const int s = stubbornPlayer(host, peer);
    std::vector<uint8_t> pings;
    const std::vector<uint8_t> payload(125, 7);
    while (pings.size() < size_t{1024} * 1024) ws::encodeFrame(pings, ws::Opcode::Ping, payload.data(), payload.size(), true, 0x01020304);
    constexpr size_t kFlood = size_t{32} * 1024 * 1024;
    size_t sent = 0;
    std::vector<NetEvent> events;
    uint64_t mostInOnePoll = 0;
    for (int polls = 0; sent < kFlood && polls < 20000; ++polls) {
        for (;;) { // as much as the socket takes; a frame cut in two goes on where it stopped
            const size_t at = sent % pings.size();
            const ssize_t n = ::send(s, pings.data() + at, pings.size() - at, MSG_DONTWAIT);
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }
        const uint64_t before = host.stats(peer).bytesReceived;
        host.poll(events);
        mostInOnePoll = std::max(mostInOnePoll, host.stats(peer).bytesReceived - before);
    }
    ASSERT_GE(sent, kFlood);
    EXPECT_GT(mostInOnePoll, 0u);
    EXPECT_LE(mostInOnePoll, WebSocketTransport::kMaxReadPerPoll + 16384);
    // What the host kept for this player comes out when they read at last: a queue's worth, not an answer to every ping.
    size_t answers = 0;
    for (int quiet = 0; quiet < 20;) {
        char buf[65536];
        const ssize_t n = ::recv(s, buf, sizeof buf, MSG_DONTWAIT);
        if (n > 0) {
            answers += static_cast<size_t>(n);
            quiet = 0;
            continue;
        }
        ++quiet;
        host.poll(events);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_GT(answers, 0u);
    EXPECT_LT(answers, size_t{1024} * 1024) << "of " << sent << " bytes of pings";
    EXPECT_EQ(count(events, NetEvent::Type::Disconnected), 0u); // pinging a lot isn't a fault
    ::close(s);
}

TEST(WebSocketTransport, APlayerWhoStopsReadingIsHungUpOnBeforeTheQueueGrowsLarge) {
    WebSocketTransport host;
    std::string err;
    ASSERT_TRUE(host.host(0, 4, &err)) << err;
    PeerId stuck = kNoPeer, other = kNoPeer;
    const int s = stubbornPlayer(host, stuck);
    const int o = stubbornPlayer(host, other);
    std::vector<NetEvent> events;
    const std::vector<uint8_t> message(size_t{64} * 1024, 1);
    // Less than the cap waits: they stay. (What the sockets themselves hold comes on top.)
    for (int i = 0; i < 32; ++i) host.send(stuck, Channel::Reliable, message);
    host.poll(events);
    EXPECT_EQ(count(events, NetEvent::Type::Disconnected), 0u);
    for (int i = 0; i < 512 && events.empty(); ++i) { // 32 MB: more than any socket holds
        host.send(stuck, Channel::Reliable, message);
        host.poll(events);
    }
    ASSERT_EQ(count(events, NetEvent::Type::Disconnected), 1u);
    EXPECT_EQ(events.back().peer, stuck);
    host.send(stuck, Channel::Reliable, message); // gone: nothing happens
    // The other player doesn't notice.
    host.send(other, Channel::Reliable, message);
    events.clear();
    host.poll(events);
    EXPECT_TRUE(events.empty());
    ::close(s);
    ::close(o);
}
#endif

TEST(WebSocketTransport, WssNeedsTheBrowserBuild) {
    WebSocketTransport t;
    std::string err;
    EXPECT_EQ(t.connect("wss://play.example/", 0, &err), kNoPeer);
    EXPECT_NE(err.find("browser"), std::string::npos) << err;
}

TEST(WebSocketTransport, MultiTransportHostsEnetAndWebSocketPlayersTogether) {
    std::vector<MultiTransport::Member> members;
    members.push_back({ std::make_unique<EnetTransport>(), {} });
    members.push_back({ std::make_unique<WebSocketTransport>(), [](const std::string& a) { return ws::isUrl(a); } });
    MultiTransport host(std::move(members));
    EXPECT_STREQ(host.backendName(), "ENet+WebSocket");
    std::string err;
    uint16_t port = 0;
    for (uint16_t p = 38440; p < 38460 && !port; ++p)
        if (host.host(p, 8, &err) && host.warnings().empty()) port = p;
    if (!port) GTEST_SKIP() << "no free port pair here: " << err;
    EXPECT_EQ(host.port(), port);
    EXPECT_EQ(host.member(1).port(), port) << "the same number on TCP";

    EnetTransport pc;
    WebSocketTransport browser;
    const PeerId toHostPc = pc.connect("127.0.0.1", port, &err);
    const PeerId toHostWeb = browser.connect("ws://127.0.0.1:" + std::to_string(port) + "/", 0, &err);
    ASSERT_NE(toHostPc, kNoPeer);
    ASSERT_NE(toHostWeb, kNoPeer) << err;
    std::vector<std::vector<NetEvent>> ev;
    ASSERT_TRUE(pump({ &host, &pc, &browser }, ev, [&] { return count(ev[0], NetEvent::Type::Connected) == 2; }));
    const PeerId p1 = ev[0][0].peer, p2 = ev[0][1].peer;
    EXPECT_NE(p1, p2);
    const PeerId webPeer = host.memberOf(p1) == 1 ? p1 : p2, pcPeer = webPeer == p1 ? p2 : p1;
    EXPECT_EQ(host.memberOf(pcPeer), 0);
    EXPECT_EQ(host.memberOf(webPeer), 1);

    host.send(pcPeer, Channel::Reliable, std::vector<uint8_t>{ 10 });
    host.send(webPeer, Channel::Reliable, std::vector<uint8_t>{ 20 });
    browser.send(toHostWeb, Channel::Reliable, std::vector<uint8_t>{ 30 });
    ev.assign(3, {});
    ASSERT_TRUE(pump({ &host, &pc, &browser }, ev, [&] {
        return count(ev[0], NetEvent::Type::Received) == 1 && count(ev[1], NetEvent::Type::Received) == 1 && count(ev[2], NetEvent::Type::Received) == 1;
    }));
    EXPECT_EQ(ev[1].back().data, std::vector<uint8_t>{ 10 });
    EXPECT_EQ(ev[2].back().data, std::vector<uint8_t>{ 20 });
    const auto fromWeb = std::find_if(ev[0].begin(), ev[0].end(), [](const NetEvent& e) { return e.type == NetEvent::Type::Received; });
    EXPECT_EQ(fromWeb->peer, webPeer);
    EXPECT_EQ(fromWeb->data, std::vector<uint8_t>{ 30 });

    // A connect with a ws:// address goes out on the WebSocket member.
    WebSocketTransport other;
    ASSERT_TRUE(other.host(0, 2, &err)) << err;
    std::vector<MultiTransport::Member> m2;
    m2.push_back({ std::make_unique<EnetTransport>(), {} });
    m2.push_back({ std::make_unique<WebSocketTransport>(), [](const std::string& a) { return ws::isUrl(a); } });
    MultiTransport client(std::move(m2));
    const PeerId viaWs = client.connect("ws://127.0.0.1:" + std::to_string(other.port()) + "/", 0, &err);
    ASSERT_NE(viaWs, kNoPeer) << err;
    ev.assign(2, {});
    ASSERT_TRUE(pump({ &other, &client }, ev, [&] { return count(ev[1], NetEvent::Type::Connected) == 1; }));
    EXPECT_EQ(client.memberOf(viaWs), 1);
}

// The whole session layer over it: the host plays, a PC player joins over
// ENet, a browser player over WebSocket, and everyone sees everyone.
TEST(WebSocketTransport, APcAndABrowserPlayerShareOneGame) {
    std::vector<MultiTransport::Member> members;
    members.push_back({ std::make_unique<EnetTransport>(), {} });
    members.push_back({ std::make_unique<WebSocketTransport>(), [](const std::string& a) { return ws::isUrl(a); } });
    MultiTransport hostT(std::move(members));
    NetServer server(hostT);
    std::string err;
    uint16_t port = 0;
    for (uint16_t p = 38460; p < 38480 && !port; ++p)
        if (server.start(p, "Host", "", &err) && hostT.warnings().empty()) port = p;
    if (!port) GTEST_SKIP() << "no free port pair here: " << err;

    EnetTransport pcT;
    WebSocketTransport webT;
    NetClient pc(pcT), web(webT);
    ASSERT_TRUE(pc.connect("127.0.0.1", port, "Pc", "", &err)) << err;
    ASSERT_TRUE(web.connect("127.0.0.1", port, "Browser", "", &err)) << err;
    NetPlayerState hs, ps, ws_;
    hs.position = glm::vec3(1, 0, 0);
    ps.position = glm::vec3(2, 0, 0);
    ws_.position = glm::vec3(3, 0, 0);
    server.setLocalState(hs);
    auto everyoneSeesEveryone = [&](double t) {
        if (pc.status() != NetClient::Status::Connected || web.status() != NetClient::Status::Connected) return false;
        auto full = [&](const std::vector<RemotePlayer>& list) {
            return list.size() == 2 && std::all_of(list.begin(), list.end(), [](const auto& p) { return p.hasState; });
        };
        return server.clientCount() == 2 && full(pc.players(t)) && full(web.players(t));
    };
    bool done = false;
    for (int i = 0; i < 600 && !done; ++i) {
        const double t = now();
        pc.setLocalState(ps);
        web.setLocalState(ws_);
        server.update(t);
        pc.update(t);
        web.update(t);
        done = everyoneSeesEveryone(t);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    ASSERT_TRUE(done) << "pc: " << pc.statusText() << ", browser: " << web.statusText();
    const double t = now();
    float seenByPc = 0.0f;
    for (const auto& p : pc.players(t))
        if (p.name == "Browser") seenByPc = p.state.position.x;
    EXPECT_NEAR(seenByPc, 3.0f, 0.05f) << "the PC sees the browser player where it is";
    float seenByWeb = 0.0f;
    for (const auto& p : web.players(t))
        if (p.name == "Pc") seenByWeb = p.state.position.x;
    EXPECT_NEAR(seenByWeb, 2.0f, 0.05f);
}

#endif
