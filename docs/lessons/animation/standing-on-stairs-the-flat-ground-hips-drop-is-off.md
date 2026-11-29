---
id: animation/standing-on-stairs-the-flat-ground-hips-drop-is-off
title: Standing on stairs, the flat-ground foot placer no longer squats the hips
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [stairs, stair-gait, foot-placer, hips, squat, kneel, walk_demo]
purpose: A body that stops on a flight of stairs stands at its flat-ground height over the higher foot, not in a deep squat with a knee near the tread.
what: "Kees on the renamed build (walk_demo): stopped on the stone stairs, the body sat in a deep kneel, one knee nearly on the lower tread. In the cloud the hips stood 15 cm under a flat-ground stand, the stair raise maxed out at its 15 cm."
why: "CharacterIk hands the FootPlacer 1 minus the stair gait's weight, which only nears 0 (1e-5) and never reaches it. FootPlacer worked out its hips drop for flat ground (the floors under both feet, from a model origin between two treads, 29 cm) and applied it in full at any weight above 0. The stair gait's raise (stairMaxRaise 0.15) could only win back half of it."
how: "FootPlacer::apply lowers the pelvis by weight times its drop (m_pelvisOffset * weight), so on stairs the stair gait alone puts the hips. Test AnimRig.FeetWeightScalesTheHipsDrop."
source: walk_demo cloud shots, tour from the stairs with T (autoplay off) pressed on the third tread, KHY_STAIR_TRACE=1 and a per-layer pelvis probe
---

Measured in the cloud ([theory] until a PC run): stopped on the stairs, the pelvis is 0.89 m over the
model's origin, the same as on flat ground (it was 0.74). Walking up, the hips are 4 to 7 cm higher
over the standing foot than before. Walking up is still bent at the start of each swing: the trailing foot
on the tread below keeps the hips down until it lifts (about 0.1 s), as a person's would. Still open: the
capsule creeps down the steps at 0.07 m/s for about a second after a stop on the stairs.
