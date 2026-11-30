---
id: animation/a-jump-lands-on-bent-knees-stand-tall-keeps-the-dip
title: A jump lands on bent knees; standing tall keeps the landing's dip instead of undoing it
area: animation
kind: fix
status: open
date: 2026-11-30
tasks: [241]
tags: [jump, landing, settle, stand-tall, wind-up, jump-proof, gmb]
purpose: Every landing absorbs with the knees and hips, about a quarter squat (gmb.io/jump), never on straight stiff legs.
what: "Kees 2026-11-30: 'the jumping is still bad'. The jump proof (KHY_PROOF_START=jumpproof tools/anim_weight/stairs_proof.sh) measured the hips at 0.97 to 1.00 of standing in the half second after a standing jump landed: stiff legs. During a held jump's wind-up the clip's crouch lifted a foot 7 cm and the motion verifier saw both feet up on the ground."
why: "CharacterIk::standTall took the landing's dip (m_dip, negative going down) away from its target instead of adding it, so it lifted the hips back up by the dip and as much again. The dip itself was small too (0.022 m per m/s of falling speed, 11 cm at most)."
how: "standTall's target adds m_dip (in the model's units). Settings::Settle: perLandingSpeed 0.05, maxDip 0.18 m, frequency 2 Hz, damping 0.8. CharacterIk::setPlantBoth: the template PlayerBody plants both feet while the wind-up crouches on the ground. Jump proof, lowest hips share after landing: tap jump standing 1.00 to 0.88, long jump onto the stairs 0.92 to 0.89, run tap jump 0.74 to 0.65."
source: jump proof runs 2026-11-30 (report.md Landings table); gmb.io/jump (Ryan Hurst, GMB Fitness)
---

Round 2 (2026-11-30): the pelvis's spring never bounces over standing (it lifted the hips to 1.07 of standing after the held jump), the landing clip only after a real drop (over 1.5 m: from a held jump its crouch sat the hips at 0.58), and a standing hold loads to 0.6 of the clip's crouch (its bottom held the hips at 0.54: squat frames 17 to 7).

Round 3: the wind-up poses only the clip's crouch, to 0.09 of its length (kWindupTo): posed to 0.3 (kJumpFrom), both ankles rose 60 cm with the body still on the ground, legs tucked as if in the air. Squat frames 7 to 2, motion verifier problems 194 to 139, the held load a quarter squat (0.75).

[theory] until a PC run. Still open: the held standing jump lands with the jump clip still on and the hips over standing (0.94 after touch-down); the tap jump's first frames pop the pelvis (pre-existing). Next: hips back and arms swinging on the load (GMB), a tuck in the air.
