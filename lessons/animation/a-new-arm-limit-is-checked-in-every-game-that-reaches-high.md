---
id: animation/a-new-arm-limit-is-checked-in-every-game-that-reaches-high
title: "A new arm limit is checked in every game that reaches high"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: ["199b"]
tags: [ik, arms, shoulders, tennis, defaults]
what: "Tennis serves on Windows 149e44c85 met the ball above the racket head: the kick serve 18.4 cm and the flat serve 27.6 cm off the face's middle, against 5.7 and 12.9 cm on 61bc88178. The drives were fine."
why: "CB's play-test batch (58f8c5664a) gave every human arm a 25 degree cap on the collarbone's lift (ArmLimits::shoulderLiftMax, a hang clip had pushed the shoulders into the head). Tennis passes the default ArmLimits{}, so the cap reached it too, and a serve at full reach overhead lost the shoulder height the girdle's shrug gave it. Only CB was checked when the default changed."
how: "Tennis passes its own limits (Body.cpp playerArmLimits(): shoulderLiftMax 0, no cap, as before). KHY_SHOULDER_LIFT_MAX=25 puts the cap back for an A/B."
purpose: "A limit added for one game's pose doesn't take reach from another game's swing."
proof: []
---

Row 199b round 2. When an engine default for a body changes, run the contact or pose checks of every game that uses it
(tennis contact lines, CB hang, KD carry), not only the one it was made for.
Check: Windows tennis N4 rerun (KHY_TENNIS_SWINGLOG=1): kick and flat serve "off the face's middle" back near 5.7 and 12.9 cm or better; drives unchanged.
