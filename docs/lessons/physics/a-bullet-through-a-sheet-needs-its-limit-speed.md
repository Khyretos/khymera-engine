---
id: physics/a-bullet-through-a-sheet-needs-its-limit-speed
title: A bullet goes through a sheet by its limit speed; one-sided art needs a thickness
area: physics
kind: technique
status: merged
date: 2026-11-28
tasks: [188]
tags: [bullets, projectiles, sheets, materials, recht-ipson, containers]
what: Bullets stopped in every one-sided wall and got through sheet steel by an energy budget that did not fit thin plates.
why: The far side is found by a ray back from beyond; art without inner faces has none, so it counted as solid. Energy per metre makes a 2 mm plate nearly free and a slant hardly matter.
how: ProjectileMaterial::sheet (a thickness when there is no far side) and limitSpeed (Recht-Ipson, v_r = m/(m+plug) sqrt(v^2 - v_bl^2)); the values live in the shared materials table.
source: "Recht, Ipson 1963 https://doi.org/10.1115/1.3636566 ; form as stated in Sun 2022 eq. 3.7 https://arxiv.org/abs/2207.11314 ; physics research 8.3"
---

**Idea.** A thin plate stops a bullet that is slower than its limit speed; a faster one punches a plug out and
leaves at `m/(m + plug) x sqrt(v^2 - v_bl^2)` (Recht and Ipson 1963; p = 2 as in the paper, fits of real plates
give 2 to 2.5). The limit grows with how much plate is in the way per bullet width, so a slanted hit loses more and a
small slow pellet never gets through.

**What happened.** `khy::Projectiles` measured thickness with a ray back from beyond the hit. A shipping container
from an art pack has one face per wall, so the ray found nothing, the wall counted as solid and every round stopped.

**What changed.** `ProjectileMaterial::sheet` is the thickness to use when there is no far side (crossed on the
slant), `limitSpeed`, `density` and `exponent` switch a material to the Recht-Ipson rule. The shared materials hold
`bullet_resistance`, `bullet_limit` and `ricochet` (`Projectiles::fromMaterial`), and Lua has `bullet.fire` and
`bullet.made`, so a game tunes all of it with `materials.define`.

**Measured** (tests/test_sheet_bullets.cpp, cloud CPU): a 9 mm round at 360 m/s leaves the first 2 mm wall at
about 285 m/s and the second slower; a 50-degree shot loses more; a rifle keeps over 650 m/s; a BB stops; 100 shots
through the container in one step cost 0.2 to 0.65 ms. Whether it feels right is [theory] until Kees plays it.

**Plates too (2026-11-29).** A `breakable.plate` is its own material to a bullet (`ScriptBreakables::plateMaterial`); before, a
steel plate without `bullet.made` was read as the world default, concrete, and stopped a pistol after one wall.
