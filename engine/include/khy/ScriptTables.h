#pragma once

// Synced tables for Lua (docs/SCRIPTING.md "Synced tables"): the server's
// scripts keep tables of rows, every player's scripts watch them and are
// told what changed (khy/net/SyncedTables.h does the work).
//
//   -- sv_courts.lua (the host, a server, or alone)
//   local courts = net.table("courts")
//   courts:set(3, { court = 3, players = { "Kees" }, score = "15-0" })
//   courts:remove(3)
//
//   -- any script
//   local view = net.watch("courts", { court = 3 }, function(event, key, row, old)
//       -- event: "insert", "update", "delete", "ready" (the first rows are in), "error"
//   end)
//   view:rows()  view:get(3)  view:ready()  view:count()  view:stop()
//
// Keys are whole numbers or strings; rows are what net.send carries (at
// most TableLimits::maxRowBytes encoded). Filters compare a row's
// top-level fields for equality (3 and 3.0 are the same). A table belongs
// to the script that made it: reloading that script empties it, and only
// the differences reach the watchers. Changes a net.call handler made are
// undone with the rest of it (ScriptCalls "all or nothing").

#include "khy/net/SyncedTables.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// Synced tables for Lua.
class ScriptTables {
// How scripts reach the tables: where they live and how to send.
public:
    struct Link {
        std::function<bool()> serves;  // the tables live here (server, host, offline)
        std::function<bool()> online;  // connected to a server that has them (a client)
        std::function<void(uint16_t kind, const std::vector<uint8_t>&)> sendToServer;
        std::function<void(int player, const std::vector<uint8_t>&)> sendToPlayer; // kTableRows
    };

    ScriptTables(ScriptVM& vm, Link link, net::TableLimits limits = {});
    ~ScriptTables();
    ScriptTables(const ScriptTables&) = delete;
    ScriptTables& operator=(const ScriptTables&) = delete;

    void bind(); // net.table, net.watch

    // From the network (the owner routes kTableSubscribe / kTableUnsubscribe
    // / kTableRows here).
    void received(uint16_t kind, int fromPlayer, const std::vector<uint8_t>& payload);
    // A player left: the server forgets their watches.
    void playerLeft(int player);
    // Follows the role (hosting, joined, offline), sends what changed, and
    // runs the watchers' callbacks.
    void update();
    void release(const std::string& source); // a script unloaded: its tables and watches go

    net::TableServer& server() { return m_server; } // for all-or-nothing calls
    std::function<void(const std::string& line)> warn;

private:
    // Where rows come from: nowhere (offline), this machine's server (host) or the host.
    enum class Source : uint8_t { None, Local, Remote };
    // One net.watch: its callback and the script that made it.
    struct View {
        int ref = 0; // callback (0: none)
        std::string source;
    };
    // Sends what the server has queued: the local client's share straight in, the rest over the link.
    void flush();
    // The Lua value at `index` as a row: all of it encoded, plus its top-level
    // string-keyed scalars as filter fields; false (and `error`) when too big or unsupported.
    bool rowFromLua(lua_State* L, int index, net::TableRow& row, std::string& error) const;
    // A boolean, string or number encoded for filters (3.0 is stored as 3); false for anything else.
    static bool scalar(lua_State* L, int index, std::string& out);
    // A row key: a string or a whole number, else a Lua error naming `what`.
    static bool keyFromLua(lua_State* L, int index, std::string& out, const char* what);
    // The id of the watch passed as argument 1, else a Lua error (stopped or not a watch).
    uint32_t viewArg(lua_State* L, const char* what) const;
    // The name of the table passed as argument 1 (tbl:fn(...)); a Lua error unless this machine serves.
    std::string tableArg(lua_State* L, const char* what) const;

    ScriptVM& m_vm;
    Link m_link;
    net::TableServer m_server;
    net::TableClient m_client;
    Source m_source = Source::None;
    std::map<uint32_t, View> m_views;
    std::map<std::string, std::string> m_owners; // table -> script that made it
};

} // namespace khy
