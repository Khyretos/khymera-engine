---
id: destruction/cardboard-dents-before-it-tears
title: A cardboard box dents and folds from a thrown ball, and tears only from a hard blow
area: destruction
kind: fix
status: open
date: 2026-11-29
tasks: [224]
tags: [cardboard, dent, fold, crease, tear, material]
purpose: Boxes you kick or throw things at look hit (caved in) instead of nothing then suddenly torn.
what: A 0.8 kg ball did nothing visible at 1.6 m/s and tore the box at 2.4 m/s (KD 29e on Windows).
why: The dent is a membrane stretch (5-7 mm for 1-2 J, true but invisible), the fold needed 3 J, and the bonds gave at 60.
how: Cardboard crease 0.4 J and the new fold_give 0.03 m per J (fold = (energy - crease) x fold_give, at most a third of the box); hit_strength 60 -> 110.
source: tests/test_breakable_materials.cpp ACardboardBoxDentsAndFoldsBeforeItTears
---

Measured with a real 0.8 kg ball thrown at a 0.5 m box (cloud): 1.6 m/s caves it 1.3 cm, 2.4 m/s 3.0 cm, both whole;
3.5 m/s and up tears it. Real cardboard would dent less: this is a game number (Kees: "values tunable for fun").
`fold_give` is per material (materials.define), so a game can make boxes softer or stiffer.
