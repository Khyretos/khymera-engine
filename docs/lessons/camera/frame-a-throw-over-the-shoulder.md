---
id: camera/frame-a-throw-over-the-shoulder
title: "A tour's throw: turn to the target, film it over the shoulder, arm the targets"
area: camera
kind: fix
status: merged
date: 2026-11-15
tasks: [122h]
tags: [camera, throw, tour, video, breakable, reset]
what: "The walk demo's throw video showed the character from in front and missed the stone and the vases (0 breaks); after Reset the camera swung back to the camp through a dune."
why: "A demo video has to show the thing it is about: the throw, the flight and the hit."
how: "Four causes. (1) The tour threw without turning (turn = not tour): the body faced the bell and threw backwards past itself; now a face step turns it first and the throw turns it too. (2) breakable.box arms only after 3 s by default, and the throw video starts at the bell station, so the stone arrived before the vases could break; they are made with arm = 1. (3) The aim was the middle of the three vases, where a 7.5 cm stone passes between them; it aims at the nearest vase now. (4) The shot: cam.throw puts the camera over the shoulder away from the throwing arm (the bell's post is on that side), looking 70 % of the way to the target, for 3.4 s. It skips the shot's clearing ray, which runs from the look point back through the thrower and pulled the camera in behind the head. Reset: player.teleport(pos, facing) turns the body down the route and puts the gameplay camera behind it; the tour's camera snaps behind the player until the route moves on."
purpose: "Any scripted tour shot of an action at a target (walk_demo, the other demos' autoplay)."
kees: "(no quote: from the 122g videos' review)"
source: "122g PC videos (2026-11-15 19:00 UTC)."
settings:
  - name: breakable.box arm
    default: 3
    range: 0 to 600 s
    does: seconds after it is made before a hit can break it
related: [destruction/a-thrown-stone-is-a-rigid-sphere]
---

## Lesson

Before blaming the camera, check the action happens: log it (walk: stone
thrown, walk: vase N broken). Then frame it from behind the actor, on the
side with nothing in the way.

## Proof

Cloud, walk_demo bell station: "walk: vase 3 broken" 0.4 s after the throw;
stills show the stone in flight and the vase breaking.

## Soucouyant result (2026-11-16)

Merged at 17d7d978 (0 warnings, 3184 pass). check_log passes for route, end, throw, riser and settle-after. Proof: showcase/3d-gameplay/task122h/. The throw breaks vases 2 and 3; Reset puts the camera behind her.
