---
id: destruction/a-prop-breaks-as-what-it-is-made-of
title: A prop breaks as what it is made of, and a box is hollow
area: destruction
kind: technique
status: merged
date: 2026-11-28
tasks: [220]
tags: [materials, breakables, hollow, cardboard, plastic, concrete]
what: Every breakable model broke as one of five looks and was solid inside, so a cardboard box shattered like stone.
why: breakable.box only knew stone, glass, wood, ice and iron, and voxelizing a model fills its inside.
how: breakable.box takes any shared material id; a material with a shell keeps only the tets near the model's faces.
source: engine thread 2026-11-28, Kees asked for a hollow cardboard box and cement pipes
---

**Idea.** A thing should break the way its material does: cardboard tears, plastic cracks, concrete crumbles. A
box or barrel is also hollow, so it is light and folds in, where a solid block of the same size is heavy and stays square.

**What changed.** `breakable.box{material = "cardboard"}` (or `ScriptBreakables::make(..., material)`) takes any
`materials` id: the density, strength, colour and break pattern come from the library (`breaks` tear and crumble
cut Voronoi pieces, crack radial, splinter splinters, shatter and burst shards, bend and none stay whole). A material
with `shell` > 0 (cardboard 5 mm, plastic 6 mm) made from a model keeps only the tets within
max(shell, 3 cm) of the model's triangles (`kke::keepShell`); the voxel cells are 3 cm or more, so a thinner wall
would leave nothing. If no tet is near a face, or every one is, the model stays solid. The pieces carry the material
name, so bullets and wear see cardboard, not "stone".

**Measured.** A 0.6 m box with 5 cm cells drops more than a third of its tets, and none is left within 15 cm of the
middle (tests/test_prop_materials.cpp). Whether it looks like cardboard is [theory] until Kees sees it.

**Next.** Creases and crumples on the model itself with `kke::Dents::fold` (it keeps the vertex order, so the
texture stays on); plastic dents that spring part way back; concrete dust.
