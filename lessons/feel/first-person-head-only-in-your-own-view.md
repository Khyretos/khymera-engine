---
id: feel/first-person-head-only-in-your-own-view
title: "Split screen: a first-person player's folded head is hidden only in their own view"
area: feel
kind: fix
status: queued
date: 2026-11-25
tasks: [225]
tags: [split-screen, first-person, head, pose, coop, views, model]
what: "In Chaos Buddies split screen, player 1 in first person was drawn headless in player 2's half."
why: "Kees: why is the head missing of the other character? The head fold that keeps your own camera clear is a pose change on the one drawn body, so every view saw it."
purpose: "Any game with full-body first person and split screen: each player sees the others whole."
how: "ModelModule::setModifierViews(body, 1u << ownerView): the pose modifier draws only in the owner's view; a twin posed without it (the clip's pose) draws in the other views, in step with place, tint, texture and shown. render() and renderShadow() leave each out of the views it isn't for."
---
Hidden copies are skipped per view the same way lamp bodies sit out point-light shadows (ModelModule::renderShadow).
The twin is not in instanceIds(), so the editor and game code never see it.
