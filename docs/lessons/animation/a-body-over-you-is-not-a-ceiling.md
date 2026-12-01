---
id: animation/a-body-over-you-is-not-a-ceiling
title: "A moving body over you is not a ceiling: crawl only under the level"
area: animation
kind: fix
status: merged
date: 2026-11-16
tasks: [196b]
tags: [crawl, crouch, posture, ragdoll, combat, raycast]
what: "In the 196 PC spar the player ended on hands and knees: the starter player's low-space check (PlayerModule::updatePosture) cast its ceiling rays against every body, so the sparring partner's ragdoll leaning in over the player's way read as a roof under 1.3 m and the player crawled. In the spar the crouch button (the dodge) also toggled the crouch."
why: "Nobody drops to a crawl because someone leans toward them; a posture change nobody chose looks like a bug and takes the fighter out of the fight."
how: "The ceiling rays only see static and kinematic bodies (RigidWorld::raycast with an accept filter that skips Motion::Dynamic): the level's roofs, not ragdolls, thrown crates or swinging lamps. The dungeon spar calls player.crouch(false) every frame, so C / B is the dodge only."
purpose: "Any automatic posture (crouch, crawl, duck) driven by rays: test against the level, not against moving bodies."
proof: [games/template/animation/PlayerModule.cpp]
source: "Task 196 PC run 2026-11-16 (showcase/3d-gameplay/task196/spar-auto.mp4), task 196b brief: no crawl pose unless chosen"
related: [animation/crawl-through-low-spaces, animation/hit-reactions-have-a-time]
---

## What happened

The spar's partner is a powered ragdoll (task 196): its bodies are dynamic Jolt bodies. Leaning
back and forth in front of the player they crossed the three upward rays the starter player casts
0, 0.45 and 0.85 m ahead of its feet, so the "ceiling" dropped under 1.3 m and the posture went to
the crawl. It only stands again where the tall capsule fits, so it stayed down.

## The fix

`games/template/animation/PlayerModule.cpp` `updatePosture`: the upward rays take an accept filter that skips
dynamic bodies. `demos/dungeon_demo/scripts/sparring.lua`: `player.crouch(false)` each frame.

## How to check it

`KHY_OPTION_SPAR=auto ./khy demo dungeon`: the player stays on its feet through the whole fight;
`player.gesture().crawl` stays 0. Low roofs in the level (the walk demo's crawl passage) still crouch and crawl the player.

## Lesson

A posture that the world forces on the body asks the level, never the moving things in it.
