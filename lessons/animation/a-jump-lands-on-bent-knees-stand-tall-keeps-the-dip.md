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

Round 4 (the whole jump body, Kees via the coordinator 11:03: "load, extend, arm swing, tuck, soft landing"). KHY_JUMP_TRACE=1 prints the jump phase (JT) and standing tall's numbers (ST) every frame; it found three things undoing the rest:

- Standing tall undid every dip. Where the legs bind (standing, nearly always: the idle stands 4-5 cm short of straight), its rise is capped by the legs' reach, and the reach grows by as much as the dip lowered the hips. So the wind-up's 14 cm squat showed as none (hips 1.09 m against 1.085 standing) and every landing's dip was lifted straight back out. The legs' caps now take the dip off too.
- The drawn body hung 7 cm up after touch-down. The capsule lands on its predictive contact over the floor and comes down to it over the next frame; the drawn body followed at kStepFollow, a quarter second. For 0.25 s after a landing (off stairs), the drawn body snaps down to the capsule.
- From a held standing jump (about 1.5 m up), the landing clip played and sank the hips to 0.65 of standing in 3 frames. From a jump, only a drop past 2.5 m plays it.

The body by phases (PlayerBody::pose, khy::jumpBody):
- Load: a quarter squat through the settle spring (CharacterIk::setCrouch: 14 cm standing, 8 cm long, 6 cm skip, times the load), the hips hinged (trunk 25 degrees), the arms back 45.
- Push-off: in 0.2 s the arms swing to 150 (by the ears) and the trunk straightens.
- In the air: the arms come down and forward as it falls.
- Landing: arms forward 35, chest over the knees 20, faded out over 0.6 s.

The wind-up poses the clip only to 0.05 of its length (at 0.09 the left ankle still rose 17 cm in the held squat). Jump proof problem frames, squat/sunk/jump/verifier: 2/19/29/139 to 2/12/20/126. The held squat reaches 0.86 of standing at its bottom (was 1.0).

[theory] until a PC run. Still open:
- The held jump's landing still reads "stiff" (0.94). The dip (7 cm) comes in the 6 frames before the trace has the feet down, and the right foot comes down from the air clip's tuck over 10-35 frames. The hips sit 3 cm over standing while it does.
- The run tap jump's landing reads collapse (0.65).
- The tap jump's first frames pop the pelvis (pre-existing).

Round 5 (the PC jump proof, 2026-11-30 14:05: squat 2, sunk 18, jump 21, verifier 125; the run tap jump "collapse" 0.65, arm twitches at the landings). A landing at a run dips less (the land speed times 1 - 0.5 of how far past 1.5 m/s toward 4.5 the body goes): the legs take it as the next stride. The jump arms, the trunk and the in-air arm lowering (G108) are on critically damped springs, not plain eases (an ease starts at full speed when its target changes). The take-off swing goes to 130 degrees. Cloud: 2/11/18/127, every landing but the held one "absorbed". KHY_NO_JUMP_BODY=1 turns khy::jumpBody off for an A/B run: the hands' landing twitch (90-170 m/s^2 past at f603-606) is there without it too, so it is older than the jump body; still open.
