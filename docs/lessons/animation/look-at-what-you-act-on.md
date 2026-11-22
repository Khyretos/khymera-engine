---
id: animation/look-at-what-you-act-on
title: "An action with an intention brings its look: the eyes turn to it"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122d]
tags: [gaze, look-at, head, intention, pick-up, procedural, starter-player]
what: "Picking up the lantern, the character did not look at it: Gestures added a head turn from the model's forward on top of the clip, so with the body bent down the view ended 27.5 degrees off the lantern."
why: "People look at what they handle. A hand going for something while the eyes are elsewhere reads as a puppet; the look tells the player what the character means to do before the hand gets there."
how: "kke::Gaze (engine/include/kke/ProceduralAnim.h): a point between the eyes and the way it looks are read off the head bone as the pose has it, and the neck and head turn, a share each, until that view points at the target (closed loop, two passes). The view direction eases toward the target and never turns faster than 300 degrees/s; it stays inside 75 degrees of yaw and 40 up / 65 down from the chest; the layer fades in and out over about 0.4 s. The target is Gestures::focus(): the thing it picks up, the point it reaches for, else what Lua player.look(pos) set (walk_demo looks at the brazier while it lifts the lantern to it). PlayerBody applies it last, after IK and the rate limits. The spine's top is left alone by default: it carries the arms, and turned after the hands are placed it moves them off what they hold."
purpose: "Any character that acts on something: pick up, reach, press, aim, talk to. Give the action a target point and let one gaze layer turn the eyes to it, instead of hand-animating a look per action."
kees: "when picking something up, mostly you look at it ... something like a dot representing like their center of view, and then making the forward vector of that dot pointing towards what would be the object ... if you pick something up, mostly you look at it. So these things hopefully can be defined by code."
source: Kees 2026-11-15 04:42, on the 122c walk_demo videos
settings:
  - name: KKE_GAZE
    default: 1
    range: 0 or 1
    does: 0 goes back to the old head turn (Gestures' LookAt added to the clip), to compare
  - name: GazeSettings maxTurnRate / follow
    default: 300 deg/s / 9 per s
    range: 150-500 / 4-15
    does: how fast the view may turn, and how quickly it eases toward the target
  - name: GazeSettings maxYaw / maxPitchUp / maxPitchDown
    default: 75 / 40 / 65 degrees
    range: 45-90 / 25-60 / 40-80
    does: how far the eyes go from the chest's way before they stop at the limit
  - name: GazeSettings spineShare / neckShare
    default: 0 / 0.4
    range: 0-0.3 / 0.2-0.6
    does: the share of the turn the spine's top and the neck take (the head takes the rest)
proof: [showcase/3d-gameplay/task122d/]
related: [animation/weight-means-intention-not-slowness, animation/crawl-through-low-spaces]
---

## What happened

Kees, on the 122c videos: the character does not look at what it picks up.
The old layer (Gestures, kke::LookAt) turned the head by the target's yaw
and pitch measured from the model's forward and added that to the clip.
Bent down for the lantern, the clip had already tipped the head, so the
added turn overshot: the view ended 27.5 degrees off the lantern.

## The fix

- `engine/include/kke/ProceduralAnim.h`, `engine/src/ProceduralAnim.cpp`:
  `kke::Gaze`, the eye point and its forward read off the posed head, the
  neck and head turned until it points at the target, eased, rate-limited,
  limited and faded.
- `games/template/PlayerGestures.{h,cpp}`: `focus()` is the intention's
  target (pick point, reach point, `look()`); `headLayer` off when the body
  has a Gaze.
- `games/template/animation/PlayerBody.cpp`: the gaze last; `KKE_GAZE=0` compares;
  `player.gesture().gaze/gazeOff` report it to Lua.
- `demos/walk_demo/scripts/walk.lua`: looks at the brazier while lifting the lantern.

## How to check it

`tests/test_player_gestures.cpp` `TheEyesGoToWhatThePickUpIsFor`: at the
bottom of the pick-up the view is 27.5 degrees off the lantern with the old
head turn and 3.0 with the gaze (limit 8), the view turns at most 315
degrees/s, and with nothing to look at it returns to the clip's own look
within a second. `TheGazeStaysInsideAHeadsTurn`: a target behind stops at
the yaw limit. In walk_demo the log line's `gaze` and `off` show it live
(cloud: 0.92 and 4.3 degrees while picking the lantern up).

## Lesson

Give every action a target point and let one gaze layer, applied last and
measured from where the eyes actually look, turn the head to it; that one
rule covers picking up, reaching, pressing and aiming.

## Soucouyant result (2026-11-15)

Merged with 122d (PC batch 20, HEAD 1ae813f2, 3041 pass): the gaze check passes.
