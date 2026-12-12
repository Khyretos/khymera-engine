---
id: editor/systems-inspector-says-what-a-system-does
title: "A system picked in Systems showed nothing useful in the Inspector"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G551]
tags: [editor, inspector, modules]
kees: "What does Input do? I've selected it but I'm not seeing anything."
what: "Picking Input or RigidBodies in Systems gave only its name, start order and a Panel shown tick (ticked, though Input has no panel)."
why: "The Inspector had generic rows for every module and nothing about what one is or holds."
how: "A system's Inspector says what it does (the comment on its class, found by its type in the C++ list), Input lists player 1's actions and the keys and buttons bound to them (held ones marked live), physics shows its bodies, awake bodies and step time."
purpose: "Picking a system shows what it does and what it holds."
---
Proof: Input and RigidBodies picked in the CB editor's Systems, before and after on the same base.
