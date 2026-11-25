---
id: effects/torch-flame-wavers-at-rest
title: "A torch flame wavers side to side as one, even standing still"
area: effects
kind: fix
status: queued
date: 2026-11-25
tasks: [218]
tags: [torch, flame, particles, sway, waver, fire]
what: "Bug 218-22, second half: the carried torch's flame no longer trailed (follow 1, sway lean), but standing still it did not sway side to side; it stood static."
why: "Kees 2026-11-23: the flame 'does not sway side to side, it stays static'. Each tongue only jittered on its own, so the flame as a whole never moved."
purpose: "Fire looks alive: a torch on a wall or in a hand moves gently even when nothing else does."
how: "New layer field waver (m at the tip): a slow two-sine air wave in step for all of an emitter's particles (phase from the carrier), scaled by age so the tip moves and the base stays. Torch 0.18 / 0.05. Test: the smoothed tip moves 2x+ more than with jitter alone."
---
Measure a sway on a smoothed centre of the older particles: the raw mean of a few tongues jitters as much as a weak sway, so the first test could not tell them apart.
A wave in step for the whole emitter reads as a flame moving; random per-particle wiggle reads as noise.
