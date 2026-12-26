# Regional style packs (task 206)

A regional style pack is a rule set you switch on for the town generator. The town is made the same way as before; the pack
changes how the suburb is laid out and what is drawn beside the roads. `KHY_TOWN_REGION=dutch ./khy demo crowd` (or
`TownOptions::region = "dutch"`) turns the Dutch pack on; `none` (the default) leaves the town exactly as it was. The code is
`demos/crowd_demo/src/TownRegional.h` and `.cpp`; the checks use the same rule book engine as the dungeons
([Rule books](RULE_BOOKS.md), book `regional-dutch`). More countries later, each a pack in the same list.

## What the Dutch pack builds

| Rule | What it says | Where it comes from |
|---|---|---|
| Rijtjeshuizen | Each suburb block is two rows of four houses joined along their side walls and back to back; all houses of a row are built from one plan: the same size, storeys, facade style and window rhythm. Only the look (a small number of variants) draws per house, and the doors of neighbours alternate in pairs. | The Dutch terraced house, and Alexander et al. pattern 38 for how a row is laid out |
| Front yard | Every house has a one-cell (2.5 m) yard to the street: a lawn with a fence and gate, or (40 % of houses) paved for a car or bikes. | Kees's brief; Alexander 38 (small parking lots off the road, 103 mentioned there) |
| Back garden | Every house has a one-cell garden behind it; the two rows meet back to back, so the gardens meet in the middle of the block. | Kees's brief; Alexander 38 (each house must have its own private garden) |
| Bike path | A 2.0 m strip along every side of every block, on the road's half of the kerb, so the pavement and the walkers' line stay as they were. Each house is within 30.5 m (100 feet) of one, and its front yard opens onto the path as well as onto the street. | CROW 2016; Alexander 56 |
| Road keeps its lanes | Two bike paths of 2.0 m beside two lanes of 3.0 m fit the town's 10 m roads, and the check says so for any width a pack asks for. | CROW (widths), the town's own road width |
| Every house reachable | The rule book finds every front yard, house and back garden from the street, and again from a bike path without using the street. | Kees's brief; the 195/204 rule book |

The numbers are a reading of the sources, not measured on a real street: [theory] until somebody looks at the town.

## What was learned from each source

- **CROW, *Design Manual for Bicycle Traffic* (2016/2017), design sheets V2 and V3 and section 5.5.5.** In the Netherlands a
  cycle path beside a road is a separate strip from the carriageway, and a minimum width of 2.0 m applies where mopeds may use it;
  1.5 m is the least for a quiet recreational path; a verge or paved strip of 0.3 to 0.5 m on each side of the path lets cyclists
  swerve; busy bidirectional paths need 2.5 to 4.5 m depending on how many ride in the rush hour. We use 2.0 m (one way, each side of
  the road) and keep 1.5 m as the check's floor. The OCR of the PDF has noisy digits in places, so each number used was read in its
  sentence, not from a table. Not used yet: segregation verges (the town has no room), rush-hour volumes, junction design.
- **The Dutch design manual for bicycle and pedestrian bridges, v1.5.** A two-way cycling deck is at least 2.4 m wide; a
  pedestrian needs 1.2 m for two to pass. Not used by the town yet (it has no bridges), kept for a river or canal later.
- **Alexander, Ishikawa, Silverstein et al., *A Pattern Language* (1977), patterns 38 (Row Houses) and 56 (Bike Paths and Racks).**
  38: put houses along paths at right angles to roads and parking, give each a long frontage and a shallow depth; row houses
  can reach 30 houses per acre; conventional row houses are dark and sterile because they are stamped from one mould.
  56: bike paths along local roads, level with the road and on the sunny side where possible; raised or separated by trees along
  major roads; within 100 feet of every building; a bike rack near every main entrance. We take the 100 feet and the path
  beside the road. We do not take pattern 38's long thin houses: the Dutch rijtje has the short front the pattern criticises, and
  the brief asked for near-identical plans, so variation here is the look and the front yard, not the floor plan. [theory]: this
  makes the rows sterile in exactly the way pattern 38 warns about; if that shows in the town, the fix is more look variants and
  per-house front gardens, not different plans. Not used yet: bike racks at the door (needs a rack model).
- **Parish and Müller, *Procedural Modeling of Cities* (SIGGRAPH 2001).** The town is divided into blocks and lots before buildings
  are made on them. The pack works at the same step: it replaces what the suburb block's lots are (rows of equal lots instead of four
  quarters) and leaves the building generator (the kit, the floor plans, the checks) alone, so every house still passes the
  shell, plan and circulation checks.
- **Müller et al., *Procedural Modeling of Buildings* (SIGGRAPH 2006).** The reason a pack is a set of rules over the same
  generator rather than a different generator: rule sets are data. Nothing taken from it beyond that.

## What is missing

- **Space syntax (Hillier).** The brief asked for it and it is not in the project files; this pack does not use it. A natural use
  would be a check that the street network of a pack is integrated (few turns from any house to the centre). Noted as a gap here;
  the paper to add is Hillier and Hanson, *The Social Logic of Space* (1984), or Hillier, *Space is the Machine* (1996).
- **The look in the town.** The rows' party walls are two walls side by side (each house is built whole by the kit), the paved
  front yard and the bike strips are flat pieces at a height guessed from the pack's tile heights, and the strips cut at the
  junctions. None of that has been looked at: it is for the PC to render a block before and after and say what is wrong.
- **Beyond the suburb.** The shops, offices and park blocks are unchanged; only the bike paths reach every block. A Dutch town
  would also have narrower, brick-paved streets and canals; those are later rules in the same pack.

## Looking at it

`KHY_CROWD_VIEW=suburb` walks along the road between the suburb and the town, looking ahead, so the shops and flats of the town fill the
picture and the Dutch rows hardly show (PC check 2026-11-25). The view that frames a block is `KHY_CROWD_VIEW=block`: one suburb block whole,
from the south and above. Compare the two packs with the same seed and frame:

```bash
KHY_CROWD_VIEW=block KHY_CROWD_PANEL=0 ./khy demo crowd                          # the default pack
KHY_CROWD_VIEW=block KHY_CROWD_PANEL=0 KHY_TOWN_REGION=dutch ./khy demo crowd    # rows, yards, bike strips
```
