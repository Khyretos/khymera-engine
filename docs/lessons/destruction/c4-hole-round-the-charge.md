---
id: destruction/c4-hole-round-the-charge
title: "A charge on a wall breaks bonds round its core, not its whole radius"
area: destruction
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [c4, blast, hole, wall, bonds, charge]
what: "CB b36: a C4 stuck about 1 m up a 3 m wall left a hole from the ground to the beam that looked centred far above the charge."
why: "Every bond within the charge's whole blast radius (2.4 m) broke. The freed pieces below the charge lay where they stood and looked like wall; those above fell. Test: hole centred at 1.54 m for a charge at 0.9 m."
purpose: "A C4 or grenade on a wall makes a hole where it was stuck, so players breach where they aim."
how: "A charge against the object (contact) breaks bonds only within chargeRim (0.6) x its radius (at least the core) plus its stand-off; the ground lets go of foot pieces in the core. Test AChargeHoleIsCentredOnTheCharge: 1.13 m for 0.9 m, top 2.18 m."
---
Measure where the hole is, not only how many pieces fly: a count of thrown pieces passed while the hole sat in the wrong place.
Pieces freed but resting on what is below them look like wall; only what falls or flies reads as a hole.
