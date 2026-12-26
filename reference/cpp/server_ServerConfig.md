# khy/server/ServerConfig.h

What a khy_server runs with (docs/SERVER_HOSTING.md "Run one"). Layers, later winning: defaults, server.json, KHY_SERVER_* environment variables (Docker), command-line flags. Nothing here ever writes the file back: what the owner typed stays as they typed it.

- `struct ServerConfig`: What a khy_server runs with (docs/SERVER_HOSTING.md "Run one"). Layers, later winning: defaults, server.json, KHY_SERVER_* environment variables (Docker), command-line flags. Nothing here ever writes the file back: what the owner typed stays as they typed it.
- `struct CrashSettings`: crashes role: crash reports players' games send (server.json "crashes"; docs/CRASH_REPORTS.md).
- `bool hasRole(const std::string& role) const`: True when the server has the role.
- `bool hasGameSocket() const`: Players join (UDP `port`) when any of players, physics, leaderboard scripts or crashes is on; a directory or a relay alone has no players.
- `[[nodiscard]] bool loadJson(const std::string& text, std::vector<std::string>& errors)`: Each returns false and appends "where: what" lines to `errors` for what it couldn't use; what it could use is applied either way.
- `bool loadFile(const std::string& path, std::vector<std::string>& errors)`: a missing file is fine: defaults
- `bool applyEnv(const std::function<const char*(const char*)>& getenv, std::vector<std::string>& errors)`: KHY_SERVER_NAME, _GAME, _PORT, _MAX_PLAYERS ... from `getenv` (empty = unset).
- `bool applyArgs(const std::vector<std::string>& args, std::vector<std::string>& errors)`: argv without the program name: --name X --port N --max-players N --password X --game X --roles a,b --scene X --save-dir X --public --directory host:port (repeatable) --directory-port N --client-scores --fog-of-war --storage URL --scripts DIR --relay host[:port] --relay-port N --relay-slots N --backups N --backup-minutes N --no-world-save --no-return --leaderboard-server host[:port] (the key: server.json or KHY_SERVER_SERVICE_KEY only) --config path (read by the caller first) --help.
- `bool validate(std::vector<std::string>& errors) const`: The whole thing sane together (ports, roles known, a physics role with a scene that exists is the caller's to check).
- `std::string describe() const`: Multi-line summary for the log; the password as *** .
- `static const std::vector<std::string>& knownRoles()`: The roles a server knows.
- `static std::string usage()`: Help text for the command line.
- `bool splitHostPort(const std::string& s, std::string& host, uint16_t& port)`: "host:port" -> parts (IPv4, names). False when it isn't one.
