# khy/server/Matchmaker.h

The relay's matchmaker (ENG-F58; the player's side and the flow are in khy/net/Matchmaking.h). Pure logic: RelayCore hands it Queue and Leave datagrams with the address they came from and sends what it answers.

- `class Matchmaker`: The relay's matchmaker: it pairs waiting players by rating.
- `struct Settings`: The window of rating, how fast it widens, timeouts and limits.
- `void onQueue(const std::string& host, uint16_t port, const net::relay::Queue& q, double now)`: A player joins the queue.
- `void onLeave(const std::string& host, uint16_t port, const net::relay::Leave& l, double now)`: A player leaves the queue.
- `void update(double now)`: matches, forgets silent tickets, undoes stuck matches
- `std::function<void(const std::string& host, uint16_t port, const std::vector<uint8_t>& data)> send`: Sends a message to a player.
- `std::function<void(const std::string& line)> log`: Writes a line to the log.
- `size_t searching() const`: tickets in a queue
- `size_t matches() const`: matches made and still kept
- `uint64_t matchesMade() const`: matches made since start
- `const Settings& settings() const`: the settings it runs with
