#pragma once

// Small pieces the Lighting panel's views share (EditorLookUi.cpp, the mood;
// EditorWeatherUi.cpp, the weather): a table of named rows, sliders that
// note when a drag starts and ends (one undo step a drag), and a plot's frame.

#include "khy/EditorUi.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cfloat>

namespace khy::look_rows {

// A theme colour as the gui's RGBA.
inline glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }

// Edits of the widgets of one frame: started, ended, changed.
struct EditTrack {
    bool activated = false, released = false, changed = false;
    // After each widget: whether it was grabbed or let go this frame.
    void note() {
        activated |= gui::isItemActivated();
        released |= gui::isItemDeactivatedAfterEdit();
    }
};

// The row being filled: its widget shows the same explanation as its name (rowTip).
inline const char* g_rowWhat = nullptr;
inline const char* g_rowWhy = nullptr;

// A table row: the name (with its explanation) on the left, the widget filling the right.
inline void rowName(const char* name, const char* what, const char* why) {
    gui::tableNextRow();
    gui::tableSetColumnIndex(0);
    gui::alignTextToFramePadding();
    gui::textUnformatted(name);
    ui::explain(what, why);
    g_rowWhat = what && *what ? what : name;
    g_rowWhy = why;
    gui::tableSetColumnIndex(1);
    gui::setNextItemWidth(-FLT_MIN);
}

// Starts a two-column table of rows (name 36%, widget 64%); false when it is not shown (then no endTable).
inline bool beginRows(const char* id) {
    if (!gui::beginTable(id, 2, gui::TableFlags::SizingStretchProp)) return false;
    gui::tableSetupColumn("n", gui::TableColumnFlags::WidthStretch, 0.36f);
    gui::tableSetupColumn("v", gui::TableColumnFlags::WidthStretch, 0.64f);
    return true;
}

// The row's explanation on the widget just drawn in it (a slider, a box, a combo): the mouse finds it on either side.
inline void rowTip() {
    if (g_rowWhat && *g_rowWhat) ui::explain(g_rowWhat, g_rowWhy);
}

// A slider filling the row, its edits noted in `t`; true on a frame it changed the value.
inline bool slider(const char* id, float& v, float lo, float hi, const char* format, EditTrack& t, int flags = 0) {
    const bool c = gui::sliderFloat(id, &v, lo, hi, format, flags);
    rowTip();
    t.note();
    t.changed |= c;
    return c;
}

// A plot's frame and its grid; returns the inner rectangle.
inline gui::Rect plotFrame(const char* id, float height, const char* tip) {
    const float w = gui::contentRegionAvail().x;
    const glm::vec2 at = gui::cursorScreenPos();
    gui::invisibleButton(id, glm::vec2(std::max(w, 10.0f), height));
    if (tip) ui::hasTip();
    if (tip && gui::isItemHovered(gui::HoveredFlags::ForTooltip | gui::HoveredFlags::DelayNormal)) gui::setTooltip("%s", tip);
    gui::DrawList dl = gui::windowDrawList();
    dl.addRectFilled(at, glm::vec2(at.x + w, at.y + height), ui::colour(ui::Colour::Night, 0.85f), 4.0f);
    return gui::Rect{ glm::vec2(at.x + 6.0f, at.y + 6.0f), glm::vec2(at.x + w - 6.0f, at.y + height - 6.0f) };
}

} // namespace khy::look_rows
