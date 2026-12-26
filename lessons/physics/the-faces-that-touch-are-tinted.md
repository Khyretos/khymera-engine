---
id: physics/the-faces-that-touch-are-tinted
title: "The touch view tints the faces that touch; it draws no marks over them"
area: physics
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [kontact, debug, contact, touch, view, physics_theory, tint]
what: "Kees, 5 Dec: the Kontact pictures show very big squares that take the view; just highlight the face itself with a little different colour."
why: "DebugDrawModule::cross draws 2 cm thick lines, so a 1.6 cm cross became a solid block over the contact it marked, and a pile was covered by them."
how: "Corners of the model take the strongest state of the touch points within two spacings (5 cm), fading near the edge: touch orange 0.75 (red 0.9 when deeper than overlapAllowed), near yellow 0.4, read or never asked nothing. Those triangles are drawn again 0.8 mm off the face (DynamicMeshRenderer, lit). Push lines only behind a tick box. cloth_demo the same: Hits tints the struck triangle (hit boxes keep a 2 mm dot), Faces and Raid tint shirt corners inside the body red."
purpose: "A debug view is for seeing the thing it marks; marks bigger than the contact hide it."
---
The counts of every state stay in the panel, so nothing the old marks said is lost.
A thing whose own colour is the tint hides it: the theory demo's rings were brand orange and are steel now.
The spec's first blend (0.45, one spacing) read as thin faint bands in the old-against-new still; 0.75 over two spacings shows the patches (cloth_demo tints 0.8).
