# World builder: Wave Function Collapse

Wave Function Collapse ([docs/WFC.md](../../docs/WFC.md), task 162) builds
two places from Synty kit pieces, and you watch it happen:

- **A dungeon** from **POLYGON Dungeon**: corridors, bends, forks, dead ends
  and rooms, each a block of 3 x 3 floor tiles. Every room and corridor can be
  reached from the entrance at the bottom (a path constraint that follows the
  ways each piece opens), the far end is a room with the chest, there are at
  least 8 room blocks and at most 2 crossings. Wall torches, a brazier,
  pillars, crates that break, bones and a gem go where the layout has room.
- **A town block** from **POLYGON City**: roads, crossings, offices, parks
  and small squares. The roads are one network; there are 1 to 3 parks.
  Each block is 6 x 6 of the pack's own 5 m tiles (30 m): a road two tiles
  wide with pavement either side, offices at three quarters of life size.

The solver runs on a worker thread (`wfc.start`), so the game keeps its
frame rate while it works. Then the camera goes up and the pieces appear in
the order the solver decided them (`result.order`): the grid collapses in
front of you, a soft knock every few pieces. Then you walk in it.

Around it the rest of the engine: the player with its animations, a mood
for each place (lit from above while it fills, torchlight when you walk),
fire and torch particles, soot decals, light probes that bounce the
torches' light off the new walls (baked when you walk in; the ceilings only
show then, so the view from above sees inside), a ground mist that parts round you,
crates that break, 3D sound and music from the sound library, rumble as
pieces land. Missing for now: the town has no music (the sound library maps
`music.dungeon` but no `music.town`; which track to use is Kees's pick, so
the town plays only its ambience and the log says so).

The rules are a few lines of Lua each (`DUNGEON_TILES` and `TOWN_TILES` in
[scripts/wfc_world.lua](scripts/wfc_world.lua)): a name, a weight, a
symmetry and the labels of the piece's sides. Change a weight and the next
seed shows what it does; or open the editor (F2), View, Wave Function
Collapse, and change them there while it fills step by step.

## Run it

```bash
cd build/bin
./khy demo wfc
KHY_ASSETS_DIR=~/Synty ./khy demo wfc    # POLYGON Dungeon and City, when not in assets/synty
KHY_OPTION_SCENE=town KHY_OPTION_SEED=7 ./khy demo wfc
```

Options (developer builds): `SCENE=dungeon|town`, `SEED=<n>`, `WATCH=0`
(no filling, all at once), `FILL=<seconds>` (how long the filling takes,
6 by default), `SIZE=<w>x<h>` (blocks), `BLOCKTILES=<n>` (a town block's side in road tiles, 6), `ROADFLIP=0` (the road tiles turned the other way round; on by default, so POLYGON_City's dashed edges meet in the middle), `ROADTURN=<degrees>` (the road tile's own turn so its dashes run along the road, 90; 0 = as loaded), `WALK=0` (stay above, for videos), `BENCH=<n>` (solve n seeds of
both scenes first and log how long they take), `AUTO=<seconds>` (a new seed
by itself that long after each one stands, the other scene every second
time; the benchmark suite uses it), `MIST=0` (no mist in the dungeon).
`MAP=1` logs each dungeon's map as characters. `HITCHES=1` logs every frame over 33 ms with the engine parts that took
longest (run it without `KHY_FIXED_DT`, which bakes the bounce light in one
go for screenshots).
The last seed you looked at is kept and the demo opens on it again.

Every dungeon keeps a rule book (task 195, [docs/RULE_BOOKS.md](../../docs/RULE_BOOKS.md)): it has a
start (the entrance) and an end (the far room with the chest), and the engine checks every state a
player can be in before the dungeon is built; a seed that breaks the book is skipped (the log says
why). Footprints on the floor trace the way from the entrance to the end, seen from above. Barred
doors glow in their key's colour; walk over the key (a glowing gem) and its door opens. Cracked rock
with cracks on it needs a bomb: walk over a bag of bombs, press fire to throw one; the red bomb
flower gives you three again every time you come back, so a bomb thrown at the wrong wall never
strands you. The player stands at the entrance as soon as the map is known, also in the top view.
Options: `RULES=static|zelda|diggable|none`, `KEYS=<n>`, `CRACKED=<n>`, `SHORTCUTS=<n>`,
`FALLBACK=refill|spares|crawl`, `ROUTE=0` (no footprints).

The dungeon demo can use the same generator: `KHY_OPTION_LAYOUT=wfc ./khy
demo dungeon` (with `KHY_OPTION_SEED=<n>`).

## Controls

The controls every demo shares (`docs/INPUT.md` "Demo controls"); the bar
at the bottom shows what each button does now.

| What | Controller | Keyboard and mouse |
|---|---|---|
| walk, camera, sprint | left stick, right stick, click left stick | WASD, mouse, Shift |
| a new seed | Y | E |
| the dungeon / the town block | RB / LB | Tab / ` |
| the same seed again | hold Y | R |
| look from above / walk in it | X | F |

## How to make one like it

1. Pick the kit: which pieces, and what each side of each piece is (open
   corridor, wall, road, pavement). One letter per kind of side is enough.
2. Write them as `tiles = {...}` with a weight each (how common) and a
   symmetry (how many turned copies it has).
3. Add what must hold: the border, fixed cells (`map = {...}`), counts, a
   path that must connect.
4. `wfc.start(spec, function(r) ... end)` and build from `r.pieces[cell]`
   and `r.yaw[cell]` (cell = x + (y - 1) * width).

Without the Synty packs plain blocks stand in, and the log lists what is
missing.
