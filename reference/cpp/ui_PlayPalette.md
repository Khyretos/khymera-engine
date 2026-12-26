# khy/ui/PlayPalette.h

Play mode's row of big pictures along the bottom (play-to-make's Simple level, docs/PLAY_TO_MAKE.md), in RmlUi: what a player uses is RmlUi, the ImGui windows are for developers (docs/DEMO_PANEL.md).

- `class PlayPalette`: The sandbox says what the row holds each frame (set()); the document is rebuilt only when that changes. A press on a picture calls onPress with its id at once, on the press and not the release, so a picture can be dragged out into the world and let go there. A finger and the gamepad's cursor are the mouse, so they press pictures the same way.
- `struct Cell`: One picture in the row: its id (what onPress gets), label, word or picture.
- `void attach(khy::UiModule& ui)`: Shows it with this UI; before the UI runs nothing is shown.
- `void detach()`: Closes the page; before the UI shuts down.
- `void setVisible(bool visible)`: Shows or hides the palette.
- `void set(const std::string& hint, const std::vector<Cell>& cells)`: Sets the hint and the cells.
- `void set(const std::string& hint, const std::vector<Cell>& cells, const std::vector<std::string>& colours)`: The same, and `colours` (by cell index) gives a cell's picture its own background, "#rgb" / "#rrggbb" (alpha optional); empty or not a hex colour = the usual grey. The tool in hand stays yellow.
- `void setWords(const std::string& said, const std::string& score)`: What graphs say and the score, big at the top (empty: none).
- `bool contains(const glm::vec2& point) const`: Whether a point (window points, like SDL's mouse) is on the row.
- `std::vector<glm::vec2> cellCentres() const`: The pictures' centres in window points, left to right (for the gamepad's LB / RB, khy::stepPaletteCell).
- `std::function<void(const std::string& id)> onPress`: Called with the id of the cell that was pressed.
