---
id: animation/a-sword-cut-starts-where-the-blade-is
title: "A sword is held out in front, and each cut starts where the last one left the blade"
area: animation
kind: direction
status: queued
date: 2026-11-26
tasks: [rule]
tags: [sword, combat, guard, combo, cut, swing]
what: "Kees (dungeon spar): the guard held the sword inward (a kick and he cuts himself), the cuts made a backhand swing and a double movement. Measured on the clips the spar played (UAL 2 Sword_Regular_A/B): each light cut first took the blade back behind the body (tip pointing backward) and only then cut, and the next cut wound up again."
why: "Kees 2026-11-26 15:37: 'you hold the sword in front of you, and if you swing, you kind of extend your arm out, and then you swing inwards'; a combo goes on from where the arm already is."
how: "kke/SwordForm.h: the middle guard (hand ahead of the belly, tip at the other's throat, edge down) and cuts as three keys about the sword shoulder (chamber, strike with the arm out, end on the far side). A cut winds up from wherever the blade is: the cut from the right ends low on the left, where the cut from the left is cocked. Weapon 'form': 'sword' (sword_shield) puts the arm there through a pose modifier on the fighter's body (combat.wield), a placed sword (player.hold) too: in b67 only the partner had it and the player's guard turned inward after a step; the clips keep the legs and the body."
purpose: "Every one-handed sword: guards and cuts from the form, not from clips that wind up behind the body."
proof: [tests/test_sword_form.cpp, engine/src/animation/procedural/SwordForm.cpp]
source: "Kees's sword notes 2026-11-26 13:01 and 15:37 (he sent wikiHow sword guides; the cloud could not open them, the form follows his own words and the common middle guard and basic cuts)"
related: [animation/a-held-weapon-is-drawn-from-the-pose-that-is-drawn]
---

## How to check it

`SwordForm.*` tests: the guard's tip ahead and up, not across the body; a cut from the right goes left and
stays going, the next from the left starts where it stopped and goes right. On the PC: a moving film of
`KKE_OPTION_SPAR=auto ./kke demo dungeon`, slowed down. [theory] until that film.

## Lesson

A swing is a path from where the blade is: give every cut its chamber, strike and end, and chain them end to chamber.
