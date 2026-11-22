---
id: camera/cameras-look-through-fences
title: Cameras look through see-through fences
area: camera
kind: fix
status: merged
date: 2026-11-21
tasks: [199]
tags: [tennis, fence, camera, raycast, see-through, windscreen, clipping]
what: "The court walls were solid panels with windscreens: they hid play, and the camera's wall check pulled it in front of them."
why: "Kees asked for clear walls that let you see play from every camera, with no clipping."
how: "Fences are posts, rails and a wire mesh of thin cords every 25 cm with a faint panel; no windscreens. Their solids are marked seeThrough and the player and walker camera raycasts skip them (RigidWorld::raycast accept filter), so the camera stays where it is and you watch through the wire, while the ball and players still collide."
purpose: "Anything you should see through (fences, glass, nets, grates) is skipped by camera collision but kept for physics."
kees: "see-through walls so play works well"
settings:
  - name: Wire spacing
    does: "0.25 m"
  - name: Panel
    does: "colour (0.4, 0.42, 0.43), density 0.12"
proof: [games/tennis/src/Scene.cpp]
---

Cloud check: bot rallies with the follow camera behind the baseline; the
camera no longer jumps in when the fence is between it and the player,
and the far court reads through the wire. Players and the ball still
stop at the fence (its solids keep colliding). Needs Kees's look on the
PC video.
