#pragma once
// Tooltip audit (task 158-11, docs/EDITOR.md "Tooltips everywhere"): which
// editor controls say nothing when the mouse rests on them.
//
// ImGui's item hooks (IMGUI_ENABLE_TEST_ENGINE, one branch per item while the
// audit is off) report every control drawn - buttons, boxes, sliders, fields,
// menu entries, tabs - and ui::tip / ui::explain / ui::itemTip mark the
// control they follow, whether the mouse is on it or not. While the audit
// runs, a control drawn but never marked is a gap. KHY_EDITOR_TIP_AUDIT=file
// walks every editor view and writes the gaps (EditorModule.cpp);
// tools/editor/tip_audit.sh runs it and fails on any.
#include <cstddef>
#include <string>
#include <vector>

namespace khy::tipaudit {

// One control that has no tooltip: its window and name.
struct Gap {
    std::string window; // the panel (ImGui window) it was drawn in
    std::string label;  // its label as ImGui got it ("##hidden" ids too)
    std::string kind;   // button, checkbox, field, tree row, menu entry, tab, ...
};

void start();          // forget what was seen, start listening
void stop();           // stop listening (what was seen stays)
bool active();         // listening now (between start and stop)
void noteTip();        // the last item drawn has a tooltip (call right after the item, hovered or not)
std::vector<Gap> gaps(); // controls seen without a tooltip, sorted by panel then label
size_t controlsSeen(); // controls seen since start, with or without a tooltip
// A Markdown report of the gaps (per panel, then each one); `summary` = "N controls seen, M without a tooltip".
[[nodiscard]] bool writeReport(const std::string& file, std::string* summary = nullptr);

} // namespace khy::tipaudit
