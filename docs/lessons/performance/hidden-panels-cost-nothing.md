---
id: performance/hidden-panels-cost-nothing
title: "A hidden developer panel must cost nothing: the Performance panel was built every frame"
area: performance
kind: fix
status: queued
date: 2026-11-26
tasks: [225]
tags: [imgui, panels, stats, performance panel, allocations, frame time, profiling]
what: "A cloud profile of a CB match showed the Performance panel (Stats.renderUi) at 0.32 ms and 359 allocations a frame, as much as the game's own player, while nobody could see it: hidden panels still run ImGui's frame, and the panel kept allocation counting and the shading-rate readback on."
why: "60+ fps (Kees); a shipped game pays for nothing it doesn't show."
how: "StatsModule::renderUi returns at once while Application::panelsVisible() is false, and skips its contents while the window is collapsed (gui::begin false). Same CB run: 0.32 -> 0.00 ms, allocations 897 -> 539 a frame. With the panels on (settings showDebugOverlay) it still shows."
purpose: "Every game that adds StatsModule (CB, KD, duel, racing, platoon and the rest)."
kees: "60+ fps"
source: "Cloud KKE_PROFILE capture of CB, 900 frames, read with the capture's own summary (docs/PROFILING.md)."
related: [performance/count-allocations-per-module, performance/the-cheapest-work-is-unneeded-work]
---

## Lesson

Profile the whole match, not just the feature you are working on: the waste was
in a panel nobody looked at. A panel's renderUi runs while the panels are hidden
(DebugUi::setVisible keeps ImGui's frame going), so a panel that does real work
asks Application::panelsVisible() first, and only keeps costly switches on while
it is really drawn.

## Proof [proven, cloud run; PC numbers theory]

Cloud CB, KKE_FIXED_DT=60, the rival playing, KKE_PROFILE 900 frames from frame
900, before and after: Stats.renderUi 0.32 -> 0.00 ms a frame; the frame's
allocations 897 -> 539. Shot with the panels on: the Performance window's title
bar shows at the bottom of the screen, where the saved layout puts it.
