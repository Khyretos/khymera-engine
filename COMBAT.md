# Melee combat

`khy/Combat.h` is game-agnostic melee: timing, stamina, blocking, parries,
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
khy::StrikeTiming t = khy::strikeTiming(anims, clip, rig, { handL, handR }, khy::modelForward(rig));
if (t.found) attack = khy::timeAttack(attack, t.from, t.to, attack.windup + attack.active + attack.recovery);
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

`khy/Moveset.h` sits on top of the rules above and turns presses into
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
- **Weapon style** (`"form": "<name>"`, on `longsword`): the whole body
  follows a style file (`assets/combat/<name>.form.json`): a guard and four
  attacks, both hands on the weapon, aimed with `combat.formAim`, with the
  stance and its passing step. See [WEAPON_FORMS.md](WEAPON_FORMS.md).
- **Sword form** (`"form": "sword"`, on `sword_shield`): the clips keep the
  legs and the body, and the sword arm follows `khy/SwordForm.h` instead
  (Kees 2026-11-26: the clips' guard held the blade inward and every cut
  wound back behind the body first). The guard holds the blade out in
  front, tip at the other's throat; a cut goes chamber, strike (the arm
  out), end on the far side, and winds up from wherever the blade is, so
  `L1` from the right ends where `L2` from the left is cocked. It is a pose
  modifier on the fighter's body (`combat.wield`), the player's too when
  `player.hold` places the sword (`placed = true`); a body that already has
  a pose modifier of its own (a first-person view) keeps its clips.
- **Feints**: `Combatant::feint()` (or `ComboRunner::feint`) takes back a
  swing during the first `feintUntil` of its wind-up for `feintCost`
  stamina; once active it is committed.
- **Parry return**: a parry throws `CombatStats::parryReturn` (1.5,
  Kees's number; 1 to 2) times the swing's momentum back at the attacker
  (`HitEvent::returned`, kg m/s toward the attacker). A move without a
  `momentum` gets weapon mass x tip speed (a 1.5 rad arc of arm + blade
  over the active part). Task 177 feeds it into the arm.
- **Builds** (`khy::Build`): mass, strength and agility. Speed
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
khy::Weapon sword;
khy::loadWeaponFile("assets/combat/sword_shield.combo.json", sword);
khy::ComboRunner combo(sword, khy::Build::light(), khy::Hand::Right);
combo.press(khy::MoveInput::Light, khy::SwingFrom::Left);
combo.update(world.get(hero), dt);   // before world.step(dt)
if (const khy::MoveStart* m = combo.started()) play(m->clip, m->mirror, m->rate);
```

Lua: `combat.*` ([docs/api/lua/combat.yaml](api/lua/combat.yaml)) wraps the
same: `combat.add{weapon, build, hand}`, `combat.press(id, "light", "left")`,
`combat.block(id, on, side)`, `combat.feint`, `combat.step(dt)` (what landed),
`combat.started(id)` (the clip to play), `combat.wield` (a weapon model in a
hand; its blade can be what hits). The starter game's player plays a
swing with `player.strike(clips, {rate, mirror})` on its arms' layer while
the legs keep walking. The dungeon demo's sparring hall
(`KHY_OPTION_SPAR=1`, `=auto` for a fight that plays by itself) uses all of it.

Holding the weapon (task 175b):

- **In the palm, not on the bone.** `combat.wield` without an offset puts
  the handle (`grip` of the way up the model's long side, 0.12 by default)
  in the palm the way `khy::Equipment` measures it on the body's skin, the
  blade out past the thumb (`khy::weaponGrip`). Hung from the wrist bone by
  its origin, the 175 partner's sword stood straight down through the floor
  whenever the arm hung.
- **Never through the floor.** Every frame `khy::liftHeldOffFloor` turns the
  item about its handle just far enough that neither the tip nor the
  pommel is under the fighter's feet (2 cm clearance), keeping its heading:
  a sword at rest or in a fallen fighter's hand lies on the floor, not in
  it. `combat.info(id).weaponLifted` counts the frames it did.
- **Left-handed.** `player.hold(model, {hand = "left"})` carries in the left
  hand; the sparring hall does it for `HAND=left`. While `player.strike`
  plays, the carry's arm IK lets go (it fades out and back in), so the
  swing moves the arm with the weapon in its hand: before, the hand stayed
  up where a torch is carried and the other, empty arm swung.
- **Polytope's weapons.** The five weapon files try Polytope Studio's Low
  Poly Medieval Weapons first (`unity:Low Poly Medieval Weapons/PT_Sword`,
  `PT_Longsword` as the greatsword, `PT_WarHammer`, `PT_Dagger`, `PT_Bow`),
  then the Synty stand-ins. `models.load("unity:<pack>/<name>")` finds a
  model in an unpacked Unity pack (`khy/UnityModelFind.h`); the pack stays
  on your PC (`tools/unity_store/unpack_unitypackage.py`, docs/ASSETS.md).
- **After a knockdown** the sparring partner plays its fall (`Hit_Knockback`
  or `Death01`) while it is down and a get-up (UAL 2's `LayToIdle` or
  `KipUp`; UAL 1 alone: through `Crouch_Idle_Loop`) the moment combat has it
  up again, then walks again. Before, its stance loop never replaced the
  fall, so it sat on the floor for good.
- **The blade touches what it hits.** Each fighter's hurt boxes ride its
  bones (`combat.body`, the duel's fitted capsules) and the blade in the hand
  is the swept capsule. The swing clip is timed so its strike (the weapon hand
  furthest forward while it moves, `anim.strikeAt` / `khy::boneStrikeAt`,
  measured on the hips the arms' layer rides) lands in the middle of the
  active window: `player.strike(..., {hitAt = windup + active / 2})`. The
  fighters stand at the blade's reach (0.35 m + 0.7 x its length). Before,
  the clip's strike came after the window and the bodies stood 1.4 m apart,
  so the blade passed through the body when nothing was tested.
- **One hand, one side.** A one-handed weapon's clip is no longer mirrored to
  swing from the other side (that swung the empty hand while the weapon hand
  did the off hand's part); two hands, dual blades and the bow still mirror.
- **Facing.** UAL's mannequin faces -Z in its file; `models.front(model)` is
  the yaw to add so it faces a heading. The 175 partner had its back to you.

Bodies that react came with task 196 (below, "Hit reactions"). Not yet: blades that slow in what
they cut and limbs that come off (177), stick-direction targeting (184),
enemy AI (185), vital points (186), arrows in flight (187).

## Charged strikes: hold to wind back, let go to hit (khy/ChargedStrike.h)

Hold the button and the arm or tool winds back further the longer it is held;
let go and it strikes with a force that grows with the charge, with a bonus for
letting go inside the sweet spot (Kees 2026-11-28). Chaos Buddies' slap and
Kreative Destruction's hammers share it; each item's numbers are data (its
`charge` block in items.json).

The pose is the strike clip itself held at a time that moves with the charge
(as Unity's Animator normalizedTime or Godot's AnimationPlayer.seek do), then
played on from there at the release.

| Number | Default | What it does |
|---|---|---|
| `max_s` | 1.2 | s of holding to a full charge |
| `wind_back` | 1 | share of the clip's wind-up the pose reaches at a full charge |
| `sweet {from, to}` | 0.78, 1 | the sweet spot, as shares of the charge |
| `sweet_over_s` | 0.25 | held this long at full, the sweet spot is gone |
| `sweet_bonus` | 1.5 | damage times this on a sweet-spot release |
| `force {min, max}` | 0.25, 1 | the hit's force at no charge and at full, shares of the item's own |
| `force_curve` | 1 | the charge to this power (above 1 the last part counts most) |
| `radius {min, max}` | 0.6, 1 | the break's size, the same way |
| `tap_s` | 0.12 | let go sooner: a tap, no wind-up shown |

From Lua:

```lua
local cs = charge.update("p1:slap", dt, input.held("cb_slap"), items.slap.charge)
if cs.charging then player.windup({ "Melee_Hook" }, cs.windBack, { twist = 35 }) end
if cs.released then player.strike({ "Melee_Hook" }); push = 11 * cs.force * (cs.sweet and 1.5 or 1) end
```

`charge.update(key, dt, held [, settings])` returns `{charging, held, charge,
sweet, windBack, released, tap, force, radius, damage}` (released for exactly
one frame); `charge.state(key)` reads it for a meter; `charge.cancel(key)`
drops it (knocked out, the item changed). `player.windup(clips, windBack
[, {twist, mirror, mask, face}])` holds the clip's wind-up that far, the chest
turned `twist x windBack` degrees; `player.strike` with the same clips plays on
from there. A two-handed tool takes the block with `player.charge(block)`
(plus `wind_extra`, `twist_extra`) and `player.chargeTick(dt, held)` each frame.
Tests: tests/test_charged_strike.cpp.

## Targeting: free-flow and lock-on (task 184)

`khy/CombatTargeting.h` is the rule for which enemy a fighter means to hit and how it gets there (the freeflow idea of the Arkham games and the lock-on of the Souls games; our own rule, nothing taken from them). Lua: `combat.pickTarget`, `target`, `lock`, `flick`, `approach` and `swap`.

- **Soft lock**: `combat.pickTarget(id, aim)` with the stick as `aim`. The enemy most in that direction, near, and about to strike (winding up or striking counts) wins; the enemy already chosen has a small bonus so the choice does not flicker; an enemy outside the cone round the stick (70 degrees each way) is not chosen, so the stick never turns the fighter on someone behind. No stick: the chosen one stays, else the nearest in front.
- **Hard lock**: `combat.lock(id)` toggles; on takes the enemy in front. It stays on that enemy until it dies or is further than 14 m, then lets go. `combat.flick(id, aim)` moves it to the next enemy the stick flicks toward, seen from the locked one, so it walks along a line of enemies.
- **Step to the enemy**: `combat.approach(id, dt)` says how to turn and step this frame: at most 720 degrees a second and 7 m/s (a sprint), and only to an enemy within 4 m (reach); farther away it is only faced. It stops 1.2 m short and never overshoots. The game moves its own body by the result.
- **Dodge-cancel**: a dodge may start in the recovery of a swing that is over (`CombatStats::dodgeCancel`), and a swing may start once 60% of the dodge has passed (`dodgeChainAt`). A wind-up and an active swing stay committed.
- **Weapon swap mid-combo**: `combat.swap(id, weapon)` while idle, in a swing's recovery or at the end of a dodge; the next press starts the new weapon's combo.

Every number is the fighter's own and can be given in the opts of `pickTarget` and `lock` (reach, cone, stepSpeed, turnRate, stopDistance, lockRange, stickiness); step speed is capped at 12 m/s, so no setting makes a teleport.

## Enemy AI (task 185)

`combat.brain(id, personality)` gives a fighter a mind; `combat.think(id, dt)` runs it each frame and does what it decides.
The mind is a state machine over what it senses: patrol, then alert when it sees (inside `sightCone`, within `sightRange`) or
hears (`hearRange`, any side) its target, approach, circle at `circleRadius` while it waits for an attack token, attack,
guard or dodge a swing it has read, wounded, flee, cower. It returns where to walk and which way to face; the game moves
the body and plays the animation (the same split as `combat.approach`).

- **Attack tokens.** Only `combat.tokens(team)` fighters of a team (default 2) swing at once; the rest circle. A token is
  returned when the swing is over, the fighter flees or it dies.
- **Reading a swing.** When its target winds up, the enemy needs `reaction` seconds to read it. It then dodges
  (`dodgeChance`) or guards. `accuracy` is how often it guards the right side; `parryChance` makes the guard go up late for a
  parry. A slow or inaccurate mind is an easy enemy: `reaction` and `accuracy` are the difficulty.
- **Heart.** Morale falls with health lost (`woundMorale`) and with a nearby ally dying (`allyDeathMorale`), and comes back
  by `moraleRecovery` up to `courage`. Below `woundedHealth` it holds its wound once (`wounded` is true on that frame: play
  the scream); below `fleeMorale` it runs, cowers `cowerTime` seconds out of sight, and comes back once it has recovered.
- **Same seed, same choices.** Pass `seed` to replay a fight.

Credit: the attack-token idea of crowd combat games (idea only); the state machine is our own. Code: `khy/EnemyBrain.h`.

## Where it lands

A fighter with hurt boxes ([HITBOXES.md](HITBOXES.md)) takes a hit on
the box it touched: `HitEvent::zone` and `part`, the zone's damage and
poise scale, and a breakable part's health (`setParts`, `partBroken`).
`AttackDesc::zones` limits an attack to some zones.

## Strike surfaces (task 196)

Every weapon says what part of it strikes: its combo table's `"strike"`
(`kind` edge, face or point; `from`/`to` the share of the length that
strikes; `sides` 1 or 2; `wrongScale`, what a hit with the wrong side
does, 0.4 for the flat of a sword; `aimDegrees`, `thrustTilt`). Blunt
weapons default to their face. While a swing is active the held weapon
rolls about its length (at most `aimDegrees`, 900 degrees a second) so
the surface leads into the target, and a thrust tilts its point at the
nearest hurt box. Which way the edges lie comes from the weapon's own
mesh (`khy::strikeWideAxis`: the striking part's cross-section; under
1.6 to 1 it is round and nothing is aimed). A hit led by the wrong side
scales the damage and poise (`Combatant::setStrikeScale`, the event's
`strikeScale`). The blade is also held out of other fighters' hurt
boxes (shrunk 3 cm, so a cut sinks in a little and never passes
through). In Lua: `combat.info(id).surface`, `.aimed`, `.wrongSide`;
a weapon `player.hold` places takes the turn with
`player.holdAdjust(combat.heldAdjust(id))`. A fighter that is down
(knocked down, dead, getting up) holds its weapon loosely: it eases
down to lie on the floor beside the body, pointing away from it, never
stood on its point (`khy::layHeldOnFloor`, `combat.info(id).weaponLaid`).

## Hit reactions (task 196)

`khy/PoweredRagdoll.h` (Lua `ragdoll.*`, docs/api/lua/ragdoll.yaml): a
powered ragdoll with a balance controller. A hit's push (m/s at the
struck part) against what the body takes now (`absorb` x balance +
`braceAbsorb` x brace) decides:

| Push | Reaction |
|---|---|
| under `flinchShare` of it | flinch: only the struck part gives (a thigh hit moves the thigh) |
| under it | stagger: the legs step toward the capture point (an upper-body hit makes the legs step) |
| past it, or knocked down | fall: limp with muscle tone, flung with `fallFling` of the excess |
| braced and taken | braced: the torso leans into the hit, the feet slide back a little |

Muscle tone (after Kees's video "Improving ragdolls forever",
youtu.be/yY6vck8SuCY): a limp joint keeps `tone` of its muscle toward
its rest, knees about 12 and elbows about 15 degrees bent, fingers
curled. A body that has lain still `riseDelay` seconds gets up
procedurally (no clip): its targets ease from where it lies to the
stance at the pelvis's place, face up toward its feet, face down toward
its head, the muscles coming back from tone and the pelvis and chest
lifted, then the skin blends back to the clip. Tuning:
`assets/ragdoll/humanoid.ragdoll.json` (commented), a game's own
`ragdoll/<name>.ragdoll.json` first, `ragdoll.setJoint`, and the
editor's Ragdolls view (View > Ragdolls), which saves the game's file.
The dungeon demo's sparring partner uses all of it.

Every reaction has a time (task 196b; the 196 PC run had the partner
leaning back about 40 degrees, stiff, for seconds, so the next swings
passed over it): a flinch or a braced block is back with its clip
within `reactSeconds` (0.5), a stagger within `staggerSeconds` (1.1),
its steps included. Meanwhile the struck joints' muscle dips and comes
back, the pelvis is held and, after the first give, the chest is pulled
back toward the clip (`recover`), and the body turns back toward its
attacker at `turnRate` (240 degrees a second). A hit on the body (not a
limb) steps back once, the other foot planted. When the time is up the
clip has it again unless it leans past `fallTilt`: then it falls. A
fall is never silent: `ragdoll.info(body).fallCause` says why (hit,
knocked down, leaned too far, legs gave, lost its balance, went limp)
and the spar logs `the partner: fall (<why>)`. The editor's Ragdolls
view has Knock down, Light hit and Heavy hit buttons to try a tuning
without a fight (a knockdown builds the ragdoll anew, so a changed rest
bend or limit shows on the floor).

Bodies react to each other (task 176, khy/RagdollBumps.h): a ragdoll
knocked or flung into another body passes the blow on. Each frame the
moving ragdolls' parts are checked against the bodies within 3 m (their
ragdoll parts, or a standing capsule for a body the animation still
has); a part that touches one while closing in faster than 1.5 m/s
lands a hit on it with half that speed (at most 8 m/s), along the way
the part moved, and the struck body's own rules decide: flinch, stagger
or fall. One bump a body every 0.35 s, not one a frame while they
touch. The `RagdollBump(body, by, r)` hook says so (`r.reaction`,
`r.part`, `r.push`) for damage and sound; `ragdoll.add(body, {bump =
false})` keeps a body out of it; `KHY_RAGDOLL_BUMPS=1` logs each.

## Vital points and wounds (task 186)

A hit can do more than take health. `khy/Wounds.h` keeps, per fighter, which parts are cut off and what each part took;
`Combatant::setParts` reads the parts and every clean hit goes through it.

- **How the weapon meets flesh.** `AttackDesc::cut` is `Blunt` (fists, kicks, hammers: they only hurt), `Edge` (a sword's
  cut) or `Point` (a thrust). A wielded weapon in Lua sets it every step from what leads (task 196): its edge, its point in
  a thrust, or blunt when a blade lands flat. Combo files may say `"cut": "edge"` per move or in `defaults`.
- **Vital points.** A capsule with `vital` (the head and the neck) dies at once from a `Point`: a thrust into the neck or
  the head kills whatever health is left (`HitEvent::vital`). Zone scales (a head hit hurts 1.5x) still apply to every hit.
- **Cut off.** A capsule with `severHealth` comes off once edged hits have taken that much from it, with every part
  further out on the same limb (an upper arm takes the forearm and the hand). Cut-off parts are no longer hit.
  `HitEvent::severed`, `part` and `limb` say what; `Combatant::wounds()` lists them.
  - The neck cut through takes the head: dead (`vital`).
  - The weapon arm (`CombatStats::leftHanded` picks which) drops the weapon (`dropsWeapon`); the fighter cannot attack
    again. Either arm puts it in pain for `painTime` (2.5 s; `pain`), through super armour too: scream, hold the stump.
  - A leg: down (`Knockdown`) and it never stands again: `State::Crawling` (`crawls`). A crawler can still be hit.
- **Holds the wound.** `Combatant::holdsWound()` is true below `holdWoundBelow` (half) of its health while it stands, and
  `woundPart()` is the part that took the most: put the hand there (the devlog's case).
- **Enemy AI.** A limb cut off makes the mind scream and hold the stump at once (`wounded`) and costs `maimMorale` heart;
  without its weapon it flees and does not come back; without a leg it crawls away (`crawl`, `crawlSpeed`).

`applyWoundDefaults(set)` gives a person's capsules (by name, `limbOf`: neck, upper arm, forearm, hand, thigh, calf, foot,
left and right) their sever health (neck 45, upper arm 40, forearm 30, hand 20, thigh 60, calf 45, foot 30) and makes the
head and the neck vital. In Lua: `combat.body(id, body, {wounds = true})`; the hit events carry `part`, `cut`, `vital`,
`severed`, `limb`, `dropsWeapon`, `pain` and `crawls`, and `combat.info` `armed`, `crawling`, `holdsWound`, `woundPart`,
`limbsOff` and `partsOff`. Without `wounds` (and with blunt attacks) nothing changes.

## Blade resistance, the force back, cuts drawn, bleeding (task 177)

- **Blade resistance.** An edged attack with `AttackDesc::bladeMass` (movesets give their weapon's `mass`; combo files may
  say `"bladeMass"`) carries `momentum^2 / (2 bladeMass)` x the strike scale of energy (J). The part it meets takes its
  `BoneCapsule::cutResistance` out of it: a blade that carries more cuts all the way through at once (a part that can
  come off does, whatever its `severHealth` has left; `HitEvent::cutThrough`) and goes on; one that carries less **stops
  in it** (`stuck`): the swing ends there, the attacker is held `recoilStun` pulling it out, and a sweep hits no one
  else. `energy` and `absorbed` say how much. `applyWoundDefaults` gives every part a resistance (J): hand 110, forearm
  200, neck 260, upper arm 280, calf 340, thigh 480, head 600, body 700. A one-handed sword's clean cut carries about
  150-250 J: a hand or a forearm in one blow, the body and the skull stop it.
- **The force back on the arm.** `HitEvent::returned` (a parry: `parryReturn` x the swing's momentum) and
  `HitEvent::bladeBack` (the momentum the body took out of a blade) point back at the attacker: give them to its
  ragdoll's arm (`ragdoll.hit(body, e.point, e.returned / armKg)`, the dungeon sparring does) and the arm flies back
  through the powered ragdoll. Hit stop was already there (`AttackDesc::hitStop`).
- **Bleeding.** Every limb cut off costs `CombatStats::bleed` (1) health a second. A fighter that bleeds out dies with a
  `Killed` event of its own: `bled`, `attack` "bleeding", the attacker the one who cut last.
- **The cut drawn.** `ModelModule::setBoneCut(instance, bones)` (Lua `models.cutBones`) draws each bone with its branch
  shrunk to its joint just before skinning (after clips, pose modifiers and ragdolls), so the skin closes into the
  stump; `setBoneKeep` (`models.keepBones`) draws only one branch, for the loose piece as a second copy of the body
  (`khy/BoneCut.h`). `combat.body(id, body, {wounds = true})` cuts the body itself when a limb comes off (the hit event's
  `cutBone` names the bone; `{drawCuts = false}` leaves it to the game) and `combat.reset` puts the limbs back.

## Around it

- Animation: pick the clip from `Combatant::state()` and `currentAttack()`;
  time the clip to `windup + active + recovery`.
- Knockdowns: `khy/Ragdoll.h` (`IRagdollPhysics`), blended back with
  `blendPoses` on the stand-up; `khy/ProceduralAnim.h` for flinches.
- AI: the engine AI core ([AI.md](AI.md)) decides tactics and when to
  throw (its Attack events); the game maps that to `attack()`.

## Crowds of modular characters

- **`khy/Sidekick.h`** loads Synty SIDEKICK characters: `readSidekickCharacter`
  reads a `.sk` part list (YAML), `loadSidekickCharacter` merges the part
  meshes onto one skeleton (`mergeSkinnedModels`, bones unified by name),
  applies the character's colour map and joins meshes by material.
- **`khy/MeshLod.h`** (meshoptimizer): `weldModel` and
  `simplifyModel(model, ratio, options)`. A Sidekick goblin goes from 18k
  to 2.7k triangles at ratio 0.15 with `acrossSeams` and `prune`, which is
  what makes a horde affordable with CPU skinning.
