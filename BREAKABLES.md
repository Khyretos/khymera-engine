# Breakables: any prop bends and breaks

`khy::Breakables` (`khy/Breakables.h`) turns a prop you placed from a
model pack (a Synty crate, a barrel, a lamp post, a bottle) into a
physics object that bends and breaks the way its material would: wood
splinters, stone breaks into chunks, glass shatters from where it was
hit, ceramic breaks into shards, metal dents and bends and stays bent.
The prop keeps its own mesh, UVs and texture; what you see is the model
itself, cut and bent.

With FEMFX in the build (`KHY_ENABLE_FEMFX`, on in the `everything`
presets) pieces bend before they break. Without it, but with Jolt (every
other desktop and Android build), the same `make()` cuts the prop into
rigid pieces that break on Jolt instead (see "Without FEMFX" below):
nothing bends, metal stays whole, everything else breaks the same way.
With neither, `make()` returns 0 and the prop stays as it was.

## How it works

1. The prop's triangles are voxelized into tetrahedra
   (`khy::voxelizeToTets`), within a budget (`maxCells`, 80 by default:
   480 tets, a good prop on min-spec hardware).
2. The material's fracture pattern cuts the tets into pieces
   (`khy/VoronoiFracture.h`, `bakeFracture`): splinters along the grain
   for wood, clusters of cells for stone, radial cracks from the hit for
   glass. Metal isn't cut; it bends (FEMFX plasticity).
3. The mesh is glued to the tets (`embedTrianglesInPieces`), so each
   piece carries its own part of the model; where a piece breaks off,
   the new faces are filled from the texture (`interiorFillFromTexture`).
4. FEMFX simulates it (`PhysicsModule`). Every frame `update()` redraws
   the props that moved from their tets (`deformEmbedded`); props asleep
   cost nothing. Jolt bodies (ragdolls, cars, balls) reach it through
   `PhysicsBridgeModule`.

It settles under its own weight for `armAfterSeconds` (2 s) before it
can break, so a prop never cracks just from being placed.

At most `breaksPerStep` parts split in one physics step (2 by default;
G245). A split builds its pieces' meshes in that step, 2 to 4 ms a part,
and five glass panes breaking together cost 22 ms in one step (G261).
Past the limit a part splits in the next step, longest-waiting first,
still collecting the borders it overloads meanwhile, so a big break is
spread over a few steps and the same world breaks the same way. Set it in
the editor's Game settings > Breaking (game.json `"physics":
{"breaksPerStep": 2}`, 0 = no limit), the Physics panel's "Breaks per
step" slider, or `PhysicsModule::setBreaksPerStep`;
`KHY_PHYSICS_BREAKS_PER_STEP` overrides it for before/after runs.

In a game with FEMFX, terrain.* ground and voxel.* blocks also get Jolt
bodies, so players, cars and Jolt pieces stand on them (G389). FEMFX does
not see that ground as a box (`PhysicsBridgeModule::ignore`), so FEMFX
pieces fall exactly as before. Game settings > Breaking > "Ground collides
(Jolt)" turns it off (game.json `"physics": {"terrainCollision": false}`,
read at the start).

## Use it

```cpp
#include "khy/Breakables.h"

// init():
m_breakables = std::make_unique<khy::Breakables>(app);

// after placing a prop:
khy::BreakKind kind;
if (khy::guessBreakKind("SM_Prop_Crate_01", kind)) {   // -> Wood
    khy::Breakables::Options o;
    o.kind = kind;
    o.seed = instance * 2654435761u;  // same seed, same pieces
    o.maxSize = 3.0f;                 // trees and houses stay as they are
    std::string stats;
    m_breakables->make(instance, m_models->transform(instance), o, &stats);
}

// update(), every frame:
m_breakables->update();
for (auto lost : m_breakables->lost()) { /* physics dropped it: give it its collider back */ }

// shutdown(), while PhysicsModule is still there:
m_breakables->clear();
```

`restore(instance)` makes it a plain prop again (Build mode in the
sandbox), `remove(instance)` forgets it when the prop is deleted.

## Guessing the material from a name

`guessBreakKind(name, kind)` reads a file or mesh name word by word
(`SM_Prop_Crate_01`, `woodenCrate`): material words first (glass, wood,
metal, steel, stone, rock, ceramic, pottery...), then objects (crate,
barrel, chest, fence: wood; bottle, window: glass; car, barrier, sign,
lamp, pole: metal; rock, statue, wall piece: stone; vase, plate, pot:
ceramic). It returns false for what shouldn't break and for names that
say nothing: ground, floor, road, terrain, water, grass, plants,
buildings and roofs, interiors, cliffs, characters, effects and cloth.

`breakPreset(kind)` gives each kind's material, fracture pattern, piece
size and whether it bends; `breakKindFromId("wood")` reads the id a level
file stores.

## Options

| Option | Default | What |
|---|---|---|
| `kind` | Wood | what it's made of |
| `overridePattern`, `pattern` | off | another fracture pattern than the kind's own |
| `chunkScale` | 1 | x the kind's piece size |
| `toughness` | 1 | x the stress it takes to break |
| `maxCells` | 80 | voxel budget (6 tets each) |
| `seed` | 1 | the pieces (same seed, same cracks: networked games agree) |
| `texture` | | the instance's texture override |
| `armAfterSeconds` | 2 | settling time before it can break |
| `maxSize` | 0 (any) | refuse props whose longest side is more than this, metres |
| `anchorTall` | true | tall, thin props (taller than 2.5x their footprint) are held at their foot so they bend there |
| `allowToppling` | false | let a tall prop that breaks into pieces (a tree as splinters) stand free and topple |

## What it refuses, and why

It leaves a prop as it was (and logs why) rather than make something
that looks wrong:

- a skinned or empty model;
- bigger than `maxSize`;
- a tall prop that would break into pieces: pieces can't be pinned, so
  it would fall over the moment it's armed (unless `allowToppling`);
- one model that is several separate things (a scatter of small rocks):
  the tets would join them into one solid and stretch triangles between
  them;
- a mesh the tets can't hold: a triangle more than 6 cells outside the
  voxel shell (thin decorations far from the body) would stretch into
  streaks when it moves.

A prop sunk into the ground is lifted to stand on it first.

Tall solid metal (a lamp post, a flag pole) is anchored at its bottom
layer of tets and made 10 times stiffer, with a 20 times higher yield,
so it stands up straight and only bends when something hits it hard.

## Without FEMFX: rigid pieces on Jolt (ENG-F34)

`khy::RigidFracture` (`khy/RigidFracture.h`) is the chunk-and-bond model
of NVIDIA Blast (BSD-3), written for our tets and Jolt: the pieces the
material's pattern cut, a bond wherever two pieces touch (as strong as
the area they share), and each bond's health. `khy::RigidBreakables`
(`khy/RigidBreakables.h`) drives Jolt with it:

1. The pieces that still hold together are one Jolt body, a compound of
   their convex hulls (pulled 5 mm in, so neighbours don't overlap).
2. Every contact (from `RigidBodyModule::frameContacts`) is a hit: the
   approach speed times the reduced mass of both bodies (the ground
   counts as immovable) is the impulse. Bonds within the reach take all
   of it in the inner half and less towards the edge (Blast's min and
   max radius), divided by their area.
3. When bonds break, each group still holding together becomes a body of
   its own where its part of the old one was, moving as that part moved.
   A moving body that broke it pushes the pieces it struck along (at most
   at its own speed); landing on the ground doesn't throw them up.
4. Those bodies are ordinary Jolt bodies: they knock crates over, pile
   up, and a group can break again when something hits it (or it lands
   hard). Single pieces go on the debris layer while they fall
   (characters pass through, so a crumbling floor drops the player
   instead of throwing them); once a piece has lain still for
   `Options::solidAfter` (0.4 s) and is at least `solidMinSize` (6 cm)
   across, it is solid: characters stand on it and step over it, rays
   and pick-ups see it (Kees 2026-11-24; tests/test_rigid_breakables.cpp
   "RubbleAtRestIsSolidToCharactersAndRays"). Gravel stays walk-through.
   Past `maxDebris` (600; the phone's settings 250) or `maxBodiesPerObject` (500) pieces
   are removed: resting before moving, out of view before in view (`setTrimView`, the
   camera shown), small before big (by halvings of volume), old before new. A piece whose
   longest side is at least `debrisKeepSize` (1 m; game.json `physics.debrisKeepSize`,
   editor Game settings > Physics "Pieces always kept") is never removed: the cap is passed
   by those pieces only (G1029: KD phone P41, a baked wreck starts near the phone's cap with
   every piece as old as the bake, and its roof slab vanished during a sledge hit next door,
   leaving its skylight panes in the air; tests/test_debris_trim.cpp; `KHY_TRIM_BY_SIZE=0`
   = the oldest resting piece, as before). A removal starts no new weight solve (only loose
   pieces go). Only pieces a break made count: a part that was its own body when it was
   built (a shed's roof sheet, a box) is never counted or removed (G450).

Strengths per material, N s per m² of bond: glass 120, ceramic 250, wood
400, stone 1500; metal doesn't break. Same cut, same hits: the same
pieces on every machine (`RigidBreakables.TheSameShotBreaksTheSameWay`).

Lua's `breakable.box` uses it too when the game has no FEMFX
(`khy/ScriptBreakables.h`): the box is drawn from the pieces' outside
faces, and the broken insides appear (a shade darker) only where two
pieces have come apart. Glass and ice go through the translucent pass.
`model = <id from models.load>` draws a model instead (fitted to the box's size, with its own pictures) while the box is whole: a vase
is a vase until it breaks, then it falls into bits of the vase itself (the model's triangles voxelized, each outer face of a piece takes the picture of the surface nearest it, broken faces its colour). A model that is not closed falls back to box pieces. Other players see the plain box.
An `sv_` script's boxes are replicated: every player gets the same box,
and it breaks into the host's pieces (docs/NETWORKING.md "Breakables").
`breakable.ball` is FEMFX only; throw a `physics.sphere` instead.

Not done on this path: bending (metal, wood that gives before it
splits), and `Breakables::Options::anchorTall` (tall pieces can't be
pinned, so tall props are refused unless `allowToppling`, as with FEMFX).

## Weight and supports: columns, frames, collapse

`RigidBreakables::Options::structural` makes a breakable carry its own
weight (`khy/StressSolver.h`, the idea of NVIDIA Blast's stress solver,
written anew; RayFire's "unyielding" and connectivity ideas, learned
from, nothing copied):

- Pieces marked `anchor` (or the bottom row, `anchorBottom`) are held by
  the world: the standing part is a static Jolt body, so it doesn't sway,
  sink or slide. Whatever loses every path of bonds to an anchor becomes
  a moving body and falls.
- Every frame or two, the solver finds the force and torque each bond
  needs to hold the standing part still under gravity, split into
  pressing, pulling, sliding, bending and twisting. A bond carrying more
  than its material's `StressLimits` gives (the worst first, at most
  `maxStressBreaks` a step), and the next solve finds who takes its load.
  Knock out a column and the slab over it hangs off the other columns'
  joints until those bend too far, then it comes down.
- `khy::makeStructure(parts, materials, options)` builds one from boxes
  (`StructurePart`: centre, size, material, anchor, piece size): each box
  is cut into pieces (or kept whole: a steel beam), and boxes are bonded
  wherever their faces meet. `structureMaterial()` has stone, concrete,
  brick, wood, steel and glass (density, hit strength, and limits in MPa).
- Where two materials meet (stone on a steel frame) the bond holds
  `mixedGrip` (1.5) times harder, so a wall blown out of its frame
  leaves stone stuck to the steel (`Structure.StoneStaysStuckToItsSteelFrame`).
- `setStrengthScale(x)` weakens everything (a fire): below 1 it may give
  under its own weight.
- `blast(point, impulse, radius, push)`: with `push` (m/s) the pieces that
  came loose are thrown away from the point. Without it a blast only
  breaks bonds, and loose bricks in a frame just stay stacked where they
  were (they do stand on each other); a wall needs a real push for a hole.

Lua: `breakable.structure{parts = {...}}` (per part `grain = "x"|"y"|"z"`; `exact = true` and `fracture = true` for wood that splinters along its grain, games/kreative_destruction/scripts/hut.lua; with `fracture`, `smallest` (m, the pieces at the hit, default 0.04) and `growth` (m bigger per m away, default 0.45) set how coarse a hit cuts: KD's concrete slab uses bigger ones for chunks), `breakable.sturdiness(id, x)`,
`breakable.stress(id)`, `breakable.standing(id)` (volume still held up and volume made with) (docs/api/lua/breakable.yaml; recipe
docs/cookbook/recipes/collapse.lua). Rigid kind only, and local for now
(not replicated).

Cost, a hall of 2 pillars, a slab and a steel beam (63 pieces, 178
bonds) on the cloud CPU: 0.34 ms worst step and 0.008 ms average while it
stands; 2.7 ms worst on the step it collapses (bodies split), 0.07 ms
average, against 16.7 ms a frame at 60 fps. Tests: tests/test_stress_solver.cpp,
tests/test_structures.cpp.

The melt demo's block carries its weight the same way, voxel bricks for
pieces (demos/melt_demo/README.md "Carrying its weight").

### What rests on it and leans on it (G697)

Hits are not the only outside loads: a body at least
`RigidBreakables::sustainedLoadMass` kg heavy (default 100; Lua
`breakable.steadyLoads(kg)`, 0 off) that rests on or leans on a structure's
fixed pieces pushes on them for as long as it touches. The physics world
reports the push (`RigidWorld::watchLoads` / `contactLoads`): a vehicle's
wheel on a piece gives its own impulses (Jolt's suspension and tyre lambdas);
any other dynamic body gives its contact impulses, worked out from its change
of momentum over the step less gravity's (and less its wheels'), shared among
what it touches by how much each faces the push, so a drum half on the
ground puts half its weight on the floor. A body asleep on a piece keeps
pushing. Each push goes to the chunk of the piece nearest where it touches,
eases in over `sustainedLoadEase` (0.15 s) and enters the weight solve as an
external load (`StressSolver::loads`, carried like the piece's own weight);
a change over `sustainedLoadStep` (500 N) starts a new solve once the one
under way is done. A bond gives when weight + push beats it: an 8 t roller
drum standing on a wooden floor breaks it without a blast
(tests/test_rigid_breakables.cpp
`AHeavyBlockRestingOnABeamBreaksItOnceSteadyLoadsCount`).

Cost: one load per touching body per step, inside the existing solve; the
bodies touching a watched piece have every touch noted in the contact
callbacks (profile zones `RigidBreakables.loads`, stress solve as before).
Characters (Jolt's CharacterVirtual) are not bodies and push nothing here.
A body held by joints counts the joints' pull as contact push [theory].
`KHY_CONTACT_LOADS=0` turns it off (the before for A/B runs); with
`KHY_BLAST_LOG=1` a "steady loads" line once a simulated second.
`KHY_LOAD_TRACE=1` (developer builds) says why a push does or doesn't count, twice a
simulated second: each vehicle's wheels (what they stand on, watched or not, suspension,
drive and side force), and each heavy body touching a watched piece (new, counted, or why
not), its momentum change less gravity and less its wheels, and the share each touch gets.

### Giving way fast once it is clearly overloaded (G1019)

A blast that takes out a building's ground-floor columns leaves the floor
above hanging on joints that each carry tens of times their limit. The
weight solve is iterative; with breaks waiting for a fully settled solve,
a house in the middle of coming down (nearly a mechanism, so the solve
settles slowly) lost one joint every half second and the upper storey
stood in the air for seconds (KD meteor house: 62% still standing 9 s
after the charges). Two things change that, both on by default:

- `RigidBreakables::stressEarlyMargin` (1.5): a joint may break before
  the solve has settled when it carries more than `margin x
  sqrt(residual / stressEarlyResidual)` times its limit, `stressEarlyResidual`
  0.02 of g. The less settled the solve, the clearer the overload must
  be; a lightly damaged house whose worst joint is near its limit still
  waits for the settled answer.
- `RigidBreakables::stressBurst` (2): for `stressBurstSeconds` (1.5 s)
  after a joint breaks, that building's weight solve gets this many times
  its iterations a step (and the shared `stressWorkPerStep` grows to
  match), at most `stressBurstLongest` (5 s) per run of breaks, so a
  building that keeps cracking can't hold the extra work forever.

Game settings: game.json `"physics": {"weightBurst": 2, "weightEarlyMargin": 1.5}`,
in the editor's Game settings > Physics rows "Weight after a break" and
"Break before settled" (0 there = off). `KHY_WEIGHT_FAST=0` turns both
off for an A/B (the before). `RigidBreakables::earlyStressBreaks()`
counts the joints that broke early.

Measured on the cloud CPU [proven, cloud model; PC film owed], a house
shaped like KD's meteor house (15 x 7.5 m, two brick storeys, timber
floors) with its front ground-floor strip blown (6 charges of 400 000):
before, 62% of the upper storey still standing 9 s later; now all of it
down 3.5 s after the first charge, and the weight solve took 0.7 s of
CPU over 10 s instead of 1.0-1.5 s. The brick bench houses (4, G616
layout) end the same (70% standing), first weight break at 51 steps
instead of 156; weight solve 1757 ms over 10.5 s instead of 1648 (+7%).
A house hit too lightly to fall (350 000, radius 3) stays up either way,
its solve 34% dearer while it cracks. Tests: tests/test_weight_collapse.cpp.

### Coming to rest

A heap of hull pieces does not stop by itself: after an implosion, 50
lumps lay pressed 2-10 cm into the ground under tonnes of slab, the heap
shook and crept a few centimetres a second, and 378 bodies were still
awake 30 s later, each knock a new contact (an impact sound: Kees heard
2840 in two minutes) and each awake body physics time. Jolt only lets a
body sleep when everything it touches is still, and here nothing ever
was. So `RigidBreakables` watches its loose pieces' mass-weighted speed
(the square root of 2 x their kinetic energy / their mass): once it has
stayed under `Options::settleSpeed` (0.15 m/s) for `settleAfter` (2 s),
all of them but those faster than `settleFlying` (0.75 m/s) are put to
sleep at once (`RigidWorld::sleep`). A blast, a bullet or anything
landing on them wakes them as usual, and they settle again. The
implosion's heap now sleeps 10 s after the charges and costs nothing
after that. `settleAfter = 0` turns it off. Test:
tests/test_demolition.cpp "TheRubbleGoesQuietAfterTheImplosion".

That alone was not enough (task 132b). On soucouyant the same heap came
down another way (another compiler and thread count: a heap of hulls is
chaotic) and rocked at 0.2-0.4 m/s for 83 s, 12 t slabs on 200 kg lumps,
each step's contacts putting back the energy the last step took out, and
any one piece sliding off the heap faster than `settleFlying` started the
2 s wait again for all 370. It played 20-60 impact sounds a second. Now:

- **What still slides or falls stays awake.** The heap sleeps when its
  mass-weighted speed has been low for `settleAfter`; pieces faster than
  `settleFlying` are left awake to land, and wake only what they hit.
- **Calming.** The heap is *down* once its speed is under
  `settleCalmSpeed` (0.6 m/s). `settleCalm` (0.5 s) after that its loose
  pieces lose their spin, their sideways and their upward speed at up to
  `settleDamping` (8 per second, reached over a second). Downward speed is
  left alone: a piece toppling off the heap still falls at the speed of
  gravity, it just doesn't bounce or rock.
- **A cap.** `settleMax` (2 s) after the heap came down, whatever is
  slower than `settleFlying` sleeps anyway (not in the half second after a
  break: a piece that just came loose starts at rest, maybe in mid-air,
  and is falling by then). `forcedSettles()` counts these.
- In the 5 s after a settle, the few pieces a late lander wakes get half
  the waits.

`settleCalm = 0` and `settleMax = 0` turn each off. Test:
"TheRubbleGoesQuietWhicheverWayItFalls" brings the heap down five ways
(0 or 3 worker threads, the outer charges 0.11 to 0.23 s after the core);
in the cloud each is quiet (under 20 bodies awake, under 3 loud contacts a
second) 6 to 8 s after the charges, which is 2 to 3 s after the heap is
down. The test allows 10 s (task 132c; contacts now come sorted, so the
same binary brings the heap down the same way every run, whatever the
thread count: the threaded ways had missed 9 s in one soucouyant run of
four).

**Under a jackhammer** (task 132c) the heap is never still: the pile
under the chisel moves with every blow, and Jolt keeps everything that
touches it awake with it, so the bits lying in the holes all along the
street stayed awake for good (in the cloud about 170 of 200; soucouyant's
132b run 18-21 ms a frame). Three rules for that, all off by default:

- **`restAfter`** (s; the street: 1 s) with `restSpeed` (0.1 m/s): each
  loose piece on its own, once it has been that slow (and turning under
  1 rad/s) that long, goes *still*: it stops being simulated (kinematic,
  at rest) and lies where it is, something to land on. A still piece
  wakes nothing and nothing wakes it; `strike()` and `blast()` make the
  still pieces near them move again (`thaw(point, radius)` for your own
  hits). `stillPieces()` counts them.
- **`removeBelow`** (world y): loose pieces that fell out of the world
  are removed instead of falling, awake, for ever. `removedBelow()`
  counts them.
- **`maxDebris`** was 600 for every scene; the demo's street keeps 200
  ("Loose bits kept on the street"), each blow crumbling a lump into a
  dozen bits.

The demo's chisel also gives a loose lump no more than its own speed
(~3 m/s): the full 25 N s on a 1 kg bit of gravel threw it at 25 m/s,
through the soil and the ground or 50 m up. The soil (the one piece the
ground holds) no longer wears away: crumbled, everything bonded to it came
loose as one body. A lump sunk a centimetre into it still takes the blow:
the chisel looks for loose lumps round its tip, and that search has to
see the rubble layer too (`RigidWorld::bodiesInBox(..., withDebris)`;
crumbs are `debris` bodies, which the normal queries don't see).
Tests: "TheJackhammerBreaksEveryStoneItSitsOn", and
"TheStreetStaysHeldWhereverTheChiselDigs" walks the breaker over the
whole street five ways; in the cloud 66 to 84 bodies are awake on average
while it hammers (before: about 175), none 6 s after the last blow.

### Blasts throw pieces out, and flying pieces hit people

A charge stuck on a wall (within `blastContact` 0.6 m of its pieces) throws
what it frees *out through* the wall, in a cone as if from `blastCone` 2.5 m
behind the charge. Straight out round the charge, a wall's pieces went
sideways into each other, its frame and the ground and stopped in a tenth
of a second (Kees 2026-11-24: "the pieces break and they just stay static").
A blast starts the heap's settling over, and calming never slows a piece
still flying faster than 3 x `settleFlying`.

A charge with a push near a wall bursts it, not only cracks it (2026-11-25,
PC batch 34: a C4 threw at most 5 pieces). Stuck on (within `blastContact`),
it clears every bond within `chargeCore` (0.6) x its radius and throws that
whole core at its full push; `chargeBack` (0.4) of it goes back out of the
charge's own face, the rest through the wall, all lifted by `chargeLift`
(0.35). Before it throws, it cuts the pieces of its core (within `blastContact` of the charge) to about
`chargeCut` (0.15 m), as a sledge's crack is cut, whether the object has real fracture on or not, so a C4 on a
wall of 0.45 m pieces throws a spray of rubble, not ten slabs (test
`ScriptBreakables.AChargeCutsItsCoreToRubbleBeforeItThrowsIt`; 0: the pieces it has). A pin on a cut piece
(`breakable.pin`, khy/BreakablePin.h) goes on with the piece cut from it that holds its point. A charge a little way off (a C4 that landed on the ground by the
wall) still counts while one of the wall's pieces is within `chargeReach`
(0.65) x its radius: 1.56 m for a C4 of 2.4 m, 0.91 m for a grenade of
1.4 m. Its core is then round the wall's nearest piece and shrinks to half
at the edge of the reach. Per charge: `breakable.blast(pos, radius,
impulse, push, {reach = m})`; `{reach = 0}` only cracks. Against the wall, a charge breaks
bonds only within `chargeRim` (0.6) x its radius (at least its core) plus
how far it stands off, round the core, and the ground lets go of the foot
pieces in the core: the hole is
round the charge. Before, every bond within its whole radius broke and a
C4 1 m up a 3 m wall freed it from the ground to the beam (the hole looked
centred far above the charge); its push still reaches the whole radius.

Flying pieces are on the debris layer, which characters walk through, so
the engine looks for hits itself: `RigidBreakables::flying(minSpeed)` lists
the fast pieces, and each step a piece meeting a character's capsule at
`hitSpeed` (4 m/s) or more with `hitEnergy` (15 J) or more becomes a
`DebrisHit` (`takeDebrisHits()`; the same piece and person again after
`hitAgain` 0.5 s). Lua: hook `BreakableHit` (pos, velocity, h) and hook `DebrisHit` (h.character, h.pos, h.velocity,
h.speed, h.mass, h.energy, h.breakable) and `breakable.flying([minSpeed])`
for what isn't a physics character. Chaos Buddies knocks people and the
rival out with them like a full slap (scripts/slap.lua). Test:
`ScriptBreakables.AChargeOnAWallBlowsItsPiecesOut`.

A charge *inside* a wall (a panel the blast sits in the middle of) throws
each side out of its own face: the wall's normal is the least-spread axis
of the pieces round the charge, and pieces in the charge's plane go half
one way, half the other.

A swing bursts along itself: `breakable.blast(pos, radius, impulse, push,
dir)` (`Blast::dir`) throws what it frees along `dir`, in a cone of about
30 degrees, the core (`burstCore`, the whole radius) all at the same speed
(faster ones behind ran into slower ones ahead and both stopped), and keeps
them going their way for `burstHold` 0.2 s: the neighbours they leave,
still in the wall and touching on every face, held them by friction where
they stood (cloud frames 2026-11-25: 2 of 7 pieces round a hammer's last
hit fell back on the hammer's side, 1 never moved; after: 7 of 7 out the
far side, 9 of 9 flying pieces along the swing in Chaos Buddies). Chaos
Buddies' sledgehammer cracks a wall on hits 1 to 4 (push 0) and bursts it
on the 5th (items.json `hits_to_break`, `crack_m`, `burst_m`, `burst_push`).

Cracked, a wall's pieces are solid: a single piece coming loose slower than
`solidSpeed` (1 m/s) and at least `solidMinSize` across is solid at once,
so nobody walks into a cracked wall (Chaos Buddies batch 30: the player
walked 0.75 m into a cracked panel). A piece thrown faster flies as rubble
and is solid again `solidAfter` s after it lands; gravel stays
walk-through. Tests: `ScriptBreakables.ACrackedWallIsSolidAndABlastInsideItThrowsItsPiecesOut`,
`ScriptBreakables.HammerHitsCrackThenBurstAlongTheSwing`.

## Crumbling: pieces into smaller pieces

`ScriptBreakables::crumble(id, chunk, pieceSize, spread, push)` breaks
one piece into pieces about `pieceSize` wide where it is, moving as it
moved: the piece goes (`RigidBreakables::takeChunk`; `takeChunks` takes
many with one split of each body, as a breach does) and its convex hull
(`khy::convexHullTriangles`, Jolt's hull builder) is cut along a Voronoi
diagram: plane clipping of a convex solid, exact, no voxels. Each new
piece collides as that hull and is drawn as it; hull faces lying on the
old piece's outside keep its colour, the rest are fresh insides. The
pieces are a new object with no bonds, gone with its last piece;
`maxCrumbles` (400) caps them, oldest first. `crumbleSpeed` (0 = off)
makes loose pieces that hit faster than that crumble by themselves into
thirds, down to `crumbleSmallest`. Cost on the cloud CPU: a brick into
~10 pieces about 3.7 ms with the wall's split (was 25 ms voxelized).

Drawing: `appendMeshes` keeps each piece's world-space triangles and
makes them again only when the piece moved more than half a millimetre
or which of its crack faces are open changed; it returns false when
nothing changed, so the caller can skip sending them to the GPU. Settling
rubble creeps for seconds before Jolt puts it to sleep; held to half a
millimetre, it costs nothing.

`meshLists(held, moving, resting, glass)` hands out the same triangles in
four lists without copying them, and says which changed since the last
call: the pieces still joined to an anchor (a road, a standing wall:
they change only when something breaks off them), loose pieces moving,
loose pieces at rest (asleep or still) and see-through ones. Send only the
lists that changed, each to its own `DynamicMeshRenderer` (the
destruction demo does). Task 132c: the jackhammer street is 120 000-140 000
vertices, and `appendMeshes` made the caller send all of them every frame
any lump moved (cloud: 5-7 ms a frame for the meshes alone); with the
lists the street goes out only when a blow breaks something off it.

`meshBuckets(changed)` goes one step further for big scenes: the pieces
come in buckets of up to 128 pieces of one breakable in one list, and
only the buckets whose pieces moved, opened or changed list are handed
out again, each for its own renderer (an empty one: drop it). Scripts'
breakables (ScriptModule) draw this way. Chaos Buddies, 2026-11-26: its
standing walls are 868 000 vertices in one held list, and every piece
breaking off made that list and its upload again (25-100 ms a frame in
the cloud after a blast); with buckets the meshes take 0.5 ms.

## Real fracture: cut where it is hit (task 144)

Pieces made beforehand break where their bonds are, so every wall breaks
along the same lines. With `RigidBreakables::Options::fracture.enabled` a
hard hit first cuts the pieces round it into new ones, sized and turned
to the hit, and only then breaks bonds as before. The core is
`khy/ImpactFracture.h`; RigidBreakables does it in
`engine/src/RigidBreakablesFracture.cpp`.

Learned from, written anew (nothing copied):

- Müller, Chentanez, Kim 2013, "Real Time Dynamic Fracture with
  Volumetric Approximate Convex Decompositions" (ACM TOG 32(4)). A
  fracture pattern (convex cells filling space) is placed at the hit and
  intersected with the pieces there; convex pieces cut by convex cells
  stay convex, which plane clipping of polygons does exactly and fast.
  Only pieces near the hit are cut (partial fracture); a piece inside one
  cell stays whole (welding). Taken: the patterns, the clipping, bonds
  where coplanar faces overlap, the k-DOP hull for pieces that are not
  convex.
- Hahn, Wojtan 2016, "Fast Approximations for Boundary Element Based
  Brittle Fracture Simulation" (ACM TOG 35(4)). Taken: Hertz contact time
  (how long a hit lasts gives its peak force), cracks across the largest
  tension, tiny fragments not cut again. Not taken: the boundary element
  solve itself, seconds a hit.

What a hit does:

1. The crater: peak force F = (pi/2) impulse / Hertz time; reach is the
   smaller of where F over a half sphere is above the material's tensile
   strength and the volume the hit's energy can crush (`crushEnergy`,
   J/m^3, set per material so a rifle chips and a wrecking ball bites).
2. A pattern at the hit: Voronoi cells `smallest` wide there, growing by
   `growth` per metre and faster past the crater (stone, brick,
   concrete), the same stretched along the grain for wood (splinters),
   spokes and rings for glass (a spider web). In a structure under load
   the cells are stretched across the bond tension there (stress
   solver), so cracks run as Hahn's do.
3. At most `chunksPerHit` pieces near the hit are cut, each into at most
   `maxCells`; a piece under two cells across is left whole. Pieces under
   `dust` m wide become dust (`takeDust()`, the demo puffs smoke).
4. New pieces are bonded to each other over their cut faces and to the
   old neighbours where their faces overlap; drawn faces are clipped the
   same way, so the outside keeps its colour and the cut is fresh inside.
5. The body is made again in place; bonds near the hit then break as
   before, but only within `craterDamage` times the crater.

The weight solver stays on the pieces the object came with: a cut
piece's children count for it (`rootOf`), so cutting adds no solver work
(0.02 ms a step after many cuts, was 6.8 ms solving every child).

Exact pieces: `StructureOptions::exact` cuts each box into Voronoi cells
exactly (flat crack faces, bonded by the face two pieces share) instead
of voxels; real fracture can then use each piece's own planes. The demo uses it for walls,
houses and shops; its frame buildings keep voxels (the weight solver did
not settle on a hit exact building yet).

Options (`Options::fracture`, all tunable): `enabled` (off),
`contacts`/`landing`/`blasts`/`strikes` (which hits cut), `smallest`
0.04 m, `growth` 0.45, `reachScale` 1, `maxReach` 0.8 m, `extent` 2.5 m,
`maxCells` 32, `chunksPerHit` 4, `piecesPerHit` 40 (new pieces a hit may make), `perStep` 4, `maxChunks` 3000,
`smallestPiece` 0.03 m, `splinterStretch` 3, `stressStretch` 1.6,
`dust` 0.018 m, `craterDamage` 1.25. Materials (`structureMaterial`)
carry `pattern`, `young`, `poisson` and `crushEnergy`.

Cost on the cloud CPU: a rifle hit on a brick wall about 0.65 ms on
average (2.6 ms the worst of 30; a ball 1 to 6 ms), cutting and making the body again.
Same hit, same pieces (seeded). Stats: `fracturesLastStep()`,
`fracturePieces()`, `fractureMsLastStep()`. Tests:
tests/test_impact_fracture.cpp (a ball into a wall five ways: volume
kept, no clipping across bonds, the wall stands, worst step).

## Cracks that grow, hit by hit (a sledgehammer)

Kees (2026-11-25): "hitting a spot causes a crack and repeatedly hitting the same spot causes it to crack
more ... if the crack reaches the other side then if you hit it again the loose parts will fly out."
`RigidBreakables::crackHit` (Lua `breakable.hit(pos, dir, impulse)`) does that with the real pieces, not a
crack picture:

1. Each hit cuts the pieces round it with the material's own pattern (as "Real fracture" below, with the
   crack's own smallest piece, `cut`), whether the object has fracture on or not.
2. The crack is a cylinder along the blow: `width` round the first hit, `widen` x that wider per hit, and
   1/`hits` of the object's thickness deeper per hit. Every piece of the held part inside it is moved in by
   up to `open` and tipped by up to `tilt` (most at the middle and the front): the pieces stay in the wall,
   but their broken faces now show as dark splits, wider and deeper with each hit.
3. Once the crack is through, the next hit on the spot breaks every bond of its pieces and throws them along
   the blow at `burst` m/s (as a blast with a dir: a cone round it, kept going for `burstHold`). Nothing leaves
   the wall before that. Thicker than `maxThrough`, it never goes through.
   The front third of the crack (`spall`, 0.45) instead bursts back out of the hit face at `spall` x `burst`,
   spread wide, so the hitter sees the wall burst, not only a hole (test
   `ScriptBreakables.ASledgeBreakOutBurstsBackAtTheHitterToo`; 0: everything goes through).

A hit within `spot` of an earlier crack (from about the same side) deepens that crack; further off it starts
another. The settings are engine-wide (`RigidBreakables::crack`; Lua `breakable.crack{...}`), and
`RigidBreakables::crackFields()` gives each a label, a tooltip text and its range for a panel (the destruction
demo's Sledgehammer settings show them). Test `ScriptBreakables.HammerHitsFractureTheSpotDeeperUntilItBreaksOut`:
a Chaos Buddies wall panel, 4 hits crack 25, 50, 75 and 100% through with 9, 24, 55 and 82 pieces in the crack
and none loose; the 5th throws 82 out along the swing, and 98% of the panel still stands. Pieces of a burst (burstHold) rubbing the rim of the hole they leave are not counted as blows on it (they broke the rim and half the panel fell). The same holds for `burstQuiet` (1.5 s) after the push, and for the crumbs a thrown piece breaks into in the air (`crumbleSpeed`, `passOnBurst`): their blows on the rim once freed half a concrete panel (PC b39). A part let go whole (`releasePart`, Lua `breakable.release`) is the same for `releaseQuiet` (0.25 s, and on while it still rubs its object, up to `releaseQuietMax`, 1 s), both ways: it leaves touching the faces it was bonded to, and those rubs once broke the studs and boards behind a peeled brick leaf in the same step (G275).

## Fracture modes: where a thing gives (task 220c, khy/FractureModes.h)
A thing does not always break where it is hit. A pillar with a thin waist, hit high on its column, snaps at the waist;
a bone breaks mid-shaft. `khy::computeFractureModes(fracture)` works out, once, the ways an object most readily comes
apart along its own pieces (its fracture modes: Sellán et al. 2023, "Breaking Good: Fracture Modes for Realtime
Destruction", arXiv 2111.05249) and stores them in `RigidFracture::modes`. After that every hit
(`RigidFracture::damage`: contacts, strikes, blasts) is smeared over the object, projected onto the modes, and wears
down the bonds across the faults it opens, wherever they are, as well as the bonds round the hit.

```cpp
khy::RigidFracture f = khy::makeStructure(parts, materials, so); // so.exact = true: flat pieces
khy::computeFractureModes(f);           // 12 modes; about 1 s for 270 pieces (do it when the level loads)
breakables.makeStructure(std::move(f), at, options, colors, "level");
```

- What breaks first is what costs least: a cut through a small area that frees a big part (the waist), not a chip
  off a corner and not a split through a thick block (each mode is weighted by its cut area against the size of the
  part it frees).
- Only the pieces the object was made with: real fracture (`Options::fracture`) cuts new pieces, and the modes no
  longer fit them, so those hits go back to the usual damage round the hit. Turn real fracture off for objects with
  modes.
- The runtime cost is one pass over the pieces per mode on a hit (12 x 270 multiply-adds); the cost is when it is
  made.
- `khy::fractureModeJumps(f, point, radius)` gives each bond's share of a hit (0..1) to show or test the faults.

The destruction demo's last scene, **Fracture modes**, has two such pillars: the left one without modes breaks where
the ball lands, the right one with modes gives at its waist and its column falls in one piece.

## Bullets, holes and dents (khy::Projectiles, khy::Dents)

A bullet is too small and fast for the physics step, so `khy::Projectiles`
flies it itself: gravity and air drag each step, and a ray along the move
finds what it hits. By the material there (`materialAt`, or `materialOf`
by the body's material id) it goes through when it has the energy for
the thickness (a ray back from beyond finds the far side), bounces off at
a shallow angle (steel, concrete), or stops in it, and it pushes what it
hits with the momentum it hands over. Every hit is reported (`onHit`):
where, the normal, the energy, the bullet's mass, entry or exit,
through, ricochet or stuck. Wear a breakable down with
`RigidBreakables::strike(object, point, dir * mass * speed * k, radius)`:
bond health adds up, so a few shots chip a brick loose and a burst cuts
through planks. Deal the strikes after `step()`: an exit hit still names
the body the entry hit broke.

```cpp
khy::Projectiles shots(world);
shots.materialAt = [&](const khy::RigidWorld::RayHit& h) { return isSteel(h.body) ? khy::Projectiles::steel() : khy::Projectiles::brick(); };
shots.onHit = [&](const khy::Projectiles::Hit& h) { app.placeDecal(hole(h)); strikes.push_back(h); };
shots.fire(muzzle, aim * 380.0f, khy::Projectiles::pistol());
// each frame, after the world steps:
shots.step(dt);
```

Materials (energy soaked per metre, J/m): wood 4000, glass 1500, brick
15000, concrete 25000, steel 120000. A 9 mm (~530 J at the muzzle) goes
through 5 cm of planks with ~360 J left and stops in brick; a 7.62 (~3400
J) goes through 10 cm of brick. Tests: tests/test_projectiles.cpp.

A plate that dents (`khy::Dents`) also folds and tears (220c-C). `fold(point, dir, along, width, depth)` creases it
along a line through a big blow, the plate bent from side to side (`MaterialInfo::crease`, `foldDepth`); later dents
measure from the folded shape, so the fold stays. With `tearStretch` set (`MaterialInfo::stretch`), a triangle whose
side a dent stretched past that share of its length tears away: a hole opens where the plate was pushed hardest
(`tornTriangles()`, `lastTear()`, `tears()`). The hole opens in the collision too: `solidParts(cell, behind)` gives the
plate's body without its holes (squares `cell` wide, one with a tear in it left out, each row's run of the rest one
box) for a `RigidWorld::Shape::Compound`; make the body again after a tear, between steps. The destruction demo's
material range does all of it: the ball folds the aluminium plate and tears it, and a ball or bullet then goes through
the hole; a pistol never tears the steel one.
A far side counts only short of the face the bullet went in by: a
one-sided surface (the ground, an open Synty mesh) stops it.

FEMFX too (task 188): set `otherCast` (the other world's nearest hit
along a stretch, e.g. `PhysicsModule::physicsRaycast`) and `otherPush`
(e.g. `physicsImpulse(hit.body, hit.point, impulse, 0.06f)`), and a bullet
stops in whichever is nearer and hands it its momentum there
(`Hit::other`, `Hit::otherBody`). `IPhysicsWorld::physicsImpulse` puts a
push on one spot: a Jolt body whole at the point, a FEMFX object on its
corners within the radius, shared by mass, so it dents and cracks there.
A round that stopped can stay: `khy::StuckRounds` (khy/StuckRounds.h)
keeps body, local point and way in, follows the body, and draws all of
them as one small mesh (128 at most, the oldest goes). Guns point where
you aim and shots wait for the barrel: khy/GunAim.h (`pointGunAt`,
`ShotGate`). khy_demo and the destruction demo use all of it.

Loose single pieces sit on the physics debris layer while they fall
and gravel always does; plain rays (and the character) don't see it. Bullets and tools that should break them
too ask for it: `shots.hitsDebris = true`, or
`RigidWorld::raycastWithDebris` for your own rays (the jackhammer's
chisel in demos/destruction_demo; without it, lumps it had broken loose
never broke again: tests/test_ray_debris.cpp, test_demolition.cpp
"TheJackhammerBreaksEveryStoneItSitsOn"). Each hit carries `from`, where
that stretch of flight began, for drawing it: `khy::ShotTrails`
(khy/ShotTrails.h) turns every bullet's flight into a fading streak, the
whole path it covered each frame (a rifle bullet goes ~14 m a frame at
60 fps), and builds camera-facing ribbons for a DynamicMeshRenderer.
Guns' sounds are in khy/WeaponSounds.h (shots, booms, clicks, a breaker's
blow, beeps); where to hold a gun or breaker model (grip, support hand,
muzzle, ejection port, chisel tip, handles) is found on its mesh by
khy/HandheldFit.h.

`khy::Dents` bends a mesh where it's struck (a steel plate, a car door):
`dent(point, dir, radius, depth)` pushes the vertices round the point
along the blow, with a smooth falloff and a `maxDepth` it never goes
past, and recomputes the normals. `Dents::box(size, segments)` makes a
plate to dent.

A breakable box can also stand on what is under it and carry its own
weight: `ScriptBreakables::make(desc, source, /*standing=*/true)` (a
glass pane or a plank wall that stays up until it's hit, then what lost
its hold falls; local only).

Three more for demolition and crashes, on `khy::RigidBreakables`:

- `pulverize(point, radius, upTo, &where, evenHeld)`: loose pieces near
  a point (bodies of at most `upTo` pieces, not held unless `evenHeld`)
  are blown to dust and removed; `where` gets their centres to puff dust
  at. Call it after a `blast()`: a cut column then has nothing left to
  stand on, where cracked it would still stand on its own pieces. With
  `evenHeld` a charge at a column's foot takes the foot out too.
- `blast(std::vector<Blast>)`: several explosions at once (charges on a
  building's columns), the same as one `blast()` each but every body is
  rebuilt once after all of them, not once per charge.
- `shatter(object, dir, push)`: every bond goes and nothing is held any
  more; tempered glass hit hard enough dices at once and drops out of its
  frame.
- `Options::breakThrough` (0 by default; 0.7 for standing panes): the
  share of its approach speed a moving body keeps when what it hit breaks.
  The physics step has already bounced it off the unbroken object by the
  time the hit is seen; this gives it its way through.

A body still in one piece can hold up to 4096 pieces (a street, a
building). A hull Jolt can't build at its 1 mm tolerance (a big flat slab
piece cut from voxels) is built again at 1 cm, then 5 cm. The world keeps
compound parts' hulls by their points (`RigidWorld::partHullCount`), so a
breakable rebuilt after a break (the same pieces, fewer of them) builds no
new hulls: a building of 230 pieces splits for the cost of one compound.
Every piece's hull is made when the breakable is added, on worker threads
when there are many, and kept by the piece's key (`BodyDesc::hullKey` /
`partKeys`, `RigidWorld::prepareHulls`); a piece that flies off alone takes
that same hull, so a break only makes bodies (G468, `RigidWorld::hullBuildCount`
counts the hulls built). Cloud, a 711-piece wall broken into every piece at
once: 38 ms before, 3.5 ms after (tests/test_break_cost.cpp).

`makeStructure` merges each piece's flat outside faces into rectangles
(`StructureOptions::mergeFaces`, on by default): a box cut at 10 cm is two
triangles per voxel face, a million vertices for a four-floor building;
merged it is about a tenth, the same surface. Squares the Voronoi cut went
across stay as they were. Tests: tests/test_structures.cpp.

The destruction demo (demos/destruction_demo/README.md) uses all of it.

## Thin walls: plates, hollow models and shell pieces

Three ways a thin thing is made, all from the material's numbers
(docs/MATERIALS.md: `shell`, `dent`, `crease`, `stretch`, `tear_strain`,
`bullet_limit`):

- **A plate** (`breakable.plate{pos, size, material, rotation, color}` -> body;
  `ScriptBreakables::addPlate`): a static sheet that keeps every dent
  (`khy::Dents`, squares about 2.5 cm wide). Each blow on it (a body that hits
  it faster than 1 m/s, at most every 0.15 s per body, or a round from
  `bullet.fire`) goes through `MaterialInfo::impact`: steel dents 1.2 cm under
  the ball that dents cardboard 6.2 cm (build thread, Windows PC, 2026-11-28).
  `breakable.dented(body)` says how deep its deepest dent is.
- **A hollow model** (`breakable.box{model=...}` of a material with `shell` >
  0): voxelised, then `khy::keepShell(tets, positions, indices, within)` keeps only the tets within
  the wall thickness of the model's surface, so a box is hollow inside and as
  light as its walls. It uses a grid of the model's triangles (a hollow 0.6 m box
  in 12 ms instead of 103).
- **Shell pieces** (the same, broken; `khy::shellTets`): the model's own
  surface cut into flat wall pieces instead of voxel slats. Its triangles are
  subdivided, pushed in by the wall thickness into prisms, each split into 3
  tets (Dompierre et al. 1999), and grouped round farthest-point seeds into
  pieces about `chunk` wide, at most 64. A 0.6 m cardboard box: 23 pieces, made
  in 26 ms, broken in 1.9 ms. While whole it dents and folds where it is hit
  (`Item::dents`).

## A model per part: what you see is what breaks (KD shed and meteorite house, 2026-11-30)

A `breakable.structure` part can wear its own model (`ScriptBreakables.cpp` `mergedPartLook`), so a building made of
real pieces (a Synty plank, beam, roof sheet, wall module) looks like them whole and broken, with no swap to boxes on
the first hit:

- `model = id`: the model is fitted to the part's box along its `right` and `up` (a Synty plank on a plank part, a
  wall module on its wall).
- `model = id, cut = {pos, right, up, scale}`: the model stands at its own size (times `scale`, a number or a Vec,
  default 1: a town tree spawned at 1.1 keeps that size when it wakes as a structure, G677) where `cut` puts it (its bounds' middle at `pos`)
  and the part keeps only its triangles inside the part's box (Sutherland-Hodgman clipping against the box's six
  planes, 2 mm slack): a hinge cut out of a whole shed, the boards of a gable cut out of a wall module.
- A part with a model draws only its model's triangles and the open crack faces of its pieces, never the box's
  faces; parts without one in the same structure draw as boxes (a slab). The whole-structure `model` and part models
  don't mix: with any part model, the structure is drawn by its parts.

`breakable.sleep(id)` (`RigidBreakables::sleep`) puts every piece of a breakable, and of the crumbs made from it, to
sleep where it lies: a wreck set up at a level's start by a simulated blow (KD's meteorite house: a 90 t ball, real
contacts, 4 s to settle) stays as it settled until something touches it.

`breakable.atRest(ids)` (`RigidBreakables::awakeBodies`, G487) says whether every piece of breakables, and of their crumbs, is
at rest (asleep or fixed), and how many bodies are awake. A town's wrecked house can then go back to its stand-in when
everyone has left: once `dormancy.rest(house, breakable.atRest(id))` lets it sleep, the game saves the wreck
(`breakable.save`), bakes what is drawn (`breakable.bakeStatic`, with `{card = true}` an impostor card too: docs/LOD.md
"Impostors") under a new name, removes the pieces and shows the model; waking it is `breakable.load` of that save, every
piece asleep where it lay, so the swap does not move anything.

## Pinned points: things stuck to a wall ride its pieces (khy/BreakablePin.h)

A C4 stuck on a brick wall should fall with the brick it sits on when the
wall breaks, not hang in the air. `khy::pinBreakable` (or
`pinBreakableNear`, any piece within a reach) stores the point and its
surface normal in the piece's own space; `khy::followPin` gives where it is
now each frame, with `loose` (the piece moved more than 2 cm: it broke out)
and `gone` (no piece of that breakable left). When real fracture cuts the
piece again (the object's `version()` changes and the piece is no longer
there), the pin moves to the nearest piece still there, from where it last
was. It only reads `RigidBreakables` (`chunkTransform`, `chunkPresent`,
`version`, `breakablePieceAt`), so nothing in the fracture code changes.

Lua: `breakable.pin(pos [, normal [, reach = 0.3]])` -> pin or nil,
`breakable.pinned(pin)` -> pos, normal, loose, gone, `breakable.unpin(pin)`.
Test: tests/test_breakable_pin.cpp (a Chaos Buddies wall, a charge on the
far side: the pin goes with its piece).

## Fasteners: nails, screws, bolts, straps and glue (khy/Fasteners.h)

A plank nailed to a post should swing on its last nail and drop when that
one is pulled. `khy::Fasteners` holds a breakable piece to the piece its
shank reaches (of any breakable) or to the world. While the object is whole
its bonds hold it and the fastener does nothing; once the piece is a body of
its own, the fastener becomes a joint: a nail or screw a pivot (Ball), a
strap a short band (a rope), a bolt or glue fixed. Each step the joint's
force (`RigidWorld::jointForce`) is split along and across the axis: along
it, past its strength, a nail or screw creeps out (`pull` grows); across it,
past its shear, it lets go at once, as bolts, straps and glue do. Defaults
come from timber design tables (a nail 600 N out, 900 N across; a bolt
12 kN). The `FastenerLetGo` hook says when one goes.

`breakable.release(id, part [, push])` frees one part of a
`breakable.structure` whole: the bonds to the other parts break, its own
stay, and it moves. Pair it with `FastenerLetGo` for "the last nail out
frees the plank". `breakable.partOf(id, body [, pos])` says which part a
piece came from. Tests: tests/test_fasteners.cpp.

Per copy, `breakable.box{tune = {toughness, pierce, shatter, bend,
thickness, hollow}}` and the Inspector's Model rows scale what its material
gives (khy/MaterialTuning.h; the way Unreal's material instances,
<https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-materials-in-unreal-engine>,
and Unity's MaterialPropertyBlock,
<https://docs.unity3d.com/ScriptReference/MaterialPropertyBlock.html>, change
one object without a new material).

## Joints between parts: one library (G326, khy/JointLibrary.h)

A `breakable.structure`'s parts can also be tied by joints from one list, as data: point joints (nail, screw,
bracket, rebar) hold with newtons each, surface joints (plaster, glue, mortar) with pascals over the face two parts
share. Each type also names the motion that undoes it (pull, twist, pry or cut) and the tool for it.

- `breakable.joint_types()` lists the types; `breakable.joint_type{...}` adds or changes one, and
  `breakable.load_joint_types(path)` reads a game's `joints.json`.
- `breakable.joint(id, {type, a, b, pos, count})` ties two parts (a and b are part numbers from 1): the joint's
  strength is added to their bond. When the bond is overloaded the joints let go first (the `JointLetGo` hook, reason
  "overload"); `breakable.unjoint(joint, motion)` lets one go only with its type's undo motion.
- `breakable.join_touching(id, parts, {map, spacing, gap, origin})` does it for a whole structure: wherever two parts
  touch, the map gives the joints for their two materials (`map["wood|stone"]`, else `map["*"]`), point joints in a
  row along the touch every `spacing[type]` m, surface joints one over the face. The same parts and map always make
  the same joints. KD's houses use it (`KHY_OPTION_KD_JOIN=lua` keeps KD's old Lua version, for an A/B).
- `breakable.joints(id [, part])` and `breakable.joint_get(joint)` say what still holds.
- In the editor: Inspector > Joints, pick a type and a count, press **Add a joint**, then click the spot on the first
  part and the part it ties to. Bake wreck keeps added joints.

Rigid structures only. Tests: tests/test_join_touching.cpp.

## Tree felling: a notch, a hinge and the same model (task 180, khy/Felling.h)

A tree falls the way a woodcutter fells it: chops cut a notch on one side,
and once the wood left can no longer hold the tree's weight it tips over on
that wood, as on a hinge, away from the notch's deepest side or the way it
leans. `khy::fitTrunk` measures the trunk from the tree's own model (its
radius every 25 cm up the trunk's points, the crown's weight and lean), so
no tree needs setting up. Each chop takes `energy x across / toughness`
square metres from the cross-section (`across` = how square the blade met
the trunk: a cut along the grain takes nothing). After every chop the
section left is sampled: its strength (`strength x I / c`, the bending of
the wood left) against the weight's moment about it (`mass x g x lean`).

When it goes, `khy::cutTree` cuts the same model's triangles at the notch:
a stump below, a top above with the notch's wedges taken out, each closed
with a face of fresh wood. `khy::FellingWorld` draws them in the tree's
place, makes the stump a static body and the top a falling one on a hinge
at the wood's front edge; past `hingeSnap` degrees the hinge tears and the
top falls free. Each piece is named by `wood.pieces.json`'s classes (log,
block, plank, splinter, debris by volume and size: the game's own
`materials/wood.pieces.json` wins over `assets/materials/`).

Lua: `felling.tree(model)`, `felling.chop(id, pos, dir, joules)`,
`felling.get(id)` and the `TreeFall(id, tree)` hook. Defaults:
toughness 24 kJ per square metre cut, strength 40 MPa (softwood bending
strength), density 600 kg/m^3. The tree's own collider, if its game made
one, stays the game's: remove it in `TreeFall`. Step 1 cuts one notch per
tree. Tests: tests/test_felling.cpp.

Step 2, once it is down (still the same model's triangles):

- **Branches snap on landing.** When the top starts to fall, `khy::splitBranches`
  takes its crown apart: the trunk's triangles (parts marked as trunk, else
  those within twice the trunk's radius of its middle) and the fresh wood are
  the log; the rest go in groups by 1.5 m of height and four ways round the
  trunk, each a branch with its leaves. Every step the middle of each branch
  is watched. When one's speed drops by `branchSnap` (4 m/s) in one step past
  45 degrees down, the crown has hit the ground: every branch that stopped by
  at least half that snaps off. Each becomes a body of its own, tumbling on
  with a share of its speed, and characters pass through it. The others stay
  on the log. A top laid down gently (still, past 75 degrees) lands whole.
  The log says `felling: tree N landed ...: K of B branch(es) snapped off`,
  and the `TreeLand(id, tree)` hook gets `tree.pieces`.
- **Bucking.** A chop on a lying log (`felling.chop` as before) cuts across it
  where it lands: energy x across / toughness of its cross-section, the cut
  kept within its reach as the notch's is. Through, `khy::buckLog` cuts the
  log's own triangles there into two logs, each closed with a face of fresh
  wood, each its own body moving as the log did, its class by its volume
  (`chop.bucked`).
- **Debris fades.** A piece of the last class (debris) lies `debrisFade`
  (6) seconds, then fades out over 1.5 s and goes.
- `wood.pieces.json` "felling" gains `branchSnap` and `debrisFade`.
  Splitting a log along the grain is a later step.

## A baked wreck: break it once, load it asleep (G331, khy/BreakableBake.h)

A level that starts broken (KD's house after the meteorite) used to break it at every start: the meteorite,
the cave-in and a few seconds of settling before the player could move. Bake it once instead:

- In the editor, pick any breakable row under "Soft and breakable", type the file's name in the Inspector
  and press **Bake wreck**: every breakable of the game as it lies (pieces, every cut and crumb, the bonds
  still holding, the joints, which pieces the world holds) goes to `levels/<name>.json` in the game's folder.
  **Load baked** puts it back to look at; break it further in play and bake again to change it.
- In Lua: `breakable.save({ house, slab }, "house_aftermath")` writes the same file, and
  `local ids, ms = breakable.load("house_aftermath", origin)` puts it back, asleep, in the order saved.

A loaded wreck is an ordinary breakable: asleep until something touches it, the weight solver holding off
until a bond breaks again (as `breakable.sleep`), and it breaks on when hit. Not kept: bent steel's hinges,
the shift of pieces in a sledgehammer crack, dents and loose fasteners (khy/Fasteners.h); the joints are.
The file is JSON with the long lists (corners, faces, bonds) as base64 numbers; models' pictures are kept
in it, so it does not need the models loaded. About 10 KB a piece (each piece's hull): the test wall blown
into 80 pieces is 0.85 MB. Test: tests/test_breakable_bake.cpp.

## One piece edited on its own in the editor (G943)

A house's wall panel, post or beam can be picked, hidden, deleted or moved alone. In the editor, pick the
breakable, then double-click one of its pieces (or right-click it > **Select this piece**): the outline goes
round that piece, the move handle moves only it, Del deletes only it, right-click > **Hide this piece** hides
only it, and the Inspector's **Pieces** section shows it with Show/Hide, Delete, Put back and Whole house.
Each is one undo step and Save keeps it. A piece is a structure's part (every bit cut from it since goes with
it), else one piece of a plain breakable.

The edits are saved in `editor_placed.json` beside the whole breakables' ones, by the breakable's key and the
piece: `"break:town.lua@1200,0,-450:1316/42"` (khy/ScriptBreakables.h `pieceKey`).

- Hidden: only not drawn. Its physics stays and nothing wakes; a click goes through it to what is behind.
- Deleted: taken out with its bonds (`RigidBreakables::takeChunks`). What it held stands or falls on its own
  when the game runs, and the rest breaks as before round the gap.
- Moved: its bonds to the rest break (`RigidBreakables::detach`) and it goes that far. It is held by the world
  only when it stands on the ground (an anchor); otherwise it is a loose piece, asleep where it was put until
  something touches it. It is not bonded again to what it touches.
- Taken back (Ctrl+Z, Put back): the breakable is made again as it was before its first piece edit (a
  snapshot kept then), with the same id and its joints' ids, and the edits still wanted go on again.

**Move into Scene** writes a breakable as it lies, so its deleted and moved pieces are in the file; its hidden
pieces stay hidden on the scene's copy. Test: tests/test_breakable_buckets.cpp
`OnePieceIsHiddenDeletedOrMovedAloneAndComesBack`.

## Where it's used

- `games/sandbox`: X makes the selected prop breakable; in Play mode,
  pack props break by themselves ("Props break in Play"). Without FEMFX
  they break on Jolt: the gun and the bat crack them where they land
  (`RigidBreakables::strike`), falling and thrown things break them too;
  the Throw tool's ball is FEMFX only.
- `demos/destruction_demo`: walls of brick, concrete, planks and glass
  to throw a steel ball at, and a shooting range with real bullets,
  holes, chips, dust, sparks and dented steel plates.

Cost: making one takes 10-45 ms (voxelizing and gluing), so make a few
a frame rather than a whole level at once (the sandbox does 3 a frame).
FEMFX then costs ~0.1 ms a step while everything sleeps.

**First frame of a modelled breakable (G474-G476).** Which model triangle each piece's face wears, and the model's own
triangles inside each piece, are found through a TriangleBvh of the model (one per model and size, kept while a
breakable uses it; `TriangleBvh::nearest` / `overlapping` give exactly the triangles a look at every one gives), on
worker threads, when the scripts have started (`ScriptBreakables::prepareMeshes`, called by ScriptModule behind the
load screen) or when an item gets new pieces. The terrain's first update runs there too. Zones: Breakables.prepareMeshes,
prepareLooks, pieceColours, modelInsidePiece, textureLoad; Terrain.update and its parts; Breakables.split/blast/shatter/
makeBody/trimDebris and Jolt.prepareHulls/hullBuild for a break.
The pictures the pieces wear (`ScriptBreakables::pictures`: the model pictures their triangles use and their materials')
are loaded there too: decoded on the texture prefetch workers (`texprefetch::queue`) while the looks are found, then sent
to the GPU (zone Breakables.texturesAhead), not on the first frame (PC n128 KD meteor: 2.0 s of it). For a before/after
on one build, `KHY_PIECES_AHEAD=0` and `KHY_TERRAIN_AHEAD=0` put the looks and pictures, and the terrain's first update,
back on the first frame. Hulls built while playing are the pieces a hit cuts just then (`Options::fracture`): new
shapes, one hull each; a piece that only comes apart from the rest keeps the hull it had at load (BreakCost tests).
