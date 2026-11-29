# 06. Engine mapping and gaps

Status notes come from TASKS.md and project memory as of 2026-11-21. "Exists" means merged; I have not read the code in this thread, so every row below should be checked by the build thread before the milestone starts.

## Feature to system

| Feature | Existing engine system | Gap (what is missing) |
|---|---|---|
| Procedural map, biomes | World generator command (`./khy gen`, task 170: dungeon, WFC kit, city generators), procedural worlds plan (163: heightfield, sparse voxel field, meshers, kits), voxels demo (164), worlds tour (165) | Biome recipes (urban, volcano, nature); mirrored/rotated macro terrain (fairness pass); base-site stamping; road graph over terrain; spawn-structure kits; tunnel carver; validation stage; structure baseline output |
| Procedural buildings in the urban map | Procedural buildings and town builder (156a, crowd town) | Make all of it destructible with a support graph; budget per quadrant |
| Tunnels, mountains, verticality | Voxel field, Marching Cubes/Transvoxel plan (163 P1-P2, dig/fill/tunnel already planned) | Dig/tunnel tools in play, collision and nav through voxel tunnels, streaming at large map size |
| Base (walls, gate, towers) | Blueprint model (158-9 `khy/Blueprint.h`), editor World Blueprint (174), destruction supports (StressSolver, steel frames) | A base kit asset; team-ownership tag per piece; gate that opens for a team |
| Destruction: walls, chunks, breach | Destruction demo (132 done; 144 real fracture done; phase 4: crumble, C4, .50, grenade breaches), RigidBreakables, melt, support collapse | `base.structure` tag, volume baseline and live "remaining" meter; fragment cap (task 1.12) enforced for 4-split-screen; deterministic or event-based replication |
| Weapons and bullets | Shared guns and bullet damage in demos (166), combat core (175: combos, block, parry), Polytope weapons (202, in part) | The damage table with three numbers + impulse; class icons; guns are mostly one-damage today (need AP/AS split); sledgehammer swing against walls |
| Slaps, ragdolls, get-up | Powered ragdoll (`khy/PoweredRagdoll.h`, 196: hit reactions, balance, limp, get-up, `ragdoll.hit`); 196b leftovers | Charged slap (a new action), impulse API tuned for slaps, get-up grace, friendly physics hits, **the player's own body is not a ragdoll yet (196 open item)** |
| Carry crates, throw, juggle | Interaction system (208, proximity prompts, outline), carry/crawl animation (122e done in part), item pickups (khy_demo) | Crate rigid body with carry slots; arm IK holding a box; speed modifiers; throw; juggling (last) |
| Build pad + computer | In-world buttons and RmlUi (166 buttons in the world), interaction prompt (208), editor UI | Pad volume sensor, tier sum, order data table, in-world menu, spawn-from-crate animation |
| Crate drops with parachute | Particles, cloth/PBD for parachutes (cloth demo), rigid world | Drop director (zone, cap, timer, tier weights), parachute prop, announce for gold |
| Units (AI buddies) | Crowd agents (crowd demo), navigation in the dungeon fighters (spar AI, 175) | **Order AI** (collect, guard, attack, follow), crate fetching, pad delivery. This is the biggest AI gap. |
| Wagon | Jolt rigid bodies and constraints, physics demo | Cart controller, owner-only lock, tip-over feel |
| Vehicles | Stunt car in the destruction demo, flying demo, car deform plan (200 TODO), Unity horse (tears in 137g, at the bottom) | Driving controller, motorcycle, jeep, truck, boat, light plane, horse mount, enter/exit and crate bays, vehicle damage by class |
| Local play | 2-player split screen in the dungeon (179, 314 fps at 1440p) | 3-4 way split, per-player UI and camera |
| Online play | Online co-op (181: seed sync, host authority, ragdolls from confirmed hits, rollback, g13 server; 3-player run still open) | Crate/pad sync, structure events (task 142 multiplayer destructible walls), vehicles, lobby with team choice |
| Map and rule validation | Dependency graph core and validator (211, merged 2026-11-21), dependencies window (214) | Graph model of reachability and fairness, a "chaos_buddies" ruleset |
| Game process notation | Task 209 (vision, TODO) | Use it later to describe the match flow, not before |
| Sounds, assets | Real sound library (145), Synty packs, Unity packs | Item sound set, crate and parachute sounds, a character set that reads as team colour |
| Editor and project layout | Editor round work (158), project layout in progress | `games/chaos_buddies/` folder with this docs folder, MD viewer/editor in the editor (Kees's wish), per-game data tables |
| Performance | PF budget rules (60+ fps) | A match-level perf budget for 4 players, crates, ragdolls, walls |

## The biggest gaps, ordered by risk
1. **Player ragdoll** (the 196 leftover; Kees: ragdoll first, destruction is refined later). The slap and every throw depend on it.
2. **Order AI for buddies** (new work, large). It also drives the body a player switches away from.
3. **Destruction replication online** (events vs state; the hardest netcode part).
4. **Vehicle controller family** (several types; deform comes later).
5. **Fairness and validation for generated maps** (mostly new code, but small).
6. **Fragment budgets with 4 views** (a perf matter, not a feature).

## What we can reuse almost as is
- Seeds and the `gen` command, the blueprint model, the support graph, C4/.50/grenade breaches, the powered ragdoll, interaction prompts, split screen, online co-op base, dependency checker, real sounds.

## Added 2026-11-21 (Kees's answers)
- **Materials:** one engine material table (task 220) drives wood/brick/steel/adamantium; see 09. Gap: the table and a way for the base kit to reference materials by name.
- **Match settings:** a `match.json` read by the game and edited in the editor and lobby.
- **Body and controller are separate.** A character body can be driven by a human, a network peer or the order AI. This is a small architectural rule that makes switching and online play cheap; it belongs in the M1 design.
- **Camera modes** (close, mid, far, ADS over the shoulder): the engine's third-person controller/camera must offer these three distances plus aim zoom; check what exists first.
- **Characters:** start with the mannequin and Synty characters. No customisation yet; cel-shaded Hanna-Barbera look is a later goal (not a gap for M1).
- **Destruction stays as it is** for the first milestones; only the baseline/percent meter is added.
