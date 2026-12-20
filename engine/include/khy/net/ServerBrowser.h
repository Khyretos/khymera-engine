#pragma once

#include "khy/server/Directory.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace khy::net {

// Row 83: what a server list shows and joins, the same for every screen that lists servers (NetModule's
// Network panel, the game menu's "Play online" page, KHY_NET=list). Pure logic: no sockets, no UI.

// One server a directory listed, as a menu row: its words, and why it can't be joined ("" = it can).
struct ServerChoice {
    std::string label;  // "Beach  2/8", with "(password)" when it asks for one
    std::string why;    // "" or why Join is off: "newer version", "older version", "full", "needs a password", "no browser players"
    size_t index = 0;   // the server's place in the list it came from
    // True when Join may be pressed.
    bool joinable() const { return why.empty(); }
};

// The rows for `servers`, in the directory's order. `ourProtocol` is net::kProtocolVersion; `havePassword` is true when the
// player set a password (a server that asks for one is joinable only then); `udp` is false for a browser build, which can join
// only servers that take browser players.
std::vector<ServerChoice> serverChoices(const std::vector<server::DirectoryEntry>& servers, uint32_t ourProtocol, bool havePassword, bool udp);

// KHY_NET=list[:NAME]: the server to join from `servers`: the first joinable one, or with `name` the first joinable one of that
// name (letter case ignored). -1 when there is none; `why` then says so in words.
int pickListedServer(const std::vector<server::DirectoryEntry>& servers, const std::string& name, uint32_t ourProtocol, bool havePassword,
                     bool udp, std::string* why = nullptr);

// "address:port" for a join, with an IPv6 address in brackets ("[::1]:27960").
std::string joinAddressText(const std::string& address, uint16_t port);

} // namespace khy::net
