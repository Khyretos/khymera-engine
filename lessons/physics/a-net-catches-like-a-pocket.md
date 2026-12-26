---
id: physics/a-net-catches-like-a-pocket
title: A net catches the ball like a pocket and drops it
area: physics
kind: technique
status: merged
date: 2026-11-21
tasks: [199]
tags: [tennis, net, mesh, spring, ball, collision, wobble]
what: "The net was a box: the ball bounced off it like a wall."
why: "Kees asked for a real net that stops and drops the ball."
how: "games/tennis/src/Netting.cpp: the ball pushes the mesh in as a damped spring on the dent's depth (stiff and lossy, stiffer near the posts and the ground), the cords take its speed along the mesh, and when the dent comes back to the plane the ball falls just in front on the hitter's side. The drawn cords are dented round the ball by a gaussian pinned at the posts and the ground, and wobble back once let go."
purpose: "Any soft catcher (goal nets, cargo nets, hammocks) can use the same pocket instead of a full cloth simulation."
kees: "a real net"
settings:
  - name: NetLook stiffness / damping
    does: "55 rad/s, 0.6 of critical: about 25 cm deep for a 30 m/s drive"
  - name: NetLook slide
    does: "10 1/s: how fast the mesh takes the ball's speed along it"
  - name: NetLook wobble / wobbleDamping
    does: "26 rad/s, 0.18: the swing back once let go"
  - name: NetLook mesh
    does: "0.09 m between cords (drawn coarser than real so it reads, not shimmers)"
proof: [tests/test_tennis.cpp]
related: [animation/the-racket-meets-the-ball]
---

Tunable in the panel's "Court and swings" section (Net give, Net mesh,
Net wobble).
