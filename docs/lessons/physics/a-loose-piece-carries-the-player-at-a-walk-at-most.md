---
id: physics/a-loose-piece-carries-the-player-at-a-walk-at-most
title: A loose piece under the feet carries the player at a walk at most, never flings it
area: physics
kind: fix
status: open
date: 2026-11-30
tasks: [rule]
tags: [character, controller, debris, launch, jolt, ground-velocity, kreative_destruction]
purpose: Walking over splinters or rubble never launches the player; moving platforms still carry it.
what: "Kees 2026-11-30, Kreative Destruction: hitting the house until splinters came off, then walking over them, launched the player 'infinitely far away to the top'."
why: "The character controller walked with the ground (Jolt CharacterVirtual::GetGroundVelocity: the ground body's speed at the contact point). On a loose piece that spins or was kicked that speed is metres a second, up too, and each step stood on the piece again."
how: "JoltWorld::Impl::groundCarry: a kinematic ground (a moving platform) carries the player at its own speed; a dynamic one only across, at most 2 m/s, never up or down (the trace showed a splinter bouncing +1.7 / -0.7 m/s frame after frame under the pressing capsule, each bounce pumped into the player). Test RigidWorld.ASpinningLoosePieceDoesNotFlingThePlayer: a slab spinning 9 m/s under the feet flung the player at 8.98 m/s before, 2.01 m/s after."
source: tests/test_rigid_world.cpp; engine/src/backends/jolt/JoltWorld.cpp
---

Launch proof (tools/anim_weight/launch_proof.sh, Kreative Destruction, the cloud): walking over the hut's pieces and dropped splinters, the old build rose 5.85 m at up to 10.7 m/s; the new one at most 0.15 m (stepping onto the pieces), never moving up while standing on a loose piece. [theory] until the same run on Kees's PC.
