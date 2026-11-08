# Destruction demo

Break things the way they really break. Walk up (WASD, mouse to look,
first person; V switches to third person) and pick a scene and a tool in
the panel (F3).

| Scene | What's there |
|---|---|
| Walls: throw a steel ball | A brick wall, a concrete wall, a brick wall in a steel frame (the bricks next to the frame stay stuck to it), a plank wall and a glass pane. Every wall carries its own weight: knock its bottom out and what stood on it comes down. |
| Shooting range | Brick, concrete, planks, glass, two steel plates and light crates. |

| Tool | Key | Pad |
|---|---|---|
| Steel ball (thrown) | 1 | d-pad left |
| Pistol, 9 mm at 380 m/s | 2 | d-pad up |
| Rifle, 7.62 mm at 850 m/s | 3 | d-pad right |
| Throw / fire | left mouse (hold for the guns) | RB |
| Rebuild the scene | R | X |

Bullets fly for real (`kke::Projectiles`, docs/BREAKABLES.md "Bullets,
holes and dents"): they drop, go through planks and glass, stop in brick,
bounce off steel and concrete at a shallow angle and push light things.
Each hit leaves a hole (a decal that stays on the piece it hit and goes
with it when it falls), knocks chips off stone and brick (small rigid
bodies), puffs dust in the material's colour, throws sparks off steel,
and wears down the bonds round it: a few shots chip a brick loose, a
burst cuts a hole through planks. Steel plates dent where they're hit
(`kke::Dents`). The ball throws dust and chips where it lands.

## Settings (panel)

Ball speed and mass, bullet damage (x the bonds' wear) and push (x the
momentum handed over), and toggles for chips and holes. The stats line
gives the module's own time against 16.7 ms a frame at 60 fps.

## For tests and recordings

| Variable | What it does |
|---|---|
| `KKE_DESTRUCT_SCENE=0/1` | Start in that scene |
| `KKE_DESTRUCT_TOOL=0/1/2` | Ball, pistol, rifle |
| `KKE_DESTRUCT_AUTOFIRE=N` | Fire every N frames where the view points, and log a line every 120 frames |
| `KKE_DESTRUCT_DEBUG=1` | Log every shot and hit |

Made from the starter game template (games/template/README.md):
PlayerModule walks you round, DestructionDemoModule holds the scenes and
tools, scripts/game.lua lays the yard.
