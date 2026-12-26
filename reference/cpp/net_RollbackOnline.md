# khy/net/RollbackOnline.h

A rollback match over the internet in a few calls (ENG-F55, F58; docs/NETWORKING.md "Rollback"). It puts RollbackLink on a real socket: ENet over UDP, every packet encrypted (SecureTransport), lag and loss to try it with (ConditionedTransport), and the relay for the three ways in:

- `struct RollbackOnlineConfig`: The settings of an online match: the link, the relay and matchmaking.
- `class RollbackOnline`: A rollback match over the internet in a few calls.
- `bool host(const std::string& name, std::string* error = nullptr)`: Hosts a match.
- `bool join(const std::string& addressOrCode, const std::string& name, bool spectate = false, std::string* error = nullptr)`: Joins a match by address or code, to play or watch.
- `bool findMatch(const std::string& name, int rating, std::string* error = nullptr)`: Looks for a match with a player of a similar rating.
- `void update(double now)`: Keeps it running; call every frame with the time.
- `void leave()`: Leaves the match.
- `RollbackLink* link()`: The match, once hosting or joining (nullptr while a code is looked up or a match searched).
- `const RollbackLink* link() const`: the match (read only)
- `const std::string& status() const`: a line for the UI: hosting, searching, why it failed
- `std::string joinCode() const`: hosting through a relay: what friends type ("K7M-Q2P@relay")
- `uint16_t port() const`: the UDP port in use
- `bool searching() const`: looking for a match (findMatch)
- `bool busy() const`: anything going on
- `bool playingTape() const`: playing a replay back (no network)
- `RollbackOnlineConfig& config()`: The settings, to change.
