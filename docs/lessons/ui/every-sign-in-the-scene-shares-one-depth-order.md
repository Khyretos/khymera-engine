---
id: ui/every-sign-in-the-scene-shares-one-depth-order
title: "G904: every sign in the scene shares one page and one depth order"
area: ui
kind: fix
status: queued
date: 2026-12-19
tasks: [G904]
tags: [ui, rmlui, signs, destruction-demo, depth]
what: "In the destruction range the back row's small signs drew over the big front signs (Windows list E on 49e3e11e1)."
why: "The big signs are the demo's own khy::WorldSigns, the back row is material_site.lua's (ScriptModule's set): each set had a page of its own, and within a page the nearest sign draws last, but one page always lies over the other, whatever the distances."
how: "All sets share one page (WorldSigns.cpp signPage): each show() lists its set with the camera it was shown from, and the page lays every set out together (WorldSigns::layoutTogether: farthest first, nearest last, at most 24, the nearest kept); each sign keeps its own set's top band, side bands and clear body. hide() takes a set off; the last set to closePage() closes the page."
purpose: "A sign nearer the camera is always drawn over a farther one, whoever made it (a demo, a script, a game module)."
---
Proof: test WorldSigns.SignsOfTwoSetsShareOneDepthOrder; Windows picture of the destruction range from the start spot before and after on one build: after, the big front signs lie over the back row's.
