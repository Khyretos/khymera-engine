# khy/net/RollbackLink.h

Rollback over a real connection (ENG-F55, docs/NETWORKING.md "Rollback"): khy/Rollback.h does the guessing and re-running, this puts it on an ITransport so two (up to eight) machines can play, and anyone else can watch.

- `struct RollbackLinkConfig`: The settings of the link: the rollback settings and the connection.
- `struct RollbackLinkEvent`: Something that happened in the match: joined, started, ended and so on.
- `enum class Kind : uint8_t`: What happened.
- `class RollbackLink`: Rollback over a real connection: it gathers the players, starts the match and swaps inputs.
- `enum class Phase : uint8_t`: Where the link is: idle, connecting, lobby, playing, spectating or ended.
- `enum class Tick : uint8_t`: What a tick did: advanced a frame, waited, and so on.
- `bool host(uint16_t port, const std::string& name, std::string* error = nullptr)`: Seat 0, waiting for config.rollback.players - 1 guests.
- `[[nodiscard]] bool listen(const std::string& name)`: Seat 0 on a transport the caller already made listen (host() it with room for players - 1 + maxSpectators peers): matchmaking hosts on the socket the relay saw.
- `bool join(const std::string& address, uint16_t port, const std::string& name, bool spectate = false, std::string* error = nullptr)`: A seat (or, with `spectate`, or when the match is full or running, a place to watch).
- `void update()`: Every frame (or every tick): sends and receives. Cheap.
- `Tick tick(const Bytes& localInput)`: One fixed tick of the game: the local input in, the game advanced (players), or the next confirmed frames run (spectators). The input is ignored for spectators.
- `void hold()`: A tick without a new frame: corrections are still made and packets still sent, so the others keep hearing this machine (the end of a match, a pause every player agreed on).
- `void leave()`: Says goodbye to every peer (host) or to the host (guest), sends it, and goes back to Idle. Does nothing when idle.
- `Phase phase() const`: Where the link is.
- `bool isHost() const`: True when this machine hosts.
- `int seat() const`: -1: spectator or not in a match
- `int players() const`: How many seats the match has (config.rollback.players).
- `uint64_t seed() const`: The match's random seed: the host's config.seed, handed to everyone with Start.
- `const std::vector<std::string>& names() const`: by seat, once known
- `int spectators() const`: host: watching now
- `int frame() const`: the frame about to be simulated (spectator: watched)
- `int framesWatched() const`: Spectator: how many frames the last tick() ran.
- `int spectatorBacklog() const`: Spectator: how many complete frames have arrived and wait to be run.
- `float rttMs() const`: to the host (guest), the slowest guest (host)
- `const RollbackSession* session() const`: The rollback session of a player in a match; nullptr otherwise.
- `const RollbackStats* stats() const`: The session's rollback stats; nullptr without a session.
- `uint64_t skippedTicks() const`: How many ticks were given up for frame pacing (Tick::Skipped).
- `std::vector<RollbackLinkEvent> takeEvents()`: The joined/started/left/desync/... events since the last call, oldest first; the list is emptied.
- `const std::vector<std::vector<Bytes>>& inputLog() const`: Every frame's inputs once every player's is known (players and spectators alike), from frame 0: a recording of the match. inputLog()[f][seat].
- `int loggedFrames() const`: The frames of inputLog() that are complete (every seat known). Frames above are partly known.
