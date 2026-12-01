---
id: feel/pickup-callout-dot-line-label
title: "What you can grab shows a dot, a thin line and a label: name, condition, key"
area: feel
kind: direction
status: queued
date: 2026-12-01
tasks: [G244]
tags: [pickup, callout, highlight, label, dot, line, prompt, interaction, crosshair, split screen]
what: "A thing you can grab, use or pick up shows a dot on its middle, a thin straight line from the dot to a small label beside the crosshair, and in the label its name, its condition (26% and a bar) and the key with the action (F GRAB). Not a white outline and a prompt at the bottom."
why: "Kees 2026-11-30: you see at once what is on the ground and what the button does, from the thing itself to where you look. The old outline and the prompt low in the middle were two places to read."
how: "khy::CalloutModule (khy/modules/CalloutModule.h, layout in khy/Callout.h, docs/CALLOUT.md). Games with the shared InteractionModule get it for any thing with one action when the module is added (Interactable::condition and detail fill the label); any game calls callout.show(key, {pos, name, condition, label, input}) every frame the thing is in reach. The label never covers the dot (it moves off the shortest way) and keeps a share of the view's width clear of the crosshair, because in third person the character stands there."
purpose: "Every pickup, door, computer, crate, nail or tool in reach in any game: say its name, how good a shape it is in, and the button, in one label tied to the thing by a line."
kees: "A line in the center of the object, then a straight line towards you, and it shows the item on the ground."
source: Kees 2026-11-30 22:02
settings:
  - name: callout.look accent
    default: "Vec(1, 0.55, 0.12)"
    does: "the label's edge and the dot's core (Khymera orange)"
  - name: callout.look gap
    default: "46 px at 1080p"
    does: "least distance between the crosshair and the label (at least 8.5% of the view's width)"
  - name: callout.look hold
    default: "0.18 s"
    does: "how long a callout stays after the last callout.show"
proof: [tests/test_callout.cpp]
related: [feel/doors-you-open-on-purpose]
---

Seen in khy_demo (the firing-range bench), Kreative Destruction (pieces and nails) and Chaos Buddies
(crates, items on the pad, the door, the computer, yellow build crates). Split screen: pass cross,
viewMin and viewMax so the dot and the label belong to that half.
