# khy/net/Storm.h

Network storm test (row 80, docs/NETWORKING.md "Storm test"): the pure logic behind tools/khy_storm, which hosts game servers and throws thousands of headless bot players and bad traffic at them. Here: what a bot does at any moment, the tick meter that says whether a server keeps its budget, the garbage datagrams of the bad-traffic mode, and the report lines. No sockets: tests run all of it.

- `struct StormBotSettings`: How the bots move. Every bot walks between points of its own inside a circle, at its own pace, jumps now and then and plays an animation state to match (idle, walk, run, jump, emote). All of it follows from the seed and the time, so a run can be repeated exactly.
- `enum class StormAnim : uint8_t`: Animation states a bot reports in NetPlayerState::state.
- `NetPlayerState stormBotState(uint32_t seed, double t, const StormBotSettings& settings = {})`: Where bot `seed` is and what it is doing at `t` seconds since it joined. Positions, velocities and yaw agree with each other (velocity is the path's own slope), so the server's movement check never refuses one.
- `class TickMeter`: Tick times of a server against its budget (1000 / tick rate ms).
- `struct Summary`: 
- `void add(double ms)`: One tick took `ms`.
- `Summary take()`: The ticks since the last take(), summed up; starts a new window.
- `double budgetMs() const`: 
- `std::vector<uint8_t> stormGarbage(uint32_t seed, uint32_t n, size_t minBytes = 1, size_t maxBytes = 600)`: One junk datagram for the bad-traffic mode, number `n` of a run with `seed`: random lengths between minBytes and maxBytes (capped at 1400), and the first byte walks through every value so every message parser on the far side gets its turn. Some are all zeros, some all 0xFF.
- `struct StormBotWindow`: What the bots saw in one report window.
- `std::string stormBotJson(const std::string& label, double time, const StormBotWindow& w)`: Report lines, one JSON object each (the --report file) and a short line for the console. No addresses: the reports get posted.
- `std::string stormBotText(const StormBotWindow& w)`: 
- `struct StormServerWindow`: What one server saw in a report window: its ticks and players.
- `std::string stormServerJson(const std::string& label, double time, const StormServerWindow& w)`: The window as one line of JSON, for the report file.
- `std::string stormServerText(const StormServerWindow& w)`: The window as one line of text, for the log.
