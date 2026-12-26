---
id: editor/layout-as-shares
title: Editor layouts are stored as shares and refitted to the window
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [149, 150]
tags: [editor, imgui, docking, layout, resize, panels]
what: An editor layout saved on a 3840-wide screen left a game view of about 190 px at 1900 wide.
why: The game view must stay usable whatever the window size.
how: ImGui docking gives every size change to the central node, so side panels keep their big-screen pixels; store the layout as shares and refit when the window size changes.
purpose: Any docked tool UI stores shares, not pixels.
source: job sheet TEST-149-150
proof: [showcase/editor/task150/]
---

## Lesson (tested)

The same imgui.ini from a 3840 run gave a ~190 px game view at 1900 before the change and about 1040 px
after. When you set a dock node's size yourself, ImGui applies it a frame or two later; read the sizes back
only after that, or your own change looks like a drag by the person.
