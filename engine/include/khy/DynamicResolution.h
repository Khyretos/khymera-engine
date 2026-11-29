#pragma once

namespace khy {

// Dynamic resolution (task 148b): keeps the frame inside its time budget by drawing the 3D view with fewer pixels when
// the GPU runs long, and with more again when there is room. Pure logic (the Application feeds it the GPU frame time
// and applies the scale it returns), unit-tested in tests/test_dynamic_resolution.cpp.
//
// A GPU frame costs about as much as the pixels it shades, so a scale s costs about s * s. Over each window of frames
// the controller takes the slow end of the GPU times (the 90th percentile: it is the slow frames that miss a refresh)
// and changes the scale at most once per window:
// - slower than `downAbove` of the budget: down to the scale that would bring that slow end to `aim` of the budget,
//   at most `maxDrop` at a time;
// - faster than `upBelow` of the budget: up by `rise`, but only while the guess for the larger picture still stays under
//   `upSafe` of the budget (so it does not swing between two sizes).
class DynamicResolution {
public:
    struct Settings {
        float minScale = 0.6f;    // never smaller than this fraction of the window
        float maxScale = 1.0f;    // the player's own render scale: the controller never goes above it
        int window = 30;          // frames between two decisions
        float downAbove = 0.93f;  // fraction of the budget the slow end may take before the picture shrinks
        float aim = 0.82f;        // where a shrink aims the slow end
        float upBelow = 0.70f;    // fraction of the budget below which the picture may grow
        float upSafe = 0.86f;     // the larger picture must be expected under this fraction
        float maxDrop = 0.15f;    // most the scale falls in one step
        float rise = 0.05f;       // how much it grows in one step
    };

    DynamicResolution() = default;
    explicit DynamicResolution(const Settings& s) : m_set(s) { m_scale = s.maxScale; } // starts at the sharpest scale

    // Replaces the limits and window (clamped to sensible values); the current scale is kept inside the new range.
    void setSettings(const Settings& s);
    // The limits and window now in use.
    const Settings& settings() const { return m_set; }
    // The frame time to hold, in ms (the refresh interval, or the frame limit's).
    void setBudgetMs(double ms) { m_budgetMs = ms; }
    double budgetMs() const { return m_budgetMs; } // the frame time it aims under
    float scale() const { return m_scale; } // the render scale now (maxScale at the sharpest)
    // Starts again at the largest picture (a new scene, a changed budget).
    void reset();

    // One frame's GPU time (ms) as drawn at scale(). Returns the scale to use from now on.
    float frame(double gpuMs);

private:
    Settings m_set;
    double m_budgetMs = 16.667;
    float m_scale = 1.0f;
    double m_times[256] = {};
    int m_count = 0;
};

} // namespace khy
