---
id: controls/one-item-list-swap-it-per-mode
title: The shared controls hold one item list; a second items() call replaces the first
area: controls
kind: fix
status: merged
date: 2026-11-16
tasks: [182]
tags: [demo-controls, items, number-keys, touch, item.next, check_demo_controls]
what: "The physics demo registered two item lists (Material, and the Bodies lab's Case), each with its own `when`. DemoControlsModule keeps only one list, so the second call replaced the first: outside the lab the number keys and item.next did nothing, and check_demo_controls.sh reported the touch button item.next as idle."
why: "Task 182 PC build: the controls check failed on physics_demo."
how: "Register one list at a time and swap it when the mode changes: PhysicsDemoModule::setItemList(lab) calls items(\"Material\", ...) or items(\"Case\", ...) from update() when the lab starts or stops. Run tools/ci/check_demo_controls.sh (or one demo with KKE_CONTROLS_REPORT=file) in each mode: 0 problems."
purpose: "Any demo whose number keys mean different things in different scenes or modes."
kees: "every demo has the shared controls, and every button does something"
source: task 182 thread, 2026-11-16
settings: []
proof: ["KKE_CONTROLS_REPORT=/tmp/c.txt ./physics_demo (and with KKE_OPTION_LAB=bodies): problems: 0", tools/ci/check_demo_controls.sh]
related: [physics/a-kinematic-hand-is-not-infinitely-strong]
---

## Details

`DemoControlsModule::items()` assigns its one `List`; there is no stack of
lists. Calling it again is the way to change the list (title, names, get,
set); the bar and the touch buttons follow on the next frame.

## Soucouyant result (2026-11-16)

Merged at fa7a271d (0 warnings, 3181 pass). Proof: showcase/physics/task182/ (videos, perf.csv). The physics demo's number keys work outside the lab again (182b).
