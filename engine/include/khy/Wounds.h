#pragma once
// Vital points and wounds (task 186): what a hit does to the body beyond its health. A thrust into the neck or the head
// kills at once; an edge that has cut deep enough into a limb takes it off (and everything further out on it); a lost
// weapon arm drops the weapon and puts the fighter in pain; a lost leg puts it on the ground, crawling; the neck cut
// through kills. Plain bookkeeping over the hurt boxes' parts (khy/Hitboxes.h), no physics and no drawing: khy::Combatant
// keeps one (Combatant::setParts) and says what happened in each HitEvent; the game drops the weapon, plays the scream,
// hides the cut part and spawns it as a piece (task 177 draws the cut itself).
//
//   khy::HitboxSet set = khy::hitboxesFromBodyShape(khy::BodyShape::fit(model));
//   khy::applyZoneScales(set);
//   khy::applyWoundDefaults(set);          // the neck and the limbs can be cut off, the head and the neck are vital
//   combat.get(fighter).setParts(set);
//   ...
//   attack.cut = khy::StrikeCut::Edge;     // a sword's cut (a fist, a hammer or a blade's flat stays Blunt)
//   for (const khy::HitEvent& h : combat.step(dt))
//       if (h.severed) hidePart(h.target, h.part);
//
// Only edged hits cut and only points kill on a vital point, so a game that never sets a cut (fists, the presets) and
// never calls applyWoundDefaults plays as before.
//
// Credit: original (task 186, from Kees's direction of 2026-11-15 in research/souls-dungeon-tools.md section 5b; the
// rules are ours, no source).

#include "khy/Hitboxes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// How a strike meets the body: Blunt (a fist, a kick, a hammer, a blade landing flat) only hurts, an Edge (a sword's
// cut) can take a limb off, a Point (a thrust with a dagger, a spear, a sword's tip) kills on a vital point.
enum class StrikeCut : uint8_t { Blunt, Edge, Point };
// The cut's name ("blunt", "edge", "point").
const char* toString(StrikeCut c);
// The cut named `name` ("blunt", "edge", "point"); false when the name is none of them.
bool strikeCutNamed(const std::string& name, StrikeCut& out);

// The limb a hurt box belongs to. Head covers the neck and the head (the neck cut through takes the head).
enum class Limb : uint8_t { None, Head, ArmLeft, ArmRight, LegLeft, LegRight };
// The limb's name ("head", "left arm" ...; "" for None).
const char* toString(Limb l);
// The limb of a hurt box from its name ("left forearm", "upperarm_l", "calf_r", "neck"), and how far out on it the part
// sits (`depth`: 0 at the body: the neck, an upper arm, a thigh; 1 the head, a forearm, a calf; 2 a hand, a foot).
// None for the body (pelvis, chest, belly, tail ...).
Limb limbOf(const std::string& name, int* depth = nullptr);

// The wound numbers applyWoundDefaults gives a person's hurt boxes.
struct WoundDefaults {
    // Damage from edged hits (after the zone's scale) before the part comes off; 0 = it never does.
    float neck = 45.0f;
    float upperArm = 40.0f, forearm = 30.0f, hand = 20.0f;
    float thigh = 60.0f, calf = 45.0f, foot = 30.0f;
    // A thrust into these kills at once.
    bool vitalHead = true, vitalNeck = true;
    // Task 177: the energy (J) an edge spends cutting all the way through (BoneCapsule::cutResistance). A one-handed
    // sword's clean cut carries about 150-250 J (khy::Moveset: its mass and tip speed): a hand or a forearm in one blow,
    // an upper arm or the neck from a good one, a thigh only from a heavy weapon; the skull and the body stop it.
    float neckResist = 260.0f, headResist = 600.0f, bodyResist = 700.0f;
    float upperArmResist = 280.0f, forearmResist = 200.0f, handResist = 110.0f;
    float thighResist = 480.0f, calfResist = 340.0f, footResist = 200.0f;
};
// Sets BoneCapsule::severHealth, vital and cutResistance on every capsule from its name (limbOf): the neck and the
// limbs can be cut off, the head and the neck are vital, every part resists a blade. A tail keeps what it had.
void applyWoundDefaults(HitboxSet& set, const WoundDefaults& d = {});

// What one hit did to the body.
struct WoundResult {
    bool kills = false;        // it dies of it now (a vital thrust, the neck cut through)
    bool vital = false;        // ... because of a vital point
    bool severed = false;      // the struck part came off (with every part further out on its limb)
    Limb limb = Limb::None;    // the limb that lost a part
    std::vector<int> partsOff; // the parts that came off with this hit
    bool dropsWeapon = false;  // the weapon arm came off: the weapon falls
    bool pain = false;         // an arm came off: the fighter is held in pain (CombatStats::painTime)
    bool crawls = false;       // the first leg came off: down, and crawling from now on
    // Task 177, blade resistance (an edged hit given its energy): the energy the part took out of the blade (J), what
    // the blade has left, whether it cut all the way through (the part comes off at once when it can) or stopped in it.
    float absorbed = 0.0f, energyLeft = 0.0f;
    bool through = false, stuck = false;
};

// One body's wounds: which parts are cut off, how much each part took, whether it still holds its weapon.
class Wounds {
public:
    // Reads each capsule's severHealth, vital flag and limb (by its name). Nothing is cut.
    void setParts(const HitboxSet& set);
    // Everything back on, nothing taken (a new round).
    void clear();
    // A clean hit on `part` (HurtBox::part; -1 = the upright capsule: nothing happens) for `damage` with `cut`.
    // `leftHanded`: the weapon is in the left hand. `energy` (J, task 177): what an edged blade carries into it; below 0
    // = not known, no resistance rule. With it, a part with a cut resistance is cut through at once by a blade that
    // carries more (and comes off, when it can be cut off), and stops a blade that carries less.
    WoundResult take(int part, float damage, StrikeCut cut, bool leftHanded = false, float energy = -1.0f);

    // How many parts it knows.
    size_t parts() const { return m_parts.size(); }
    // True when `part` has been cut off.
    bool off(int part) const;
    // True when any part of `limb` has been cut off.
    bool limbOff(Limb limb) const;
    // How many limbs have lost a part (the head counts).
    int limbsOff() const;
    // False once the weapon arm came off (the weapon was dropped).
    bool armed() const { return !m_weaponLost; }
    // True once a leg came off: the body crawls.
    bool crawling() const { return limbOff(Limb::LegLeft) || limbOff(Limb::LegRight); }
    // The limb `part` belongs to.
    Limb limbOfPart(int part) const;
    // Damage `part` has taken in all (any cut).
    float damageTo(int part) const;
    // Edged damage `part` can still take before it comes off (0 for a part that doesn't).
    float severLeft(int part) const;
    // The energy (J) an edge spends cutting all the way through `part` (0 = none known).
    float cutResistance(int part) const;
    // True when a thrust into `part` kills.
    bool vital(int part) const;
    // The part still on that has taken the most damage, where a hurt fighter holds its wound; -1 when none took any.
    int worstPart() const;

private:
    // One hurt box's wound state.
    struct Part {
        Limb limb = Limb::None;
        int depth = 0;
        bool vital = false;
        float severMax = 0.0f, severLeft = 0.0f;
        float resist = 0.0f;
        float taken = 0.0f;
        bool off = false;
    };
    // The part `part`, or null when there is no such part.
    const Part* at(int part) const;
    std::vector<Part> m_parts;
    bool m_weaponLost = false;
};

} // namespace khy
