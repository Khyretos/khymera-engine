---
id: destruction/sledge-face-bursts-back-at-you
title: "A sledge's last hit bursts the face back at you; the core goes through"
area: destruction
kind: fix
status: queued
date: 2026-11-26
tasks: [218, 225]
tags: [sledgehammer, crack, burst, spall, feel, breakables, destruction]
what: "Cloud CB film 2026-11-26 (b57, PROOF=hammer): hits 1-4 grew a visible crack ring, hit 5 threw 104 pieces, but all of them along the swing, through the wall. From the camera behind the hitter the last hit only opened a hole; Kees's 'bursts out' was not seen."
why: "Kees 2026-11-24: about 5 hits crack the wall, the last BURSTS the pieces outward, not a crumble."
how: "RigidBreakables::CrackSettings::spall (0.45, Lua breakable.crack{spall=...}): at the break-out, the pieces in the front third of the crack fly back out of the hit face at spall x burst, spread wide round the hit; the rest goes along the swing as before. CrackHit::spalled (Lua hit result .spalled) counts them. CB wall, CB settings: 119 thrown, 48 back out (47 land on the hitter's side, 3.9 m across, fastest 4.1 m/s), 71 through."
purpose: "Every melee tool that breaks a wall open: the player watches the face they hit, not the far side."
kees: "the last hit, it bursts out"
source: "Spalling: a hard blow on brick or concrete breaks the struck face off as a cone of chips while the core is punched through (general masonry behaviour). Test ScriptBreakables.ASledgeBreakOutBurstsBackAtTheHitterToo."
settings:
  - name: RigidBreakables::crack.spall
    default: "0.45"
    range: "0 (all go through) to 1 (the front flies back as fast as the core goes through)"
    does: share of the break-out speed the crack's front third flies back towards the hitter at; keep the fastest under a game's stone knock-out speed (CB 6 m/s)
related: [destruction/hammer-cracks-then-bursts]
---

## Lesson

Judge a burst from where the player stands. The engine log said 104 pieces were
thrown and an engine test said they flew 3-10 m, both true, and the film still
showed only a hole: every piece left through the back of the wall. Split the
break-out: the face the player hit bursts back at them (slower, wide), the core
is punched through.

## Proof [proven, engine test; CB film in the thread report; PC theory]

Test: spall 0.45 puts 47 of 119 pieces on the hitter's side, spread 3.9 m, none
faster than 4.1 m/s; spall 0 puts none there.
