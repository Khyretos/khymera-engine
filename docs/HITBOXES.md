# Hitboxes

Melee that feels like Dark Souls or Monster Hunter needs hits that land
where they look like they land: the sword on the arm it crossed, the
head when the head was hit, the tail when the tail was cut. This page is
how khymera-engine does that. The code is `khy/Hitboxes.h` (the shapes and
the maths), `khy/Combat.h` (the rules that use them) and
`khy/HitboxView.h` (seeing them).

## The pieces

**Hurt boxes** are capsules that ride a skeleton's bones. You make them
once per model and place them from the pose every step:

```cpp
// Once: from any pose, e.g. the first animated one (model space).
std::vector<glm::mat4> pose = models.boneWorld(instance);
khy::RagdollDesc rd = khy::buildHumanoidRagdoll(rig, pose);   // or buildQuadrupedRagdoll
khy::HitboxSet set = khy::hitboxesFromRagdoll(rig, pose, rd);

// Every step, after the animation:
std::vector<khy::HurtBox> hurt;
khy::placeHitboxes(set, models.transform(instance), models.boneWorld(instance), hurt);
combat.get(fighter).setHurtBoxes(hurt);
```

A person gets 11 capsules (pelvis, torso, head, upper and lower arms,
thighs, calves), a four-legged animal 12 plus one per tail bone. Each
has a zone: head, arm, leg, tail or body. `HitboxSet` is plain data, so a
game can change a radius, add a capsule (a horn, a shield) or mark one
`BodyZone::Weak`.

**Strike volumes** are capsules too: a fist, a knee, a foot, a blade
from hilt to tip. Make them once, place them every step, in every state:

```cpp
khy::StrikeVolume fist = khy::limbEndVolume(rig, pose, "fist_l", "lowerarm_l", "Hand_L", 0.05f);
...
combat.get(fighter).setStrikeVolumes({ khy::placeStrike(fist, instanceTransform, models.boneWorld(instance)) });
```

When a new attack starts with different volumes, call
`clearStrikeVolumes()` first, so the sweep doesn't run from the old
volume to the new one.

**Sweeps.** While an attack is active, each volume is tested from where
it was last step to where it is now, at enough points that neither end
moves further than the two radii between tests (`khy::sweepSteps`, up to
16). A swing that skips over an arm between two steps still hits it.
Measured with a 1.4 m blade at 60 steps a second: one test per step
missed 17 to 65% of the hits on an 8 cm arm at real swing speeds; the
sweep misses none.

**What a hit tells you.** `HitEvent::zone` and `HitEvent::part` say which
box it landed on; `point` is where. A single-target attack hits whoever
its sweep touches first, not whoever stands nearest.

Without hurt boxes a fighter is the old upright capsule
(`CombatStats::radius`, `height`), and without strike volumes an attack
is the old sphere in front (`AttackDesc::reach`, `height`, `radius`), so
games that don't use skeletons work as before.

## Zones, parts that break, and what an attack can reach

Each capsule has a zone, and a zone can scale what a clean hit does:
`BoneCapsule::damageScale` and `poiseScale`, carried onto the placed
`HurtBox`. `khy::applyZoneScales(set)` sets them from the zone with a
Monster Hunter-ish start (head 1.5x damage and poise, weak spots 2x
damage, limbs 0.8x); pass your own `ZoneScales` for another game. A
block takes the chip damage unscaled.

A part can break. Give its capsule a `breakHealth` and hand the set to
the fighter once:

```cpp
set.capsules[set.find("tail_2")].breakHealth = 60.0f;
combat.get(beast).setParts(set);
// in the hit handler:
if (e.partBroken) { set.capsules[e.part].off = true; /* drop the tail */ }
```

Every clean hit on the part takes its (scaled) damage from that part
too; when it runs out the `HitEvent` says `partBroken`, once. A capsule
that's `off` isn't placed any more, and the others keep their numbers.
`reset()` grows the parts back for a new round.

`AttackDesc::zones` says which zones an attack can land on, as bits of
`khy::zoneBit(zone)` (all by default): a low sweep only the legs, a grab
only the body. Boxes of other zones let the strike pass through to the
one behind.

`stunScale` shortens or lengthens the hit stun the same way.

In the duel the head takes 1.3x damage and 1.5x poise. A punch on the
arms met the raised guard and counts as a partial block: 0.35x damage
and poise, 0.4x stun. The tally says where punches landed.

## Blades that bounce off walls

An attack with `AttackDesc::wallRecoil` stops where its strike volumes
first touch the level. Give the world a check once:

```cpp
combat.setWorldCheck([&](const khy::Capsule& from, const khy::Capsule& to) {
    khy::CombatWorld::WallTouch t;
    auto h = rigid.sweepCapsule(from.a, from.b, to.a, to.b, to.radius, khy::sweepSteps(from, to, 0.05f),
                                [](auto, khy::RigidWorld::Motion m) { return m == khy::RigidWorld::Motion::Static; });
    t.hit = h.hit; t.when = h.when; t.point = h.point; t.normal = h.normal;
    return t;
});
```

`RigidWorld::sweepCapsule` tests a turning capsule against Jolt's bodies
at enough poses along the step that a thin wall can't slip between two.
A fighter the blade would reach after the wall isn't hit; the attacker
is stunned `recoilStun` seconds (with the attack's hit stop), and
`CombatWorld::recoilsLastStep()` says where, for sparks and a clang. In
the duel a hook or a kick thrown into the ropes bounces off them.

## When it lands

A sweep only matters while the attack is active, so the active window
should be when the animation's limb is out. `khy::strikeTiming` finds
that in the clip and `khy::timeAttack` moves the window there
([COMBAT.md](COMBAT.md), "Timing from the animation"). The duel does
this for every strike and logs where each one lands.

## Online play

A client swings at what it draws, which is a little in the past. The
host keeps `khy::HitboxHistory` (`khy/HitboxHistory.h`): every tick,
after placing the hurt boxes, `record(tick, combat)`. When a swing comes
in tagged with the tick the client was drawing (fractions too, for an
interpolating client), `rewind(tick, combat, attacker)` puts everyone
else back where they were, the host resolves the swing, and `restore`
puts them back. It keeps 32 ticks by default (half a second at 60 Hz);
older swings are judged where everyone is now.

A fighter with a skin (`Combatant::setSkin`, docs/KONTACT.md "Fight hits on the skin") is rewound with its skin: the pose of its
bone pieces is kept and blended between ticks like the boxes, so a blow is judged on the arm where the client saw it.

## Seeing them

`khy::HitboxView` draws everything through `DebugDrawModule`:

- hurt boxes in their zone's colour (body green, head pink, arms and legs
  blue, tail yellow, weak spots red),
- strike volumes grey at rest and orange while the attack is active,
- each sweep's path in yellow,
- each hit as a red cross on the box it hit, fading over half a second.

In the duel it's off at the start; F3 shows or hides it
(`KHY_DUEL_HITBOXES=1` starts it on). While it's showing,
F4 pauses and F5 steps one frame.

## Cost

One capsule test is about 25 ns. 1,000 fighters with 16 capsules each and
100 swings cost about 0.8 ms a step on one core, placing the capsules
included (the hitbox bench in the project files, `hitbox-bench/`). The
grid in `CombatWorld` only tests fighters near each swing.

`CombatWorld::step` culls in layers before any exact test: the grid
finds fighters near the swing (as far out as the widest body reaches,
so a long tail isn't missed), then each fighter's bound sphere
(`Combatant::hurtBound`, made by `setHurtBoxes`) against the swing's,
then each hurt box against each strike volume's sweep. A test with 600
goblins of 16 capsules and 60 blades swinging at once: 1.4 ms and 28,700
capsule tests a step, with every hit a brute force finds; the grid alone
took 3.7 ms and 95,000 tests and missed the hit on a 2.5 m tail.
`fightersCulledLastStep()` and `boxesCulledLastStep()` show the layers
at work.
