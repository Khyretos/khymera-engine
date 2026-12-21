# Vehicles

Cars, trucks, karts: wheeled vehicles on Jolt's vehicle physics
(`JPH::VehicleConstraint` with a `WheeledVehicleController`), made with
one call on `RigidWorld` (`khy/Vehicle.h`). Jolt does the suspension,
the tyres, the engine, the gearbox and the differentials; the engine adds
a friction circle, per-wheel grip and a power scale so a game can model
damage and drifting. The racing demo (games/racing/README.md) is built
on it.

## From Lua

`vehicle.spawn(model, pos)` makes a drivable bike (two wheel parts) or car (four) from a model, and
`player.ride(id)` sits the player on it: the move keys drive, jump is the handbrake, `player.ride()` gets off.
`player.riding()` says which one they sit on.
`vehicle.drive`, `vehicle.state`, `vehicle.reset` and `vehicle.remove` do the rest (see the vehicle table in the
Lua API).

```lua
local bike = vehicle.spawn("POLYGON_Street_Racer/SM_Veh_Motorbike_01", Vec(3, 0.5, 0))
player.ride(bike)
```

A motorcycle uses Jolt's motorcycle controller (`VehicleDesc::maxLeanDegrees`).

A machine on tracks (G445, the mini digger) has no wheel parts: give `tracks = {back, front, gauge, radius, turn}` (m
along its forward axis where the tracks start and end, between their middles, the end rollers' radius, and degrees to
turn a model built along X; leave any out to have it guessed, or `tracks = true` for all of them). Four wheels stand in
at the tracks' ends and are not drawn; the chassis box covers only the tracks' length, so an arm reaching past them has
none (`khy::splitTrackedModel`, khy/VehicleModel.h). It steers with its front pair, as a car does (no skid steer yet).
Its stand-in wheels feel the ground with rays (`VehicleDesc::wheelRays`, G697): Jolt pushes a wheel's suspension along
its contact's normal, and a big drum's cylinder on a kerb's or a step's edge has that normal tilted back at it, which
drove KD's 8000 kg roller back from a step again and again. A ray steps onto the step's top. `tracks = {..., rays =
false}` keeps cylinders for one machine; `KHY_TRACK_RAYS=0` keeps them for every vehicle (the A/B). Tyres stay cylinders.

**Where the rider sits and holds on** are shapes in the game's `interactions.json` for the vehicle (its prefab or
model), in the vehicle's own space: `seat` (sit), `hand_l`, `hand_r` (grab), `foot_l`, `foot_r` (use), and
optionally `elbow_l`/`elbow_r`/`knee_l`/`knee_r` (use) to aim the elbows and knees. Select the model in the editor and
move them with the Interactions section's gizmos; the rider follows at once. Missing ones are guessed from the model's
parts. `khy::riderPoints` and `khy::RiderRig` (khy/RiderPose.h) give the same pose without a running game.

## Vehicles as data (G942)

A game lists its kinds of vehicle in `data/vehicles.json` (`khy/VehicleKinds.h`), so the
editor's Game data panel edits them and a script spawns one by name:

```json
[
  { "kind": "pickup_truck", "label": "Pickup truck",
    "model": "POLYGON_Construction/SK_Veh_Pickup_01", "standin": "models/pickup_standin.obj",
    "vehicle": { "mass": 1800, "torque": 950, "bed": 2.2, "arcadeGrip": 12 },
    "cost": 3 }
]
```

```lua
local truck = vehicle.spawnKind("pickup_truck", Vec(4, 0.4, 10), { yaw = 90 })
for _, k in ipairs(vehicle.kinds()) do print(k.kind, k.label, k.cost) end
```

- `kind` its name, `label` what players read, `model` what it is made from, `standin`
  the model used when the model's pack isn't installed.
- `vehicle`: `vehicle.spawn`'s options. One that spawn doesn't read is logged as a likely
  typo ("vehicles: pickup_truck: vehicle.torq is not a vehicle.spawn option").
- Every other field is the game's own (a price, a load, a catalogue line): the engine leaves
  it alone, and `vehicle.kind(name)` / `vehicle.kinds()` give it back.
- `vehicle.spawnKind(kind, pos [, opts])` is `vehicle.spawn` with the kind's model and
  options, `opts` over them, so it gets the same spawn guard in test runs (ground under it,
  nothing in its way, on the map). Place it on street or yard ground. `vehicle.state(id).kind`
  says which kind it is.
- A save is read at the next call.

## A car in a few lines

```cpp
#include "khy/RigidWorld.h"   // khy/Vehicle.h comes with it

khy::VehicleDesc d;
d.halfExtents = { 0.9f, 0.4f, 2.1f };     // the chassis box (or d.hull = convex hull points)
d.position = { 0.0f, 1.0f, 0.0f };
d.mass = 1300.0f;
d.maxTorque = 500.0f;                     // Nm
for (int i = 0; i < 4; ++i) {             // front-left, front-right, rear-left, rear-right
    khy::VehicleWheelDesc w;
    const bool front = i < 2;
    w.position = { i % 2 == 0 ? 0.8f : -0.8f, -0.1f, front ? 1.3f : -1.3f }; // +X is the car's left
    w.maxSteerDegrees = front ? 32.0f : 0.0f;
    w.maxHandBrakeTorque = front ? 0.0f : 4000.0f;
    d.wheels.push_back(w);
}
d.drivenAxles = { 1 };                    // rear-wheel drive ({0} front, {0, 1} all)

khy::RigidWorld& world = rigidBodyModule->world();
khy::RigidWorld::VehicleId car = world.addVehicle(d);

// Every physics step (Module::fixedUpdate):
khy::VehicleInput in;
in.throttle = 1.0f;       // 0..1 (automatic: below 0 reverses once stopped)
in.brake = 0.0f;          // 0..1
in.steer = -0.3f;         // -1 left .. 1 right
in.handBrake = 0.0f;
world.setVehicleInput(car, in);

khy::VehicleState s;
world.vehicleState(car, s);   // speed, rpm, gear, and every wheel's transform, contact and slip
```

Draw the body at `world.transform(world.vehicleBody(car))` and each wheel
at `s.wheels[i].transform` (the wheel's mesh modelled centred on the
wheel, in the car's axes: it comes with the spin, the steering and the
suspension travel).

## Axes

Body space: **+Z forward, +Y up, +X the car's left** (right-handed: a car
seen from behind has +X on its left). Wheels come in axle pairs, the left
wheel first. `VehicleInput::steer` is positive to the right;
`VehicleWheelState::steerDegrees` is positive to the left (Jolt's).

## What the numbers do

| Field | What | Typical |
|---|---|---|
| `VehicleDesc::mass` | kg | 1000 (hatch) to 1800 (ute) |
| `centerOfMassOffset` | added to the shape's centre of mass; keep it low or the car rolls over in every corner | (0, -0.35, 0) |
| `maxTorque`, `minRpm`, `maxRpm` | the engine | 350-700 Nm, 1000, 6500-8200 |
| `gearRatios`, `reverseRatio`, `differentialRatio` | the gearbox | 5 gears, 2.66 .. 0.74 |
| `manualGearbox` | `VehicleInput::gear` picks the gear (-1 reverse, 0 neutral) | drag racing |
| `shiftUpRpm`, `shiftDownRpm` | the automatic gearbox | 5500, 2500 |
| `limitedSlipRatio` | how different the wheels of a driven axle may spin | 1.4 (LSD) |
| `antiRollStiffness` | N/m per axle pair (a road car's bar is 20000-40000; the racing cars use 45000) | 30000 |
| `VehicleWheelDesc::suspensionFrequency`, `suspensionDamping` | stiffness (Hz) and damping | 1.5-2.5, 0.5 |
| `suspensionMin`, `suspensionMax` | travel below the attachment point | 0.05, 0.3 m |
| `maxBrakeTorque`, `maxHandBrakeTorque` | Nm; front-biased brakes let throttle + brake spin the rears (a burnout) | 1500-2600, 4000-5000 on the rears |
| `longitudinalGrip`, `lateralGrip` | tyre grip forward and sideways (1 = a road tyre on asphalt) | 1.2, 1.0 |
| `slideGrip` | the share of the peak grip left once the tyre slides fully; low keeps a drift going | 0.7-0.85 |
| `combinedSlipLoss` | the friction circle: the share of sideways grip a spinning or locked tyre loses | 0.6 (0 = off) |

The tyres: forward grip peaks at about 6% slip and falls off (wheelspin,
locked brakes); sideways grip peaks at about 3 degrees of slip angle, is
halfway to `slideGrip` at 20 and at `slideGrip` by 90. On top of that,
past 10% of wheelspin or lock the sideways grip fades by up to
`combinedSlipLoss` (reached at 70%): pull the handbrake or light up the
rears and the back of the car steps out, like a real car.

## Tyres

Every wheel has a tyre (`khy::Tyre`, `khy/Tyre.h`) that lives on beyond
its friction curve, run by `RigidWorld` after every step and fed back
into the grip on the next. It is what the driving sims do, cheaply:

- **Heat, in two layers** (rFactor 2 and Assetto Corsa model it this
  way). The tread's surface heats in seconds from sliding: the friction's
  power, force times how fast the tread slides over the road (a burnout
  passes 150 C in a few seconds). It cools in the air, faster with speed,
  and into the road and the carcass. The carcass and the air inside warm
  in minutes from the rubber flexing as it rolls (more when it's soft).
  Grip peaks in a window (`optimalTemp` 80 C, `window` 55 C either side):
  cold tyres slide, cooked ones go greasy.
- **Pressure** follows the air's temperature (the gas law: 2.2 bar cold is
  ~2.6 at 80 C) and a puncture lets it out. Grip is best a little above
  the cold setting. A soft tyre flexes more (heat, drag).
- **Wear** from sliding, three times faster above 120 C; a worn-out tyre
  blows.
- **Load sensitivity** (BeamNG's `noLoadCoef`/`fullLoadCoef`, every sim's
  rule): twice the load gives less than twice the grip (`loadSensitivity`
  0.15: 85% of it per newton). Weight thrown onto the outside tyres in a
  corner costs grip, so a car has a balance instead of running on rails.
- **The ground** (`RigidWorld::setGroundGrip` by the body's
  `BodyDesc::material`, `khy::GroundGrip`): its grip, rolling resistance
  and the shape of the curve. On loose ground (`loose`: gravel 0.8, mud
  0.9) a sliding tyre keeps nearly all of its peak, because it digs in
  (rally drivers slide on purpose; on tarmac a slide loses grip). Presets:
  `tarmac()`, `concrete()`, `gravel()`, `dirt()`, `grass()`, `mud()`,
  `snow()`, `ice()`.
- **Damage**: `punctureVehicleTyre` (a leak; flat when a quarter is
  left), `setVehicleTyre` with `TyreCondition::Flat` (on its sidewalls:
  lower, half the grip, six times the rolling drag), `Rim` (the tyre shreds
  off after ~1.5 km flat: metal on the road, 0.3 grip) or `Detached` (the
  wheel is off and the car sits on its hub). The wheel's radius drops with
  it, so the car sits down on that corner. `replaceVehicleTyres` fits a
  fresh set; `setVehicleTyreTemperature` is the tyre warmers.

`VehicleWheelState` reports it all: `load`, `surfaceTemp`, `coreTemp`,
`pressure`, `wear`, `slidePower` (for smoke and marks), `grip` (the scale
on the friction curve right now), `radius`, `condition` and the ground's
`groundMaterial`. `TyreDesc` in `VehicleWheelDesc::tyre` sets the window,
the pressure, the load sensitivity, and scales on heat and wear (0 turns
either off).

What was left out, and why: relaxation length (slip building up over the
tyre's first half metre of rolling) needs the slip to be filtered before
Jolt's solver sees it, and speed-dependent sliding friction would change
how existing drifts hold; neither shows in a game as much as it costs in
feel. Sources: BeamNG's wheel documentation and its tyre blog posts
(<https://documentation.beamng.com/modding/vehicle/sections/wheels/>,
<https://www.beamng.com/game/news/blog/a-look-at-tire-development-in-beamng-part-2/>),
the Live for Speed tyre report (<https://www.lfs.net/report-dec2009>),
<https://en.wikipedia.org/wiki/Rolling_resistance> and
<https://en.wikipedia.org/wiki/Relaxation_length>.

The racing demo draws the rest (games/racing/README.md "Wheels"): the
tyre squashing on the road, flats, bare rims sparking, torn-off wheels
rolling away, dust on loose ground.

## Damage, drifting and resets

- `setVehiclePower(car, scale)`: scales the engine's torque (a hurt
  engine, a speed limiter, 0 for a wreck).
- `setVehicleWheelGrip(car, wheel, scale)`: scales one tyre's grip (a
  bent wheel, a puncture, a patch of oil).
- `resetVehicle(car)`: stops the wheels and the engine after you move
  the body with `setTransform` (back on the track).
- `removeVehicle(car)`: removes the constraint and its body.

Contacts come through `RigidBodyModule::frameContacts()` like any body's
(the chassis' `VehicleDesc::material` names it); the wheels are casts,
not bodies, and report their ground in `VehicleWheelState::groundBody`.

## Vehicle damage (G438)

Scripted vehicles (`vehicle.spawn`) can take damage; it is off until a script turns it on, so nothing changes for a game that
does not ask. Cost with it on: one scan of the frame's contacts and one water height per damaged vehicle (cloud: 4 to 6 us a
frame for one vehicle, `KHY_VEHICLE_STATS=1` logs it); a few floats and at most 24 dents per vehicle, no meshes.

- `vehicle.damage(id, {on = true, toughness = 1, wade = 0.6})` -> `{on, health, drowned, totalled, hits, dents, power, bent}`
  (call it without a table to read). `khy::VehicleDamage` (khy/VehicleDamage.h) is the pure state.
- A hit costs health `0.0085 * (speed - 3)^1.35 / toughness` (speed in m/s, soft touches under 2.5 m/s and light debris
  cost nothing), adds a dent where it landed, and a hit at a wheel's corner above 6 m/s bends that wheel (less grip, the car
  pulls). Health scales the engine from full down to half at 0 (`setVehicleWheelGrip` / `setVehiclePower`); 0 is totalled.
- Hits come from the chassis' contacts and, for crashes the chassis reports no contact for (a bike's wheel cast meeting a wall),
  from a sudden change of velocity (4 m/s inside 0.12 s; hard braking tops out near 1.5).
- Water: the body's origin more than `wade` m under a lake for 1.2 s drowns the engine: no power until repaired.
- `vehicle.repair(id [, amount])` mends (1 = all); wheels straighten twice as fast; full health clears dents and drowning.
- `vehicle.hit(id, speed [, pos [, push]])` is a hit from a script (a falling load, a meteor). `vehicle.hits()` lists the
  frame's hits `{id, speed, hurt, pos}` for sparks and sounds.
- A bent wheel is drawn toed out. The dents are pressed into the drawn body (on by default since 16 Dec;
  `KHY_VEHICLE_DENTS=0` off), like metal: see the next section.

## Metal that dents, tyres that flex (task 200)

Step 1, the version that runs on every device (khy/VehicleFlex.h). Step 2 (next section) puts a cage under the body so
the dents spread as a car's shell gives, and doors and bumpers come off.

- **Metal.** A Synty car is low-poly: a door can be four corners, so pushing its own vertices showed no dent. Each dent
  now first cuts the body finer where it lands (edges there at most 7 cm; an edge two faces share, also two mesh parts
  such as paint and trim, is cut alike on both, so a dent never opens a seam), then pushes it in: a flat bottom over the
  inner 40% of the dent and a steep rim (`khy::metalDentShape`), never more than 25 cm from where the panel was made.
  The faces' normals turn with the metal, so the dent catches the light. Only dented places grow (a few hundred
  triangles a dent; at most 40,000 for a body), and the body is uploaded only when a dent lands.
  `KHY_VEHICLE_METAL=0` dents the model's own vertices as before (the "before" film); `KHY_VEHICLE_STATS=1` logs
  "vehicle N: K dent(s) pressed in, body T triangles (was U)".
- **Tyres.** A loaded tyre squashes where it meets the road: `khy::tyreDeflection` = load / (carcass 30 kN/m + 200 kN/m
  x pressure / 2.2 bar), so a car's 4 kN corner squashes ~1.7 cm, a soft tyre more, a flat one down to its sidewalls
  (at most 45% of them). The drawn wheel's tread is flattened there, its sidewalls bulge out along the axle, the rim
  (inside 68% of the radius) keeps its shape, and the wheel is drawn lower by the squash so the flat patch sits on the
  road (the physics wheel stays a rigid circle). Redrawn while it rolls or its load changes; a wheel in the air or on
  its rim is drawn as made. `KHY_TYRE_FLEX=0` off, `KHY_TYRE_FLEX=3` three times the squash (to see it).

## A cage that bends, doors and bumpers that come off (task 200, step 2)

`vehicle.damage(id, {on = true, cage = true, parts = true})` (C++: khy::VehicleWreck, made at the vehicle's first hit).
Both are off unless asked for, so a game's cars stay as they were. `KHY_VEHICLE_WRECK=1` turns both on for every
vehicle with damage on (a proof run with no script change), `=springs` or `=femfx` also picks the cage's solver, `=0`
turns them off for all (the "before" film).

- **The cage** (khy/VehicleCage.h). The body is filled with tetrahedra (khy::voxelizeToTets, 0.3 m cells, at most 260;
  a saloon is about 450 corners). The corners inside the volume and on its floor are held: the chassis. The skin's
  corners bend. A hit (each khy::VehicleDamage dent: its place, its push, its depth from the crash's speed) pushes the
  skin corners near it, the full depth over the inner 40% of its reach and less to its rim, and the cage takes it:
  the push spreads to the corners round it, and past a small strain (2%) the metal keeps what it was bent to. No
  corner goes more than 25 cm from where it was made. The drawn body is glued to the cage (each corner to its tet,
  khy::TetEmbedding) and cut finer where a dent lands first (khy::refineNear, as step 1), so a big flat panel bends
  instead of tilting. Its normals turn with their tet, so the dent catches the light. The cage is stepped only while
  it moves (about a second after a hit); a standing car costs nothing.
- **Two solvers.** FEMFX's plastic finite elements (AMD FEMFX, the build's soft-body library; a scene of its own with
  no gravity, the held corners pinned) when the build has it, else the engine's own springs (every tet edge a spring
  that stays stretched or squashed past its yield; every device, phones too). `cage = "springs"` or `"femfx"` picks one;
  `vehicle.damage(id).cage` says which one runs. FEMFX's numbers are first guesses: `KHY_VEHICLE_CAGE_E` (Pa, 2e6) and
  `KHY_VEHICLE_CAGE_YIELD` (Pa, 4e4) change them for a tuning run.
- **Doors and bumpers** (khy/VehicleParts.h). A mesh part named "door" or "bumper" is that part whole. On a one-piece
  Synty shell they are found by where they sit: a door is the side faces between the wheel arches, from the sill to
  the window line (a front door up to 1.15 m long, and a rear one behind it when there is room, as on a saloon; none
  along a pickup's `bed`), a bumper the low faces of the nose and the tail past the wheels. Each hit near a part adds
  its dent depth to the part's harm. A door hangs at 0.10 m and comes off at 0.28 m; a bumper hangs at 0.07 m and comes
  off at 0.18 m (one hit at about 10 m/s dents 0.12 m). A hanging part is a body of its own: a hull of its triangles,
  debris, so characters pass through it. It hangs on a hinge to the chassis that does not collide with it. A door
  hangs on its front edge and swings out up to 80 degrees. A bumper hangs from the end the hit was not on, and its free
  end drops. Torn off, the hinge goes and it falls with a small shove away from the car. It is drawn as a copy of the
  body's model that shows only its own triangles, dented as they were, in the body's paint. The body stops drawing
  them. `vehicle.damage(id).parts` lists `{name, state = "on" | "hanging" | "off", harm}`. A full `vehicle.repair`
  puts every part back on and the cage as made.
- The log says `vehicle N: wreck on: cage on (C corners, femfx), P part(s), body T triangles` at the first hit, and
  `vehicle wreck: door_front_left hangs` / `came off` as they go.
- Not yet: the hood and the boot, glass that breaks, a part that hits the ground hard bending too. The hinge angles
  assume Jolt measures a hinge as the second body's turn about the axis: if a door swings into the car on the film,
  flip `partHinge`'s door limits.

## Parked vehicles (G451)

A standing vehicle is not free: even asleep, Jolt casts every wheel at the ground and steps its engine and gearbox
each physics step, and the engine redraws its body and wheels every frame. `vehicle.park(id, true)` (C++:
`RigidWorld::setVehicleParked`) puts it to sleep with its vehicle constraint off and out of the step, and the engine
stops redrawing it. It wakes by itself when anything wakes its body (a hit, a push, a teleport) or a driver gives it
input (`vehicle.drive`, `player.ride`); `vehicle.woke()` lists the ones that woke this frame (one call covers every
vehicle), so a game can sleep its own per-vehicle work too and pick it up again there. Park them again when they stand.
CB cloud run (`KHY_OPTION_PROOF=parked`, 24 bikes): physics 0.79-0.85 ms a frame unparked, 0.35-0.38 ms parked.

## A load in the bed (G449)

Loose pieces lying in a bed, a trailer or a skip cost a body each while they ride: contacts with the bed and each
other, every step, as long as the vehicle moves. `vehicle.load(id, pieces [, {tip}])` (C++: `RigidWorld::loadBodies`)
takes them out of the simulation as one load: no contacts and nothing to solve, their mass goes onto the vehicle, and
after each step they are put back where they lay in the bed, so they are drawn riding along. `vehicle.state` gives
`load` (kg) and `loadPieces`. The load goes loose again, where it is and moving as the vehicle did, when the vehicle
leans past `tip` degrees (25 by default: loose rubble slides out of a bed from about there), on `vehicle.unload(id [, push])` (a dump, push in m/s), or
when the vehicle is removed. The game decides when to load (once the bed is full, once driving starts); KD's own
bed checks (`shared.pickup.load`, `shared.trailer.load`) list the pieces to pass.

## Ramps, tipper trays, towing and straps

These are options of `vehicle.spawn` and calls on the vehicle; the Lua API's vehicle table has every field.

- **A ramp** (G490, G672): spawn with `ramp = {length, width, thick, time, color}` and `vehicle.ramp(id, true)` slides
  a board out from under the deck and down to the ground while the tailgate folds onto it, so a barrow or a car can go
  up into the bed; `vehicle.ramp(id, false)` stows it. It works on any vehicle with a deck or a bed (a trailer's deck,
  a pickup's or a truck's bed floor), not only on trailers. A vehicle with its ramp out stands on its brakes until it
  is driven; driving off takes the ramp up.
- **A tipper tray** (G305): spawn with `bed` and `tray = {tilt, speed, part}`; `vehicle.tip(id, true)` turns the bed
  up about its back edge and the load slides out behind, `vehicle.tip(id, false)` lowers it. Not together with a ramp.
- **Towing**: `vehicle.hitch(towing, trailer)` joins them at their hitch points (the "hitch" shape in
  `interactions.json`, else a guess); `vehicle.unhitch` lets go.
- **Straps** (G443): `vehicle.strap(loader, trailer)` fixes a vehicle onto another where it stands (a mini loader
  driven up the ramp rides along when the trailer is towed); `vehicle.strap(loader)` takes the straps off.

`vehicle.state(id)` reports `ramp` (0 stowed .. 1 down), `tray` (degrees up), `towedBy` and `strappedTo`.

## Paint (G448)

`vehicle.paint(id, {main, secondary, tertiary, decal})` paints the body model's paint slots (materials named Paint,
Paint2, Paint3, Decal): see docs/MATERIALS.md "Paint". The editor's Surfaces > Paint sets the same on a placed
vehicle model and Save keeps it; a vehicle spawned from that model is drawn with the model's paint copied over.

## Glass (G670)

A vehicle's windows are see-through by default, so the driver shows. vehicle.spawn draws the body's glass at alpha
0.35 (`kVehicleGlassAlpha`): every material whose name says glass or window, in any case. That covers a
`Glass` material, `PolygonCity_Glass_01`, and a `Window` cut. `glass = false` keeps the glass solid, and
`glass = 0.2` sets another alpha. A game's `alpha = {Window = 0.3}` wins for the materials it names. The glass is
drawn in the blended pass after the opaque ones, which is cheap enough for phones too.

Synty vehicles often have their windows painted into the body's atlas. The engine's own `assets/kits/model_cuts.json`
cuts those windows out into a `Window` material for the packs it knows. Every game gets these cuts. A game's
`model_cuts.json` adds to them, and its own cut of the same name for the same model replaces the engine's. To find a
window's rectangle, run with `KHY_UV_PROBE=<part of the model's name>`. This logs the atlas cells with their faces,
box and facing; windows sit high on the cab, facing out.

## Does the rider fit? (G669)

`khy::checkRiderFit` (khy/RiderFit.h, Lua `vehicle.riderFit(id, body)`) says which parts of the seated rider go
through the vehicle's shell, and how deep. The picture check runs it on every vehicle: Chaos Buddies with
`KHY_OPTION_VEHFIT=1` (`games/chaos_buddies/scripts/zz_vehfit.lua`) spawns each vehicle on open ground, seats the
player and holds six views (front, back, left, right, top, close; the close view draws the body 0.3 see-through so
the rider shows in any cab). It logs `VFIT` (fits or not, the worst depth), `VFITP` (each part through the shell),
`VFITTILT` and one `VFITSHOT <vehicle> | <view> | <frame>` per view. Take a shot at each of those frames
(`KHY_SHOTS`), then

    python3 tools/vehicles/vehfit_sheet.py LOG SHOTS_FOLDER OUT

writes one labelled sheet per vehicle (the six views, the build line, the fit and the flagged parts) and an
`index.md` with the flagged list for the whole run. `KHY_OPTION_VEHFIT_LIST="a,b"` picks the vehicles.

## Sound

`khy::EngineSound` (docs/AUDIO.md "Engines and tyres") turns
`VehicleState::rpm`, the throttle and the wheels' slip into an engine and
squealing tyres, with no recordings: feed it every frame and play its
samples from the car.

## Other machines' cars

A car driven on another machine doesn't need a vehicle here: a kinematic
body with the same hull, moved each frame with `moveKinematic` to where
its owner says, pushes and is pushed by the local cars. The racing demo
does this (games/racing/src/Net.cpp).

## Notes

- Drive and read cars in `fixedUpdate` (after the physics step), draw
  them interpolated with `Application::fixedAlpha()`.
- Stepping at 60 Hz is enough for road cars up to ~300 km/h; the
  wheels are cylinder casts (they meet kerbs with their width).
- The Jolt documentation for the vehicle system:
  <https://jrouwe.github.io/JoltPhysics/index.html#vehicles>
