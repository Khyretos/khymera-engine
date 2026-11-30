---
id: animation/a-standing-step-starts-where-the-foot-is
title: "A standing foot's small step starts where the foot is held, lift included"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122g]
tags: [foot lock, step, pop, knee, stop, turn in place]
what: "Stopping after a walk (and turning on the spot) the standing knee popped 33 degrees in one frame, the calf at 8 m/s."
why: "Pops are the cheapest-looking thing a character can do; this one came every time the walk stopped, so it showed at the end of every route."
how: "The foot lock holds a standing foot at its spot plus the clip's lift (followDown: the ball or heel the clip raises). When the body turns or shifts too far over it, the lock takes a small step (Stepping); that step eased from the bare spot, without the lift, so the foot dropped by the lift in one frame. The step now starts from the held spot with the lift (CharacterIk.cpp, Stepping). Found by turning the fixes off one at a time (KHY_FOOT_LOCK=0, KHY_STANCE_PUSH=0, KHY_FEET_FLUSH=0 each removed it)."
purpose: "Every character with the foot lock: any state change of a held thing must start from where it is drawn now."
kees: "Remove them without making the walk stiff."
source: "122g list item (PC batch 27: 78 pops on the route, 47 at the end)"
related: [animation/real-weight-starts-stops-and-planted-feet, animation/plan-each-step-onto-one-tread]
---

## Lesson

When a held thing changes how it is held, start the new motion from where it
is drawn now; any term left out (here the clip's lift) becomes a jump.

## Proof (cloud, KHY_OPTION_START=lantern, 560 frames)

Before: 1 pose pop (calf_r 33 degrees, frame 492, arriving at the brazier) and
twitches of 8 m/s, 463 m/s^2. After: 0 pops, no twitch there. 90 s standing
after the main light: 0 pops.

## Soucouyant result (2026-11-15)

Merged at 370748d2 (task 122g); the build and tests passed on soucouyant, videos pending in /media/development/Software/khymera-engine/showcase/3d-gameplay/task122g/.
