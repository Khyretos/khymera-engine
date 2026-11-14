---
id: assets/probe-before-guessing-asset-conventions
title: Probe the real asset before guessing its convention
area: assets
kind: method
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [synty, trees, materials, atlas]
what: Synty trees rendered as stacked atlas boxes because the material convention was guessed.
why: Guessed conventions break whole packs.
how: Print what the asset really holds (materials, UVs, names) before writing the rule.
source: thread lesson file lessons/probe-before-guessing-asset-conventions.md
---

## The lesson as written by its thread

**Situation.** Synty NatureBiomes trees rendered as stacked atlas boxes. The MaterialList said a tree's LOD0 uses one
slot with two images (`_Leaf_Texture` and `_Trunk_Texture`). How does the shader know which triangle is a leaf?

**What worked.** Instead of guessing (UV size? second UV set? vertex colour?), write a 60-line probe against the
same loader library (ufbx) that prints, per mesh, a cross-table of per-face features: material, UV area bucket
(log10), and rounded vertex colour. Run it on 5 real files on the machine that has the packs. The table answered it
in one look: every leaf face had blue = 1 and a large UV area; every trunk face had blue = 0 and a near-zero UV
area (atlas swatch). Blue is the clean switch.

**Rules worth keeping.**
1. When a format's meaning lives in a shader you can't see, histogram the data, don't theorise.
2. Bucket continuous values (log10 areas, colours to 0.1) so the table stays short and patterns jump out.
3. Unit-test the convention with a tiny synthetic file (OBJ with `v x y z r g b` colours); the real packs can't be
   committed.
4. Files edited while a background build runs can be compiled from the old text yet look up to date
   (object newer than source). Touch the edited files before the final build, or a test fails for no reason.
5. Never `pkill -f` with a pattern that also appears in your own shell's command line.

**Test.** `kke_tests --gtest_filter='MaterialList.*:ModelAsset.SplitsFoliage*'` passes.

From the thread lesson file lessons/probe-before-guessing-asset-conventions.md.
