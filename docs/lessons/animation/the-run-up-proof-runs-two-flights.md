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
proof: [demos/walk_demo/scripts/walk.lua, tools/anim_weight/stairs_proof.sh, games/template/animation/PlayerModule.cpp, games/template/animation/PlayerBody.cpp]
source: "Kees 2026-12-01: \"The only thing I haven't seen is running up the stairs\""
related: [process/one-player-module-for-every-game]
---

Cloud run (640x360, software-drawn): the stone stairs pass (lowest hips 0.64-0.77, one squat frame jogging down). Found, not yet fixed: sprinting up the everyday steps lunges (hips 0.27 of standing, f2052-2058: the lead foot two treads up while the body comes from below); jogging up them dips to 0.57; walking away sideways from the foot of the stone stairs squats to 0.23 (f1227-1242: a foot stays on the first tread). [theory] until the PC run.
