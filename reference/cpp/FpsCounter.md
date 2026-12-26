# khy/FpsCounter.h

The frame-rate readout (Kees, 2026-11-07: "a setting for the FPS on the top left in clear numbers"): one big number, frames a second, at the top left of every game and demo, its colour saying at a glance whether the frame holds 60 (green), 30 (amber) or neither (red). The setting is graphics.fpsCounter (Settings > "Frame rate on screen"); KHY_FPS=0/1/2 overrides it. DebugUi draws it, over the game and its menus, even while the developer panels are hidden. This part is the arithmetic: no ImGui, no GPU (tests/test_fps_counter.cpp).

- `struct FpsSpot`: Where the phone's small readout goes (G804 r3, Kees 14 Dec: an overlay, no bigger than the camera cutout, moving nothing): in the strip between the screen's top edge and the safe area (the system's insets and the phone profile's margin, khy/UiProfile.h). Every game's HUD (RmlUi, laid out in the safe area) and the touch controls keep inside the safe area, so the strip holds none of them: not KD's money card or CB's map at the top left, not the pause button at the top right. Upright the strip is the camera cutout's band: the text sits a quarter of the way across, beside a cutout in the middle; it shrinks to 80% of the strip's height when it is taller. On its side the cutout is in a side band (the wider one) and the top strip is next to nothing (r4: there the text sat on CB's map): the text goes inside that band at its bottom end (the screen's corner), shrunk to 80% of the band's width. Never under `smallest` pixels. Pixels, y down; textW/textH at full size. An empty safe area (0 wide or high) is the whole screen.
- `FpsSpot fpsOverlaySpot(float width, float height, float safeX, float safeY, float safeW, float safeH, float textW, float textH, float smallest = 10.0f)`: Where the readout goes and how large, by the rules above FpsSpot.
- `std::string fpsReadoutLine(int mode, int envMode, int setting, bool phone, bool devTools, bool small)`: The log line that says whether the readout is on and why (G804, Kees 14 Dec: always on in phone test builds, and a run's log must show it): "frame-rate readout on (small overlay): KHY_FPS=1; phone test build (developer tools): starts on". mode is what is shown (0 off), envMode KHY_FPS (-1 unset), setting graphics.fpsCounter.
- `class FpsCounter`: The frame-rate readout.
- `enum class Mode : int`: What the readout shows: off, the rate or more detail.
- `void frame(float seconds, float savingSeconds = 0.0f)`: A drawn frame took `seconds` (wall clock: the real rate, also under KHY_FIXED_DT), `savingSeconds` of them spent saving pictures for a recording (not counted).
- `float fps() const`: 0 until half a second has passed
- `float ms() const`: the average frame, milliseconds
- `float lowFps() const`: the slowest frame of the last 2 s, as frames a second
- `enum class Band : int`: How good the rate is: good, fair or poor.
- `static Band band(float fps)`: Green at 59.5 and up (a 60 Hz frame that holds), amber from 29.5, red under.
- `std::string fpsText() const`: "60", "144", "7": the number as drawn (rounded, no decimals).
- `std::string detailText() const`: "16.7 ms  low 52"
- `float withSavingFps() const`: The newest half second as it really ran, frame saving included; equal to fps() when nothing was saved.
- `bool saving() const`: frames of the newest half second saved pictures
- `std::string noteText() const`: "38 with frame saving" while saving() (drawn under the number), else empty.
- `static Mode modeFrom(int value)`: clamps 0..2
