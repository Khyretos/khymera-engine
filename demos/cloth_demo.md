# Cloth and hair

Scenes of things that are soft and thin:

- six fabrics falling on tables and flying as banners
- a bed made of three layers of cloth
- a hammock and a tennis net catching balls
- a runner in a cape going through a curtain
- a hair catalog: every hair type from 1A to 4C, and an afro, a puff, a
  high-top fade, a twist-out, bantu knots, box braids, cornrows, locs and
  two-strand twists, on heads turning in the wind
- a stress test that shows what cloth costs
- Faces: the same body in the same shirt and long hair twice, moving the
  same. On the grey stand cloth and hair feel a ball and capsules (the
  usual way), on the orange stand the body's real faces (one exact shape).
  The shirt is tinted red where it is inside the drawn body (hair points
  inside are small red dots), and the panel counts them
- Dent: the same steel plate twice, a ball presses the same dents into
  both. Left the usual way (one wrap): the dents are only drawn, the silk
  and the blocks stay on the old top. Right with its real faces: they sink
  into the dents
- Hits: the same grid of strikes at the same body twice. Left it answers
  from hit boxes (a ball and capsules), right from its real faces. Each
  answer is checked against the drawn triangles: green landed on the skin,
  red landed in the air or inside the body, yellow went through. On the
  right the struck triangle itself is tinted; on the left (hit boxes,
  whose answer is not on a triangle) a small dot marks it
- Raid: eight players in shirts and long hair fight 24 enemies among
  crates and flying stones. Four players (blue shirts) are dressed the
  usual way, four (orange shirts) on their real faces; red tint where a
  shirt is inside a body, and the sign in the middle counts the points

Cloth never passes through cloth, not even through itself, and hair never
goes into the head. That is the engine's default, and a panel switches it
off so you can see and time the difference.

The demo teaches:

- cloth on Jolt soft bodies and the engine's clipping protection
  ([docs/CLOTH.md](../../docs/CLOTH.md))
- fabric presets, and a fabric shader with weave, sheen and thread gloss
- guide-strand hair drawn on the GPU ([docs/HAIR.md](../../docs/HAIR.md))
- skinned cloth with back-stops, colliders only cloth sees, and wind
- a settings panel that works with a controller

Start here for capes, flags, curtains, bedding, sails, nets, trampolines,
hair and fur, or any game where something soft has to meet something
solid without clipping. Everything is built from simple shapes, so no
Synty assets are needed.

## Run it

The executable is `cloth_demo` (`khy_add_game(cloth_demo ...)` in
[CMakeLists.txt](CMakeLists.txt)). The root `CMakeLists.txt` only adds it
when `KHY_ENABLE_JOLT` is on, which is the default.

```bash
cmake --build build --target cloth_demo
cd build/bin
./demos/cloth_demo
KHY_SKIP_INTRO=1 KHY_CLOTH_SCENE=hair ./demos/cloth_demo       # straight to the hair
KHY_BENCHMARK=1 ./demos/cloth_demo                              # tours every scene and records frame times
```

| Variable | Effect |
|---|---|
| `KHY_CLOTH_SCENE=fabrics\|bed\|nets\|cape\|stress\|hair\|tailor\|faces\|dent\|hits\|raid` | Start in that scene |
| `KHY_CLOTH_FACES_MARKS=0` | Faces and Raid: without the red tint and dots |
| `KHY_CLOTH_RAID_TRACE=<from>:<to>` | Raid: each orange player's points inside, every sign update between those steps (the log has both signs' numbers once a second anyway) |
| `KHY_CLOTH_PROTECTION=full\|basic\|off` | Start with that protection |
| `KHY_CLOTH_WIND=<m/s>` | Wind speed (default 4, and 3 in the hair scene) |
| `KHY_CLOTH_COUNT`, `KHY_CLOTH_RES` | Stress scene: sheets, vertices per side (default 16, 24) |
| `KHY_HAIR_GUIDES`, `KHY_HAIR_PER_GUIDE` | Hair scene: guide strands per head, hairs drawn per guide (default 160, and 0 = as the style draws) |
| `KHY_CLOTH_FOCUS=0\|1` | Between sub-steps search only near recent contacts (1, default) or everywhere (0); also the "Sub-steps only where it matters" toggle |
| `KHY_CLOTH_REST_SUBSTEPS=0..3` | Sub-steps once all the cloth lies still (default 0 = all of them; 3 is the count to try). While it is set it wins over the "Sub-steps while layers only rest" slider, which then only shows it (docs/CLOTH.md, "Fewer sub-steps at rest") |
| `KHY_HAIR_MOTION=0..1` | Hair scene: hair physics, 1 natural (default), 0 solid (no simulation) |
| `KHY_HAIR_HEAD_MOTION=0..2` | Hair scene: how much the heads turn and nod (default 1; 0 = still, to watch hair come to rest; set `KHY_CLOTH_WIND=0` too) |
| `KHY_HAIR_VOLUME=0..1`, `KHY_HAIR_COHESION=0..1` | Hair scene: the Volume and Cohesion sliders' start (default 0) |
| `KHY_HAIR_DETAIL=0.05..1` | Hair scene: the share of hairs drawn (default 1, 0.5 on phones), for phones and slow GPUs |
| `KHY_HAIR_SHOW=types34\|styles\|braids\|types12\|classic` | Hair scene: the catalog's page (default types 3 and 4) |
| `KHY_HAIR_STYLES=4c,afro` | Hair scene: exactly these heads, from `hairStyleNames()` and `hairstyleNames()` |
| `KHY_CLOTH_GPU=0\|shared` | Search for cloth pairs on the CPU only, or on the graphics queue (docs/CLOTH.md, "On the GPU") |
| `KHY_CLOTH_GPU_CHECK=1` | Search on the GPU and the CPU and log any difference |
| `KHY_CLOTH_TOUR=1` | Visit every scene for 14 s each (on by itself under `KHY_BENCHMARK`; the stress scene's drop every 5 s no longer keeps it there) |
| `KHY_CLOTH_TIMING=1` | Log where the cloth time goes every 60 updates (docs/CLOTH.md, "Where the time goes") |
| `KHY_CLOTH_CHECKSUM=60` | Log a hash of every cloth and hair vertex every 60 steps: two builds with the same hashes from the same `KHY_SEED` simulate the same, bit for bit |

Rebindings are saved to `cloth_demo_input.json` (the name passed to
`InputModule` in [main.cpp](src/main.cpp)).

In the Fabrics scene a silk sheet also falls over a round tub in front of the tables. The tub is a loose body with
an exact shape (`RigidWorld::Shape::DistanceMap`), so the sheet sinks into it and lies on its real faces
(`Settings::mapClothOnFaces`, on by default). `KHY_CLOTH_ON_FACES=0 ./demos/cloth_demo` shows the usual way: the
sheet lies flat across the tub, on its wrap.

## Controls

Every demo uses the same layout, the usual third-person one ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)). The bar at the bottom of the screen says what each button does right now, with the picture of the button for the keyboard or the controller in your hands, and lights a button up while it is pressed. What they do here:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Move the view | W A S D | left stick |
| Turn the camera | right-drag | right stick |
| Move faster | hold Shift | click the left stick |
| Camera closer / further | wheel | d-pad up / down |
| Next / previous scene | Tab / ` (left of 1) | RB / LB |
| Drop the cloth again | left click | R2 |
| Start the scene again | R | hold Y |
| Clipping protection: Full, Basic, Off | F | X |
| Gusts on / off | E | Y (a quick press) |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

The demo hangs its own jobs on the shared actions in [ClothDemoModule.cpp](src/ClothDemoModule.cpp) through `khy::DemoControlsModule` (`onPress`, `items`, `scenes`, `prompt`); rebindings are saved next to the demo and the pause menu's Controls page has Reset.

The settings panel (RmlUi, on the right) has the scene, the protection,
the wind, each scene's own settings, and a Cost section. The Cost section
shows the physics step, the protection pass and the mesh rebuild, the
contacts and undone crossings, and for hair the guide and hair counts and
the upload. The hair scene also has "Hair physics" (1 natural, 0 solid:
no simulation, the hair turns with the head as styled) and "Hair detail"
(the share of hairs drawn), both live, for slower devices. F1 shows the engine's developer panels.

## The scenes

| # | Scene | What to look at |
|---|---|---|
| 1 | Fabrics | Satin, leather, wool, denim, cotton and silk (left to right). Each is dropped on a little table, and each flies as a banner in gusty wind. Silk floats down last and drapes softest. Denim and leather fold stiffly. The weave (twill, satin, knit) shows up close. |
| 2 | Bed | A wool blanket, then a silk sheet (2.5 s), then a denim throw (5 s): layers on layers, folding on themselves. This is the hardest case for the protection ([CLOTH.md](../../docs/CLOTH.md), "Known limit"). |
| 3 | Nets | A hammock catching balls, and a tennis net stopping shots at 15 to 21 m/s. |
| 4 | Cape | A runner with a satin cape running through a linen curtain. The cape is skinned to the body, and back-stops keep it off the back. |
| 5 | Stress | Sheets of cotton over balls, dropped again every 5 s. Set the count and resolution in the panel. |
| 6 | Hair | A hairdresser's catalog on heads that turn, nod and now and then shake, in gusting wind. Show picks the page: types 3A to 4C (ringlets to tight coils that shrink and spring), hairstyles (afro, puff, high-top fade, twist-out, bantu knots), braids and locs (box braids, cornrows, locs, two-strand twists), types 1A to 2C, or the classic long, wavy, curly and short. Set the guides per head and the hairs drawn per guide in the panel. |
| 7 | Tailor | A T-shirt made from its pattern ([CLOTH.md](../../docs/CLOTH.md), "Making clothes"): the flat front and back sewn shut on a mannequin, shoulders first, then welded and worn while the arms go down (and up, with "Arms down" off). The panel's Tailor section has the fabric, room round the body, sleeve, length, neckline dip and sewing time; "Sew again" (or drop again) makes it anew. |

## How it works

### Startup and the frame

[main.cpp](src/main.cpp) sets the `studio` mood (an even light, which fabric
reads best in), then adds the modules: input, RmlUi, an orbit camera with
controller controls, `ClothDemoModule` and the `DemoPanelModule`.
`ClothDemoModule::init` reads the variables, builds the first scene, then
defines the input actions and the panel.

Each scene is a new `khy::RigidWorld` (`clear()`), so nothing of the last
scene lingers in Jolt. `fixedUpdate` runs at 60 Hz. It sets the wind
(steady or gusting: two slow waves and a flutter), runs each scene's
events (the bed's later layers, the nets' balls and shots, the runner, the
heads), then steps the world. `update` rebuilds the cloth meshes from
`clothPositions` and `clothNormals`, and sends each head's guide strands
to its `HairRenderer`. `render` and `renderShadow` draw it all.

### Cloth

`addCloth` passes a `ClothDesc` to `RigidWorld::addCloth` with the protection
chosen in the panel. Changing the protection rebuilds the scene, because
tethers and back-stops are built with the cloth. Sheets are drawn with
`DynamicMeshRenderer::drawCloth` (the fabric shader, both sides). Nets
are threads with no triangles, so `updateMeshes` builds a ribbon per
thread, facing the camera and at least a pixel wide.

- **Fabrics:** `clothFabric(name)` presets. The drapes get
  `ClothDesc::wind = 0.1` (sheltered, to show how each fabric falls). The
  banners are pinned along their top edge and get the full wind.
- **Bed:** boxes for the frame, mattress, headboard and pillows. The
  blanket is 46 x 46 vertices, the sheet 32 x 32 and the throw 22 x 22,
  added as the scene runs.
- **Nets:** `clothNet` grids pinned along their frame. `contactMass`
  makes the hammock (8 kg) and the tennis net (5 kg) feel as heavy as
  their frame holds them, so a ball stops instead of punching through.
- **Cape:** the runner's torso, legs and arms are kinematic capsules with
  `clothOnly` set, moved every step (`stepRunner`). The cape is skinned to
  the torso with `maxDistance` 2 m and a 1 cm back-stop, and its top edge
  is pinned. `setClothJoints` passes the torso matrix each step.

### Hair

`buildHair` makes a head per style on the catalog's page (the panel's
Show: types 3 and 4, hairstyles, types 1 and 2, or the classic four), with
skin tones and hair colours varied along the row. Each head is three
things:

- a kinematic sphere with `clothOnly` set: only cloth and hair feel it
- a static neck capsule, and solid shoulders
- a `HairDesc` from `hairstyleOnHead` (160 guides, off the face): the
  type, and for a hairstyle its cut (`lengths`) and ties

`stepHeads` turns each head about its neck (yaw, nod, tilt, and a quick
shake now and then). It then moves the sphere with `moveKinematic` and
calls `setHairJoint` with the head's matrix. The world does the rest: the
strands' roots follow the head, the strands swing and blow, and the
sphere and shoulders keep them out.

Drawing: a `HairRenderer` per head is built once from the `HairDesc`. Every
frame `update` passes it `hairPositions` and the head matrix, and the GPU
builds the hairs around the head's 160 guides (32 or 40 each), and for
types 3 and 4 the coils round every hair. The head mesh paints the scalp
the hair's root colour near every root, so no skin shows between hairs
(but the parts between bantu knots do), and paints the high-top's fade.
Under braids, cornrows and locs it paints only where they lie on the
scalp (the rest pose's pieces within a braid's width of it), so the parts
between them and the skin between cornrows show; those heads get a finer
mesh for it.

### The panel and the input

`buildPanel` makes one section per concern. Rows that belong to one scene
hide with `sectionIf`. The scene and protection choices are `Ref`s that
read the live value, so a key press shows in the panel too. `readInput`
turns the actions into scene changes, drops and toggles.

## Design decisions

- **One solver for cloth and hair: Jolt's soft bodies.** They already
  collide with every rigid body and character in a `RigidWorld`, and they
  run on the job system. FEMFX (volumes of tetrahedra) suits neither thin
  sheets nor strands.
- **No clipping by default.** Kees's rule: clipping is off unless a
  developer turns it on to save time. So `ClothProtection::Full` is the
  default, and the demo can show Basic and Off side by side on the same
  scene.
- **Hair is distance constraints, not rods.** Cosserat rods were tried:
  a quick head turn could flip a strand's rest curve upward, because
  nothing turns the first rod's twist with the head. Distances have no
  twist to lose, and cost 2.5 times less ([HAIR.md](../../docs/HAIR.md)).
- **Simulate a few, draw many.** 160 guides a head are simulated. The
  thousands of hairs are built on the GPU, so their only CPU cost is the
  0.1 ms upload.
- **Everything visible is anti-aliased without tricks.** Threads and
  hairs are at least a pixel wide, and the weave fades to its average
  where a thread gets smaller than a pixel. There is no dithering and no
  temporal accumulation.
- **A new world per scene.** It is simpler than removing everything, and
  nothing from one scene can wake or slow another.

## Tuning

| What | Where | Effect |
|---|---|---|
| `clothFabric(...)` presets | [engine/src/Cloth.cpp](../../engine/src/Cloth.cpp) | density, stretch, shear, bend, drag, thickness, look of each fabric |
| `hairStyle(...)` presets | [engine/src/Hair.cpp](../../engine/src/Hair.cpp) | length, segments, curl, coils, shrinkage, bend, hold, drawn hairs of each type |
| `hairstyleOnHead(...)` | [engine/src/Hair.cpp](../../engine/src/Hair.cpp) | each hairstyle's type, cut and ties |
| `drape.wind = 0.1` | `buildFabrics` | how sheltered the table drapes are |
| grid sizes (28 x 28 drapes, 46 x 46 blanket...) | each `build*` | detail against cost (cost grows with vertices) |
| `contactMass` 8 and 5 kg | `buildNets` | how hard the hammock and net stop balls |
| `maxDistance` 2, `backStop` 0.01 | `buildCape` | how far the cape may swing, how close to the back it may come |
| `m_hairGuides` 160, `m_hairsPerGuide` 0 (the style's) | panel, `KHY_HAIR_*` | simulation cost against how full the hair looks |
| `m_hairMotion` 1, `m_hairDetail` 1 | panel, `KHY_HAIR_MOTION`, `KHY_HAIR_DETAIL` | CPU and GPU cost against how the hair moves and how full it is |
| shake and turn amplitudes | `stepHeads` | how hard the heads move (the panel's Head motion scales them) |
| gust waves | `fixedUpdate` | how the wind varies |

## Engine features it uses

| Feature | Header / module | Doc |
|---|---|---|
| Cloth, fabrics, clipping protection | `khy/Cloth.h`, `RigidWorld::addCloth` | [CLOTH.md](../../docs/CLOTH.md) |
| Hair: guide strands, styles, scalp | `khy/Hair.h`, `RigidWorld::addHair` | [HAIR.md](../../docs/HAIR.md) |
| Clothes from sewing patterns | `khy/Garment.h` | [CLOTH.md](../../docs/CLOTH.md) |
| Hair drawn on the GPU | `khy/HairRenderer.h` (`shaders/hair.*`) | [HAIR.md](../../docs/HAIR.md) |
| Rigid bodies, kinematic and cloth-only colliders | `khy/RigidWorld.h` | [MOVEMENT.md](../../docs/MOVEMENT.md) |
| Meshes drawn from code, fabric shader, sphere impostors | `khy/SphereImpostors.h` (`DynamicMeshRenderer`, `SphereImpostorRenderer`) | [CLOTH.md](../../docs/CLOTH.md) |
| Settings panel with controller support | `DemoPanelModule` | [DEMO_PANEL.md](../../docs/DEMO_PANEL.md) |
| Rebindable actions, button prompts | `InputModule`, `khy/InputMap.h` | [INPUT.md](../../docs/INPUT.md) |
| Mood: sky, light | `Application::setMood` | [MOODS.md](../../docs/MOODS.md) |
| Benchmark recording | `KHY_BENCHMARK`, `BenchRecorder` | [BENCHMARKS.md](../../docs/BENCHMARKS.md) |

## Assets

None: shapes and the `studio` mood only.

## Make a game like this

1. **Copy the folder.** `cp -r demos/cloth_demo games/my_game`, rename the
   target and namespace, and add `add_subdirectory(games/my_game)` inside
   an `if(KHY_ENABLE_JOLT)` block in the root `CMakeLists.txt`.
2. **Give your character a cape or hair.** A cape: copy `buildCape`
   (a grid pinned at the top, skinned to the torso, `setClothJoints`
   every step). Hair: copy one head from `buildHair` and `stepHeads`, and
   use your character's head bone matrix as the head matrix.
3. **Give cloth something to lean on.** Put `clothOnly` capsules on the
   limbs that cloth should feel. Characters from `addCharacter` already
   carry one, so walking into a curtain pushes it aside.
4. **Pick fabrics and styles.** Start from a preset, change the colour,
   and change one behaviour number at a time.
5. **Budget it.** Keep a cape around 16 x 20 and a blanket around 32 x
   32. Use 100 to 200 hair guides per head. Use Basic protection for
   background cloth that never folds onto itself. Check the Cost section,
   or `khy_bench --filter cloth_` / `hair_`.
6. **Read next:** [CLOTH.md](../../docs/CLOTH.md),
   [HAIR.md](../../docs/HAIR.md), [DEMO_PANEL.md](../../docs/DEMO_PANEL.md).

Pitfalls the code shows:

- Move kinematic colliders with `moveKinematic` (not `setTransform`) once
  the scene runs. A teleport gives the cloth no velocity to react to, and
  it can end up inside.
- Call `setClothJoints` or `setHairJoint` every step, before `step`,
  with the same matrix the collider got. Otherwise cloth or hair lags one
  step behind its body.
- Changing the protection means rebuilding the cloth: tethers and
  back-stops are part of it.
- Paint the scalp the hair's colour. At any density there are gaps
  between drawn hairs.

## Files

| File | What is in it |
|---|---|
| [main.cpp](src/main.cpp) | The application, the mood and the module list |
| [ClothDemoModule.h](src/ClothDemoModule.h) | The module, the scene list, pieces, solids, balls, the runner, heads |
| [ClothDemoModule.cpp](src/ClothDemoModule.cpp) | The scenes, the wind, the runner and the heads, mesh rebuilds, drawing, input and the panel |
| [game.json](game.json) | Marketplace manifest (id, title, tags, modules) |
| [CMakeLists.txt](CMakeLists.txt) | The executable, its shaders and the UI files copied next to it |
