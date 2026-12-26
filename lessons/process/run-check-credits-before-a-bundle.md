---
id: process/run-check-credits-before-a-bundle
title: "New state machine files named behaviour trees without a credit block"
area: process
kind: fix
status: queued
date: 2026-12-13
tasks: [G691, G158]
tags: [credits, ci, state machines, behaviour trees]
what: "check_credits failed on 3a34acf8a: MachineDoc.h, ScriptStateMachine.h, StateMachine.h/.cpp and EditorMachine.cpp (G158) say behaviour tree but had no credit block."
why: "The G158 work added behaviour tree conditions and parallel regions to the state machine files, and the bundle checks ran the tests, the cpp ratchet and the std includes, but not tools/ci/check_credits.py."
how: "Each file now opens with a credit block (Harel 1987 statecharts, Colledanchise and Ogren 2018 behaviour trees, idea only) and docs/CREDITS.md was rewritten with --update. check_credits.py is part of the checks before every bundle."
purpose: "The release blocker 'every borrowed idea names its source' stays green after engine work."
---
Proof: python3 tools/ci/check_credits.py exits 0 (282 cited, 5 pending) on 3a34acf8a plus this commit; before it failed with 10 pending.
