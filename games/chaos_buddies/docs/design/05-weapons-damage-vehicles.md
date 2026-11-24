# 05. Weapons, damage, slaps, vehicles and the demolition measure

## Damage classes (Kees's rule: weapons are made for something)
Every item has **three numbers** and a knockback, not a single "damage":
`damage_person`, `damage_structure`, `damage_vehicle`, plus `impulse` (how hard it throws a body) and `radius` (0 for direct).

Class labels shown on the computer card:
- **AP** anti-person: hurts people, barely scratches walls.
- **AS** anti-structure: hurts walls and vehicles, only throws people.
- **BOTH**: strong enough for either, but pays for it (slow, rare or expensive).

Players have 100 health (goofy party game, short matches). Explosions never one-shot a person; they throw them. The funny part is where they land.

## Matrix (first guess; all tunable in the data table)
Values are relative: person = of 100 health, structure = of "one wall segment = 100", vehicle = of "one jeep = 100".

| Item | Class | Person | Structure | Vehicle | Throw | Cost | Notes |
|---|---|---|---|---|---|---|---|
| Slap (bare hands) | AP | 2-8 | 0 | 0 | high (charge) | 0 | the signature move, see below |
| Bat | AP | 10-15 | 2 | 1 | medium | 1 crate | |
| Stone (thrown) | AP | 8 | 1 | 1 | low | 1 crate | |
| Sledgehammer | BOTH | 15 | 35 per hit | 15 | medium | 1 crate | slow swing: the cheap wall opener |
| Pistol | AP | 12 | 1 | 1 | tiny | 1 crate | |
| SMG | AP | 6 per bullet | 0.5 | 0.5 | tiny | 2 crates | spray |
| Rifle | AP | 25 | 3 | 3 | tiny | 2 crates | |
| Shotgun | AP | 40 at 3 m, falls off | 1 | 1 | medium | 2 crates | |
| .50 cal | BOTH | 100 (one hit) | 12 per bullet | 15 | small | 4 crates (needs blue) | heavy, slow turn, drops speed |
| Grenade | AP | 45 in radius | 6 | 5 | medium | 1 crate | fuse, bounces |
| Bazooka (RPG) | AS | 5 | 70 | 80 | very high | 3 crates (blue) | explosion also throws bodies |
| C4 | AS | 5 | 120 (placed) | 100 | very high | 2 crates | remote or timer, placed on a wall or vehicle |
| Bomb (big) | AS | 5 | 250 radius 6 m | 100 | extreme | 6 crates (purple) | |
| Flame / acid (later) | AP | 6 per second | 3 | 2 | none | | |
| Mine (later) | AP | 30 + throw | 3 | 30 | high | 1 crate | |

Kees's examples hold: C4 = about 5 health and a big throw toward the "other side"; the .50 one-shots a player and still damages a wall; grenades work on people and hardly on buildings; a sledgehammer is good against both.

Design rules for the table:
1. **No item is best at everything.** BOTH items are rare, heavy and pay more crates.
2. **Throw replaces kill.** AS items cannot kill by themselves, but a knocked-up body can land in water, lava, off a cliff or in a wall breach. Falling gives only small damage (1-5) so a throw is a story, not a death.
3. **Friendly fire is on** for physics (you can slap or blow up a teammate) but never for damage by explosives (it throws only). Kees's goofy rule: yes, hit your friends.
4. The matrix is a file (`items.json`); a unit test checks "every item has all three numbers" and a balance sheet script prints the table.

## Slaps and ragdolls
- Hold the action to charge: wind-up about 0 to 1.2 s (tunable). The longer, the stronger. Release to slap; arm swing is animated by the powered body.
- Result: the target becomes a **ragdoll**, thrown along the slap direction with `impulse = base + charge x k`. It lands wherever the physics says, then does the procedural get-up (powered ragdoll reaction and get-up, task 196/196b).
- Damage 2-8 only. The slap's value is: carriers drop crates, people leave a spot, you knock someone off a ledge.
- Costs: the slapper is locked for about 0.4 s recovery, so a slap is a gamble.
- Chain-lock guard: after a ragdoll recovers, the target has about 1.5 s of **get-up grace** (cannot be slapped into a new ragdoll; can still be shot). Without it, slap-lock would ruin matches.
- You cannot slap a protected (spawn protected) player.
- Slaps work on crates too (pushing loose crates away) and on AI buddies.
- Weak slaps (quick tap) are shoves; they help move a crowd out of the gate lane.

## Flying wall stones (Kees 2026-11-24 22:03 and 22:05)
- When C4 or a grenade breaks a wall, the pieces are thrown out from the blast, away from where the charge sat, and they hit each other and the ground. They must not hang in place. A piece that comes to rest is solid: you can't walk through rubble, you climb over it or kick it. Today in Chaos Buddies the stones crack and then stay put, and you can walk through them, which is not acceptable for this game. The engine is fixing it: "rubble at rest is solid" is in bundle bug218-34, and the outward throw plus piece-on-piece hits are coming from the engine thread.
- A stone that hits a person fast knocks them out like a full charged slap. They become a ragdoll, drop what they carry, and get up after the usual get-up time. It takes **no health**. This uses the engine's fast-debris-hit hook once it is in a base; a slow or resting stone only pushes.
- Proof is a filmed run checked frame by frame: a C4 on the outer wall, the stones flying inward, a person in the path knocked down, and then walking into the rubble and being stopped by it.
- **How a wall breaks** (Kees 2026-11-24 22:47, cartoony violence). A sledgehammer takes about 5 hits on one wall part: each hit cracks it more (cracks, chips and dust you can see), and the last hit bursts it, with the pieces flying out away from the hammer the way a brick breaks. C4 is bigger: an explosion effect (flash, smoke, dust) and pieces thrown all over the place. A wall never just crumbles and drops one piece.
- Proof videos show the real thing: a player swinging the sledgehammer 5 times, or throwing and setting off the C4. A scripted blast or a crumble test is not proof.

## Vehicles by map size

| Class | Vehicles | Cost | Notes |
|---|---|---|---|
| Small | none; wagon only | wagon 2 crates | feet is the rule on small maps |
| Medium | motorcycle, horse, jeep | 3-5 crates | motorcycle carries 1 crate, horse 2, jeep 4 + 1 gunner |
| Large | truck, boat (maps with water), light plane or gyrocopter | 6-8 crates | crate capacity 6-8, vehicle bay required |

- Vehicles carry crates visibly (so they are also targets) and can be damaged by AS items (class AS/BOTH hurt vehicles most), destroyed vehicles drop crates and ragdoll the driver.
- Only the owner can drive in the first version (like the wagon); passengers later.
- Horses use the existing animal assets; they are ridden with a simple saddle bone.
- Vehicle count is capped per team (2 on small/medium, 3-4 on large).

## Demolition measurement (details)
- **Baseline:** at map bake, for each team record per-piece volume and material for all pieces tagged `base.structure`. Record the **total** and the **count**.
- **Measure:** every 0.5 s on the host, `remaining = sum(volume of pieces tagged structure that are alive and connected to the foundation by the support graph)`. Debris pieces flagged detached or lying on the ground are excluded.
- **Percent:** `demolished = 1 - remaining/total`. Shown on both teams' HUD gauges.
- **Cheese guards:**
  - Pad, computer, spawn pad and the foundation slab are **not** in the baseline. They are separate from the base and stay usable until the match ends (Kees), so a losing team can come back.
  - Rebuilding walls is not possible in v1 (so percent never goes down). If a rebuild mechanic arrives later, it only counts pieces built from the same kit.
  - Mini-pieces: pieces below a small size count at a lower weight so that a flicker of rubble does not move the gauge.
  - A time limit prevents stalemates; higher percent wins at time up.
- **Why volume, not piece count:** fracture changes piece counts; volume is conserved by cuts.

## Spawn protection and the other safeguards
- 10 s invulnerability on every spawn (02).
- **Get-up grace** after ragdoll.
- **Gate rule:** the enemy cannot enter while the gate is closed; any enemy inside the walls only got there through a breach.
- **Crate theft rule:** a crate carried out of a team's pad area by an enemy belongs to the enemy once it is on the enemy pad. Neutral until then.

## Kees's voice notes 2026-11-24 (noted, not built yet: TASKS 1.33-1.35)

- A slap always beats a gun.
- Sweet-spot release: the target ragdolls and drops what it holds (anyone can take it, crates too).
- A miss: you are pushed sideways and slowed for 0.5 s.
- A slap is a full action; the push follows the swing direction.
- Slide slap and slide-jump slap. An air slap does double damage and ragdolls.
- Bazooka from the BattleRoyale pack.
- Meteor hammer: a circle shows the sweet spot; a throw on target is full strength, otherwise half.
- Morning star: swung like a helicopter overhead, angled in front, swung at full extent. The chain is aimed.
