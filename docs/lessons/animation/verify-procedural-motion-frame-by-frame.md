---
id: animation/verify-procedural-motion-frame-by-frame
title: "Verify procedural motion frame by frame: which body part broke which rule"
area: animation
kind: method
status: queued
date: 2026-11-24
tasks: [218]
tags: [verifier, test, limits, joints, balance, overlap, grip, reach, twitch, ik, procedural, editor, cli]
what: "Bad poses (a sledge hand off the handle, an arm through the body, both feet ahead) were found by eye, one video at a time, and nothing said which setting caused them."
why: "Procedural layers fight each other in ways a person only spots by luck. A tool that checks every frame against the body's limits and names the setting turns tuning into numbers."
how: "khy::MotionVerifier (engine/src/animation/procedural/MotionVerifier.cpp) is fed the drawn pose each frame and checks joints (defaultJointLimit or the project's limits, knee backwards, knee and elbow folded), capsule overlaps (arm in trunk, held item in body), grips, IK reach, balance (centre of mass from capsule volumes over the feet standing; both feet ahead or behind moving, gated by acceleration so starts and stops pass), both feet up without a jump, and twitches (TwitchMeter). Each violation keeps the body part, frames, the worst amount and frame, the context and the settings that drive it. runLocomotionScenario walks the starter body's layers over a kerb, stairs or flat ground. Five doors: the editor's Animation panel Check motion switch (khy::watch::setMotionCheck), Lua player.verifyMotion / motionReport, ./khy verify <project> or scenarios, KHY_VERIFY_MOTION=1, and tests."
purpose: "Any character body, any scenario: before tuning a swing, a carry or a gait, run it with the verifier and tune against its report, not against a video alone."
kees: "a verification tool of testing the situation it is being programmed for ... what body parts moved beyond their limits that caused this, and how can we tweak that against the numbers"
source: "Kees 2026-11-23 (sledge swing). Hof, Gazendam & Sinke 2005, The condition for dynamic stability, doi 10.1016/j.jbiomech.2004.03.025; Winter, Biomechanics and Motor Control of Human Movement."
settings:
  - name: MotionVerifier::Limits feetAhead / feetBehind / standMargin
    default: "0.12 / 0.20 / 0.05"
    range: m
    does: how far both feet may be ahead or behind the centre of mass moving, and outside the feet standing
  - name: MotionVerifier::Limits steadyAccel / runSpeed
    default: "2 / 2.5"
    range: m/s^2 / m/s
    does: harder than this is a start or a stop (balance rules relax); faster than this both feet up is a run's flight
  - name: MotionVerifier::Limits overlap / heldOverlap / grip / reach
    default: "0.02 / 0.01 / 0.04 / 0.04"
    range: m
    does: how far an arm or held item may sink into the body, a hand be off its grip, a hand or foot off its target
related: [animation/balance-rules-feet-hips-held-arms, animation/human-joint-limits, animation/layers-must-not-pop-the-pose]
---

## Lesson

Turn "it looks wrong" into a count: feed every frame to a checker that
knows the body's limits, and report the body part, how often, how far
past and which setting drives it. Gate balance rules on acceleration: a
start leans forward and a stop leans back on purpose.

## Proof (cloud harness: tests/test_motion_verifier.cpp, UAL clips)

Each check catches a pose made wrong on purpose (knee bent backwards,
both feet up at a walk, a hand 20 cm off a grip, a handle through the
chest, bent far forward). The engine's scenarios (flat walk, kerb +-5 cm
walk and jog, run start at a kerb both ways, carry 10 kg and 20 kg,
8 stairs up) have 0 Joint, Overlap, Balance and Airborne frames; only
twitches are left (flat walk 9 of 240 frames; stairs up 131 of 240, the
calves up to about 750 m/s^2 against 60: the stair gait's next fix).
The starter game played headless with KHY_VERIFY_MOTION=1: PASS, 167 frames.
