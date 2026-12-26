---
id: animation/frames-worth-a-look
title: "G531: an animation proof run keeps only the frames worth a look"
area: animation
kind: method
status: queued
date: 2026-12-19
tasks: [G531]
tags: [animation, proof, motion-verifier, tools]
what: "A proof film runs a minute or more; the motion verifier's faults (a hand inside the body, a sole under the floor, a floating foot, crossed legs) are a few moments in it, and finding them meant scrubbing the whole film."
why: "The verifier already checks every drawn frame (khy/MotionVerifier.h) and logs each fault with its time and frame, but nothing turned those lines into pictures."
how: "tools/animation/frames_worth_a_look.py reads the 'motion verifier at T s' lines, groups lines closer than 0.25 s into moments, scores each (lines times kinds of fault, then the worst amount), keeps the 12 best, and copies the worst frame of each from the run's numbered shots (or cuts it from the film with ffmpeg) with an index.md. Soft kinds (twitch, floating, toe tip) only with --soft. The stairs proof writes them to stairs-proof-<run>/look/. Idea from just-add-z's check-work step (MIT, idea only)."
purpose: "Verify your own proof: look at the moments the checks found, not a random sample of a long film."
---
Proof: tools/animation/test_frames_worth_a_look.py (PC gate); a stairs proof run on the PC whose look/ folder holds the flagged moments' pictures with their index.md.
