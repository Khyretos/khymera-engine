---
id: editor/narrow-studio-puts-the-library-above
title: "A narrow Animation Studio squeezed its middle column to one word a line"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G351]
tags: [editor, layout, narrow]
what: "BUILD on 322e12fe7 at 1200 px: the Studio's middle column broke text one word a line and its Object tab sat behind tab-bar scroll arrows."
why: "The library kept at least 16 em and took 38% beside the player column, whatever was left."
how: "Side by side only when the panel has 36 em: the library between 14 em and the width minus 22 em. Narrower, the library goes above (a third of the height, at least 8 lines) and the player column gets the full width."
purpose: "Every Studio tab reachable at 1200 px."
---
Proof: the G351 PC picture at 1200 px: library above, Clips/Holding/Object/Interactions tabs all visible.
