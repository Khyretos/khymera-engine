---
id: world/scripts-leave-hand-edited-land-alone
title: "A script that shapes the land every run asks terrain.info().edited first"
area: world
kind: technique
status: queued
date: 2026-12-19
tasks: [rule]
tags: [terrain, editor, level, holes, kreative-destruction]
what: "The editor's terrain brush work (cut hole, flatten, paint) is saved and put back on the land when the game makes it. A game script that paints, sinks or cuts the land on every run did it again over the hand edits, so a street cut in the editor came back. terrain.info() now says edited = true when the saved work went on this land."
why: "Kees 19 Dec: everything in a level must be editable in the editor; he could not remove part of the KD terrain to rebuild the street."
how: "ScriptTerrain::create sets m_editsLoaded when terrain_editor.kkterrain loads on the new land; terrain.info pushes it as edited. Game scripts skip their own paint, SinkLand and HoleLand work when it is true, or do only what the editor did not touch."
proof: [engine/src/ScriptTerrain.cpp, docs/api/lua/terrain.yaml]
source: "EDITOR plan 19 Dec (editor level plan, part b2)"
---

## How to check it

Cut a hole in the land in the editor's Terrain panel, Save, restart the game: `terrain.info().edited` is true and a
script that checks it leaves the hole alone. With no saved terrain work the field is false and scripts run as before.
