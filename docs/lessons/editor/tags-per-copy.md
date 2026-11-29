---
id: editor/tags-per-copy
title: Tags per copy - one generated piece can be garbage while its asset is not
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, tags, interactions, generated, generator rules, gen.place, copy key]
what: Tags were per asset only, so every crate in a level had the same tags; a generator could not be told "this one goes in the bin" and its rules could not read tags while placing.
why: "Editor plan 158-10: click any generated interior item and tag it for that asset everywhere or only this copy; the generator's rules read the tags."
how: "interactions.json files a copy's own tags as copy:<key> with the marker = first (so an empty own list still counts). The key of a generated piece is gen:<generator>/<seed>#<placement>, stable for the same seed; a script's model uses its placed key. interact::tagsFor picks the copy's list, else the asset's; interact.tags/has/near, gen.place ontag and gen.tagged all read it. The Interactions section has Only this copy; editor.tag does the same from Lua."
purpose: Mark single generated pieces for game rules (garbage, pickup, inventory) without changing every copy of the asset.
settings:
  - name: copy key
    default: "gen:<generator>/<seed>#<placement>"
    range: "ScriptModule::copyKey"
    does: what a copy's own tags are filed under
proof: [showcase/editor/task158-13/]
---

## What happened

The Interactions section (158-6) gave tags to an asset: every copy shared
them. A generated level often needs one piece to differ (the crate by the
bins is garbage, the one in the shop is stock), and a generator had no way
to act on tags while it placed pieces.

## The fix

`khy/Interactions.h` (`ownTagsEntry`, `ownTags`, `tagsFor`),
`ScriptModule::copyKey` / `tagsOf`, `interact.*` reading them,
`gen.place(..., { ontag = {...} })` and `gen.tagged` in
`ScriptGenPlace.cpp`, **Only this copy** in `EditorInteractUi.cpp`
(`EditorModule::putTags`, one undo step), and `editor.tag`.

## How to check it

`Interactions.OneCopyKeepsItsOwnTagsEvenNone`. By hand:
`KHY_OPTION_GENERATED=1 KHY_EDITOR=1 ./khy demo dungeon_demo`: the picked
wall shows Only this copy on and garbage lit; the log says gen.tagged finds 1.

## Lesson

Give a generated piece a key made of what made it (generator, seed,
placement), not of when it was spawned: the same seed finds the same piece
again, so edits to one copy survive a rebuild of the level.
