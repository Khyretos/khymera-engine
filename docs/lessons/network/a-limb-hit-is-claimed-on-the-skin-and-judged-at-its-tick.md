---
id: network/a-limb-hit-is-claimed-on-the-skin-and-judged-at-its-tick
title: A limb hit is claimed on the skin and judged by the host at the tick it was drawn
area: network
kind: technique
status: queued
date: 2026-12-21
tasks: ["G811", "G1013"]
tags: [kontact, bone pieces, hit, wound, lag compensation, rewind, skin, combat, claim]
what: "Kontact limbs (bone pieces, the real skin per bone) had to work online: the client sees its blow land on a pose a little in the past, so the host cannot test it on the pose it has now."
why: "A hit on a bending arm is only the same spot on every machine when it is named in the piece's own rest space and judged on the pose the client was drawing. A world point is wrong as soon as the arm moves; a hurt-box hit is not on the skin at all (a blow 7 cm beside a thin arm lands inside its 9 cm box)."
how: "khy/LimbHits.h: the client sends a 24-byte LimbHitClaim (piece, rest point, fractional net tick, where it saw it); the host keeps 32 ticks of bone poses (LimbPoseHistory), blends to the claimed tick the way the client draws (khy::blendPoseMatrix) and judges with judgeLimbHit (on the skin within 1 cm, within 25 cm of where it was seen, within 5 cm of the blow); a taken hit goes out as a 10-byte NetLimbHit. In a host's own fight, Combatant::setSkin makes CombatWorld land hits on the skin (HitEvent::onSkin, piece, rest) and HitboxHistory rewinds the skin with the boxes. The nearest skin point is found in the bone's own space, so nothing is posed (2.9 times faster)."
purpose: "Any online fight or shooter with wound marks, cuts or limb damage on characters that bend: name the hit as piece + rest point, never as a world point, and log LimbHitVerdict::seenOff in a 2-PC run before trusting the defaults."
source: HARD tasks thread, G811 + G1013, 2026-12-21
---

## Check

`LimbHits.HostAndClientAgreeOnThePieceAndThePointWithin5mm`: 244 claims on an arm that walks, turns and bends, all judged
on the same piece, the host's pose within 1.61 mm of the client's, the wound mark within 0.79 mm.
`LimbHits.ABlowBesideTheArmInsideItsHurtBoxMissesTheSkin`, `LimbHits.ABlowThroughTheArmLandsOnItsSkin` and
`LimbHits.ARewoundFighterIsHitOnItsSkinWhereItWas` cover the fight.

## Open

[theory] Procedural parts of a pose (leaning, foot placement, look-at) differ between host and client and move the point
further than the test's 1.6 mm: measure `seenOff` in a real game first. The joints stay weak (pieces do not stretch).
