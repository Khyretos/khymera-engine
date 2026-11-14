---
id: testing/measure-before-guessing
title: Measure the symptom before guessing the cause
area: testing
kind: method
status: standing
date: 2026-11-14
tasks: [121, 134, 133c, 144c, PF4]
tags: [measure, debug, root cause, probe, twitch, pops]
what: "Most of Kees's look bugs had a different cause than the first guess: arm flips were ground-speed spikes, the cape twitch was sub-step skinning, the dark dungeon was the light's law, the missing crater was a steel column."
why: A fix for the guessed cause costs a PC round and leaves the bug.
how: Build a small meter for the symptom first (pop detector, per-frame jerk, mean grey with each light off, listed vs reaching lights) and print it next to what the engine did that frame; the cause usually shows at once.
purpose: When a game looks wrong, measure the wrong thing in numbers before changing settings.
source: the closing lessons of 121, 133c, 133e, 134 and 144c
related: [animation/real-weight-starts-stops-and-planted-feet, cloth/cape-does-not-twitch, lighting/lamps-fade-with-distance, lighting/count-lights-per-pixel]
---

## Meters that found the cause

| Symptom | Meter | Cause it showed |
|---|---|---|
| arm flips on stairs (121) | pose pop detector, "in the clip / made after" | ground speed spiked, mixer jumped to sprint |
| cape twitch (134) | per-frame jerk of what is drawn | sub-steps switched 1 -> 6 on those frames |
| dungeon not dark (133c) | mean grey with each light off | point lights had no distance falloff |
| night lights cost (133e) | lamps listed vs reaching per pixel | 24 to 1 from above: the culling |
| no crater (144c) | what the ball hits first | a steel column that never breaks |
