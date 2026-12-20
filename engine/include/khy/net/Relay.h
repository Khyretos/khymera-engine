#pragma once

// Join codes: play with friends without opening a port on anyone's
// router (docs/SERVER_HOSTING.md "Join codes", issue #44). What Core
// Keeper's Game ID and Valheim's crossplay do, without Steam or PlayFab:
// the relay is a program anyone can run (khy_server --roles relay).
//
//   1. The server (khy_server, or a game hosting) sends Register to a
//      relay from its game socket, every 10 s. The relay answers with a
//      short code, "K7M-Q2P", and the address it saw (the router's).
//   2. A player types the code. Their game sends Lookup from its game
//      socket; the relay answers Found (the server's address and its
//      encryption key) and tells the server (Introduce) who is coming.
//   3. Both sides send Punch to each other at once: most home routers
//      then let the two talk directly (a UDP hole punch).
//   4. When that fails (strict routers, some mobile networks), the
//      player connects to the relay instead, which passes every packet
//      on, through a port it set aside for this player.
//
// The relay never sees inside: the game traffic is encrypted end to end
// (khy/net/SecureTransport.h) with the server's key, which the player
// checks against the one the relay gave. A code is only good while its
// server is registered, and every Lookup is rate-limited, so codes can't
// be guessed through the relay.
//
// Pure logic over a RawSocket (datagrams on the game's own UDP socket:
// EnetTransport has one), so tests run it on a fake network too.

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy::net {

constexpr uint16_t kDefaultRelayPort = 27970;

// ---- join codes

// Six characters of Crockford's base 32 (no I, L, O, U): 1 billion codes,
// easy to read out over voice chat. Shown as "K7M-Q2P".
constexpr size_t kJoinCodeLength = 6;
std::string newJoinCode(); // random ("" when the system has no secure random source)
// What a player typed -> the code: case, dashes and spaces don't matter;
// O reads as 0, I and L as 1. nullopt when it isn't a code.
[[nodiscard]] std::optional<std::string> normalizeJoinCode(const std::string& typed);
std::string formatJoinCode(const std::string& code); // "K7MQ2P" -> "K7M-Q2P"

// "K7M-Q2P" (the game's default relay) or "K7M-Q2P@relay.example.org[:port]".
struct JoinTarget {
    std::string code;
    std::string relayHost;
    uint16_t relayPort = kDefaultRelayPort;
};
// `defaultRelay` "host[:port]", used when the text names none.
[[nodiscard]] std::optional<JoinTarget> parseJoinTarget(const std::string& text, const std::string& defaultRelay, std::string* error = nullptr);
// A code (with or without a relay) rather than an address: for one box
// that takes either.
bool looksLikeJoinCode(const std::string& text);
// "relay.example.org" or "relay.example.org:27970" -> host and port (kDefaultRelayPort when none).
[[nodiscard]] bool parseRelayAddress(const std::string& text, std::string& host, uint16_t& port);

// ---- the game socket's side door

// Datagrams sent and received on the game's own UDP socket, next to its
// connections: the NAT mapping the relay sees is the one players use.
class RawSocket {
public:
    virtual ~RawSocket() = default;
    // Sends one datagram from the game's own socket. False: not sent; the callers repeat (punches, lookups and registrations run on timers).
    virtual bool sendRaw(const std::string& host, uint16_t port, const std::vector<uint8_t>& data) = 0;
    // A name to the address datagrams from it will carry ("relay.example.org"
    // -> "203.0.113.7"); "" when it can't be found. May block (DNS).
    virtual std::string resolve(const std::string& host) { return host; }
    // Relay datagrams (isRelayDatagram) that arrived on the socket.
    std::function<void(const std::string& host, uint16_t port, const std::vector<uint8_t>& data)> onRaw;
};

// ---- datagrams (docs/SERVER_HOSTING.md has the table)

namespace relay {

using Token = std::array<uint8_t, 16>;
using Key = std::array<uint8_t, 32>;

// The kinds of relay datagram.
enum class Type : uint8_t {
    Register = 1, Registered, Lookup, Found, Refused, Introduce, Punch, Open, Bye,
    // matchmaking (khy/net/Matchmaking.h): a relay pairs players who queue, then the first one hosts
    Queue, Queued, Matched, Leave,
};

// A Lookup is padded to this, and every answer to it is smaller: a
// spoofed Lookup can't turn a relay into a traffic amplifier.
constexpr size_t kLookupSize = 200;

// A server tells the relay it exists and wants a join code.
struct Register {
    std::string game;
    Token secret{};          // proves it's the same server re-registering (keeps its code)
    std::string code;        // the code it had ("" = any): kept across restarts
    Key serverKey{};         // its encryption key, handed to players who look it up
};
// The relay's answer: the code and where it sees the server.
struct Registered {
    std::string code;
    std::string publicHost;  // where the relay sees the server (its router)
    uint16_t publicPort = 0;
};
// A player asks the relay for a server by its code.
struct Lookup {
    std::string code, game;
};
// The relay's answer to a Lookup: where the server is and its key.
struct Found {
    Token token{};           // this join: punches and the relayed path carry it
    std::string serverHost;
    uint16_t serverPort = 0;
    // The server's encryption key; the player checks the connection against it.
    Key serverKey{};
};
// The relay refusing, with a reason.
struct Refused {
    std::string reason;
};
// The relay tells the server a player is coming and which relay port is theirs.
struct Introduce {
    Token token{};
    std::string clientHost;
    uint16_t clientPort = 0;
    uint16_t relayPort = 0;  // the port set aside on the relay for this player
};
// A hole-punch packet between player and server.
struct Punch {
    Token token{};
    bool answer = false;     // "I heard yours"
};
// The server opens its router toward the relay port.
struct Open {
    Token token{};           // server -> relayPort: opens its router toward that port
};
// The server leaves the relay.
struct Bye {
    Token secret{};
};
// Matchmaking. A player sends Queue every second while searching (padded to
// kLookupSize like a Lookup); the relay answers with where the search stands.
struct Queue {
    std::string game, mode;  // only tickets of the same game, mode and size are matched
    Token ticket{};          // this search (random); only the address that started it may use it
    uint8_t players = 2;     // the size of the match (2 to 8)
    uint16_t rating = 1000;  // skill: close ratings first, the window widens the longer they wait
    std::string name;
    std::string hostCode;    // seat 0, once its join code is known: handed to the others
};
// The relay's answer to Queue: how many are searching and how long this one waited.
struct Queued {
    Token ticket{};
    uint16_t searching = 0;  // tickets in this queue, this one included
    uint16_t waited = 0;     // seconds
};
// The relay's answer when a match is found: seats, names and the host's code.
struct Matched {
    Token ticket{};
    Token match{};
    uint8_t seat = 0;        // 0 hosts (and registers for a code); the others join that code
    std::vector<std::string> names; // by seat
    std::string code;        // seat 0's join code ("" until it has one)
};
// A player stops searching.
struct Leave {
    Token ticket{};
};

// True when a datagram is one of the relay's.
bool isRelayDatagram(const uint8_t* data, size_t size);
// Which kind of relay datagram it is, if it is one.
[[nodiscard]] std::optional<Type> typeOf(const std::vector<uint8_t>& d);

// Turns a Register into bytes.
std::vector<uint8_t> encode(const Register& m);
// Turns a Registered into bytes.
std::vector<uint8_t> encode(const Registered& m);
// Turns a Lookup into bytes.
std::vector<uint8_t> encode(const Lookup& m);
// Turns a Found into bytes.
std::vector<uint8_t> encode(const Found& m);
// Turns a Refused into bytes.
std::vector<uint8_t> encode(const Refused& m);
// Turns an Introduce into bytes.
std::vector<uint8_t> encode(const Introduce& m);
// Turns a Punch into bytes.
std::vector<uint8_t> encode(const Punch& m);
// Turns an Open into bytes.
std::vector<uint8_t> encode(const Open& m);
// Turns a Bye into bytes.
std::vector<uint8_t> encode(const Bye& m);
// Turns a Queue into bytes.
std::vector<uint8_t> encode(const Queue& m);
// Turns a Queued into bytes.
std::vector<uint8_t> encode(const Queued& m);
// Turns a Matched into bytes.
std::vector<uint8_t> encode(const Matched& m);
// Turns a Leave into bytes.
std::vector<uint8_t> encode(const Leave& m);
// nullopt: not that message, damaged, or out of range (it came off the network).
[[nodiscard]] std::optional<Register> decodeRegister(const std::vector<uint8_t>& d);
// Reads a Registered from bytes (nullopt as above).
[[nodiscard]] std::optional<Registered> decodeRegistered(const std::vector<uint8_t>& d);
// Reads a Lookup from bytes (nullopt as above).
[[nodiscard]] std::optional<Lookup> decodeLookup(const std::vector<uint8_t>& d);
// Reads a Found from bytes (nullopt as above).
[[nodiscard]] std::optional<Found> decodeFound(const std::vector<uint8_t>& d);
// Reads a Refused from bytes (nullopt as above).
[[nodiscard]] std::optional<Refused> decodeRefused(const std::vector<uint8_t>& d);
// Reads an Introduce from bytes (nullopt as above).
[[nodiscard]] std::optional<Introduce> decodeIntroduce(const std::vector<uint8_t>& d);
// Reads a Punch from bytes (nullopt as above).
[[nodiscard]] std::optional<Punch> decodePunch(const std::vector<uint8_t>& d);
// Reads an Open from bytes (nullopt as above).
[[nodiscard]] std::optional<Open> decodeOpen(const std::vector<uint8_t>& d);
// Reads a Bye from bytes (nullopt as above).
[[nodiscard]] std::optional<Bye> decodeBye(const std::vector<uint8_t>& d);
// Reads a Queue from bytes (nullopt as above).
[[nodiscard]] std::optional<Queue> decodeQueue(const std::vector<uint8_t>& d);
// Reads a Queued from bytes (nullopt as above).
[[nodiscard]] std::optional<Queued> decodeQueued(const std::vector<uint8_t>& d);
// Reads a Matched from bytes (nullopt as above).
[[nodiscard]] std::optional<Matched> decodeMatched(const std::vector<uint8_t>& d);
// Reads a Leave from bytes (nullopt as above).
[[nodiscard]] std::optional<Leave> decodeLeave(const std::vector<uint8_t>& d);

} // namespace relay

// ---- a server with a join code

// A server's side of join codes: registers with the relays and keeps the code alive.
class RelayHost {
public:
    // Uses `socket` for every datagram; it must outlive the host.
    explicit RelayHost(RawSocket& socket) : m_socket(socket) {}
    // Says bye to the relays (stop()).
    ~RelayHost() { stop(); }

    // `relays`: "host[:port]" each. `saved`: the code and secret from
    // last time (keepCode) so players' saved codes keep working.
    struct Saved {
        std::string code;
        relay::Token secret{};
    };
    // Starts registering with the relays; false (with a reason) when it can't.
    [[nodiscard]] bool start(const std::vector<std::string>& relays, const std::string& game, const relay::Key& serverKey, const Saved* saved = nullptr,
               std::string* error = nullptr);
    void stop(); // says bye, so the code frees at once
    // Call every frame with the time: re-registers with every relay every 10 s and forgets relayed players after an hour.
    void update(double now);
    // Relay datagrams from the socket (RawSocket::onRaw).
    void onDatagram(const std::string& host, uint16_t port, const std::vector<uint8_t>& data);

    // True once a relay has handed out a code.
    [[nodiscard]] bool registered() const { return m_confirmed; }
    const std::string& code() const { return m_code; } // once registered()
    // What players type: "K7M-Q2P" plus "@relay" when it isn't the only relay they'd know.
    std::string joinText() const;
    // "host[:port]" players reach the first relay at, when this server reaches it by another name (a service name
    // inside a compose network, row 83's kit); "" = the name start() was given. Only joinText() uses it.
    std::string publicName;
    // The code and secret to keep for next time (Saved for start()).
    Saved saved() const { return { m_code, m_secret }; }
    // A relayed player's real address (bans, logs), by where their
    // packets come from (the relay's port for them); "" = not relayed.
    std::string realAddress(const std::string& host, uint16_t port) const;

    // Where its log lines go.
    std::function<void(const std::string& line)> log;
    std::function<void(const std::string& code)> onCode; // registered, or the code changed

private:
    struct Relay { std::string name, host; uint16_t port = 0; double lastAnswer = -1; }; // host: `name` resolved
    RawSocket& m_socket;
    std::vector<Relay> m_relays;
    std::string m_game, m_code;
    relay::Token m_secret{};
    relay::Key m_key{};
    double m_nextRegister = 0, m_now = 0;
    bool m_warnedSilent = false, m_confirmed = false;
    // A relayed player: the relay and port their packets come through, their real address and when they were introduced.
    struct Relayed { std::string relayHost; uint16_t relayPort; std::string clientHost; double since; };
    std::vector<Relayed> m_relayed;
};

// ---- a player joining by code

// A player's side of a join code: looks the server up, punches through, and says when it is connected.
class RelayJoin {
// Where the join is: looking up, punching, connected or failed.
public:
    enum class State : uint8_t { Idle, LookingUp, Punching, Direct, Relayed, Failed };

    // Uses `socket` for every datagram; it must outlive the join.
    explicit RelayJoin(RawSocket& socket) : m_socket(socket) {}
    // Starts joining a code or address.
    [[nodiscard]] bool start(const JoinTarget& target, const std::string& game, double now, std::string* error = nullptr);
    // Call every frame with the time.
    void update(double now);
    // Hand it every relay datagram that arrives.
    void onDatagram(const std::string& host, uint16_t port, const std::vector<uint8_t>& data);

    // Where the join is.
    State state() const { return m_state; }
    // True when it has finished, well or badly.
    bool done() const { return m_state == State::Direct || m_state == State::Relayed || m_state == State::Failed; }
    // Why it failed (empty otherwise).
    const std::string& error() const { return m_error; }
    const std::string& status() const { return m_status; } // for the UI: "asking the relay", "trying a direct connection"
    // Once Direct or Relayed: connect there, and expect this server key.
    const std::string& connectHost() const { return m_connectHost; }
    // The port to connect to once Direct or Relayed.
    uint16_t connectPort() const { return m_connectPort; }
    // The server's key the relay gave: the connection must use this one.
    const relay::Key& serverKey() const { return m_found.serverKey; }

    bool forceRelay = false;      // skip the hole punch (tests; networks known to block it)
    double lookupTimeout = 5.0;   // seconds without an answer from the relay
    double punchTime = 1.5;       // seconds to try a direct connection

private:
    // Ends the join as Failed with `why` as the error and status.
    void fail(const std::string& why);
    RawSocket& m_socket;
    State m_state = State::Idle;
    JoinTarget m_target;
    std::string m_game, m_error, m_status, m_connectHost;
    uint16_t m_connectPort = 0;
    relay::Found m_found;
    double m_started = 0, m_punchStarted = 0, m_nextSend = 0;
};

} // namespace khy::net
