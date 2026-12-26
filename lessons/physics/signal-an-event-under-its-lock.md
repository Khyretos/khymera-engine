---
id: physics/signal-an-event-under-its-lock
title: Signal an event under its lock when the waiter destroys it
area: physics
kind: fix
status: merged
date: 2026-11-30
tasks: [rule]
tags: [femfx, threads, mutex, condition-variable, use-after-free, wasm, crash]
what: "The physics demo died in a browser soon after Play, about one start in three, with 'unaligned memory access' on a worker. FEMFX destroys a sync event as soon as its waiter sees it triggered, and notify_all ran after the unlock, on a freed condition variable."
why: "A use after free on every platform; a browser happens to trap it, a PC mostly gets away with it."
how: "TriggerSyncEvent calls notify_all while it holds the event's mutex (PhysicsModule.cpp). To name the frames of a release-only crash, relink with --emit-symbol-map and match the crashing functions' bytes against it (a --profiling-funcs build did not crash at all)."
purpose: "Any one-shot event whose waiter owns and destroys it: store, notify, then unlock, and let the destroy wait for the lock."
source: web demo test, 2026-11-30
---

## The lesson

`WaitForSyncEvent` may return without sleeping (it spins on `triggered`), takes the lock once and returns; FEMFX then
destroys the event. Anything the signalling thread does after releasing the mutex touches freed memory.

Tested: 12 of 12 starts of the physics demo in Firefox after the fix; 2 of 4 had died before it.
