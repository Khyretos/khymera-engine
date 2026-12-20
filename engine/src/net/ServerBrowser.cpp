#include "khy/net/ServerBrowser.h"

#include <algorithm>
#include <cctype>

namespace khy::net {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Why `e` can't be joined from here, or "".
std::string whyNot(const server::DirectoryEntry& e, uint32_t ourProtocol, bool havePassword, bool udp) {
    if (e.protocol != ourProtocol) return e.protocol > ourProtocol ? "newer version" : "older version";
    if (e.maxPlayers > 0 && e.players >= e.maxPlayers) return "full";
    if (!udp && !e.browsers) return "no browser players";
    if (e.password && !havePassword) return "needs a password";
    return {};
}

} // namespace

std::vector<ServerChoice> serverChoices(const std::vector<server::DirectoryEntry>& servers, uint32_t ourProtocol, bool havePassword, bool udp) {
    std::vector<ServerChoice> rows;
    rows.reserve(servers.size());
    for (size_t i = 0; i < servers.size(); ++i) {
        const server::DirectoryEntry& e = servers[i];
        ServerChoice c;
        c.index = i;
        c.label = (e.name.empty() ? joinAddressText(e.address, e.port) : e.name) + "  " + std::to_string(e.players) + "/" +
                  std::to_string(e.maxPlayers) + (e.password ? "  (password)" : "");
        c.why = whyNot(e, ourProtocol, havePassword, udp);
        rows.push_back(std::move(c));
    }
    return rows;
}

int pickListedServer(const std::vector<server::DirectoryEntry>& servers, const std::string& name, uint32_t ourProtocol, bool havePassword,
                     bool udp, std::string* why) {
    const std::string wanted = lower(name);
    std::string firstWhy;
    bool named = false;
    for (size_t i = 0; i < servers.size(); ++i) {
        if (!wanted.empty() && lower(servers[i].name) != wanted) continue;
        named = true;
        const std::string w = whyNot(servers[i], ourProtocol, havePassword, udp);
        if (w.empty()) return static_cast<int>(i);
        if (firstWhy.empty()) firstWhy = "'" + servers[i].name + "': " + w;
    }
    if (why) {
        if (servers.empty()) *why = "the list is empty";
        else if (!wanted.empty() && !named) *why = "no server called '" + name + "' in the list";
        else *why = "none can be joined (" + firstWhy + ")";
    }
    return -1;
}

std::string joinAddressText(const std::string& address, uint16_t port) {
    const bool v6 = !address.empty() && address.find(':') != std::string::npos && address.front() != '[';
    return (v6 ? "[" + address + "]" : address) + ":" + std::to_string(port);
}

} // namespace khy::net
