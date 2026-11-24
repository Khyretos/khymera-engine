# 03. Maps, generation and bases

## Map sizes (starting guesses; walk speed about 5 m/s)

| Class | Size | Base to base | Players | Transport | Notes |
|---|---|---|---|---|---|
| Small | ~160 x 160 m | ~110 m, 20-25 s on foot | 2 (4 tight) | feet, wagon | no vehicles |
| Medium | ~320 x 320 m | ~250 m | 2-4 | + motorcycle, horse, jeep | tunnels and hills matter |
| Large | ~640 x 640 m | ~500 m | 4+ | + trucks, boats where there is water, light aircraft | long fights, vehicle bays matter |

Frame budget first: 4-way split screen at 60+ fps is the hard limit on large maps, so large maps need the clipmap/LOD work (task 163 phase P4).

## Biomes
Three at the start (Kees): **urban** (city blocks, roads, interiors), **volcano** (rock, lava, caves and tunnels), **nature** (hills, forest, lakes). Each biome is a recipe (terrain parameters, material table, kit set, prop set, sound set, item set). More biomes later (snow, desert) are only new recipes.

## Generation steps (in order; every step is seeded `hash(seed, step, index)` so any step can be re-run)
1. **Setup.** Pick seed, size class, biome, number of teams (2 to 5 corners).
2. **Macro terrain with symmetry.** Generate one half (2 teams, mirror) or one quarter (4 teams, rotation) of the height field and mirror or rotate it. Fair by construction. Un-mirrored detail noise stays below a threshold (a few percent height) so that it does not decide the match.
3. **Base platforms.** Stamp a flat footprint in each corner (the same footprint everywhere).
4. **Base kit placement.** Place the identical base kit (see below) on each platform, rotated to face the centre.
5. **Spawn sites.** Place the **centre spawn structure** (large drop zone) at the map centre, and a **small side drop zone** next to each base gate. Optional secret drops inside tunnels.
6. **Road graph.** Connect each gate to its side drop zone, the centre, and the neighbours. Cost-based path over the terrain (slope penalty, water penalty), then width, shoulder, bridges. Roads give vehicles grip and speed and guide the eye.
7. **Landmarks and cover.** Place structures by biome: buildings and blocks (urban, from the procedural building generator), rock arches and lava flows (volcano), ruins and cabins (nature). Every building is destructible (Kees). Budget per quadrant so that no side gets more cover.
8. **Verticality and tunnels.** Raise hills or a mountain between the bases. Carve tunnels through them with the voxel field (digging/tunnel tools are already in the voxel plan): at least one tunnel per base pair that surfaces near, but not inside, the enemy side. Secret spawn points can sit in tunnels. Tunnels never breach a base wall by themselves; bases have a footing that tunnels stop at (see questions).
9. **Props and power-ups.** Trees, rocks and crates-of-junk placed with the same budget per quadrant. Breaking some drops small pick-ups.
10. **Validate.** Fairness and reachability checks (below). If it fails, re-roll the failing step with a new sub-seed, up to N times, then fail loudly.
11. **Bake.** Navigation data, support graph, and the **structure baseline** (original volume of each base, for the demolition percentage). Save the generator command and seed in the match record so a match can be re-created exactly.

### Validation checks (run with the dependency checker, task 211)
- Every base gate is connected to a side drop zone, the centre and every enemy gate (graph connectivity, no soft locks).
- Path length gate to centre differs by at most 5% between teams.
- Every crate drop point can be reached on foot (and by wagon on small and medium maps).
- Structure volume per base is identical (they are the same kit); piece count under the fragment cap.
- No spawn point is inside rock or water.
- Output: a one-line report per check and a fingerprint of the layout, like the existing generator fingerprints.

## Base layout (one kit, same for every team)
Footprint about 40 x 40 m on medium (smaller on small, same footprint on large with more vehicle bays).
- **Perimeter wall:** 5-6 m high, built from destructible modular segments, thick enough to need real tools; corner towers with a stair or ramp inside (verticality, sniper ledge).
- **No climbing over (Kees 2026-11-24):** in play-testing he mantled over the 3.25 m outer wall. The outer wall is now 4.5 m, just over the engine's reach. A run up the wall reaches tops 4.3 m over the feet, and a jump and hang about 3.4 m. It isn't taller than that, so the base stays readable. Barbed wire coils run along the top of every outer wall. Holding on next to them (hanging, climbing up, vaulting, a run up the wall) does 2 damage a touch, at most one touch a second, and the hurt hand lets go, so you fall. A crate stack can still get your hands up there, but the wire knocks you back. The way in is to breach the wall with C4, not to climb it or to stand on it and throw C4 over. The wire is in pieces that fall with the wall under them. The numbers are in data/match.json barbed_wire, and a wall shape named "... no wire" gets none.
- **Gate:** one main gate toward the centre, one small side gate toward the side drop zone. Team members pass, the enemy does not.
- **Build pad:** near the centre of the yard, a 2x2x2 cell frame (see 04), lit and marked in team colour.
- **Computer:** a terminal next to the pad (interaction system prompt "E Use computer").
- **Spawn pad:** a platform at the rear of the yard, inside the walls.
- **Vehicle bay:** an open part of the yard with room for 2 (small/medium) to 4 (large) vehicles. Wide, not cramped: Kees wants the base easy to navigate and not claustrophobic.
- **Crate lane:** a clear lane from the main gate to the pad so carriers are not stuck on pillars.
- **Inner keep (optional, later):** a small building with a stair, part of the baseline.
Nothing in the base is cheap cover for an attacker standing outside the wall, which is why the walls are tall and the yard is open.
The pad, computer and spawn pad are **separate from the base structure** (Kees): they are not counted in the 90% and they keep working until the base is at 90% demolished, when the match ends. This keeps comebacks possible.

## Spawn structures (crate drop zones)
- **Centre zone:** a small structure in the middle. Kees: "maybe with an open roof". Proposal: a walled courtyard with 2-3 openings, an open roof so parachutes can fall in, with a low roof over the sides for cover. It is destructible. Capacity (live crates at once) is the largest, about 12.
- **Side zone:** a small yard at the base, not inside the walls, with capacity about 3-4 and only common crates, so that early game is fast.
- **Secret zones:** one or two small ones in tunnels, a few rare crates, capacity 1-2.
- Zone *style* by biome: crater (volcano), plaza (urban), clearing or lake shore (nature, an open area; crates may float or sink in water, so a lake drop zone needs a shore).
- Zones announce a drop with a visible parachute and a sound so everyone can read where to run.

## Interface with the engine's generator
Everything above becomes a recipe for the existing world generator command (`./kke gen <name> --seed N`), so a map can be generated, previewed and edited in the editor like any other world. The base kit is a blueprint (the existing building model), so the editor can edit it by hand.
