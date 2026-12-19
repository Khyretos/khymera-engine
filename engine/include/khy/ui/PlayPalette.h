#pragma once

#include "khy/ui/Element.h"

#include <glm/glm.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class UiModule;
}

namespace khy::ui {

// Play mode's row of big pictures along the bottom (play-to-make's Simple
// level, docs/PLAY_TO_MAKE.md), in RmlUi: what a player uses is RmlUi, the
// ImGui windows are for developers (docs/DEMO_PANEL.md).
//
// The sandbox says what the row holds each frame (set()); the document is
// rebuilt only when that changes. A press on a picture calls onPress with
// its id at once, on the press and not the release, so a picture can be
// dragged out into the world and let go there. A finger and the gamepad's
// cursor are the mouse, so they press pictures the same way.
class PlayPalette {
public:
    // One picture in the row: its id (what onPress gets), label, word or picture.
    struct Cell {
        std::string id, label;
        std::string word;  // big text when there is no picture ("Hand", "Up!")
        std::string image; // a thumbnail PNG on disk, or empty
        bool on = false;   // the tool in hand
    };

    PlayPalette();
    ~PlayPalette();
    PlayPalette(const PlayPalette&) = delete;
    PlayPalette& operator=(const PlayPalette&) = delete;

    // Shows it with this UI; before the UI runs nothing is shown.
    void attach(khy::UiModule& ui);
    // Closes the page; before the UI shuts down.
    void detach();

    // Shows or hides the palette.
    void setVisible(bool visible);
    // Sets the hint and the cells.
    void set(const std::string& hint, const std::vector<Cell>& cells);
    // The same, and `colours` (by cell index) gives a cell's picture its own background, "#rgb" / "#rrggbb"
    // (alpha optional); empty or not a hex colour = the usual grey. The tool in hand stays yellow.
    void set(const std::string& hint, const std::vector<Cell>& cells, const std::vector<std::string>& colours);
    // What graphs say and the score, big at the top (empty: none).
    void setWords(const std::string& said, const std::string& score);

    // Whether a point (window points, like SDL's mouse) is on the row.
    bool contains(const glm::vec2& point) const;
    // The pictures' centres in window points, left to right (for the
    // gamepad's LB / RB, khy::stepPaletteCell).
    std::vector<glm::vec2> cellCentres() const;

    // Called with the id of the cell that was pressed.
    std::function<void(const std::string& id)> onPress;

private:
    Document m_doc;
    const khy::UiModule* m_ui = nullptr; // window points <-> context pixels (toContext/toPoints)
    bool m_visible = false;
    std::string m_shown; // the RML last built, to rebuild only on change
    std::string m_words; // said + score shown
};

} // namespace khy::ui
