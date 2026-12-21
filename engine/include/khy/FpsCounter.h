#pragma once

// The frame-rate readout (Kees, 2026-11-07: "a setting for the FPS on the top
// left in clear numbers"): one big number, frames a second, at the top left
// of every game and demo, its colour saying at a glance whether the frame
// holds 60 (green), 30 (amber) or neither (red). The setting is
// graphics.fpsCounter (Settings > "Frame rate on screen"); KHY_FPS=0/1/2
// overrides it. DebugUi draws it, over the game and its menus, even while the
// developer panels are hidden. This part is the arithmetic: no ImGui, no GPU
// (tests/test_fps_counter.cpp).
//
// The number is the average over the last half second, refreshed twice a
// second, so it can be read rather than flickering every frame; "low" is the
// slowest frame of the last two seconds as frames a second, so a hitch shows.
//
// While a video is recorded (KHY_SHOTS, docs/TEST_HARNESS.md "Frame rate in a
// recording") every saved frame also pays for reading the picture back and
// handing it to the PNG writers. That is the recording's cost, not the
// game's: frame() takes it as a second number and leaves it out, so the
// readout in the video is the frame rate the game has without recording.
// withSavingFps() keeps the rate as it really ran, and noteText() says so.

#include <cstdint>
#include <deque>
#include <string>

namespace khy {

// Where the phone's small readout goes (G804 r3, Kees 14 Dec: an overlay, no bigger than the camera cutout, moving
// nothing): in the strip between the screen's top edge and the safe area (the system's insets and the phone profile's
// margin, khy/UiProfile.h). Every game's HUD (RmlUi, laid out in the safe area) and the touch controls keep inside the
// safe area, so the strip holds none of them: not KD's money card or CB's map at the top left, not the pause button at
// the top right. Upright the strip is the camera cutout's band: the text sits a quarter of the way across, beside a
// cutout in the middle; it shrinks to 80% of the strip's height when it is taller. On its side the cutout is in a side
// band (the wider one) and the top strip is next to nothing (r4: there the text sat on CB's map): the text goes inside
// that band at its bottom end (the screen's corner), shrunk to 80% of the band's width. Never under `smallest` pixels. Pixels, y down; textW/textH at full size. An empty safe area (0 wide or
// high) is the whole screen.
struct FpsSpot {
    float x = 0.0f, y = 0.0f; // the text's top left
    float scale = 1.0f;       // of the full text size
};
// Where the readout goes and how large, by the rules above FpsSpot.
FpsSpot fpsOverlaySpot(float width, float height, float safeX, float safeY, float safeW, float safeH, float textW, float textH,
                       float smallest = 10.0f);

// The log line that says whether the readout is on and why (G804, Kees 14 Dec: always on in phone test builds, and a
// run's log must show it): "frame-rate readout on (small overlay): KHY_FPS=1; phone test build (developer tools):
// starts on". mode is what is shown (0 off), envMode KHY_FPS (-1 unset), setting graphics.fpsCounter.
std::string fpsReadoutLine(int mode, int envMode, int setting, bool phone, bool devTools, bool small);

// The frame-rate readout.
class FpsCounter {
// What the readout shows: off, the rate or more detail.
public:
    enum class Mode : int {
        Off = 0,
        Fps = 1,     // "60 FPS"
        Detail = 2,  // "60 FPS" and under it "16.7 ms  low 52"
    };
    static constexpr float kWindow = 0.5f;    // seconds averaged for the number
    static constexpr float kLowWindow = 2.0f; // seconds the slowest frame is taken from

    // A drawn frame took `seconds` (wall clock: the real rate, also under KHY_FIXED_DT),
    // `savingSeconds` of them spent saving pictures for a recording (not counted).
    void frame(float seconds, float savingSeconds = 0.0f);

    float fps() const { return m_fps; }         // 0 until half a second has passed
    float ms() const { return m_ms; }           // the average frame, milliseconds
    float lowFps() const { return m_lowFps; }   // the slowest frame of the last 2 s, as frames a second

    // How good the rate is: good, fair or poor.
    enum class Band : int { Good, Fair, Poor };
    // Green at 59.5 and up (a 60 Hz frame that holds), amber from 29.5, red under.
    static Band band(float fps);

    // "60", "144", "7": the number as drawn (rounded, no decimals).
    std::string fpsText() const;
    // "16.7 ms  low 52"
    std::string detailText() const;

    // The newest half second as it really ran, frame saving included; equal to fps() when nothing was saved.
    float withSavingFps() const { return m_withSavingFps; }
    bool saving() const { return m_saving; } // frames of the newest half second saved pictures
    // "38 with frame saving" while saving() (drawn under the number), else empty.
    std::string noteText() const;

    static Mode modeFrom(int value); // clamps 0..2

private:
    std::deque<float> m_frames; // the last kLowWindow seconds, oldest first (without frame saving)
    std::deque<float> m_saved;  // what frame saving added to each of them
    float m_sum = 0.0f;         // m_frames' total
    float m_withSavingFps = 0.0f;
    bool m_saving = false;
    float m_sinceRefresh = 0.0f;
    float m_fps = 0.0f, m_ms = 0.0f, m_lowFps = 0.0f;
};

} // namespace khy
