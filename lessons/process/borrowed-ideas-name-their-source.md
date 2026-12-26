---
id: process/borrowed-ideas-name-their-source
title: A borrowed idea names its source where it is used
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [rule]
tags: [credits, citations, release, licences]
what: "Ideas learned from papers, talks and repositories were credited in some files and not in others, with no way to see which."
why: Releasing the engine in public without credit to the authors is a self-protection and a courtesy failure, and a release blocker for Kees.
how: "A credit comment at the top of each file, collected into docs/CREDITS.md, with a check (tools/ci/check_credits.py) that fails when a file names a technique (XPBD, Voronoi, GGX, ...) without one."
purpose: Write the credit when you borrow, before the code.
proof: []
---

## What happened

A sweep found 95 engine files naming a technique with no source line; most pointed at an implementing file that was cited, a few had nothing (the AI perception model, hearing, Dijkstra on portals, FABRIK, Verlet, shape matching, HRTF, cascaded shadows, TAA).

## The fix

Credit blocks in the files, `Credit: see <file>` where the idea lives elsewhere, `Credit: original` where it is ours. The generated page is docs/CREDITS.md. The check keeps a pending list that may only shrink; a release needs it empty.

## How to check it

`python3 tools/ci/check_credits.py` and `python3 tools/ci/test_check_credits.py`. One source is still partly untraced: the Metal Gear, Splinter Cell and The Last of Us stealth talks named in khy/ai/Perception.h.

## Lesson

The check can only find techniques it has a word for (the TERMS list), so it is a net, not a proof: when you borrow, add the credit and, if the technique is new to the list, its name.
