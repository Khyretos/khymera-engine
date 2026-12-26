# khy/server/DedicatedServer.h

The heart of khy_server (docs/SERVER_HOSTING.md): a headless game server with the roles its ServerConfig names, its access list, leaderboards and console commands. khy_server's main() adds the config layers, signals and stdin; tests drive this class directly over a LoopbackTransport. Built with KHY_ENABLE_NET.

- `class DedicatedServer`: A game server with no window, plus the roles it can have: directory, leaderboard and relay.
- `void setRawSocket(net::RawSocket* socket)`: The game socket's side door for join codes (config().relay): the EnetTransport in khy_server. Set before start().
- `bool leaderboardLinked() const`: Linked to the shared leaderboard server (config().leaderboardServer).
- `size_t serviceCount() const`: leaderboard server: game servers linked to it
- `[[nodiscard]] bool start(std::vector<std::string>& errors)`: Loads the save folder's files and the scene, opens the sockets. false: it can't run; `errors` says why. Problems it can run with (a damaged ban entry) are logged as warnings.
- `void update(double now)`: One pass at `now` (seconds): script ticks, the game, the link, relay and directory, then position tracking, autosave and backups when due.
- `void stop(const std::string& reason = "")`: Tells the players, saves, closes. Safe to call twice.
- `bool stopRequested() const`: Whether the console asked to stop (stop, quit, exit).
- `std::string command(const std::string& line)`: One console line ("help" lists them); what to print back.
- `[[nodiscard]] bool save(std::string* error = nullptr)`: Saves access, leaderboards, players and the world now; false with `error`.
- `std::string backup(std::string* error = nullptr)`: A copy of the store in <saveDir>/backups now, keeping the newest config().backups; the file's path, or "" with `error`.
- `struct PlayerRecord`: What the server remembers of each player who has been here (collection "players", key: the folded name; docs/SERVER_HOSTING.md "Saves").
- `[[nodiscard]] std::optional<PlayerRecord> playerRecord(const std::string& name)`: The record of a player by name, if one exists.
- `std::optional<PlayerRecord> playerToChange(const std::string& name)`: the record or a new one; nullopt: it can't be read, so don't write it
- `std::function<void(const std::string& line)> log`: info
- `std::function<void(const std::string& line)> warn`: something to look at
- `const ServerConfig& config() const`: The settings.
- `net::NetServer* game()`: The game server, or null when it has none.
- `ServerAccess& access()`: Who may enter.
- `Leaderboard& leaderboards()`: The leaderboards.
- `RunVerifier* verifier()`: verified boards (config.verify), else null
- `const DirectoryService* directory() const`: The directory role (null without it).
- `size_t collisionBodies() const`: How many collision bodies the scene loaded (for move checks).
- `ServerScripts* scripts()`: the scripts role (null without it)
- `RigidWorld* world()`: physics and scripts roles
- `storage::Store* store()`: Where this server keeps data (config().storage); games and future roles (#45) use it.
- `DirectoryEntry directoryEntry() const`: what it tells directories
- `const net::ServerIdentity& identity() const`: Every connection is encrypted (khy/net/SecureTransport.h) with this server's key, kept in saveDir/server.key.
- `std::string joinCode() const`: "K7M-Q2P@relay.example.org" once a relay gave one; "" before.
- `std::string relayedAddress(const std::string& host, uint16_t port) const`: A relayed player's real address, by the relay port they come from.
- `const RelayService* relay() const`: the relay role
