---
id: editor/a-panels-scroll-bar-sits-on-its-edge
title: "A panel's scroll bar sits on its edge and a divider runs across it, in every panel"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, ui, style]
what: "The Scene tree and Project lists are borderless scrolled parts inside a padded panel, so their scroll bars stood a padding (12 px) in from the panel's edge and ImGui's dividers stopped 12 px short on both sides. gui::beginChild now grows such a part over the padding on the right (and bottom when it fills the rest) with a widened clip, and gui::separator spans the panel; one place, every panel."
why: "User 19 Dec 16:00 NL: why is the scroll bar of the project and the scene viewer so far to the left; why don't all screens have the same styling; dividers should almost reach the end."
how: "khy/PanelEdges.h (edges::grow, edges::divider, plain numbers, tested); GuiImGui.cpp beginChild/endChild push a clip to the inner rect and keep the panel's content size as asked (no new scroll bar); separator widens the work rect for one call. tools/ci/check_panel_style.py refuses raw ImGui::BeginChild/Separator and per-panel scroll bar styles."
purpose: "Panel looks come from the shared wrappers, never from each panel, so a new panel cannot drift."
proof: [engine/include/khy/PanelEdges.h, engine/src/backends/imgui/GuiImGui.cpp, tests/test_panel_edges.cpp, tools/ci/check_panel_style.py]
source: "EDITOR, user message 19 Dec 16:00 NL"
---

## How to check it

Editor on any game, default layout. Scene tree and Project panel with more rows than fit: the scroll bar touches the
panel's right edge (as the Assistant's chat touches its border). A section's divider in the Inspector reaches almost
both sides. `python3 tools/ci/check_panel_style.py` passes.
