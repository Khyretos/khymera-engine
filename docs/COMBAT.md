# Melee combat

`kke/Combat.h` is game-agnostic melee: timing, stamina, blocking, parries,
poise and knockdowns. It knows nothing about input, animation or AI; a game
tells each fighter what to do and reads back what happened.

Used by [games/duel](../games/duel/README.md) (one on one) and the goblin
horde demo (one against many, sweeping attacks).

## Pieces

- **`AttackDesc`**: one attack. `windup` → `active` → `recovery` seconds,
  `damage`, `staminaCost`, `poiseDamage`, reach (`reach`, `height`,
  `radius` of the strike point), `knockback`, `hitStun`, `blockStun`,
  `chip` (damage through a block), `guardDamage` (stamina taken from a
  blocker), `unblockable`, `sweep` (hits everyone in reach, not just the
  first), `hitStop` (both fighters hold still that long on a hit, half on
  a block; 0 in the presets). Presets: `light()` (a jab), `heavy()` (slow, sweeps, knocks
  down), `kick()` (breaks guards).
- **`CombatStats`**: a body. Health, stamina and its regeneration (slower
  while blocking), poise and its regeneration, block angle, parry window,
  stun lengths, dodge time and cost, knockdown time, capsule size.
  Presets: `fighter()`, `grunt()` (a small, fragile crowd enemy).
- **`Combatant`**: the state machine. Idle → Windup → Active → Recovery,
  plus Stunned, Dodging, Knockdown and Dead. `attack(desc)`,
  `setBlocking`, `dodge`, `getUp`, `heal`, `canAct`, `windupLeft` (what an AI
  reads to react), the bars and their fractions.
- **`CombatWorld`**: all combatants in teams. `add(team, stats)`,
  `step(dt)` resolves every active strike against capsules (a uniform grid,
  so hundreds of grunts cost little) and returns `HitEvent`s: Hit, Blocked,
  GuardBroke, Parried, Knockdown, Killed, with the damage, the point, the
  push and how high on the body it landed (for hit reactions).
- **Hitboxes** ([HITBOXES.md](HITBOXES.md)): give fighters hurt boxes on
  their bones (`setHurtBoxes`) and attackers their fists or blades
  (`setStrikeVolumes`), and strikes are swept against the body parts
  they cross; each `HitEvent` then says which part (`zone`, `part`).

## Rules in one paragraph

A block facing the attack (within `blockAngle`) takes `chip` damage and
costs stamina (`guardDamage`); out of stamina, the guard breaks and the
blocker is stunned. A block raised within `parryWindow` of the hit parries
it: no damage, and the attacker is stunned. Every hit costs poise; at zero
the target is knocked down (`knockdownTime`, then `getUp`). A dodge is
brief invulnerability that costs stamina. Nothing can act while stunned,
knocked down or dead.

## Hit stop

A hit that freezes both fighters for a few frames reads as landing; it is
much of why Souls and Monster Hunter blows feel heavy. Set
`AttackDesc::hitStop` (about 0.05 s for a jab, 0.15 s for a heavy blow,
more for a monster's slam). Each `HitEvent` carries it, and
`Combatant::held()` is true while it lasts: hold the animation (pass 0 as
the animator's dt), stop the footwork, jolt the camera. No timer runs
while held, so every move keeps its full length. `hold(seconds)` holds a
fighter for any other reason.

## Timing from the animation, and windows

An attack's wind-up, active and recovery are seconds in `AttackDesc`. To
make the hit land when the animation does, find where the clip strikes
and move the active window there:

```cpp
kke::StrikeTiming t = kke::strikeTiming(anims, clip, rig, { handL, handR }, kke::modelForward(rig));
if (t.found) attack = kke::timeAttack(attack, t.from, t.to, attack.windup + attack.active + attack.recovery);
```

`strikeTiming` samples the clip and finds where the striking bone is
furthest out (the last fifth of its travel and back); `timeAttack` keeps
the move's length and puts the active part there.

`AttackDesc::windows` add stretches with their own rule, in seconds from
the attack's start:

- `SuperArmor`: hits still hurt and wear poise down, but don't stun or
  knock down (a greatsword's wind-up, a monster's charge). The HitEvent
  says `armored`.
- `Invulnerable`: no attack lands (a roll's frames, a grab).
- `Cancel`: `attack()` may start the next attack before this one ends
  (combos). `canAttack()` says whether it would.

## Movesets: weapons, combos, directions, builds (task 175)

`kke/Moveset.h` sits on top of the rules above and turns presses into
moves. Kees's direction: **weight means intention, not slowness**. Every
move has a wind-up (clear anticipation, you can still take it back), an
active part (committed) and a recovery that is short when you chain the
next move. Movement stays free outside the active part.

- **Weapons** are data: `assets/combat/<name>.combo.json` (or a game's own
  `combat/` folder). Five ship: `sword_shield`, `greatsword`, `hammer`
  (blunt), `dual_blades`, `bow`. A file has the weapon (grip, shield,
  length, mass, parry window, block angle, model candidates) and its
  moves. Each move: `id`, `input` (light/heavy), `clip` (names to try,
  `"Sword_Regular_A|Sword_Attack"`), `from` (the sides it can swing from;
  the first is the clip's own), `opener`, `next` (what it chains into, in
  order), `chainFrom` (from this fraction of the move the next may start),
  `rate`, the attack's numbers (`windup`, `active`, `recovery`, `damage`,
  `stamina`, `poise`, `knockback`, `hitStun`, `hitStop`, `superArmor`
  `[from, to]`, `sweep`, `feintUntil`, `feintCost`, `momentum`) and for a
  bow `shotSpeed`. `defaults` holds what every move shares. Loading checks
  the table (links to moves that don't exist, no light or heavy opener).
- **Combos**: light x3 (`L1 L2 L3`) and heavy x2 (`H1 H2`), and mixes:
  `L1 L2` then heavy is the finisher `H2_from_L`, `H1` then light goes on
  with `L2`. A press waits 0.3 s (`ComboRunner::buffer`) for the chain
  window, so mashing chains cleanly; standing still for `grace` (0.2 s)
  after a move ends starts over.
- **Directions** (the For Honor / Chivalry 2 idea, not their moves): a press
  says where the swing starts, as the attacker sees it: left, right, top
  (overhead) or thrust. A swing from the attacker's right arrives on the
  target's left. With `CombatStats::directionalGuard` a block only holds a
  swing that arrives on the side the guard is held to
  (`Combatant::setGuard`); a thrust is blocked by any side. The event
  says `wrongGuard` when the guard was up on the other side. Combos read
  the direction too: a move lists the sides it allows, so `L3` of the
  sword is an overhead or a sweep, never a thrust.
- **Handedness**: `Hand::Left` mirrors every side and every clip.
- **Feints**: `Combatant::feint()` (or `ComboRunner::feint`) takes back a
  swing during the first `feintUntil` of its wind-up for `feintCost`
  stamina; once active it is committed.
- **Parry return**: a parry throws `CombatStats::parryReturn` (1.5,
  Kees's number; 1 to 2) times the swing's momentum back at the attacker
  (`HitEvent::returned`, kg m/s toward the attacker). A move without a
  `momentum` gets weapon mass x tip speed (a 1.5 rad arc of arm + blade
  over the active part). Task 177 feeds it into the arm.
- **Builds** (`kke::Build`): mass, strength and agility. Speed
  (agility x (75 / mass)^0.3) shortens wind-ups and recoveries (the active
  part only by its square root, so a quick hit still reads); power
  (strength x (mass / 75)^0.3) scales damage, poise damage, knockback and
  momentum; mass scales poise and how far a blow moves you
  (`CombatStats::mass`). `Build::light()` 60 kg is about 1.18x as fast
  and hits at about 0.8x; `Build::heavy()` 95 kg is about 0.86x as fast
  and hits at about 1.4x.
- **Bow**: the wind-up is the draw; `ComboRunner::shot()` gives the arrow's
  speed the step it lets go (task 187 flies it).

```cpp
kke::Weapon sword;
kke::loadWeaponFile("assets/combat/sword_shield.combo.json", sword);
kke::ComboRunner combo(sword, kke::Build::light(), kke::Hand::Right);
combo.press(kke::MoveInput::Light, kke::SwingFrom::Left);
combo.update(world.get(hero), dt);   // before world.step(dt)
if (const kke::MoveStart* m = combo.started()) play(m->clip, m->mirror, m->rate);
```

Lua: `combat.*` ([docs/api/lua/combat.yaml](api/lua/combat.yaml)) wraps the
same: `combat.add{weapon, build, hand}`, `combat.press(id, "light", "left")`,
`combat.block(id, on, side)`, `combat.feint`, `combat.step(dt)` (what landed),
`combat.started(id)` (the clip to play), `combat.wield` (a weapon model on a
hand bone; its blade can be what hits). The starter game's player plays a
swing with `player.strike(clips, {rate, mirror})` on its arms' layer while
the legs keep walking. The dungeon demo's sparring hall
(`KKE_OPTION_SPAR=1`, `=auto` for a fight that plays by itself) uses all of it.

Not yet: bodies that react (active ragdoll, 176), blades that slow in what
they cut and limbs that come off (177), stick-direction targeting (184),
enemy AI (185), vital points (186), arrows in flight (187).

## Where it lands

A fighter with hurt boxes ([HITBOXES.md](HITBOXES.md)) takes a hit on
the box it touched: `HitEvent::zone` and `part`, the zone's damage and
poise scale, and a breakable part's health (`setParts`, `partBroken`).
`AttackDesc::zones` limits an attack to some zones.

## Around it

- Animation: pick the clip from `Combatant::state()` and `currentAttack()`;
  time the clip to `windup + active + recovery`.
- Knockdowns: `kke/Ragdoll.h` (`IRagdollPhysics`), blended back with
  `blendPoses` on the stand-up; `kke/ProceduralAnim.h` for flinches.
- AI: the engine AI core ([AI.md](AI.md)) decides tactics and when to
  throw (its Attack events); the game maps that to `attack()`.

## Crowds of modular characters

- **`kke/Sidekick.h`** loads Synty SIDEKICK characters: `readSidekickCharacter`
  reads a `.sk` part list (YAML), `loadSidekickCharacter` merges the part
  meshes onto one skeleton (`mergeSkinnedModels`, bones unified by name),
  applies the character's colour map and joins meshes by material.
- **`kke/MeshLod.h`** (meshoptimizer): `weldModel` and
  `simplifyModel(model, ratio, options)`. A Sidekick goblin goes from 18k
  to 2.7k triangles at ratio 0.15 with `acrossSeams` and `prune`, which is
  what makes a horde affordable with CPU skinning.
