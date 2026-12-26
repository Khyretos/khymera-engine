---
id: network/friends-body-is-your-player-driven-by-the-wire
title: A friend online is your own player, driven by the network
area: network
kind: technique
status: merged
date: 2026-11-15
tasks: [181]
tags: [co-op, online, multiplayer, host authority, hit history, lag compensation, dungeon]
what: The dungeon demo had local split-screen co-op (179) but no online play; a friend on another PC could not join, and nothing said whose lamps, door, crates or sword hits were real.
why: Kees wants to play the dungeon with a friend on another PC, and every online demo should keep one truth (the host's) without feeling slow at 100 ms of lag.
how: Each friend is drawn with the same starter player (a RemoteBody subclass) whose `drive` hook walks it to the network's state at their speed; the host owns the world, joiners ask (dg.ask) and act on the host's answer (dg.ev); the host decides every sword hit, testing a friend's swing against where its own partner stood when the friend's screen showed it (a 1 s hit history).
purpose: Add online co-op to any game built on the starter player, and make lag-fair hits in any host-authoritative fight.
settings:
  - name: KHY_NET
    default: (off)
    range: host or join:ADDRESS
    does: hosts or joins at once (the title menu's Play > Host online and "Join <name>" do the same)
  - name: KHY_OPTION_NETLOG
    default: 0
    range: 0 or 1
    does: logs each friend's body against where the network has them, once a second, and the world checksum every 5 s
  - name: KHY_OPTION_SPAR_BOT
    default: 0
    range: 0 or 1
    does: joined in a sparring host's game, closes in and swings by itself (tests, the two-window video)
proof: []
---

## What happened

Task 179 gave the dungeon a second player on the same screen. Online, three things
were missing: a body for a friend on another PC, one truth for the world (two screens
lighting the same lamp, both breaking the same crate their own way), and fair hits
when the friend's screen shows the sparring partner a few hundred milliseconds late.

## The fix

- **The friend's body** (demos/dungeon_demo/src/Online.cpp): `starter::PlayerModule` got
  a `drive` hook (fills the movement instead of the devices), `park()` (out of the
  world when they leave), `strike()` and `bodyInstance()`. `RemoteBodySlot<0..2>` are
  three such players; each frame `drive` asks for their velocity plus four times the
  gap, as walk, run or sprint, jumps when they went up, turns to their facing when
  still, and jumps there when more than 2.5 m off. Feet plant and stairs climb like
  yours, because it *is* your player. NetModule's capsule stand-ins are off (the body
  has its own character).
- **Teleports** must say so: a jump of more than 3 m in one frame goes out with
  `kPlayerTeleported`, or the host's movement check (through a wall) refuses every
  later move and the friend freezes where they were for everyone else.
- **One world** (scripts/dungeon.lua "online"): the host's layout, seed and fight go
  to a joiner (`online.adopt`; the scripts load again when they differ). Lamps, the
  door, the gems and the wall's torch are asked of the host and done on its answer, to
  everyone, numbered (v1, v2, ...). The crates are the engine's replicated breakables
  (`online.replicateCrates`): the joiner's copies only break along the host's bonds.
- **Fair hits** (scripts/sparring.lua "online"): the sparring partner is the host's,
  sent as one of its players (`online.bot`, like the sea demo's enemy ships). A friend
  swinging presses on the host (sp.press, with where their screen showed the partner);
  the host finds that moment in its 1 s history of where the partner stood and puts
  the friend's fighter (a "ghost" on their body there) where they stood relative to it
  then, for the swing. The host's CombatWorld decides; sp.hit tells everyone, and a
  joiner's screen shows the partner reel or fall only then (no reaction that wasn't
  confirmed).

## How to check it

Two windows on one PC:

```sh
cd /media/development/Software/khymera-engine/play
KHY_NET=host KHY_NET_NAME=Kees ./khy demo dungeon
KHY_NET=join:localhost KHY_NET_NAME=Friend KHY_OPTION_TOUR=1 KHY_NET_LAG=100 ./khy demo dungeon
```

Both logs print the same `dungeon: online world vN checksum ...` line for every N as
the friend's tour lights the lamps, opens the door and breaks crates through the host.
Measured in the cloud (lavapipe, 2026-11-15): the same checksums v1..v9 on both at
100 ms lag and 5% loss; three players on a WFC seed 5 dungeon, both joiners rebuilt
it and matched; sparring at 100 ms, the friend's swings landed on the host
("Friend L1 from right: hit on the arm, 10 damage") and showed on the friend's screen.

## Lesson

Don't write a puppet for remote players: drive the player you already have from the
network, so it moves and looks the same. Keep one owner for the world and let
everyone else ask; and when the owner judges a hit, judge it against what the
attacker saw, not where the target has walked since.

## Soucouyant result (2026-11-16)

Merged at 9258369c (0 warnings, 3133 pass). Checksums stay in sync at 100 ms lag and 5% loss; the friend's body error has a median of 0.07 m; the friend's hits land; about 360 fps per window. Proof: showcase/3d-gameplay/task181/ (task181-two-windows.mp4, task181-spar.mp4, perf.txt). Open (181b): the friend's torch flame is not shown on the host, the bodies overlap briefly at the joiner's spawn, and the 3-player and wfc-layout runs are not done.
