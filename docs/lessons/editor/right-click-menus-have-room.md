---
id: editor/right-click-menus-have-room
title: "Every right-click menu has room around its rows, so no letter touches the edge"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, menu, context-menu, padding, popup, right-click]
what: "Kees, 4 Dec: the right-click menu on an asset was cut off; it needs more margin so every letter shows."
why: "Context menus took the window padding of the editor's compact size, so the last letter of a row and the shortcut sat on the border."
how: "gui::beginPopupContextItem and beginPopupContextWindow push a padding of at least 0.9 by 0.6 font sizes and a least width of 12 font sizes while the menu window begins, then pop it (as tooltips do). Every right-click menu in the editor goes through them. [theory] until a PC look: if a row still clips, it is the row's width sum, not the padding."
purpose: "A menu that cuts its words looks broken and hides what a row does."
---
One place for every right-click menu, so a new one gets the room without asking for it.
