---
id: camera/first-person-eyes-sit-over-the-chest-front
title: "First person eyes sit over the chest front and lean out only past -54"
area: camera
kind: fix
status: queued
date: 2026-11-25
tasks: [229, 225, 224]
tags: [first person, body, legs, feet, look down, eyes, neck, fold, camera]
what: "Task 229b: looking down at -60 in Chaos Buddies (MVP13/14) and Kreative Destruction (M8) showed only the hands, no body or legs. Moving the eyes back (CB) put the camera in the chest; moving them forward (KD M9) put the feet behind the view's lower edge at -60."
why: "Kees: full-body first person, look down and see your own legs and feet."
how: "khy::FirstPersonBody measured on the mannequin (CPU skin, a ray from the eye to every leg vertex that faces it): the eyes 0.11 m ahead of the head joint, just over the chest front (less and the chest hides the legs); no lean until -54 degrees, then eased in to 0.19 m more straight down, so at -70 to -90 the legs and both feet show past the belly. The neck folds with the head by default (foldNeck), so no collar or neck skin sits under the eyes."
purpose: "Every game with a drawn body in first person (template, CB, KD)."
kees: "look down and you see your legs and feet"
source: "List thread 2026-11-25 (task 229b). Test FirstPersonBody.LookingDownShowsTheLegsAndFeetIfInstalled."
settings:
  - name: FirstPersonBody::Settings forward / lookDownForward / foldNeck
    default: "0.11 / 0.19 / true"
    range: "m / m / bool"
    does: eyes ahead of the head joint; extra lean looking down past -54 degrees (all of it at -90); fold the neck with the head
related: [camera/chase-camera-fans-its-ray]
---

## Lesson

Measure what the eye sees on the real body before tuning numbers by feel.
A 60 degree view looking down 60 degrees ends straight down, so at -60
only the forward foot can show however the eyes move; the legs come in
from about -65. Eyes behind the chest front see the inside of the belly's
shadow (the chest hides the legs); eyes far ahead put the feet behind the
lower edge. So: over the chest front, and lean out only when looking
steeply down.

## Proof [theory until the PC film]

Mannequin standing, share of the leg skin facing the eye that is seen:
-60 legs 0.08, feet 0.22 (the forward foot); -70 legs 0.17, feet 0.38;
-80 legs 0.30, feet 0.43. Never inside the body from 0 to -90, standing,
walking or jogging. Cloud frames (CB and KD, lavapipe): -60 a toe at the
bottom edge; -70 and -80 the forward shin and foot up to the crosshair,
both hands at the sides, the other knee at the bottom right.
