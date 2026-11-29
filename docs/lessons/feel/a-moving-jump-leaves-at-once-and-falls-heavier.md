---
id: feel/a-moving-jump-leaves-at-once-and-falls-heavier
title: A jump on the move leaves the ground at once and falls faster than it rises
area: feel
kind: fix
status: open
date: 2026-11-29
tasks: [241]
tags: [jump, responsive, floaty, gravity, windup, starter]
purpose: Jumping feels responsive and weighty, not delayed and floating.
what: "Kees on the web demo: he goes down a little and up as if floating, and it is not very responsive."
why: "Every jump wound up first (task 241: 0.15 s crouching even for a tap, to tell a tap from a hold), and it went 1.38 m high under plain gravity both ways (1.06 s in the air)."
how: "Locomotion::Settings::quickJumpSpeed (moving at least this fast a jump takes off at once; at longJumpMinSpeed the long jump), fallGravity (gravity times this past the top; CharacterInput::gravityScale), shortHopGravity (rising with the button let go). The starter: quickJumpSpeed 0.5, fallGravity 1.7, jumpSpeed 4.6. Standing still a jump still squats first."
source: "the starter game, a run and a tap (scratch repro): up 4 frames after the press, top 1.04 m (was 1.34), down after 0.80 s (was 0.93 with the old take-off)"
---

After K. Pittman, "Math for Game Programmers: Building a Better Jump", GDC 2016
(https://www.youtube.com/watch?v=hG9SzQxaCm8): a jump defined by its height and a heavier fall.
