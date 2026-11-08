# Destruction demo

Break things the way they really break. Walk up (WASD, mouse to look,
first person; V switches to third person) and pick a scene and a tool in
the panel (F3).

| Scene | What's there |
|---|---|
| Walls: throw a steel ball | A brick wall, a concrete wall, a brick wall in a steel frame (the bricks next to the frame stay stuck to it), a plank wall and a glass pane. Every wall carries its own weight: knock its bottom out and what stood on it comes down. |
| Shooting range | Brick, concrete, planks, glass, two steel plates and light crates. |
| Wrecking ball crane | A three-floor concrete frame building with brick walls and a tower crane beside it: turn the boom, run the trolley out and in, pay the rope out and swing the 2.5 t ball into it. |
| Implosion | A four-floor frame with charges on the columns of its two bottom floors: three cuts up each column, the core first, then the outside a moment later, so it drops onto its own footprint. |
| Jackhammer: street | A stretch of street, asphalt on gravel on packed soil, right in front of you: hold fire and look down to break the asphalt into lumps and dig into the gravel. |
| Stunt car: shopfront | A shop with a glass front 20 m ahead and a car 10 m behind you aimed at it: launch it, the window dices (tempered glass), the car carries on, crumples on the back wall and goes through it. |

| Tool | Key | Pad |
|---|---|---|
| Steel ball (thrown) | 1 | d-pad left |
| Pistol, 9 mm at 380 m/s | 2 | d-pad up |
| Rifle, 7.62 mm at 850 m/s | 3 | d-pad right |
| Jackhammer (within 2.5 m) | 4 | d-pad down |
| Throw / fire | left mouse (hold for the guns) | RB |
| Rebuild the scene | R | X |
| Crane: turn | J / L | d-pad left / right (in that scene) |
| Crane: trolley out / in | I / K | Y / LB |
| Crane: rope up / down | U / O | d-pad up / down |
| Set the charges off | G | Y |
| Launch the car | fire | RB |

Bullets fly for real (`kke::Projectiles`, docs/BREAKABLES.md "Bullets,
holes and dents"): they drop, go through planks and glass, stop in brick,
bounce off steel and concrete at a shallow angle and push light things.
Each hit leaves a hole (a decal that stays on the piece it hit and goes
with it when it falls; a crack on glass; a smaller scuff where a shot
glanced off), knocks chips off stone and brick (small rigid
bodies), puffs dust in the material's colour, throws sparks off steel,
and wears down the bonds round it: a few shots chip a brick loose, a
burst cuts a hole through planks. Steel plates dent where they're hit
(`kke::Dents`). The ball throws dust and chips where it lands.

## Settings (panel)

Ball speed and mass, bullet damage (x the bonds' wear) and push (x the
momentum handed over), toggles for chips and holes, and the holes' size. Per scene: the
wrecking ball's mass and the crane's turn speed; the charges' power, the
delay between the core and the outside and how many floors are charged;
the jackhammer's blows per second and power; the car's speed, mass and how
much it crumples. The stats line
gives the module's own time against 16.7 ms a frame at 60 fps.

## For tests and recordings

| Variable | What it does |
|---|---|
| `KKE_DESTRUCT_SCENE=0..5` | Start in that scene (walls, range, crane, implosion, street, car) |
| `KKE_DESTRUCT_TOOL=0..3` | Ball, pistol, rifle, jackhammer |
| `KKE_DESTRUCT_AUTOFIRE=N` | Fire every N frames where the view points (the range: round the six targets, a little off each time; the car scene: launch; the jackhammer: held, aimed 50 degrees down), and log a line every 120 frames |
| `KKE_DESTRUCT_DETONATE=N` | Set the charges off at frame N |
| `KKE_DESTRUCT_CRANE=m/s` | Run the crane's trolley out by itself |
| `KKE_DESTRUCT_PROFILE=1` | Log where a frame's CPU time goes (physics step, breakables, meshes, the demo) every 30 frames and on any frame over 8 ms |
| `KKE_DESTRUCT_DEBUG=1` | Log every shot and hit, the hammer's blows, the car's contacts and the buildings' held pieces |

Made from the starter game template (games/template/README.md):
PlayerModule walks you round, DestructionDemoModule holds the scenes and
tools, scripts/game.lua lays the yard.
