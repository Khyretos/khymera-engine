---
id: animation/crawl-through-low-spaces
title: "Too low to crouch: crawl on hands and knees, fitted under the roof"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122d, 122e]
tags: [crawl, crouch, low-ceiling, cave, clipping, gait, procedural, walk-demo]
what: "Kees's walking simulator needed a low cave the character crawls through, but the starter player could not even crouch on the ground, and no crawl clip ships with the engine (UAL1 has a crouch walk only)."
why: "A body that walks upright into a low roof goes through it, and Kees hates clipping. Caves, vents, under tables and fences: games need a believable way through spaces lower than a crouch."
how: "The ceiling over the feet and 0.45 and 0.85 m ahead (where it goes, so it ducks before its head gets there) picks standing (1.85 m of room), crouching (1.3 m: the crouch walk, a 1.2 m capsule) or crawling (a 0.75 m capsule, 0.42 m/s since task 122e: at 0.6 a swinging hand passed a person's limits); it stands up only where the taller capsule fits (RigidWorld::setCharacterHeight refuses otherwise). The crawl is made over one still frame of the crouch walk taken as it begins (task 122e: from the live clip each limb rolled with the clip's swing, 155 pops), after CharacterIk: the trunk tips level (hips over the knees, shoulders over the hands), the four limbs walk in the lateral sequence (left hand, right knee, right hand, left knee, a quarter cycle apart, 70 % of the cycle down, so three are always on the floor), the gait runs on the distance covered (a limb on the floor never slides), the feet lie in line with the shins, the head comes up. Then the body's own capsules (khy::BodyShape) are tested with rays against the roof and the walls; the hips go down (to 0.30 m at most) and the body moves aside until they clear, at once going down and eased coming back up."
purpose: "Any character that must get through a space lower than a crouch: crawl spaces, vents, low caves, under fences. Fit the posed body to the space with its capsules, not the bones, and drive the gait from distance so planted limbs stay put."
kees: "we still need an extension of where they crawl into a space and walk ... through a small cave crawling"
source: Kees 2026-11-14 21:50 UTC, on walk_demo after task 122b
settings:
  - name: KHY_CRAWL
    default: 1
    range: 0 or 1
    does: 0 turns the crawl off (under a low roof the body only crouches), to compare
  - name: Crawl::Settings stride / stance
    default: 0.42 m / 0.76
    range: 0.3-0.6 m / 0.6-0.8
    does: how far the body moves per cycle of the four limbs, and the share of it each limb is down
  - name: Crawl::Settings minHipHeight / margin
    default: 0.30 m / 0.02 m
    range: 0.25-0.45 m / 0-0.05 m
    does: the lowest the fit may put the hips for a low roof, and the gap kept to the roof and walls
  - name: room to stand / crouch (PlayerModule::updatePosture)
    default: 1.85 m / 1.3 m
    range: m over the floor
    does: below 1.85 m of ceiling it crouches, below 1.3 m it crawls
proof: [showcase/3d-gameplay/task122d/]
related: [animation/layers-must-not-pop-the-pose, feel/no-clipping, animation/human-joint-limits, animation/walk-tall-with-a-straight-stance-knee, effects/held-flames-burn-in-the-basket]
---

## What happened

Kees described walk_demo as a walking simulator for procedural animation, with
a stretch "where they crawl into a space". The starter player had no crouch on
the ground at all (the crouch button only let go of a ledge) and the engine's
clips have no crawl.

## The fix

- `games/template/animation/PlayerModule.cpp` `updatePosture`: rays up from the feet and
  ahead pick standing, crouching or crawling, the capsule's height and the
  speed; C (pad B) toggles a crouch; Lua `player.crouch(on)`, `player.jump()`,
  `player.gesture().posture/crawl/ceiling/clearance`.
- `games/template/animation/PlayerBody.cpp`: the crouch walk mixer (`Crouch_Idle_Loop`,
  `Crouch_Fwd_Loop`, played so its stride covers the ground), stand-tall off
  while low, the crawl layer last.
- `games/template/PlayerCrawl.{h,cpp}`: the crawl itself (trunk, lateral
  sequence gait on distance, feet, head, the capsule fit with rays).
- `demos/walk_demo`: the route (dunes, beam, cave, gap, a 0.85 m crawl cave,
  run and jump, lantern, brazier); the torches' lights in their flames, the
  lantern's in its glass via `player.onHeld`.

## How to check it

`tests/test_player_crawl.cpp`: on the mannequin's crouch walk in a made-up
cave, the trunk lies about level, three limbs are always down, a hand or knee
on the floor moves less than 4 mm a frame, nothing goes into the floor, and in
a 0.85 m and a 0.72 m cave (the lower one with the hips lower) and close to a
wall the body's capsules stay out of the roof and the walls.
`tools/anim_weight/record_122d.sh` records the route and the crawl before
(`KHY_CRAWL=0`) and after.

## Lesson

Under a roof lower than a crouch, crawl: tip the trunk level, walk the limbs
in the lateral sequence on the distance covered, and fit the body's capsules
under the roof and off the walls with rays, lowering the hips before anything
goes through.

## Soucouyant result (2026-11-15)

Merged with 122d (PC batch 20, HEAD 1ae813f2, 3041 pass), but the crawl still fails its pose-pop check: 155 pops against 62, and the crawling limbs are probably counted as standing steps (14 cm per step). Goes on in 122e.
