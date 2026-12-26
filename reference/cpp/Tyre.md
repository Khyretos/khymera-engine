# khy/Tyre.h

A tyre's life beyond its friction curve: how hot it is, how worn, how much air is in it, how load and the ground change its grip, and what's left of it after a crash. RigidWorld runs one per vehicle wheel (the grip it gives goes into the wheel's friction every step) and reports it in VehicleWheelState; docs/VEHICLES.md "Tyres".

- `struct TyreDesc`: What the sims do, and what's here (docs/VEHICLES.md has the sources): - Heat in two layers, as rFactor 2 and Assetto Corsa model it: the tread's surface heats fast from sliding (the friction's power, force x slip speed) and cools in the air, faster with speed; the carcass and the air inside warm slowly from the rubber flexing as it rolls (more when it's soft) and from the surface. Grip peaks in a temperature window: cold tyres slide, overheated ones go greasy. - Pressure follows the air's temperature (the gas law), and a puncture lets it out. A soft tyre flexes more (heat, drag), a flat one runs on its sidewalls, and past that the rim meets the road. - Wear from sliding, much faster when overheated; a worn-out tyre blows. - Load sensitivity (BeamNG's noLoadCoef / fullLoadCoef, every sim's rule): twice the load gives less than twice the grip, so weight moving across the car in a corner costs grip (balance, not rails). - The ground: each surface its own grip, rolling drag and shape of the friction curve. On loose gravel, dirt or snow the grip hardly drops once the tyre slides (it digs in: rally cars slide on purpose). Every number costs a few multiplies a step per wheel.
- `enum class TyreCondition : uint8_t`: How much of the tyre is there.
- `struct GroundGrip`: A kind of ground (RigidWorld::setGroundGrip by BodyDesc::material).
- `static GroundGrip tarmac()`: Named grounds (tuned from the numbers in docs/VEHICLES.md "Tyres").
- `static GroundGrip concrete()`: a touch less than tarmac
- `static GroundGrip gravel()`: loose: sliding keeps most of the grip
- `static GroundGrip dirt()`: packed earth
- `static GroundGrip grass()`: slippery, soft
- `static GroundGrip mud()`: little grip, the most drag
- `static GroundGrip snow()`: packed snow
- `static GroundGrip ice()`: almost none
- `class Tyre`: One tyre's state and its update.
- `void setDesc(const TyreDesc& d)`: Sets what the tyre is.
- `const TyreDesc& desc() const`: What the tyre is.
- `struct Step`: What the wheel did this step (RigidWorld fills it from Jolt).
- `void update(const Step& s)`: Moves the tyre forward by one step.
- `float grip() const`: Grip x from temperature, pressure, wear and what's left of it (not the ground or the load: those are per contact, see below).
- `float loadFactor(float load, float nominalLoad) const`: Grip x for `load` N against `nominalLoad` (the car at rest): the load-sensitivity rule, (load / nominal)^-k, kept within 0.7..1.3.
- `float radiusScale() const`: The tyre's radius now as a share of its full radius (flat and on the rim are lower).
- `float dragScale() const`: Extra rolling resistance from being soft or gone (x the ground's).
- `float surfaceTemp() const`: C
- `float coreTemp() const`: C
- `float pressure() const`: bar now
- `float wear() const`: 0 new .. 1 gone (it blows)
- `float slidePower() const`: W the tread slid off in the last step (smoke, marks)
- `TyreCondition condition() const`: inflated, flat, rim or off
- `void puncture(float leak = 0.4f)`: Damage and service. starts losing air: `leak` of the cold pressure a second
- `void setCondition(TyreCondition c)`: anything but Inflated lets all the air out
- `void setTemperature(float surface, float core)`: tyre warmers, a pit stop's fresh set
- `void replace()`: a new tyre: cold (ambient), full, unworn, inflated
- `void setAmbient(float c)`: the air temperature, C: what the tyre cools toward
