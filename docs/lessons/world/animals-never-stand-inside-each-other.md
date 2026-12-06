---
id: world/animals-never-stand-inside-each-other
title: "Animals standing still never stand inside each other"
area: world
kind: fix
status: queued
date: 2026-12-06
tasks: [G259]
tags: [ai, animals, separation, farm, crowd, navmesh]
what: "The PC proof of the farm (n80) showed its four pigs at the hay pile overlapping, bodies half inside each other."
why: "Keeping apart was only a steering wish, and steering is capped at the speed the animal wants. Eating, grazing or idle that speed is 0, so nothing pushed them apart."
how: "AiWorld::separateBodies runs after every agent has moved: two bodies closer than their radii are pushed apart, half each, along the navmesh; an actor (the player's dog) is never shoved, the animal takes all of it."
purpose: "Herds, crowds and enemies read as solid bodies, standing or walking."
---
Test: AiWorld.PigsEatingAtOnePileNeverStandInsideEachOther (five pigs, one exactly on another, at one pile with the dog among them).
Not yet seen on the PC; needs the farm's pig pen shot again.
