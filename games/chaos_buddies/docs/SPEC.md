# Chaos Buddies: game specification

Status: **draft 1 of the build spec, 2026-11-23. Waiting for Kees's answers (the open questions at the bottom) before anything past the project setup is built.**

This file is the one place that says what the game is, what the first playable version (the MVP) contains, how it is built and in what order. The long design study is in [design/](design/) (00 to 09, written 2026-11-21 with Kees's answers in design/08). Every choice made while building is in [DECISIONS.md](DECISIONS.md); every model, sound and animation is in [ASSETS.md](ASSETS.md); the work list is [../TASKS.md](../TASKS.md).

## 1. The game in one paragraph

Two to four teams each have a walled base. Crates fall by parachute onto drop zones between the bases. You carry crates home (one is light, two make you slow), drop them on your build pad and order things at the computer next to it: a pickaxe, a pistol, grenades, C4, later buddies and vehicles. Then you break into the enemy base and tear it down. The base walls are the health bar: the first team to lose 90% of its walls (by volume, what still stands) loses. Nobody dies to explosions; they get thrown across the yard. A slap makes a carrier drop their crate. The fun is physics: walls coming down in chunks, people flying, crates stolen at the last second.

## 2. What makes it fun (the rules we keep checking against)

1. **Every crate is a risk.** You are slow and defenceless while you carry it, and anyone can slap it out of your hands.
2. **Your base is your safe space and your health bar.** Walls protect the build pad; once a wall is down, your build is exposed.
3. **Clever demolition beats brute force.** Cut the right column and a whole wall comes down (the support graph), which counts at once.
4. **Weapons are made for something.** Anti-person items barely scratch walls; anti-structure items only throw people. Nothing is best at everything.
5. **Throw, don't kill.** Explosions throw bodies; where they land is the joke.
6. **Settings change the game, not code.** Base material (brick, steel, wood, adamantium), win percentage and time limit are match settings in `data/match.json`.

## 3. The MVP (first playable version)

The MVP is milestone **M1 "grey-box slice"** from design/07, cut to what proves the loop is fun. Done when: two people (or one person and the rival AI, see question Q1) can play a full match from start to a demolition win, at 60+ fps on soucouyant, with a video.

| # | Feature | What the player sees | How it works (engine part) |
|---|---|---|---|
| 1 | Flat arena | An 80 x 40 m field, a base at each end | Lua `physics.box` ground, `playful` mood |
| 2 | Two walled bases | 16 x 16 m square, 3 m walls, steel columns every 4 m and a steel top beam, brick panels between, one 3 m gate gap facing the centre | `breakable.structure` (support graph, task 220 materials). Materials from `match.json` |
| 3 | Demolition meter | HUD gauge per team: "Red base 34% demolished" | Stand-in: ray probes through the wall panels (see DECISIONS D6). Real one: engine request `breakable.standing` |
| 4 | Win | 90% (from `match.json`) ends the match; time limit off by default; at time up the lower % wins. Win screen with "Play again" | Lua rules + RmlUi page `ui/win.rml` |
| 5 | Crate drops | Crates float down by parachute every few seconds into a centre zone and a small side zone near each gate | Lua timer; crate = 0.9 m dynamic box with a crate model, parachute model above it, slowed fall |
| 6 | Carry | E picks up the crate in front of you; you hold it in front; one crate slows you to 75%; E again drops it, a short hold throws it | Lua: the crate follows a hold point; `player.moveScale` (new binding in our PlayerModule) |
| 7 | Build pad | A 2 x 2 m concrete pad inside each base with a count above it: "3 crates" | Lua: counts crates inside the pad box |
| 8 | Computer | A terminal beside the pad, "E Use computer" opens a small menu of 4 items with crate costs; unaffordable ones are grey and say why | `button.add` + RmlUi page `ui/computer.rml`; costs from `data/items.json` |
| 9 | Items (4) | Pickaxe, pistol, grenade, C4 (see 4. Items) | Lua; damage numbers from `data/items.json` |
| 10 | Slap | Tap F (pad X) to shove, hold to charge a harder slap; a slapped carrier drops the crate; crates fly | Lua ray in front + impulse; rival bodies get `ragdoll.hit` |
| 11 | Spawn protection | 10 s after every spawn, a countdown on the HUD; you can't be slapped or thrown; ends early when you attack | Lua rules; `match.json` `spawn_protect_s` |
| 12 | Camera | Close, mid and far third-person distances (C cycles), aim (right mouse) zooms over the shoulder | Our PlayerModule's `kke::CameraRig` (game C++) |
| 13 | Body and driver kept apart | The code treats "a body" and "who drives it" (player, AI, later network) as two things | Lua `bodies.lua` + PlayerModule; needed for buddies and switching later |
| 14 | HUD | Crates carried, item held, both demolition gauges, protection countdown, match time | RmlUi page `ui/hud.rml` |

**Not in the MVP** (on purpose, design/07): buddies and their AI, body switching, vehicles, the wagon, blue/purple/gold crates, generated maps, online play, more than 2 teams, the gate door, the player's own ragdoll (196 leftover, see Q4).

## 4. Items in the MVP

Numbers are the design/05 first guesses; they live in `data/items.json`, never in code.

| Item | Class | Person | Structure | Throw | Cost | How it is used | Model (pack, file) |
|---|---|---|---|---|---|---|---|
| Slap | AP | 2-8 | 0 | charge | free | F tap / hold | none (hands) |
| Pickaxe | BOTH | 15 | 35 per hit | medium | 1 crate | Left click swings; a hit on a wall breaks pieces round the point | POLYGON_BattleRoyale `SM_Wep_Pickaxe_01` |
| Pistol | AP | 12 | 1 | tiny | 1 crate | Left click shoots (12 rounds) | POLYGON_BattleRoyale `SM_Wep_Pistol_Heavy_01` |
| Grenade | AP | 45 in 4 m | 6 | medium | 1 crate | Left click throws (3), 2.5 s fuse | POLYGON_BattleRoyale `SM_Wep_Grenade_01` |
| C4 | AS | 5 | 120 placed | very high | 2 crates | Left click sticks it where you aim (2 charges), right click or 5 s timer sets it off | POLYGON_BattleRoyale `SM_Prop_C4_01` |

Why these four: the design asked "which 6 first" (design/07 Q1) and the guess was slap, sledgehammer, pistol, grenade, C4, wagon. BattleRoyale has no sledgehammer, so the pickaxe takes that role (question Q2); the wagon waits for M2.

## 5. Controls (MVP)

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Move, look, jump, sprint | WASD, mouse, Space, Shift (the engine's standard character actions) | sticks, A, left stick click |
| Pick up / drop crate, use computer, pick up item | E | Y |
| Throw crate (hold E) | hold E | hold Y |
| Slap (tap), charged slap (hold) | F | X |
| Use item | left mouse | right trigger |
| Aim (over the shoulder) | right mouse | left trigger |
| Camera distance close / mid / far | C | d-pad up |
| Developer panels | F1 | none |

All rebindable (`input.define`, saved in `input.json`).

## 6. How it is built

- **Lua first.** The level, rules, crates, pad, computer, items and HUD are Lua in `scripts/`. They reload while the game runs.
- **C++ only where Lua can't:** `src/PlayerModule` (from the template: movement, camera) gets the three camera distances, aim zoom and `player.moveScale`; `src/ChaosData` reads `data/*.json` and hands it to Lua as `cb.data("items")`.
- **Engine API only.** No library headers; `tools/ci/check_layer.py` must pass. Missing engine calls go to the engine thread as requests (D6).
- **Data, not code:** `data/match.json` (match settings), `data/items.json` (items and their numbers), `data/crates.json` (drop zones, rates, tiers).

| File | Holds |
|---|---|
| `scripts/arena.lua` | The field, the two bases (walls as breakable structures), pads, computers, spawn points |
| `scripts/crates.lua` | Drops, parachutes, carrying, throwing, pad counting |
| `scripts/items.lua` | The computer menu, item pickups, using each item |
| `scripts/slap.lua` | Slap and charged slap |
| `scripts/rules.lua` | Spawn protection, demolition meter, win, restart |
| `scripts/hud.lua` | The HUD and the win screen |
| `scripts/bodies.lua` | Bodies and drivers (player 1, rival AI) |
| `scripts/rival.lua` | The rival AI (if Q1 = AI first): fetch crates, order items, attack the other base |

## 7. Milestones after the MVP (from design/07, unchanged)

M0.5 player ragdoll (engine leftover 196), M2 damage table with 12 items + crate tiers + wagon, M3 generated small maps, M4 buddies and switching, M5 online and four teams, M6 medium maps and vehicles, M7 large maps and polish. Each starts only after Kees's look-OK on the one before.

## 8. Open questions for Kees

| # | Question | My recommendation |
|---|---|---|
| Q1 | The MVP opponent: a rival AI that fetches crates and attacks, or two local players on split screen first? | Rival AI first (you can test alone, and the AI is needed for buddies anyway), split screen right after |
| Q2 | BattleRoyale has no sledgehammer. Use the pickaxe (`SM_Wep_Pickaxe_01`) as the wall breaker, or the fire axe? | Pickaxe |
| Q3 | Characters for the MVP: the engine mannequin (Quaternius, animated, works today) in red and blue, or BattleRoyale people (`SK_Chr_SportyMale_01`...) on the mannequin's animations? | Mannequin first, tinted per team; Synty people once the retarget is checked |
| Q4 | The player's own body is not a ragdoll yet (196 leftover). For the MVP a slap on a player only pushes them and drops their crate. OK, or should that engine work come first? | OK for the MVP; ask the engine thread for 196 in parallel |
| Q5 | The computer: BattleRoyale has no terminal model. Use `SM_Prop_Generator_01` as a stand-in, or another pack's computer (POLYGON_Office or POLYGON_Spy_Kit have screens)? | Look in POLYGON_Office / Spy_Kit first, generator as the stand-in |
| Q6 | Base material default: steel frame + brick walls (your 2026-11-21 answer). Keep for the MVP? | Yes |
| Q7 | Sounds: which of your library folders should be the first pick for crate thud, parachute, slap, pickaxe, pistol, grenade, C4? I would search the library by name and list my picks in ASSETS.md for you to approve. | Let me pick and list them |
