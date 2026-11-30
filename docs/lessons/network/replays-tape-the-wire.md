---
id: network/replays-tape-the-wire
title: "Replays of online games: record the wire, not the world"
area: network
kind: technique
status: merged
date: 2026-11-01
tasks: [F54]
tags: [replays, network, online]
what: Online replays record the network messages, not the world state.
why: Smaller files, and the replay plays exactly what happened.
how: See the body (tests/test_online_replay.cpp).
source: thread lesson file lessons/online-replays-tape-the-wire.md
---

## The lesson as written by its thread

Tested 1 Nov 2026 on khymera-engine (claude/online-replays): tests/test_online_replay.cpp,
racing online and Rollback Fight, host and guest.

### The idea
A replay is input played again. Online, half the "input" is what other machines sent.
Record that too, and the game replays on its own:
1. Put a recording layer between the game's networking and the socket (after decryption,
   so no keys are needed later). Write down what each poll gave, numbered by poll.
2. Write down every answer the network gave the game: host() worked, connect() gave peer 1,
   the relay found the server, the matchmaker said "you host", the host's random seed.
3. Playing back, the same layer answers from the recording on the same poll numbers;
   sends go nowhere. Nobody else has to be online.

### What made it exact
- The network clock must replay too. Use the frames' time (sum of recorded dt), not
  steady_clock: interpolation of remote players reads the clock and moves physics bodies.
- Keep it below the game but above the encryption: encryption uses fresh random keys.
- Every random pick that isn't from the session seed (the host's match seed) is a line too.
- No addresses in the file: replays get shared. Check the game never needs them back.

### Checks that prove it
- Unit: a guest on a lossy loopback, recorded; a fresh guest from the tape alone gives the
  same remote positions to the bit every frame (hexfloat traces compared as strings).
- End to end: both sides of an online race verify alone with finish claims confirmed.
- Negative controls matter: drop 30 packets -> "differs at tick 660 in RigidBodies";
  strip the network lines -> rejected. Without them "verified" proves nothing.
- Same game settings as the recording (env vars) or it fails for the wrong reason
  (forgot KHY_RACE_WAIT=1 on the host replay: the race never started -> claim missing).

From the thread lesson file lessons/online-replays-tape-the-wire.md.
