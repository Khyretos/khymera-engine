---
id: destruction/bonds-on-a-rigid-engine
title: Breakable objects as pieces held by bonds
area: destruction
kind: technique
status: merged
date: 2026-11-01
tasks: [F34]
tags: [breakables, bonds, fracture, rigid bodies]
what: Breakables built as pre-fractured pieces held together by bonds on the rigid physics engine.
why: The base every later destruction task builds on.
how: See the body (khy/RigidFracture.h, khy/RigidBreakables.h).
source: thread lesson file lessons/breakables-bonds-on-a-rigid-engine.md
---

## The lesson as written by its thread

Tested in khymera-engine for F34 (`khy/RigidFracture.h`, `khy/RigidBreakables.h`,
`tests/test_rigid_breakables.cpp`, 26 tests passing).

### The idea (NVIDIA Blast, BSD-3)

Cut the object into pieces ahead of time. Wherever two pieces touch there
is a bond, and the bond's area is the area they share. Each bond has a
health in N s per m². The pieces that are still bonded together are **one**
rigid body, a compound of convex hulls. When bonds break, find the
connected groups (islands). Each group becomes a body of its own, starting
where its part was and moving with that part's point velocity.

### Damage from a contact

    impulse = approach_speed * reduced_mass      // ground = immovable: reduced = own mass
    for each bond within reach of the contact point (object space):
        falloff = min(1, 2 * (1 - d / reach))     // full in the inner half (Blast min/max radius)
        health -= impulse * falloff / max(area, minBondArea)

### Four traps the demo found, which the unit tests did not

1. **The reach has to cover a whole piece.** If the falloff is linear from
   the hit point, every piece keeps one bond just outside the reach, so the
   object cracks but never splits. Use full damage within half the reach,
   with the reach set to 3 x the piece size.
2. **Only something moving into the object should throw the pieces.** A
   kick away from the contact, given on landing, launches the debris into
   the sky. Give the kick only when the other body is dynamic, and cap the
   speed change at the hit speed.
3. **Sliver bonds.** Pieces that touch by one small face break from a tap.
   Spread damage over at least a quarter of the median bond area.
4. **Teardown.** A destructor must not ask the application for modules: it
   may run while the application is destroying them. Remove the bodies in
   shutdown(). In the destructor, leave any bodies that are still there.

### How to test

- Use a single-threaded world (`threads = 0`), the same cut and the same
  shot. The result is the same broken bonds and the same piece positions.
- Fire the ball after the arm time (a 3 m shot at 25 m/s arrives in
  0.12 s, before a 0.2 s arm).
- A 4 cm pane stood on its edge topples by itself. Lay it flat in tests.

From the thread lesson file lessons/breakables-bonds-on-a-rigid-engine.md.
