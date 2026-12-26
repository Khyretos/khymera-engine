# khy/net/ServerBrowser.h

Row 83: what a server list shows and joins, the same for every screen that lists servers (NetModule's Network panel, the game menu's "Play online" page, KHY_NET=list). Pure logic: no sockets, no UI.

- `struct ServerChoice`: One server a directory listed, as a menu row: its words, and why it can't be joined ("" = it can).
- `bool joinable() const`: True when Join may be pressed.
- `std::vector<ServerChoice> serverChoices(const std::vector<server::DirectoryEntry>& servers, uint32_t ourProtocol, bool havePassword, bool udp)`: The rows for `servers`, in the directory's order. `ourProtocol` is net::kProtocolVersion; `havePassword` is true when the player set a password (a server that asks for one is joinable only then); `udp` is false for a browser build, which can join only servers that take browser players.
- `int pickListedServer(const std::vector<server::DirectoryEntry>& servers, const std::string& name, uint32_t ourProtocol, bool havePassword, bool udp, std::string* why = nullptr)`: KHY_NET=list[:NAME]: the server to join from `servers`: the first joinable one, or with `name` the first joinable one of that name (letter case ignored). -1 when there is none; `why` then says so in words.
- `std::string joinAddressText(const std::string& address, uint16_t port)`: "address:port" for a join, with an IPv6 address in brackets ("[::1]:27960").
