# Wildlife round the town

The crowd demo's town (demos/crowd_demo, [LIVING_TOWN.md](LIVING_TOWN.md))
has a wild edge: a ring of meadow and forest between the town and the
mountains, with a lake, a farm with its paddock and five cottages, and the
animals that live there. It runs on the engine's animal AI (`khy::ai`,
[AI.md](AI.md)), draws the animals with the crowd renderer
([BIG_CROWDS.md](BIG_CROWDS.md)) and stands on the island's terrain, grass,
trees, wind, weather and day ([TERRAIN.md](TERRAIN.md)).

Code: `demos/crowd_demo/src/Wildlife.h/.cpp` (the ring and the animals, pure
CPU), `demos/crowd_demo/data/wildlife.json` (which animals, their models,
clips and numbers), `demos/crowd_demo/scripts/island.lua` (the lake, the
building pads and the grass), `CrowdDemoModule.cpp` (baking, placing,
the panel, the follow camera).

## What lives there

| Species | How many | Where | Its day | Eats | Hunts |
| --- | --- | --- | --- | --- | --- |
| Deer | 24, 3 herds | forest | day | grass | |
| Moose | 4 | round the lake | twilight | grass, water plants | |
| Wild boar | 12, 2 sounders | forest | night | grass, roots, bins | |
| Wolf | 7, one pack | far side, away from the farm | twilight | meat | deer, rabbit, boar, sheep |
| Brown bear | 3 | the hills | twilight | berries, fish, meat, bins | deer |
| Fox | 6 | edge of town | night | meat, berries, bins | rabbit, hens, squirrel |
| Rabbit | 40, 8 warrens | meadows | twilight | grass | |
| Raccoon | 6 | forest | night | bins, berries, fish | |
| Cougar | 2 | forest | twilight | meat | deer, rabbit, boar, raccoon |
| Squirrel | 20, 10 | forest | day | nuts, grass | |
| Beaver | 4 | the lake | night | water plants | |
| Sheep, cows, pigs, horses, hens, geese | 56 | the farm | day | grain, grass | |

The numbers, groups, heights, models, clips and colours are all in
`wildlife.json`; edit it freely. A species whose files aren't installed
still lives (it eats, sleeps, hunts and is hunted), it just isn't drawn,
and the panel's count says so.

The models and clips come from Kees's Unity Asset Store packs (the Malbers
Poly Art Animal Forest Set and polyperfect Low Poly Animated Animals),
unpacked under `assets/unity-store` (or `KHY_UNITY_DIR`). They are never
in the repo. Each species is baked once at start: its model, the clips from
its clip files retargeted onto it by bone name (`khy::withClipsFrom`), the
clip for each crowd action named in the file, scaled to its standing height,
with its colour variants as texture layers.

- **Clip files.** `"clips"` are globs under the packs' folder; `Anims/**/*.fbx`
  takes the subfolders too (a pack that keeps walk and run in `Locomotion/`).
  A file with one take, or a take left with a stock name (`Take 001`,
  `mixamo.com`), is named for its file.
- **Clip names.** The names in `"actions"` come first. After them every clip
  whose name holds the action's word is tried (`walk`; `trot`, `jog`; `run`,
  `gallop`, `sprint`; `idle`; `swim`), going forward first, never a turn,
  start, stop, step back, jump or attack: `Rac_Walk Forward` walks the raccoon
  though the file asks for `Rac_Walk 1`. A species left without idle, walk or
  run logs `wildlife: <id> has no walk clip (...)` with every clip its files
  hold, so the name can be fixed.
- **Slopes.** The body stays level, so on a slope it is lowered until neither
  end's feet float: the ground under its nose and its tail (half of
  `"length"` each way, nose to tail in metres; left out: 1.8 times its
  height).

## A day out there

- **Its hours.** Each species has an activity: day, night, twilight or
  always. Out of its hours an animal walks back to its den and sleeps there.
  Asleep it sees nothing and hears less; a predator's step or a strange
  noise wakes it, a herd mate's doesn't. A starving animal gets up to eat
  whatever the hour.
- **Feelings** (`khy/ai/Emotion.h`): content, playful, curious, lonely,
  afraid and angry, after Jaak Panksepp's core affects. They outlast what
  caused them: a deer that was chased stays jumpy for half a minute, a bear
  that was hurt stays angry, a wolf alone at dusk grows lonely until it
  howls, and the pack answers. Content young play.
- **Food.** Grazers go to the meadows and eat the grass: each mouthful
  shortens the tufts round them (`ScriptTerrain::graze`), and a meadow
  cropped down to a third is closed until it has grown back (all of it in
  ten minutes of real time). Others find berries, nuts and roots in the
  forest, fish and reeds at the lake, grain at the farm, and the bins at
  the town's edge at night.
- **Hunting.** Wolves, the cougar, bears and foxes hunt when hungry. A kill
  is dragged home to the den, the body behind the hunter, and left there as
  meat for the rest of the pack and the young; if home is too far (260 m)
  or the drag takes over two and a half minutes, it is eaten where it lies.
  Every species has a death clip, so a kill falls as the pack animates it.
- **Burrows.** Rabbits and foxes go underground: asleep in the den, or
  bolting into it when scared close to home. Underground they aren't drawn.
- **Rain and storms.** Heavy rain (the engine weather's rain, 0.35 and up)
  or a storm (lightning or a gale) sends the wild out of it, each species as
  its `"rain"` in `data/wildlife.json` says: *shelter* beds down at its den
  (the farm's animals in the barn), *burrow* the same underground (rabbits and
  foxes), *huddle* lies low where it is (moose, cows, horses), *ignore* carries
  on (the beaver, the geese). A starving animal still goes out to eat, a
  hunter with prey in reach still hunts, and anything that frightens it still
  makes it run. They come out again when it is down to a drizzle (under 0.2).
  The census counts those "out of the rain"; `KHY_OPTION_WILD_WEATHER=off`
  turns it off.
- **Births** at dawn bring each species back up to its number, a quarter at
  a time, at its den. Herds and packs start with young among them too.
- **Young** are drawn smaller (45% of their parents' size when born) and grow
  up over 20 real minutes. Until they are six tenths grown they keep to their
  mother: they run when she runs, sleep by her at the den, and she feeds them.
  If she is killed they fend for themselves.
- **People.** The town's walkers near the edge are people to the wild:
  deer keep away, a hungry fox comes closer. Five households live in the
  cottages and walk footpaths (worn into the grass) into town for work and
  errands, over the hills on the island's ground; four farmers work the
  paddock among the animals, early and late shifts, every day.

Every animal has a card (`Wildlife::profile`, `khy::LifeProfile` as the
town's people have, row 31b): its species, its age (young and how grown, or
grown), its den, what it's doing, its day, how it reacts to rain, its needs
(hunger, thirst, tiredness) and its mood, read from the sim when asked.

The chronicle in the panel tells what happened: "18:40 the wolves howl as
the light goes", "16:08 a fox dragged a squirrel home to its den".

## The panel and the camera

"Wild edge" (town scene): wildlife on or off, how many (25 to 300% of each
species' number), hunting, kills dragged home, births at dawn, the clock,
what a frame of it costs, grass eaten and meadows open, Follow an animal
(what it is, how it feels, what it's doing and why, its needs, its day),
the count per species and the latest happenings.

The follow camera (people and animals) swings round lamp posts and trees,
or comes in closer, so nothing stands between it and who it follows.

The Free camera (Camera row, or `KHY_CROWD_VIEW=free`) flies anywhere:
W A S D to move, Q and E down and up, Shift faster, right-drag to look,
middle-drag to slide, the wheel to zoom.

| Variable | |
| --- | --- |
| `KHY_WILD=0` | the town alone |
| `KHY_WILD_DENSITY=<percent>` | how many of each species (100) |
| `KHY_WILD_FOLLOW=1` | start following an animal |
| `KHY_UNITY_DIR=<folder>` | where the Unity packs are unpacked |

## What it costs

184 animals: about 0.4 ms of each 16.7 ms frame at 60 fps on the cloud
Xeon (perception ten times a second, decisions four times, movement every
frame); real numbers come from soucouyant. On the GPU an animal costs what
a townsperson does (BIG_CROWDS.md).

## Not yet

- Interiors for the town's shops and flats (POLYGON City has none).
- Ragdolls for animals without a death clip (every species here has one).
