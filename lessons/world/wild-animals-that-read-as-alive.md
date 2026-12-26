---
id: world/wild-animals-that-read-as-alive
title: Wild animals that read as alive
area: world
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [wildlife, animals, grazing, behaviour]
what: A few hundred animals round a town with a day, a reason for each move, grazing and kills.
why: Animals that only wander look fake.
how: See the body.
source: thread lesson file lessons/wildlife-feelings-grazing-and-kills.md
---

## The lesson as written by its thread

Problem: a few hundred animals round a town should look like they live there: a day, a reason for
what they do, and traces of it in the world, without costing more than a townsperson.

Idea:
1. Utility AI picks the action (flee, hunt, graze, drink, sleep, play, call...). Each species has
   hours (day, night, twilight); out of its hours "sleep" walks it to its den. Hunger above 0.85
   cancels sleep, so a starving hunter still hunts at noon (without it, every predator slept through
   a hungry afternoon and nothing was ever killed).
2. Feelings (Panksepp: content, playful, curious, lonely, afraid, angry) move towards a target with
   their own up and down speeds: fear rises in a moment and fades over half a minute. So the same
   deer in the same spot acts differently after a wolf chased it.
3. Leave marks in the world: grazing shortens the grass tufts it stands in (they regrow), a meadow
   cropped to a third is closed to grazers until it grows back; a hunter drags its kill home behind
   it (AI switched off for the drag, the body placed behind it) and leaves meat at the den.
4. Make it cheap: cache who-feels-what per pair of species, a 16 m grid for scents, an index of
   places by kind. 184 animals went from 9.0 to 4.7 billion instructions a day.

Result (cloud Xeon): 184 animals, 0.38 ms of a 16.7 ms frame at 60 fps. Ten hungry minutes:
387 tufts eaten, 3 kills, 2 dragged home ("a fox dragged a squirrel home to its den").

Check it yourself: `./khy_tests --gtest_filter='Wildlife.*:AiWild.*:ScriptTerrain.GrazedGrassGrowsBack'`
(16 tests pass).

Mistake to avoid: a test that compresses a day into 72 seconds tests the clock, not hunger. Needs and
hunts run in real seconds; test them over real minutes.

From the thread lesson file lessons/wildlife-feelings-grazing-and-kills.md.
