---
id: animation/the-run-up-proof-runs-two-flights
title: "Running up stairs is proved on deep and everyday steps, with the feet in view"
area: animation
kind: fix
status: open
date: 2026-12-01
tasks: [122i]
tags: [stairs, proof, run, sprint, feet, sole-view, walk-demo]
what: "Kees had not seen running up the stairs, and the walk demo's only flight has deep 0.4 m treads, which the stair gait never takes two at a time (maxTwoTreads 0.65): a run up everyday stairs, two treads a step, was never filmed."
why: "The stairs proof (START=stairsproof) walks and runs one flight; the feet view (RIL demo 25, PlayerBody::soleView) lived only in the old template PlayerModule."
how: "walk.lua: a second flight left of the stone stairs, 0.18 m up and 0.28 m deep (two treads 0.56 m: taken two at a time at a run), the sand levelled at its foot; START=runproof jogs and sprints up and down both flights with a stop at each end (stairs_proof.sh KHY_PROOF_START=runproof KHY_PROOF_FRAMES=2600), filmed from the flight's own side. The feet view is in the shared PlayerModule (showSoles, KHY_SOLE_VIEW=1) and the walk demo has the DebugDrawModule it draws with."
purpose: "One run shows every pace on both kinds of stairs, frame-checked, with what each sole found."
proof: [demos/walk_demo/scripts/walk.lua, tools/anim_weight/stairs_proof.sh, games/template/animation/PlayerModule.cpp, games/template/animation/PlayerBody.cpp, engine/src/animation/procedural/StairGait.cpp]
source: "Kees 2026-12-01: \"The only thing I haven't seen is running up the stairs\""
related: [process/one-player-module-for-every-game]
---

PC film 1 (9a68b7911) matched the cloud: squat 45, sunk 2, sole 4, jump 68 of 2600 frames, and the shot went behind a desert rock at the foot of the everyday steps (scattered, no collider, so the shot's ray check missed it).

Round 2:
- **Walking away sideways from the foot of the stone stairs** (hips 0.23): the stair gait stayed on across the sand. Its "feet on two floors" rule saw every long step on the slope land a few cm under the other foot. Now two floors need a step between them: the ground halfway between the feet is one of the two floors on stairs and about halfway up on a slope. (A slope allowance by distance broke the motion suite's step up from standing, stairs-5: a both-feet-up frame.) Cloud: 0.23 → 0.67, squat frames 32 → 0.
- **Sprinting up the everyday steps** (hips 0.27): a sprint runs the flight on the clip's legs (StairGait's jog: from 2 m off the samples end after one riser, which counts as a short rise), and the body on the stair spring hung 0.26-0.3 m under the capsule. The spring lags a 2 m/s climb by kStepLag. In that jog the body is now kept within 0.1 m of the capsule. Cloud: 0.27 → 0.44, squat 7 → 2. Still open: the right toe 195 mm into a step at f2052-2055 (the clip's foot lands two treads up). Stepping the flight with the gait instead fixes it, but holds the sprint to the legs' pace (1.2 m/s here), which breaks Kees's no-speed-lost rule (motion suite stairs-6: 92% of the pace asked for).
- The rock is cleared: the scatter leaves the everyday steps and the shot's spot free.

Whole run, cloud: squat 45 → 8, sunk 2, sole 4, jump 68 → 73. [theory] until the PC re-film.

Round 3 (PC film 2, 5a125d611 matched the cloud: squat 8, the walk-over 0.67, the rock gone):
- **The shot going over the runner at 22 s**: for the everyday steps the shot moves to the flight's other side, and the eased camera swept across through the runner (held 1.6 m off the look point, so high and close over the head). Now it cuts to the new side.
- **The last second**: the tour ended and the camera let go back to the gameplay camera behind the body. A proof's film now keeps its last shot to the end.
