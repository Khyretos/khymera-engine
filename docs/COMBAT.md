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
