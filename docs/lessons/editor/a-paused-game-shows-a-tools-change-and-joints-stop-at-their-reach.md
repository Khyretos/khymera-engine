---
id: editor/a-paused-game-shows-a-tools-change-and-joints-stop-at-their-reach
title: "A tool's change shows on a paused game; joints move by IK and stop where they can't go"
area: editor
kind: fix
status: queued
date: 2026-12-03
tasks: [rule]
tags: [editor, pause, pose modifier, reposeNow, weapon styles, hand pose, ik, ccd, joint limits, reach, gizmo, w e, unsaved, highlight, xyz]
what: "In the Weapon Styles view (n74) Kees turned the thumb to 180 on all three axes, then to -180, and saved. Nothing changed on the fighter. The gizmo was on the bones, but dragging it showed nothing. The other hand had one number, not X/Y/Z. W did nothing on a finger. Nothing said what was unsaved or out of reach."
why: "Two causes. A paused game doesn't run update(), so a pose modifier never lays on what a tool changed. And 180 on X, Y and Z is no turn at all: Ry(180) Rx(180) Rz(180) is the identity. A finger has rings only, so W had nothing to do. A number with no limit can name a place the body never reaches."
how: "ModelModule::reposeNow(id) runs one copy's pose modifier now, with no time passing. Weapon Styles calls it each frame while the game is paused, and reachBone calls it between IK passes. Hand-pose turns are limited to 90 degrees each way, so the identity trap can't happen and a finger keeps a joint's range. W on a hand bone moves its joint: the bones above it in that hand (two at most, never the main hand) turn by CCD within their limits. The gizmo stays where the joint got to. The other hand has X/Y/Z in the blade's axes: offHand as [across, edge, along], with 15 cm at most off the line. E on the other or free hand turns its wrist. A place past reach is clamped (main hand 1 arm length, free hand 0.95) and shown in red, with the cm it is short. The picked joint gets an orange ring and lines to the joints it carries, red while out of reach. A banner says 'Changed, not saved'. weaponstyles.check proves it with the game paused: a 45-degree finger turn must move its joint, and a 1 cm move must land."
purpose: "Any editor tool that changes what a pose modifier, a constraint or a script reads while the game may be paused. Any gizmo on a joint: arrows move it by IK within limits, rings turn it."
kees: "I'm not seeing the rotation being applied at all ... everything that has to do with rotation and position needs to be able to be manipulated and quickly toggled with W and E ... if a hand position is impossible to reach, you just like highlight it in red."
source: "Kees 2026-12-03 via the coordinator (Weapon Styles, n74). CCD as Blender's IK constraint and Unity Animation Rigging's chain IK do it; W/E as Unity, Godot and Blender's gizmo keys."
related: [editor/numbers-step-from-the-keyboard-and-points-take-the-gizmo]
---

## Lesson

A tool must show its change whether the game runs or not: lay the pose on again itself. A joint's position moves the
bones above it, within their limits. What can't be reached is clamped and said in red, never stored as a wish.

## Proof

[theory] until BUILD's run of `KHY_EDITOR_RUN=120:weaponstyles.check` on the PC prints two PASS lines, and Kees drags a
finger with W.
