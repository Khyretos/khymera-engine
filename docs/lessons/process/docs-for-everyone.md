---
id: process/docs-for-everyone
title: Documentation and readability beat line count
area: process
kind: direction
status: standing
date: 2026-11-09
tasks: [rule, 58, 60]
tags: [docs, readability, comments, beginners, ai, c++]
what: A big, well-documented, research-based code base is fine; never cut lines just to have fewer. Docs serve AIs, beginners and kids, and veteran C++ developers. The engine handles the complexity, not the user.
why: Kees wants anyone (and any model) to be able to read and improve the engine, and making games to stay easy.
how: Comment every function, explain why, prefer clearer modern C++ where it costs no speed, remove real duplication only when it costs no performance.
purpose: Write game code and docs so a beginner and an AI can follow them; plain words first.
kees: if clearer code benefits LLMs that would read the code and as well as developers, then yes, go for the clearer code
source: Kees 2026-11-09 01:52 and 2026-11-13 10:11
---

## Also

Short plain answers to Kees; English, Spanish and Dutch text for every player-facing string
(a test fails without nl/es entries). This lessons database exists for the same reason: so a smaller
model can look up how Kees wants things before editing.
