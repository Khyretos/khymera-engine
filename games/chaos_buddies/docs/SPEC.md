# Chaos Buddies: game specification

Status: **draft 2, 2026-11-23. Kees answered every question (section 8) and added four packs; the MVP build has started.**

This file is the one place that says what the game is, what the first playable version (the MVP) contains, how it is built and in what order. The long design study is in [design/](design/) (00 to 09, written 2026-11-21 with Kees's answers in design/08). Every choice made while building is in [DECISIONS.md](DECISIONS.md); every model, sound and animation is in [ASSETS.md](ASSETS.md); the work list is [../TASKS.md](../TASKS.md).

## 1. The game in one paragraph

Two to four teams each have a walled base. Crates fall by parachute onto drop zones between the bases. You carry crates home (one is light, two make you slow), drop them on your build pad and order things at the computer next to it: a sledgehammer, a pistol, grenades, C4, later buddies and vehicles. Then you break into the enemy base and tear it down. The base walls are the health bar: the first team to lose 90% of its walls (by volume, what still stands) loses. Nobody dies to explosions; they get thrown across the yard. A slap makes a carrier drop their crate. The fun is physics: walls coming down in chunks, people flying, crates stolen at the last second.

## 2. What makes it fun (the rules we keep checking against)

1. **Every crate is a risk.** You are slow and defenceless while you carry it, and anyone can slap it out of your hands.
2. **Your base is your safe space and your health bar.** Walls protect the build pad; once a wall is down, your build is exposed.
3. **Clever demolition beats brute force.** Cut the right column and a whole wall comes down (the support graph), which counts at once.
4. **Weapons are made for something.** Anti-person items barely scratch walls; anti-structure items only throw people. Nothing is best at everything.
5. **Throw, don't kill.** Explosions throw bodies; where they land is the joke.
6. **Settings change the game, not code.** Base material (brick, steel, wood, adamantium), win percentage and time limit are match settings in `data/match.json`.

## 3. The MVP (first playable version)

The MVP is milestone **M1 "grey-box slice"** from design/07, cut to what proves the loop is fun. Done when: one person against the rival AI (two people on split screen right after) can play a full match from start to a demolition win, at 60+ fps on soucouyant, with a video.

| # | Feature | What the player sees | How it works (engine part) |
|---|---|---|---|
| 1 | Flat arena | An 80 x 40 m field, a base at each end | Lua `physics.box` ground, `playful` mood |
| 2 | Two bases | A 26 x 20 m outer wall (3 m, steel columns about every 4 m, steel top beam, brick panels) round everything. Inside: the house (8 x 8 m, 3.6 m, door facing the front; you spawn in it) on the right toward the back, the build pad back left, the computer between them. The gate is in the front wall, left of the middle: two steel leaves with a person door | Two `breakable.structure`s per base (support graph, task 220 materials). Materials from `match.json`. D30, D35 |
| 3 | Demolition meter | HUD gauge per team: "Red base 34% demolished". 95% is the house, 5% the outer wall | `breakable.standing` (engine) per structure; ray probes as the fallback (D6, D30) |
| 4 | Win | 90% (from `match.json`) ends the match; time limit off by default; at time up the lower % wins. Win screen with "Play again" | Lua rules + RmlUi page `ui/win.rml` |
| 5 | Crate drops | Synty crates (0.7 m) float down on a parachute every few seconds into a centre zone and a small side zone near each gate | Lua: crates are always upright and scripted (fall, fly on an arc, land as a static box with SM_Prop_Crate_01), D32 |
| 6 | Carry | E picks up the crate in front of you; both hands on its sides, held level; you move at 80% (run and sprint still work); your item is put away; E again puts it down, a short hold throws it | `player.carry` (arm IK, game C++), `player.speedScale`. D26, D31, D33 |
| 7 | Build pad | A 3 x 3 m pad inside each base, back left; crates that land on it (or within 1 m of it) snap into a neat stack (2 x 2 a layer, at most 12: crates.json pad_max); a count above it ("5 / 12 crates") | Lua stack in crates.lua, D27, D35, D37 |
| 8 | Computer | An office computer (POLYGON_Office) at the back of the base, beside the pad, "E Use computer" opens a small menu of 4 items with crate costs; unaffordable ones are grey and say why. Ordering turns the top crates of your stack yellow: break them and the item is inside | Engine button + RmlUi in items.lua; costs from `data/items.json`. D28 |
| 9 | Items (4) | Sledgehammer, pistol, grenade, C4 (see 4. Items) | Lua; damage numbers from `data/items.json` |
| 10 | Slap | Tap F (pad X) to shove, hold to charge a harder slap; a slapped carrier drops the crate; crates fly | Lua ray in front + impulse; rival bodies get `ragdoll.hit`. The player's own body is only pushed (no active ragdoll yet: engine work, D14) |
| 11 | Spawn protection | 10 s after every spawn, a countdown on the HUD; you can't be slapped or thrown; ends early when you attack | Lua rules; `match.json` `spawn_protect_s` |
| 12 | Camera | Close, mid and far third-person distances (mouse wheel, the engine's camera.zoom action), aim (right mouse) zooms over the shoulder | Our PlayerModule's `khy::CameraRig` (game C++) |
| 13 | Body and driver kept apart | The code treats "a player" in one shape (p1, p2), and the rival AI on its own | `scripts/_people.lua` (D24) |
| 14 | HUD | Crates carried, item held, both demolition gauges, protection countdown, match time | RmlUi page `ui/hud.rml` |

**Not in the MVP** (on purpose, design/07): the crate drone (right after), buddies and their AI, body switching, vehicles, the wagon, blue/purple/gold crates, generated maps, online play, more than 2 teams, the gate door, the player's own ragdoll (196 leftover, see Q4).

## 4. Items in the MVP

Numbers are the design/05 first guesses; they live in `data/items.json`, never in code.

| Item | Class | Person | Structure | Throw | Cost | How it is used | Model (pack, file) |
|---|---|---|---|---|---|---|---|
| Slap | AP | 2-8 | 0 | charge | free | F tap / hold | none (hands) |
| Sledgehammer | BOTH | 15 | 35 per hit | medium | 1 crate | Left click swings; a hit on a wall breaks pieces round the point | POLYGON_Construction `SM_Tool_Hammer_Sledge` |
| Pistol | AP | 12 | 1 | tiny | 1 crate | Left click shoots (12 rounds) | POLYGON_BattleRoyale `SM_Wep_Pistol_Heavy_01` |
| Impact grenade | BOTH | 50 | 60 (half a C4) | medium | 1 crate | Tool. Left click throws (3); it goes off where it first hits (D41) | POLYGON_BattleRoyale `SM_Wep_Grenade_01` |
| C4 | AS | 5 (but the blast still throws you) | 120 | very high | 1 crate each, carry up to 5 | Tool. Left click sticks it on a wall within 2.4 m, or throws it further and it sticks where it lands; Q sets off all of yours (D39, D40) | POLYGON_BattleRoyale `SM_Prop_C4_01` |

You carry two items, as in the original genre (D38): one **weapon** (sledgehammer, pistol) and one **tool** (impact grenade, C4). A new item goes in its slot and the old one drops at your feet; more C4 adds to the C4 you have. R (d-pad right) swaps hands. The HUD shows both slots, the one in your hand outlined. An item you can take glows when you are close.

Why these four: the design's "first 6" guess (design/07 Q1) was slap, sledgehammer, pistol, grenade, C4, wagon; Kees OK'd it (2026-11-23). The wagon waits for M2.

Right after the MVP: the **crate drone** (Kees 2026-11-23). Built at the computer, it flies one crate at a time from a drop zone to your pad by itself, and is very fragile: one pistol hit or slap brings it down and it drops the crate. Model POLYGON_Spy_Kit `SK_Prop_Drone_01`. The silenced SMG and pistol from Spy_Kit join the guns in M2.

## 5. Controls

The controls as they are now (21 Dec 2026; the MVP table of 23 Nov is in git history). The same table is in the [README](../README.md#controls).

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Move | WASD or the arrow keys | left stick |
| Look | mouse | right stick |
| Jump (vault a low wall, climb a ledge) | Space | A |
| Sprint | Left Shift (hold) | click the left stick |
| Walk | Left Alt (hold) | push the stick part of the way |
| Crouch (while sprinting: slide) | C | B |
| Slap: tap to shove, hold to charge and let go | F | RT (bare hands) |
| Use the item in your hand (hold to charge a swing or throw) | left mouse | RT |
| Set off your C4 (once one is out) | tap the left mouse | tap RT |
| Aim over the shoulder (alt swing with the sledgehammer and chain weapons) | right mouse | LT |
| Pick up or put down a crate, use the computer, open your gate's door, take an item | E | X |
| Throw the crate you carry (hold for further) | left mouse | RT |
| Drop the item in your hand | X | Y |
| Get in or out of a vehicle | E | Y |
| Next or previous item (bare hands, tool, weapon) | R swaps tool and weapon | RB / LB |
| Put your item away or take it out | G | none (LB / RB to bare hands) |
| Buddy ring (orders for your buddies) | 1 | d-pad up |
| Items ring | 2 | none |
| Emote ring | 3 | d-pad left |
| Map | M | d-pad right |
| Ping (tap), ping ring (hold) | Z | d-pad down |
| Camera: first person, close, far | V, mouse wheel for distance | click the right stick |
| Scoreboard (hold) | Tab | View |
| Computer: pick, buy, change page, close | arrow keys, Enter, Q / R, E | d-pad, A, LB / RB, B |
| Join the match as another player | none | press A on another controller |
| Play again (win screen) | Enter | A |

Developer keys: F8 puts 4 crates on your pad, F9 blows up the blue house, F1 opens the developer panels.

All rebindable (`input.define`, saved in `input.json`).

## 6. How it is built

- **Lua first.** The level, rules, crates, pad, computer, items and HUD are Lua in `scripts/`. They reload while the game runs.
- **C++ only where Lua can't:** the shared `PlayerModule` (games/template/animation: movement, camera) gets the three camera distances, aim zoom and `player.speedScale`; `src/ChaosData` reads `data/*.json` and hands it to Lua as `cb.data("items")`; `src/Versus` brings player 2 in (second controller, split screen) and gives Lua the `p2` table.
- **Engine API only.** No library headers; `tools/ci/check_layer.py` must pass. Missing engine calls go to the engine thread as requests (D6).
- **Data, not code:** `data/match.json` (match settings), `data/items.json` (items and their numbers), `data/crates.json` (drop zones, rates, tiers).

| File | Holds |
|---|---|
| `scripts/_people.lua` | The players (p1, p2) in one shape: every other script uses this, never `player` directly (D24) |
| `scripts/data.lua` | Reads and checks the data files at start |
| `scripts/arena.lua` | The field, the two bases (walls as breakable structures), pads, computers, spawn points |
| `scripts/crates.lua` | Drops, parachutes, carrying, throwing, pad counting |
| `scripts/items.lua` | The computer menu, item pickups, using each item |
| `scripts/slap.lua` | Slap and charged slap; how a slap or blast hits a player |
| `scripts/rules.lua` | Spawn protection, demolition meter, win, restart |
| `scripts/hud.lua` | The HUD and the win screen |
| `scripts/rival.lua` | The rival AI: fetch crates, order items, attack the other base |

## 7. Milestones after the MVP (from design/07, unchanged)

M0.5 player ragdoll (engine leftover 196), M2 damage table with 12 items + crate tiers + wagon, M3 generated small maps, M4 buddies and switching, M5 online and four teams, M6 medium maps and vehicles, M7 large maps and polish. Each starts only after Kees's look-OK on the one before.

## 8. Kees's answers (2026-11-23 13:46)

All seven picks approved: rival AI first (split screen right after), mannequin bodies tinted per team, the player's slap without an active ragdoll for now, steel + brick bases, sounds picked by Claude from his library and listed in ASSETS.md for his OK. What he changed or added:

- **Wall breaker:** the sledgehammer from POLYGON_Construction (`SM_Tool_Hammer_Sledge`), not the pickaxe.
- **Computer:** POLYGON_Office's computer (`SM_Prop_Computer_Setup_01`).
- **Base frame look:** POLYGON_Construction's steel I-beams (`SM_Prop_I_Beam_01`) over the steel frame.
- **Packs added:** POLYGON_Office, POLYGON_City (levels are both wilderness and city), POLYGON_Construction (shared with Kreative Destruction), POLYGON_Spy_Kit (silenced SMG and pistol, the drone).
- **New tool:** a buildable crate drone that carries crates to the base but is very fragile (right after the MVP).

No open questions right now. New ones go here and to the coordinator.
