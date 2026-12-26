---
id: controls/press-and-hold-clash
title: A press and a hold on one button clash
area: controls
kind: technique
status: merged
date: 2026-11-13
tasks: [131]
tags: [controls, hold, tap, press, modifier, shift, clash]
what: "The crane cab toggled before every rebuild: Y was both 'interact' (press) and 'start again' (hold), and the press fires the moment the hold starts."
why: Hidden double actions make controls feel random.
how: "Put a hold on a button only if its other job is a tap (fires on a quick release), and make the clash check treat press + hold as a clash. Same family: a modifier another action holds on its own (Shift for sprint) turns every plain key into its chord."
purpose: When adding a hold action in a game, make the other action on that button a tap.
source: job sheet TEST-131
related: [controls/one-shared-layout]
---

## Tested

`DemoControls.HoldYToStartAgain` holds Y for 70 frames and checks that `interact` never fires while `reset`
does; with Y as a plain press it failed. `DemoControls.SprintingDoesNotTurnKeysAround` covers Shift.
