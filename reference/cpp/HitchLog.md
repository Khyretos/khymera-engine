# khy/HitchLog.h

Hitches named while you play (G355): a frame slower than the limit (16.7 ms, 60 fps, by default) gets one log line that says what took the time: the module calls that frame, slowest first, and how much of the frame was outside the engine's own work (the GPU, the OS, the window). The developer console's "hitches" switches it on ("hitches 33" for a 30 fps limit, "hitches off") and lists the last ones; KHY_HITCH_MS=<ms> switches it on at the start. Benchmarks keep their finer rule in khy/BenchRecorder.h; this one is for a normal developer run.

- `class HitchLog`: Frames over a time limit, with what took the time, for the hitches command and the stats panel.
- `struct Hitch`: 
- `const Hitch* frame(double frameMs, const std::vector<Profiler::ModuleStat>& modules)`: One frame: its wall time and the module times of that frame (Profiler::moduleStats' lastMs). A Hitch when it was over the limit (and kept for recent()), else nothing.
- `const std::deque<Hitch>& recent() const`: The latest hitches, oldest first.
- `int count() const`: How many hitches since the log started.
- `void clear()`: 
