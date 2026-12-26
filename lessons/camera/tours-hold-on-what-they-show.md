---
id: camera/tours-hold-on-what-they-show
title: A camera tour holds on the thing it came to show, long enough for its still
area: camera
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [camera, tour, shops, clerks, stills, procedural city]
what: "PC run 2026-11-15 21:20 (156j): shop-clerks.png (KHY_CROWD_VIEW=shops, frame 600) showed no clerk."
why: "The shop tour reached the counter at 8 s and began its look round at once; frame 600 (10 s) was half turned to a side wall."
how: "makeTour (CrowdDemoTown.cpp) stands 2.4 m across the counter from the clerks' post, the way they face, with a clear line to them (TownWalk walkClear; in by the doorways), and holds 3 s there before the look round. Log: shop tour: place N ... before the counter across from the clerks."
purpose: "Any tour or cutscene with a still taken from it: hold on its subject for a second or more around the still's frame."
source: "156j PC stills"
settings: []
proof: [showcase/3d-gameplay/task156k/]
related: [world/city-feels-lived-in]
---

## What happened

The shop tour's still never had the clerk in it.

## The fix

One more stop in `CrowdDemoModule::makeTour`: the same eye and look as "before the counter", 3 s. And that stop is no longer measured from the shop's front (a wall of the floor plan could stand between it and the post): it faces the post from the side the clerks look to.

## How to check it

shop-clerk.png at frame 600: the counter and a clerk behind it.

## Lesson

A still taken at a fixed frame of a moving camera needs the camera to stand still there.
