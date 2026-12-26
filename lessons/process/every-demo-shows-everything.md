---
id: process/every-demo-shows-everything
title: Every demo shows its feature and every engine system
area: process
kind: direction
status: standing
date: 2026-11-12
tasks: [rule, 34b]
tags: [demos, coverage, showcase, synty, sounds, editor]
what: "A demo showcases its own feature but also shows the whole engine working together: real animations (never stand-in poses), volumetric clouds and the living sky, destruction, sound and so on, at 60+ fps, every effect tunable, with Kees's real sounds and the Synty assets. Every demo opens and is editable in the editor."
why: Demos are the proof that the systems are cohesive, and the base of the benchmark game.
how: docs/DEMO_COVERAGE.md is written by tools/ci/check_demo_coverage.py --write from evidence a script can find; CI fails when the table and the code disagree.
purpose: A game made from a demo already has every system wired; keep that true.
source: Kees 2026-11-12 08:13; editor rule 2026-11-14 18:30 (task 158)
related: [testing/a-table-stays-true-if-a-script-writes-it]
---

## Done means

The demo's row in docs/DEMO_COVERAGE.md is complete, it runs at 60+ fps on soucouyant (numbers
against 16.7 ms), every effect stays tunable, and `check_demo_coverage.py --write` was run and the row
committed.
