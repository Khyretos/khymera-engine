---
id: destruction/a-point-joint-sits-on-the-shared-face
title: "An added nail or screw sits on the face the two parts share"
area: destruction
kind: fix
status: queued
date: 2026-12-15
tasks: [G822]
tags: [joints, structures, editor, nails, screws]
what: "Windows G377 run on 9f0c6592f: a joint added in the editor sat on the wall face nearest the camera (screw at z -4.85), though the board it ties (part 7) is on the far face at z -5.2."
why: "addJoint kept the clicked point, which is on the outside of part a, as the joint's place; it only used it to pick the nearest bond. Its piece-local spot was also taken in the first bond's piece, not the chosen one."
how: "A point joint's place is where the clicked spot meets the chosen bond's contact face along its normal (the bond's middle when it has none), kept on that bond's own pieces. Test JointLibrary.APointJointSitsOnTheFaceThePartsShare. [theory: not built]"
purpose: "A joint is shown and pulled where it really ties the two parts."
proof: [engine/src/RigidBreakables.cpp, tests/test_joint_library.cpp]
source: "Windows G377 9f0c6592f (G377-9f0c6592f-joints.png)"
related: []
---

## How to check it

Editor, a structure, Add a joint: click the board from the camera side, then the stud behind it. The joint's marker sits
on the board's back face (where it touches the stud), at the height clicked.

## Lesson

A click gives a surface point of what was clicked; a joint lives between two things, so move the point to where they meet.
