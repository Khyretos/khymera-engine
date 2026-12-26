---
id: editor/scroll-bars-flush-and-dividers-under-them
title: "Scroll bars sit flush on the panel's edge and dividers run under them"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G912]
tags: [editor, panel-style, scroll-bar, divider]
what: "Every panel's scroll bar grab sat 2 px off the panel's right border, the picked row's highlight stopped 3 px before the grab, and the Inspector's dividers and heading rule stopped at the scroll bar."
why: "Shadow-desktop proof of G912 on c53eef97d, 20 Dec (SEEN, measured in pixels)."
how: "The bar itself was flush, but ImGui insets the grab inside it by ScrollbarPadding (3): 2 px of panel showed on the right and 3 px on the left. The theme now has ScrollbarSize 8 and ScrollbarPadding 0 (the grab fills its bar). gui::separator and ui::heading's rule take their room from gui::dividerRoom and their ends from edges::divider: from the inner left to the window's right edge, under a vertical scroll bar too, drawn with a clip that reaches past the bar."
purpose: "One panel style everywhere, as Kees asked: scroll bars in the corner, dividers across."
proof: [engine/src/backends/imgui/EditorUi.cpp, engine/src/backends/imgui/GuiImGui.cpp, engine/src/backends/imgui/ImGuiTypes.h, engine/src/backends/imgui/test_editor_ui.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

EditorUi.ThemesApplyLiveAndComeBackTheSame passes with ScrollbarSize 12 at the 1.5 scale and padding 0. In the editor at 100%: zoom the Scene tree's, Inspector's and Project's right edge: the grab touches the 1 px border, the picked row's highlight reaches the grab, the Inspector's dividers and the violet rule under its title run to the border, under the bar. check_panel_style OK. Not run here.

## The lesson

A scroll bar that "touches the edge" is its grab, not its frame: measure what is drawn, and put the padding inside the frame to zero when the grab must be flush.
