---
id: editor/a-styles-grip-takes-the-gizmo
title: "A style's grip on the handle takes the gizmo in the Weapon Styles view"
area: editor
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, weapon styles, grip, gizmo, handle, weapon]
what: "Kees's per-style grip (At and Turn under Grip on the handle) was typed numbers only, while the other hand, the free hand and the elbows already took the gizmo when their numbers were clicked."
why: "Kees, 3 Dec: gizmos on selected fields. A grip is found by eye on the fighter, not by typing centimetres."
how: "Clicking At or Turn picks the grip: a Move gizmo on the main hand in the weapon's axes (X across, Y edge, Z toward the tip) and the orange ring on the hand. A drag moves the grip as far as the gizmo went since the drag began, measured from that start because the hand itself follows the new grip a frame later. Clamped to 60 cm, as the number fields are."
---
Reviewed with Kees's weapon work of 5 Dec (per-style grip, elbows and shoulders per key, the style dropdown and Play the
attack). That work replaced an earlier per-weapon grip (the weapon's grab point in interactions.json): one grip per style is
what Kees asked for ("each style is its own"), so the per-weapon one was dropped rather than kept beside it.

Also from the review: the open Style list asked styleNames() and styleWeapon() (each reads the weapon folders) for every
style on every frame; both are now read once each time the list opens.
