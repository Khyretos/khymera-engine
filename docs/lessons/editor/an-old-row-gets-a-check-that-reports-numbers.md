---
id: editor/an-old-row-gets-a-check-that-reports-numbers
title: "An old editor row's proof is a UI check that reports numbers, not a theory note"
area: editor
kind: method
status: queued
date: 2026-12-15
tasks: [G123, G124]
tags: [uitest, proof, mouse, window]
what: "G123 and G124 had their code on head since early December but only a theory note or a part check, so they stayed open."
why: "The G123 check stopped at Ctrl+G and never tried F5 then F2; G124 had no check at all, so nobody could tick either row from a run."
how: "proof_1206.py G123 now also plays with F5 and comes back with F2, reading who holds the mouse each time from the live link ping. A new G124 check reports the display size, where the window buttons sit and how many controls share the assistant's top row, with one picture."
proof: [tools/editor/uitest/proof_1206.py]
source: "coordinator 15 Dec: G123/G124 proof owed"
related: []
---

## How to check it

`tools/editor/uitest/run.sh proof OUT` with `UITEST_ARGS="--only G123"`, then `--only G124`: PROOF.md lists the numbers.

## Lesson

A row whose code is done is closed by a check that prints what it measured, so a run can tick it.
