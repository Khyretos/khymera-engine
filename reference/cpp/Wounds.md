# khy/Wounds.h

Vital points and wounds (task 186): what a hit does to the body beyond its health. A thrust into the neck or the head kills at once; an edge that has cut deep enough into a limb takes it off (and everything further out on it); a lost weapon arm drops the weapon and puts the fighter in pain; a lost leg puts it on the ground, crawling; the neck cut through kills. Plain bookkeeping over the hurt boxes' parts (khy/Hitboxes.h), no physics and no drawing: khy::Combatant keeps one (Combatant::setParts) and says what happened in each HitEvent; the game drops the weapon, plays the scream, hides the cut part and spawns it as a piece (task 177 draws the cut itself).

- `enum class StrikeCut : uint8_t`: How a strike meets the body: Blunt (a fist, a kick, a hammer, a blade landing flat) only hurts, an Edge (a sword's cut) can take a limb off, a Point (a thrust with a dagger, a spear, a sword's tip) kills on a vital point.
- `const char* toString(StrikeCut c)`: The cut's name ("blunt", "edge", "point").
- `bool strikeCutNamed(const std::string& name, StrikeCut& out)`: The cut named `name` ("blunt", "edge", "point"); false when the name is none of them.
- `enum class Limb : uint8_t`: The limb a hurt box belongs to. Head covers the neck and the head (the neck cut through takes the head).
- `const char* toString(Limb l)`: The limb's name ("head", "left arm" ...; "" for None).
- `Limb limbOf(const std::string& name, int* depth = nullptr)`: The limb of a hurt box from its name ("left forearm", "upperarm_l", "calf_r", "neck"), and how far out on it the part sits (`depth`: 0 at the body: the neck, an upper arm, a thigh; 1 the head, a forearm, a calf; 2 a hand, a foot). None for the body (pelvis, chest, belly, tail ...).
- `struct WoundDefaults`: The wound numbers applyWoundDefaults gives a person's hurt boxes.
- `void applyWoundDefaults(HitboxSet& set, const WoundDefaults& d = {})`: Sets BoneCapsule::severHealth, vital and cutResistance on every capsule from its name (limbOf): the neck and the limbs can be cut off, the head and the neck are vital, every part resists a blade. A tail keeps what it had.
- `struct WoundResult`: What one hit did to the body.
- `class Wounds`: One body's wounds: which parts are cut off, how much each part took, whether it still holds its weapon.
- `void setParts(const HitboxSet& set)`: Reads each capsule's severHealth, vital flag and limb (by its name). Nothing is cut.
- `void clear()`: Everything back on, nothing taken (a new round).
- `WoundResult take(int part, float damage, StrikeCut cut, bool leftHanded = false, float energy = -1.0f)`: A clean hit on `part` (HurtBox::part; -1 = the upright capsule: nothing happens) for `damage` with `cut`. `leftHanded`: the weapon is in the left hand. `energy` (J, task 177): what an edged blade carries into it; below 0 = not known, no resistance rule. With it, a part with a cut resistance is cut through at once by a blade that carries more (and comes off, when it can be cut off), and stops a blade that carries less.
- `size_t parts() const`: How many parts it knows.
- `bool off(int part) const`: True when `part` has been cut off.
- `bool limbOff(Limb limb) const`: True when any part of `limb` has been cut off.
- `int limbsOff() const`: How many limbs have lost a part (the head counts).
- `bool armed() const`: False once the weapon arm came off (the weapon was dropped).
- `bool crawling() const`: True once a leg came off: the body crawls.
- `Limb limbOfPart(int part) const`: The limb `part` belongs to.
- `float damageTo(int part) const`: Damage `part` has taken in all (any cut).
- `float severLeft(int part) const`: Edged damage `part` can still take before it comes off (0 for a part that doesn't).
- `float cutResistance(int part) const`: The energy (J) an edge spends cutting all the way through `part` (0 = none known).
- `bool vital(int part) const`: True when a thrust into `part` kills.
- `int worstPart() const`: The part still on that has taken the most damage, where a hurt fighter holds its wound; -1 when none took any.
