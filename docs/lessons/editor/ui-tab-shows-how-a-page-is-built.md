---
id: editor/ui-tab-shows-how-a-page-is-built
title: The UI tab - a game's RmlUi pages on a real screen, picked, moved and saved
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, ui, rmlui, rml, rcss, hud, menus, live edit, phone, screen presets, save]
what: Nothing in the editor showed the game's UI. The menus and demo panel were RML strings inside C++, the starter's card was RML inside a Lua script, and there was no way to see how RML, RCSS and Lua fit together or to change a page without editing code.
why: "Kees: a tab that is specifically UI, where you see the outline of the viewport and you can just add elements to it, and in the 3D scene turn it on or off ... if I ask you to make a game, I can see you live editing stuff with live reloading."
how: Move the C++-built pages into engine/ui/*.rml (a dev build reads the file, a shipped one a copy embedded at build time). A UI tab draws the running game in a frame shaped like a real screen, lists every document and element, outlines their boxes, picks the smallest element under the mouse, moves and sizes it in dp with one undo step, edits text and styles live, adds elements from a palette with ids, and shows the file line behind the pick. Save writes small edits into the .rml (only the style attribute, text or new child it changed). A toggle hides the game UI in Scene and UI.
purpose: See and change a game's UI where it runs, on the screen sizes it ships to, and keep the files readable.
settings:
  - name: Screen
    default: 1920 x 1080
    range: fill, 1920x1080, 1280x720, 2400x1080, 1080x2400, 2048x1536, 3440x1440
    does: the frame's shape; the UI lays itself out again for it
  - name: Show game UI
    default: "on"
    range: on / off (UiModule::setHidden)
    does: draws or hides every RmlUi page (no layout or input while hidden)
  - name: drag snap
    default: 4 dp
    range: toolbar magnet (Ctrl flips)
    does: moved and sized values round to 4 dp, else 1 dp
  - name: KKE_EDITOR_UI_PICK
    default: none
    range: element id
    does: picks that element at start (pictures, tests)
proof: [showcase/editor/task158-12/]
---

## What happened

Kees asked twice for a way to see the UI: its outline on the screen, its
parts, and the RML/RCSS/script behind it. The editor had nothing; the
engine's own menus were string literals in C++.

## The fix

- `engine/ui/game_shell.rml`, `engine/ui/demo_panel.rml`: the pages as files.
  CMake turns each into bytes in `generated/UiPagesEmbedded.cpp`;
  `kke::uipages::text(name)` reads the file in a dev build, else the copy.
- `kke/RmlPatch.h`: find an element by id in RML text (skipping comments,
  counting nested tags) and change only its `style` property, its text, or
  add a child, so Save keeps the author's layout and comments. Unit tests.
- `UiModule::setHidden`: no draw, no layout, no input while hidden.
- `EditorUiTab.cpp`: the tab (tree, frame, styles, palette, source, Save).
  The game area is set to the frame, so the UI really lays out at that size.
- `ui.open` marks its document with `data-kke-script` so the tab can say
  which script made a page.

## Why this way

Writing the whole document back out from RmlUi's element tree would lose
comments, order and formatting, and RmlUi does not keep the source text.
Small text edits by id keep the file the author's. Elements without an id
show changes live and the tab says Save needs an id.

## Proof

Pictures in showcase/editor/task158-12/ (cloud): the starter's guide card
picked on a 1920x1080 frame, the showcase menu's rows picked with its
file and line. Tests: RmlPatch.* (3).

## Soucouyant result (2026-11-15)

Merged with 158-12 (PC batch 23, HEAD d9cf9cd4, 3072 pass): editor audit 38 of 38, the UI tab and phone frame work.
