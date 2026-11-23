---
id: process/a-game-that-cannot-be-finished-is-a-state-search
title: "\"Can this game be finished\" is a bounded search of token states"
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [209]
tags: [gpmn, validation, soft-lock]
what: "The process validator proves a diagram can always reach an end by exploring every marking of tokens, not by walking the drawing."
why: "A drawing can look fine and still deadlock: an exclusive split into a parallel join waits for ever."
how: "kke::Process::validate turns edges into slots, nodes into transitions (a parallel join takes all its inputs, a Recover edge is another way out of a step), explores the markings up to a cap, and reports any reachable state from which the empty marking cannot be reached, naming where the tokens wait."
purpose: "Use it on every GPMN diagram when it is saved; a diagram too big to search fails instead of passing."
proof: []
---

## What happened

Task 209 (Game Process Model Notation) needs "every game can be finished". Walking the graph finds dead ends but not a join waiting for a path that never arrives.

## The fix

Workflow-net soundness (van der Aalst 1998) with a token cap and a state cap. Tests: `Process.*`.

## How to check it

`kke_tests --gtest_filter='Process.*'`.

## Lesson

Report the stuck state that has no way on at all: it names the place the player is stuck, not the start.
