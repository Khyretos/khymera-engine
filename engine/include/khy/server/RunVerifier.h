#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace khy::server {

// Verified runs (docs/DETERMINISM.md "Verifying a run", docs/ANTI_CHEAT.md
// "Verified runs"): a player uploads a replay, the server plays it with the
// game itself in verify mode, and only a run the replay earns again goes on
// the board. The score and the setup it was set in (track, laps) come from
// the replay's claims, never from the player's message.

// One board that only takes verified runs.
struct VerifiedBoard {
    std::string board;      // the leaderboard board
    std::string score;      // the claim holding the score, e.g. "finish.s0"
    double scale = 1000.0;  // claim value x scale = the board's whole-number score (1000: seconds -> ms)
    bool lowerIsBetter = true;
    // Claims the run must have made, with these values, before its score
    // claim (the most recent one of each key counts): the track, the laps.
    std::map<std::string, std::string> require;
};

// How the server checks a run: the game to run and the boards that are verified.
struct VerifySettings {
    // The game, verifying: argv, the program first. The server adds
    // KHY_REPLAY=<run> and KHY_REPLAY_VERIFY=<verdict> to its environment.
    std::vector<std::string> command;
    std::map<std::string, std::string> env; // more of it (KHY_MAIN_MENU=0, VK_ICD_FILENAMES on a GPU-less box)
    uint16_t jobs = 1;             // runs verified at once
    uint16_t timeoutSeconds = 300; // a verify that takes longer is killed and the run rejected
    uint32_t maxReplayKB = 2048;   // bigger uploads are refused
    uint16_t queue = 32;           // runs waiting at most; more are refused until it drains
    bool keepRuns = true;          // keep accepted runs in <saveDir>/runs (rejected ones always stay, for review)
    std::vector<VerifiedBoard> boards;

    // A verified board by name, or null.
    const VerifiedBoard* find(const std::string& board) const;
};

// The parts of a verdict file (ReplayCheck::Verdict::toJson) a board needs.
struct VerdictClaim {
    uint64_t frame = 0;
    std::string key, value;
    bool confirmed = false;
};
// The result of a check: whether it was verified, the claims and the reasons.
struct VerdictSummary {
    bool verified = false;
    std::vector<VerdictClaim> claims;
    std::vector<std::string> problems;
};
// Reads a verdict from JSON; none (with a reason) when it is wrong.
[[nodiscard]] std::optional<VerdictSummary> parseVerdict(const std::string& json, std::string* error = nullptr);

// The run's score on this board from its confirmed claims: the best of its
// score claims whose setup (`require`) matches. nullopt and `why` when none does.
[[nodiscard]] std::optional<int32_t> scoreOnBoard(const VerifiedBoard& board, const std::vector<VerdictClaim>& claims, std::string& why);

// The queue: runs wait in order, `jobs` of them verify at once on worker
// threads, each in its own process. Results are collected with poll().
class RunVerifier {
public:
    // Whether a run's score stands.
    enum class Outcome : uint8_t { Verified, Rejected };
    // One finished verify: whose run, which board, the outcome and its score or reason.
    struct Result {
        uint32_t id = 0;
        int player = -1;
        std::string playerName, board;
        Outcome outcome = Outcome::Rejected;
        int32_t score = 0;  // Verified: the board's score
        std::string reason; // Rejected: why, for the player and the log
        double seconds = 0; // how long the verify took
        std::string replayPath; // where the run's replay was kept
    };

    // Starts settings.jobs workers; runs are kept as replay files in `runsDir` (made if needed).
    RunVerifier(VerifySettings settings, std::string runsDir);
    ~RunVerifier(); // kills verifies still running
    RunVerifier(const RunVerifier&) = delete;
    RunVerifier& operator=(const RunVerifier&) = delete;

    // Queues a run: its id, or 0 and `why` (unknown board, too big, queue
    // full, not a replay, no claim for this board). Cheap checks only.
    uint32_t submit(int player, const std::string& playerName, const std::string& board, const std::string& replayText, std::string& why);
    std::vector<Result> poll();             // the verifies finished since the last poll
    size_t waiting() const;                 // runs queued, not started
    size_t running() const;                 // verifies running now
    const VerifySettings& settings() const; // the settings it was made with

private:
    struct State;
    std::unique_ptr<State> m;
};

} // namespace khy::server
