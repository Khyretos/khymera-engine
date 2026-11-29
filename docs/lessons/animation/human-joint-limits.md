---
id: animation/human-joint-limits
title: Body parts move with human speed and acceleration limits
area: animation
kind: direction
status: merged
date: 2026-11-14
tasks: [122b]
tags: [twitch, jitter, balance, joint limits, rate limiter, superpower, weight]
what: Every joint and limb has human speed and acceleration limits, so nothing twitches or jumps (for example 5 cm in one frame) while the body settles or balances. Superpower moves are an explicit exception.
why: A person balancing does not twitch an arm ten times; twitching is the clearest sign of a fake, weightless body.
how: khy/MotionLimits.h PoseRateLimiter limits speed and acceleration per joint on what the procedural layers add to the clip (legs and pelvis are left to the foot lock). TwitchMeter measures drawn motion past the clip's own.
purpose: Any game with procedural animation (IK, gestures, balance) keeps these limits on; lift them only for powers.
kees: a muscle or a person cannot move within a certain speed ... when you try to balance yourself, you don't twitch your arm 10 times
source: Kees 2026-11-14 17:31 (review of the 122 walking tour)
settings:
  - name: KHY_BODY_LIMITS
    default: 1
    range: 0 or 1
    does: per-joint speed and acceleration limits on the procedural layers
  - name: player.superpower(s)
    range: Lua
    does: lifts the limits for a superhuman move
  - name: KHY_ANIM_STATS
    default: 0
    range: 0 or 1
    does: logs 'body limits' lines; tools/anim_weight/check_log.py reads them
proof: [showcase/3d-gameplay/task122b/]
related: [animation/hands-stop-at-surfaces, animation/stance-leg-carries-the-weight, feel/no-clipping]
---

## Gotchas found while building it (task 122b, cloud)

- A twitch meter on (drawn - clip) counts a foot that the lock holds still as a twitch. Measure the
  drawn motion PAST the clip's own motion.
- The rate limiter and a keep-out guard can deadlock: the limiter's straight path goes through the
  object, the guard pushes back each frame, and the hand stays 12-23 cm short. Fix:
  `Gestures::State::handOnContact` eases the limits off at the bottom of a pick.

Status: handed off, waiting for the PC run and Kees's look.

## Soucouyant result (2026-11-14)

Merged at df8010cd. 315 of 7200 tour frames are still past the limits
(perf/task122b/twitch-frames.txt), mostly calf and foot, plus a one-frame
body jolt at 5.47 s. Follow-up: task 122c.
