---
id: ui/help-panel-stays-small
title: "The demos' help panel stays small: under half the screen width"
area: ui
kind: fix
status: queued
date: 2026-11-15
tasks: [196]
tags: [ui, help, hud, rmlui]
what: "The shared demo help bar took about 90% of the screen width; now it is 46% (440 to 820 dp, 92% on phones) with 15/12/12 px text, and the health bars are RmlUi over the fighters and in the HUD corners."
why: "A help panel that covers the fight hides what the demo shows."
how: "DemoControlsModule.cpp .box width 46%, min-width 440dp, max-width 820dp; sparring.lua shows only the last log line; camera.toScreen places bars over heads."
purpose: "Every demo HUD: help is a small corner panel, the play area stays clear."
kees: "the old panel took about 90% of the screen width"
source: "Kees 2026-11-15, task 196"
related: [ui/prompts-stay-clear-of-dev-panels]
---

## Lesson

Help text is secondary: keep it small and out of the middle.
