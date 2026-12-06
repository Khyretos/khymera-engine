---
id: editor/a-tools-carry-is-set-in-the-editor
title: "A tool's carry at rest and where it hangs are set in the editor, not in a script"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G293]
tags: [editor, tools, holding, carry, holster, interactions, animation-studio]
what: "Kees: you add a power tool and I can't correct where the hand goes or what its idle pose is, because it is hard-coded. KD's tools kept low, restTilt, grip, support and the holster in Lua tables only."
why: "The carry and holster numbers lived in each game's script, so the editor, the designer's eyes into the game, could not show or change them."
how: "interactions.json gets carry (low, rest_tilt, hand, two_hands, support, kg) and worn (slot, swing, spring, damping, max_angle, tilt_out, loop_below_top, out), only the fields set. player.hold and player.holster lay them over the script's options and re-read them 4 times a second. Animation Studio > Holding lists the game's tools (tagged tool/weapon/holdable or with a grab point): Hold on the copy, Try on the player, and both sections, greyed where the game's value holds."
purpose: "Every tool's grip, rest pose and holster can be seen and corrected in the editor while the game runs."
---
Test: Interactions.CarryAndWornAreKeptWithTheThingOnlyWhereSet.
Not yet seen on the PC; needs an editor shot of Holding with a KD tool held on the copy and the Carried at rest section.
