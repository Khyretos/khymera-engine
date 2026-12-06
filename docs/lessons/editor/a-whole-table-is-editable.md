---
id: editor/a-whole-table-is-editable
title: "A game's whole balance table is editable in the editor with one line"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [editor, tune, balance, editor-first, inspector]
what: "Editor-first audit 6 Dec: KD keeps hundreds of numbers in 00_balance.lua and CB keeps its numbers in data JSON files; none could be changed in the editor, only as code."
why: "Kees's rule: every tool and mechanic must be viewable and editable in the editor. A tune.number call per value would mean hundreds of lines, so it never happens."
how: "tune.table(key, t, label) walks the table (nested tables and arrays too), declares each number (slider 0 to 4x) and boolean (tick box) as a setting <key>.<path>, writes the saved value into the table and keeps a link so each editor change lands in the table at once. The Inspector groups settings by the key before its last dot and folds the groups. Test TuneScript.AWholeTableBecomesSettingsAndFollowsTheEditor."
purpose: "Balance is tuned by dragging sliders in the running game, not by editing code."
---
Code: engine/src/TuneScript.cpp (tune.table), engine/src/modules/EditorInspector.cpp (groups).
Audit with the remaining one-line fixes per game: editor-first-audit-1206.md.
Trap: call it once, where the table is made. Called again on the same table, the defaults would be the tuned values.
