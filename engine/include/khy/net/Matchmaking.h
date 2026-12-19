#pragma once
// Matchmaking (ENG-F58, docs/SERVER_HOSTING.md "Matchmaking"): press
// "Find a match" and play someone of about your skill, with no server
// that runs the game. The relay (khy_server --roles relay) keeps a queue
// per game, mode and match size; it puts players with close ratings
// together (the window widens the longer they wait), seat 0 hosts and gets
// a join code from the same relay, and the others join that code. So the
// match itself is an ordinary hosted game or rollback match
// (khy/net/RollbackLink.h), through a hole punch or the relay.
//
//   player A ---- Queue (every second) ----> relay   <---- Queue ---- player B
//            <--- Queued / Matched seat 0 ---          --- Matched seat 1 --->
//   A hosts, registers, gets K7M-Q2P; its next Queue carries the code
//            ---- Queue + code ------------>          --- Matched + code --->  B joins K7M-Q2P
//
// MatchSearch is the player's side, pure logic over a RawSocket (the game's
// own UDP socket, as for join codes), so tests run it on a fake network.

#include "khy/net/Relay.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy::net {

// What to look for: the relay, the game and the rating.
struct MatchRequest {
    std::string relay;       // "host[:port]"
    std::string game;        // only players of the same game...
    std::string mode;        // ...and mode ("ranked", "casual", "2v2")...
    int players = 2;         // ...and match size are put together
    int rating = 1000;       // 0..65535
    std::string name;
};

// Looks for a match through a relay.
class MatchSearch {
public:
    // Where the search is: idle, searching, matched and so on.
    enum class State : uint8_t {
        Idle,
        Searching,  // in the queue
        Matched,    // seat 0: host now and call setHostCode() once the code is known; others: wait for the code
        Ready,      // others: hostCode() is the code to join
        Failed,     // error() says why
    };

    explicit MatchSearch(RawSocket& socket) : m_socket(socket) {} // talks to the relay over `socket`
    ~MatchSearch() { cancel(); }                                  // leaves the queue

    // Starts a search.
    [[nodiscard]] bool start(const MatchRequest& request, double now, std::string* error = nullptr);
    // Keeps it running; call every frame with the time.
    void update(double now);
    // Gives it an answer that arrived from the relay.
    void onDatagram(const std::string& host, uint16_t port, const std::vector<uint8_t>& data);
    // Seat 0: the join code it got by hosting; the relay hands it to the others.
    void setHostCode(const std::string& code);
    // Leave the queue (or the match, before it started): the relay forgets the ticket at once.
    void cancel();
    // The match is on (everyone joined): stop talking to the matchmaker.
    void finish() { cancel(); }

    // Where the search is.
    State state() const { return m_state; }
    const std::string& status() const { return m_status; }  // for the UI
    const std::string& error() const { return m_error; }                       // why it failed
    int seat() const { return m_matched.seat; }                                 // matched: this player's seat (0 hosts)
    const std::vector<std::string>& names() const { return m_matched.names; } // matched: everyone's names, by seat
    const std::string& hostCode() const { return m_matched.code; }            // the host's join code ("" until it is known)
    // What to type to join the host: "K7M-Q2P@relay".
    std::string joinText() const;
    int searching() const { return m_searching; }           // players in this queue
    double waited(double now) const { return m_state == State::Idle ? 0.0 : now - m_started; } // seconds searched

    double answerTimeout = 5.0;   // seconds without a word from the relay
    double hostTimeout = 20.0;    // seat 1+: seconds to wait for the host's code

private:
    void send();                      // a Queue message to the relay: the ticket, what is wanted and the host code
    void fail(const std::string& why); // Failed, with why
    RawSocket& m_socket;
    State m_state = State::Idle;
    MatchRequest m_request;
    std::string m_relayHost, m_relayName, m_status, m_error, m_code;
    uint16_t m_relayPort = 0;
    relay::Token m_ticket{};
    relay::Matched m_matched;
    int m_searching = 0;
    double m_started = 0, m_nextSend = 0, m_lastAnswer = 0, m_matchedAt = 0, m_now = 0;
};

} // namespace khy::net
