#pragma once

#include "khy/net/Transport.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace khy::net {

// WebSocket (RFC 6455) pieces that need no socket: the handshake's key,
// the frame format, a frame reader that takes bytes as they arrive. The
// transport below uses them; the tests check them against the RFC.
namespace ws {

// The SHA-1 hash of bytes.
std::array<uint8_t, 20> sha1(const void* data, size_t size);
// Bytes as base64 text.
std::string base64(const uint8_t* data, size_t size);
// Sec-WebSocket-Accept for a client's Sec-WebSocket-Key (RFC 6455 4.2.2).
std::string acceptKey(const std::string& clientKey);

// The kind of WebSocket message.
enum class Opcode : uint8_t { Continuation = 0x0, Text = 0x1, Binary = 0x2, Close = 0x8, Ping = 0x9, Pong = 0xA };

// Appends one whole (FIN) frame. Clients mask what they send (RFC 6455
// 5.3), servers never do.
void encodeFrame(std::vector<uint8_t>& out, Opcode op, const uint8_t* payload, size_t size, bool mask, uint32_t maskKey = 0);

// One WebSocket message: its kind and bytes.
struct Message {
    Opcode op = Opcode::Binary; // Text, Binary, Close, Ping or Pong (fragments are joined)
    std::vector<uint8_t> payload;
};

// Feed it bytes in any slices; it hands back whole messages. A server's
// reader requires masked frames and a client's unmasked ones; anything
// that breaks the RFC (or a message over maxMessage) makes feed() fail,
// and the connection should then be closed.
class FrameReader {
public:
    FrameReader(bool expectMasked, size_t maxMessage) : m_expectMasked(expectMasked), m_maxMessage(maxMessage) {}
    // Feeds bytes in; adds the whole messages to `out`; false (with a reason) when the data is wrong.
    bool feed(const uint8_t* data, size_t size, std::vector<Message>& out, std::string* error = nullptr);

private:
    bool m_expectMasked;
    size_t m_maxMessage;
    std::vector<uint8_t> m_buffer;   // bytes not yet a whole frame
    std::vector<uint8_t> m_fragments; // a fragmented message so far
    Opcode m_fragmentOp = Opcode::Binary;
    bool m_inFragments = false;
};

// The value of an HTTP header (case-insensitive name), trimmed; "" if absent.
std::string headerValue(const std::string& head, const std::string& name);
// True when a comma-separated header value holds `token` (case-insensitive).
bool headerHasToken(const std::string& value, const std::string& token);

// "ws://host:port/path" (or wss://) from what a player typed: a URL stays
// as it is, an address gets the scheme and port. secureByDefault picks wss
// for a bare address (a page served over https may only open wss).
std::string urlFor(const std::string& address, uint16_t port, bool secureByDefault);
// True for "ws://..." and "wss://..." (any case).
bool isUrl(const std::string& address);

} // namespace ws

// ITransport over WebSocket: what a game in a browser can open (browsers
// have no UDP), and what a desktop host listens on beside ENet so browser
// players can join it (cross-play, docs/NETWORKING.md "Browser players").
//
// Each message is one binary WebSocket message whose first byte is the
// channel. WebSocket is TCP, so the unreliable channel arrives too, in
// order; when a slow link backs the socket up, unreliable messages are
// dropped instead of queued (kMaxBacklog), the way UDP would lose them,
// so a snapshot never waits behind old ones.
//
// The desktop build hosts (plain ws://, on a TCP port) and connects (to
// another desktop, or to a server behind a TLS proxy). The web build only
// connects, through the browser's own WebSocket (wss:// works there).
// A host can't take wss:// itself: put a TLS proxy (Caddy, nginx) in front
// of a dedicated server for pages served over https (SERVER_HOSTING.md).
class WebSocketTransport : public ITransport {
public:
    WebSocketTransport();
    ~WebSocketTransport() override;

    // Listens for WebSocket players on TCP `port` (desktop only; in a browser it fails with why).
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override;
    // address: a host name or IP (then ws://address:port/), or a ws:// or
    // wss:// URL used as it is.
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override;
    // One binary message, its first byte the channel; an unreliable one is dropped when the peer's backlog is over kMaxBacklog.
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;
    // Closes the connection (a normal close frame when it was open).
    void disconnect(PeerId peer) override;
    // Accepts new players, finishes handshakes, reads messages, pings, and reports peers that time out or close.
    void poll(std::vector<NetEvent>& out) override;
    // The peer's stats.
    PeerStats stats(PeerId peer) const override;
    // The peer's address ("" for an unknown peer).
    std::string address(PeerId peer) const override;
    // The path a connecting peer asked for ("/" or "/join/K7MQ2P/khy"):
    // a relay reads a browser's join code from it. Host side only.
    std::string requestPath(PeerId peer) const;
    // The port it hosts on (0 when not hosting).
    uint16_t port() const override { return m_port; }
    // Closes every connection and the listener.
    void close() override;
    // "WebSocket".
    const char* backendName() const override { return "WebSocket"; }
    // True when this build runs in a page served over https (then only wss:// opens).
    static bool pageIsSecure();
    using ITransport::send;

    // Bytes queued for one peer above which unreliable messages are dropped.
    static constexpr size_t kMaxBacklog = size_t{64} * 1024;
    // Bytes queued for one peer above which it is hung up on: it has stopped reading, and reliable messages can't be dropped.
    static constexpr size_t kMaxWaiting = size_t{4} * 1024 * 1024;
    // Bytes read from one peer in one poll(); the rest waits in the socket, so a flood is slowed down by TCP and not kept here.
    static constexpr size_t kMaxReadPerPoll = size_t{256} * 1024;
    // Biggest message taken from a peer; a bigger one closes the connection.
    static constexpr size_t kMaxMessage = 1 << 20;
    // A peer that sends nothing (not even a pong) this long is gone.
    static constexpr double kTimeout = 10.0;
    static constexpr double kPingEvery = 1.0;
    // The subprotocol both ends name in the handshake.
    static constexpr const char* kProtocol = "khy1";

    // True where this build can host (the desktop; never in a browser).
    static bool canHost();

    struct Impl; // per platform

private:
    std::unique_ptr<Impl> m_impl;
    uint16_t m_port = 0;
};

// Several transports as one: a host listens on all of them (ENet for
// PCs and phones, WebSocket for browsers) and the game sees one set of
// peers. connect() goes through the first member whose `claims` says
// yes (or the first member). Member 0 is the primary: host() fails only
// when it fails; another member that can't open is left out and named
// in warnings().
class MultiTransport : public ITransport {
public:
    // One transport and which addresses its connect() takes.
    struct Member {
        std::unique_ptr<ITransport> transport;
        std::function<bool(const std::string& address)> claims; // empty: claims nothing
    };
    // Owns the members; member 0 is the primary.
    explicit MultiTransport(std::vector<Member> members);
    ~MultiTransport() override { close(); }

    // Hosts on every member: the primary picks the port, the others take the same one (one that can't is left out with a warning).
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override;
    // Connects through the first member that claims `address` (else the primary).
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override;
    // Sends through the member the peer came through.
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;
    // Disconnects the peer on its member and forgets it.
    void disconnect(PeerId peer) override;
    // Polls every open member; their peers come out as this transport's own.
    void poll(std::vector<NetEvent>& out) override;
    // The peer's stats from its member.
    PeerStats stats(PeerId peer) const override;
    // The peer's address from its member.
    std::string address(PeerId peer) const override;
    // The primary's port.
    uint16_t port() const override;
    // Closes every open member.
    void close() override;
    // The members' names joined by "+" ("ENet+WebSocket").
    const char* backendName() const override { return m_name.c_str(); }
    using ITransport::send;

    // Members that couldn't host, with why ("WebSocket: port 27960 is taken").
    const std::vector<std::string>& warnings() const { return m_warnings; }
    // Which member a peer came through (0 = the primary); -1 if unknown.
    int memberOf(PeerId peer) const;
    // Member `i` (0 .. memberCount() - 1).
    ITransport& member(size_t i) { return *m_members[i].transport; }
    // How many transports it holds.
    size_t memberCount() const { return m_members.size(); }

private:
    // Which member a peer is on, and its id there.
    struct Route { size_t member; PeerId inner; };
    // This transport's id for a member's peer (made the first time).
    PeerId outer(size_t member, PeerId inner);
    std::vector<Member> m_members;
    std::vector<bool> m_active;
    std::map<PeerId, Route> m_routes;
    std::map<std::pair<size_t, PeerId>, PeerId> m_back;
    PeerId m_next = 1;
    std::vector<std::string> m_warnings;
    std::string m_name;
    std::vector<NetEvent> m_scratch;
};

} // namespace khy::net
