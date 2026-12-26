# khy/FrameStats.h

Frame timing for the end-user stress test (docs/ACTION_PLAN.md 1.7): every frame's time, split into named phases ("walk", "crates", "breaking"), summarized the way players compare machines: average fps, 1% low, percentiles, worst frame, and a one-word verdict. Pure data, unit tested in tests/test_frame_stats.cpp; the scenario lives in the game.

- `class FrameStats`: Frame timing for the end-user stress test (docs/ACTION_PLAN.md 1.7): every frame's time, split into named phases ("walk", "crates", "breaking"), summarized the way players compare machines: average fps, 1% low, percentiles, worst frame, and a one-word verdict. Pure data, unit- tested in tests/test_frame_stats.cpp; the scenario lives in the game.
- `struct Frame`: One frame's numbers.
- `struct Summary`: The numbers of one phase: its name, frames, time and slowest frame.
- `void beginPhase(const std::string& name)`: Frames added after this belong to `name`.
- `void add(const Frame& f)`: one frame, to the current phase
- `void clear()`: every phase and frame gone
- `std::vector<Summary> phases() const`: The summary of each phase.
- `Summary overall() const`: The summary of the whole run.
- `std::vector<std::vector<double>> windows() const`: One row per second of frames: t_s, phase, fps, frame_avg_ms, frame_max_ms, gpu_avg_ms, physics_avg_ms, bodies.
- `static std::vector<std::string> windowColumns()`: the names of windows()' columns
- `static const char* verdict(const Summary& s)`: "smooth" (1% low >= 55 fps), "playable" (>= 30), "struggles" (>= 15), "too slow" below that.
- `void fill(BenchmarkReport& report) const`: Results (overall and per phase), per-second samples and notes into a report; the caller adds system info and config.
