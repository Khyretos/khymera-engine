---
id: testing/recording-without-vsync
title: A recording runs without vsync so the fps readout is true
area: testing
kind: fix
status: queued
date: 2026-11-22
tasks: [15k]
tags: [fps counter, recording, vsync, KHY_SHOTS]
what: "A recorded clip's on-screen fps read 63 where the benchmark measures 168, because recordings ran with vsync on and the readout counted the wait for the display."
why: Speed videos show the fps counter; a wrong number there makes every clip look slower than the game is.
how: "When KHY_SHOTS is set the application turns vsync off and lifts the frame cap before the loop starts (as the replay check does), and logs it. The game's time stays the fixed step, so nothing runs faster than it should."
purpose: A recording shows the game's own frame rate, not the monitor's.
settings: []
proof: []
---

## What happened

Round 1 left the saving cost out of the counter, but a default recording still read 63 fps against 168.8 for the same cloth scene in the benchmark: the swapchain waited for the display (FIFO) and the wait was counted as frame time.

## The fix

`Application::run` (engine/src/Application.cpp, next to the `KHY_SHOTS` setup): with shots planned, `setVSync(false)`, `frameRateLimit = 0` and `backgroundFrameRate = 0`, and the log says `TestHarness: recording: no vsync and no frame cap, so the readout shows the game's own frame rate`. docs/TEST_HARNESS.md "Frame rate in a recording" says so.

## How to check it

Run any game with `KHY_SHOTS=100:/tmp/a.png KHY_FIXED_DT=60` (or `tools/check_game GAME --frames 150 --shots 100:/tmp/a.png`) and look for the log line. On a real GPU the readout in a clip is within 5% of the benchmark for the same scene (the PC's check).

## Lesson

A measurement run never waits for the display; the player's settings are for playing.
