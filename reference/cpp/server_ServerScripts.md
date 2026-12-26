# khy/server/ServerScripts.h

The `scripts` role of khy_server (issue #43, docs/SERVER_HOSTING.md "Scripts"): a game's server scripts run headless, with no GPU and no player of the server's own. The same sandboxed ScriptVM as in a game (khy/ScriptVM.h), with the bindings that make sense on a server:

- `class ServerScripts`: The scripts a game server runs, with the parts they may reach.
- `struct Services`: What the scripts may reach: the physics world, players and more.
- `std::function<void(uint8_t id, const std::string& reason)> kick`: Called to remove a player, with a reason.
- `[[nodiscard]] bool load(std::string* error = nullptr)`: Loads the folder's server scripts. A script that fails is reported and skipped (the others still run); false only when the folder can't be read at all.
- `void tick(float dt, uint64_t tickIndex)`: Once per server tick, before the world steps: the Tick hook and the players' capsules.
- `void update(double now, float dt)`: After the world stepped: Contact hooks, timers, net messages, Think, and the replicated bodies for the next snapshot.
- `void shutdown()`: Shutdown hook, then everything the scripts made goes
- `std::string saveWorld() const`: World saves (DedicatedServer's worldSave, docs/SERVER_HOSTING.md "Saves"). Each spawn has a key: its script's file name and how many that script had spawned before it ("sv_level.lua#3"). saveWorld()     what the scripts spawned and is still there: its description, where it lies and how it moves, and for a breakable the bonds that broke and where its pieces lie (JSON). restoreWorld()  before load(): a spawn whose key is in the save takes its saved state (the crate lies where it lay, the wall is broken as it was); saved objects no script spawns again by the end of Init (what players built during play) are rebuilt for their script, which gets the Restore(id, kind, key) hook.
- `[[nodiscard]] bool restoreWorld(const std::string& json, std::string* error = nullptr)`: false: not a world save
- `size_t restoredCount() const`: spawns that took their saved state
- `void playerJoined(uint8_t id, const std::string& name)`: From the server: a player came or went; a script message or call arrived (kinds script_net::kScriptEvent, kScriptCall, and the synced tables' net::kTableSubscribe / kTableUnsubscribe).
- `void playerLeft(uint8_t id)`: Drops the player's watches and capsule, then runs PlayerLeave(id, name).
- `void netMessage(const net::GameEventMsg& e)`: Routes a call or table message; a script message (name \0 value) waits for the NetMessage hook.
- `std::string command(const std::string& cmd, const std::string& arg)`: Console: "scripts" (their state), "reload [file]", "lua <code>".
- `std::function<void(const std::string& line)> log`: What the server's log shows (print, khy.log, errors).
- `std::function<void(const std::string& line)> warn`: 
- `ScriptVM& vm()`: The script engine.
- `size_t bodyCount() const`: How many bodies there are.
- `ScriptBreakables* breakables()`: null without a world
- `std::vector<std::string> scripts() const`: loaded file names
