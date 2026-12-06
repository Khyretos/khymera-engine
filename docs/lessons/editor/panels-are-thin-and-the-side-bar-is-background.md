---
id: editor/panels-are-thin-and-the-side-bar-is-background
title: "Thin panel outlines, the front tab in the panel colour, the side bar as background"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [editor, look, theme, panels, tabs, sidebar]
what: "Kees 6 Dec: the windows looked thick (3 px outlines), the left side bar had its own shaded frame with a margin on both sides, and the open tab had a colour of its own, apart from its panel."
why: "Thick frames and a framed side bar eat room and make every panel read as a separate box; a tab in its own colour does not read as part of the panel it opens."
how: "panelEdgeWidth is 1 px; the panel you are in keeps the deeper orange. TabSelected and TabDimmedSelected take the panel's WindowBg (test EditorUi.ThemesApplyLiveAndComeBackTheSame checks every theme). The activity bar draws no fill or outline and has no margin at the screen edge; the margin to the panels is a third of the panel gap."
purpose: "More room for the panels and a calmer screen: the frame is the background, the panels are the content."
---
Code: engine/src/backends/imgui/EditorUi.cpp (panelEdgeWidth, the tab colours), engine/src/modules/EditorShellUi.cpp (activityBar).
Old vs new pictures: editor-look-old.png and editor-look-new.png (cloud, starter game). Not yet seen on the PC.
Trap (Kees 6 Dec, the after picture): a 1 px line laid on the seam between two pixels (rect given half a width outside, or a
dock split at x = 360.4) is smeared over 2 px by anti-aliasing. Round the panel's rect to whole pixels.
Trap 2 (Kees 6 Dec 17:52, "these borders should be the actual borders"): drawn one pixel outside the panel, the menu bar
and the dock's tab row covered the line and the panel's dark edge showed inside it. Draw it on the panel's own outer pixel
row (AddRect on the whole-pixel rect) into the docked window's list, which is drawn after its dock's tab row.
Zoomed crops, before and after the move onto the panel edge: editor-borders-fix-1206.png.
