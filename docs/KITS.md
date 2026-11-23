# Kit tags: tag a pack once, every generator uses it

Task 171 (plan `research/souls-dungeon-tools.md` section 3 "Kit tagger"). Code: `engine/include/kke/Kit.h`,
`engine/src/Kit.cpp`, the tool `tools/kit` (`./kke kit`), the editor's Kit panel
(`engine/src/modules/EditorKitUi.cpp`). Lesson: `world/tag-a-kit-once-every-generator-asks-by-role`.

A generator should never know a file name. It asks the pack's kit for "the plainest wall", "a door
with bars" or "a torch that is not hand-held", and takes the grid from the kit's own measures.

## The files

One file a pack: `assets/kits/<pack>.kit.json` (format `kke.kit` v1). Only names and numbers, never a
mesh: the packs stay on the PC. The build copies the files to `bin/runtime/assets/kits`, and packages
ship them: the art guard (`tools/packaging/art_guard.sh`) lets through a file directly in
`runtime/assets/kits/` named `*.kit.json` that starts with `"format": "kke.kit"`, and still refuses
every mesh, texture and pack path next to it (tests/test_art_guard.cpp).

| Pack | File | Pieces |
|---|---|---|
| POLYGON_Dungeon | `POLYGON_Dungeon.kit.json` | 830 |
| POLYGON_City (folder `POLYGON_City_SourceFiles`) | `POLYGON_City_SourceFiles.kit.json` | 357 |
| Polytope Low Poly Medieval Weapons (Unity, `unity:` assets) | `Low_Poly_Medieval_Weapons.kit.json` | 273 |
| POLYGON_Construction (Kreative Destruction, task 224; from the file list, not measured yet) | `POLYGON_Construction.kit.json` | 683 |
| POLYGON_Office (Kreative Destruction furniture; file list, not measured) | `POLYGON_Office.kit.json` | 792 |
| POLYGON_Town (Kreative Destruction furniture and street; file list, not measured) | `POLYGON_Town.kit.json` | 704 |

The head says the pack, its aliases, its **module** (metres a grid cell: the plainest measured wall's
width, rounded to half a metre, because pieces overlap a few centimetres at the joints) and storey
height. Then one piece a line:

```json
{"name":"SM_Env_Wall_01","file":"FBX/SM_Env_Wall_01.fbx","role":"wall","tags":["wall"],
 "bounds":[[-0.15,-0.09,-0.16],[5.09,5.15,0.27]],"by":"guess","rule":"word 'wall'"}
```

- **role**: floor, wall, corner, door, window, stair, ceiling, roof, pillar, trim, road, path,
  sidewalk, building, light, plant, rock, water, prop, furniture, container, vehicle, character,
  weapon, item, effect, backdrop. Every piece has one.
- **tags**: the name's describing words (`bars`, `large`, `stone`, `ornate`) and the game words of the
  editor's interactions (158-6/158-10): `interactable`, `pickup`, `inventory`, `garbage`, `openable`,
  `sittable`, `breakable`, `climbable`; plus `wall-mounted`, `handheld`, `light-source`, `treasure`, and
  part markers (`glass-part`, `part` for a lid, `effect-part`, `texture-variant`, `double-sided`) that
  a generator leaves out unless it asks for them.
- **bounds** (measured, metres): from them on load come the footprint in cells, whether it is whole
  cells (within 15%), the pivot (`centre`, `start`, `corner`, `offset`) and the sockets (a wall's
  `start`, `end`, `top`; a door's `doorway`; a floor's `north`/`south`/`east`/`west`; a stair's
  `bottom`/`top`; a weapon's `hilt`).
- **grip** (weapons): kind (sword, longsword, dagger, axe, greataxe, hammer, mace, club, spear,
  halberd, staff, wand, shield, bow, longbow, crossbow, arrow), the long axis, the handle's end, the
  hilt and guard as shares of the length from the handle's end, and what strikes: `edge`, `face` or
  `point` (task 196's strike surfaces) with where along it, the hand shape (158-6) and `either`/`both`
  hands. From the kind, then the pivot (Polytope's swords hang from the hilt, Synty's stand on it),
  then the shape when measured (`--measure`: the guard is the widest slice in the handle's half; a
  head is where the far end stays at least half its width).
- **by**: `guess`, or `hand` when a person fixed it. A new guess keeps a hand piece as it is.

## The guess

From the name, the way a person skims a pack: the category after `SM_`/`SK_` (Env, Prop, Bld, Wep,
Item, Veh, Chr), then the first word that names a thing (Wall, Door, Torch, Chest ...), a few later
words that refine it (a wall with a door frame is a doorway, a wall's corner a corner, a building's
roof a roof), and words that only describe (Stone, Large) kept as tags. CamelCase splits ("DoorDouble"),
known joined words stay whole ("TorchStick", "WarHammer"), a Prop's structure words say where it
hangs ("SM_Prop_Wall_Banner": wall-mounted). A name no rule knows is a prop with `"fallback": true`:
the **hit rate** is the share that a rule named. Checked samples a person answered live in
`assets/kits/checked/<pack>.truth.tsv`; `--truth` measures the guess against them.

## The command

```
./kke kit list
./kke kit report POLYGON_Dungeon --needs dungeon --truth assets/kits/checked/POLYGON_Dungeon.truth.tsv
./kke kit pick POLYGON_Dungeon light torch --not handheld
./kke kit guess --pack POLYGON_Dungeon --folder assets/synty/POLYGON_Dungeon --measure --out assets/kits/POLYGON_Dungeon.kit.json
./kke kit guess --pack POLYGON_City_SourceFiles --alias POLYGON_City --listing list.txt --prefix assets/synty/POLYGON_City_SourceFiles/ --bounds kit-bounds.tsv
```

`--bounds` reads `path<TAB>minx miny minz maxx maxy maxz` lines or an engine log's `loaded '...': ...
bounds (..)..(..)` lines. `--needs` lists what a scenario lacks: `dungeon` (floor, wall, door, corner,
stair, a torch for a wall, a chest), `city` (road, crossing, pavement, building, street lamp, tree,
bench, bin), `weapons` (sword, shield, bow, hammer).

## Generators that read it

- **dungeon** and **wfc** (`engine/src/GenDungeon.cpp`): floors, walls, gates, torches, keys, bombs,
  chests and the boss marker are picked by role and tag from `--kit` (default POLYGON_Dungeon; `none`:
  task 170's names). `--cell 0` (the default) is the kit's module (5 m), `--wallHeight 0` its storey.
  A measured floor or wall that is not one cell wide is scaled to the cell. The notes say how many
  wants the kit answered; the stats `kit-picks` and `kit-misses` count them.
- **city** (`demos/crowd_demo/src/CityKit.h`): roads, crossings, pavements, trees, street lamps, bins,
  hydrants, mailboxes, bus stops, benches, planters, the park things and the office towers come from
  POLYGON_City's kit; each keeps task 133's name, which stands in without a kit file.

In C++: `kit::pick(*kit::find("POLYGON_Dungeon"), { kit::Role::Door, { "bars" }, {} })` gives the
plainest match (fewest describing words, then the lowest number); `kit::matches` gives them all,
`kit::pickVaried(kit, want, roll)` one by weight from a generator's seed tree.

## In the editor

View > Kit (palette `view.kit`): pick a pack; its hit rate, how many are measured or fixed by hand,
the grid, and what each scenario lacks; the pieces in a table (role, cells, by, tags) filtered by
role, by words, or to the unknown names only; the picked piece's size, footprint, pivot, sockets and
grip. Read-only: fix a piece in its kit file with `"by": "hand"`.
