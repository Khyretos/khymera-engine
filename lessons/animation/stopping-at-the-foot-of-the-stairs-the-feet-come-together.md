---
id: animation/stopping-at-the-foot-of-the-stairs-the-feet-come-together
title: Off the foot of a flight at a run, the feet catch up and come together, no split
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [stairs, stair-gait, run, stop, split, walk_demo, stairs-proof]
purpose: Running down a flight and stopping at its foot, the body stands with its feet together under it, not in a split with one foot left on the last tread.
what: "The stairs proof (tools/anim_weight/stairs_proof.sh) caught it: after the run down the body stood at the foot of the stairs in a split, both feet 0.9 m back, the hips 45 cm down, then walked up the stairs on its knees. The old build did the same."
why: "(1) Standing, the stair gait never stepped: a step was only due with the body moving (speed over 0.05 m/s), so a foot left far behind stayed planted. (2) Off the last tread the controller's pace limit rose to the run's 2.8 m/s while both feet were still on the treads 0.9 m back."
how: "StairGait: standing with the feet more than 0.3 m apart along the walk, the foot further from the body steps beside the other. With both feet down behind the body by more than catchUpLag (0.5) of the leg, speedLimit() is at most catchUpSpeed (0.8 m/s) until a step lands ahead again."
source: stairs proof runs before and after (walk_demo START=stairsproof), report.md per part
---

[theory] until a PC run. Counts are in the stairs proof's report.md for each run.
