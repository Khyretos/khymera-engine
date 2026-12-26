---
id: animation/foot-slide-by-the-part-of-the-lock
title: "G731: a foot slide number says which part of the foot lock it came from"
area: animation
kind: method
status: queued
date: 2026-12-19
tasks: [G731, G608]
tags: [animation, foot-lock, measure, proof]
what: "CB's run slid 5.0 cm a plant (limit 3) and the standing foot 10 cm, after 10+ rounds of stride and lock changes; each round changed one setting and read one mean, with no way to tell whether the lock failed to hold or the easing in and out moved the foot."
why: "footSlide() gave one mean and one worst over the whole run, and the per-part totals CharacterIk already counted went to a log line every 20 plants with no plant named."
how: "khy::FootLockTrace (khy/FootLockTrace.h) gets each planted foot's ground point and its lock part every measured frame, adds the move to that part for the run and for the plant, and keeps the 5 furthest plants with their start time, length, slide per part and biggest one-frame jump. KHY_ANIM_STATS=1 logs it as 'foot lock phases'; tools/anim_weight/check_log.py prints it and --max-held-slide fails a held foot that slides."
purpose: "Before another slide round, read which part slides and look at the worst plant's time in the film, then change only what drives that part."
---
Proof: tests/test_foot_lock_trace.cpp (PC gate); a CB or walk_demo run with KHY_ANIM_STATS=1 whose log has the 'foot lock phases at the end' line, read with check_log.py.
