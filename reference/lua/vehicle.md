# vehicle

Drivable bikes and cars made from a model.

Vehicles on Jolt's vehicle physics (docs/VEHICLES.md "From Lua"), made from a model whose wheels are separate parts
with "wheel" in their names, as Synty's packs name them. Two wheels make a motorcycle that stays upright and leans
into turns; four make a car, six a truck (the front axle steers, the middle and rear drive). The model faces +Z. Sit the player on one with player.ride. A script's vehicles go when
it reloads.


## vehicle.damage(id, opts?) -> state

Turns a vehicle's damage on and reads it; a cage that bends and parts that come off.

Off until on = true (G438): a hit costs health and dents the body where it landed, a hit at a corner bends that
wheel, health below 1 weakens the engine, deep water drowns it (vehicle.repair mends it). cage = true puts the
body on a cage that bends like sheet metal (task 200: FEMFX when the build has it, else springs; "femfx" or
"springs" picks one); parts = true lets doors and bumpers hang after a hard hit near them and tear off after more
(docs/VEHICLES.md "A cage that bends, doors and bumpers that come off"). Both are set up at the first hit.

- `id` (integer): The vehicle
- `opts` (table, optional): {on, toughness (2 = half the hurt), wade (m of water that drowns it), cage (true, "femfx" or "springs"), parts}
- returns `state` (table): {on, health, drowned, totalled, hits, bent, dents, power, cage (the solver or "none"), parts = {{name, state, harm}, ...}}

```lua
vehicle.damage(car, {on = true, cage = true, parts = true})
for _, p in ipairs(vehicle.damage(car).parts) do print(p.name, p.state) end
```

## vehicle.drag(id, target, opts?) -> ok, why

Pulls a vehicle's drag point toward the hands on a soft spring.

The drag point (its own space: at, default its hitch point, a trailer's drawbar eye) is held to target (world) by
a spring that touches nothing else; call it every frame with where the hands are, and nil to let go. Bring the
eye to a tow ball and vehicle.hitch it there.

- `id` (integer): The vehicle
- `target` (Vec|nil): Where the hands are (world); nil lets go
- `opts` (table, optional): {at (Vec, its own space), strength (Hz, default 3: 1 soft to 6 firm)}
- returns `ok` (boolean): true, or nil
- returns `why` (string): Why not, when it is nil

## vehicle.drive(id, input)

Sets a vehicle's throttle, brake and steering.

Stays until changed. throttle -1..1 (below 0 reverses once stopped), steer -1 left .. 1 right, brake and handBrake
0..1. player.ride drives with the player's own keys unless told drive = false.

- `id` (integer): The vehicle
- `input` (table): {throttle, brake, steer, handBrake}

## vehicle.follow(id, pos, forward, up, velocity?)

Puts a vehicle exactly where another PC says it is, turned and moving so.

For a copy of a vehicle that another PC drives (online): set it from what that PC sends (vehicle.state's pos,
forward and up, and how fast it goes). The wheels keep their state and it is not lifted, unlike vehicle.reset.

- `id` (integer): The vehicle (vehicle.spawn)
- `pos` (Vec): Where it is (vehicle.state pos)
- `forward` (Vec): Its front in the world (vehicle.state forward)
- `up` (Vec): Its top in the world (vehicle.state up)
- `velocity` (Vec, optional): m/s, default still

```lua
vehicle.follow(id, Vec(0, 0.5, 0), Vec(0, 0, 1), Vec(0, 1, 0), Vec(0, 0, 4))
```

## vehicle.hit(id, speed, pos?, push?) -> hurt

Hits a vehicle from a script, as a falling load or a meteor would.

Costs health and dents the body where it lands. Needs vehicle.damage(id, {on = true}).
- `id` (integer): The vehicle
- `speed` (number): How fast it is hit, m/s
- `pos` (Vec, optional): Where, in the world (default its nose)
- `push` (Vec, optional): The way it is pushed (default back along its way)
- returns `hurt` (number): Health lost, 0..1

## vehicle.hitch(towing, trailer, opts?) -> ok, why

Hitches a trailer behind a vehicle.

A ball joint from the towing vehicle's hitch point to the trailer's, so the trailer turns and tilts behind it and its
load rides along. Each point is in its vehicle's own space: its "hitch" shape in interactions.json (drag it onto the
tow ball or the drawbar's eye in the editor's Interactions), else a guess (the middle of the back for a car, the tip
of the drawbar for a trailer). snap (default true) first puts the trailer straight behind with its hitch on the
other's. Gives nil and the reason when the trailer is hitched already or it would make a circle.

- `towing` (integer): The vehicle that pulls
- `trailer` (integer): The vehicle pulled (any vehicle; a trailer rolls freely)
- `opts` (table, optional): {at (Vec, towing's own space), trailerAt (Vec, trailer's own space), snap (boolean)}
- returns `ok` (boolean): true, or nil
- returns `why` (string): Why not, when it is nil

```lua
local car = vehicle.spawn("POLYGON_Construction/SK_Veh_Pickup_01", Vec(0, 0.5, 0))
local cart = vehicle.spawn("POLYGON_Construction/SK_Veh_Trailer_01", Vec(0, 0.5, -6), {bed = 2.2})
vehicle.hitch(car, cart)
```

## vehicle.hits() -> hits

The hits that cost a vehicle health this frame.

For sparks, sounds or a flash on the HUD.
- returns `hits` (table): A list of {id, speed, hurt, pos = Vec}, empty most frames

## vehicle.kind(name) -> kind

One kind of vehicle from data/vehicles.json, or nil.

The entry as written, with kind and label filled in (label is the kind when the file has none).
- `name` (string): The kind's name
- returns `kind` (table): {kind, label, model, standin, vehicle, ...} or nil

```lua
local k = vehicle.kind("motorbike"); print(k and k.model)
```

## vehicle.kinds() -> kinds

The game's kinds of vehicle from data/vehicles.json, in the file's order.

Each entry as written, the game's own fields too (a price, a load), with kind and label filled in. Empty without the file.
- returns `kinds` (table): { {kind, label, model, standin, vehicle, ...}, ... }

```lua
for _, k in ipairs(vehicle.kinds()) do print(k.kind, k.label) end
```

## vehicle.load(id, pieces, opts?) -> taken, kg

Carries loose pieces lying in it as one load until it tips or is dumped.

The pieces (as carry.inside lists them, or body ids) leave the physics: no contacts, nothing to solve, so a full bed
of rubble costs what one body does while it drives. Their weight goes onto the vehicle and they are drawn riding
where they lay. They go loose again, where they are and as fast as the vehicle, when it leans past tip degrees
(tipped), in a crash (its speed changing faster than jolt m/s^2: they go on at the speed it had), on
vehicle.unload (dumped), or when the vehicle is removed. Pieces already in a load, fixed or jointed
ones are left out; call it again to add more.

- `id` (integer): The vehicle
- `pieces` (table): The pieces: a list of carry.inside pieces ({body = ...}) or body ids
- `opts` (table, optional): {tip, jolt}: tip, degrees off upright that let it all go (default 25: rubble slides out of a bed from about there); jolt, m/s^2 of speed change that shakes it loose (default 12, harder than full braking; 0 never)
- returns `taken` (integer): How many it took now
- returns `kg` (number): The whole load now

```lua
local pieces = shared.pickup.load()
local taken, kg = vehicle.load(truck, pieces)
print(("%d pieces, %.0f kg ride as one"):format(taken, kg))
```

## vehicle.paint(id, paint?) -> paint

Paints a vehicle's body in its own colours and decal (models.paint on its body).

As models.paint on the vehicle's body model; its wheels keep their own look.
- `id` (integer): The vehicle
- `paint` (table, optional): {main, secondary, tertiary, decal} as models.paint; left out: only read it
- returns `paint` (table): {main, secondary, tertiary, decal, slots} as models.paint

```lua
vehicle.paint(truck, {main = Vec(0.1, 0.3, 0.8), tertiary = false})
```

## vehicle.park(id, on?) -> parked

Parks a vehicle so it costs nothing until it is used.

A parked vehicle sleeps: its wheels, engine and tyres are not stepped, so a yard full of them costs no physics
time, and the engine stops redrawing it. It stops where it is. It wakes by itself (parked false again) when
anything wakes it: a hit, a push, a teleport, or a driver (vehicle.drive, a rider). vehicle.woke() lists the ones
that woke this frame, so a script can sleep its own work for a vehicle too. Without on it only tells.

- `id` (integer): The vehicle
- `on` (boolean, optional): true parks it, false wakes it; nil only reads
- returns `parked` (boolean): Whether it is parked now

```lua
for _, id in ipairs(myCars) do vehicle.park(id, true) end
hook.Add("Think", "cars.wake", function()
  for _, id in ipairs(vehicle.woke()) do print("car " .. id .. " woke") end
end)
```

## vehicle.ramp(id, out?) -> t, why

Slides a vehicle's ramp (a trailer's or a truck bed's) out and down, or stows it.

For a vehicle spawned with ramp = {...}. out true: the board slides back from under the deck, tips down to the
ground and the tailgate folds onto it (its box leaves the chassis, so a barrow or a car goes up into the bed); down,
it is a still body. out false stows it and shuts the tailgate. It comes up by itself when the vehicle is pulled
away. Leave out `out` to only read how far it is. Gives nil and the reason when it has no ramp, or it is moving.

- `id` (integer): The vehicle
- `out` (boolean, optional): true out and down, false stowed
- returns `t` (number): How far out: 0 stowed .. 1 down, or nil
- returns `why` (string): Why not, when it is nil

```lua
vehicle.ramp(cart, true) -- E at its back: down it comes
```

## vehicle.remove(id)

Takes a vehicle out of the world.

A rider on it gets off by itself.
- `id` (integer): The vehicle

## vehicle.repair(id, amount?) -> health

Mends a damaged vehicle, wholly or in part.

Wheels straighten twice as fast as health returns; full health clears the dents and a flooded engine.
- `id` (integer): The vehicle
- `amount` (number, optional): How much, 0..1
- returns `health` (number): Its health now, 0..1

## vehicle.reset(id, pos?, yaw?)

Puts a vehicle back upright and still.

Where it is (a little higher), or at pos with that yaw.
- `id` (integer): The vehicle
- `pos` (Vec, optional): Where to put it
- `yaw` (number, optional): Which way it faces, degrees

## vehicle.riderFit(id, rider, margin?) -> fit

Tells whether a seated body goes through the vehicle's shell.

Lists the parts that stick out by more than the margin, deepest first, such as the feet through the floor or the head through the roof.
- `id` (integer): The vehicle
- `rider` (InstanceId): The seated body (player.rideBody())
- `margin` (number, optional): How deep still counts as fitting, in metres
- returns `fit` (table): {fits, worst, checked, hidden, parts = {{part, depth, bone, pos, count}, ...}}; hidden counts points through a surface but inside the body's solid, which are not seen

## vehicle.spawn(model, pos?, opts?) -> id, why

Makes a drivable vehicle from a model.

Instead of a model name, give a placed model's id (and nil for pos): that copy becomes the vehicle where it stands,
hidden while it lives, and follows when the editor moves it. The editor's Vehicle component does this.
Options: yaw (degrees), mass (kg), torque (Nm), rpm, steer (degrees of front lock), grip, shift (s a gear change takes, 0.3), gear (one forward gear of this ratio: no shifting), arcadeGrip (above 0, 1/s: a car that never slides sideways or spins, 12 is tight), lean (a bike's, degrees),
arcade (G541, a bike: true sets its lean from the turn instead of balancing it, no wobble, and it never falls on its own;
fallOnlyOver = N s, about 600, the knock that tips it; leanRate = 1/s, 8, how fast the lean follows),
seat (where a rider's hips go, in the vehicle's own space), bed (m: an open load bed that long at the back, a pickup's, so a load lies in it and rides along; bedFloor its floor's top, bedWall its sides' height and bedWidth its width inside the sides, m; 0 the chassis's),
hide (list of words: parts whose names have one in them are left out, such as a flat trailer's "Ramp"s), bedColor (Vec: draws the bed's sides and tailgate in that colour, for a model that has none, such as a flat trailer made a debris loader; bedSkirt m they reach down over the deck's edge, bedRim the colour of the rim along their tops and the corner posts), ramp ({length, width, thick (m), time (s), color}: a board stowed under the deck that vehicle.ramp slides out and down to the ground while the tailgate folds onto it; a trailer's deck, or a bed vehicle's bed floor such as a pickup's or a container truck's, G672), tray (a tipper's: {tilt (degrees up, 50), speed (degrees a second, 8), force (kept for the game), part (the model's parts whose names have this in them turn with the tray, "tray")}: the bed's floor and walls turn up about the bed's back edge when vehicle.tip says so, the tailgate swinging open so the load slides out; needs bed, not with ramp), scale (0.25..4: the model drawn that size and its wheels, bed and hitch with it, such as a small trailer from a big one's model; the bed options are in the scaled sizes),
alpha (table {MaterialName = 0..1}: those materials of the body drawn see-through, a car's windows, see models.materialAlpha),
seeThrough (true: the camera fade may fade it like any item in the way; left out the vehicle stays solid),
trailer (true: nothing drives or steers its wheels, it rolls behind what tows it, see vehicle.hitch; a model with two wheels side by side on one axle always is one, and its bed is open with only a low drawbar in front). Gives nil and the reason when the model has no two,
four or six wheel parts, or there are 32 vehicles already. A vehicle kind from data/vehicles.json: vehicle.spawnKind.

- `model` (string|InstanceId): A model as models.load takes it, e.g. POLYGON_Street_Racer/SM_Veh_Motorbike_01, or a placed model
- `pos` (Vec, optional): Where its origin goes (a little above the ground); nil for a placed model
- `opts` (table, optional): {yaw, mass, torque, rpm, steer, grip, shift, gear, arcadeGrip, lean, seat, bed, bedFloor, bedWall, bedWidth, bedColor, bedRim, bedSkirt, ramp, tray, scale, trailer, hide, alpha, seeThrough, mayFall (a scripted fall: the test-run spawn and fall guards leave it alone)}
- returns `id` (integer): The vehicle, or nil
- returns `why` (string): Why not, when it is nil

```lua
local bike = vehicle.spawn("POLYGON_Street_Racer/SM_Veh_Motorbike_01", Vec(3, 0.5, 0))
player.ride(bike)
```

## vehicle.spawnKind(kind, pos, opts?) -> id, why

Makes a vehicle of a kind in the game's data/vehicles.json (its model and options).

G942. The kind's model, or its standin when the model can't be made (its pack is not installed), with the kind's
"vehicle" options and opts over them; then the same as vehicle.spawn (and the same spawn guard in test runs).
vehicle.state gives its kind. data/vehicles.json is a list: {kind, label, model, standin, vehicle = {...}} plus the
game's own fields, which the engine leaves alone. The editor's Game data panel edits it; a save is read at the next call.

- `kind` (string): The kind's name in data/vehicles.json
- `pos` (Vec): Where its origin goes (a little above street or yard ground)
- `opts` (table, optional): vehicle.spawn's options over the kind's own (yaw, mayFall, ...)
- returns `id` (integer): The vehicle, or nil
- returns `why` (string): Why not, when it is nil

```lua
local truck = vehicle.spawnKind("pickup_truck", Vec(4, 0.4, 10), { yaw = 90 })
```

## vehicle.state(id) -> state

Where a vehicle is and how fast it goes.

{pos, yaw, right, up and forward (its own axes in the world, unit Vecs: they follow it when it leans or tips), speed (m/s along its front), rpm, gear, wheelsOnGround, seat (where the rider sits), trailer (true for a trailer), towedBy (the vehicle pulling it, while hitched), strappedTo (the vehicle it is strapped onto, vehicle.strap), hitchGap (m between the two hitch points now, about 0 while it holds), ramp (0 stowed .. 1 down, when it has one), tray (degrees up, a tipper's, vehicle.tip), trayHinge (what the tray turns about: its floor's back bottom edge, in the model's space), bodyMin and bodyMax (its body's box in the model's space after any turn to face +Z), turned (that turn: +90 the model's +X end to the front, -90 its -X end, 0 none), parked (vehicle.park), load (kg carried as one load, vehicle.load), loadPieces, body (the body's model copy), kind (its kind in data/vehicles.json, vehicle.spawnKind), fallen (a bike on its side; an arcade bike stays so until vehicle.upright), lean (a bike's, degrees, + to its right)}.
- `id` (integer): The vehicle
- returns `state` (table): {pos, yaw, right, up, forward, speed, rpm, gear, wheelsOnGround, seat, trailer, towedBy, strappedTo, hitchGap, ramp, tray, trayHinge, bodyMin, bodyMax, turned, parked, load, loadPieces, body, kind, fallen, lean}

## vehicle.strap(id, onto?) -> ok, why

Straps a vehicle onto another where it stands now, or takes the straps off.

A fixed joint between the two bodies (they pass through each other): a mini loader driven up a trailer's ramp onto
its deck rides along as the trailer is towed (G443). onto nil takes the straps off and wakes it, to drive off.
vehicle.state's strappedTo says what it is on.

- `id` (integer): The vehicle strapped down
- `onto` (integer, optional): The vehicle it goes onto; nil takes the straps off
- returns `ok` (boolean): true when done
- returns `why` (string): Why not (the same vehicle, a circle of straps, the physics engine)

```lua
if (vehicle.state(loader).pos - deck):length() < 0.5 then vehicle.strap(loader, trailer) end
```

## vehicle.tip(id, on?) -> angle, why

Tips a tipper's tray up, or lowers it.

For a vehicle spawned with tray = {...} (G305). on true: the bed's floor and walls turn up about the bed's back edge
to the tray's tilt at its speed, the tailgate swinging open, so what lies in the bed slides out behind; the model's
tray parts turn with them. on false lowers it and shuts the tailgate. Leave out `on` to only read the angle.
vehicle.state's tray says it too. Gives nil and the reason when it has no tray.

- `id` (integer): The vehicle
- `on` (boolean, optional): true up, false down; nil only reads
- returns `angle` (number): The tray's angle now (degrees up), or nil
- returns `why` (string): Why not, when it is nil

```lua
local id = vehicle.spawn("SK_Veh_Truck_01_DumpTray_01", at, { bed = 3.6, tray = { tilt = 50 } })
vehicle.tip(id, true) -- at the bin: up it goes, the load slides out
```

## vehicle.unhitch(trailer)

Takes a trailer off its hitch.

It stays where it is and rolls freely. A trailer that isn't hitched is left as it is.
- `trailer` (integer): The trailer

## vehicle.unload(id, push?) -> n

Lets a vehicle's load go loose again.

Each piece moves on as the vehicle did, plus push (a dump out of the back). Nothing loaded is 0.
- `id` (integer): The vehicle
- `push` (Vec, optional): m/s added to every piece
- returns `n` (integer): How many went loose

## vehicle.upright(id, seconds?)

Stands a fallen bike back on its wheels where it lies.

G541. Turned upright about its heading over seconds (eased, lifted a little, still); an arcade bike rides again. A game's "pick the bike up" button.
- `id` (integer): The vehicle
- `seconds` (number, optional): How long it takes (0.5)

## vehicle.woke() -> ids

The parked vehicles that woke this frame.

Each parked vehicle that woke by itself (hit, pushed, driven) once, in the frame it woke. One call a frame covers every vehicle.
- returns `ids` (table): The vehicles, a list (empty most frames)
