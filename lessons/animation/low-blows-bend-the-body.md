---
id: animation/low-blows-bend-the-body
title: A low blow bends the body at the hips and knees, and the whole swing comes down with it
area: animation
kind: fix
status: queued
date: 2026-11-25
tasks: [224, M3k]
tags: [sledgehammer, swing, low, bend, hips, knees, reach, two hands, pose check]
what: "A sledgehammer swing at a waist-height wall: the body stayed upright, so the hands could not reach the hit point (pose check: 120 of 230 frames with a fault, 'reach target')."
why: "A tool hit lower than the hands' natural height needs the body to bow and bend the knees; a straight body with stretched arms looks wrong and stops short."
how: "TwoHandSwing::aim measures how far the hands at the hit are below lowFrom and sets a bow (degrees at the hips) and a drop (m at the knees) from it; the reach check uses the chest where the bow puts it (lowChest). PlayerBody::bendForLowBlow bows spine_01..03 and drops the pelvis, eased in over the wind-up and out on the way back (lowNow). The wind-up's and follow-through's hand places shift down and forward with the chest too: without that the top hand folded onto its shoulder after the hit."
purpose: "Any two-handed strike at a low target (axe, pick, sledge, shovel): bend the body first, then place the hands from the bent chest, and move the whole swing path with the body."
kees: "make the sledgehammer animations not janky (task 224, M3k low blows)"
source: cloud 7-scenario swing test (zz_swing_scenarios.lua), side-view frames
settings:
  - name: lowFrom / lowFull
    does: "1.05 m / 0.45 m: the bend starts when the hands at the hit are below lowFrom and is full lowFull below it"
  - name: lowBowMax / lowDropMax
    does: "45 degrees / 0.28 m: the most the body bows at the hips and drops at the knees"
proof: [games/kreative_destruction/TEST-224-M10.md]
related: [animation/hold-a-tool-by-its-grips, animation/verify-procedural-motion-frame-by-frame]
---

Waist-height scenario, pose check frames with a fault: 120 -> 0 of 230
in the 7-scenario run; the other six unchanged. Not measured yet: knee
height (hands below 0.6 m). [theory] until the PC films it.
