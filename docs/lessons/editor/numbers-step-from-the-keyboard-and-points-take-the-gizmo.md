---
id: editor/numbers-step-from-the-keyboard-and-points-take-the-gizmo
title: "Number fields step from the keyboard; a point's numbers bring its gizmo"
area: editor
kind: fix
status: queued
date: 2026-12-03
tasks: [rule]
tags: [editor, number field, keyboard, arrows, gizmo, weapon styles, hand pose, xyz, axis colours, ctrl+s]
what: "Setting hand poses in the Weapon Styles view, Kees typed numbers, pressed Save, looked, and typed again. The three numbers had no X, Y or Z on them. The weapon's turn was only a tip and an edge direction. Nothing showed in the scene where a number lives. Ctrl+S did not save the style."
why: "Nobody reads a direction or a quaternion as a place in space: you need to see it move. Keyboard steps make small, exact changes quick; a gizmo gives the feel."
how: "Every editor number field (gui::dragFloat, dragFloat2/3/4, dragInt, sliderFloat, sliderInt) steps while the mouse is over it, or it was the last one clicked: Up/Down by one step, Right/Left by ten, repeating while held. The step is ten times the last digit shown (a %.3f field steps 0.01, %.1f degrees step 1). Weapon Styles: three numbers carry X, Y, Z letters and a bar in the axis colours (red, green, blue). The key has Position (the hand) and Rotation (the weapon turned from tip-ahead, edge-down, in degrees about X, Y, Z); tip and edge are still under a fold. Clicking a point's numbers, or a hand bone's name, puts the scene's gizmo on it: arrows for the main hand, the free hand, and the other hand along the weapon; rings for the weapon and the hand bones. The drag writes the same numbers from the style's own data, one undo step per drag. Ctrl+S saves the shown style with the rest. 'Look at the hands' frames both hands and the weapon from the fighter's front and weapon side."
purpose: "Every number field in the editor; every view whose numbers are a place or a turn on something in the scene (use a GizmoTarget, as the Animation Studio's held item and the Weapon Styles view do)."
kees: "It's not like humans have internal quaternions they can just translate ... When you select one of the numbers, you can see the gizmo appearing."
source: "Kees 2026-12-03 via the coordinator (the Weapon Styles tab, n73). Godot's spin boxes and Blender's number fields step with the arrow keys; Unity's and Godot's transform gizmos on a picked bone. Axis colours as the Inspector draws them (Godot's red, green, blue)."
related: []
---

## Lesson

A number that is a place or a turn gets its gizmo in the scene as soon as it is clicked. Every number field steps from
the keyboard, by a step that matches the digits it shows.

## Proof

[theory] until Kees drags a hand bone's rings and the key's arrows on the PC and the numbers follow. The build, tests and
checks pass in the cloud; the panel can't be driven there (no GPU editor run).
