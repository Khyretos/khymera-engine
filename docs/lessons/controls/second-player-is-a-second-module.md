---
id: controls/second-player-is-a-second-module
title: A second local player is a second copy of the same player
area: controls
kind: technique
status: merged
date: 2026-11-15
tasks: [179]
tags: [co-op, split screen, multiplayer, lobby, input]
what: The dungeon demo had one player (the starter game's PlayerModule); a friend on a second controller could not play.
why: Kees wants to play the demos with friends on one screen, and every multiplayer demo should feel the same.
how: A second PlayerModule (a subclass, so Application keeps both) on InputModule player 2, started when LobbyModule says someone joined; LobbyModule::applyInput gives each player only their own devices; each player writes its own camera into Application::views() (khy::splitScreen).
purpose: Add local co-op to any game built on the starter player without writing a second character.
settings:
  - name: KHY_OPTION_COOP
    default: 1
    range: 1 or 2
    does: 2 brings player 2 in at the start (else a second controller pressing A joins during the game)
  - name: KHY_OPTION_SPLIT
    default: side
    range: side or stacked
    does: the two views side by side or one above the other
proof: []
---

## What happened

The dungeon demo used the starter player, which could only exist once: it read
InputModule player 1 and wrote the window's camera. Climb Race, the sea, racing
and flying demos each have their own multiplayer characters; the dungeon had none.

## The fix

`starter::PlayerModule` got `inputPlayer` (which InputModule player drives it),
`deferStart` + `start(at, yaw)` (made when someone joins, beside player 1) and
`camera()` (its own camera when it isn't player 1). The dungeon adds
`dungeon::PartnerModule` (the same player, its own type) and `dungeon::CoopModule`
(demos/dungeon_demo/src/Coop.cpp): it closes the lobby menu (the title menu starts the
game), pins player 1 to the device they touch first, and on `Lobby::onJoin` calls
`LobbyModule::applyInput` so each player hears only their own controller or the
keyboard. Then two `Application::views()` from `khy::splitScreen(2)`.

With a closed lobby, an unpinned player 1 owns the keyboard *and* the first
controller, so the friend's pad, if it was the first one, could never join. Pinning
player 1 on their first key or button fixes it.

## How to check it

`KHY_OPTION_COOP=2 KHY_VIRTUAL_INPUT=pad KHY_LOBBY_JOIN=1 ./khy demo dungeon`: two
views, the log says `coop: player 2 joined (input player 1)`. Walk with WASD: only
the left player moves.

## Lesson

Don't write a second character for local co-op: run a second copy of the player you
have on its own input player and camera, and let LobbyModule hand out the devices.

## Soucouyant result (2026-11-15)

Merged at 370748d2 (task 179): local split-screen co-op in the dungeon demo runs at 314 fps (360 solo) at 1440p on soucouyant. Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task179/.
