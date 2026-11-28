---
id: destruction/a-barrel-is-what-its-site-uses
title: A road barrel is plastic and a site drum is steel, not wood
area: destruction
kind: fix
status: merged
date: 2026-11-28
tasks: [224]
tags: [materials, barrel, breakable, synty, prop materials]
what: "Synty Construction's orange traffic barrel, blue water barrel and grey drum were all taken for wood."
why: "Kees 2026-11-28: match the material to the model so each thing breaks and bends like what it is."
how: "A barrel with traffic or water in its name is plastic; another barrel in a Construction pack is steel; elsewhere a barrel stays wood. A name that says wood wins."
purpose: Any pack whose common word means a different material in that setting. The Inspector's Material row still overrides one asset.
settings: []
proof: [tests/test_prop_materials.cpp]
---

## What happened

The word list read "barrel" as wood for every pack.

## The fix

`engine/src/PropMaterials.cpp` (`guessPropMaterial`).
