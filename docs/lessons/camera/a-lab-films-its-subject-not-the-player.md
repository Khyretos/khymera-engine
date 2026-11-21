---
id: camera/a-lab-films-its-subject-not-the-player
title: A lab or test scene films what it is about, with the player parked out of the shot
area: camera
kind: fix
status: merged
date: 2026-11-16
tasks: [182c]
tags: [camera, framing, lab, video, showcase, player, follow camera, bodies]
what: "Every task 182 clip showed the demo's own player mannequin in front of the camera and the lab people half hidden 5 to 8 m away: the lab used the player's follow camera, and the player stood between it and the row."
why: "A clip is proof only when what it proves fills the frame (Kees's proof rule; the cases themselves worked: chips, a 10 cm bend, 55 to 39 m/s)."
how: "The lab has its own camera: one framing per case from softlab::cameraShot (a box around what the case is about, seen from where the blade or arrow shows best, the distance solved so every corner fits 90 % of the frame in the window's aspect). Changing case glides there in about half a second. While the lab camera is on the player is parked (PlayerModule::park: hidden, under the level, his camera left alone); the panel's 'Lab camera' off brings him back to walk among them."
purpose: "Any lab, showcase or test scene in a demo that also has a walking player: give it a camera that frames its subject and take the player out of the shot, instead of placing the player and hoping."
kees: "the bodies fill the frame, no player in the way (task 182c)"
source: task 182c thread, 2026-11-16
settings:
  - name: "Bodies lab panel: Lab camera (off: walk among them)"
    does: "On by default; KKE_OPTION_LAB_CAMERA=0 starts with the player instead."
proof: [tests/test_soft_body_lab.cpp, showcase/physics/task182c/]
related: [camera/close-up-frames-the-visible-part, performance/soft-bodies-wake-only-where-hit]
---

## Details

The shots (people face +Z in a row along X):

| Case | Frames | From |
|---|---|---|
| 1 shield | the middle person's upper body and shield, room above the board for the blade | front right (the blade comes in from the front left) |
| 2 arm | the middle person's upper body and right upper arm | the front |
| 3 arrow | the last person in the row, thigh to back wall, the last metre of flight | the side: nobody stands between |
| 4 all | the whole row | front right, so the row recedes and the near people are large |

The test projects each case's box with 1, 2, 4 and 8 people at 16:9 and 9:16:
every corner is in the frame and the box spans at least 80 % of it one way.
The back wall is a plane in the lab; it is drawn as a frame so a stuck arrow
is seen stuck in something.
