# Dungeon by torchlight

A cellar corridor and a cave hall built from modular dungeon pieces (an
optional paid pack, see Assets below), in near-total darkness (task 133c). You start looking into the
dark; one torch burns on the wall behind you. Turn round, take it (the
same torch as the ones on the walls, burning just as bright in your hand
as on the wall), carry it through the corridor, light the
wall torches and the brazier on the way, and see what the light does:

- **The torch is the light.** Its flame is a point light that flickers and
  moves with your hand. It fades with the square of the distance, as real
  light does (`light.point{inverseSquare = true}`): the wall beside you is
  lit, the far end of the hall is black. There is no other fill light.
- **Ray-traced shadows from the torch** (`light.point{rays = true}`): on a
  graphics card with ray queries the torch's shadows are traced for every
  pixel, sharp near the pillars and from everything in the scene. Without
  ray queries (or with the shadows set to "shadow map") it casts shadow-map
  shadows. The torch's own head and your hand don't shade its light (the
  rays start a little away from the flame, the held torch casts no point
  shadow).
- **Bounced light** (instant light probes, `probes.bake{instant = true}`):
  the torch's light on the walls lights the floor and the ceiling in the
  next frame, as you walk.
- **Haze and mist**: a thin fog glows round the flames; a low mist lies in
  the hall and parts round you.
- **Glowing things**: two gems in the hall glow faintly through their own
  texture (`models.glow(inst, "", colour, true)`), and a small blue light
  beside each lights its facets from one side, so you see a cut stone, not
  a flat glowing outline (round 4, task 133h). (Round 3, task 133g: the
  second was Synty's glowing orb; its glow lit the whole model, a wispy
  shell round the ball as well, which showed as a flat pale purple blob.)
- **Sound**: the torch crackles where it is, the cave drips, the hall
  echoes (reverb zones), dungeon music plays quietly; all of it Kees's own
  recordings through the sound library (no generated sounds).

The level, the torch and every rule are Lua
([scripts/dungeon.lua](scripts/dungeon.lua)); the character is the
starter game's (`games/template/PlayerModule`), built from that folder.

## Run it

```bash
cd build/bin
./demos/dungeon_demo
KHY_ASSETS_DIR=~/Synty ./demos/dungeon_demo     # POLYGON Dungeon, when it is not in assets/synty
KHY_OPTION_TOUR=1 ./demos/dungeon_demo          # walks the tour by itself (for videos)
KHY_OPTION_SHADOWS=maps ./demos/dungeon_demo    # start with shadow-map torch shadows (rays, maps, off)
KHY_SHADOW_RAYS=off ./demos/dungeon_demo        # no shadow rays at all (compare the cost)
```

| Option | Effect |
|---|---|
| `KHY_OPTION_TOUR=1` | takes the torch, lights the corridor's wall torches, the brazier and the hall's, strikes both crate piles; it walks the map's cells round anything solid, moves on after 1.5 s stuck (logs `dungeon: tour stuck`) and logs `dungeon: tour done at N s` at the end |
| `KHY_OPTION_SHADOWS=rays\|maps\|off` | the torch's shadows to start with |
| `KHY_OPTION_COOP=2` | a second player from the start, on half the window (task 179; see "Two players") |
| `KHY_OPTION_SPLIT=stacked` | the two players' views one above the other instead of side by side |
| `KHY_NET=host`, `KHY_NET=join:ADDRESS` | online at once (task 181; see "Online") |
| `KHY_OPTION_NETLOG=1` | online: each friend's body against where the network has them once a second, the world checksum every 5 s |
| `KHY_OPTION_SPAR=1\|auto` | a sparring partner in the hall (`auto`: you fight it by yourself, for videos). Task 196: its body is a powered ragdoll (`ragdoll.*`): a light hit moves the part it lands on, a harder one makes its legs step, a knockdown drops it loose with muscle tone and it gets up by itself; a block leans in and slides back. Every weapon strikes with its edge, face or point (a flat hit does less); RmlUi health bars over both fighters and in the HUD corners. `KHY_OPTION_RAGDOLL=0`: the old clip reactions. Tuning: View > Ragdolls in the editor (Knock down, Light hit and Heavy hit try it without a fight). Task 196b: a hit reaction is back within about half a second (a stagger about a second), turned toward you again; every fall is logged with why; `KHY_OPTION_SPAR_CAM=close` films from 2 m, `KHY_OPTION_SPAR_TRACE=1` logs the ragdoll's state |
| `KHY_OPTION_SPAR_BOT=1` | joined in a sparring host's game: you close in on the partner and swing by yourself (tests, videos) |
| `KHY_OPTION_SPAR_SKIN=1` | on every screen (G811/G1013): blows on the partner land on its own skin, a joined screen claims the hits it sees and the host judges them on the partner's pose at that moment (see "Online"); bruises stay where blows met the skin |
| `KHY_OPTION_PREFAB=1` | puts a copy of the `wall_torch` prefab (prefabs/wall_torch.prefab.json: glow light, flame, crackle, `fire` origin, `grip` socket) in front of the camera from the editor and picks its glow light; a second copy from `prefab.spawn` moves after two seconds and its grip follows (scripts/prefab_show.lua, docs/EDITOR.md "Prefabs") |
| `KHY_OPTION_INTERACT=1` | puts a plain torch in front of the camera from the editor and picks its `grip` grab point: the Interactions section shows its tags and shapes from `interactions.json` and the scene a ghost hand round the handle; the log says what `interact.*` reads (scripts/interact_show.lua, docs/EDITOR.md "Interactions") |
| `KHY_OPTION_SURFACE=1` | puts a wall piece (the plain torch without the pack) in front of the camera from the editor, picks it, frames it and turns on Show faces: the Surfaces section lists its materials and textures, the scene marks its faces' fronts green and backs red; `KHY_OPTION_SURFACE_TEXTURE=<file>` also paints it with that texture (scripts/surface_show.lua, docs/EDITOR.md "Surfaces") |
| `KHY_OPTION_GENERATED=1` | makes a WFC level beside the camera with `gen.place` (the plain torch stands in for pieces not installed), picks one of its walls and looks down on its cell: the Generated by section names the generator, seed, stage, rule and WFC tile (scripts/generated_show.lua, docs/EDITOR.md "Generated by") |
| `KHY_OPTION_GENERATED=1 KHY_OPTION_BLUEPRINT=1` | the same level for the one building model (docs/EDITOR.md "One building model"): nothing is tagged and the work light is left to the run; `blueprint.remove` takes the picked wall out of the blueprint (top plan: red dashed, 3D: gone) and `scene.regenerate` makes the level again with the wall still out |
| `KHY_OPTION_LAYOUT=gen` | the rule book's dungeon (task 210, docs/DUNGEON_RULES.md) instead of the drawn map: `KHY_OPTION_TIER=easy\|medium\|hard\|epic`, `KHY_OPTION_SEED=<n>`, `KHY_OPTION_PLAYERS=<n>`, `KHY_OPTION_RUSTY=<0..1>`. scripts/rule_book.lua plays what the rule book put there: doors you hold and push or pull with the stick (locked ones budge and the bubble says "Locked. We need a key."; rusty ones burst open when you run into them), keys, the seal and its two halves, bars that open when their room is done (every foe down, every puzzle torch lit, the crate on the plate, the guard lured out), bombs for cracked and hidden walls, chests, the boss or the treasure. Noise goes only through open ways (`hearing.*`): foes and the guard hear footsteps, knocks, bashes and bombs. Foes, the guard and the boss are stand-ins until real enemies come |
| `KHY_OPTION_RULES_SHOW=doors\|stealth` | with `LAYOUT=gen`: plays by itself for the videos. `doors`: a plain door pushed open, a locked one tried (the bubble), opened with its key, a rusty one tried and bashed in (the log gives the run-up's speed). `stealth`: a knock on the guard's window door; he comes, opens it ("Hm? Who's there?"), steps out, gives up ("Must have been rats.") and goes back; the log gives each level heard and each alert. Both carry a lantern light so the video shows something without the torch |
| `KHY_OPTION_AIR_SHOW=1` | with `LAYOUT=gen`: teleports through every room, one a second, and logs `room air: ...` for each (task 178). `scripts/room_air.lua` gives each room its air: a room tagged `mist` (the hard ones and the boss) is full of mist, 2.2 m, over your head; a room with intensity .35 and up has it to the knee, 0.5 m; the rest and the corridors only wisps, 0.12 m. The mist eases to the new height in about a second. The damp rooms (full or knee) drip from their middle. "Mist in the hall" off, or `MIST=0`, switches it all off |
| `KHY_OPTION_WALL_TURN=180` | turns every wall piece round (if the pack's walls face the wrong way) |
| `KHY_OPTION_SCONCE_TURN=180` | the same for the wall torches |
| `KHY_OPTION_HELD_TORCH=<piece>` | carry another POLYGON_Dungeon piece as the torch, e.g. `SM_Prop_TorchStick_01` (default: the wall torches' own `SM_Prop_Torch_Ornate_01`) |
| `KHY_OPTION_FLAME=top` | the torch flames on the head's rim and 8 cm up, as before task 133k (default: in the head, the middle of its top tenth, 3 cm up) |
| `KHY_OPTION_MIST=0` | no mist in the hall, whatever the setting says (to weigh its cost). The torch's shadow rays stay on: after 4 s the log says `dungeon: at 4 s: mist off, shadow rays khy, torch shadows rays, ray pass X ms` (task 133j) |
| `KHY_OPTION_AT=hall` | starts in the hall with the torch in hand and every light lit, looking north: one fixed view to weigh costs (not with the tour) |
| `KHY_OPTION_CAM=<shot>` | the camera keeps to one close shot the whole run, with the tour too (task 133j): `feet` (his feet from the side at floor height), `hand` (the torch in his hand), `side` (him from 3.5 m to his right: the flame while he runs), `gem`, `walltorch` and `walltorch_side` (a lit wall torch in the hall from the front and the side), `props` (the props nearest the torch's flame where they meet the floor, from the flame's side; task 133k: the bones in the far corner were too dark to see) |
| `KHY_OPTION_CLOSE=1` | as `AT=hall`, then each close shot for 3 s (feet, props, gem, walltorch, walltorch_side, hand); the log gives each one's frames, `dungeon: close shot gem: script frames 241-420, still at 390`, for `KHY_SHOTS` |

The pack is looked for in `assets/synty` (as every Synty demo). Each piece
is measured when it loads, so the grid follows the pack's own sizes, and
where things sit is measured on the pieces' vertices, not their boxes
(`models.walkTop`, `models.centreAt`, khy/ModelShape.h):

- **The floor** is sunk so the face you walk on is at the height of the
  floor's collider, where the character's feet and every piece stand (round
  4: the tiles stood on it, a tile's thickness too high, so feet, crates
  and bones sank into them). The log says by how much
  (`dungeon: floor: tiles sunk ...`).
- **The flames** sit on the top of each torch's head (the middle of its top
  tenth), on the wall and in your hand alike (round 4: they sat on the
  middle of the torch's box, beside the torch).
Without the pack plain stone blocks stand in, the torch is a plain stick
([models/torch.obj](models/torch.obj)), and the log says once which pieces
are missing (`dungeon: N POLYGON_Dungeon pieces missing`).

## Controls

The controls every demo shares (`docs/INPUT.md` "Demo controls"); the bar
at the bottom shows what each button does now.

| What | Controller | Keyboard and mouse |
|---|---|---|
| walk, camera, sprint | left stick, right stick, click left stick | WASD, mouse, Shift |
| take the torch, light a wall torch or the brazier | Y | E |
| put the torch away / take it out | X | F |
| strike with the torch (breaks the crates) | R2 | left click |
| torch shadows: ray-traced, shadow map, off | RB / LB | Tab / ` |
| start again (all lamps out) | hold Y | R |

What you can do is shown on the thing itself (task 207): near the torch a dot
on it and "E  TAKE" by the crosshair, near a wall torch or the brazier while
your torch burns "E  LIGHT", at a barred door "E  OPEN" (the pickup callout,
`docs/CALLOUT.md`). The hands do it: the right hand goes to the torch's stick
on the wall and takes it there; to light a lamp it holds your torch's flame
to the lamp's and the lamp catches when they meet (0.45 s); a door gets the
left palm as it opens. Walk up to a wall and the free hands go flat on it,
both, or the left one while the torch is out (`player.gestures{wallPush}`).

The Settings menu (Esc, then the Game tab) has the demo's own settings:
torch brightness, torch reach, flame flicker, the hall's mist and how many
of the wall torches nearest you cast shadows. The engine's own ones
(ray-traced shadows, bounced light, light in the air) are on the Graphics
and Effects tabs.

## Two players (split screen)

Task 179. Play it with a friend on one screen: start the dungeon as usual
(keyboard and mouse, or a controller), then the friend presses **A** on a
second controller (the toast says "Controller connected: press A to join").
They walk in beside you with a torch of their own and the window splits in
two, side by side, each half following its player. If you play on a
controller, the friend can join on the keyboard with **Enter**.

- Each player reads only their own devices (`khy::LobbyModule::applyInput`
  gives every InputModule player its own controller or the keyboard), so
  one player's buttons never move the other.
- Each has their own body (the starter player's procedural mannequin) and
  camera; both light the lamps (interact) and break the crates (strike).
  "Start again" (player 1) brings both back to the start.
- On a split screen the engine leaves out what only works for one view:
  shadow rays (the torches cast shadow-map shadows), the volumetric mist,
  screen-space reflections and bounced light, TAA and FSR. That keeps two
  views at about the cost of one.
- `KHY_OPTION_COOP=2` brings player 2 in at the start (on the first free
  controller; without one they stand still, for pictures), and
  `KHY_OPTION_SPLIT=stacked` puts the views one above the other.
- Code: [Coop.h](src/Coop.h) / [Coop.cpp](src/Coop.cpp) (the joins, the views, the
  `coop.*` Lua table) and the end of scripts/dungeon.lua (the partner's
  torch). The second player is the same `starter::PlayerModule` as the
  first, a second instance on input player 2 (`inputPlayer`,
  `deferStart`, `start()`).

## Online (with a friend on another PC)

Task 181. On the title menu, **Play > Host online**; on the friend's PC (same
network or the same VPN) their title menu shows **Join Kees** under Play: one
press and they walk in at the start with a torch of their own. Or from the
command line: `KHY_NET=host` on one, `KHY_NET=join:ADDRESS` on the other (the
pause menu also has Host online and Leave the online game). Up to four players,
each PC with its split-screen partner too.

- **The host's dungeon.** A joiner builds the host's layout, seed and fight
  (`KHY_OPTION_LAYOUT`, `SEED`, `SPAR`, `FOE`, `FOE_BUILD` are the host's): if
  theirs differs, the log says `building the host's dungeon` and the scripts load
  again with the host's.
- **The host's world.** The lamps and the brazier, the barred door across the
  corridor (interact opens it: it slides up), the two small gems (one on the
  chest, one among the bones: walk over one to take it; the bar counts them),
  the torch on the wall and the crates are the host's. A joiner asks the host
  and it happens when the host says so, on every screen; whoever got there first
  gets the gem. The crates break along the host's cuts (the engine's replicated
  breakables). A joiner arriving late is sent everything that happened so far.
  Nothing needs two players.
- **Your friends' bodies** are your own player (the starter game's), driven by
  what the network says: they walk, run, jump and carry their torch like you
  (Online.h). Their torches light the dungeon on your screen too: the flame goes
  onto their torch right after their hand moves it (`online.onHeld`), and when
  the lamps already hold all 14 lights with shadows a script can make (the wfc
  layout has more lamps than that), a friend's torch borrows the light of the
  unlit wall torch farthest away (task 181b).
- **Nobody stands in anybody** (task 181b). Every player's body is solid to the
  others' (`RigidWorld::CharacterDesc::solidToCharacters`): you bump, you never
  pass through, and on split screen too. A joiner steps aside from whoever stands
  at the start before the others see it, and is only shown to them once it stands
  in the host's dungeon (after building the host's layout it is put at that
  dungeon's start).
- **The sparring partner** (`KHY_OPTION_SPAR=1` on the host) is the host's: its
  mind, its health and every hit are decided there. A friend's swing is pressed on
  the host and tested against where the partner stood when the friend's screen
  showed it (a hit history of the last second, so 100 ms of lag doesn't make you
  miss); every hit, swing and fall goes to everyone, and the partner reels or
  falls on your screen only when the host says it was hit.
- **Hits on the skin** (G811/G1013, `KHY_OPTION_SPAR_SKIN=1` on every screen). The
  partner's blows land on its own skin (one piece per bone, `combat.body {skin = true}`),
  not on the capsules' air round its arms. A joined screen claims each hit it sees
  on the partner as that screen draws it (`combat.skinTouch`): the piece, the point
  in the piece's own space and the moment (`net.drawTime`). The host keeps the
  partner's pose for every tick of the last second (`combat.skinRecord`), judges the
  claim on the pose of that moment (`combat.skinJudge`) and logs how far apart the
  two poses put the point: `spar: limb claim from NAME: piece N at tick T (M ms before
  now): taken, seenOff X mm, skinOff Y mm`, and every 10 claims `spar: limb claims N,
  taken T, seenOff average X mm, largest Y mm`. A taken hit leaves a bruise on every
  screen at that spot of the skin (`combat.skinPoint`), which stays there as the
  partner moves. The host's partner is a powered ragdoll and a joined screen plays it
  from clips, so the two poses are not the same during a reel: that is what seenOff
  measures (docs/NETWORKING.md "Limb hits").
- **Checking it.** Both screens log the same `dungeon: online world vN checksum
  XXXXXXXX` for every change of the world (and every 5 s with
  `KHY_OPTION_NETLOG=1`, which also logs each friend's body against the
  network, where their torch flame sits, and how close the two closest bodies
  came each second). Feel a bad connection with `KHY_NET_LAG=100 KHY_NET_LOSS=5`.
  Crates the host broke before you joined break here too, also when your screen
  first built its own dungeon and then the host's.
- Code: [Online.h](src/Online.h) / [Online.cpp](src/Online.cpp) (players, bodies, the
  `online.*` Lua table), scripts/dungeon.lua "online" (the world),
  scripts/sparring.lua "online" (the fight). Lesson:
  docs/lessons/network/friends-body-is-your-player-driven-by-the-wire.md.

## How it is made

- The map is a grid of letters at the top of `dungeon.lua` (`#` rock, `.`
  floor, `L` a wall torch, `F` the brazier, `P` a pillar...). Every floor
  cell gets a floor tile and a ceiling slab; every side that meets rock
  gets a wall piece, its inner face on the cell's edge. Invisible static
  boxes give the character the walls to bump into.
- Every light is made when the level is built and switched off, the torch
  first, so the engine's four point-shadow maps go to the torch, the
  brazier and the lit wall torches nearest you (twice a second).
- The held torch: `player.hold(model, {grip = 0.3})` puts it in the
  mannequin's right hand (khy/Equipment.h: the palm measured on the skin,
  the fingers closed round the handle, the arm up by IK);
  `player.onHeld(fn)` gets the torch's top and the middle of its head right
  after the body has placed it each frame, and moves the flame, its light
  and its crackle there (task 133k: read in the script's update, the
  position is a frame old and the flame trailed the torch). The flame
  burns in the head (the middle of its top tenth's vertices), on the wall
  and in the hand; `KHY_OPTION_FLAME=top` puts it on the rim as before.
  A wall piece with a bracket (SM_Prop_Torch_Ornate_02) is carried without
  its wall plate and bracket (khy::modelHeldTrim).
