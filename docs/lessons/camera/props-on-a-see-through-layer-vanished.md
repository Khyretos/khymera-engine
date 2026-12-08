---
id: camera/props-on-a-see-through-layer-vanished
title: Props put on the see-through layer vanished
area: camera
kind: fix
status: merged
date: 2026-12-08
tasks: [416]
tags: [chaos-buddies, props, crates, see-through, camera-fade, layers, invisible]
what: "Chaos Buddies spawned its props and crates with models.spawn{layers = Walls} so the camera would fade them; they were then not drawn at all, anywhere in view."
why: "Crates, items and the computer are meant to stay solid; only walls fade (G117, reconfirmed 2026-12-07)."
how: "Took layers off the prop, crate and base-dressing spawns again. Why a model on a see-through layer is not drawn is still open (engine side)."
purpose: "Check on the screen, with real art, that a fade change still draws what it fades; a log shows nothing."
kees: "crates, items and the computer stay solid"
settings:
  - name: See-through layers
    does: "Walls only; props and crates spawn without layers"
proof: [games/chaos_buddies/scripts/props.lua]
---

PC, installed build, same start view: before the change the shelf rack,
pallet and crates are there, after it all are gone, and taking `layers`
off the spawn calls brings them back.
