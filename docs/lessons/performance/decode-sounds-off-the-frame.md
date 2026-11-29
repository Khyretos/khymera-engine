---
id: performance/decode-sounds-off-the-frame
title: Decode sounds off the frame, and name every part of a long frame
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [162e]
tags: [hitch, audio, decode, music, ambience, worker, profile, lua zones, frame budget]
what: "After 162d the world builder still had 60 to 110 ms frames at each new layout on the PC (Scripts.update, once Audio.update 73.7 ms), plus ~50 ms frames where no listed part was over 0.3 ms."
why: "A sound library recording is decoded whole the first time it plays (a music track: tens of MB of samples), inside the frame that asked: in the script for audio.event, in Audio.update for impacts. The demo also restarted its music and ambience at every new seed, picking a file to decode again. And the hitch log printed the five slowest parts by their 120-frame average, so a part that was slow only in that frame never showed."
how: "AudioModule decodes a recording not cached yet on a worker (Settings::decodeOnWorker, while a device plays); the voice starts silent (VoiceDesc::loading) and plays from its first sample when ready; a one-shot more than 0.15 s late ends unheard, a loop waits. The demo keeps its music and ambience when the place stays the same. Lua profile zones are always timed and listed by profile.modules, which can order by the last frame; the frame's begin (GPU and swapchain wait) and end (submit, present) are timed too."
purpose: "Any game that plays music, ambience or many recorded one-shots; any hitch hunt: print the long frame's parts by that frame's own time."
settings:
  - name: AudioModule::Settings::decodeOnWorker
    default: "true"
    range: "true / false (silent runs always decode at once)"
    does: "Recordings not decoded yet are decoded beside the frame."
  - name: VoiceDesc::maxLoadWait
    default: "0.15 s"
    range: "seconds"
    does: "How late a one-shot may start; later than that it is dropped. Loops always wait."
  - name: profile.modules(limit, order)
    default: "8, avg"
    range: "1..64, avg or last"
    does: "\"last\" lists what took longest in the latest frame, Lua zones (lua: name) and engine parts (engine: name) among them."
proof: [tests/test_audio.cpp, tests/test_script_vm.cpp, demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

The PC's real-time run of the world builder after 162d (batch 17): the
black view and the sky spike were gone, but generating frames still took
111.5, 93.4 and 68.0 ms (`Scripts.update` 105.9, 91.7, 62.0), the first
filling frame 58.7 ms, one filling frame 75.7 ms (`Audio.update` 73.7),
and three frames of about 50 ms showed no part over 0.3 ms.

The cloud has no sound library, so none of this showed there.

## The fix

- `AudioMixer`: `VoiceDesc::loading` (a `LoadingSound` a worker publishes
  once). The mixer keeps the voice silent until it is ready, then plays from
  the start.
- `AudioModule`: library recordings and the mood's ambience not in the
  cache are decoded on one worker; `update()` moves finished ones into the
  cache. Silent runs (tests, CI) decode at once, so they stay the same
  every run.
- The demo starts music and ambience only when the place changes.
- `profile.push`/`pop` always time (two clock reads) and feed the
  Performance panel and `profile.modules`; `profile.modules(n, "last")`.
  The demo wraps each part of a new layout (`lua: wfc clear models`,
  `wfc look`, `wfc lay out`, `wfc map`, `wfc place`, `wfc crate`, ...).
- `engine: begin frame (GPU and swapchain wait)` and
  `engine: end frame (submit and present)` in the Performance panel.

## How to check it

`./khy_tests --gtest_filter='AudioMixer.*Load*:ScriptProfile.*'`, then on
the PC `KHY_OPTION_AUTO=3 KHY_OPTION_HITCHES=1 ./wfc_demo` in real time:
any `wfc hitch:` line now names the part that was slow in that frame.

## Lesson

Never decode a whole file in the frame that asks for it: start it silent,
decode beside the frame, play it from the start when ready. And when one
frame is long, list its parts by that frame's own time, not by the
average: the average hides exactly the part that spiked.

## Soucouyant result (2026-11-15)

Merged with 162e (PC batch 20, HEAD 1ae813f2, 3041 pass): one hitch left in 60 s (was 8), 53 ms on the first fill in 'wfc place'; goes on in 162f.
