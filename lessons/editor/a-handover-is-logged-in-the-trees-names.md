---
id: editor/a-handover-is-logged-in-the-trees-names
title: "Move into Scene and its undo log the breakable by the name the Scene tree shows"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G906]
tags: [editor, breakables, log, naming]
what: "After Move into Scene and undo, the log called the breakable 51 or 52 (the scene's copy that went), while the Scene tree showed it back as Breakable 47."
why: "G906 r3 check on c4c650beb, 20 Dec (passed; seen)."
how: "The only line was KD's 00_handover.lua, which leads with the id that went. ScriptModule::handOverBreakables now writes its own line in the tree's names (breakableName: \"Breakable 47 (shed_furniture.lua)\"). On the move it says what it is in the scene now, and on the undo, which breakable is back and that the scene's copy went. KD's line now leads with the breakable that KD's references follow now."
purpose: "The log and the tree call one thing by one name."
proof: [engine/src/modules/ScriptModule.cpp, engine/include/khy/modules/ScriptModule.h, games/kreative_destruction/scripts/00_handover.lua]
source: "EDITOR, proof-run note 20 Dec"
---

## How to check it

On KD, right-click Breakable 47 and pick Move into Scene (this one): the log says "Breakable 47 (shed_furniture.lua) is in the scene now, as Breakable 51 (...)". Edit > Undo: "Breakable 47 (shed_furniture.lua) is back (the scene's copy Breakable 51 (...) went)" and "00_handover.lua: N KD reference(s) follow Breakable 47 now (was 51)". The tree shows Breakable 47. Not run here.

## The lesson

A log line about something the person can see should lead with the name they see it by.
