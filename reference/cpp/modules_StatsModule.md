# khy/modules/StatsModule.h

The "how performant is this actually" tool: a always-on-top ImGui panel showing FPS, CPU frame time, and GPU frame time (via the timestamp queries Renderer records every frame), each with a rolling history graph so spikes are visible, not just the instantaneous number.

- `class StatsModule : public Module`: This is the module to extend first if you want more profiling: per-module CPU time, draw-call counts, GPU memory usage from VMA, etc. all fit the same "keep a small history buffer, plot it" shape.
