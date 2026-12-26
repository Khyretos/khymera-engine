# khy/StallSampler.h

StallSampler: when a watched piece of work on a thread runs longer than a limit, a helper thread takes stack samples of that thread while it is still stuck, and keeps a count per stack. It is how to find what inside a library call (SDL_PumpEvents: the window system, D-Bus, udev) takes the time, without a debugger or a profiler: the samples name the function the thread was in.

- `class StallSampler`: Samples the stack of a thread stuck in a watched scope (see the top of this file).
- `struct Stack`: One stack and how often slow scopes were caught in it.
- `static StallSampler& get()`: The one sampler (it watches the thread that calls begin(), the main thread for SDL_PumpEvents).
- `void setLimitMs(double ms)`: The limit in ms; 0 turns sampling off. Reads KHY_STALL_SAMPLE the first time get() runs.
- `double limitMs() const`: The time over which a call counts as a stall, in milliseconds (0: off).
- `bool enabled() const`: True when the sampler watches for stalls.
- `static bool supported()`: False where this platform cannot sample another thread's stack.
- `void begin(const char* name)`: Watch one piece of work on the calling thread. Not nested: one scope at a time per sampler.
- `void end()`: 
- `std::vector<Stack> stacks(size_t count = 8) const`: Stacks counted so far, the most sampled first, at most `count`.
- `int slowScopes() const`: How many watched calls went over the limit.
- `int watchedScopes() const`: How many calls are watched.
- `void clear()`: 
- `std::string summary(size_t count = 5) const`: One line per stack, for a log or a report.
- `class Scope`: Watches its own lifetime: begin() when made, end() when it goes, nothing at all while sampling is off.
