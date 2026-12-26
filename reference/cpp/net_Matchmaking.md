# khy/net/Matchmaking.h

Matchmaking (ENG-F58, docs/SERVER_HOSTING.md "Matchmaking"): press "Find a match" and play someone of about your skill, with no server that runs the game. The relay (khy_server --roles relay) keeps a queue per game, mode and match size; it puts players with close ratings together (the window widens the longer they wait), seat 0 hosts and gets a join code from the same relay, and the others join that code. So the match itself is an ordinary hosted game or rollback match (khy/net/RollbackLink.h), through a hole punch or the relay.

- `struct MatchRequest`: What to look for: the relay, the game and the rating.
- `class MatchSearch`: Looks for a match through a relay.
- `enum class State : uint8_t`: Where the search is: idle, searching, matched and so on.
- `[[nodiscard]] bool start(const MatchRequest& request, double now, std::string* error = nullptr)`: Starts a search.
- `void update(double now)`: Keeps it running; call every frame with the time.
- `void onDatagram(const std::string& host, uint16_t port, const std::vector<uint8_t>& data)`: Gives it an answer that arrived from the relay.
- `void setHostCode(const std::string& code)`: Seat 0: the join code it got by hosting; the relay hands it to the others.
- `void cancel()`: Leave the queue (or the match, before it started): the relay forgets the ticket at once.
- `void finish()`: The match is on (everyone joined): stop talking to the matchmaker.
- `State state() const`: Where the search is.
- `const std::string& status() const`: for the UI
- `const std::string& error() const`: why it failed
- `int seat() const`: matched: this player's seat (0 hosts)
- `const std::vector<std::string>& names() const`: matched: everyone's names, by seat
- `const std::string& hostCode() const`: the host's join code ("" until it is known)
- `std::string joinText() const`: What to type to join the host: "K7M-Q2P@relay".
- `int searching() const`: players in this queue
- `double waited(double now) const`: seconds searched
