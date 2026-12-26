---
id: testing/speed-videos-show-fps
title: Before/after speed videos show the fps counter on both sides
area: testing
kind: direction
status: standing
date: 2026-11-12
tasks: [rule, 15k]
tags: [fps, video, performance, before after, counter]
what: A video for a speed-only change shows the fps counter on screen in both the before and the after clip.
why: Without the counter Kees sees no difference between the two clips.
how: Since task 15k speed videos set KHY_FPS=2 (the engine's own counter, which leaves frame saving out of the number) instead of hand-painted numbers.
purpose: Prove a speed gain with numbers the viewer can read in the clip.
kees: without it he sees no difference
source: Kees 2026-11-12 10:27
settings:
  - name: KHY_FPS
    range: 1 or 2
    does: 2 draws the fps counter that leaves picture saving out (task 15k)
related: [testing/measurement-must-not-include-the-measuring]
---

## Why the counter needed a fix first

The old counter timed whole frames, and in a recording a frame also saves its picture, so it measured
the camera, not the game ([the measurement lesson](measurement-must-not-include-the-measuring.md)).
