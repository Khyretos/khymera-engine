---
id: process/learn-reimplement-cite
title: Learn from sources, write our own, cite every one
area: process
kind: direction
status: standing
date: 2026-11-13
tasks: [rule, 60]
tags: [sources, papers, licence, foss, credits, citations]
what: Learn the idea and reimplement it; never copy code from closed or copyleft sources. Cite every borrowed idea in the code and on the sources page. FOSS libraries only by default; closed ones as optional modules.
why: Open-source credit matters to Kees, and the engine must stay free to ship under its own licence.
how: Each technique names its paper, talk or repo (with licence) in a comment and in the docs; permissive libraries are listed in docs/DEPENDENCIES.md (a CI check fails without the row).
purpose: When a game borrows a technique, write down where it came from at the same time.
source: Kees 2026-11-09 (task 60) and standing direction 2026-11-13
related: [process/modular-lego-bricks]
---

## Notes

- An older note (2026-11-01) allowed starting from a permissive (MIT/BSD/zlib) implementation and
  optimising it; the standing rule since is "learn and reimplement, never copy", with credit either way.
- Mixamo clips and Synty or Unity packs stay local and are never committed.
- No reverse engineering of closed tech (FSR 4, DLSS, XeSS only as drop-in optional modules).
