---
id: animation/weight-means-intention-not-slowness
title: "Weight in combat means intention, not slowness"
area: animation
kind: direction
status: merged
date: 2026-11-15
tasks: [175, 184, 185, 186, 187, 179]
tags: [combat, weight, intention, directions, targeting, speed, builds]
what: "Kees wants combat that feels weighty like a souls game but is fast, flexible and engaging: committed actions, free target switching, directional attacks, vital points."
why: "Slow is not the same as heavy; what sells weight is commitment to an action and real consequences, while the player stays free to move. Spamming one button at a health bar is what Kees wants to avoid."
how: "Every attack has a windup, an active part and a recovery (feints cancel the windup); attacks and guards have directions; mass, strength and agility trade speed for power; targets switch by stick direction; vital points and wounds change the fight."
purpose: "Tuning any attack, move or enemy: make it committed and readable, never sluggish."
kees: "I don't want my combat to be slow, I want it to be interesting, but I want it to feel weighty. So weight does not mean slow. Weight just means intention."
source: "Kees 2026-11-15 03:55 UTC; plan research section 5b; built in task 175 (kke/Moveset.h, assets/combat/*.combo.json)"
settings:
  - name: windup
    default: "0.13-0.45 s (light 0.13-0.36, heavy 0.26-0.45; the bow's draw 0.35 / 0.9)"
    range: "no melee wind-up over 0.5 s (tests/test_moveset.cpp checks)"
    does: the anticipation; feintable for its first feintUntil (0.7-0.85)
  - name: chainFrom
    default: "0.5-0.78 of the move"
    range: 0..1
    does: where the next move may start, so a chained recovery is short and only a lone swing recovers fully
  - name: ComboRunner::buffer
    default: 0.3 s
    range: 0.1-0.5
    does: a press waits for the chain window, so mashing chains cleanly
  - name: CombatStats::parryReturn
    default: 1.5
    range: 1.0-2.0
    does: how much of the parried swing's momentum goes back at the swinger
  - name: Build (mass, strength, agility)
    default: "light 60 kg 0.85/1.1, medium 75 kg 1/1, heavy 95 kg 1.2/0.92"
    range: "mass 20-400 kg"
    does: "speed = agility x (75/mass)^0.3 (light ~1.18, heavy ~0.86); power = strength x (mass/75)^0.3 (light ~0.8, heavy ~1.4)"
proof: [tests/test_moveset.cpp, showcase/3d-gameplay/task175/]
related: [animation/hits-push-bodies-and-parries-push-back]
---

## Lesson

Commit, consequence, freedom: heavy combat can still be fast.

## How task 175 builds it

- The commitment is the active part, not the press: a wind-up can be feinted (`Combatant::feint`), the
  active part can't, and a chained recovery is cut short by the chain window.
- Every swing has a side (left, right, top, thrust); a guard holds only its own side. A wrong guard
  lets the blow through and the event says so, so a reader of the fight sees why.
- The build changes timing and power together: never make a fighter "heavy" by only stretching its
  recovery.
- Test it in numbers first: `ChainingIsQuickerThanWaiting` proves a chain starts sooner than
  waiting the recovery out; `ALightBuildIsFasterAndHitsSofter` the build trade.

## Open

Motion still needs Kees's look on the PC video (dungeon demo, KKE_OPTION_SPAR=auto). Bodies don't react
yet (176), blades don't slow in what they cut (177).

## Soucouyant result (2026-11-15)

The combat core merged with 175 (PC batch 23, HEAD d9cf9cd4, 3072 pass): the spar log shows combos, a feint, a parry (39 kg m/s thrown back) and a knockdown. Leftovers in 175b: the partner does not get up after a knockdown, the weapon rests through the floor, the left-handed clip still looks right-handed.
