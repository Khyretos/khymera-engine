#pragma once

// A developer panel in the immediate-mode style: call these every frame from Module::renderUi, in the order the controls should
// appear. The names follow Dear ImGui's so a port is mechanical, but no ImGui type is in the API: a game that uses this never
// includes ImGui. For tools and demos (long lists, search boxes, trees); a player's menus belong in ui::Page.

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy::ui {

// The panel calls, all static: begin() a window, add controls, end() it.
class Panel {
public:
    // A window. `open` (may be null) gets the close button's choice. pos and size are in window points scaled with the UI, used the
    // first time the window opens; size 0 lets it fit its contents. begin() returns false when the window is folded: still call end().
    static bool begin(const std::string& title, bool* open = nullptr, glm::vec2 pos = { 0, 0 }, glm::vec2 size = { 0, 0 });
    // Same, but pos and size are applied every frame (the window can't be moved away).
    [[nodiscard]] static bool beginFixed(const std::string& title, glm::vec2 pos, glm::vec2 size);
    // Ends a panel begin() or beginFixed() opened.
    static void end();
    static void foldNext(); // the next window starts folded to its title, once a run
    static bool appearing(); // the window opened this frame

    static void text(const std::string& s); // a line of text
    static void wrapped(const std::string& s); // text that wraps at the window's edge
    static void separator(const std::string& label = {}); // a line, with the label in it when there is one
    // Puts the next item on the same line.
    static void sameLine();
    // Greyed text.
    static void textDisabled(const std::string& s);
    static void textColored(uint32_t rgba, const std::string& s); // colours from khy::ui::rgba (khy/EditorUi.h)
    // A button; true when clicked.
    static bool button(const std::string& label);
    // A tick box; true on the frame it changed.
    static bool checkbox(const std::string& label, bool& value);
    static bool radio(const std::string& label, bool active); // true when picked
    // A text box. `hint` shows while it is empty. True when the text changed.
    static bool input(const std::string& label, std::string& value, const std::string& hint = {});
    static void focusNextField(); // the next input() gets the keyboard
    static void setNextWidth(float width); // -1: to the right edge

    // Sliders: true while the player changes it. fmt is printf-style ("%.2f"); empty gives a default.
    static bool slider(const std::string& label, float& value, float min, float max, const std::string& fmt = {});
    static bool slider(const std::string& label, int& value, int min, int max, const std::string& fmt = {});
    // A drop-down: `current` is the picked index, changed when the player picks another; true when it changed.
    static bool combo(const std::string& label, int& current, const std::vector<std::string>& items);
    static bool colorEdit(const std::string& label, glm::vec3& rgb); // 0..1
    // A folding section header (stays open once opened); true when open: then draw its controls (no pop needed).
    static bool section(const std::string& label, bool defaultOpen = false);
    static void tooltip(const std::string& s); // for the control just drawn, while the pointer rests on it

    // A node of a tree: true when open (then call treePop()). forceOpen: -1 leaves it to the player, 0 closes it, 1 opens it now.
    static bool treeNode(const std::string& label, bool defaultOpen = false, int forceOpen = -1);
    // Closes a tree node treeNode() opened.
    static void treePop();
    // A row in a list. True when clicked. scrollToHere: scroll the list so it is in view (after a jump to it).
    static bool selectable(const std::string& label, bool selected, bool scrollToHere = false);
    // A scrolling area with a border; size 0 fills what is left (negative: leave that much). True when drawn: then call endChild().
    static bool child(const std::string& id, glm::vec2 size = { 0, 0 });
    // Ends a child area child() opened.
    static void endChild();
    // Pushes an id so the items after it are told apart (popId() ends it).
    static void pushId(int id);
    // Ends the id pushId() pushed.
    static void popId();
    static float rowHeight(); // one line of controls with its spacing
    static float fontSize();  // the tool UI's text size in points (1 em), for placing things
    static glm::vec2 workArea(); // the screen area the panels may use: where it starts (window points) ...
    static glm::vec2 workSize(); // ... and how big it is

    // Does a tool field have the keyboard (so a game can skip its hotkeys while the player types)?
    static bool wantsText();
};

} // namespace khy::ui
