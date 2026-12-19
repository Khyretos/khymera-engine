#pragma once
// UI probe (tools/editor/uitest/README.md): what the editor's ImGui drew in the last
// frame, as a list of controls with their screen rectangles, so a test can click
// every one of them with real (injected) mouse input and measure which were reached.
//
// Same ImGui item hooks as the tooltip audit (khy/TooltipAudit.h); one branch per
// item while off. The live link asks for it (LiveLinkModule: ui_items, ui_input).
#include <cstdint>
#include <string>
#include <vector>

namespace khy::uiprobe {

// One control the editor drew last frame: its panel, name, kind and rectangle (for the mouse tests and the live link's ui_items).
struct Item {
    uint32_t id = 0;
    std::string window; // the panel (root ImGui window) it was drawn in
    std::string label;  // as ImGui got it ("Play##run" keeps its ##)
    std::string kind;   // button, checkbox, field, tree row, menu, menu entry, tab, control
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0; // window points; the part of it that is not clipped away
    bool visible = false;                 // anything of it is inside its clip rectangle
    bool popup = false;                   // drawn in a popup or menu (gone when it closes)
    bool enabled = true;
    std::string shown; // the words drawn on it, when the editor helpers say them (ui::button, tile, section...)
    std::string tip; // its tooltip ("" when it has none): the only name an icon-only button has
    // A drop-down list (kind "combo"): the value it shows, and its choices when the editor gave them as a list (while it
    // is open, its choices are items of their own in the "##Combo_.." popup too).
    std::string value;
    std::vector<std::string> options;
};

// What the mouse is over now and what ImGui wants the mouse and keyboard for.
struct Hover {
    std::string window;      // the window under the mouse ("" when none)
    std::string itemLabel;   // the control under the mouse ("" when none)
    std::string itemWindow;
    uint32_t itemId = 0;
    bool wantMouse = false;  // io.WantCaptureMouse
    bool wantKeyboard = false;
    bool textActive = false; // a text field has the keyboard
    float mouseX = 0, mouseY = 0;
    float displayW = 0, displayH = 0;
};

// One run of drawn text (the glyphs of one string, as the draw list holds them): where, how big, what colour, on what
// background. The words are not in a draw list; a test matches a run to a control's label by its rectangle.
struct TextRun {
    std::string window;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float height = 0;      // the tallest glyph: the font size, near enough to compare two rows
    uint32_t colour = 0;   // 0xAABBGGRR, as ImGui stores it
    uint32_t background = 0; // the filled rectangle under it (0xAABBGGRR), 0 when none
    float indent = 0;      // x0 minus the left edge of the window's content area
    bool visible = false;  // inside the clip rectangle
};

void start();  // forget what was seen, start listening
void stop();   // stop listening (what was seen stays readable)
bool active(); // between start() and stop()
// The next control is a drop-down list (gui::beginCombo, gui::combo): its label, the value it shows, its choices.
void nextCombo(const char* label, const char* value, std::vector<std::string> options = {});
void noteName(const char* text); // the last item shows this text (ui::button and friends call it)
void noteTip(const char* text); // the last item drawn has this tooltip (ui::tip and friends call it)
void noteTipFor(unsigned id, const char* text); // the item with this ImGui id has this tooltip (a docked panel's tab, ui::tabTips)
void harvestText();             // after ImGui::Render(): read this frame's text runs from the draw lists (a no-op when off)
std::vector<TextRun> textRuns(); // the last harvested frame
std::vector<Item> items();      // the last complete frame
bool tabsSettled();             // false while a docked tab's rectangle changed since the frame before (or is still empty): ImGui's tab layout is a frame late, ask again
Hover hover();             // what is under the mouse now
std::vector<std::string> openPopups(); // the popups and menus open now, by window name

} // namespace khy::uiprobe
