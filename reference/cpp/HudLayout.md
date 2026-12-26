# khy/HudLayout.h

Where the player put one HUD element: moved, made bigger or smaller, or hidden (still there for the game, not drawn). The offset is in short sides of the screen, so a layout made on one screen fits any other of the same shape.

- `struct HudPlacement`: Where the player put one HUD element: moved, made bigger or smaller, or hidden (still there for the game, not drawn). The offset is in short sides of the screen, so a layout made on one screen fits any other of the same shape.
- `bool isDefault() const`: True when it is where and as the game made it.
- `enum class HudShape : uint8_t`: The two kinds of screen a layout is kept for: a phone held upright needs another layout than the same phone sideways.
- `class HudLayout`: The player's HUD layout (the game shell's "Edit HUD layout", docs/HUD_LAYOUT.md): for each element a page marks with data-hud="name", where it is, how big and whether it shows, kept per screen shape. Pure logic in pixels of the UI; UiModule applies it to the pages and draws the editor (engine/src/backends/rmlui/HudOverlay.cpp). Saved in hud_layout.json next to input.json. Tested in tests/test_hud_layout.cpp.
- `static HudShape shapeOf(const glm::vec2& screen)`: Portrait when the screen is taller than wide.
- `static const char* shapeName(HudShape shape)`: "landscape" or "portrait".
- `HudPlacement placement(HudShape shape, const std::string& id) const`: Where element `id` goes on screens of this shape (the default when the player never moved it).
- `void set(HudShape shape, const std::string& id, HudPlacement placement)`: Puts it there (the scale kept within kMinScale..kMaxScale); the default placement is not stored.
- `void moveBy(HudShape shape, const std::string& id, const glm::vec2& delta)`: Moves it by `delta` short sides of the screen.
- `void scaleBy(HudShape shape, const std::string& id, float factor)`: Makes it `factor` times bigger, within the allowed scales.
- `void setHidden(HudShape shape, const std::string& id, bool hidden)`: Hides it (not drawn, still there for the game) or shows it again.
- `void reset(HudShape shape)`: Every element of this shape back where the game put it.
- `bool empty(HudShape shape) const`: True when nothing of this shape was changed.
- `size_t count(HudShape shape) const`: How many elements of this shape were changed.
- `uint32_t revision() const`: Goes up on every change (the pages are restyled only when it moved).
- `static void placedBox(const HudPlacement& placement, const glm::vec2& lo, const glm::vec2& hi, float shortSide, glm::vec2& outLo, glm::vec2& outHi)`: The box an element shows in after its placement: `lo`..`hi` as the page lays it out (pixels), on a screen whose short side is `shortSide` pixels.
- `static glm::vec2 keepOnScreen(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen)`: How far (pixels) a box must move to lie whole on a screen of `screen` pixels (as far as it fits).
- `static glm::vec2 keepClear(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen, const glm::vec2& viewBand)`: Upright phones: the game's own view is the band between viewBand.x and viewBand.y of the screen's height, and the HUD keeps to the edges round it. How far (pixels, up or down) a box over the band must move to the nearer edge band; 0 when it is clear, or when it is too tall for either band (then it goes as near the edge as it can).
- `struct Box`: A box (pixels) on the screen: its top-left and bottom-right corners.
- `static bool overlaps(const Box& a, const Box& b)`: True when two boxes cover some of the same pixels (touching edges do not).
- `static glm::vec2 keepApart(const Box& box, const std::vector<Box>& others, const glm::vec2& screen, float gap = 4.0f)`: The shortest move (pixels) that leaves the box clear of every one of `others`, `gap` pixels from them, and whole on a screen of `screen` pixels (KD n108: a dragged money note lay over the work order). It tries the box against each side of each box it would touch, one push or two; 0 when it is clear already, or when no spot near is (it then stays).
- `static std::vector<glm::vec2> placeChips(const std::vector<Box>& boxes, const std::vector<glm::vec2>& sizes, const glm::vec2& screen, float gap = 2.0f)`: Where each part's name chip goes in the layout editor (G504: "Skill points" lay over "Money and level"): for part i with box `boxes[i]` and chip `sizes[i]` (pixels), the chip's top-left. Tried in order: above the box at its left edge, below it, above at its right edge, below at its right edge, inside its top-left corner; the first spot whole on the screen that touches no chip placed before it and no other part's box wins, else the first one whole on the screen.
- `nlohmann::json save() const`: {"landscape": {"score": {"x": 0.1, "y": 0, "scale": 1.2, "hidden": false}}, "portrait": {...}}: only what changed.
- `[[nodiscard]] bool load(const nlohmann::json& j)`: Reads what save() wrote over an empty layout; false (and the layout left empty) when `j` is not an object. Bad entries are skipped.
