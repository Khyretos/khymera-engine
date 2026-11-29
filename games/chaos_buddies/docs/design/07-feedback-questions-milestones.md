# 07. Design feedback, open questions, milestones

## Honest feedback

**What is strong**
- The loop is simple to explain and it has a natural push and pull: crates are exposed when carried, builds are exposed once the wall is down, the base is both your safe space and your health bar.
- "Weapons made for something" gives every item a reason to exist and keeps people from dying to explosions in a party game.
- The structure-as-health bar and the support graph reward clever demolition: cutting the right column wins faster than shooting everything.
- Goofiness through physics is the right call for this engine. Slaps, throws and wall collapses are exactly what the engine does best.

**What worries me**
1. **Turtle risk.** If the walls keep the pad safe and the win condition is only demolition, a team can sit behind walls and build forever. Fixes: tools and explosives must be reachable early (1 crate sledgehammer, cheap C4), the match needs a timer with "higher percent wins", and crates must drop **outside** the walls so building needs trips. I would add a sudden-death crate boost late in the match.
2. **90% is a long grind.** The last 10% is hunting the final pieces. I suggest 90% as the default, tunable, with the percent measured on *connected* volume so collapses count instantly and loose rubble does not. If playtests drag, drop to 70-75%. It is one number.
3. **Fairness vs random maps.** Fully random maps will decide matches. Mirrored or rotated macro terrain plus validation is the cheapest answer and keeps the variety in biome, props and detail.
4. **Online destruction is the riskiest system.** It is not hard to get "mostly right"; it is hard to keep every player seeing the same wall. Plan on host-authoritative structure state with small events and client-side debris. Do not plan on deterministic physics.
5. **AI buddies are a whole feature.** Their value (collect, guard, attack) is high in single player and in 1v1, so I would keep them, but cap them at 4 per team and start with *only* "collect" and "follow".
6. **Body switching** was my worry in draft 1; after Kees's question it is withdrawn (08): it is cheap if the body and its controller are separate things from day one.
7. **Item catalogue sprawl.** "Many things" is a trap for balance. Start with about 12-16 items with three damage numbers each and a one-page balance sheet. Add items as data afterwards.
8. **Slap lock and friendly physics.** Without get-up grace, a slap chain will end matches. With it, a slap is still enough to steal a crate.
9. **Large maps and four-way split screen.** The frame budget is the constraint. I would ship small and medium first and delay large until clipmaps and LOD are in.
10. **The pad as a physical volume** can be exploited by dropping crates on the edge. Use a clear volume and a visible count above the pad.

**Name and legal sense check (not legal advice).** The idea of stacking crates to make things is a game mechanic and is not owned by anyone. The names, characters and art are what we must not reuse. "Chaos Buddies" shares the word "Buddies" with the original title, so if you want zero overlap choose a separate noun for the characters. A remaster of Team Buddies was announced for 2025 according to one source, so the original is not forgotten; a closer name would be confusing.

**What I would not build yet:** juggling, horses, aircraft, modes other than Demolition, rebuilding walls, secret tunnels, buddy building on the pad.

## Open questions for Kees
Questions 1 to 14 from draft 1 are **answered** (see 08). Still open or new:
1. **Item set order.** Which 6 items would you want in the first playable? My guess: slap (free), sledgehammer, pistol, grenade, C4, wagon.
2. **Pad and computer destructibility.** I assumed they take no damage in v1 so a comeback cannot be griefed. OK, or should explosives be able to destroy the pad (you would then lose your build)?
3. **Gold crate.** One per match, announced, gives a unique item or super unit. Which should it be first?
4. **Hanna-Barbera look.** For later: a dedicated cel-shading task in the rendering plan, or leave it until the game is playable?
5. **The 1.5 GB documentary.** It is too large for this session to read. If you want it studied, I can ask the build thread to pull frames and subtitles on the PC, or you can name the time ranges that matter.
6. **Online size.** 16 human players is the end goal. Do you want M5 to prove 2 players first, then 4, then 16?

## Proposed milestones (not in TASKS.md yet)
Order follows risk: first prove the fun on one small map with two local players, then network, then width.

| M | Name | What it proves | Done when | Size |
|---|---|---|---|---|
| M0 | Project and data | `games/chaos_buddies/` with docs, data tables (`items.json`, `crates.json`, `rules.json`, `match.json`), balance sheet script, economy simulation (per item and material, see 09) | the docs load in the editor; the balance script prints the matrix; no code in the engine | S |
| M0.5 | Player ragdoll | Finish the 196 leftover: the player's own body is a powered ragdoll (slap target, throw target, get-up). Ragdoll first (Kees) | a slap and an explosion throw a player body and it gets up; video | M |
| M1 | Grey-box slice | The core loop on a flat small map as **1 v 1 (one team each, solo start)**: two walled bases, centre drop zone with parachuted red crates, carry, pad, computer with 4 items, slap with ragdoll, spawn protection, demolition percent and a win screen. **Body and controller are separate** (human or AI drives a body). Local 2 players | two people can play a full match from start to demolition win; video with the fps counter | L |
| M2 | Damage and economy | Damage matrix as data with 12 items, tiers (red/blue/purple/gold), double carry, wagon, get-up grace, structure meter and "core offline" | each AP/AS/BOTH item behaves as the table says in a test range | M |
| M3 | Generated small maps | Biome recipes (nature first), mirrored terrain, base kit placement, roads, spawn structures, validation and baseline, three biomes | `./khy gen chaos --seed N` makes fair maps; checks pass for 100 seeds; Kees's look-OK | L |
| M4 | Buddies and switching | Units from 2 crates (team max 4), order AI (collect, follow, guard, attack), switch between bodies, super units | buddies collect crates without help; a short test shows no stuck loops | L |
| M5 | Online and four teams | Host-authoritative crate, pad, control and structure state, lobby with team pick, 1 v 1 v 1 v 1 with up to 16 characters; later destruction events; then 4 and 16 human players | two machines play a match; structure meter agrees within one tick; 100 ms lag and 5% loss run | L |
| M6 | Medium maps | Voxel tunnels, secret drops, motorcycle, horse, jeep, vehicle bays, urban and volcano biomes | a medium match with a tunnel run and a vehicle trip | L |
| M7 | Large maps and polish | Trucks, boats, aircraft, more items, juggling, sound sets, perf pass for four-way split, modes | large map at 60+ fps with four local players on the target PC | L |

Suggested first step after the editor work: M0 (and M0.5 in parallel, since it is an engine leftover) plus an economy simulation script, because the numbers in 04 and 05 are guesses and a cheap simulation will catch the worst ones before any code exists.

## Where this needs Kees
- Answers to the open questions above (none block M0).
- A look-OK at M1's video before M2 starts.
