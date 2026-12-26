---
id: editor/a-joint-is-added-by-two-clicks-in-the-scene
title: "A joint is added in the editor by two clicks: the spot, then the part it ties to"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G326]
tags: [editor, joints, nails, screws, plaster, breakables, editor-first]
what: "After the joint markers, joints could be seen and removed in the editor but only made by a script's breakable.joint, so a house's nails could not be placed where they are tuned."
why: "Editor-first: a change that cannot be made in the editor is not valid, and a nail is placed by pointing at it."
how: "Inspector > Joints: pick a type and a count, press Add a joint, click the spot on the first part, then the part it ties to. RigidBreakables::whyNoJoint gives the reason when no joint is made (same part, parts not touching, unknown type), shared with breakable.joint. Bake wreck keeps added joints (they are in the snapshot)."
purpose: "Nails, screws and plaster are placed on a structure in the editor, kept with Bake wreck."
---
Code: engine/src/modules/EditorJointGizmos.cpp (jointAddClick, jointPieceAt), RigidBreakables::whyNoJoint; test JointLibrary.WhyNoJointSaysWhatToChangeAndNothingWhenItWorks.
Pictures and tests: KHY_EDITOR_JOINT_ADD=<type>:<x,y,z>:<x,y,z> makes the same two clicks from world points (from frame 240).
Trap: while adding, every click in the view is for the joint, so the overlay sets m_overHandle and consumes the click before the pick; Escape or Done ends it.
