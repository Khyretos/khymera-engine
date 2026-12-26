# khy/Callout.h

The pickup callout's layout (docs/CALLOUT.md): a dot on the middle of a thing in the world, a thin straight line from it to a small label panel that sits beside the crosshair, with the thing's name, its condition and the button that uses it ("F GRAB"). Pure maths, no engine (tests/test_callout.cpp); khy::CalloutModule draws it.

- `struct CalloutLayout`: Where the three parts of one callout go on screen, in pixels.
- `CalloutLayout layoutCallout(const glm::vec2& anchor, bool anchorVisible, const glm::vec2& cross, const glm::vec2& viewMin, const glm::vec2& viewMax, const glm::vec2& panel, float gap, float scale)`: Lays one callout out. `anchor` is the thing's middle already projected to pixels; `anchorVisible` false when it is behind the camera. `cross` is the crosshair (the middle of the view), `view` the view's rectangle (min, max) in pixels, `panel` the panel's size, `gap` the room between the crosshair and the panel, `scale` the pixels per 1080p pixel. The panel sits right and below the crosshair, flips to the left when it would leave the view, and the line ends where it meets the panel's near edge. When the thing would be under the panel, the panel moves off it so the dot stays in sight.
- `std::string conditionText(float condition)`: "26%" for 0.26, "" for a value below 0 (no condition), clamped to 100%.
- `int conditionTier(float condition)`: Which colour class a condition gets: 0 good, 1 worn, 2 bad (thresholds 0.6, 0.3).
