---
id: animation/layers-must-not-pop-the-pose
title: "Layers on a clip must not pop the pose or push it through things"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122e]
tags: [pose-pops, twitch, hang, crawl, jump, inertialization, slerp, clipping, body-limits, walk-demo]
what: "After 122d the PC still showed the hanging knees 7.2 cm in the wall, shoulders 23.3 cm past reach, 155 pose pops crawling (62 crouching), legs whipping 100-160 degrees a frame at the jump, 14 cm slide per crawling step, and the lantern 43 mm in the body."
why: "Kees's body rules: human joint limits, no twitching, nothing passes through objects, the stance leg stays planted. Every one of these was a layer added on top of the clip doing something a body cannot: an eased correction arriving late, a blend taking the short way round, a velocity carried from a run into a jump."
how: "Hang: the out-of-the-wall part of the fit is not eased (only the reach part is), the drawn pose's wall feedback has its own budget so the reach feedback cannot crowd it out, a knee still in the wall swings out round its hip-to-foot line (then the foot comes off the face), and the reach is measured only for a hand that holds. Crawl: made over one still frame of the clip taken as the crawl begins (the shortest-arc aim from the live clip made each limb roll with the clip's swing), the shoulders at 0.8 of the arm's length (at 0.88 the landing hand was past reach and the elbow snapped straight each step), the clip-to-crawl blend kept on one side of the quaternion sphere (a plain slerp swaps sides at 180 degrees: 140 degrees in a frame), a steady 1.2 s fade, 0.42 m/s, hands set down with sin squared, no walking off while still on all fours, and the cave fit counts a roof only above the floor (the floor's underside over a knee had pressed the body down and the knees rode along 9.6 cm a step). Jump: inertialization never carries more than about 1000 degrees a second into a new offset, and the 2x jump clip now plays at 1.4x from its push-off (the crouch would happen in the air). Meters: crawling feet are not standing feet (the crawl has its own hand/knee meter); the carrying arm may pass its speed limit when the limit would drag the carried thing into the body."
purpose: "Any layer that writes bones on top of a clip (IK, fits, procedural gaits, blends, inertialization): hard rules (no penetration) are applied in full every frame, only the comfort parts are eased; build procedural poses from a still base, not from a moving clip; blend along a path that is continuous in time; cap carried velocities at what a limb can do; and measure each kind of contact with a meter made for it."
kees: "a muscle or a person cannot move within a certain speed ... a bounding box cannot go through another bounding box unless specific requirements or rules are applied"
source: soucouyant's 122d run (PC batch 20, 2026-11-15 08:13) through the coordinator; Kees's body rules of 2026-11-14 17:31 UTC
settings:
  - name: KHY_HANG_FIT
    default: 1
    range: 0 or 1
    does: 0 turns the hang fit, its feedback and the knee swing off, to compare
  - name: Crawl::Settings shoulderReach
    default: 0.8
    range: 0.75-0.88
    does: the shoulders' height over the floor as a share of the arm's length (higher straightens the elbows; at 0.88 a landing hand was past reach)
  - name: Crawl::Settings baseUntil
    default: 0.5
    range: 0-1
    does: the still frame the crawl is made over is taken afresh until the crawl weight reaches this (0 = the very first frame, still the upright walk when entered walking)
  - name: Crawl::Settings blendRate
    default: 0.85 /s
    range: 0.6-1.5 /s
    does: the steady rate the crawl fades in and out (eased at both ends); 0.85 is about 1.2 s
  - name: crawl speed (PlayerModule::updatePosture)
    default: 0.42 m/s
    range: 0.3-0.5 m/s
    does: over 0.45 a swinging hand passes 2.5 m/s with three limbs always down
  - name: inertialization carried velocity cap (Inertialization.cpp kMaxRotVel / kMaxPosVel)
    default: 17.5 rad/s / 5 m/s
    range: fixed
    does: the most motion a new inertialization offset takes over from the last one
  - name: jump clip speed / start (PlayerBody.cpp kJumpSpeed / kJumpFrom)
    default: 1.4 / 0.3
    range: 1.0-2.0 / 0-0.4
    does: how fast the take-off clip plays and from how far in (its crouch is skipped)
proof: [showcase/3d-gameplay/task122e/]
related: [animation/hang-rest-pose-stays-out-of-the-wall, animation/crawl-through-low-spaces, animation/human-joint-limits, animation/carried-things-stay-out-of-the-body, feel/no-clipping]
---

## What happened

Soucouyant's run of 122d (with the real Mixamo hang clips) gave: hanging body
7.2 cm in the wall and a shoulder 23.3 cm past reach; pose pops on the route
171, in the cave 156, crawling 155 against 62 when only crouching; a standing
foot sliding 14 cm a step in the crawl; the carried lantern 43 mm inside the
body in 6 frames; `record_122d.sh` failing with "Argument list too long".

The cloud reproduced every number but the carry with the same 24 Mixamo files
the PC has (7.2 cm and 23.3 cm exactly), so each cause was measured, not guessed:

- **Hang, wall:** the knees (thigh capsules) were in the wall in the frames a
  clip blends in (the catch, shimmy to idle), because the fit's shift was eased
  at 14/s and arrived late; and the drawn-pose feedback had one 25 cm budget the
  reach part (arms a few cm short with Mixamo's straight-armed idle) filled, so
  the wall part could not get in.
- **Hang, reach:** the 23.3 cm was the first frame of the catch, the hands still
  a metre from the edge on their way up: no stretched arm, just counted too early.
- **Crawl pops:** (1) each limb was aimed by the shortest turn from where the
  live crouch clip had it, so its twist came from the clip and the calf rolled
  25-30 degrees once a cycle; (2) the landing hand was past the arm's reach and
  the elbow straightened 25 degrees in a frame each step; (3) standing up, the
  clip-to-crawl difference passed 180 degrees and slerp swapped sides (140).
- **Jump pops:** the run's leg velocity went into the jump's inertialization
  offset (35 pops; 4 with inertialization off), and the take-off clip at 2x turns
  the calves 25-72 degrees a frame on its own.
- **14 cm a step:** two causes. The crouch clip under the crawl still said which foot
  was "down", and the stance meter measured the crawl's feet as standing feet. And,
  found only on the whole route (starting in the crawl gave 1.0 cm): a knee's capsule
  a few cm under the floor cast its "is there a roof over me" ray from inside the
  floor and hit its underside. The fit took that for the 0.85 m roof, pressed the
  body down to its lowest (15 cm) and the knees, at the end of their reach, rode
  along with the body: 9.6 cm a planted step in the cloud.

## The fix

- `games/template/animation/PlayerBody.cpp`: the clip's wall push unblended
  (`m_hangWallClip`), the drawn pose's wall feedback apart (`m_hangWallResidual`),
  `kneesOffWall` after the IK, reach measured once the hands hold (and the catch
  time logged); the crawl's own meter (`measureCrawl`) instead of the stance and
  twitch meters while crawling; the carry guard after the limits (`heldInBody`);
  the limits before the crawl and on while it fades; the jump clip at 1.4x from 30 %.
- `games/template/animation/PlayerCrawl.cpp` `clearance`: a roof hit counts only above the
  floor (`m_groundY + 5 cm`); the still frame is taken afresh until the crawl is half
  in (`baseUntil`, the crouch under it blended in).
- `games/template/PlayerCrawl.{h,cpp}`: the still base frame, `shoulderReach`,
  the continuous blend, the steady fade, sin-squared lift.
- `games/template/animation/PlayerModule.cpp`: crawl at 0.42 m/s, no faster while still
  getting up.
- `engine/src/Inertialization.cpp`: carried velocities capped.
- `engine/src/backends/sdl/TestHarness.cpp`, `Application.cpp`: `KHY_SHOTS=@file`, so
  `record_122d.sh` passes its 3800 shot paths in a file.

## How to check it

Cloud (lavapipe, the PC's 24 Mixamo files in `KHY_MIXAMO_DIR`):

- starter game ledge tour: hang fit 7.2 -> 0.0 cm in the wall, a shoulder
  23.3 -> 0.6 cm past reach while the hands hold; hands on the edge 13 frames
  after the hang starts.
- walk_demo from the crawl (1250 frames): 0 pose pops while crawling (was 155);
  hands and knees slide 1.0 cm per planted phase; entered from walking (from the
  gap) 9.6 -> 1.2 cm with the floor fix.
- `tests/test_player_crawl.cpp` `TheFloorIsNotARoof`: the crawling body 6 cm into a
  solid floor sees no roof (98.8 mm before the fix).
- walk_demo from the run (420 frames): 1 pose pop in the jump (was 35).
- `tests/test_player_crawl.cpp` `NoPosePopsDownCrawlingAndUp`: down, 4 s along and up on the
  moving crouch clip, 0 pose pops and 0 twitch frames (TwitchMeter's rule: past 2.5 m/s and
  60 m/s^2 together). A crawling knee swings at 2.4 m/s (2.7 while getting up) and each lift-off
  is about 45 m/s^2: smooth, not a twitch. A swing curve that leaves at the floor's speed was
  tried: peak 2.9 m/s and the kink barely lower, so smoothstep stays.
- `tests/test_test_harness.cpp` `ShotPlansFromAFile`.

## Lesson

A layer on top of a clip must never do what a body cannot: apply hard rules
(out of the wall) in full every frame and ease only the comfort, build a
procedural pose from a still base rather than a moving clip, blend along a path
that stays continuous, and never carry more speed than a limb has.

## Soucouyant result (2026-11-15)

Merged in PC batch 27 at 62ddcf7b (3078 pass, 0 warnings). The crawl clip has 7 pose pops and slides 1.2 cm a phase; the full walking route still has 78 pops on the PC (47 in the end look-round), so the rest goes on in task 122g. Videos /media/development/Software/khymera-engine/showcase/3d-gameplay/task122e/.
