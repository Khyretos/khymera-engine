#pragma once

// The frame-rate readout (Kees, 2026-11-07: "a setting for the FPS on the top
// left in clear numbers"): one big number, frames a second, at the top left
// of every game and demo, its colour saying at a glance whether the frame
// holds 60 (green), 30 (amber) or neither (red). The setting is
// graphics.fpsCounter (Settings > "Frame rate on screen"); KKE_FPS=0/1/2
// overrides it. DebugUi draws it, over the game and its menus, even while the
// developer panels are hidden. This part is the arithmetic: no ImGui, no GPU
// (tests/test_fps_counter.cpp).
//
// The number is the average over the last half second, refreshed twice a
// second, so it can be read rather than flickering every frame; "low" is the
// slowest frame of the last two seconds as frames a second, so a hitch shows.

#include <cstdint>
#include <deque>
#include <string>

namespace kke {

class FpsCounter {
public:
    enum class Mode : int {
        Off = 0,
        Fps = 1,     // "60 FPS"
        Detail = 2,  // "60 FPS" and under it "16.7 ms  low 52"
    };
    static constexpr float kWindow = 0.5f;    // seconds averaged for the number
    static constexpr float kLowWindow = 2.0f; // seconds the slowest frame is taken from

    // A drawn frame took `seconds` (wall clock: the real rate, also under KKE_FIXED_DT).
    void frame(float seconds);

    float fps() const { return m_fps; }         // 0 until half a second has passed
    float ms() const { return m_ms; }           // the average frame, milliseconds
    float lowFps() const { return m_lowFps; }   // the slowest frame of the last 2 s, as frames a second

    enum class Band : int { Good, Fair, Poor };
    // Green at 59.5 and up (a 60 Hz frame that holds), amber from 29.5, red under.
    static Band band(float fps);

    // "60", "144", "7": the number as drawn (rounded, no decimals).
    std::string fpsText() const;
    // "16.7 ms  low 52"
    std::string detailText() const;

    static Mode modeFrom(int value); // clamps 0..2

private:
    std::deque<float> m_frames; // the last kLowWindow seconds, oldest first
    float m_sum = 0.0f;         // their total
    float m_sinceRefresh = 0.0f;
    float m_fps = 0.0f, m_ms = 0.0f, m_lowFps = 0.0f;
};

} // namespace kke
