---
id: physics/bullets-hit-push-and-stick
title: Bullets fly, hit both physics worlds, push with their momentum and stay stuck
area: physics
kind: fix
status: merged
date: 2026-11-15
tasks: [188, 166b]
tags: [bullets, guns, projectiles, momentum, impulse, femfx, jolt, decals, stuck, physics]
what: "kke_demo's bullets were a ray with a cosmetic spark beside it: they left the gun but never landed on the wall. FEMFX objects were hit by a 23 kg iron ball at 30 m/s (~90x a rifle round's momentum). One-sided surfaces (ground, open meshes) let every bullet through."
why: "Kees 2026-11-15: the bullets must be physical, touch what they hit, throw it toward where they were shot, and hurt or break it; stuck in a wall if it is cheap."
how: "kke_demo fires kke::Projectiles (the destruction demo's flying bullets: drop, drag, through thin wood and glass, glance off steel). Projectiles::otherCast / otherPush let a bullet also stop in FEMFX (whichever is nearer) and hand it its momentum there: IPhysicsWorld::physicsImpulse puts it on the FEMFX corners within 6 cm, shared by mass, so it dents and cracks at the spot. A far side counts only short of the entry face. kke::StuckRounds keeps each stopped round as a few numbers (body, local point, way in) and draws all of them as one small mesh that follows its body; static things also get a hole decal. kke::ShotTrails draws each bullet's real flight."
purpose: "A gun in any demo or game: fire Projectiles, set otherCast/otherPush when FEMFX is on, add StuckRounds on stopped hits. Never fake a bullet's effect with a bigger object or a separate ray."
kees: "a bullet also throws a physical object towards, you know, where it's shooting at ... as well as like having a bullet in a wall stuck ... the bullets need to be physical ... they also need to touch the object they're hitting"
source: Kees 2026-11-15 04:29 UTC
settings:
  - name: kke_demo panel Guns > Bullet push
    does: "x the round's own momentum handed to what it hits (a 7.62 round ~8 N s, a 9 mm ~3 N s). Default 3: games exaggerate; 1 is real."
  - name: IPhysicsWorld::physicsImpulse radius
    does: "0.06 m: the FEMFX corners round the spot that share the bullet's momentum (nearer ones more)"
  - name: kke::StuckRounds::Settings
    does: "max 128 (oldest goes), length 26 mm, radius 4.5 mm, out 0.45 of its length, copper colour; scale 1.1 rifle, 0.75 pistol, 1.8 .50"
  - name: kke_demo bullet holes
    does: "96 decals on static things at most, 3.5 cm (glass: a 12 cm crack); panel Guns > Bullet holes / Bullets stay stuck"
proof: [tests/test_gun_aim.cpp, tests/test_projectiles.cpp]
related: [feel/a-gun-shoots-along-its-barrel, feel/improve-every-demo]
---

## Details

The FEMFX hit used to spawn an iron sphere, so the break had nothing to do
with the bullet. The one-sided leak: the thickness probe (a ray back from
beyond) met the face the bullet went in by and called it 0 m thick.

## Cost

A stuck round is 13 vertices in one shared mesh, no physics body, no draw
call of its own; 128 of them is about 1700 vertices. A bullet in flight
is one ray per step (two when FEMFX is on). The FEMFX push loops over the
corners of the pieces whose bounds touch the 6 cm sphere only.

## Checks

`Projectiles.ABulletStopsInTheOtherWorldWhenItIsNearerAndHandsItItsMomentum`,
`Projectiles.ABulletStopsInAOneSidedSurfaceInsteadOfPassingThrough`,
`StuckRounds.ARoundStuckInACrateRidesAlongWhenTheCrateIsKnockedAway`.

## Soucouyant result (2026-11-15)

Merged with 188 (PC batch 22, HEAD 02f518ce, 3055 pass, 60 fps): real bullets hit, push and pass through wood and glass.
