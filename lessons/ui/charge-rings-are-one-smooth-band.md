---
id: ui/charge-rings-are-one-smooth-band
title: "Charge rings are one smooth band that fills, never a ring of dots or segments"
area: ui
kind: direction
status: queued
date: 2026-12-07
tasks: [rule]
tags: [ui, hud, charge, ring, rmlui, feel]
what: "KD's swing, pull and throw charge (36 rotated divs) and CB's slap (40 dots) drew their charge as separate pieces round the crosshair: they read as little circles, not a ring filling up (Kees 7 Dec 18:49)."
why: "RmlUi has no arc, so each game built its ring from many small boxes, each its own element, with gaps between them."
how: "The engine's <ring> element (khy/ui/Ring.h) draws one band with a one-pixel soft edge, filled clockwise from the top, with an optional marked stretch and its own filled colour; Lua fills it with ui.ring(doc, id, value, look). How-to: docs/manual/howto/make-a-charge-ring.md."
kees: "I like a continuous ring, a nice ring that fills up, not within circles, but continuously"
source: "Kees, project chat, 2026-12-07 18:49"
purpose: "Every charge, cooldown or wait shown as a ring, in every game and the editor, uses the one smooth ring: fix its look once and all follow."
---
Kees: "I like a continuous ring, a nice ring that fills up, not within circles, but continuously ... if you fix it in one,
you can apply it into all." The editor's own context ring (EditorAssistantUi.cpp) was already one smooth stroke.
