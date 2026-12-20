---
id: editor/a-ring-seen-edge-on-is-still-a-handle
title: "A rotate ring seen edge-on is still a handle, not a way through to what is behind it"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G927]
tags: [editor, gizmo, imguizmo, picking]
what: "With the rotate tool, dragging the X ring while it was seen edge-on (a straight red line) picked \"Floor (invisible wall 1)\" behind it, twice. At an angle the ring dragged fine."
why: "Phone-thread G927 r2 step 3 on f6cf67b52, 20 Dec (SEEN)."
how: "ImGuizmo's GetRotateType meets the ring's plane with the mouse ray and measures the point it gets. Edge-on, that point is far away or behind the gizmo, so no ring was hit, ImGuizmo did not say it was over a handle, and the click picked the body behind. The vendored ImGuizmo.cpp now has one marked change: a ring within about 12 degrees of edge-on is hit when the mouse is within 8 pixels of the ring as drawn (KHY_VENDORED.md). The drag too: edge-on, the point where the ray meets the plane does not move, so Rotation X stayed 0.00 (cdd03b682 check). A ring grabbed edge-on now turns by the mouse's travel along its line on screen, over its radius on screen (mRotationEdgeOn)."
purpose: "A handle you can see takes the click, whatever angle it is seen from."
proof: [third_party/imguizmo/ImGuizmo.cpp, third_party/imguizmo/KHY_VENDORED.md]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

KD copy, paused: pick the road sign, press E, and turn the view until the X ring is a straight vertical line with the invisible wall behind it. Press on the line and drag along it. The ring turns the sign (Rotation X changes, about 57 degrees per ring radius dragged), and the pick stays on the sign. At an angle it drags as before. Not run here.

## The lesson

A hit test that works in the plane of a shape fails where the shape has no area on screen: test what is drawn, by its distance on screen.
