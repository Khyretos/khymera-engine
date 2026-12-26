# khy/LoadProgress.h

What the load screen's bar shows while a game starts (task 217: "sometimes I think the PC or command froze and I end up cancelling"). The start is a list of steps (each module's init(), in order); each step's share of the bar is how long it took last time (remembered in a small text file), so the bar moves at an even pace on the second start, and a step that says how far it is (Application::reportLoading) fills its own share. The bar shown never goes back and eases towards the real value, and while nothing new comes in it creeps a little towards the end of the step, so it always visibly moves.

- `class LoadProgress`: Pure logic: unit-tested (tests/test_load_progress.cpp).
- `void begin(const std::vector<std::string>& steps, const std::map<std::string, double>& lastMs = {})`: The steps and how long each took last time (ms; missing or 0: a guess).
- `void step(size_t index)`: Step `index` starts.
- `void sub(float fraction, const std::string& what = {})`: How far the current step is, 0..1, and what it is doing ("Building the town").
- `void finished(size_t index, double ms)`: How long step `index` took, measured by the caller (for next time).
- `float fraction() const`: The real fraction of the whole start, 0..1.
- `float shown(float dt)`: The bar: eased and creeping, never going back. Call once a drawn frame.
- `const std::string& label() const`: The line under the bar: the step's words, or the step's name.
- `bool saidWords() const`: True when the label is a module's own words (sub() with words), not the step's name.
- `size_t current() const`: the step now, from 0
- `size_t steps() const`: how many steps there are
- `const std::map<std::string, double>& measured() const`: Each step's time this start, for the file; and that file's text and back.
- `static std::string save(const std::map<std::string, double>& ms)`: "khy-load-times 1", then "<ms> <name>" lines
- `static std::map<std::string, double> load(const std::string& text)`: empty for other text; bad lines skipped
