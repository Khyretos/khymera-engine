---
id: destruction/rubble-goes-quiet
title: Rubble settles and goes quiet within seconds
area: destruction
kind: fix
status: merged
date: 2026-11-14
tasks: [132, 132b, 132d]
tags: [rubble, sleep, settling, sounds, implosion, physics]
what: After the implosion about 370 rubble bodies stayed awake and made 20 to 60 loud contacts a second for 83 s (2840 impact sounds in two idle minutes).
why: Jittering, clattering rubble that never rests sounds and looks wrong and costs frames.
how: "RigidBreakables settling: after a short wait the whole pile sleeps at once; pieces still moving stay awake, calming damping eases the heap down, and a cap ends the wait."
purpose: Use these defaults for any breakable heap in a game; count what the player hears, not internal events.
source: 132 and 132b PC runs 2026-11-13; docs/BREAKABLES.md 'Coming to rest'
settings:
  - name: settleAfter
    default: 2 s
    does: wait before the pile may sleep
  - name: settleSpeed
    default: 0.15 m/s
    does: below this a piece counts as still
  - name: settleFlying
    default: 0.75 m/s
    does: above this a piece is a mover and stays awake
  - name: settleCalm / settleDamping
    default: 0.5 s / 8 per s
    does: calming damping after the heap is down
  - name: settleMax
    default: 2 s after heap down
    does: the most the wait may run
proof: [showcase/physics/task132b/]
related: [destruction/street-holds-60-fps, physics/count-what-the-player-notices]
---

## Result

Quiet 6 to 7 s after the charges in all 5 PC runs (9 s in the real window), down from 83 s.

## Lesson 132b (tested)

A rule that waits for "nothing at all moves" never fires on a big heap of hull pieces: something always
slides off somewhere. The cloud test passed because it dropped the heap one way, on one compiler. Dropping
it five ways (threads, charge delays) showed the PC's problem: any piece over settleFlying reset the whole
2 s wait.

## Lesson 132d (tested)

GCC 16 put the heap to sleep three times before the second blast (GCC 13 once). Count what the player hears
and sees (awake, loud, still waking late), not how many internal events it took to get there.
