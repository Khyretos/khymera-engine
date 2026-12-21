| `KHY_OPTION_SIGN_OVERLAP=1` | G904 proof (scripts/material_site.lua): one script sign stands 45% of the way from the camera to the material range's big sign it looks at, so it covers that sign on the screen; with the back row behind the big signs, both orders of the two sign sets are in one picture. The nearer sign must always be on top. Logs `sign overlap:` once |
# Destruction demo

Break things the way they really break. You walk round in third person
(V: first person) with the tool in your hands; the bar at the bottom says
what each button does with it. Scenes and settings: the panel (F3).

## Run it

```sh
cd build/bin
./khy demo destruction
KHY_ASSETS_DIR=~/Synty ./khy demo destruction    # the Synty packs, when they are not in assets/synty
KHY_DESTRUCT_SCENE=2 ./khy demo destruction      # start at the crane (every switch: "For tests and recordings")
```

The guns, grenades, C4, the breaker and the crane are Synty's POLYGON_BattleRoyale and POLYGON_Construction
models, looked for in `assets/synty/` or `KHY_ASSETS_DIR`; a missing one is a block of the same size.

## The scenes and tools

| Scene | What's there |
|---|---|
| Walls: throw a steel ball | A brick wall, a concrete wall, a brick wall in a steel frame (the bricks next to the frame stay stuck to it), a plank wall and a glass pane. Every wall carries its own weight: knock its bottom out and what stood on it comes down. |
| Shooting range | Brick, concrete, planks, glass, two steel plates and light crates. |
| Wrecking ball crane | A three-floor building with brick walls (steel columns and girders under the floors, "Steel frame building" in the panel; off: the concrete frame) and a tower crane beside it (Synty's POLYGON_Construction tower crane and wrecking ball when the pack is installed, yellow boxes without it). In the cab the camera goes round the crane like a third-person camera (the mouse turns it, the wheel brings it in) and the stick moves the ball the way the camera looks; pay the rope out and swing the 2.5 t ball into the building. |
| Implosion | A four-floor frame with charges on the columns of its two bottom floors: three cuts up each column, the core first, then the outside a moment later, so it drops onto its own footprint. |
| Jackhammer: street | A stretch of street, asphalt on gravel on packed soil, right in front of you, the breaker standing on it: hold fire and it pounds the street under its chisel; walk it over what you want broken. The camera swings to your side so you see the chisel (panel: "Side view while hammering"). Every stone it sits on breaks (tests/test_demolition.cpp). |
| Breach: C4 a house | A brick house on steel posts under a steel ring beam and a concrete roof, crates inside, the C4 in hand: walk up to a wall, a green charge shows where one would stick; stick up to 4, then the detonator (in your left hand) sets them off after a beep. The hole is blown into the room, the middle to dust, and is clear to climb through; the steel stays. |
| Stunt car: shopfront | A shop with a glass front 20 m ahead and a car 10 m behind you aimed at it: launch it, the window dices (tempered glass), the car carries on, crumples on the back wall and goes through it. |

| Tool | In your hands |
|---|---|
| Steel ball | Thrown with the throw animation; hold aim to see its arc and where it lands. |
| Pistol, 9 mm at 380 m/s | Synty POLYGON_BattleRoyale SM_Wep_Pistol_Heavy_01, one shot a press. |
| Rifle, 7.62 mm at 850 m/s | SM_Wep_Rifle_Assault_01, left hand under the handguard. |
| .50 rifle, 12.7 mm at 890 m/s | SM_Wep_Sniper_Heavy_01: through glass and brick, dents steel deep, kicks hard. |
| Jackhammer | Synty POLYGON_Construction SM_Tool_Concrete_Breaker_Jackhammer_01 (and its bit) standing in front of you, both hands on its handles; it lifts and drops onto its chisel with every blow. |
| Grenade | SM_Wep_Grenade_01, thrown (pin click, throw animation); it beeps faster and faster, then goes off (2.5 s fuse, 48 shrapnel fragments flown like bullets). |
| C4 | SM_Prop_C4_01, stuck where the green one shows (within reach, up to 4); the detonator (SM_Item_WalkieTalkie_01) sets them off. |
| Sledgehammer | POLYGON_Construction SM_Tool_Hammer_Sledge in both hands, upright by the right shoulder; fire swings it level, alt fire (right mouse, L2) overhead onto the ground or a slab, the face onto where the crosshair is (within 1.9 m of the chest; further, it swings through the air). The same swing Kreative Destruction and Chaos Buddies use (khy/TwoHandTool.h, khy/TwoHandBody.h), the grips Kreative Destruction's editor gave the model; each blow is the engine's real crack (khy::RigidBreakables::crackHit, as first person and Chaos Buddies): deeper on the same spot each hit, and about the fifth breaks the pieces out. [Sledge.cpp](Sledge.cpp). |

Guns: the muzzle flashes and lights the walls, a spent case flies out of
the right side and rings on the ground, the camera kicks, and a bright
streak shows the bullet's whole path each frame (khy::ShotTrails), its
head a glowing dot. "Game speed (slow motion)" in the panel slows the
world down so you see the bullets themselves fly. Hits: a hole decal (a
crack on glass), dust and chips (or sparks off steel) from the particle
library, and the sound of what was hit. Blasts: a fireball, a flash, a
boom, the camera shaken and scorch marks round them.

When a pack file is missing, a block of the same size stands in and the
panel says which (the guns, grenade and C4 come from POLYGON_BattleRoyale,
the breaker and the walkie-talkie from POLYGON_Construction, both under
assets/synty). Grips, muzzles, the breaker's handles and chisel tip are
found on the meshes themselves (khy/HandheldFit.h), so another pack's
guns are held the same way. The breaker's two grips are measured on their
own points (centre, tilt, thickness); the arm IK gets the wrist that puts
each palm on top of its grip (khy::Equipment::handFor), the fingers close
round the grips until they touch them (khy::wrapFingers), and when the
handles are out of reach you lean over the breaker from the waist, never
faster than a person can (task 132e, docs/lessons/animation/hold-a-tool-by-its-grips.md).
The chisel stands on the highest thing under its whole foot (a ray down
its middle and six round its edge, khy_destruct::chiselRest), steps up onto
a lump at once and drops into its hole no faster than falling, so it is
never drawn inside the street (task 189,
docs/lessons/destruction/chisel-rests-on-top.md). `KHY_DESTRUCT_DEBUG=1`
logs a `chisel:` line with how far the tip is from that surface.

Bullets fly for real (`khy::Projectiles`, docs/BREAKABLES.md "Bullets,
holes and dents"): they drop, go through planks and glass, stop in brick,
bounce off steel and concrete at a shallow angle and push light things.
Each hit leaves a hole (a decal that stays on the piece it hit and goes
with it when it falls; a crack on glass; a smaller scuff where a shot
glanced off), knocks chips off stone and brick (small rigid
bodies), puffs dust in the material's colour, throws sparks off steel,
and wears down the bonds round it: a few shots chip a brick loose, a
burst cuts a hole through planks. The piece a bullet hits wears too:
once it has taken enough (its material's toughness x its size) it
crumbles into smaller pieces cut from its own shape (one rifle shot or a
few pistol shots for a brick, the .50 takes the pieces round it too);
before that every hit takes a little out as dust. A hole on a piece that
crumbles moves onto what was behind it. Loose pieces that land
hard (7 m/s, a panel slider) break up again, down to 5 cm. Steel plates dent where they're hit
(`khy::Dents`). The ball throws dust and chips where it lands.

## Fracture modes (task 220c)
Two stone pillars with a thin waist low down. Throw the ball at each column high up: the left one breaks where the ball lands; the right one knows its natural ways of breaking (fracture modes, `khy/FractureModes.h`, Sellán et al. 2023, [docs/BREAKABLES.md](../../docs/BREAKABLES.md)) and gives at its waist, so its column falls in one piece.

## Material range (task 220)
The last scene stands a sample of every material the engine knows (`khy/MaterialLibrary.h`, [docs/MATERIALS.md](../../docs/MATERIALS.md)) in a row, each with a sign saying what it is, what it weighs and how it breaks. Each breaks its own way: tempered glass bursts all at once, plain glass breaks where it is hit, wood splits along its grain into long pieces, car glass cracks but hangs in its steel frame on its film, and steel, aluminium and Kevlar are plates on a post that dent where they are hit (aluminium deepest). The panel (F3) says what the middle of the screen is made of in every scene.

## Controls

Every demo uses the same layout, the usual third-person one ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)). The bar at the bottom of the screen says what each button does right now, with the picture of the button for the keyboard or the controller in your hands, and lights a button up while it is pressed. What they do here:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Walk | W A S D | left stick |
| Camera | mouse | right stick |
| Sprint | hold Shift | click the left stick |
| Camera closer / further | wheel | d-pad up / down |
| Tool: steel ball, pistol, rifle, jackhammer, .50 rifle, grenade, C4, impact grenade, sledgehammer | X or Q / Z, keys 1-9 | d-pad right / left |
| Next / previous scene | Tab / ` (left of 1) | RB / LB |
| Use the tool: one throw or one shot a press; hold for the jackhammer; stick a C4 charge | left click | R2 |
| Aim (closer, narrower view; the throw's arc for the ball and the grenade) | right mouse | L2 |
| Set the charges off (C4: the detonator beeps, then they go; implosion) | F | X |
| Get in / out of the crane cab (crane scene); in the cab the left stick (WASD) moves the ball the way the camera looks, the mouse turns the camera round the crane, R2 / left click lowers, L2 / right mouse raises | E | Y (a quick press) |
| Jump | Space | A |
| Rebuild | R | hold Y |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

The demo hangs its own jobs on the shared actions in [DestructionDemoModule.cpp](DestructionDemoModule.cpp) through `khy::DemoControlsModule` (`onPress`, `items`, `scenes`, `prompt`); rebindings are saved next to the demo and the pause menu's Controls page has Reset.

## Settings (panel)

Ball speed and mass, bullet damage (x the bonds' wear) and push (x the
momentum handed over), toggles for chips and holes, and the holes' size. Per scene: the
wrecking ball's mass, its look (round or heavy) and the crane's turn speed; the charges' power, the
delay between the core and the outside and how many floors are charged;
the jackhammer's blows per second (8: you see each one) and power, the breaker's distance from your feet, the hand squeeze (how far a palm presses into a grip) and the lean limit (how far you bend over it); the game speed (slow motion); the grenade's fuse and
power; the breach hole's width; the speed at which loose pieces break up
and how much a piece takes before it crumbles; the car's speed, mass and how
much it crumples. On the street, "Things bend when hit (FEM wake zones)" (on) with the zone margin,
the cage size, the awake-tetrahedra budget, "Bake dents back in when settled" (on) and the depth of dent
the brick wall breaks at. "Real fracture: cut where it is hit" (on) cuts new
pieces at each hit (docs/BREAKABLES.md), "Exact pieces (flat cracks)"
(on) makes the walls, houses and shops of exact Voronoi pieces (the frame buildings of the crane and implosion scenes keep voxel pieces: their weight solver settles faster), "Crater size"
and "Smallest piece" size the cut. The stats line
gives the module's own time against 16.7 ms a frame at 60 fps.

## For tests and recordings

| Variable | What it does |
|---|---|
| `KHY_DESTRUCT_SCENE=0..9` | Start in that scene: 0, 1, 6, 8 and 9 are the one open field (ball walls, shooting range = the middle and the default, house to breach, materials, fracture pillars: only where you start); 2 crane, 3 implosion, 4 street, 5 car, 7 slab |
| `KHY_DESTRUCT_PANEL=1` | Start with the panel open (pictures) |
| `KHY_DESTRUCT_TOOL=0..8` | Ball, pistol, rifle, jackhammer, .50, grenade, C4, impact grenade, sledgehammer (with AUTOFIRE it wins over the tool a scene picks; the sledgehammer takes turns, level then overhead) |
| `KHY_DESTRUCT_VIEW=x,y,z,tx,ty,tz` | The camera fixed there, looking at the target (for recordings from a chosen side; the tools aim along it) |
| `KHY_DESTRUCT_WAKE_VIEW=<part of a name>` | Row 29c: the camera fixed on the first bending thing (beam, door, wall) whose mesh name holds it (any case), wherever it was placed or however it lies, from its thin side about 30° down; with `KHY_DESTRUCT_AUTOFIRE` the guns shoot and grenades are thrown from the camera. `KHY_DESTRUCT_VIEW` wins over it. Each thing's world box is in its `wake: ... stands still` log line |
| `KHY_DESTRUCT_AUTOFIRE=N` | Fire every N frames (all the frame numbers here are 60ths of a simulated second, so a benchmark run at 190 fps and a video at 60 fps mean the same moment; `SimFrames.h`) where the view points (the range: round the six targets, a little off each time; the car scene: launch; the jackhammer: held, under the breaker's chisel, or in first person where the view points; on the street the character walks the breaker over it, a second on each spot, 7 spots a row, 5 rows), and log a line every 120 frames |
| `KHY_DESTRUCT_SPEED=s[@from[-to]]` | Game speed (the panel's slow motion, 0.02 to 1) for recordings: `0.05` from the start, `0.05@240` from frame 240 on, `0.05@240-600` back to full speed at frame 600. Below 0.35 the bullets themselves show in flight |
| `KHY_DESTRUCT_HANDCAM=0/1` | A close look at the hands on the breaker's grips, from the side (off by default; the panel's "Close view of the hands"; wins over the side view) |
| `KHY_DESTRUCT_SIDECAM=0/1` | The camera swings to your side while you hold the breaker, looking at the chisel (on by default; the panel's "Side view while hammering") |
| `KHY_DESTRUCT_DETONATE=N` | Set the charges (and any C4) off at frame N |
| `KHY_DESTRUCT_CRANE=m/s` | Run the crane's trolley out by itself |
| `KHY_DESTRUCT_CAB=1` | In the crane's cab from the start, the camera turning slowly round it (pictures of the third-person crane camera) |
| `KHY_DESTRUCT_SWING=m/s[@frame]` | At that frame (90 if not given) push the wrecking ball away from the building; it swings out on its rope and back into it at about that speed, about 3.5 s later (7 or more cuts a crater; 5 only taps it). The ball hangs before the middle of a brick panel, and the camera films that wall from the side, close in, so the crater shows (task 144c) |
| `KHY_DESTRUCT_CHAIN=0/1` | The wrecking ball on a chain of steel links (on by default, task 144d) or, at 0, on the old plain wire (before/after pictures) |
| `KHY_DESTRUCT_CRANE_BALL=1/2` | Which Synty ball hangs on the chain: 1 the round wrecking ball (the default), 2 the heavy pear-shaped one (SK_Veh_Crane_01_WreckingBall_02; also "Ball look" in the panel). Only the look: the ball's body, size and mass stay the same. Without the heavy ball installed the round one hangs, and without POLYGON_Construction the boxes |
| `KHY_OPTION_DESTRUCT_WAKE_ZONES=off` | Row 29c step 2 (WakeThings.cpp, khy/WakeBodies.h): the steel beam, car door and brick wall by the jackhammer street (editor-placed in scripts/editor_placed.json; any copy whose interactions.json entry is tagged `bends`, and `breaks` for one that breaks) stand still until hit. A bullet (deeper for more energy), a sledge blow or a grenade wakes the one it hit as a soft body on a coarse cage (FEMFX, or the cage's springs): it dents, settles in about a second, and sleeps again with the dent baked into its mesh. The brick wall breaks past a 6 cm dent: a breakable of its own model takes its place in the rigid breakables (its shape, turned as it stood, with its picture's colours at its corners), blown out where it was hit. Each one logs a `wake:` line when placed, first woken and broken. `off`: they stand there as still props, as any placed model. Hidden off the street |
| `KHY_OPTION_DESTRUCT_WAKE_OWN_LOOK=off` | Row 29c: a wake thing that breaks is replaced by a plain library-brick wall of its box (before round 3), not by a breakable of its own model. Also what happens when the game has no model looks (no Jolt breakables in ScriptModule) |
| `KHY_DESTRUCT_DIGGER=0/1/drive` | The jackhammer street's excavator with a breaker (row 24, SK_Veh_Excavator_02 + _Breaker_01). The machine is editor-placed (scripts/editor_placed.json, 4 m to the street's left; move, turn or delete it in the editor, hidden off the street): any copy whose interactions.json entry is tagged `breaker`, which also holds its vehicle rig (seat, sticks, swing, boom, stick and bucket joints) and its `tool_mount`, where the breaker hangs. On by default (also "Excavator with a breaker" in the panel); 0 leaves it out (as before). `drive`: headless films: in from the start, it drives onto the street for 2.5 s, then hammers, turning a little, and prints a line every 30 blows. Without POLYGON_Construction there is no excavator (logged) |
| `KHY_DESTRUCT_TOOL_LOOK=<look>` | Which pack files the tools in the hands are (row 26): a look from `data/arsenal.json` ("Battle Royale" the default, "Sci-fi city", "Heist", "Spy kit", "Mech", "Hand breaker"); its "look" field (the editor's Game data) does the same without the variable. Tools a look has no file for, or whose pack isn't on this machine, are the fallback look's; the panel's tools line says which came from where. `KHY_OPTION_DESTRUCT_TOOL_LOOK=off`: the fallback look only (as before) |
| `KHY_DESTRUCT_HITCAM=0` | With `KHY_DESTRUCT_SWING`: keep the normal camera instead of the one on the side the ball hits (`KHY_DESTRUCT_VIEW` also wins over it) |
| `KHY_DESTRUCT_PROFILE=1` | Log where a frame's CPU time goes (physics step, breakables, meshes, the demo) every 30 frames and on any frame over 8 ms |
| `KHY_DESTRUCT_HITSCAN=1` | Guns hit at once along the aim (the panel's Hitscan), for comparing with flown bullets |
| `KHY_DESTRUCT_CONTACTS=1` | Every second: how many bodies are awake and how many contacts were loud enough to be heard (over 0.8 m/s), and the fastest of them (what keeps ringing) |
| `KHY_DESTRUCT_FRACTURE=0/1` | Real fracture off or on (on by default); 0 also brings back the old voxel pieces, for before/after recordings |
| `KHY_DESTRUCT_EXACT=0/1` | Exact pieces off or on, whatever FRACTURE says |
| `KHY_DESTRUCT_FRACTURE_LOG=1` | Log each frame that cuts: hits cut, pieces cut in all, and the time it took |
| `KHY_DESTRUCT_DEBUG=1` | Log every shot and hit, the hammer's blows, the car's contacts and the buildings' held pieces; every second a 'grip:' line with each palm's distance off its grip (mm, minus = pressed in), the lean and the fingers; in the breach scene, what is in the hole's way and how many of 9 rays at chest and head height get through it |

Made from the starter game template (games/template/README.md):
its PlayerModule walks you round (built from games/template, with the
hooks the tools need: arms, hands, a bend from the waist, aim zoom, kick,
shake, a side view), DestructionDemoModule holds the scenes and
tools, scripts/game.lua lays the yard.
