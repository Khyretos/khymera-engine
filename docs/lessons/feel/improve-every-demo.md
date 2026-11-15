---
id: feel/improve-every-demo
title: A demo improvement goes into every demo, as shared engine code
area: feel
kind: direction
status: merged
date: 2026-11-15
tasks: [166]
tags: [demos, shared, guns, reload, destruction, buttons, minigame, consistency]
what: "kke_demo's guns did not reload by hand, showed no buttons and did not break anything on a build without FEMFX, while the destruction demo had all of it. Each demo had grown its own copy of the same feature."
why: "Kees plays the demos as one product: a fix that lives in one demo looks like a missing feature in every other one."
how: "The destruction demo's bullet wear moved to the engine (kke/BulletDamage.h: bulletIntoBreakable, PieceWear, pieceToughness), magazines became kke::Magazine (both demos' guns use it, reload on the second action F / X), and starting things in the world became Lua button.* (kke/WorldButtons.h) for every game with scripts."
purpose: "Before adding a feature to one demo, look for the same feature in another demo and lift it into engine/ or a shared module first; then every demo calls it."
kees: "general improvements to demos should go into other demos as well. these are improvements for all not just 1 demo"
source: Kees 2026-11-15 02:37
settings:
  - name: kke::BulletDamage
    does: "jointShare 0.35 (x momentum on the joints), strikeRadius 0.2 m, damage 1"
  - name: kke::pieceToughness
    does: "J per m^3 before a piece crumbles: stone 9e5, concrete 8e5, brick 5.5e5, wood 3e5, glass 1.5e5, ice 1.2e5, iron/steel never"
  - name: kke::Magazine
    does: "capacity, reloadSeconds, autoReload (empty with rounds to spare reloads by itself); kEndless reserve for demos"
proof: [tests/test_bullet_damage.cpp, tests/test_world_buttons.cpp]
related: [controls/one-shared-layout, controls/start-stop-in-the-world]
---

## Where things are now

| Feature | Shared code | Used by |
|---|---|---|
| Bullets wear and break rigid breakables | `kke/BulletDamage.h` | destruction demo, kke_demo guns |
| Magazine and reload | `kke/Magazine.h` | destruction demo (F / X), kke_demo (F / X with nothing to pick up) |
| Buttons in the world | `kke/WorldButtons.h`, Lua `button.*` | break-the-targets' stand, the range's rebuild post |

The firing range's middle lane was empty without FEMFX; `games/showcase/scripts/range_breakables.lua`
puts the same glass, plank and stone walls there as Jolt breakables.

## Soucouyant result (2026-11-15)

Merged with 166 on soucouyant (PC batch 16, HEAD 666cfb8f). On soucouyant the range's glass, plank and walls are FEMFX objects (6), not the 4 Jolt breakables the sheet expected; follow-ups in 166b.
