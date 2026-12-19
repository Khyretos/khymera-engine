#pragma once

// Sends a run to a khy_server's verified board from inside a game
// (docs/SERVER_HOSTING.md "Verified runs"): its own connection, so a game
// that plays offline can still send a time trial. Call update() every
// frame; it never blocks. khy_send_run uses it too.

#include "khy/server/Leaderboard.h"

#include <cstdint>
#include <memory>
#include <string>

namespace khy::server {

// Sends a run to a server's verified board from inside a game.
class RunSender {
// Where it is: idle, connecting, sending, verifying and so on.
public:
    enum class State : uint8_t { Idle, Connecting, Sending, Verifying, Verified, Rejected, Refused, Failed };

    RunSender();
    ~RunSender();
    RunSender(const RunSender&) = delete;
    RunSender& operator=(const RunSender&) = delete;

    // "host:port" (or host: port 27960). false and `error` when the address
    // is no good; the rest (connecting, refusals) shows in state().
    [[nodiscard]] bool start(const std::string& address, const std::string& gameId, const std::string& playerName, const std::string& board,
               const std::string& replayText, std::string* error = nullptr);
    void update(double now); // seconds, any clock that goes up
    void cancel(); // disconnects; a send in progress goes back to Idle

    // Where it is.
    State state() const { return m_state; }
    // True while it is working.
    bool busy() const { return m_state == State::Connecting || m_state == State::Sending || m_state == State::Verifying; }
    const RunResult& result() const { return m_result; } // Verified / Rejected / Refused: what the server said
    // One line for the player: "Sending 40%", "Verified: 0:36.816, 1st".
    std::string statusText() const;
    const std::string& board() const { return m_board; } // the board start() was given

    std::string password;         // the server's, if it has one
    double connectTimeout = 10.0; // seconds
    double verifyTimeout = 900.0; // seconds after the last part

private:
    struct Net;
    std::unique_ptr<Net> m_net;
    State m_state = State::Idle;
    RunResult m_result;
    std::string m_board, m_failure;
    std::vector<RunUpload> m_parts;
    size_t m_sent = 0;
    double m_startedAt = -1, m_sendStart = -1, m_lastSent = -1;
    uint32_t m_upload = 0;
};

// A board name from a game's own words ("Kompas Speedway", "oval race", 3):
// "kompas-speedway-oval-race-3", at most 32 characters.
std::string boardSlug(const std::vector<std::string>& parts);

} // namespace khy::server
