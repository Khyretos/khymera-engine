---
id: editor/a-pick-outlines-what-is-drawn
title: "In the UI tab a pick outlines what is drawn; the UI view has no Files side bar"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, ui tab, layers, pick, crosshair, outline, side bar, files]
what: "Kees, 4 Dec: picking the crosshair in the UI tab selected a giant area; the Files tab beside the UI view added nothing."
why: "The engine's crosshair is its own page: a body as big as the screen holding a 0 x 0 anchor with the bars inside. The pick outlined the body's box (the whole screen) with the margin and padding bands over all of it. The UI view's side bar listed the game's files while its own left column already lists the pages."
how: "EditorUiTab's shownBox: a body, or an element with no size, outlines the box round its drawn children (a wrapper as big as the page is looked through), without the box-model bands. The UI view's sideLists is empty, so its side bar is hidden as Ctrl+B hides it."
purpose: "Any picker over nested boxes: outline what the person sees, as a browser's dev tools do for an element with no size, not the empty box that holds it."
kees: "If I select the crosshair it selects a giant area and I don't know why."
source: "Firefox and Chrome dev tools highlight the drawn extent of an element; Godot hides docks a view does not use."
related: [editor/ui-tab-shows-how-a-page-is-built]
---

## Lesson

A pick in the UI tab outlines what is drawn, and a view shows only the side panels it uses.

## Proof

[theory] until the PC run: UI tab, pick the crosshair page: a small box round the cross. The preview not scaling with the
frame (same voice note) is still open: the pages are in dp and the scale follows the frame, so a screenshot is needed.
