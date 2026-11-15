#pragma once

// Small pieces the Lighting panel's views share (EditorLookUi.cpp, the mood;
// EditorWeatherUi.cpp, the weather): a table of named rows, sliders that
// note when a drag starts and ends (one undo step a drag), and a plot's frame.

#include "kke/EditorUi.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>

namespace kke::look_rows {

inline ImVec4 colourVec(ui::Colour c, float alpha = 1.0f) { return ImGui::ColorConvertU32ToFloat4(ui::colour(c, alpha)); }

// Edits of the widgets of one frame: started, ended, changed.
struct EditTrack {
    bool activated = false, released = false, changed = false;
    void note() {
        activated |= ImGui::IsItemActivated();
        released |= ImGui::IsItemDeactivatedAfterEdit();
    }
};

// The row being filled: its widget shows the same explanation as its name (rowTip).
inline const char* g_rowWhat = nullptr;
inline const char* g_rowWhy = nullptr;

// A table row: the name (with its explanation) on the left, the widget filling the right.
inline void rowName(const char* name, const char* what, const char* why) {
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name);
    ui::explain(what, why);
    g_rowWhat = what && *what ? what : name;
    g_rowWhy = why;
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
}

inline bool beginRows(const char* id) {
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
    ImGui::TableSetupColumn("n", ImGuiTableColumnFlags_WidthStretch, 0.36f);
    ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch, 0.64f);
    return true;
}

// The row's explanation on the widget just drawn in it (a slider, a box, a combo): the mouse finds it on either side.
inline void rowTip() {
    if (g_rowWhat && *g_rowWhat) ui::explain(g_rowWhat, g_rowWhy);
}

inline bool slider(const char* id, float& v, float lo, float hi, const char* format, EditTrack& t, ImGuiSliderFlags flags = 0) {
    const bool c = ImGui::SliderFloat(id, &v, lo, hi, format, flags);
    rowTip();
    t.note();
    t.changed |= c;
    return c;
}

// A plot's frame and its grid; returns the inner rectangle.
inline ImRect plotFrame(const char* id, float height, const char* tip) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(std::max(w, 10.0f), height));
    if (tip) ui::hasTip();
    if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", tip);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + height), ui::colour(ui::Colour::Night, 0.85f), 4.0f);
    return ImRect(ImVec2(at.x + 6.0f, at.y + 6.0f), ImVec2(at.x + w - 6.0f, at.y + height - 6.0f));
}

} // namespace kke::look_rows
