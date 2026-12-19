#pragma once

// Replays of online games (ENG-F54, docs/DETERMINISM.md "Online games").
//
// A replay is the session's input played again, and that is enough offline.
// Online, the other players' moves, the host's snapshots and every event
// arrive over the network, and they are not input: a replay of only this
// player's keys would play against nobody. TapeTransport sits between the
// game's networking (NetServer, NetClient, RollbackLink) and the real
// transport and writes down everything the game got back from it, as text
// lines in the replay: what arrived (after decryption) and on which poll,
// who connected or left, and what host() and connect() answered. No
// addresses: a replay may be shared, and the game never needs them back.
//
// Playing the replay, a TapeTransport with no network under it gives the
// game the same answers on the same polls, and sends go nowhere. With the
// same build and data the game then runs exactly as recorded, other players
// included, and the replay's state checks and claims verify it like any
// other (docs/DETERMINISM.md "Verifying a run").
//
// Lines ("net" stream of the replay, Application::recordReplayData):
//   h <port> <0|1> [error]          host(port) answered
//   c <peer> [error]                connect() answered (peer 0: failed)
//   e <poll> c <peer>               poll number <poll> gave: <peer> connected
//   e <poll> d <peer>               ... <peer> left
//   e <poll> r <peer> <0|1> <data>  ... a message on channel 0 (reliable) or 1, base64 ("-": empty)
// Polls are counted from 0 per transport; a poll that gave nothing writes nothing.

#include "khy/net/Transport.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace khy::net {

// Where a TapeTransport's lines go, or come from: the replay (NetModule
// wires it to Application), or a vector in a test.
struct TapeIo {
    std::function<bool()> recording;                  // recording: write lines now (null: always)
    std::function<void(const std::string&)> write;    // recording
    std::function<const std::string*()> next;        // playing: the next line due now, or nullptr
    std::function<void()> take;                       // playing: move past it
};

// A transport that records the network to a tape or plays one back.
class TapeTransport : public ITransport {
public:
    // Recording: every call goes to `inner`, and what it answers is written.
    TapeTransport(ITransport& inner, TapeIo io);
    // Playing: no network. Answers and arrivals come from the tape; sends,
    // disconnects and close do nothing.
    explicit TapeTransport(TapeIo io);

    // True while a tape plays.
    bool playing() const { return m_inner == nullptr; }
    // Playing: the game asked for something the tape doesn't hold where it
    // asked (it took another path than the recording). The first one, or "".
    const std::string& mismatch() const { return m_mismatch; }

    // The ITransport calls. Recording: passed to the inner transport, the answers written.
    // Playing: answered from the tape; the game's sends and disconnects go nowhere.
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override;                 // the recorded answer
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override; // the recorded peer
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;               // playing: nowhere
    void disconnect(PeerId peer) override;                                                            // playing: nothing
    void poll(std::vector<NetEvent>& out) override;  // playing: the events this poll number had
    PeerStats stats(PeerId peer) const override;     // playing: all zero
    std::string address(PeerId peer) const override; // playing: "" (not recorded)
    uint16_t port() const override;                  // playing: the port host() was given
    void close() override;                           // playing: nothing
    const char* backendName() const override { return playing() ? "replay" : m_inner->backendName(); } // "replay" while playing

    // The line formats, for tests and tools.
    static std::string eventLine(uint64_t poll, const NetEvent& e);
    // nullopt for a line that isn't an event line.
    [[nodiscard]] static std::optional<NetEvent> parseEventLine(const std::string& line, uint64_t& poll);
    static std::string base64(const uint8_t* data, size_t size);              // "-" for no bytes
    static bool unbase64(const std::string& text, std::vector<uint8_t>& out); // false: not base64

private:
    // Lines are written now: recording, with somewhere to write, and the replay records.
    [[nodiscard]] bool recordingNow() const { return m_inner && m_io.write && (!m_io.recording || m_io.recording()); }
    void wrong(const std::string& what); // keeps (and logs) the first mismatch

    ITransport* m_inner = nullptr;
    TapeIo m_io;
    uint64_t m_polls = 0;
    uint16_t m_port = 0;                      // playing: the port host() was given
    std::string m_mismatch;
};

} // namespace khy::net
