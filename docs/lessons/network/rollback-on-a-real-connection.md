---
id: network/rollback-on-a-real-connection
title: Rollback netcode on a real connection
area: network
kind: technique
status: merged
date: 2026-11-01
tasks: [F55]
tags: [rollback, network, p2p]
what: Rollback netcode tested over a real connection.
why: Fighting and sports games need it (tennis).
how: See the body (tests/test_rollback_link.cpp).
source: thread lesson file lessons/rollback-online.md
---

## The lesson as written by its thread

Tested 1 Nov 2026 on khymera-engine (claude/rollback-p2p): tests/test_rollback_link.cpp,
tests/test_matchmaking.cpp, games/rollback_fight.

### The idea in four lines
1. Every machine runs the whole game. Input is a few bytes per player per frame.
2. Missing input from the other player? Guess (repeat their last) and keep going.
3. When their real input arrives and the guess was wrong: load the saved state of
   that frame and re-run the frames since, in one tick.
4. So the game state must be deterministic and cheap to save: integers, no clocks,
   no pointers, no padding bytes (save field by field, not memcpy of a struct).

### What a connection adds
- A host is not an authority: it is just where everyone connects. It forwards each
  guest's packets to the others (a star), so one port or one join code is enough.
- Rollback packets go unreliable and repeat every input not yet acknowledged, so a
  lost packet costs nothing. Lobby and spectator messages go reliable.
- Spectators never guess: send them only frames where every player's input is
  known, from frame 0, and a late spectator just runs through them faster.
- A player who leaves must play zeros from the SAME frame on every machine: the
  host picks it (the last frame it has their input for, plus one) and broadcasts it.
- Keep every confirmed frame's inputs: that list is a replay of the online match.

### Checks that caught real bugs here
- Two processes plus a spectator, bots on both seats, KHY_RBF_QUIT=900: all three
  printed the same checksum (45a49bc03cbe0398) with 40 ms lag and 5% loss, after
  about 100 rollbacks per player.
- "Is frame N final?" is not "frame() >= N": it needs confirmedFrame() past N and
  one more tick, or a pending correction is still to be applied.
- A spectator that keeps a few frames in hand ends a little behind the players:
  compare at the newest frame both have, not at the end.

### Matchmaking without a game server
The relay queues tickets per game/mode/size, matches close ratings first and widens
the window while they wait. The oldest ticket hosts and registers a join code; the
relay hands the code to the others. Everything after that is a normal join by code.

From the thread lesson file lessons/rollback-online.md.
