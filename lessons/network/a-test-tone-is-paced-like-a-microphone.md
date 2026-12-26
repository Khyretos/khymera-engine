---
id: network/a-test-tone-is-paced-like-a-microphone
title: A test tone is paced like a microphone, not sent in one burst
area: network
kind: fix
status: queued
date: 2026-11-23
tasks: [PF2e]
tags: [voice, test, flaky]
what: KHY_VOICE_TONE made the tone per game frame, so a slow frame sent a burst bigger than the 25-frame jitter buffer.
why: The loopback test then lost frames in about half the runs, depending on the host's frame time. A real microphone never sends a burst.
how: The tone backlog is capped at 0.1 s per frame (5 frames); the rest is dropped like a full capture buffer.
purpose: A test source behaves like the real one, so a failing run means a real problem.
proof: []
---

PF2e: the loopback test passed about half the runs. The tone was made per game
frame (`dt * 48000` samples at once), so a host frame over 0.5 s sent more than
25 voice frames together and the client's jitter buffer skipped them. Fix: cap
the tone backlog at 0.1 s per frame. Test: `JitterBuffer.AToneBurstWithinTheCapLosesNothingALongOneDoes`.
Check on the PC: `tools/benchmarks/voice_loopback.sh` ten times in a row.
