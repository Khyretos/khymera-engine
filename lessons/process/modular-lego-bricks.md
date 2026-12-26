---
id: process/modular-lego-bricks
title: "The engine is Lego bricks: modules a game picks"
area: process
kind: direction
status: standing
date: 2026-11-13
tasks: [rule]
tags: [modules, architecture, vulkan, cross-platform, optional]
what: The engine is built from modules that fit together however a developer wants, like Lego bricks or microservices. Defaults are Vulkan and the most cross-platform open libraries; other platforms and closed vendor libraries are optional modules.
why: Kees wants to be compatible with everything and run with anything, without any one vendor needed to build or run.
how: Games list their modules in game.json (a CI check verifies it); closed SDKs are drop-in files, never build requirements.
purpose: A game only pays for the modules it uses.
kees: We do want to be compatible with everything and be able to run with anything.
source: Kees 2026-11-13 12:04
---

## Related standing rules

- Newer technology for the gain: LTO and x86-64-v3 (AVX2) on by default; CPUs without AVX2 need a
  rebuild (task 107 documents how).
- Libraries: the newest version, or the one with the most gain.
- Build for the newest GCC (16 on the PC), pre-check on GCC 13 and clang 18; stay on C++20.
