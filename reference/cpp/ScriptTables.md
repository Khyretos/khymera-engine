# khy/ScriptTables.h

Synced tables for Lua (docs/SCRIPTING.md "Synced tables"): the server's scripts keep tables of rows, every player's scripts watch them and are told what changed (khy/net/SyncedTables.h does the work).

- `class ScriptTables`: Synced tables for Lua.
- `struct Link`: How scripts reach the tables: where they live and how to send.
- `std::function<bool()> serves`: the tables live here (server, host, offline)
- `std::function<bool()> online`: connected to a server that has them (a client)
- `std::function<void(uint16_t kind, const std::vector<uint8_t>&)> sendToServer`: 
- `std::function<void(int player, const std::vector<uint8_t>&)> sendToPlayer`: kTableRows
- `void bind()`: net.table, net.watch
- `void received(uint16_t kind, int fromPlayer, const std::vector<uint8_t>& payload)`: From the network (the owner routes kTableSubscribe / kTableUnsubscribe / kTableRows here).
- `void playerLeft(int player)`: A player left: the server forgets their watches.
- `void update()`: Follows the role (hosting, joined, offline), sends what changed, and runs the watchers' callbacks.
- `void release(const std::string& source)`: a script unloaded: its tables and watches go
- `net::TableServer& server()`: for all-or-nothing calls
- `std::function<void(const std::string& line)> warn`: 
