---
id: animation/a-body-getting-up-keeps-its-toes-straight
title: "A body on the floor or getting up keeps its toes straight and its feet along the floor"
area: animation
kind: fix
status: queued
date: 2026-11-26
tasks: [rule]
tags: [ragdoll, get-up, feet, toes]
what: "Kees (b64 dungeon spar): on the enemy's get-up the toes were suddenly bent for no reason. The toes belong to no ragdoll body, so the skin gave them the clip's bend (a walk's toe-off) whatever the body did; the foot rode the shin at its standing angle, so a kneeling shin pointed it into the floor."
why: "Kees 2026-11-26 13:01 (dungeon spar film notes)."
how: "ScriptRagdoll::skin, lying and getting up: the toe bone takes its rest pose (straight on the foot) and the foot turns at the ankle toward lying along the floor, at most 45 degrees toes-down and 15 toes-up; straight down (a kneeling shin) it turns the way the shin points. The rise test prints how far the centre of mass gets from a planted foot while the hips lift ('[ rise ] base')."
purpose: "Every ragdoll get-up and lying pose: bones no body carries must not keep a clip's moment."
proof: [engine/src/ScriptRagdoll.cpp, tests/test_jolt_ragdoll.cpp]
source: "Kees's dungeon spar notes 2026-11-26 13:01"
related: [animation/a-held-weapon-is-drawn-from-the-pose-that-is-drawn]
---

## How to check it

`KKE_OPTION_SPAR=auto ./kke demo dungeon` on the PC: knock the partner down and watch its feet as it
gets up, slowed down. [theory] until that film.

## Lesson

A bone that no body carries must have a pose that fits what the body is doing, not the clip's.
