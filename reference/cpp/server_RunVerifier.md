# khy/server/RunVerifier.h

Verified runs (docs/DETERMINISM.md "Verifying a run", docs/ANTI_CHEAT.md "Verified runs"): a player uploads a replay, the server plays it with the game itself in verify mode, and only a run the replay earns again goes on the board. The score and the setup it was set in (track, laps) come from the replay's claims, never from the player's message.

- `struct VerifiedBoard`: One board that only takes verified runs.
- `struct VerifySettings`: How the server checks a run: the game to run and the boards that are verified.
- `const VerifiedBoard* find(const std::string& board) const`: A verified board by name, or null.
- `struct VerdictClaim`: The parts of a verdict file (ReplayCheck::Verdict::toJson) a board needs.
- `struct VerdictSummary`: The result of a check: whether it was verified, the claims and the reasons.
- `[[nodiscard]] std::optional<VerdictSummary> parseVerdict(const std::string& json, std::string* error = nullptr)`: Reads a verdict from JSON; none (with a reason) when it is wrong.
- `[[nodiscard]] std::optional<int32_t> scoreOnBoard(const VerifiedBoard& board, const std::vector<VerdictClaim>& claims, std::string& why)`: The run's score on this board from its confirmed claims: the best of its score claims whose setup (`require`) matches. nullopt and `why` when none does.
- `class RunVerifier`: The queue: runs wait in order, `jobs` of them verify at once on worker threads, each in its own process. Results are collected with poll().
- `enum class Outcome : uint8_t`: Whether a run's score stands.
- `struct Result`: One finished verify: whose run, which board, the outcome and its score or reason.
- `uint32_t submit(int player, const std::string& playerName, const std::string& board, const std::string& replayText, std::string& why)`: Queues a run: its id, or 0 and `why` (unknown board, too big, queue full, not a replay, no claim for this board). Cheap checks only.
- `std::vector<Result> poll()`: the verifies finished since the last poll
- `size_t waiting() const`: runs queued, not started
- `size_t running() const`: verifies running now
- `const VerifySettings& settings() const`: the settings it was made with
