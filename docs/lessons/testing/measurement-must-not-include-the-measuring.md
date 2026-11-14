---
id: testing/measurement-must-not-include-the-measuring
title: A measurement must not include the measuring
area: testing
kind: fix
status: merged
date: 2026-11-12
tasks: [15k]
tags: [fps, counter, recording, capture, png, threads]
what: "The fps counter in recordings measured the camera, not the game: a frame also saved its picture."
why: Kees compares before/after clips by the counter; a counter that includes saving lies.
how: Pack the PNG on writer threads, then time what is left of the saving and take it out of the number, with a note under it.
purpose: Any profiler or counter in a game leaves its own cost out, and says so.
source: job sheet TEST-15k
settings:
  - name: FpsCounter::frame(seconds, savingSeconds)
    does: frame time without picture saving
related: [testing/speed-videos-show-fps]
---

## Numbers (cloud, kke_demo, 150 pictures)

On the game's thread a frame took 271 ms with saving against 227 ms without; with one writer thread 235.5
against 234.9 ms. `FpsCounter.LeavesFrameSavingOutOfTheNumber` plays a 160 fps game that saves a picture for
30 ms every second frame: the counter says 160 and notes "47 with frame saving". A frame can never count as
free (2% of it stays when the clocks disagree).
