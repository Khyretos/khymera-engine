---
id: editor/suggest-parts-long-handles-stay-fixed
title: "Suggest parts marked a wheelbarrow's long handles as turning levers"
area: editor
kind: fix
status: queued
date: 2026-12-09
tasks: [G157]
tags: [editor, animations-screen, interactions, parts]
what: "On a wheelbarrow, the Animations screen's Suggest parts made handle_l and handle_r Animated (turning about their top like a lever), next to the wheel: the very example the screen was made for came out wrong."
why: "Any part with 'handle' in its name was read as a lever, whatever its size: a door's 12 cm handle and a barrow's 1.6 m shaft looked the same to the name rule."
how: "A part named handle is suggested as turning only when its longest side is under 0.5 m (kTurningHandleLength in ObjectPose.cpp); longer ones stay Fixed."
purpose: "Suggest parts gets the common props right on the first press, so a person only refines."
---
Proof: uitest proof check G157 (tools/editor/uitest/proof_1206.py) on a wheelbarrow stand-in (tub, wheel, two
handles, two legs): before, Parts said "3 moving"; after, "1 moving" (the wheel, physical, pivot on its hub).
Test ObjectPose.AWheelbarrowsLongHandlesStayFixedADoorHandleTurns.

The same check also clicks through B (a "tip" animation keyed 0 to 90 degrees about the wheel's hub, scrubbed at
0, 0.5 and 1 s) and C (hand_l / hand_r slots typed onto the grips, Make interaction, the Studio's Frame).
