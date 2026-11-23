# Chaos Buddies: decisions

Every choice made while building this game, newest last. Kees's own answers from the design round are in [design/08-decisions-log.md](design/08-decisions-log.md); this file is for the build. A decision marked **(proposed)** waits for Kees.

| # | Date | Decision | Why | Who |
|---|---|---|---|---|
| D1 | 2026-11-23 | The game lives in `games/chaos_buddies/`, made with `tools/new_game` from the template (game.json, src/, animation/, scripts/, ui/, assets/, docs/, data/, IDEA.md, TASKS.md). | The project layout every game uses (docs/PROJECTS.md, Kees 2026-11-22). | Claude |
| D2 | 2026-11-23 | The design docs 00-09 are copied into `docs/design/` unchanged; the build spec is `docs/SPEC.md`. | One folder holds everything about the game, readable by Kees and a local model. | Claude |
| D3 | 2026-11-23 | Rules, level and items are Lua; C++ only for the player/camera and for reading `data/*.json`. | Lua reloads live and is what a local model can edit safely (AGENTS.md "Lua first"). | Claude |
| D4 | 2026-11-23 | All numbers (costs, damage, fuse times, drop rates, win %, base material) live in `data/*.json`. | Kees: the game is tuned by settings, not code (design/09). | Claude |
| D5 | 2026-11-23 | The base walls are engine breakable structures (steel boxes + brick boxes), not Synty wall models. | Only engine structures carry their weight and break on the support graph, which the demolition win needs. Synty models can dress them later. | Claude |
| D6 | 2026-11-23 | Demolition meter: the engine has no "how much still stands" call yet. Asked the engine thread for `breakable.standing(id)` (standing m^3, total m^3). Until it lands the game uses a **stand-in**: rays through a grid of points in each wall panel; a point counts while a ray still hits a wall piece there. Rough (a loose brick still lying in place counts), swapped out when the engine call arrives. | Keeps the MVP moving without changing engine code from this thread (engine API belongs to the engine thread). | Claude |
| D7 | 2026-11-23 | Main art pack: **POLYGON_BattleRoyale** (crates, parachute, C4, grenade, pistols, pickaxe, guns, vehicles, base walls, guard tower, characters). Second: **POLYGON_WaterGuns** for a goofy gun variant later. Not used: POLYGON_Construction (that is Kreative Destruction's pack). | BattleRoyale has almost every prop the design names, in one consistent style; the two games stay visually apart. | Claude (proposed) |
| D8 | 2026-11-23 | MVP item set: slap, pickaxe, pistol, grenade, C4. | The design's "first 6" guess minus the wagon (M2); pickaxe because BattleRoyale has no sledgehammer. | Claude (proposed, Q2) |
| D9 | 2026-11-23 | Carrying one crate = 75% speed, two = 50% (two only from M2). | Design/04 "one is light, two are heavy"; the numbers are in `data/crates.json`. | Claude |
| D10 | 2026-11-23 | Stopped after the project setup and this spec, to walk Kees through it before building the slice. | Kees 2026-11-23 13:36: "bring me along for the ride". | Kees |
