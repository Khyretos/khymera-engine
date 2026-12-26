---
id: world/generators-emit-markers-not-meshes
title: "Generators run from one command and output markers; a theme picks the meshes"
area: world
kind: direction
status: open
date: 2026-11-15
tasks: [170, 171, 172, 173, 174]
tags: [procedural, generator, command, layout, markers, kits, themes, editor]
what: "Kees wants cities, dungeons and levels made by sending one command that runs a generator script, shown live in a World Blueprint editor view."
why: "A command is repeatable and cheap for Kees and for AI helpers; a layout of abstract markers lets one recipe work with any art pack and lets the editor show the plan before any mesh loads."
how: "Each generator is a brick: a parameter schema in, stages on a worker, a Layout of markers out (./khy gen <name> --seed N, Lua gen.run). A theme maps markers to tagged kit pieces (.kit.json). The editor shows graph, grid and 3D with colliders, a stage slider, Rebuild, Playtest and Copy as command."
purpose: "Any new generator: register it, give it a schema and stages, output markers, never meshes directly."
kees: "it's easier to send just a command that executes a script instead of you needing to procedurally generate or think about these things. This would make everything easier for me as well as for you"
source: "Kees 2026-11-15 03:44 UTC; the two Godot dungeon tools in his videos split it this way; plan research/souls-dungeon-tools.md"
related: [world/rules-per-kind-of-generation, world/each-technique-in-its-place]
---

## Lesson

One command, one recipe, markers out; the art comes from a theme.
