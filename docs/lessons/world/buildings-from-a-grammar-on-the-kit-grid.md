---
id: world/buildings-from-a-grammar-on-the-kit-grid
title: Vary buildings with a grammar on the modular kit's grid, from one seed
area: world
kind: technique
status: merged
date: 2026-11-14
tasks: [156b]
tags: [city, buildings, suburb, procedural, shape grammar, CGA, synty, modular, seed, setback, facade]
what: Every shops block was the same ring of twelve 5 x 5 m shops, one roofline a block, and there was no suburb. Now each block is cut into lots of their own widths, depths and heights, and the town's south edge is a suburb of detached houses with pitched roofs, gardens, fences and hedges.
why: Sameness reads as a placeholder; a real street has narrow and wide fronts, taller corners and mixed roofs, and a town thins out at its edge.
how: "Decide the shape on a grid of the kit's own module (2.5 m x 3 m storeys), then let the kit builder place real pieces: a mass model of filled cells per storey (Müller et al. 2006), corner lots 2-3 cells a side and one storey taller, the sides between split into lots 2-4 cells wide and no deeper than the shallower corner (so no two lots ever share a cell), heights from a density value per block (Parish and Müller 2001: 2 storeys at the edge, 5 in the middle, a storey either way), the top floor stepped back on 5+ storeys, and one window pattern per building so windows line up floor over floor (Wonka et al. 2003). Walls, floors, roofs and parapets all come from which neighbour cells are filled, so setbacks and mixed heights need no special cases."
purpose: "Any procedural town or building set: choose shapes on the asset kit's grid, never free-form, so every result can be built from real pieces and every room is whole; keep one seed for the whole town."
kees: every building is the same ... buildings a lot of times have just a lot different shapes and sizes, and there's also no suburban area
source: Kees 2026-11-14 18:25 and 20:42 (build the city entirely procedurally); research note research/procedural-buildings-156a.md
settings:
  - name: KKE_TOWN_VARIED
    default: 1
    range: 0 or 1
    does: 0 builds task 133's ring of twelve alike shops (for before/after videos on the same build)
  - name: KKE_TOWN_SUBURB
    default: 1
    range: 0 or 1
    does: 0 puts shops on the south edge again instead of the suburb's houses
  - name: KKE_TOWN_SEED
    default: 11
    range: any whole number
    does: another town; the same number always gives the same town
  - name: KKE_TOWN_OFFICE_WALLS
    default: 1
    range: 0 or 1
    does: 1 (default since the soucouyant check, 2026-11-14) draws four of the six styles in POLYGON Office's plaster and trim walls; 0 the Shops brick everywhere
  - name: KKE_TOWN_OFFICE_FLIP
    default: 0
    range: 0 or 1
    does: "1 turns the Office walls round (on the real pack that is inside-out: their outside is +z, like the Shops walls)"
  - name: kKitRoofPitch
    default: 0.75
    range: 0.4 to 1.2 (code constant, TownKit.h)
    does: a house roof's rise over its half depth (0.75 is about 37 degrees)
  - name: style tints
    default: 6 styles (pack brick, warm red, grey, sand, dark brown, pale green-grey)
    does: kStyleTints in CrowdDemoTown.cpp; under 1.1 so no wall glows
proof: [showcase/3d-gameplay/task156b/]
related: [world/city-feels-lived-in, world/interiors-inside-their-rooms, feel/no-clipping]
---

## Rules that keep it clean

- Lots never share a cell: a side's lots are no deeper than the shallower of its two corners.
- A setback only where 2 cells stay (a flat's room) after the street row is left out.
- Houses hug their quarter's outside corner of the block, one cell back from their street, at most
  3 cells from the outside edges: the gaps between neighbours always face the block's middle, so no
  two houses touch (detached), and the back garden's inner corner is always free for a tree.
- A hedge or fence module where the house's own wall stands on the lot edge is left out (the wall is
  the edge).
- The cost is only drawing: the grammar runs once at load. Fewer, larger shops also mean fewer room
  lights at night (603 lights against 920 before), which helps the night street.

## Tests

tests/test_town_grammar.cpp: one seed gives one town; lots fill their square and never share a cell
(300 seeds); the buildings differ (15+ footprint-and-height kinds, 5+ heights, all six styles,
setbacks, window patterns); houses stand apart with a gate in front of the door (200 seeds); trees,
planters, fences and hedges stand in no room and no walking line runs through a house.

## Soucouyant result (2026-11-14)

Merged at a83fb90f: varied buildings and a suburb, with GPU time 0.3 to
0.8 ms lower and the light count down from 920 to 603. Kees saw wrong faces
on the new buildings (dark with orange and yellow lines): pieces facing the
wrong way. That fix is part of task 156. Check the face direction of every
placed kit piece before showing a generated town.
