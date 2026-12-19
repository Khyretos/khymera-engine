---
id: editor/esc-closes-the-whole-menu-chain
title: "Esc closes the whole menu chain, not only its last submenu"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G914]
tags: [editor, menus, input]
what: "Tester on 5f6dd2289 (row 36): Esc in File > Open Scene > The yard closed only the last submenu; the mouse still over its parent row opened it again at once, so the menu stayed and the next click hit Analyze Project."
why: "Usability log row 36 recheck, LIST G914 leftovers."
how: "DebugUi closes every non-modal popup down to the first modal ask (ClosePopupToLevel). Also: Convex/Exact clicked again on a part of that form makes no empty undo step; the Assets grid shows each tile's pack under its name."
purpose: "One Esc gets out of any menu, undo never has a step that changes nothing, same-named tiles read apart."
proof: [engine/src/backends/imgui/DebugUi.cpp, engine/src/modules/EditorInteractUi.cpp, engine/src/modules/EditorBuilderUi.cpp]
source: "EDITOR, tester 19 Dec"
---

## How to check it

proof-recipe.md "Esc, Exact again, pack names" (item 7 on 5f6dd2289).
