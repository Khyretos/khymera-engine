#pragma once

#include "khy/Hitboxes.h"
#include "khy/Wounds.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// One closed piece of a character's skin per bone (khy/BonePieces.h): Combatant::setSkin lands hits on it (G1013).
struct BonePiece;

// Melee combat as rules and data: attacks with wind-up, active and
// recovery phases, health, stamina, poise, blocking, parries, dodges and
// knockdowns. No rendering and no physics engine: the game places each
// fighter every frame (feet and facing, optionally the weapon's tip from
// a bone), asks for attacks and blocks, and reads the hits back to play
// reactions (a flinch, a ragdoll on a knockdown, a sound).
//
//   khy::CombatWorld combat;
//   auto hero = combat.add(0);              // team 0
//   auto goblin = combat.add(1);            // team 1: can hit team 0
//   combat.get(hero).place(feet, facing);   // each frame, per fighter
//   combat.get(hero).attack(khy::AttackDesc::light());
//   for (const khy::HitEvent& h : combat.step(dt)) ...
//
// The fighting rules a player learns (and a bot plays by):
//  - An attack spends stamina up front; with too little it can't start.
//    Stamina comes back after a short pause, slower while blocking.
//  - Blocking faces the hit (within `blockAngle`) takes a little chip
//    damage and costs stamina instead of health; at zero stamina the
//    guard breaks and the blocker is stunned.
//  - Raising the block just before a hit (`parryWindow`) parries it: no
//    damage, and the attacker is stunned instead.
//  - Every hit also wears down poise; at zero the target is knocked down
//    (the game ragdolls it) and gets up after `knockdownTime`.
//  - A dodge is a short moment no attack lands, for stamina.
//
// Hitboxes (khy/Hitboxes.h, docs/HITBOXES.md): by default a fighter is
// one upright capsule and an attack one sphere in front. A game with
// skeletons gives each fighter its hurt boxes every step (capsules on the
// bones: setHurtBoxes) and the attacker its strike volumes (fists, a
// blade: setStrikeVolumes). Strikes are then swept from where they were
// last step, hit the body part they touch first, and the hit says which.
// Unit-tested in tests/test_combat.cpp and tests/test_hitboxes.cpp.

// A stretch of an attack where a special rule holds, in seconds from the
// attack's start (wind-up, active and recovery run one after another;
// hit stop doesn't count). Souls- and Monster Hunter-style moves are made
// of these: a greatsword's hyper armour while it winds up, a roll's
// invulnerable frames, the moment a combo can go on.
enum class AttackWindowKind : uint8_t {
    SuperArmor,   // hits still hurt (and wear poise down) but don't stun or knock down
    Invulnerable, // no attack lands
    Cancel,       // attack() may start the next attack (a combo) even before recovery ends
};
// A stretch of an attack with a property, such as super armour.
struct AttackWindow {
    AttackWindowKind kind = AttackWindowKind::SuperArmor;
    float from = 0.0f, to = 0.0f;
};

// Where a swing comes from, as the attacker sees it (task 175, the For
// Honor / Chivalry 2 idea): a swing that starts on the attacker's right
// arrives on the target's left. A thrust comes straight in. Any = no side
// (fists, a monster's slam: every block that faces it holds).
enum class SwingFrom : uint8_t { Any, Left, Right, Top, Thrust };
// The side's name ("left", "thrust" ...).
const char* toString(SwingFrom s);
// The side of the target it arrives on (Any and Thrust stay as they are).
SwingFrom arrivesOn(SwingFrom from);
// Left and right swapped (a left-handed fighter's swings).
SwingFrom mirrored(SwingFrom from);

// A directional guard: the side the blocker holds the weapon or shield to,
// as the blocker sees it. With CombatStats::directionalGuard a block only
// holds a swing that arrives on that side (a thrust: any side).
enum class GuardSide : uint8_t { Left, Right, Top };
// The guard side's name.
const char* toString(GuardSide s);

// One attack: its name, where it swings from, the wind-up, active and recovery times, damage and windows.
struct AttackDesc {
    std::string name = "attack";
    // Where the swing comes from (directional guards read it).
    SwingFrom from = SwingFrom::Any;
    // Feints (task 175): during the first `feintUntil` of the wind-up
    // (a fraction, 0 = can't feint) Combatant::feint() takes it back for
    // `feintCost` stamina: the commitment is the active part, not the press.
    float feintUntil = 0.8f;
    float feintCost = 8.0f;
    // The swing's momentum at the blade (kg m/s, about weapon mass x tip
    // speed). A parry throws CombatStats::parryReturn x this back at the
    // attacker's weapon (HitEvent::returned); task 177 feeds it to the arm.
    float momentum = 0.0f;
    float windup = 0.28f, active = 0.12f, recovery = 0.32f; // seconds
    float damage = 10.0f;
    float staminaCost = 12.0f;
    float poiseDamage = 18.0f;
    // Where it lands, relative to the attacker's feet and facing, when
    // the game doesn't give a weapon point: `reach` m in front, `height`
    // m up, a sphere of `radius`.
    float reach = 1.0f, height = 1.25f, radius = 0.4f;
    float knockback = 1.5f;        // m/s pushed away on a clean hit
    float hitStun = 0.35f;         // s the target can't act
    float blockStun = 0.18f;       // s a blocker is held
    float chip = 0.15f;            // share of the damage a block lets through
    float guardDamage = 16.0f;     // stamina a block costs
    bool unblockable = false;      // a grab, a charged slam
    bool sweep = false;            // hits everyone in range (a wide swing), else only the first
    // Hit stop: on a hit, the attacker and the target both hold still for
    // this long (s), so the blow reads as landing; a blocked hit holds for
    // half of it. 0 = none (the presets). About 3-5 steps at 60 Hz for a
    // jab (0.05-0.08), 8-10 for a heavy blow (0.13-0.17), more for a
    // monster's slam. Timers stop while held, so the moves keep their length.
    float hitStop = 0.0f;
    // Super armour, invulnerability and combo-cancel stretches (see AttackWindow).
    std::vector<AttackWindow> windows;
    // The zones it can land on (zoneBit): a low sweep only the legs, a
    // grab only the body. Hurt boxes of other zones let it pass through.
    ZoneMask zones = kAllZones;
    // A blade that bounces off the level: when its strike volumes touch a
    // wall (CombatWorld::setWorldCheck) before a fighter, the swing stops
    // there, the attacker is stunned `recoilStun` s and the world reports
    // a Recoil (sparks, a clang). A greatsword in a corridor; not a fist.
    bool wallRecoil = false;
    float recoilStun = 0.45f;
    // Task 186: how it meets flesh. Blunt (fists, kicks, hammers) only hurts; an Edge cuts limbs off
    // (BoneCapsule::severHealth); a Point kills on a vital point. Combatant::setStrikeCut overrides it per step (a
    // wielded blade that lands flat is Blunt).
    StrikeCut cut = StrikeCut::Blunt;
    // Task 177, blade resistance: the blade's mass (kg). With it and `momentum`, an edged hit carries
    // momentum^2 / (2 bladeMass) x the strike scale of energy (J) into the part it meets, which takes its
    // BoneCapsule::cutResistance out of it: cut through and on, or stopped in it (HitEvent::stuck: the attacker is
    // held `recoilStun` pulling it out, a sweep ends there). 0 = no resistance rule (the presets). Movesets give
    // their weapon's mass.
    float bladeMass = 0.0f;

    // Presets for a person-sized fighter (the demos use these).
    static AttackDesc light();     // quick jab / slash
    static AttackDesc heavy();     // slow, hurts, breaks poise
    static AttackDesc kick();      // guard breaker: mostly stamina and poise
};

// What a fighter can take: health, stamina and how fast it comes back.
struct CombatStats {
    float maxHealth = 100.0f;
    float maxStamina = 100.0f;
    float staminaRegen = 28.0f;    // per second
    float regenDelay = 0.6f;       // s after spending stamina before it comes back
    float blockRegenScale = 0.35f; // regen while blocking
    float maxPoise = 45.0f;
    float poiseRegen = 15.0f;      // per second, after `poiseDelay` without a hit
    float poiseDelay = 1.5f;
    float blockAngle = 75.0f;      // degrees either side of facing a block covers
    float parryWindow = 0.15f;     // s
    float parryStun = 0.8f;        // s the parried attacker is stunned
    // A parry throws this many times the swing's momentum back at the
    // attacker (task 175/177; Kees: 1.5, tunable 1-2).
    float parryReturn = 1.5f;
    // Blocks only hold on the guarded side (GuardSide, Combatant::setGuard).
    bool directionalGuard = false;
    // Body mass (kg): a heavier body is pushed less by the same blow
    // (knockback x 75 / mass). Builds set it (khy/Moveset.h).
    float mass = 75.0f;
    float guardBreakStun = 1.1f;   // s
    float dodgeTime = 0.3f, dodgeCost = 18.0f;
    // Dodge-cancel (task 184): a dodge may start in the recovery of a swing that is over (dodgeCancel), and a swing may start from a dodge
    // once this share of it has passed (dodgeChainAt, 0..1; 1 = only when it ends).
    bool dodgeCancel = true;
    float dodgeChainAt = 0.6f;
    float knockdownTime = 2.2f;    // s on the ground before getting up
    // Task 186, wounds: the weapon is in the left hand (losing that arm drops it); seconds held in pain after
    // losing an arm; below this share of its health a fighter holds its wound (holdsWound()).
    bool leftHanded = false;
    float painTime = 2.5f;
    float holdWoundBelow = 0.5f;
    // Task 177: health lost a second for every limb cut off (bleeding; 0 = none). A fighter that bleeds out dies with a
    // Killed HitEvent of its own (HitEvent::bled, the attacker the one who cut last).
    float bleed = 1.0f;
    float radius = 0.35f, height = 1.8f; // hurt capsule, from the feet up
    // Presets.
    static CombatStats fighter();  // a duellist
    static CombatStats grunt();    // a horde goblin: little health, little poise
};

// What a hit did: hit, blocked, guard broken or parried.
enum class HitOutcome : uint8_t {
    Hit,        // took the damage, stunned
    Blocked,    // chip damage, stamina spent
    GuardBroke, // blocked, but out of stamina: stunned for long
    Parried,    // no damage; the attacker is stunned
    Knockdown,  // poise gone: on the ground (ragdoll it)
    Killed,     // health gone
};
// The outcome's name.
const char* toString(HitOutcome o);

using CombatantId = uint32_t; // 0 = none

// A hit that happened: who, to whom, the outcome, the damage and where.
struct HitEvent {
    CombatantId attacker = 0, target = 0;
    HitOutcome outcome = HitOutcome::Hit;
    float damage = 0.0f;           // health taken
    glm::vec3 point{0.0f};         // where it landed (world)
    glm::vec3 push{0.0f};          // velocity to add to the target (knockback, m/s)
    std::string attack;            // AttackDesc::name
    // Height of the hit on the target: 0 = feet, 1 = top of the head.
    float heightFraction = 0.5f;
    // The target's super armour took it: hurt, but not stunned or knocked down.
    bool armored = false;
    // The hurt box it landed on (Body and -1 for a fighter without hurt boxes).
    BodyZone zone = BodyZone::Body;
    int part = -1;                 // HurtBox::part
    // The part's break health ran out with this hit (Combatant::setParts):
    // drop the tail, crack the horn. Once per part.
    bool partBroken = false;
    // Where the swing came from, and (directional guard) whether the block
    // was held to the wrong side: then it landed as a clean hit.
    SwingFrom from = SwingFrom::Any;
    bool wrongGuard = false;
    // Parried: the impulse (kg m/s, world) thrown back at the attacker's
    // weapon, parryReturn x the swing's momentum, toward the attacker.
    glm::vec3 returned{0.0f};
    // How long both fighters hold still for it (AttackDesc::hitStop):
    // freeze their animation as long, shake the camera, flash the hit.
    float hitStop = 0.0f;
    // Task 196: the attacker's strike quality when it landed (Combatant::setStrikeScale): 1 = the
    // edge, face or point the weapon strikes with; less = it landed wrong (a blade's flat).
    float strikeScale = 1.0f;
    // Task 186, wounds (khy/Wounds.h): how the strike met the body, and what it did beyond the damage. `vital`: it
    // killed at once on a vital point (a thrust into the neck, the neck cut through). `severed`: `part` came off
    // with every part further out on `limb` (Combatant::wounds() lists them). `dropsWeapon`: the weapon arm came off.
    // `pain`: an arm came off, the target is held in pain. `crawls`: a leg came off, the target is down for good and
    // crawls (State::Crawling).
    StrikeCut cut = StrikeCut::Blunt;
    bool vital = false, severed = false, dropsWeapon = false, pain = false, crawls = false;
    Limb limb = Limb::None;
    // Task 177, blade resistance (AttackDesc::bladeMass): the energy the blade carried in and what the part took out
    // of it (J), whether it cut all the way through or stopped in the body (`stuck`: the attacker is held pulling it
    // out), and the momentum the body took out of the blade, back on the attacker's arm (kg m/s, world; give it to
    // the attacker's ragdoll arm, as `returned` for a parry). `bled`: no blow at all, the target bled out.
    float energy = 0.0f, absorbed = 0.0f;
    bool cutThrough = false, stuck = false, bled = false;
    glm::vec3 bladeBack{0.0f};
    // G1013 (Kontact limbs): it landed on the target's real skin (Combatant::setSkin): `piece` is the bone piece it met
    // (-1 = no skin, the hurt box alone) and `rest` the point in that piece's rest space, the same spot on the skin in
    // any pose (a wound mark; khy/LimbHits.h sends it online). `point` is then on the skin itself.
    bool onSkin = false;
    int piece = -1;
    glm::vec3 rest{0.0f};
};

// One fighter: its health, stamina, and which phase of an attack or defence it is in.
class Combatant {
public:
    // What a fighter is doing: idle, winding up, striking, recovering, stunned, dodging, knocked down or dead.
    // Crawling (task 186): a leg was cut off; down for good, it can still be hit (finished off).
    enum class State : uint8_t { Idle, Windup, Active, Recovery, Stunned, Dodging, Knockdown, Dead, Crawling };

    Combatant(CombatantId id, int team, const CombatStats& stats);

    // ---- the game, every frame (before CombatWorld::step)
    // Feet position and facing (horizontal, any length).
    void place(const glm::vec3& feet, const glm::vec3& facing);
    // The weapon's tip / fist in the world while an attack is active (from
    // a hand bone); none = the attack's reach/height in front.
    void setStrikePoint(const glm::vec3& p) { m_strike = p; m_hasStrike = true; }
    // Back to the attack's reach and height in front.
    void clearStrikePoint() { m_hasStrike = false; }
    // Hurt boxes for this step (khy::placeHitboxes). None = the upright
    // capsule from CombatStats::radius and height.
    void setHurtBoxes(const std::vector<HurtBox>& boxes);
    // Back to the upright capsule.
    void clearHurtBoxes() { m_hurt.clear(); }
    // G1013 (Kontact limbs): the character's skin this step, as bone pieces (cut once per model by khy::cutBonePieces;
    // the game keeps them alive) posed by `modelToWorld` and the skin matrices (one per bone). The hurt boxes still
    // find who a strike can reach; a box it touches only counts where the strike reaches the skin inside it, and the
    // hit lands on the skin (HitEvent::onSkin, piece, rest). A blow through the box's air beside a thin arm misses.
    // Set every step after the animation, as the hurt boxes; null pieces = off.
    void setSkin(const std::vector<BonePiece>* pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin);
    // Back to hurt boxes alone.
    void clearSkin() { m_skinPieces = nullptr; }
    // True while a skin is set.
    bool hasSkin() const { return m_skinPieces != nullptr; }
    // The skin set for this step (null when none).
    const std::vector<BonePiece>* skinPieces() const { return m_skinPieces; }
    // The skin's model-to-world matrix this step.
    const glm::mat4& skinModel() const { return m_skinModel; }
    // The skin matrices this step (one per bone).
    const std::vector<glm::mat4>& skinMatrices() const { return m_skinMatrices; }
    // A sphere round all the hurt boxes (made by setHurtBoxes; the upright
    // capsule without them): what CombatWorld tests first.
    void hurtBound(glm::vec3& center, float& radius) const;
    // The hurt boxes set for this step.
    const std::vector<HurtBox>& hurtBoxes() const { return m_hurt; }
    // Breakable parts: each capsule's BoneCapsule::breakHealth (0 = not
    // breakable). A clean hit on a part takes its damage (zone scale
    // included) from it; at 0 the HitEvent says partBroken, once.
    // Also the parts' wounds (task 186): severHealth and vital (khy/Wounds.h).
    void setParts(const HitboxSet& set);
    // Task 186: what is cut off, what each part took, whether it still holds its weapon. Hurt boxes of parts that
    // are cut off are left out of setHurtBoxes.
    const Wounds& wounds() const { return m_wounds; }
    // True while alive, standing and below CombatStats::holdWoundBelow of its health: hold the wound (woundPart()).
    bool holdsWound() const;
    // The part it holds: the one that took the most damage (-1 = none known).
    int woundPart() const { return m_wounds.worstPart(); }
    // Task 177: true once (then false) after it bled to death in update().
    bool takeBledOut() { const bool b = m_bledOut; m_bledOut = false; return b; }
    // Who cut a limb off it last (0 = nobody): the attacker of its bleeding death.
    CombatantId lastCutBy() const { return m_lastCutBy; }
    float partHealth(int part) const;  // 0 for a part that doesn't break
    // True once a breakable part's health is used up.
    bool partBroken(int part) const;
    // Where the strike volumes (fists, feet, a blade: khy::placeStrike) are
    // this step, given every step in any state. While an attack is active
    // they are swept from last step's place to this one and replace the
    // strike sphere. Same count and order every step; a change of count
    // starts a new sweep (no motion assumed).
    void setStrikeVolumes(const std::vector<Capsule>& now);
    // Back to the strike sphere.
    void clearStrikeVolumes() { m_volumes.clear(); m_volumesBefore.clear(); }
    // Task 196: how well the weapon strikes this step (its edge, face or point leading = 1, its
    // flat = less): a clean hit's damage and poise damage scale with it. Set every step.
    void setStrikeScale(float scale) { m_strikeScale = scale < 0.0f ? 0.0f : (scale > 2.0f ? 2.0f : scale); }
    // This step's strike scale (0 to 2).
    float strikeScale() const { return m_strikeScale; }
    // Task 186: how the weapon meets flesh this step (a wielded blade: Edge while its edge leads, Point in a thrust,
    // Blunt when it lands flat). Set every step; clearStrikeCut goes back to the attack's own AttackDesc::cut.
    void setStrikeCut(StrikeCut cut) { m_cutNow = cut; m_hasCut = true; }
    // Back to the attack's own cut.
    void clearStrikeCut() { m_hasCut = false; }
    // The cut a hit lands with now: setStrikeCut's, else the current attack's.
    StrikeCut strikeCut() const { return m_hasCut ? m_cutNow : m_attack.cut; }
    // True when strike volumes are set.
    bool hasStrikeVolumes() const { return !m_volumes.empty(); }
    // The strike volumes set for this step (empty = the strike sphere is used).
    const std::vector<Capsule>& strikeVolumes() const { return m_volumes; }
    // Where the same volumes were last step: the start of this step's sweep (equal to strikeVolumes() after a change of count).
    const std::vector<Capsule>& strikeVolumesBefore() const { return m_volumesBefore; }

    // ---- actions (false = not now: busy, stunned, down, tired, or its weapon arm cut off)
    bool attack(const AttackDesc& a);
    // Raises or lowers the guard (it holds only while idle).
    void setBlocking(bool on);
    // The side the guard is held to (directional guards; default Right).
    void setGuard(GuardSide side) { m_guard = side; }
    // The side the guard is held to.
    GuardSide guard() const { return m_guard; }
    // Takes back an attack still early in its wind-up (AttackDesc::
    // feintUntil) for its feintCost stamina: back to idle at once, free to
    // block, dodge or swing again. False once it is committed.
    bool feint();
    // True while the wind-up can still be taken back (before feintUntil, enough stamina).
    bool canFeint() const;
    // Starts a dodge for dodgeCost stamina; false when busy, still blocking or too tired.
    bool dodge();
    // Back up early from a knockdown (e.g. once a ragdoll has settled). A fighter that lost a leg crawls instead.
    void getUp();
    // Everything back to full (a new round).
    void reset();
    // Health back, up to the maximum (a potion, a breather between waves).
    // Nothing for the dead.
    void heal(float amount);

    // ---- what the game draws and animates from
    CombatantId id() const { return m_id; }
    // The team (fighters never hit their own).
    int team() const { return m_team; }
    // What the fighter is doing now (idle, wind-up, active, recovery, stunned...).
    State state() const { return m_state; }
    // False once dead.
    bool alive() const { return m_state != State::Dead; }
    // True when idle and free to act.
    bool canAct() const { return m_state == State::Idle && m_blockHold <= 0.0f; }
    // attack() would start one now: idle, or in a cancel window.
    bool canAttack() const { return (m_state == State::Idle || inWindow(AttackWindowKind::Cancel) || dodgeChains()) && m_blockHold <= 0.0f; }
    // True in the last part of a dodge, when a swing may start from it (CombatStats::dodgeChainAt, task 184).
    bool dodgeChains() const;
    // True while the guard is up (and idle).
    bool blocking() const { return m_blocking && (m_state == State::Idle); }
    // The current (or last) attack, and how far through its current phase.
    const AttackDesc& currentAttack() const { return m_attack; }
    // Seconds in the current state.
    float stateTime() const { return m_stateTime; }
    // How long the current state lasts (0 for idle and dead).
    float stateLength() const;
    // Health now.
    float health() const { return m_health; }
    // Stamina now.
    float stamina() const { return m_stamina; }
    // Poise now (worn down by hits; at 0 the fighter is knocked down).
    float poise() const { return m_poise; }
    // Health as 0..1 of the maximum (for a bar).
    float healthFraction() const { return m_health / m_stats.maxHealth; }
    // Stamina as 0..1 of the maximum.
    float staminaFraction() const { return m_stamina / m_stats.maxStamina; }
    // The fighter's numbers.
    const CombatStats& stats() const { return m_stats; }
    // The fighter's numbers, to tune.
    CombatStats& stats() { return m_stats; }
    // Where the feet are (place()).
    glm::vec3 feet() const { return m_feet; }
    // Which way it faces (place()).
    glm::vec3 facing() const { return m_facing; }
    // The attack's hit sphere right now (valid while Active).
    glm::vec3 strikeCenter() const;
    // Seconds since the current attack started (wind-up included; 0 when
    // not attacking), and whether one of its windows is open now.
    float attackTime() const { return m_attackTime; }
    // True while that window of the current attack is open.
    bool inWindow(AttackWindowKind kind) const;
    // True while hits still hurt but neither stun nor knock it down.
    bool superArmor() const { return inWindow(AttackWindowKind::SuperArmor); }
    // True while hits do nothing.
    bool invulnerable() const { return inWindow(AttackWindowKind::Invulnerable); }
    // Hit stop: held still (no timer runs) for `seconds` more, at least.
    // CombatWorld holds both fighters of a hit; a game can hold anyone.
    void hold(float seconds) { m_hold = std::max(m_hold, seconds); }
    // True during hit stop.
    bool held() const { return m_hold > 0.0f; }
    // Seconds of hit stop left.
    float holdLeft() const { return m_hold; }
    // Seconds of wind-up left (0 when not winding up): what a bot reads to
    // decide when to block.
    float windupLeft() const { return m_state == State::Windup ? m_attack.windup - m_stateTime : 0.0f; }

    // CombatWorld drives these.
    void update(float dt);
    // `box`: the hurt box it landed on (its zone scales the damage and
    // poise damage, its part takes the damage), none = the upright capsule.
    HitEvent receive(const Combatant& attacker, const AttackDesc& a, const glm::vec3& point, const HurtBox* box = nullptr);
    // Stuns it for `seconds` (not while down or dead).
    void stun(float seconds);
    // True when this swing already hit `target` (one hit per swing).
    bool hitThisSwing(CombatantId target) const;
    // Notes that this swing hit `target`.
    void markHit(CombatantId target) { m_hitThisSwing.push_back(target); }

private:
    // Switches to state `s` and restarts the time spent in it.
    void enter(State s);
    // Takes `stamina` (never below 0) and restarts the wait before it refills.
    void spend(float stamina);

    CombatantId m_id;
    int m_team;
    CombatStats m_stats;
    State m_state = State::Idle;
    float m_stateTime = 0.0f, m_stunLength = 0.0f;
    float m_health, m_stamina, m_poise;
    float m_sinceSpend = 10.0f, m_sinceHit = 10.0f;
    bool m_blocking = false;
    GuardSide m_guard = GuardSide::Right;
    float m_blockTime = 10.0f; // since the block went up
    float m_blockHold = 0.0f;  // block stun left: can't attack or dodge
    float m_hold = 0.0f;       // hit stop left: everything waits
    float m_attackTime = 0.0f; // since attack() (wind-up, active, recovery)
    AttackDesc m_attack;
    std::vector<CombatantId> m_hitThisSwing;
    glm::vec3 m_feet{0.0f}, m_facing{0.0f, 0.0f, -1.0f};
    glm::vec3 m_strike{0.0f};
    bool m_hasStrike = false;
    std::vector<HurtBox> m_hurt;
    const std::vector<BonePiece>* m_skinPieces = nullptr;
    glm::mat4 m_skinModel{1.0f};
    std::vector<glm::mat4> m_skinMatrices;
    glm::vec3 m_hurtCenter{0.0f};
    float m_hurtRadius = 0.0f;
    float m_strikeScale = 1.0f;
    std::vector<float> m_partHealth, m_partMax; // per capsule, 0 max = not breakable
    Wounds m_wounds;
    bool m_bledOut = false;
    CombatantId m_lastCutBy = 0;
    StrikeCut m_cutNow = StrikeCut::Blunt;
    bool m_hasCut = false;
    std::vector<Capsule> m_volumes, m_volumesBefore;
};

// Everyone in a fight: advances them and resolves active attacks against
// the other teams' hurt capsules. A uniform grid keeps a horde cheap: an
// attack only tests fighters in the cells its sphere touches.
class CombatWorld {
public:
    // A world whose grid cells are `cellSize` metres.
    explicit CombatWorld(float cellSize = 2.0f) : m_cell(cellSize) {}
    // Adds a fighter on a team; returns its id.
    CombatantId add(int team, const CombatStats& stats = CombatStats{});
    // Takes a fighter out.
    void remove(CombatantId id);
    // A fighter by id.
    Combatant& get(CombatantId id);
    // A fighter by id (read only).
    const Combatant& get(CombatantId id) const;
    // A fighter by id, or null.
    Combatant* find(CombatantId id);
    // A fighter by id, or null (read only).
    const Combatant* find(CombatantId id) const;
    // How many fighters.
    size_t size() const;
    // Every fighter still in the world, in id order.
    template <class F> void forEach(F&& f) const {
        for (const auto& c : m_all)
            if (c) f(static_cast<const Combatant&>(*c));
    }
    // Every fighter's timers, then every active attack. Returns what hit
    // what this step (in the order they happened).
    const std::vector<HitEvent>& step(float dt);
    // Friendly fire (same team hits); off by default.
    void setFriendlyFire(bool on) { m_friendlyFire = on; }
    // G1013: fighters with a skin (Combatant::setSkin) are hit on it. On by default; off: their hurt boxes alone, as
    // before (KHY_SKIN_HITS=0 turns it off for every world, the A/B).
    void setSkinHits(bool on) { m_skinHits = on; }
    // True when skins are used.
    bool skinHits() const;
    // Last step: hurt boxes a strike touched whose skin it then reached (skinLandedLastStep), and touched boxes whose
    // skin it never reached (skinMissedLastStep: hits the hurt boxes alone would have given in the air).
    size_t skinLandedLastStep() const { return m_skinLanded; }
    // Touched hurt boxes whose skin the strike never reached last step.
    size_t skinMissedLastStep() const { return m_skinMissed; }
    // Everyone alive within `radius` of `p` (for bots: who's near me).
    void query(const glm::vec3& p, float radius, std::vector<CombatantId>& out) const;
    // Pair tests done last step (how well the grid is culling): one per
    // fighter an attack was tested against.
    size_t testsLastStep() const { return m_tests; }
    // Capsule tests done last step (hurt boxes x strike volumes x sweep steps).
    size_t capsuleTestsLastStep() const { return m_capsuleTests; }
    // What the bounds turned away last step before any exact test: whole
    // fighters (their bound vs the swing's) and single hurt boxes (vs one
    // strike volume's sweep).
    size_t fightersCulledLastStep() const { return m_fightersCulled; }
    // Single hurt boxes turned away the same way.
    size_t boxesCulledLastStep() const { return m_boxesCulled; }
    // The strikes swept last step, for a hitbox view.
    struct Sweep {
        CombatantId attacker = 0;
        Capsule from, to;
        int steps = 1;
    };
    // The attack sweeps checked in the last step.
    const std::vector<Sweep>& sweepsLastStep() const { return m_sweeps; }

    // The level, for attacks with AttackDesc::wallRecoil: where a strike
    // volume moving `from` -> `to` this step first touches it (`when` 0..1).
    // With Jolt: RigidWorld::sweepCapsule over the static bodies.
    struct WallTouch {
        bool hit = false;
        float when = 0.0f;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
    };
    using WorldCheck = std::function<WallTouch(const Capsule& from, const Capsule& to)>;
    // Sets the function that checks whether a wall is in the way.
    void setWorldCheck(WorldCheck check) { m_worldCheck = std::move(check); }
    // The swings that hit the level last step, in order.
    struct Recoil {
        CombatantId attacker = 0;
        std::string attack;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
    };
    // The recoils in the last step (a blocked weapon bounces).
    const std::vector<Recoil>& recoilsLastStep() const { return m_recoils; }

private:
    // Re-sorts the living fighters into the grid by the cell their feet stand in.
    void rebuildGrid();
    // One number for grid cell (x, z): x in the high 32 bits, z in the low.
    long long cellKey(int x, int z) const { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned int>(z); }

    float m_cell;
    std::vector<std::unique_ptr<Combatant>> m_all; // index = id - 1 (null = removed)
    std::vector<HitEvent> m_events;
    // A fighter in the grid: its cell's key and its id.
    struct Cell { long long key; CombatantId id; };
    std::vector<Cell> m_grid; // sorted by key
    bool m_friendlyFire = false;
    bool m_skinHits = true;
    size_t m_skinLanded = 0, m_skinMissed = 0;
    size_t m_tests = 0, m_capsuleTests = 0, m_fightersCulled = 0, m_boxesCulled = 0;
    std::vector<Sweep> m_sweeps;
    WorldCheck m_worldCheck;
    std::vector<Recoil> m_recoils;
    // A fighter a swing touched this step: when in the sweep (0..1), how far from the attacker, where, and which box.
    struct Candidate {
        CombatantId target = 0;
        float when = 0.0f, distance = 0.0f;
        glm::vec3 point{0.0f};
        HurtBox box; // what it touched (part -1: the upright capsule)
        int piece = -1;           // G1013: the skin piece met (-1: no skin)
        glm::vec3 rest{0.0f};     // and the point in its rest space
    };
    std::vector<Candidate> m_candidates;
    std::vector<Capsule> m_volumeBounds; // per strike volume, its sweep's sphere (scratch)
};

// The attack timed to its animation: wind-up until `activeFrom`, active
// until `activeTo` (fractions 0..1 of a clip played over `total` seconds,
// e.g. khy::strikeTiming), recovery for the rest. Active lasts at least
// one 60 Hz step. Windows keep their place relative to the whole move.
AttackDesc timeAttack(AttackDesc a, float activeFrom, float activeTo, float total);

// Distance from a point to a vertical capsule (feet, radius, height),
// negative inside. Also gives the height fraction of the closest point.
float distanceToCapsule(const glm::vec3& p, const glm::vec3& feet, float radius, float height, float* heightFraction = nullptr);

} // namespace khy
