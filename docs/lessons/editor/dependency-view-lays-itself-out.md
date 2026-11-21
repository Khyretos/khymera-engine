---
id: editor/dependency-view-lays-itself-out
title: Dependencies window - the graph lays itself out, checks live and fixes in a click
area: editor
kind: technique
status: merged
date: 2026-11-16
tasks: [214, 211, 158]
tags: [editor, dependency graph, puzzle, sugiyama, layout, swimlanes, dsm, kids mode, soft lock]
what: A kke::dep graph had only a terminal report and Graphviz text, so a maker could not see or fix a soft lock while editing, and a child could not use it at all.
why: "Kees (task 209 vision): a node language for games, always finishable, simple enough for his daughter; the editor shows problems as they are made."
how: "kke/DepLayout.h is pure and tested: layOut breaks loops with a DFS (back edges turned round), longest-path layers, a waypoint per layer a long edge passes, barycentre sweeps keeping the order with the fewest crossings (sorted by lane first, so swimlanes stay bands), then rows pulled to the neighbours' middle without passing the next node. dsm and timeline come from Report::order. fixesFor reads each Problem's nodes (used-up-twice: item, victim, first users) and offers data-only Fix records; apply rebuilds the Graph (it has no remove). EditorDependenciesUi.cpp re-runs check + layOut on every change (dirty flag), keeps JSON snapshots for undo, and in kids mode asks wouldMakeCycle before adding a hard edge."
purpose: See a game's dependencies laid out, know at once whether it can be finished, and fix a soft lock in one click.
settings:
  - name: sweeps
    default: 12
    range: "1 .. 30"
    does: barycentre sweeps; the best order is kept, so more only costs time
  - name: unknown minutes
    default: 0.25
    range: "> 0"
    does: the length the time view gives a step without minutes (drawn striped)
source: task 214 thread (editor thread 158)
---

## The lesson

1. **Positions are a view, never data.** The window draws from the graph every time it
   changes; there is nothing to save but the graph. No drift between file and picture.
2. **Keep the best order, not the last.** Barycentre sweeps can make crossings worse on a
   sweep; count crossings after each one and keep the best (the status line shows before and
   after, which is also the proof that the reduction works).
3. **Swimlanes for free:** sort each layer by (lane, barycentre). The sweeps then only reorder
   inside a band, and each band is as tall as its fullest column.
4. **A node that only gives** (a key lying about, a side quest's first step) goes one layer
   before what it feeds, not in the start's column, or column 0 fills up.
5. **Fixes as data:** a Fix names its kind and nodes; applying rebuilds the graph. Undo is a JSON
   snapshot before every change, so a fix, a link and a field edit all undo the same way.
6. **The kids-mode guard is one search:** a new hard edge A -> B makes a loop exactly when B
   already reaches A over hard edges. Walking links (leads-to) never count: corridors go both ways.
7. **Generated dungeons** keep keys and locked doors as markers (often in corridors, node -1)
   and a key level per room; a link that climbs a level passes a lock per level, and a corridor
   key belongs to the nearest room its level can reach.
