---
id: ui/rmlui-clip-skips-absolute-children
title: "The demo panel's last live line hung below the panel: RmlUi left it unclipped"
area: ui
kind: fix
status: queued
date: 2026-12-08
tasks: [rule]
tags: [rmlui, demo-panel, pf6c, clipping, overflow]
what: "cloth_demo hair scene (n105, n108): the panel's last live readout (960 guide strands... hairs drawn) ran past the panel's bottom edge onto the scene."
why: "RmlUi only scissors an overflow: hidden box when it counts overflow (scroll size above client size), and it does not count absolutely placed children, which is all the live lines are."
how: "The live text's #clip box also has clip: always, so its children are cut at the panel's padding box (engine/ui/demo_panel_live.rml)."
purpose: "A box that must cut absolutely placed children needs clip: always next to overflow: hidden in RmlUi."
---
Before and after on n108 fefcadd95: cloth_demo hair scene, frame 100, the panel's bottom edge.
