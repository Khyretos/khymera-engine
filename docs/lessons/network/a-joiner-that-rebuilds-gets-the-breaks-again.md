---
id: network/a-joiner-that-rebuilds-gets-the-breaks-again
title: A joiner that builds the host's level gets the host's breaks and start again
area: network
kind: fix
status: merged
date: 2026-11-16
tasks: [181b]
tags: [co-op, online, wfc, layout, breakables, crates, rebuild, late join, dungeon]
what: With the host on the wfc layout, a joiner (drawn layout) built the host's dungeon itself, but a crate the host broke before the join stayed whole on the joiner (checksums 0e185f1a against e88e472c, and an error "won't follow the host's breaks"); and the joiner stood 12 m from the host, where its own start had been, inside the host's level.
why: Every screen in an online game must show the same world; a joiner that adopts the host's level must also be put at that level's start.
how: NetModule keeps every level break a client hears (m_levelBreaksHeard); clearBreakables on a client hands them back as pending, so the rebuilt level's breakables get them when bound. A break that doesn't fit the level standing there yet is kept quietly (an info line), and is an error only if it still doesn't fit after the rebuild. dungeon.lua puts a joiner at the host dungeon's start on its first dg.world (Init runs once, not on the scripts' reload) and calls online.stepAside.
purpose: Any game where a joiner first loads its own level and then the host's (options, seeds, generated layouts).
settings: []
proof: []
---

## What happened

The wfc run asked by Kees (host `KHY_OPTION_LAYOUT=wfc KHY_OPTION_SEED=5`): the
joiner logged `the host's dungeon differs from this one: building theirs` and
built the same 33 x 24 cells, but the host's checksum said `crate2+` and the
joiner's `crate2-`. The host's break arrived while the joiner still had its own
drawn dungeon: another fracture seed, so NetModule dropped it with an error, and
`clearBreakables` threw away what was pending. The joiner also kept its old
position (the drawn start, 12 m from the wfc start): it sent states from there,
and the host's movement check bounced it between two places.

## The fix

- engine/src/modules/NetModule.cpp: `m_levelBreaksHeard`; `clearBreakables`
  (client) refills `m_pendingBreaks` from it; replays don't record again
  (`m_replayingBreaks`); a mismatch on a live message is an info line.
- demos/dungeon_demo: first `dg.world` (not sparring) teleports to
  `spots.S[1]` and calls `online.stepAside`; the joiner sends no state before
  that (Online.cpp keepClear), so the host never sees it in the wrong place.

## How to check it

Cloud: host wfc seed 5, joiner on the tour at 100 ms and 5% loss. Before:
checksums differed for the whole run and the closest bodies were 12 m apart;
after: both log `online world v0 checksum 0e185f1a`, the joiner `stepped aside to
1.1, 30.0`, bodies 1.1 m apart, no corrections
(showcase/3d-gameplay/task181b/wfc-coop.mp4).

## Lesson

When a client throws its level away to build the host's, replay everything the
host already said about the level, and place the player again: scripts that
only run once at start won't.

## Soucouyant result (2026-11-16)

Merged at 7929186c (3203 pass). Proof: showcase/3d-gameplay/task181b/ (torch-both-screens.mp4, three-players.mp4, wfc-coop.mp4). The wfc layout (seed 5) stays in sync for a joiner that builds it itself.
