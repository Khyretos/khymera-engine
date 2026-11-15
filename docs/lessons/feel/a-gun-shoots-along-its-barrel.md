---
id: feel/a-gun-shoots-along-its-barrel
title: "A gun shoots along its barrel: turn it onto the crosshair, let the shot wait"
area: feel
kind: fix
status: merged
date: 2026-11-15
tasks: [188]
tags: [guns, aim, barrel, hip fire, ik, hands, shot, crosshair, direction]
what: "Shots went off in another direction than the gun: the bullet flew muzzle to crosshair while the barrel pointed where the arm clip put it, and from the hip the shot left before the arms raised the gun and the body turned."
why: "Kees 2026-11-15: 'it shoots, but it goes into another direction'. A shot at an angle to its own barrel reads as a bug at once."
how: "kke/GunAim.h: pointGunAt turns the held gun about its grip until the bore (with its height over the grip) lies on the line to the aim point; the right hand is put on that grip by the arm IK (Equipment::handFor) and the left on the turned fore-end, so the hands follow the gun. ShotGate holds a shot until barrelOffTarget is within 3 degrees, 0.22 s at most (against a wall it still fires). kke_demo and the destruction demo both use it."
purpose: "Any held gun or bow: aim the weapon, then the hands, then let the shot go; never send a projectile off a line the weapon isn't on."
kees: "The gun, it looks very weird because it shoots, but it goes into another direction."
source: Kees 2026-11-15 04:29 UTC
settings:
  - name: kke::ShotGate::Settings
    does: "onLineDegrees 3, maxWait 0.22 s (kke_demo panel Guns > Wait for the barrel)"
  - name: pointGunAt maxTurnDegrees
    does: "35: the wrist does not twist the gun round to a target behind"
  - name: destruction demo gun point weight
    does: "0 to 1 in 0.18 s as the gun comes up"
proof: [tests/test_gun_aim.cpp]
related: [physics/bullets-hit-push-and-stick, animation/hold-a-tool-by-its-grips]
---

Headless autofire runs (KKE_DESTRUCT_AUTOFIRE) don't wait, so older
destruction sheets keep their shot counts and timings.

## Soucouyant result (2026-11-15)

Merged with 188 (PC batch 22, HEAD 02f518ce, 3055 pass, 60 fps): the rifle aims at the crosshair.
