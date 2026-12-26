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
max(shell, 3 cm) of the model's triangles (`khy::keepShell`); the voxel cells are 3 cm or more, so a thinner wall
would leave nothing. If no tet is near a face, or every one is, the model stays solid. The pieces carry the material
name, so bullets and wear see cardboard, not "stone".

**Measured.** A 0.6 m box with 5 cm cells drops more than a third of its tets, and none is left within 15 cm of the
middle (tests/test_prop_materials.cpp). Whether it looks like cardboard is [theory] until Kees sees it.

**Next.** Creases and crumples on the model itself with `khy::Dents::fold` (it keeps the vertex order, so the
texture stays on); plastic dents that spring part way back; concrete dust.

**Cost, measured** (tests/test_material_cost.cpp, `KHY_BENCH_MATERIALS=1`, cloud CPU 4 cores; a 0.6 m box model of
1 728 triangles): making it 10 to 15 ms whatever the material (keepShell asked every triangle per tet at first: a
cardboard box took 103 ms; a grid of triangles brought it to 12), breaking it 5 ms hollow, 10 ms solid; 53 pieces
hollow, 72 solid; the physics step with 50 broken lying about 2.6 to 3.7 ms on average, 15 ms (hollow) to 30 ms
(solid) worst in the step they all break. A dent and fold on a whole cardboard box 47 us, drawing it again 0.2 ms,
MaterialInfo::impact 7 ns.

**Cardboard caves in.** A whole cardboard (or plastic) model keeps a khy::Dents of its own triangles: a blow dents it
(MaterialInfo::impact) and, past the material's crease, folds it along a line through the hit; contacts faster than
1 m/s and breakable.blast do it, and its picture stays on (the triangles keep their order).

## Thin shells break as flat wall pieces (2026-11-28)

A box voxelised at 3 cm broke into sawtooth slats (build thread). A
material with `shell` > 0 (cardboard, plastic) now cuts the model's own
surface instead (khy::shellTets): the triangles are subdivided, pushed in
by the wall thickness into prisms (split into 3 tets each, Dompierre et
al. 1999), and grouped into flat pieces of about `chunk` size around
farthest-point seeds, at most 64 pieces. Measured on the 0.6 m box (cloud,
4 cores): cardboard make 12 -> 26 ms, break 4.7 -> 1.9 ms, 53 -> 23
pieces, step with 50 broken 2.8 -> 1.9 ms (worst 15 -> 14 ms). [theory]
for the look until a shot is checked.
