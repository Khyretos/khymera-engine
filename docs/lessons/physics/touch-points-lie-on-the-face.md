---
id: physics/touch-points-lie-on-the-face
title: "Touch points are thin rings lying on the face, not thick crosses over it"
area: physics
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [kontact, debug, contact, touch, view, physics_theory]
what: "Kees, 5 Dec: the Kontact pictures show very big squares that take the view; just highlight the face with another colour or shape."
why: "DebugDrawModule::cross draws 2 cm thick lines, so a 1.6 cm cross became a solid block hiding the contact it marked."
how: "physics_theory's touch view draws each Touch as two thin rings (6 and 3 mm, 1.2 mm lines) in the face's plane, a millimetre off it, plus a 2 cm push line; Near a 4 mm yellow ring. Read and never-asked points only with \"Also the points only asked\" or KHY_THEORY_TOUCH_ASKED=1."
purpose: "A debug view is for seeing the thing it marks; marks bigger than the contact hide it."
---
A cluster of rings on one face reads as a tinted patch: that is the touching area.
