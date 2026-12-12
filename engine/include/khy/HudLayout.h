#pragma once

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Where the player put one HUD element: moved, made bigger or smaller, or hidden (still there for the game, not drawn).
// The offset is in short sides of the screen, so a layout made on one screen fits any other of the same shape.
struct HudPlacement {
    glm::vec2 offset{ 0.0f }; // from where the game's page puts it, in short sides of the screen (x right, y down)
    float scale = 1.0f;       // about the element's middle
    bool hidden = false;
    bool operator==(const HudPlacement&) const = default;
    // True when it is where and as the game made it.
    bool isDefault() const { return *this == HudPlacement{}; }
};

// The two kinds of screen a layout is kept for: a phone held upright needs another layout than the same phone sideways.
enum class HudShape : uint8_t { Landscape, Portrait };

// The player's HUD layout (the game shell's "Edit HUD layout", docs/HUD_LAYOUT.md): for each element a page marks with
// data-hud="name", where it is, how big and whether it shows, kept per screen shape. Pure logic in pixels of the UI;
// UiModule applies it to the pages and draws the editor (engine/src/backends/rmlui/HudOverlay.cpp). Saved in
// hud_layout.json next to input.json. Tested in tests/test_hud_layout.cpp.
class HudLayout {
public:
    static constexpr float kMinScale = 0.5f, kMaxScale = 2.0f;

    // Portrait when the screen is taller than wide.
    static HudShape shapeOf(const glm::vec2& screen) { return screen.y > screen.x ? HudShape::Portrait : HudShape::Landscape; }
    // "landscape" or "portrait".
    static const char* shapeName(HudShape shape);

    // Where element `id` goes on screens of this shape (the default when the player never moved it).
    HudPlacement placement(HudShape shape, const std::string& id) const;
    // Puts it there (the scale kept within kMinScale..kMaxScale); the default placement is not stored.
    void set(HudShape shape, const std::string& id, HudPlacement placement);
    // Moves it by `delta` short sides of the screen.
    void moveBy(HudShape shape, const std::string& id, const glm::vec2& delta);
    // Makes it `factor` times bigger, within the allowed scales.
    void scaleBy(HudShape shape, const std::string& id, float factor);
    // Hides it (not drawn, still there for the game) or shows it again.
    void setHidden(HudShape shape, const std::string& id, bool hidden);
    // Every element of this shape back where the game put it.
    void reset(HudShape shape);
    // True when nothing of this shape was changed.
    bool empty(HudShape shape) const { return m_shapes[index(shape)].empty(); }
    // How many elements of this shape were changed.
    size_t count(HudShape shape) const { return m_shapes[index(shape)].size(); }
    // Goes up on every change (the pages are restyled only when it moved).
    uint32_t revision() const { return m_revision; }

    // The box an element shows in after its placement: `lo`..`hi` as the page lays it out (pixels), on a screen whose
    // short side is `shortSide` pixels.
    static void placedBox(const HudPlacement& placement, const glm::vec2& lo, const glm::vec2& hi, float shortSide, glm::vec2& outLo,
                          glm::vec2& outHi);
    // How far (pixels) a box must move to lie whole on a screen of `screen` pixels (as far as it fits).
    static glm::vec2 keepOnScreen(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen);
    // Upright phones: the game's own view is the band between viewBand.x and viewBand.y of the screen's height, and the HUD
    // keeps to the edges round it. How far (pixels, up or down) a box over the band must move to the nearer edge band; 0
    // when it is clear, or when it is too tall for either band (then it goes as near the edge as it can).
    static glm::vec2 keepClear(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& screen, const glm::vec2& viewBand);

    // A box (pixels) on the screen: its top-left and bottom-right corners.
    struct Box {
        glm::vec2 lo{ 0.0f }, hi{ 0.0f }; // top-left, bottom-right
    };
    // True when two boxes cover some of the same pixels (touching edges do not).
    static bool overlaps(const Box& a, const Box& b) { return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y; }
    // The shortest move (pixels) that leaves the box clear of every one of `others`, `gap` pixels from them, and whole on a
    // screen of `screen` pixels (KD n108: a dragged money note lay over the work order). It tries the box against each
    // side of each box it would touch, one push or two; 0 when it is clear already, or when no spot near is (it then stays).
    static glm::vec2 keepApart(const Box& box, const std::vector<Box>& others, const glm::vec2& screen, float gap = 4.0f);
    // Where each part's name chip goes in the layout editor (G504: "Skill points" lay over "Money and level"): for part i
    // with box `boxes[i]` and chip `sizes[i]` (pixels), the chip's top-left. Tried in order: above the box at its left
    // edge, below it, above at its right edge, below at its right edge, inside its top-left corner; the first spot whole on
    // the screen that touches no chip placed before it and no other part's box wins, else the first one whole on the screen.
    static std::vector<glm::vec2> placeChips(const std::vector<Box>& boxes, const std::vector<glm::vec2>& sizes, const glm::vec2& screen,
                                             float gap = 2.0f);

    // {"landscape": {"score": {"x": 0.1, "y": 0, "scale": 1.2, "hidden": false}}, "portrait": {...}}: only what changed.
    nlohmann::json save() const;
    // Reads what save() wrote over an empty layout; false (and the layout left empty) when `j` is not an object.
    // Bad entries are skipped.
    [[nodiscard]] bool load(const nlohmann::json& j);

private:
    // The slot of a shape's layout: 0 landscape, 1 portrait.
    static size_t index(HudShape shape) { return shape == HudShape::Portrait ? 1 : 0; }
    std::map<std::string, HudPlacement> m_shapes[2];
    uint32_t m_revision = 0;
};

} // namespace khy
