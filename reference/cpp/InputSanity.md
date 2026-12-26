# khy/InputSanity.h

Input that no human hand makes (docs/ANTI_CHEAT.md "Rigged controllers and macros"). Rapid-fire mods, macro keys, scripted adapters (Cronus style) and input bots don't need anything installed that we could look for: they arrive as ordinary buttons and sticks. What gives them away is timing. People are noisy: a finger mashing a button drifts by 10-30 ms between presses, a thumb holding a stick half-way jitters. Machines repeat themselves to the millisecond.

- `struct InputSanitySettings`: Pure logic: feed it timestamps from the OS events (SDL's, in seconds), not frame times, or 60 Hz frames make every human look regular.
- `class InputSanity`: Spots input no human makes: too fast, too steady or macros.
- `enum class Kind : uint8_t`: What it found: impossible rate, turbo, macro, steady axis and so on.
- `struct Finding`: One finding: its kind and which control.
- `void button(uint32_t control, bool down, double time)`: A button (key, mouse or pad button) went down or up at `time` (seconds, one monotonic clock for everything fed in).
- `void axis(uint32_t control, float value, double time)`: An axis moved to `value` (-1..1) at `time`. Feeding only changes (SDL's motion events) is right: call update() every frame so a value that never changes is still timed.
- `void reaction(double seconds, double time)`: How long after the game showed a cue the player answered it (seconds; negative = anticipated, ignored).
- `void update(double time)`: Judges axes that haven't changed since their last event.
- `const std::deque<Finding>& findings() const`: newest last, at most 64
- `size_t count(Kind kind) const`: findings of one kind so far
- `size_t total() const`: findings of every kind so far
- `float suspicion() const`: 0 (nothing seen) .. 1 (strong evidence), from the findings so far.
- `void reset()`: 
- `std::function<void(const Finding&)> onFinding`: each new finding, as it happens
- `const char* toString(InputSanity::Kind kind)`: The kind's name.
