---
title: "November 2026: weight, light and real sounds"
date: 2026-11-14
description: Walls break where they are hit, characters move with weight, a town and a dungeon light themselves at night, and every sound comes from a real library.
---
November went into making what was already there feel right: heavier,
darker where it should be, and never faked where the real thing fits in
the frame budget.

## What landed

- **Real fracture.** A hard hit now cuts a wall where it lands, instead of
  along lines decided beforehand. Learned from Müller, Chentanez and Kim's
  2013 paper on volumetric approximate convex decompositions, written anew
  ([Breakable props](/docs/BREAKABLES/)). A wrecking ball swings into a
  building, and a jackhammer street with many loose stones holds 60 fps.
- **Animation with weight.** Clip switches no longer pop (inertialization),
  feet stay planted, turns happen in the right order and the body settles
  after a move. A walking tour shows the body reacting to the world
  (`walk_demo`).
- **A town that lights itself.** Two hundred street lamps, a light in every
  open shop and in every lit flat, all through clustered lights, with
  moonlight and lamp pools that fade with distance
  ([A living town](/docs/LIVING_TOWN/)).
- **A dungeon by torchlight.** Real darkness, lamps that fade with the
  square of the distance, and a carried torch (`dungeon_demo`).
- **Ground mist that reacts** to gusts, wakes and the wind, without rings
  when you look down on it.
- **Real sounds.** Impacts, steps and ambience now play recordings from a
  sound library through named sound events in a data file; the old
  synthesized sounds remain as the fallback ([Audio](/docs/AUDIO/)).
- **Touch controls that say what they do,** and a demo panel that fits on
  a phone ([Touch](/docs/TOUCH/)).
- **Editor panels keep their share of the window** when you resize it.
- **A build for older CPUs without AVX2** that you can make yourself
  ([Platforms](/docs/PLATFORMS/)).

## Next

Human speed limits for every joint so bodies never twitch, hands that stop
at a surface and really grip it, a plain message instead of a crash on a
CPU without AVX2, every demo opening in the editor, a
lessons database that records why each setting is what it is, and a city
with buildings that differ and shelves you can take things from.
