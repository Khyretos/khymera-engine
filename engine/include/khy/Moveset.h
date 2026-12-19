#pragma once
// Movesets (task 175): weapons, their combo tables and the body that swings
// them, on top of khy/Combat.h. Weight means intention, not slowness: every
// move has a wind-up you can feint out of, a committed active part and a
// short recovery that chains into the next move. Light x3 and heavy x2 with
// switches between them, directional swings (left, right, overhead, thrust)
// mirrored for a left-handed fighter, and builds that trade speed for power.
//
//   khy::Weapon sword;
//   khy::loadWeaponFile("assets/combat/sword_shield.combo.json", sword);
//   khy::ComboRunner combo(sword, khy::Build::light(), khy::Hand::Right);
//   combo.press(khy::MoveInput::Light, khy::SwingFrom::Left);   // buffered 0.3 s
//   combo.update(world.get(hero), dt);                            // starts it when it can
//   if (const khy::MoveStart* m = combo.started()) play(m->clip, m->mirror, m->rate);
//
// docs/COMBAT.md "Movesets"; tests/test_moveset.cpp.
#include "khy/Combat.h"

#include <filesystem>
#include <string>
#include <vector>

namespace khy {

// The kind of attack input: light or heavy.
enum class MoveInput : uint8_t { Light, Heavy };
// The input's name.
const char* toString(MoveInput in);
// Which hand: right or left.
enum class Hand : uint8_t { Right, Left };

// A body: mass, strength and agility (Kees: "If you are a lighter built
// person or character, you should be able to move faster and attack
// faster with less power"). 1 = an average fighter of 75 kg.
//  - agility scales the clip rate and move speed (wind-up and recovery
//    shrink; the active part keeps most of its length so a hit still reads),
//  - strength scales damage, poise damage, knockback and momentum,
//  - mass scales poise and how far a blow moves you (CombatStats::mass),
//    and slows you a little.
struct Build {
    std::string name = "medium";
    float mass = 75.0f;
    float strength = 1.0f;
    float agility = 1.0f;

    static Build light();  // 60 kg, quick, hits softer
    static Build medium(); // 75 kg
    static Build heavy();  // 95 kg, slow, hits hard, hard to move

    // How much faster than average this body moves and swings (agility
    // against mass). About 1.2 light, 1 medium, 0.85 heavy.
    float speed() const;
    // How much harder it hits (strength with a little of the mass behind it).
    float power() const;
    AttackDesc apply(AttackDesc a) const;   // the attack timed by speed() and hitting with power()
    CombatStats apply(CombatStats s) const; // the body's mass, poise, stamina and dodge for this build
};

// One move of a weapon's combo table.
struct ComboMove {
    std::string id;     // "L1", "H2", "L2_from_H1"...
    // The animation it plays: names to try in order, "Sword_Regular_A|Sword_Attack"
    // (UAL 2's clip when the pack is there, UAL 1's otherwise); clipNames() splits it.
    std::string clip;
    // The names of the clips this move plays.
    std::vector<std::string> clipNames() const;
    MoveInput input = MoveInput::Light;
    // The sides this move swings from. The first is the clip's own side;
    // pressing with another listed side swings from there (the clip is
    // mirrored for left/right). One entry = it always swings that way.
    std::vector<SwingFrom> from{ SwingFrom::Right };
    bool opener = false;          // starts a combo (else only reached through `next`)
    // From this fraction of the whole move (wind-up + active + recovery)
    // the next move may start: the cancel window that makes chains quick.
    float chainFrom = 0.65f;
    std::vector<std::string> next; // the moves it can chain into, in order of preference
    float rate = 1.0f;            // clip playback rate at an average build
    AttackDesc attack;            // timing, damage, stamina, poise, momentum...
    // Bow: the arrow's speed (m/s) when the shot is released at the end of
    // the wind-up; 0 = a melee move. Task 187 flies the arrow.
    float shotSpeed = 0.0f;
};

// Task 196 (Kees: "you define ... where the actual pain point or the hit point is ... the animation will
// try to make that part hit the target"): what of a weapon strikes. The weapon's cross-section past the
// hand has a wide way (a blade's edges, a hammer head's length: face to back) and a thin way (a blade's
// flats). An edge or a face strikes when the weapon moves along its wide way; moving along its thin way
// is the flat, which hits for `wrongScale` of the damage and never cuts. A point strikes moving along its
// length (a thrust always leads with the tip). The hand rolls the weapon about its length (at most
// `aimDegrees`, a forearm's turn) so the striking side leads the swing, and tilts a thrust's point up to
// `thrustTilt` degrees onto the target.
enum class StrikeKind : uint8_t { Edge, Face, Point };
const char* toString(StrikeKind k); // "edge", "face" or "point"
// What strikes, where along the weapon and how the hand turns it (above).
struct StrikeSurface {
    StrikeKind kind = StrikeKind::Edge;
    float from = 0.3f, to = 1.0f;   // the striking part, as shares of the length from the hand
    bool bothSides = true;          // a double edge, a two-faced head (false: only the +wide side; flip turns it)
    bool flip = false;
    float wrongScale = 0.4f;        // damage and poise x when the wrong side lands
    float aimDegrees = 75.0f;       // the most the hand rolls the weapon to lead with it
    float aimRate = 900.0f;         // degrees/s it may roll (fast, but a turn, not a snap)
    float thrustTilt = 20.0f;
    float lead = 0.5f;              // |cos| between the motion and the striking way that still counts (60 degrees)
};

// A weapon: its name, grip, shield and the combos it has.
struct Weapon {
    std::string name;             // "sword_shield"
    std::string title;            // "Sword and shield"
    std::string grip = "one_hand"; // one_hand, two_hands, dual, bow
    bool shield = false;          // a shield in the other hand: wider block, more guard
    bool blunt = false;           // never cuts (a hammer): knockback instead
    float length = 0.9f;          // blade or head reach from the hand (m)
    float mass = 1.4f;            // kg, for momentum and the arm's load
    float radius = 0.05f;         // the blade's strike capsule
    float parryWindow = 0.18f;    // s (Kees's default)
    float blockAngle = 75.0f;     // degrees each side a block covers
    float guardScale = 1.0f;      // stamina a block costs, x (a shield takes less)
    float moveSpeed = 1.0f;       // walking with it drawn, x
    // Its model: pack paths to try in order, "|" between them (Synty for now;
    // Polytope Studio's low-poly medieval weapons once the kit tagger, task
    // 171, knows their files). Packs stay on the machine, never in git.
    std::string model;
    std::string shieldModel; // the shield in the other hand (shield = true)
    // How the arm swings it: "" the move's clips as they are; "sword" the sword form (khy/SwordForm.h: the middle
    // guard, cuts about the shoulder that start where the blade is), over the clips' legs and body.
    std::string form;
    StrikeSurface strike;    // what of it hits (task 196); a blunt weapon defaults to a face
    std::vector<ComboMove> moves;

    // A combo move by id, or null.
    const ComboMove* find(const std::string& id) const;
    // The move an input starts: after `current` (its `next` list, then any
    // opener of that input) or, from rest, the first opener of that input.
    // `dir` prefers a move that lists that side. Null = none fits.
    const ComboMove* pick(const ComboMove* current, MoveInput in, SwingFrom dir) const;
    // Everything wrong with the table: links to moves that don't exist,
    // inputs without an opener, a chain window outside 0..1.
    std::vector<std::string> check() const;
};

// Reads a weapon from JSON or YAML (assets/combat/*.combo.json). False with
// the reason in `error` if it isn't one.
[[nodiscard]] bool loadWeapon(const std::string& text, Weapon& out, std::string* error = nullptr);
[[nodiscard]] bool loadWeaponFile(const std::filesystem::path& file, Weapon& out, std::string* error = nullptr); // the same from a file
// Every *.combo.json / *.combo.yml in a folder, by name.
std::vector<Weapon> loadWeapons(const std::filesystem::path& folder, std::vector<std::string>* errors = nullptr);

// What a started move asks the game to show.
struct MoveStart {
    const ComboMove* move = nullptr;
    std::string clip;
    SwingFrom from = SwingFrom::Right; // where it swings from (handedness applied)
    bool mirror = false;               // play the clip mirrored
    float rate = 1.0f;                 // clip rate (build included)
    int step = 1;                      // 1 = combo opener, 2 = second hit...
    AttackDesc attack;                 // as given to the Combatant
};

// Turns presses into moves for one fighter: buffers a press for `buffer`
// seconds, starts it the moment the fighter can (idle or in the current
// move's chain window), follows the weapon's combo table, applies the
// build and handedness.
class ComboRunner {
public:
    ComboRunner() = default;
    ComboRunner(const Weapon& weapon, const Build& build = Build::medium(), Hand hand = Hand::Right);
    // It points into its own copy of the weapon: no copies.
    ComboRunner(const ComboRunner&) = delete;
    ComboRunner& operator=(const ComboRunner&) = delete;

    // Sets the weapon.
    void setWeapon(const Weapon& weapon);
    // Sets the fighter's build.
    void setBuild(const Build& build) { m_build = build; }
    // Sets the hand.
    void setHand(Hand hand) { m_hand = hand; }
    // The weapon.
    const Weapon& weapon() const { return m_weapon; }
    // The build.
    const Build& build() const { return m_build; }
    // The hand.
    Hand hand() const { return m_hand; }

    // A press: light or heavy, from a side (Any = the move's own side).
    void press(MoveInput in, SwingFrom dir = SwingFrom::Any);
    // Takes back the current move if it is still early in its wind-up.
    bool feint(Combatant& c);
    // Each step, before CombatWorld::step.
    void update(Combatant& c, float dt);

    // The move started by the last update (null if none).
    const MoveStart* started() const { return m_startedNow ? &m_last : nullptr; }
    // The move going on now (null at rest), and its place in the combo.
    const ComboMove* current() const { return m_current; }
    // A bow move let its arrow go this update: its speed (m/s), else 0.
    float shot() const { return m_shot; }
    const MoveStart& last() const { return m_last; } // the move started most recently
    int step() const { return m_step; }              // its place in the combo (1 = first; 0 once the combo is over)
    bool buffered() const { return m_bufferLeft > 0.0f; } // a press is waiting for its chance
    float buffer = 0.3f; // s a press waits for its chance
    // After a move ends, the combo goes on if the next press comes within this (s).
    float grace = 0.2f;

private:
    Weapon m_weapon;
    Build m_build;
    Hand m_hand = Hand::Right;
    const ComboMove* m_current = nullptr;
    const ComboMove* m_previous = nullptr; // the move before (a feint goes back to it)
    int m_step = 0;
    MoveInput m_in = MoveInput::Light;
    SwingFrom m_dir = SwingFrom::Any;
    float m_bufferLeft = 0.0f;
    float m_idleFor = 0.0f;
    bool m_startedNow = false;
    float m_shot = 0.0f;
    Combatant::State m_prevState = Combatant::State::Idle;
    MoveStart m_last;
};

// The swing's attack with the move's chain window added as a Cancel
// window (seconds), the side set and the build applied.
AttackDesc moveAttack(const ComboMove& m, const Build& build, SwingFrom from);

} // namespace khy
