---
id: animation/carry-in-both-hands-keeps-the-chest-square
title: A two-handed carry keeps the chest square; an overhead blow slides the top hand down
area: animation
kind: fix
status: queued
date: 2026-11-25
tasks: [224, B14, B15]
tags: [sledgehammer, two hands, run, walk, hold, overhead, slide, chest, shoulders, pose check]
what: "Running with the sledgehammer: 84 of 140 frames with an arm fault. Overhead onto the ground: 41 of 230 frames bad (the lower hand pushed into the face, the tool 4 cm through the head, the handle's end in the belly)."
why: "The run clip turns the shoulders against the hips with each step, about 0.2 m back and forth at each shoulder (KKE_SWING_LOG=1 KKE_HOLD_LOG=1). People carrying something in both hands keep the chest square to it. And with the hands fixed on the handle, a blow at the ground cannot be reached without the lower hand ending in the belly; people slide the top hand down to the lower one on the way down."
how: "kke::steadyChest turns spine_02/03 back by 0.85 of the shoulder line's yaw off the facing, eased out during a swing. The overhead swing: the hands lead and the head lags (the grip moves with the square of the turn), the wind-up goes round groundDip further for a ground hit, and the top hand slides 0.75 of the way to the lower one by the hit (TwoHandSwing::slideAt; aim adds the slide to the reach)."
purpose: "Any two-handed carry or blow (sledge, axe, pick, crate): steady the chest against the gait's arm swing; let the hands lead a heavy overhead blow and slide together on a long handle."
kees: "some holding positions for walk and run; an alt fire where the back arches (overhead), good for breaking concrete plates on the ground"
source: cloud holds test (m12-test/zz_holds.lua) and the 11-scenario swing test, side-view frames
settings:
  - name: steadyShare
    does: "0.85: how much of the clip's shoulder turn the hold takes out (1 = the shoulders stay square)"
  - name: overheadSlide
    does: "0.75: how far the top hand slides toward the lower one by an overhead hit"
  - name: groundDip
    does: "0.7 rad: the handle's angle below level at a hit on the ground"
proof: [games/kreative_destruction/TEST-224-M12.md]
related: [animation/low-blows-bend-the-body, animation/hold-a-tool-by-its-grips]
---

Running hold, pose check frames with a fault: 84 -> 0 of 140. Overhead onto
the ground: 41 -> 2 of 230. Seen in the cloud frames (side view): the head
stays up behind while the hands come down, then whips over; the hands meet
near the handle's end at the hit. [theory] until the PC films it in motion.

## Standing hold: upright at the shoulder, never across the body (2026-11-25)

Kees chose from three pictures. A diagonal across the body (both hands across, the
head low in front of the other foot) passed the pose check (left hand 4 cm off in 2
of 125 frames) and still "looks terrible ... you are breaking the character's wrist".
Upright by the top hand's shoulder "is an actual realistic hold"; low across the hips
"looks fine as well". So `kke::TwoHandSwing::holdIdle` is now the shoulder hold (the
walking one), `holdLow` keeps the old one. Before recommending a hold, look at the
wrists in the picture: a forearm across the chest with the wrist bent back is out,
whatever the numbers say.
