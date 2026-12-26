---
id: world/rules-per-kind-of-generation
title: "Each kind of generated place has its own rule set on the same algorithm"
area: world
kind: direction
status: merged
date: 2026-11-15
tasks: [156, 162]
tags: [procedural, city, buildings, interiors, rules, placement, wfc, grammar]
what: "The generated town placed pieces badly: stairs in front of a wall, stores without a roof."
why: "One generic placement pass cannot know that a house needs a roof, stairs need free space in front, or a shop needs a door on the street; the result looks like bugs."
how: "Keep one base algorithm (grammar, WFC) but give each kind its own rules and checks: city layout, apartment blocks, buildings, houses and interiors. Each rule set checks its must-haves (roof, entrances reachable, stairs with clear landings, no piece blocking another) and rejects or repairs a result that breaks them."
purpose: "Any procedural generation: write the rules for each kind of place, and validate every result against them before showing it."
kees: "placement should be more refined and have a rulesset per type of generation, so city has its rules, apartments, buildings, houses, interior they all have their own set of rules even though they use the same base algorithm."
source: Kees 2026-11-15 00:26 UTC, on the 156b/156c town
related: [world/buildings-from-a-grammar-on-the-kit-grid, world/floor-plans-grown-on-the-kit-grid, world/city-feels-lived-in]
---

## Lesson

Same engine, different rules: every kind of generated place gets its own
rule set and a checker that refuses a result missing a roof, a door or a way
through.

## Soucouyant result (2026-11-15)

The rule sets and checks merged with 156e on soucouyant (PC batch 14, at a3ef56c7). Kees's look at the town is still to come.
