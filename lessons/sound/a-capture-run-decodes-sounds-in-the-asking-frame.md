---
id: sound/a-capture-run-decodes-sounds-in-the-asking-frame
title: A capture run decodes sounds in the frame that asks, not on a worker
area: sound
kind: fix
status: queued
date: 2026-11-23
tasks: [102d]
tags: [determinism, audio, capture]
what: With KHY_FIXED_DT and KHY_AUDIO=on, recordings were decoded on a worker thread, so a sound (and its caption) started on a different frame each run.
why: Picture comparisons at a fixed frame were flaky (2 of 4 Hebrew main menu runs differed at frame 120).
how: AudioModule::decodesOnWorker is false in a fixed-step run. Without KHY_AUDIO=on the mixer already follows the game clock; 6 cloud runs of the main menu gave one identical picture.
purpose: Same inputs, same frame, same picture.
proof: []
---

Test: `AudioModule.AFixedFrameTimeRunsSilentUnlessAskedForSound` (decodesOnWorker cases).
Check on the PC: 20 runs of the Hebrew and English main menu with KHY_FIXED_DT=60 and KHY_SHOTS=120:x.png give one md5; also once with KHY_AUDIO=on.
