---
id: destruction/c4-blast-reaches-round-it
title: A C4 charge has a blast radius, not only a hole
area: destruction
kind: fix
status: queued
date: 2026-11-21
tasks: [218, 218e]
tags: [c4, breach, blast, radius, falloff, explosion]
what: "A C4 charge cut an oval hole where it sat and hurt nothing else: pieces, crates and balls next to it stood still."
why: "breach() only cut the pieces inside the hole; the radial blast (RigidBreakables::blast) was only called for grenades."
how: "After the hole, breach() calls rb.blast at the charge (impulse 450 x size, radius m_breachBlast = 3 m, push 4 m/s at the centre) and shoves loose crates, balls, chips and the car within the radius, less the further off. Panel slider 'Blast radius (C4)', 0 = just the hole."
purpose: "A charge works on what is round it, weaker with distance, as a blast does."
kees: "C4 only damaging what it touches ... needs a radius / falloff"
source: Kees voice notes, 2026-11-21 (task 218-3)
settings:
  - name: Blast radius (C4)
    default: 3.0
    range: "0 to 6 m"
    does: "how far a C4's blast works the joints and throws loose things; 0 = only the hole"
proof: []
related: [destruction/bullets-break-glass]
---

## What happened

Kees: the C4 only damages what it touches.

## The fix

`DestructionDemoModule::breach()` (demos/destruction_demo). Compiled in the
cloud; not run (no GPU). Kees looks.

## Lesson

Every explosive does a hole where it sits and a falling-off blast round it.
