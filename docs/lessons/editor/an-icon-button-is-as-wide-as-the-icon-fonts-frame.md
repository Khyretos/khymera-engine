---
id: editor/an-icon-button-is-as-wide-as-the-icon-fonts-frame
title: "An icon button is as wide as the icon font's frame, not the text's"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G935]
tags: [editor, layout, text-size, 1080p, title-bar, toolbar]
what: "At 150% text on a 1920x1080 screen the window's close button was pushed off the right of the title bar, the scene view's toolbar was cut after the camera button, and the Assistant's model box read \"Qwen o\"."
why: "Proof run of G935 on a5bb6ba30, 20 Dec (Kees: a generic 1920x1080 screen is fully supported)."
how: "Room for icon buttons was counted as gui::frameHeight() (the text font's), but ui::iconButton is square in the icon font's frame, which is wider at large text sizes. New ui::iconButtonSide(icon) gives the real width. The title bar also keeps its right group's and play controls' widths as last drawn, starts the search box only where both fit and shrinks it (to the magnifier alone when the words do not fit). The scene toolbar squeezes two steps more: Plans without its name (level 4), then the view toggles folded into one View options menu with their names (level 5). The Assistant puts its buttons under the model box when the box would not show the model's name (up to 14 em)."
purpose: "Every button of the editor shows at every supported text size on a 1080p screen."
proof: [engine/src/modules/EditorShellUi.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorAssistantUi.cpp, engine/src/backends/imgui/EditorUi.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Fresh layout, editor at 1920x1080, text size 150%: the title bar ends with minimise, maximise and close inside the window; the scene toolbar shows a View options button and everything after the camera up to the game UI eye; the Assistant's model box shows the whole model name. Again at 100% and 80%: as before (no menu, Plans named). Not run here.

## The lesson

Count a row's room with the widths the widgets really take: a button in another font has that font's frame. Where the sum is unsure, keep the width as last drawn and use the larger.
