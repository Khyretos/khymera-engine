---
id: testing/before-after-fps-name-the-cause
title: A before/after video with a big fps gap says why next to it
area: testing
kind: method
status: merged
date: 2026-11-15
tasks: [190, 132b, 132c]
tags: [fps, video, before after, recording, uncapped, KKE_FIXED_DT, jackhammer]
what: "In the jackhammer street's before/after video the fps was very low on one side and very high on the other, and nothing said why."
why: Kees reads the counter in the clip; a gap with no reason looks like a broken recording.
how: "Both numbers were true. The before clip is 132b's street run: the readout averaged 75 fps (13.4 ms) and fell to 47-56 near the end, when one blow on the soil cut the whole road loose as one body of 113 pieces (fixed in 132c). The after clip is the fixed street. Both runs are recordings (KKE_SHOTS + KKE_FIXED_DT): the game does not wait for the screen, so the counter shows what the machine can do, often 150-300 fps, not the 60 a played game shows with vsync. The counter already leaves picture saving out (task 15k): the same 132b runs logged 75, 124 and 225 fps without saving and 9-13 fps with it. The gap is the fix plus an uncapped counter, not the capture."
purpose: "Every before/after clip gets one line beside it on the showcase page naming what changed and that the counter is uncapped; when a gap surprises, read the run's 'recording:' log line before suspecting the capture."
kees: I do not understand why the frame rate was very low by one and then very high by another.
source: Kees 2026-11-15 04:29 UTC (showcase review)
settings:
  - name: recording log line
    does: "'recording: N frame(s) ...: X ms a frame without frame saving (F fps, what the readout shows), Y ms with it' at the end of every KKE_SHOTS run"
proof: [perf/task132b logs (task132c-pc-street-jackhammer-side.log 13.39 ms / 75 fps, implosion 4.45 ms / 225 fps, range 8.09 ms / 124 fps)]
related: [testing/speed-videos-show-fps, testing/measurement-must-not-include-the-measuring, destruction/street-holds-60-fps]
---

## The numbers behind the clip

From the 132b PC runs (2026-11-14, `recording:` lines, 2560x1440, 2 writer threads):

| Run | Readout (frame saving left out) | With saving |
|---|---|---|
| Jackhammer street (the "before" side) | 13.39 ms, 75 fps; 47-56 fps after frame ~1050 | 80.5 ms, 12 fps |
| Range, slow motion | 8.09 ms, 124 fps | 106 ms, 9 fps |
| Implosion | 4.45 ms, 225 fps | 79.2 ms, 13 fps |

The street's drop was the 132c bug (the whole road as one body); 132c's
"after" street shows the fixed, uncapped rate. A played game with vsync
on stops at the screen's rate, so the high side of a recording is headroom,
not what a player sees. To check a number outside a recording, run the
scene under the benchmark (KKE_BENCHMARK, docs/TEST_HARNESS.md).

## Soucouyant result (2026-11-15)

Merged with 190 (PC batch 21, HEAD 0156d3f1, 3042 pass). The showcase page now shows a one-line note under a video from a <file>.note.txt next to it, used here to name the cause.
