---
id: physics/cut-pieces-are-classed-by-volume
title: "Cut wood stays the same model; each piece is classed by its volume"
area: physics
kind: direction
status: open
date: 2026-11-15
tasks: [180, 144]
tags: [felling, slicing, volume, pieces, wood, debris, rules]
what: "A tree is cut where it is hit, falls by gravity, its branches snap off, and the same model is cut into pieces that become items by their measured volume."
why: "Swapping the tree for ready-made logs breaks the feel; health bars instead of real cuts feel fake. Rules by volume give items without hand-made pieces."
how: "Notch cuts and a hinge on clipSolid (144); branches break off on landing; bucking cuts the same mesh. A data file (wood.pieces.json) gives each class a minimum volume and shape: log, block, plank, splinter, debris; debris fades after a while."
purpose: "Any cuttable material that turns into items: define the classes by volume in data, measure each piece."
kees: "instead of it falling and then being replaced by other pieces or logs, what should happen is that same model stays ... each is just a determined amount of volume, a minimum amount of volume ... we just defined rules for what is each piece and how much volume it should have."
source: Kees 2026-11-15 03:44 UTC
related: [destruction/feels-detailed-not-is-detailed]
---

## Lesson

Cut the real model; name each piece by its volume from a rule table.
