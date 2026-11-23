---
id: controls/touch-stick-and-button
title: A stick and a button work with two fingers at once
area: controls
kind: fix
status: queued
date: 2026-11-22
tasks: [218]
tags: [touch, phone, multi-touch, jackhammer]
what: "Kees's phone note (VN35) said only one touch worked at a time: holding the stick stopped the jackhammer button."
why: A phone game is played with two thumbs, one on the stick and one on the buttons.
how: "A test now holds a finger on the stick and another on the fire button, wanders the stick for 30 frames and lets the button go while the stick holds. The touch model passes it, so the fault is in the phone path, not in TouchControls; the test stays as the guard and the phone path needs a real-device repro."
purpose: "A touch layout may rely on several fingers; the model keeps each finger's control until that finger lifts."
settings: []
proof: []
---

## What happened

On Kees's phone, holding the stick stopped the jackhammer. In the cloud the model (kke/TouchControls.h) was driven with two fingers and keeps both: the button stays held while the stick moves, and the stick stays after the button lets go.

## The fix

No engine change was needed in TouchControls. `tests/test_touch_controls.cpp` `AStickAndAButtonWorkTogether` pins the behaviour. What is left is the device path (Android SDL finger events, the mouse SDL makes from the first finger, `InputModule::claimTouchControls`), which needs a phone or `KKE_VIRTUAL_TOUCH_SCRIPT` on a build with a screen.

No finger cap exists anywhere on the touch path: `TouchControls` and `TouchGestures` keep a list of fingers, and the UI's pressed-button map is keyed by finger. Tests `TakesAsManyFingersAsTheScreenReports` (stick, every held button and five more fingers at once, lifted in reverse order) and `TenFingersOnTheGlassStillPinchWithTheFirstTwo` pin it (Kees 2026-11-22: accommodate every finger the screen reports).

## How to check it

`kke_tests --gtest_filter='TouchControls.*'`. On a phone: hold the stick, then press the jackhammer's button, keep both down for ten seconds.

## Lesson

When touch fails with two fingers, test the model with two fingers first; if it passes, look at what the platform does with the second finger before the model sees it.
