---
id: destruction/dust-rollback-popped-too-many
title: Cutting a piece that turns out not worth cutting must not pop dust it never pushed
area: destruction
kind: fix
status: merged
date: 2026-11-21
tasks: [218, 218h]
tags: [crash, heap, dust, cutChunk, fracture, move, asan]
what: "The destruction demo died after many explosions with munmap_chunk(): invalid pointer; the PC's address checking named RigidBreakables::cutChunk, a 12-byte write 12 bytes before a block, in dust.push_back."
why: "cutChunk moves the big pieces into `kept` and keeps small ones as dust. When fewer than 2 pieces were worth keeping it gave the dust back by walking cut.pieces again and popping for each piece with volume below the dust size: a piece moved into `kept` is empty afterwards (volume 0), so it counted as dust too. That popped more than was pushed; with an empty dust vector its end went below its begin (size -1) and the next push_back wrote 12 bytes before the new block."
how: "Remember dust.size() and the dust volume before the loop and give exactly that back (dust.resize, volume restored)."
purpose: "A vector that is only grown by a function is only shrunk by the same amount."
kees: "I threw a lot of impact grenades to the house ... got an error (munmap_chunk(): invalid pointer)"
source: PC address-checking run (crashes-218-asan.txt), 2026-11-21, task 218-1
settings: []
proof: []
related: []
---

## What happened

ASan: heap-buffer-overflow, WRITE of 12 bytes (glm::vec3) in cutChunk at
RigidBreakablesFracture.cpp:93, 12 bytes before a 48-byte block the same
push_back had just allocated: size() read as -1.

## The fix

`RigidBreakables::cutChunk` (engine/src/RigidBreakablesFracture.cpp).
Whether this is the only cause: the PC re-runs the hunt (KHY_DESTRUCT_HUNT=90)
and the Slab scene on the fixed build.

## Lesson

Never recount by looking at objects you have moved from; save the sizes first.
