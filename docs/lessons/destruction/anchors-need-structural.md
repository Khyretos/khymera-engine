---
id: destruction/anchors-need-structural
title: A part marked anchor is only held in a structural breakable
area: destruction
kind: technique
status: open
date: 2026-11-29
tasks: [224]
tags: [breakable, anchor, structure, fastener]
what: StructurePart::anchor does nothing unless RigidBreakables::Options::structural is on; the post falls over.
why: Anchors are the supports of the weight solver, which runs only for structural objects.
how: Set o.structural = true for anything with an anchored part (breakable.structure always does).
source: tests/test_fasteners.cpp
---

The fastener tests nailed a plank to an anchored post made with `RigidBreakables::add` and plain options: the post
had mass 9 kg and fell, taking the plank with it. Also: `RigidBreakables::bodyOf(id, chunk)` takes a chunk index,
not a body index; walk the chunks to list the bodies.
