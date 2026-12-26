# khy/DynamicResolution.h

Dynamic resolution (task 148b): keeps the frame inside its time budget by drawing the 3D view with fewer pixels when the GPU runs long, and with more again when there is room. Pure logic (the Application feeds it the GPU frame time and applies the scale it returns), unit-tested in tests/test_dynamic_resolution.cpp.

- `class DynamicResolution`: A GPU frame costs about as much as the pixels it shades, so a scale s costs about s * s. Over each window of frames the controller takes the slow end of the GPU times (the 90th percentile: it is the slow frames that miss a refresh) and changes the scale at most once per window: - slower than `downAbove` of the budget: down to the scale that would bring that slow end to `aim` of the budget, at most `maxDrop` at a time; - faster than `upBelow` of the budget: up by `rise`, but only while the guess for the larger picture still stays under `upSafe` of the budget (so it does not swing between two sizes).
- `struct Settings`: 
- `void setSettings(const Settings& s)`: Replaces the limits and window (clamped to sensible values); the current scale is kept inside the new range.
- `const Settings& settings() const`: The limits and window now in use.
- `void setBudgetMs(double ms)`: The frame time to hold, in ms (the refresh interval, or the frame limit's).
- `double budgetMs() const`: the frame time it aims under
- `float scale() const`: the render scale now (maxScale at the sharpest)
- `void reset()`: Starts again at the largest picture (a new scene, a changed budget).
- `float frame(double gpuMs)`: One frame's GPU time (ms) as drawn at scale(). Returns the scale to use from now on.
