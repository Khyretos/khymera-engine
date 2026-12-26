#pragma once

#include "khy/storage/Store.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy::server {

// The leaderboard role (docs/SERVER_HOSTING.md): named boards, each a
// player's best score, kept in the server's store (docs/STORAGE.md; a
// saveDir/leaderboards.json from before is imported once). Higher is
// better unless a board is set lower-is-better (race times).
//
// Games talk to it with game events (kEventLeaderboard* below): a query
// gets a reply to that player only; a submit from a client counts only
// when the server allows client scores (otherwise the server's own code,
// e.g. a server script, submits).
class Leaderboard {
public:
    // One player's best on a board.
    struct Entry {
        std::string name;
        int32_t score = 0;
        uint64_t time = 0; // seconds since 1970, when the score was set
    };

    static constexpr size_t kMaxBoards = 64;
    static constexpr size_t kMaxEntries = 1000; // per board; the worst drop off
    static constexpr size_t kMaxBoardName = 32;
    static constexpr size_t kMaxPlayerName = 24;

    // Board names: 1-32 of a-z 0-9 _ - . (they end up in a file and logs).
    static bool validBoardName(const std::string& board);

    // The player's best on this board; true when it improved (or is new).
    // false for a bad board or player name, or a new board past kMaxBoards.
    bool submit(const std::string& board, const std::string& player, int32_t score, uint64_t time);
    // The best `count` entries, best first (none for an unknown board).
    std::vector<Entry> top(const std::string& board, size_t count) const;
    // 1-based rank, if the player is on the board.
    [[nodiscard]] std::optional<size_t> rank(const std::string& board, const std::string& player) const;
    // Lower scores win on this board (times); makes the board if needed and re-sorts it.
    void setLowerIsBetter(const std::string& board, bool lower);
    // A shared leaderboard's copy (docs/SERVER_HOSTING.md "Shared
    // leaderboards"): the board's entries become these, best first.
    void replaceTop(const std::string& board, const std::vector<Entry>& entries);
    // Every score that went in (submit() returned true): a game server
    // passes them on to the shared leaderboard server.
    std::function<void(const std::string& board, const std::string& player, int32_t score, uint64_t time)> onSubmit;
    bool reset(const std::string& board);    // empties the board; false when there is none
    std::vector<std::string> boards() const; // the board names
    bool dirty() const { return m_dirty; }   // changed since the last save

    // The boards as JSON text.
    std::string toJson() const;
    // Reads boards from JSON text; false with the reasons in `errors`.
    [[nodiscard]] bool fromJson(const std::string& text, std::vector<std::string>& errors);
    // Reads boards from a file; false with the reasons in `errors`.
    bool load(const std::string& path, std::vector<std::string>& errors);
    [[nodiscard]] bool save(const std::string& path, std::string* error = nullptr); // clears dirty
    // The same JSON as one value in a store (collection "server", key
    // "leaderboards"). load: false with `exists` = false when it isn't there. What didn't load whole is set aside in
    // "server.bad" first; when it can't be read or set aside, save() refuses, so it isn't written over (review R5).
    bool load(storage::Store& store, std::vector<std::string>& errors, bool* exists = nullptr);
    [[nodiscard]] bool save(storage::Store& store, std::string* error = nullptr); // clears dirty

private:
    // A board's order and its entries.
    struct Board {
        bool lowerIsBetter = false;
        std::vector<Entry> entries; // sorted best first
    };
    bool better(const Board& b, int32_t x, int32_t y) const { return b.lowerIsBetter ? x < y : x > y; } // x beats y
    void sort(Board& b) const; // best first; on a tie, whoever got there first stays ahead
    std::map<std::string, Board> m_boards;
    bool m_dirty = false;
    std::string m_held; // why the store's boards must not be saved over (empty: they may)
};

// ---- messages, as game events (GameEventMsg kinds; payloads below)
constexpr uint16_t kEventLeaderboardSubmit = 0xFE10; // client -> server: board, score
constexpr uint16_t kEventLeaderboardQuery = 0xFE11;  // client -> server: board, count
constexpr uint16_t kEventLeaderboardReply = 0xFE12;  // server -> that client: board, entries, error
constexpr size_t kMaxLeaderboardReply = 10; // entries per reply: keeps it in one event (kMaxEventBytes)
constexpr size_t kMaxLeaderboardError = 60;

// A client sends a score for a board.
struct LeaderboardSubmit {
    std::string board;
    int32_t score = 0;
};
// A client asks for the top entries of a board.
struct LeaderboardQuery {
    std::string board;
    uint16_t count = 10;
};
// The answer to a query: the board and its entries, or an error.
struct LeaderboardReply {
    std::string board;
    std::vector<Leaderboard::Entry> entries;
    std::string error; // "" = fine; otherwise why there are no entries
};

// Verified runs (khy/server/RunVerifier.h): a client sends its replay in
// parts; the server answers with RunResult, once when the run is queued
// (or refused) and once more when it is verified or rejected.
constexpr uint16_t kEventRunUpload = 0xFE13; // client -> server: one part of a replay
constexpr uint16_t kEventRunResult = 0xFE14; // server -> that client
constexpr size_t kRunPartBytes = 400;        // a part's bytes: with its header it fits in one event
constexpr size_t kMaxRunParts = 0xFFFF;
constexpr size_t kMaxRunReason = 120;
// Parts to send a second at most: a server drops a player's events past
// NetConfig::maxEventsPerSecond (60), and the game needs some of those.
constexpr double kRunPartsPerSecond = 40.0;

// One part of a recorded run a client uploads for checking.
struct RunUpload {
    std::string board;
    uint32_t upload = 0; // the client's number for this run; parts of another one start over
    uint16_t part = 0, parts = 1;
    std::vector<uint8_t> bytes;
};
// The answer to an uploaded run.
struct RunResult {
    // What happened to a run: waiting to be checked, verified, rejected, or refused.
    enum class Status : uint8_t { Queued, Verified, Rejected, Refused };
    std::string board;
    uint32_t upload = 0;
    Status status = Status::Refused;
    int32_t score = 0;   // Verified: the score that went on the board
    uint16_t rank = 0;   // Verified: the player's place on it now (0: not in the top kMaxEntries)
    std::string reason;  // Rejected or Refused: why
};
// A replay's text, cut into the parts to send (in order, a few a frame).
std::vector<RunUpload> splitRun(const std::string& board, uint32_t upload, const std::string& replayText);

// ---- shared leaderboards: game servers <-> one leaderboard server
// (docs/SERVER_HOSTING.md "Shared leaderboards"). A game server joins the
// leaderboard server as "service:<its name>" and proves it may post with
// the service key both have in their server.json; the leaderboard server
// takes scores and questions only from connections that did.
constexpr uint16_t kEventServiceHello = 0xFE18;  // game server -> leaderboard server: the key
constexpr uint16_t kEventServiceSubmit = 0xFE19; // a player's score, decided by the game server
constexpr uint16_t kEventServiceQuery = 0xFE1A;  // a player's question, passed on
constexpr uint16_t kEventServiceReply = 0xFE1B;  // leaderboard server -> game server: the answer, for that request
constexpr uint16_t kEventServiceWelcome = 0xFE1C; // leaderboard server -> game server: linked, or why not
constexpr size_t kMaxServiceKey = 64;

// A game server says hello to the leaderboard service with its key.
struct ServiceHello {
    std::string key;
};
// A game server submits a player's score to the service.
struct ServiceSubmit {
    std::string board, player;
    int32_t score = 0;
    uint64_t time = 0;
};
// A game server asks the service for a board.
struct ServiceQuery {
    uint32_t request = 0; // the game server's number: its reply carries it
    std::string board;
    uint16_t count = 10;
};
// The service's answer to a game server.
struct ServiceReply {
    uint32_t request = 0; // 0: not an answer to a question (after a submit: the board now)
    LeaderboardReply reply;
};
// The service's answer to the hello: fine, or why not.
struct ServiceWelcome {
    bool ok = false;
    std::string error;
};
// Turns a ServiceHello into bytes.
std::vector<uint8_t> encode(const ServiceHello& m);
// Turns a ServiceSubmit into bytes.
std::vector<uint8_t> encode(const ServiceSubmit& m);
// Turns a ServiceQuery into bytes.
std::vector<uint8_t> encode(const ServiceQuery& m);
// Turns a ServiceReply into bytes.
std::vector<uint8_t> encode(const ServiceReply& m);
// Turns a ServiceWelcome into bytes.
std::vector<uint8_t> encode(const ServiceWelcome& m);
// Reads a ServiceHello from bytes; empty when they are not one.
[[nodiscard]] std::optional<ServiceHello> decodeServiceHello(const std::vector<uint8_t>& payload);
// Reads a ServiceSubmit from bytes; empty when they are not one.
[[nodiscard]] std::optional<ServiceSubmit> decodeServiceSubmit(const std::vector<uint8_t>& payload);
// Reads a ServiceQuery from bytes; empty when they are not one.
[[nodiscard]] std::optional<ServiceQuery> decodeServiceQuery(const std::vector<uint8_t>& payload);
// Reads a ServiceReply from bytes; empty when they are not one.
[[nodiscard]] std::optional<ServiceReply> decodeServiceReply(const std::vector<uint8_t>& payload);
// Reads a ServiceWelcome from bytes; empty when they are not one.
[[nodiscard]] std::optional<ServiceWelcome> decodeServiceWelcome(const std::vector<uint8_t>& payload);

// Turns a LeaderboardSubmit into bytes.
std::vector<uint8_t> encode(const LeaderboardSubmit& m);
// Turns a LeaderboardQuery into bytes.
std::vector<uint8_t> encode(const LeaderboardQuery& m);
// Turns a LeaderboardReply into bytes.
std::vector<uint8_t> encode(const LeaderboardReply& m);
// Reads a LeaderboardSubmit from bytes; empty when they are not one.
[[nodiscard]] std::optional<LeaderboardSubmit> decodeLeaderboardSubmit(const std::vector<uint8_t>& payload);
// Reads a LeaderboardQuery from bytes; empty when they are not one.
[[nodiscard]] std::optional<LeaderboardQuery> decodeLeaderboardQuery(const std::vector<uint8_t>& payload);
// Reads a LeaderboardReply from bytes; empty when they are not one.
[[nodiscard]] std::optional<LeaderboardReply> decodeLeaderboardReply(const std::vector<uint8_t>& payload);
// Turns a RunUpload into bytes.
std::vector<uint8_t> encode(const RunUpload& m);
// Turns a RunResult into bytes.
std::vector<uint8_t> encode(const RunResult& m);
// Reads a RunUpload from bytes; empty when they are not one.
[[nodiscard]] std::optional<RunUpload> decodeRunUpload(const std::vector<uint8_t>& payload);
// Reads a RunResult from bytes; empty when they are not one.
[[nodiscard]] std::optional<RunResult> decodeRunResult(const std::vector<uint8_t>& payload);

} // namespace khy::server
