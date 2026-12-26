# khy/server/RunSender.h

Sends a run to a khy_server's verified board from inside a game (docs/SERVER_HOSTING.md "Verified runs"): its own connection, so a game that plays offline can still send a time trial. Call update() every frame; it never blocks. khy_send_run uses it too.

- `class RunSender`: Sends a run to a server's verified board from inside a game.
- `enum class State : uint8_t`: Where it is: idle, connecting, sending, verifying and so on.
- `[[nodiscard]] bool start(const std::string& address, const std::string& gameId, const std::string& playerName, const std::string& board, const std::string& replayText, std::string* error = nullptr)`: "host:port" (or host: port 27960). false and `error` when the address is no good; the rest (connecting, refusals) shows in state().
- `void update(double now)`: seconds, any clock that goes up
- `void cancel()`: disconnects; a send in progress goes back to Idle
- `State state() const`: Where it is.
- `bool busy() const`: True while it is working.
- `const RunResult& result() const`: Verified / Rejected / Refused: what the server said
- `std::string statusText() const`: One line for the player: "Sending 40%", "Verified: 0:36.816, 1st".
- `const std::string& board() const`: the board start() was given
- `std::string boardSlug(const std::vector<std::string>& parts)`: A board name from a game's own words ("Kompas Speedway", "oval race", 3): "kompas-speedway-oval-race-3", at most 32 characters.
