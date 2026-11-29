---
id: performance/the-cheapest-work-is-unneeded-work
title: The cheapest work is the work nobody needs
area: performance
kind: technique
status: merged
date: 2026-11-09
tasks: [PF2d]
tags: [voice, rnnoise, audio, offline]
what: Voice chat cleaned the microphone every frame even offline, where nobody heard it.
why: Pure waste on the game thread.
how: Run work only when someone consumes it; see the body.
source: thread lesson file perf/pf2d/lesson.md
---

## The lesson as written by its thread

**What happened.** Voice chat cleaned the microphone (RNNoise noise suppression plus a SpeexDSP echo canceller) on every 20 ms of sound, on the game thread, every frame. Nobody could hear the result while the game was offline, because nothing is sent then. In the cloud profile it cost 5.5 ms of a 400 ms tennis frame.

**The fix, in the order from the performance rules** ("less work, then memory, SIMD, threads, GPU"):
1. **Less work (the gate).** Ask "who can hear this?" first. Offline: nobody, so drop the sound and keep only a level meter (a sum of squares). Online with another player, or "Hear myself", or alone while talking: clean and code. Result: 5.50 -> 0.08 ms in the cloud, with no thread at all.
2. **Threads (only for what's left).** While someone can hear, the work moves to a `voice` thread that runs as the microphone delivers. The game thread swaps a small plan in and the coded packets out under one lock, once a frame. NetModule (not thread-safe) still sends from the game thread.

**Why the voice can't change.** The same frames go through the same filters in the same order, and only one thread runs `cleanAndCode` at a time. The only new step is at the start of a pass after a quiet spell: the second of old sound in the rings is dropped, because it would only reach the other player as stale noise.

**A/B in one build.** `KHY_VOICE_GATE=0 KHY_VOICE_THREAD=0` is the old way. Comparing inside one binary avoids the -mfma rounding trap from PF2b (see perf/pf2b/lesson.md).

**Try it (tested in the cloud):**
```bash
benchmarks/voice_loopback.sh build/bin khy_demo 30        # PASS: host sent 1656 frames, client played 1253
KHY_VOICE_GATE=0 KHY_VOICE_THREAD=0 benchmarks/voice_loopback.sh build/bin khy_demo 30   # the old way: PASS too
```
Then compare `cleaned N` at the end of a tennis log: offline it says `cleaned 0`. With `KHY_VOICE_GATE=0` it says about 50 a second.

**Sources.**
- J.-M. Valin, "A Hybrid DSP/Deep Learning Approach to Real-Time Full-Band Speech Enhancement", MMSP 2018 (RNNoise; BSD; https://github.com/xiph/rnnoise). Used as before; nothing in it changed.
- J.-M. Valin, "On Adjusting the Learning Rate in Frequency Domain Echo Cancellation With Double-Talk", IEEE TASLP 2007 (the SpeexDSP MDF filter; BSD; https://github.com/xiph/speexdsp). Used as before.
- miniaudio (public domain / MIT-0, https://miniaud.io): the capture callback already delivers on its own thread every 10 ms, which is why the voice thread looks again every 5 ms while active.
- Our own: PF2b profile (perf/pf2b, 2026-11-09) found the cost; cloud numbers above are from `benchmarks/profile.sh` tennis_singles.

From the thread lesson file perf/pf2d/lesson.md.
