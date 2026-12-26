---
id: ui/an-accessibility-overlay-is-opt-in-in-a-demo-too
title: "An accessibility overlay is opt-in in a demo too"
area: ui
kind: fix
status: queued
date: 2026-11-30
tasks: [rule]
tags: [sound-visualizer, accessibility, showcase, overlay]
what: "Kees 2026-11-30: when the showcase started, an orange \"Impact\" arc showed with nothing done. The showcase turned the sound visualizer on by default to show it off; the crates and stones settling at the start make impact sounds, so its arc and caption came up on a calm scene and read as a bug (it was taken for impact.hit's debug view)."
why: "Kees 2026-11-30 (via the coordinator): hide it unless it is turned on or something really happens."
how: "games/showcase/src/main.cpp adds the SoundVisualizerModule with its default (off), as every other game does; the Sound visualizer panel's checkbox turns it on and a saved accessibility.json still wins."
purpose: "Any game or demo: overlays that react to everything (sound arcs, debug gizmos) start off, so a first look shows the game, not its instruments."
proof: [games/showcase/src/main.cpp]
source: "Kees 2026-11-30"
related: []
---

## How to check it

Start the showcase (khy_demo) with no saved accessibility.json: no arc or caption shows while the crates settle. Tick "Show sounds on screen" in the Sound visualizer panel: arcs show for sounds again.
