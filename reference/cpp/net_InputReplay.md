# khy/net/InputReplay.h

Server-side input replay (docs/NETWORKING.md "Input replay", #28), the model of competitive shooters: a client sends its inputs, not where its player is; the server runs every player's movement from those inputs, so its players are exactly as fast as the game allows. The client still moves its own player the moment you press (prediction), keeps what it did, and when the server's answer for an old input disagrees, it goes back to that input, takes the server's position and replays every input since (rewind and replay). With a fair client and the same level both sides agree and nothing is ever corrected.

- `InputFrame quantize(const InputFrame& in)`: The input exactly as the other side will see it (the wire's precision): the client steps with this, so both sides run the same numbers.
- `class Rewindable`: A player's movement that can go back in time.
- `virtual void step(const InputFrame& in, float dt) = 0`: One fixed tick of movement from `in`.
- `virtual void save(size_t slot) = 0`: Keep the state as it is now in history slot `slot`, or go back to it.
- `virtual void load(size_t slot) = 0`: back to what save(slot) kept
- `virtual NetPlayerState state() const = 0`: What others see of it (and what the client compares).
- `virtual void correct(const NetPlayerState& server) = 0`: The server says it was like this (where, how fast, which movement state): take that.
- `class InputQueue`: Server: one player's inputs, played in the order they were made, at most one per server tick on average. Each server tick (beginTick) earns the player one input; an input not here yet is waited for (the player stands still on the server a moment, nothing is guessed), and when late ones come in a bunch the saved-up ticks play them (up to maxCredit), so the server runs exactly the inputs the client predicted with and a laggy connection costs latency, not corrections. A client can't get more than that however fast it sends: a sped-up clock only fills the queue, whose oldest inputs are then skipped (their presses carry over to the next, so a jump is never lost). An input lost for good is waited for `gapWait` ticks, then skipped.
- `bool push(const InputFrame& in)`: False: dropped (older than the last played, a duplicate, or not finite).
- `void beginTick()`: Once per server tick, before next().
- `bool next(InputFrame& out)`: The next input to play now, if one may be: call until false.
- `[[nodiscard]] bool started() const`: the first input has been played
- `uint32_t lastPlayed() const`: The tick of the last input played: what the server's state is "after".
- `size_t buffered() const`: inputs waiting to be played
- `class Prediction`: Client: runs the local player ahead of the server and puts it right when the server disagrees.
- `InputFrame tick(InputFrame in, float dt)`: One fixed tick: `in` (tick number filled in, quantized) moves the player now. Returns the input as sent.
- `bool acknowledge(uint32_t tick, const NetPlayerState& server)`: The server's state after our input `tick`. If ours was more than `tolerance` away, or in another movement state (NetPlayerState:: state: a vault the server didn't do): back to then, the server's version, and every input since replayed. True when that happened.
- `std::vector<InputFrame> unacknowledged(size_t max) const`: Inputs the server hasn't acknowledged, oldest first, the newest `max` (sent every tick: a lost packet's inputs ride in the next).
- `glm::vec3 visualOffset() const`: A correction moves the player at once; drawing it at position + visualOffset() hides the jump (the offset fades over `smoothing` s).
- `uint32_t nextTick() const`: the tick number tick() gives next
- `uint32_t lastAcknowledged() const`: the newest tick the server answered
