---
id: editor/module-panels-and-missing-sounds-read-like-the-editor
title: "A game's own panel gets a tab icon; missing sounds with no library stay out of Problems"
area: editor
kind: fix
status: queued
date: 2026-12-15
tasks: [G706, G707]
tags: [editor, dock, panels, problems, audio]
what: "Row 158 audit, Showcase in the editor: its \"Khymera Showcase\" panel sat as a bare tab with no icon among Problems and Output, and Problems listed \"No sound for footstep.default / impact.*\" although the game has no sound library at all."
why: "ui::Panel::begin passed a game's title to ImGui as it was, while the engine's panels use ui::title(icon, name). AudioModule warned once per missing event even when loadLibrary had already said (as info) that there is no library."
how: "Panel::begin gives a title without its own ## id the module-panel icon through ui::title (id '###<title>'). A missing event is info when there is no library or a generated sound plays; only a library that lacks the event warns. Whether the PC's showcase ships a library is still a PC check. [theory: not built]"
purpose: "The editor's tabs and Problems read the same for engine and game parts; Problems lists only what someone should fix."
proof: [engine/src/ui/Panel.cpp, engine/src/modules/AudioModule.cpp]
source: "row 158 audit partial on 2267162eb/b10a04365, faults 4 and 5"
related: []
---

## How to check it

Showcase (khy_demo) in the editor: the bottom dock's Khymera Showcase tab has the tool icon like the module panels.
With no sound library, Problems has no "No sound for" lines (the Output log still has them as info).

## Lesson

A message repeated per item after a one-time cause was already reported is noise: report the cause once, the items in the log.
