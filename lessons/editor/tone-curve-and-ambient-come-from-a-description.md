---
id: editor/tone-curve-and-ambient-come-from-a-description
title: "G696: the Inspector's exposure, tone curve and ambient colour come from a description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, inspector, parts, lighting, tone]
what: "Under Look > Exposure and tone the Inspector wrote Exposure (with no mood), Tone curve and Ambient (no sky) by hand, with the curve names typed in a second place beside the ToneMapper enum."
why: "Application::Lighting's tone and ambient values were never described in khy/EngineKinds.h like the mood, camera and lights (G627)."
how: "parts::sceneToneKind() describes exposure (0.05..8), toneCurve (an Enum in ToneMapper's order: AgX, ACES, Reinhard, None) and ambient (a colour) under the group Exposure and tone; sceneToneValue / setSceneToneValue read and write a Lighting by field name, kept to the range. The Inspector makes the three rows with describedProps (live only, as before; a mood's exposure stays the mood's row)."
purpose: "Everything the editor edits is described once (docs/PARTS.md), so the docs, tests and other tools see the same fields and ranges."
---
Proof: test EngineKinds.TheScenesToneAndAmbientAreDescribedAndChangeTheLighting; Inspector picture of the Look's Exposure and tone section before and after on one build, and the tone curve switched to ACES (the picture changes the same way as before).
