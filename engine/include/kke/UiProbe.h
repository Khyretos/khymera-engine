#pragma once
// UI probe (tools/editor/uitest/README.md): what the editor's ImGui drew in the last
// frame, as a list of controls with their screen rectangles, so a test can click
// every one of them with real (injected) mouse input and measure which were reached.
//
// Same ImGui item hooks as the tooltip audit (kke/TooltipAudit.h); one branch per
// item while off. The live link asks for it (LiveLinkModule: ui_items, ui_input).
#include <cstdint>
#include <string>
#include <vector>

namespace kke::uiprobe {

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
};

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

void start();  // forget what was seen, start listening
void stop();
bool active();
void noteName(const char* text); // the last item shows this text (ui::button and friends call it)
void noteTip(const char* text); // the last item drawn has this tooltip (ui::tip and friends call it)
std::vector<Item> items();      // the last complete frame
Hover hover();             // what is under the mouse now
std::vector<std::string> openPopups();

} // namespace kke::uiprobe
