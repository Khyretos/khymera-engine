# 09. Match settings and materials (added 2026-11-21, Kees)

## Idea
The game is tuned by settings, not by code. Before a match the host picks a few parameters, and the same game feels different. Kees's example: bases of wood, metal or adamantium. With a very strong base you need about 10 C4 for one beam instead of one, so matches are naturally longer.

## Match settings (all in one `match.json`, editable in the editor, chosen in the lobby)
| Setting | Values | Default |
|---|---|---|
| Base material (walls, beams) | wood, brick, steel, adamantium, ... any material from the engine material table | steel beams + brick walls |
| Win percentage | 10 to 100% | 90% |
| Time limit | off (infinite) or minutes | to be tuned in playtests |
| Time-up rule | higher demolished % loses | on |
| Crate rates and caps | presets (sparse, normal, plenty) | normal |
| Spawn protection | seconds | 10 |
| Friendly physics | on or off | on |
| Team size, teams, map size, biome, seed | as in 02 and 03 | demo: 1 v 1, small |

Infinite time with strong bases is a valid combination: the length comes from the material, not a clock.

## Materials come from the engine, not from this game
Kees's rule: the engine defines materials once (strength, density, how it breaks, sound, look), and every game, demo and custom base uses the same table. The Chaos Buddies items only say how hard they hit (`damage_structure`, see 05); the material decides how much a hit matters. This is the shared engine material system, task 220.
- A base kit refers to materials by name. Changing the base material in match settings re-skins and re-tunes the same kit; no new base asset is needed.
- The structure baseline for the 90% (05) is volume, so it stays fair for any material.
- Item balance is checked per material: one balance sheet row per (item, material), printed by the balance script (M0). Target: a sledgehammer opens wood in seconds, steel in minutes, adamantium effectively not at all, and C4 stays the answer to heavy materials.
- Starting content: **steel beams and brick walls only** (Kees). Other materials are a data change once task 220 provides them.

## Custom bases (later)
Players may build their own bases in the editor and play with them. The rules for that: the custom base still needs the pad, computer, spawn pad, gate and a baseline of tagged structure pieces; the validation step (03, dependency checker) rejects a base that is missing them or that cannot be walked into. Not planned before the generated base works (M3 or later).

## Why this matters beyond this game
Kees has 20+ game ideas and wants each to start from a finished engine: materials, destruction rules and the project format already defined. For this game that means the design stays as data files in the game folder (`docs/`, `items.json`, `match.json`, the project JSON), readable and editable by Kees, by me or by a local model. Nothing in the design should require a code change to adjust a rule.
