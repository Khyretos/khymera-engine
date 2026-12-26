---
id: animation/hidden-legs-stand-and-the-hips-level-in-a-seated-capture
title: "Hidden legs stand and the hips level in a seated capture; a take goes on her at once"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: [G995]
tags: [mocap, bvh, mediapipe, capture, retarget, tools]
what: "BUILD's runs of Kees's takes on 40992f280: sitting at the desk, the guessed knees bent the character's knee up, and the guessed hips slanted hips and legs. Hands mode held the arms out. A clip went on a character only by hand. A camera that failed its first picture stopped record.py, and 1920x1080 came out as 1280x720."
why: "G995 rounds 2 and 3 (BUILD on 40992f280 with Kees's saved takes)."
how: "A knee or ankle seen under 0.5 eases that leg back to standing. With a leg hidden, the hips only turn the way the shoulders face. Hands mode solves the arms. film_body_take.py puts a clip on the UBC woman beside its video, fits both hands in its hands view, and copies an installed build before it runs. record.py --bin runs it, retries the first picture for 3 s and asks for MJPG."
purpose: "A take at the desk plays on a character the way it was shown, legs still and hips level, with no setup by hand."
proof: [tools/body/capture_body.py, tools/body/film_body_take.py, tools/capture/record.py]
source: "EDITOR, G995 round 3 on 40992f280"
---

## How to check it

Run `python3 tools/body/capture_body.py --selftest -o /tmp/t.bvh`. Its seated part is first seen sitting, then loses
its knees and ankles while the guessed hips slant 12 degrees. It must end with the legs standing and the hips level, and
still turned 20 degrees with the shoulders. Without the leg ease it ends 85 degrees off, without the level hips 12. With
Kees's saved takes, follow proof-recipe.md "G995 round 3".

## The lesson

A point the camera can't see still comes back from MediaPipe, as a guess. A guess has to be read by what it can wreck.
For a hidden leg the guess is a bent knee, and the hips follow it: neither is worth showing. A second lesson came from
round 2. A rest hand fitted to the tracker's read of a rendered body made the render solve better. On a real hand and a
real camera it made the fingers curl and the thumbs hide. A fix measured on a render needs a real take before it ships.
