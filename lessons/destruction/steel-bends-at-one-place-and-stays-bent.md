---
id: destruction/steel-bends-at-one-place-and-stays-bent
title: "Steel bends where it is hit, stays bent, and gives only when bent far"
area: destruction
kind: technique
status: queued
date: 2026-11-25
tasks: [27]
tags: [steel, bend, beam, hinge, joint, structure, breakables, girder, crane]
what: "Steel beams and columns kink where a big blow lands, hold their own weight bent, and come apart only after being bent past about 55 degrees."
why: "Task 27: a steel frame that never breaks feels fake next to concrete that crumbles, and steel that shatters like stone is wrong."
purpose: "Any structure with steel parts (bend_strength in the material): girders, posts, rails, crane booms."
how: "Steel parts are cut in slices across their length, not Voronoi pieces. A hit uses up the one bond nearest it; the two bodies are then joined by a hinge on the face edge on the pushed side, one-way, with friction = the plastic moment (tension x bendSection x side^3 / 4). The joined bodies pass through each other (JointDesc::collide false), the blow pushes the free part at its middle, and the hinges form a tree, never a loop."
---
What went wrong on the way (cloud test, Structure.SteelBendsWhereItIsHitAndHoldsThenGivesWhenBentFar):

- Voronoi slivers joined in loops by hinges about different axes shook the beam apart: slice steel instead, one hinge per pair, a tree.
- A struck slice freed on both sides dropped and folded its neighbours the wrong way: only the nearest bond takes a hit on steel.
- Hinge friction did nothing because the faces touching at the hinge pushed the pieces at position level, past any velocity-level friction: turn collision off between hinged pieces, including the fixed post (join the static body, not the world).
- The kick at the hit point lands right on the hinge and only slides the part: push the free part at its middle.
