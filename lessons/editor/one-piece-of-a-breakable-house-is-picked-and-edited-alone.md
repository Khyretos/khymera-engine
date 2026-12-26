---
id: editor/one-piece-of-a-breakable-house-is-picked-and-edited-alone
title: "One piece of a breakable house is picked, hidden, deleted or moved alone"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G943, G923]
tags: [editor, breakables, selection, undo, save]
what: "A breakable house could only be picked, hidden, deleted or moved whole: a wall panel or a post could not be reached on its own, against the rule that everything in a level is selectable, movable, deletable and saved."
why: "Kees 19 Dec: everything can be selected and manipulated; items inside houses hard to reach. LIST G943, split from G923."
how: "Piece keys '<breakable key>/<piece>' go in the saved hiddenBodies/removedBodies/movedBodies. ScriptBreakables::setEdits hides a piece's bits from the picture, deletes it with takeChunks (bonds go with it), moves it after RigidBreakables::detach; taking one back restores a snapshot taken before the first edit into the same id (restore as=). Editor: double-click or right-click picks the piece; handles, Del, Hide, Inspector Pieces."
purpose: "Any single part of a breakable house can be picked and edited, undone and saved, and the rest still breaks normally."
proof: [engine/src/ScriptBreakablesPieces.cpp, engine/src/modules/EditorPiecesUi.cpp, tests/test_breakable_buckets.cpp]
source: "EDITOR, LIST G943 19 Dec"
---

## What also changed

- `RigidBreakables::restore` indexes the joints it makes again (their strength reaches the bonds they sit on, and
  removeJoint finds them): a restored wreck's nails held nothing before. `snapshot` keeps only joints still holding.
- Taking a piece edit back makes the breakable again: fasteners driven into it in this run re-find their pieces
  (Fasteners::update looks them up by piece), crumbs made from it keep their own ids.

## How to check it

proof-recipe.md "One piece of a house" (item 13). Test BreakableBuckets.OnePieceIsHiddenDeletedOrMovedAloneAndComesBack.
