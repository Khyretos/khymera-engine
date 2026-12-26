# khy/PathTrace.h

The path-traced reference view (task 68b, docs/PATH_TRACE.md): a developer switch that replaces the real-time picture with a path-traced one of the same scene, built up over frames while the camera holds still, as ground truth for look checks ("is the real-time light right?"). Never for games: it is slow on purpose and only the editor and developer tools turn it on.

- `struct Settings`: What the trace does; the editor's Path traced panel edits these.
- `void setOn(bool on)`: Turns the reference view on or off (KHY_PATH_TRACE=1 starts with it on). It starts again from no samples.
- `bool on()`: True while the reference view is on.
- `Settings settings()`: The settings in use; a change starts the picture again.
- `void setSettings(const Settings& settings)`: Changes the settings and starts the picture again.
- `void restart()`: Throws the samples away and starts again (the scene changed in a way the view can't see, a light moved).
- `struct Stats`: What the renderer reports back each frame.
- `Stats stats()`: The renderer's last report.
- `uint64_t generation()`: For the renderer (engine/src/backends/render/vulkan/PathTracePass.cpp): a number that changes on every restart(), switch and settings change; a new number means the samples so far are thrown away.
- `void report(const Stats& stats)`: For the renderer: what stats() returns from now on.
