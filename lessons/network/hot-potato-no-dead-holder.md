---
id: network/hot-potato-no-dead-holder
title: The hot potato never stays with a player who is already out
area: network
kind: fix
status: queued
date: 2026-11-21
tasks: [218, 218j]
tags: [party, hot potato, online, elimination, bomb, host]
what: "Online, a player who had just gone out could still be given the bomb."
why: "Each machine decides when its own bean is out and the host orders it later; a pass sent from the holder's machine used the holder's view of the target, which did not yet know the target was out."
how: "The passing machine skips targets marked out as well as inactive. The host also moves the bomb, with the same fuse, to a player still in when it finds the holder is out."
purpose: "The bomb is only ever held by someone who can still lose."
kees: "hot potato lets dead players take the bomb"
source: Kees voice note 28, 2026-11-21 (task 218-5)
settings: []
proof: []
related: []
---

## How to check it

Three or more players online, hot potato: after someone goes out nobody can pass the bomb to them,
and if a pass lands on them the host moves it on to a live player with the same fuse. Not run online
from the cloud. The other two parts of 218-5 (animations of other players, moving platforms for one
of three players) need a three-machine run with logs and are not fixed.

## Lesson

A decision made on one machine about another machine's player needs the host to correct it.
