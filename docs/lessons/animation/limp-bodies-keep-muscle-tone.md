---
id: animation/limp-bodies-keep-muscle-tone
title: "Limp bodies keep muscle tone: soft knees and elbows, curled fingers"
area: animation
kind: technique
status: merged
date: 2026-11-15
tasks: [196]
tags: [ragdoll, muscle-tone, joint-rest, fingers]
what: "A fallen ragdoll no longer lies like a plank or a rag: every joint keeps 7% of its muscle, springing toward its rest, knees 12 and elbows 15 degrees bent, fingers curled 0.35."
why: "A dead-straight or totally slack ragdoll looks wrong at once; people at rest keep tension (Kees's video)."
how: "RagdollJoint::restDegrees, tone, stiffness; RagdollDrive::relaxed/restAngle/jointFrequency; Jolt motors SetTargetOrientationCS(identity) for ball joints, SetTargetAngle(straight + rest) for hinges, strength tone at 0.45x the drive's frequency. Per joint in the tuning file and the editor's Ragdolls view."
purpose: "Every ragdoll: give limp joints a little tone toward a natural rest, never zero."
kees: "springy joints keep some tension when limp; fingers rest curled, knees bent about 10-15 degrees"
source: "Kees's video 'Improving ragdolls forever' (youtu.be/yY6vck8SuCY), task 196"
related: [animation/hits-land-on-the-part-and-the-balance-decides, animation/human-joint-limits]
---

## Lesson

A limp body is not a slack one: tone toward a rest pose sells weight and life.

## Soucouyant result (2026-11-16)

Merged at 9ae3fd53 (0 warnings, 3165 pass), +0.10 ms. Proof: showcase/3d-gameplay/task196/ (spar-auto.mp4, spar-hammer.mp4). Open (196b): the tone is too high in the hit reaction (stiff as a board for seconds), and the player can end on hands and knees in a crawl pose.
