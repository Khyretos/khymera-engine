#pragma once
// The relay's matchmaker (ENG-F58; the player's side and the flow are in
// khy/net/Matchmaking.h). Pure logic: RelayCore hands it Queue and Leave
// datagrams with the address they came from and sends what it answers.
//
// Who is matched with whom: tickets of the same game, mode and match size,
// oldest first. Two tickets fit when their ratings are within both
// tickets' windows; a window starts at `window` and widens by `widenPerSecond`
// for every second the ticket has waited, up to `maxWindow` (so after a
// while anyone plays anyone rather than nobody). The oldest ticket of a
// match hosts (seat 0).
//
// What it guards against: a ticket belongs to the address that started it
// (another address can't move or cancel it); tickets per address and in
// total are capped; Queues are rate-limited and padded (no amplification);
// a ticket that goes quiet for `ticketTimeout` is forgotten, and a match
// whose host never reports a join code is undone, the others queued again
// with their waiting time kept.

#include "khy/net/Relay.h"
#include "khy/server/Directory.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace khy::server {

// The relay's matchmaker: it pairs waiting players by rating.
class Matchmaker {
public:
    // The window of rating, how fast it widens, timeouts and limits.
    struct Settings {
        double window = 100.0;          // rating difference accepted at once
        double widenPerSecond = 50.0;   // ...plus this per second waited
        double maxWindow = 3000.0;
        double ticketTimeout = 5.0;     // seconds without a Queue
        double hostTimeout = 15.0;      // seat 0 must report its join code by then
        double matchLinger = 30.0;      // a match with a code is kept this long for late Queues
        size_t ticketsPerAddress = 8;
        size_t maxTickets = 20000;
    };

    explicit Matchmaker(Settings settings) : m_settings(settings) {} // with these settings
    Matchmaker() : Matchmaker(Settings{}) {}                          // with the default settings

    // A player joins the queue.
    void onQueue(const std::string& host, uint16_t port, const net::relay::Queue& q, double now);
    // A player leaves the queue.
    void onLeave(const std::string& host, uint16_t port, const net::relay::Leave& l, double now);
    void update(double now); // matches, forgets silent tickets, undoes stuck matches

    // Sends a message to a player.
    std::function<void(const std::string& host, uint16_t port, const std::vector<uint8_t>& data)> send;
    // Writes a line to the log.
    std::function<void(const std::string& line)> log;

    size_t searching() const;     // tickets in a queue
    size_t matches() const { return m_matches.size(); }     // matches made and still kept
    uint64_t matchesMade() const { return m_made; }          // matches made since start
    const Settings& settings() const { return m_settings; } // the settings it runs with

private:
    using Token = net::relay::Token;
    // One player waiting: where to answer, what they want, their rating and match seat.
    struct Ticket {
        Token id{};
        std::string host;
        uint16_t port = 0;
        std::string game, mode, name;
        int players = 2, rating = 1000;
        double queuedAt = 0, lastSeen = 0;
        bool inMatch = false;
        Token match{};
        int seat = 0;
    };
    // A match made: its tickets by seat, and the join code seat 0 reported.
    struct Match {
        Token id{};
        std::vector<Token> tickets; // by seat
        std::string code;
        double madeAt = 0, codeAt = 0;
    };
    // The rating difference the ticket accepts now: window + widenPerSecond * waited, at most maxWindow.
    double windowOf(const Ticket& t, double now) const;
    // Tells the player where they stand: Matched (seat, names, code) or Queued (how many search, how long waited).
    void answer(const Ticket& t);
    // Breaks a match up; its players (but `without`) wait again, keeping their place in line.
    void undo(const Token& match, const Token* without);
    // Oldest ticket first: fills a match with players of the same game, mode
    // and size whose ratings are inside both windows.
    void tryMatch(double now);

    Settings m_settings;
    std::map<Token, Ticket> m_tickets;
    std::map<Token, Match> m_matches;
    RateLimiter m_queues{ 20, 4 }; // per address: one Queue a second per ticket, a few tickets
    uint64_t m_made = 0;
};

} // namespace khy::server
