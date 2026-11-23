# 02. Core loop and rules

## Pitch
Two to four teams, each with an identical walled base in a corner of a freshly generated map. Crates fall by parachute onto drop zones between the bases. Carry them home, put them on your build pad, order tools, weapons, buddies and vehicles from the computer, then tear down the enemy base. Nobody has beans for bodies: the goofiness is physics. A slap sends you tumbling, an explosion throws you across the yard, a wall comes down in chunks.

Game mode name: **Demolition**. Later modes are listed at the end.

## The core loop (what one minute feels like)
1. **Spawn** inside your base, protected for 10 seconds (see below).
2. **Go for crates.** The side drop zone just outside your gate has a few red crates for a quick start; the big centre zone has more and better ones, and everybody wants them.
3. **Carry, slap, steal.** One crate is light; two are heavy and slow; a wagon carries four. Anyone carrying crates can be slapped or shot and drops them.
4. **Deliver** to your pad inside the walls. The walls keep the pad safe while you build.
5. **Order** at the computer: choose what the crates on the pad turn into (weapon, tool, explosive, vehicle, buddy). The result appears on the pad.
6. **Break in.** Explosives and big tools open walls. Items that are made against people stop people. Defend your breach points and your crate carriers.
7. **Win** by demolishing 90% of the enemy structure (measured against what it was at the start), or by the higher percentage when the timer ends.

Every loop has a trade: crates spent on building are crates not spent on defense, and every crate you carry is exposed on the way home.

## Teams, players, buddies
- Two to four teams (one per corner). A team is 1+ human players and optionally AI.
- **Start solo, build out the team.** A team begins with one character (the player) and grows to a **maximum of 4 characters** by crafting units (see 04).
- **Body switching is in** (Kees 2026-11-21): the player can switch to any of their team's characters; the one they leave goes back to AI with its last order. See 08 for why this is cheap if the code treats "body" and "controller" as separate things from day one.
- A knocked-out body respawns at the team's spawn pad with spawn protection.
- **Match shapes:** the demo is **1 v 1** (one team each). The target is **1 v 1 v 1 v 1** (four teams, four characters each, **16 characters on a map**). The long-term goal is 16 human players. Teams may also be same or opposite sides in local play.

## Spawn protection
- Every spawn (match start and respawn) grants **10 seconds of invulnerability** (tunable `spawn.protect_s`).
- Shown as a soft bubble in team colour and a countdown ring.
- Rules (confirmed by Kees): ends early if you attack or slap; you cannot be slapped, shot or ragdolled by explosions while it holds; you can still be pushed by bodies (so you cannot block a gate).
- Spawn points sit inside the walls. Camping a spawn needs a breach first, and the player is invulnerable for 10 s anyway.

## Base walls as the build shield
- While the walls stand, the pad area cannot be hit from outside by direct fire and cannot be reached on foot except through the team gate.
- Walls are real structures: explosives, big tools and heavy bullets (see 05) open them. A breach leaves rubble, ramps and gaps, so ninja looting of the pad becomes possible: **a build in progress is exposed once the wall is down**. That is the intended pressure.
- Gates open for team members (and their vehicles) and stay closed for the enemy until broken.

## Win condition: Demolition
- At generation, the base's **structure** (every wall, tower, gate and building piece that belongs to the base) is recorded: total volume per material.
- During play, `remaining = volume of base pieces still standing and still connected to the foundation`. Rubble on the floor, flying pieces and pieces that lost their support do not count.
- `demolished % = 1 - remaining / original`.
- A team loses when its demolished % reaches 90% (default; **Kees: the value can be changed in the match setup before the game starts**, `win.demolish_pct`). At timer end the team with the lower demolished % wins.
- No hit-point bar. The structure is the health bar (the player can *read* it by looking at the base; a small HUD gauge shows the percentage).
- A support-graph collapse counts at once: cut the right columns and a tower falls, which is both the funniest and the most efficient play.
- Details of measurement and anti-cheese rules are in 05.

## Local and online
- **Local:** 2 to 4 players on split screen (the engine already runs 2-player split at 314 fps in the dungeon demo, task 179).
- **Online:** host-authoritative, same seed on every machine, built on the co-op work (task 181: seed sync, host authority, events, ragdolls only from confirmed hits, rollback and the g13 server).
- **Mixed:** split screen plus online guests; AI fills empty slots.
- What must be authoritative on the host: crate state, pad contents, computer orders, structure state and the demolition percentage, damage, spawn timers, win. What may be client-side: debris, particles, ragdoll cosmetics.

## Modes beyond Demolition (later, one rules file each)
- **Crate rush**: first team to deliver N crates (a warm-up mode, needs no destruction).
- **Kodoku style race** from Kees's earlier idea: kills unlock item tiers.
- **Bomball-like**: carry the bomb crate to the enemy base (the original Bomball, reinvented as "carry the gold crate").
The base game stays one mode until the loop is fun.

## Tunables list (all in data, not code)
`spawn.protect_s`, `win.demolish_pct`, `match.time_limit`, `crate.cap.<zone>`, `crate.tier_weights`, `carry.speed_mult.<n>`, `slap.max_charge_s`, `slap.impulse`, `damage.table`, `pad.slots`, `unit.cap`.

## Camera (Kees 2026-11-21)
Pure third person with three distances: **close, mid, far**. Far is almost overhead, but the player's body is always fully in view. **Aim down sight** zooms to an over-the-shoulder view that is nearly first person. The same camera works in split screen. (The original used a fixed high camera; ours is player-selectable.)
