---
id: performance/streamed-work-takes-what-the-frame-has-left
title: "Work streamed a little each frame takes what a 60 fps frame has left, not a fixed share"
area: performance
kind: fix
status: merged
date: 2026-11-16
tasks: [217b]
tags: [streaming, frame budget, time slicing, town, menu, background build, load time, fps]
what: "The town went up behind the menu with a fixed 6 ms a frame. At 21-24 fps that is a small part of each 45 ms frame, so the build took 4-8 s; on a fast frame the same 6 ms leaves time unused."
why: "Kees 2026-11-16 (217 PC run): the town should fill in within about the all-at-once time, with the menu at 60+ fps."
how: "khy_crowd::townShareMs (demos/crowd_demo/src/TownStream.h): the share is 15 ms minus the rest of the last frame (its time minus the town's own share), between 1.5 and 12 ms. A frame that has room builds more, a heavy one less, and frame plus share stay at 60 fps where the rest of the frame allows. KHY_TOWN_BUDGET_MS fixes the share again (to compare). The demo logs 'town streamed over N frames: shares ... longest frame ...' at the end."
purpose: "Any work spread over frames (streaming, background builds): size each slice from the measured frame, aiming at the frame rate, with a floor so it always progresses and a ceiling so no frame hitches."
settings:
  - name: KHY_TOWN_BUDGET_MS
    default: "unset (the share follows the frame)"
    range: 0.5 to 100 ms
    does: a fixed share of each frame while the town builds, as before
proof: [showcase/3d-gameplay/task217b/]
related: [performance/a-start-never-looks-frozen, performance/uploads-never-wait-for-the-gpu-queue]
---

## Tests

tests/test_town_stream.cpp: a fast frame gets the rest of 60 fps, a slow one the least, never more
than the most, the first frame the least, and share plus the rest of the frame is 15 ms across the
range where neither limit applies.
