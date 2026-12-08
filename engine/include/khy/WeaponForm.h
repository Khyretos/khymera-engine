#pragma once
// The weapon form: a weapon style's ready stance and its four basic attacks (thrust, overhead, from the
// left, from the right) as data, aimed where the fighter points, on the whole body: both hands on the
// weapon, the chest wound up and unwound, the feet in a fighting stance that steps with the cut.
//
// Kees 2026-12-01 (the weapon arts study): "your character unsheaths, or prepares himself to fight, because
// that is basically a position you take. And then you have different swings: a poke, an overhead, a left
// swing and a right swing ... each weapon will be unique"; "directional, where you are basically hitting
// towards where you're pointing at"; "there is an ideal movement, and then there's the adaptive part".
//
// It generalises the sword form (khy/SwordForm.h: one one-handed sword, its keys in code, the arm only).
// A style is a file (assets/combat/*.form.json, read by loadWeaponForm), so a game adds a weapon or a
// school without engine code. The ideal movement is the file's keys; the adaptive part is worked out per
// attack: the keys turned to the aim, the cut starting from wherever the blade is, the step taken or left.
//
// What the keys mean (the same frame as SwordKey): the main hand (the one nearest the blade) from its own
// shoulder, in arm lengths, in the body's frame (x to its right, y up, z ahead), for a right-handed
// fighter; the blade's tip and its leading edge as directions; and how far the chest is turned (+ to the
// right) and bowed forward at that moment. An attack is three keys: the chamber (the guard it is cocked
// in), the strike (the arms long, the blade through the aim's line: the "long point") and the end (the
// guard it stops in). A cut goes from guard to guard, so the next cut starts where this one ended.
//
// Principles and names follow the historical European sources the study's videos teach (Joachim Meyer,
// Gruendtliche Beschreibung der Kunst des Fechtens, 1570; the Liechtenauer tradition's four guards): cuts
// from guard to guard through the long point, the weapon moving before the body ("sword, arm, body"),
// the edge in the plane of the cut, the passing step on the side the cut comes from. The numbers are our
// own, measured from the videos (docs/WEAPON_FORMS.md); no source's text or code is copied.
// Hips before chest: the proximal-to-distal sequence (Leenen et al. 2022), as khy/TwoHandTool.h.
#include "khy/AnimRig.h"
#include "khy/BodyContact.h"
#include "khy/Combat.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// One moment of a form.
struct WeaponFormKey {
    glm::vec3 hand{ -0.30f, -0.62f, 0.50f }; // the main hand from its shoulder, arm lengths, body frame
    glm::vec3 tip{ 0.0f, 0.45f, 0.89f };     // the way the blade (or shaft) points
    glm::vec3 edge{ 0.0f, -1.0f, 0.0f };     // the way its leading edge faces
    float twist = 0.0f;                      // degrees the chest is turned, + to the right
    float lean = 0.0f;                       // degrees the trunk bows forward
    // Which way each elbow points in this key, in the body's frame as `hand` (x the weapon side, y up, z ahead); zero:
    // the style's usual way (the main elbow down and a little out, the other one down and in). The editor's Weapon
    // Styles view sets them (an ox guard's elbow up). Between keys they turn from one to the next.
    glm::vec3 elbow{ 0.0f };                 // the main arm's elbow
    glm::vec3 offElbow{ 0.0f };              // the other arm's elbow (two hands, or a free hand with a place)
    // Each shoulder (the collarbone) raised and brought forward, in degrees: x up (below zero down), y forward (below
    // zero back). The hand's place is from the shoulder, so the arm goes with it. Zero: as the body holds it.
    glm::vec2 shoulder{ 0.0f };              // the main arm's
    glm::vec2 offShoulder{ 0.0f };           // the other arm's
};
// The elbows' usual ways (body frame), when a key gives none.
inline glm::vec3 formMainElbow() { return glm::vec3(0.45f, -0.85f, -0.1f); }
// Where the off hand's elbow points, in the body's space.
inline glm::vec3 formOffElbow() { return glm::vec3(-0.45f, -0.85f, -0.1f); }
// The main elbow's way when a key gives none, by where the hand is (`hand`: the key's, arm lengths from the shoulder, y up):
// down and a little out as usual, turning up and out as the hand rises above the shoulder (from 0.05 to 0.3 up), the way
// Kees set the ox guard's by hand (2026-12-04: [0.5, 0.85, -0.1]). A high guard's elbow does not hang under the hilt.
glm::vec3 formMainElbowFor(const glm::vec3& hand);
// The other elbow's: down and in at any height (raised, its forearm crossed the head on a high two-handed guard).
glm::vec3 formOffElbowFor(const glm::vec3& hand);

// What the feet do with an attack.
enum class FormStep : uint8_t {
    None,  // the feet stay
    Pass,  // the rear foot passes the front one: the body goes one stance forward and the lead changes side
    Lunge, // the front foot reaches out with the strike and comes back
};
// The step's name, for logs and the form's info.
const char* toString(FormStep s);

// One attack of a style: its three keys and its step.
struct WeaponFormAttack {
    WeaponFormKey chamber, strike, end;
    FormStep step = FormStep::None;
    float stepLength = 1.0f; // Pass: stances the body goes forward; Lunge: stance depths the front foot reaches
    // How much of the aim's turn each key takes (the strike all of it: the blade passes through the aim's line).
    float aimChamber = 0.35f, aimStrike = 1.0f, aimEnd = 0.6f;
    bool given = false; // the file has this attack
};

// The fighting stance: where the feet stand under the body. Lengths are in leg lengths (thigh + calf).
struct WeaponFormStance {
    bool on = true;           // false: the legs stay the clip's
    float width = 0.42f;      // between the feet, sideways (they never stand on one line)
    float depth = 0.48f;      // the lead foot ahead of the rear one
    float crouch = 0.09f;     // the hips below their standing height: the knees stay bent
    float leadToe = 8.0f;     // degrees the lead foot turns out
    float rearToe = 60.0f;    // degrees the rear foot turns out
    float hipTurn = 20.0f;    // degrees the hips are turned away from the lead foot's side
    float lift = 0.07f;       // how high a stepping foot is lifted
    bool leadLeft = true;     // a right-handed fighter's lead foot when the style is taken up
};

// A weapon style: the stance, the guard and the attacks.
struct WeaponFormData {
    std::string name;   // "longsword_high_guard"
    std::string title;  // "Longsword, high guard (Meyer)"
    std::string source; // the credit line shown in tools
    int hands = 1;      // 1, or 2: the other hand holds the weapon too
    // Two hands: where the other hand holds, in metres along the weapon from the main hand; negative =
    // toward the pommel (a sword's lower hand), positive = toward the tip.
    float offHand = -0.22f;
    // And off the weapon's line, in metres in the blade's own axes: x across it, y toward its edge (Kees 2026-12-03:
    // "everything related to position needs X, Y and Z"). The file writes "offHand" as [x, y, along] when either is set.
    glm::vec2 offHandShift{0.0f};
    // One hand: where the free hand is kept (the hip, behind the back, out for balance), in arm lengths from its own
    // shoulder in the body's frame as a key's hand (x toward the weapon side). Not set: the clip's arm stays.
    bool hasFreeHand = false;
    glm::vec3 freeHand{0.0f};
    // The hands' own pose on the weapon (the fingers closed round the grip, the other hand's wrist): a turn per bone
    // by its name (boneOfKey spellings: "index_01_r", "hand_l"), degrees of pitch (about x), yaw (about y) and roll
    // (about z) in the bone's own axes, laid on after the style placed the body. Only bones of the hands count, and
    // never the main hand itself: the keys' tip and edge say how that one is turned. The editor's Weapon Styles view
    // sets them. (A left-handed fighter keeps the clip's fingers for now.)
    std::map<std::string, glm::vec3> handPose;
    // Where the main hand holds the weapon, this style's own (Kees 2026-12-04: "the handle position or grip point"): the
    // hand's place on the weapon from where combat.wield put it, in metres in the blade's axes (x across it, y toward
    // its edge, z along it toward the tip), and the weapon turned in the hand about the palm, degrees of pitch (about
    // x), yaw (about y) and roll (about z) in the blade's axes. The keys' tip and edge still say where the blade points:
    // a turn here turns the hand on it instead. Zero: as the weapon was wielded.
    glm::vec3 grip{ 0.0f };
    glm::vec3 gripTurn{ 0.0f };
    // True when this style moves or turns the weapon in the hand (either value not zero).
    bool hasGrip() const { return grip != glm::vec3(0.0f) || gripTurn != glm::vec3(0.0f); }
    WeaponFormKey guard;
    std::array<WeaponFormAttack, 5> attacks{}; // by SwingFrom (Any = Thrust)
    WeaponFormStance stance;
    float aimYaw = 45.0f;   // degrees left/right the keys turn with the aim at most (the body turns for more)
    float aimPitch = 35.0f; // degrees up/down
    float hipLead = 0.04f;  // seconds the hips turn ahead of the chest

    // The attack for a swing from this side (the swing's own side, else the one for any side).
    const WeaponFormAttack& attack(SwingFrom from) const;
    // Everything wrong with it: an attack missing, a strike that doesn't reach out, an edge along its own blade.
    std::vector<std::string> check() const;
};

// The engine's one-handed sword (khy/SwordForm.h's keys) as a style: what Weapon::form "sword" has always been.
WeaponFormData swordFormData();

// Reads a style from JSON or YAML (assets/combat/*.form.json). False with the reason in `error`.
[[nodiscard]] bool loadWeaponForm(const std::string& text, WeaponFormData& out, std::string* error = nullptr);
// Reads a weapon form file; false with why on error.
[[nodiscard]] bool loadWeaponFormFile(const std::filesystem::path& file, WeaponFormData& out, std::string* error = nullptr);
// A style as its file's text (JSON, the layout of assets/combat/*.form.json), and written to a file: the comment
// lines above the file's first brace are kept, the rest is written anew (the editor's Weapon Styles view saves a
// style this way). False with the reason in `error`.
std::string weaponFormText(const WeaponFormData& data);
// Writes a weapon form file; false with why on error.
[[nodiscard]] bool saveWeaponFormFile(const std::filesystem::path& file, const WeaponFormData& data, std::string* error = nullptr);
// Every *.form.json / *.form.yml in a folder.
std::vector<WeaponFormData> loadWeaponForms(const std::filesystem::path& folder, std::vector<std::string>* errors = nullptr);

// The style's grip turn (WeaponFormData::gripTurn) as a rotation in the blade's axes (yaw, then pitch, then roll, as
// a hand pose's degrees).
glm::quat weaponFormGripTurn(const WeaponFormData& data);
// The blade's axes from its way along and its edge: z along, y the edge square to it, x across (x = y cross z).
glm::mat3 weaponFormBladeAxes(const glm::vec3& along, const glm::vec3& edge);

// Between two keys: the hand on an arc about the shoulder, the blade turned, the chest's turn and bow eased.
WeaponFormKey mixFormKeys(const WeaponFormKey& a, const WeaponFormKey& b, float t);
// A key turned to an aim: `yaw` degrees to the right and `pitch` degrees up, about the shoulder.
WeaponFormKey aimFormKey(const WeaponFormKey& k, float yaw, float pitch);

// This frame of a form.
struct WeaponFormPose {
    WeaponFormKey key;         // where the weapon is
    float hipTwist = 0.0f;     // degrees the hips are turned by the cut (hipLead ahead of key.twist)
    FormStep step = FormStep::None;
    float stepT = 0.0f;        // 0..1 through the step (0 with no step)
    bool leadLeft = true;      // the lead foot when the step began (a Pass ends on the other one)
    float stepLength = 1.0f;
    float drawn = 1.0f;        // 0 the weapon away (the clip's body) .. 1 in the guard
    // Walking in the guard (WeaponForm::walk): each foot's place off its stance place, in stance depths in the
    // body's frame (x to its right, y ahead; foot 0 its left), how far through its lift it is (0 on the floor, 1 at
    // the top), and where the hips are off the stance's middle (between the feet).
    glm::vec2 footShift[2] = { glm::vec2(0.0f), glm::vec2(0.0f) };
    float footLift[2] = { 0.0f, 0.0f };
    glm::vec2 hipsShift{ 0.0f };
};

// Where a style is: the guard, or an attack's phases.
class WeaponForm {
public:
    WeaponForm();
    // A form playing that data.
    explicit WeaponForm(std::shared_ptr<const WeaponFormData> data);
    // Takes another form's data (nothing: the built-in sword form); the pose starts again from its guard.
    void setData(std::shared_ptr<const WeaponFormData> data);
    // The form's data as set.
    const WeaponFormData& data() const { return *m_data; }

    // Another style of the same weapon (the high guard to the plough): the blade goes from where it is to the new
    // style's guard over `seconds`; the feet keep the foot they lead with, the weapon stays drawn. A cut under way
    // is given up for it.
    void change(std::shared_ptr<const WeaponFormData> data, float seconds = 0.3f);
    // Takes the weapon up (into the guard) or puts it away, over `seconds`.
    void draw(float seconds = 0.4f);
    // Puts the weapon away over that many seconds.
    void sheathe(float seconds = 0.4f);
    // An attack begins now, from wherever the blade is, aimed `aimYaw` degrees to the right and `aimPitch` up of
    // straight ahead: wind-up to the chamber over `windup` seconds, to the strike over `active`, to the end over
    // the first third of `recovery`, where it stays cocked for the next attack; with none it goes back to the guard.
    void start(SwingFrom from, float windup, float active, float recovery, float aimYaw = 0.0f, float aimPitch = 0.0f);
    // Back to the guard from where it is (a block, a stagger, a cancelled attack), over `seconds`.
    void toGuard(float seconds = 0.25f);
    void update(float dt);
    // The body is being moved over the floor by the game (walking, strafing, backing off, turning) while the style
    // is up: its speed in stance depths a second in its own frame (`ahead`, `right`) and its turn in radians a
    // second to its right. Set every frame before update(); the feet then stay where they stand on the floor and
    // step after the body one at a time, each on its own side (they never cross), the lead foot first going ahead,
    // the rear one first going back; standing still they step home into the stance. An attack's own step
    // (pass, lunge) takes the feet over while it lasts.
    void walk(float ahead, float right, float turn = 0.0f);

    // The whole-body pose now, as the last update left it.
    const WeaponFormPose& now() const { return m_pose; }
    // True while a cut is under way (a strike has begun and not yet come back to the guard).
    bool cutting() const { return m_cutting; }
    // Metres (in stances: times the stance's depth) the body is to go forward since the last call: a passing
    // step carries the body with it. The game moves the body by it along its facing; the feet count on it.
    float takeAdvance();
    // A left-handed fighter: the whole form mirrored (applyWeaponForm's `left`); the lead foot with it.
    bool leadLeft() const { return m_leadLeft; }

private:
    WeaponFormKey keyAt(float t) const; // the key at time t of the attack (no side effects)
    std::shared_ptr<const WeaponFormData> m_data;
    WeaponFormPose m_pose;
    WeaponFormKey m_from, m_keys[3];
    float m_windup = 0.0f, m_active = 0.0f, m_recovery = 0.0f, m_t = 0.0f, m_back = 0.0f;
    FormStep m_step = FormStep::None;
    float m_stepLength = 1.0f;
    // The step keeps the clock and the times of the attack it began with: an attack chained onto it does not start
    // the foot over (a step under way finishes).
    void stepWalk(float dt);
    glm::vec2 m_walkV{ 0.0f }, m_walkShift[2] = { glm::vec2(0.0f), glm::vec2(0.0f) }, m_walkFrom[2] = { glm::vec2(0.0f), glm::vec2(0.0f) },
              m_walkTo[2] = { glm::vec2(0.0f), glm::vec2(0.0f) }, m_walkHips{ 0.0f };
    float m_walkTurn = 0.0f, m_walkSwing[2] = { -1.0f, -1.0f }, m_walkTime = 0.2f; // (swing: -1 on the floor, else 0..1)
    float m_stepClock = 0.0f, m_stepWindup = 0.0f, m_stepActive = 0.0f, m_stepRecovery = 0.0f;
    float m_advanced = 0.0f, m_advanceTaken = 0.0f; // stances gone forward in this attack / handed out
    bool m_cutting = false, m_leadLeft = true, m_stepDone = true;
    float m_drawn = 1.0f, m_drawTo = 1.0f, m_drawRate = 0.0f;
};

// The bones a form moves, found once per rig by their canonical names (canonicalBoneName).
struct WeaponFormRig {
    TwoBoneChain arm[2];  // 0 left, 1 right: upper arm, forearm, hand
    TwoBoneChain leg[2];  // thigh, calf, foot
    int ball[2] = { -1, -1 };
    int pelvis = -1, spine[3] = { -1, -1, -1 }, neck = -1, head = -1;
    float armLength[2] = { 0.0f, 0.0f }, legLength[2] = { 0.0f, 0.0f }; // from the rest pose
    float ankleHeight = 0.0f; // the ankles above the soles in the rest pose
    // True when both arms are found in the rig.
    bool valid() const { return arm[0].valid() && arm[1].valid(); }
    // True when both legs and the pelvis are found in the rig.
    bool hasLegs() const { return leg[0].valid() && leg[1].valid() && pelvis >= 0; }
};
// Finds the arms, legs and pelvis of a rig by their bone names, with the lengths the form needs.
WeaponFormRig weaponFormRig(const ModelData& rig);

// What applyWeaponForm did, for the checks (tests, the motion verifier, the proof film's numbers).
struct WeaponFormResult {
    glm::vec3 hand[2]{};      // model space: where each hand is (0 left, 1 right)
    glm::vec3 handWant[2]{};  // and where the form wanted it
    bool handUsed[2] = { false, false };
    glm::vec3 foot[2]{};      // the ankles
    glm::vec3 pelvis{ 0.0f };
    glm::vec3 tip{ 0.0f, 0.0f, 1.0f }, edge{ 0.0f, -1.0f, 0.0f }; // the blade as held (model space)
    float balance = 0.0f;     // m the hips are outside the feet's support line (0 = over it)
    float handsApart = 0.0f;  // m between the two hands (a two-handed style: its offHand, whatever the model's scale)
    float unitsPerMetre = 1.0f; // the model-space units in a metre, as given: the positions above divided by it are metres
    bool feetCrossed = false; // the left foot right of the right one
    // Walking in the guard: whether each foot of this pose (the body's own left one, then its right) is on the floor
    // (not lifted in a walking step). Of the same frame as `foot`, so a film can check a foot on the floor stays put.
    bool footDown[2] = { true, true };
    bool feetInLine = false;  // the feet on one line (less than a third of the stance's width apart sideways)
    // Body contact (applyWeaponForm's `self`): how deep the arms were inside the body as the style placed them and
    // how deep they are left (model units; 0 = clear), the degrees each elbow was swung round to clear it (0 left,
    // 1 right) and how far a hand had to give way (model units).
    float selfBefore = 0.0f, selfAfter = 0.0f, selfShift = 0.0f;
    float selfSwivel[2] = { 0.0f, 0.0f };
};

// Kept between frames by the caller for applyWeaponForm's body contact: the elbows stay on the side they were swung to.
struct WeaponFormContactState {
    float swivel[2] = { 0.0f, 0.0f }; // 0 the main arm, 1 the other
    glm::vec3 shift{ 0.0f }, freeShift{ 0.0f }; // how far the weapon and the free hand had given way, model space
    bool measureOnly = false;         // the pose is left as the style placed it; only selfBefore is worked out (old against new)
};

// Puts the body in `pose` on model-space bones (ModelModule's pose modifier): the feet in the stance or
// stepping, the hips and chest turned, the main arm to the key (two-bone IK, the elbow down and out), the
// other hand onto the weapon, the head kept on the aim. `alongInHand` and `edgeInHand` are the blade's
// length and its edge in the main hand bone's frame; `left` a left-handed fighter (everything mirrored);
// `weight` 0..1 how much of the clip's body it takes over (times pose.drawn). `unitsPerMetre` is how many
// model-space units a metre is (1 / the instance's scale: a model made in centimetres and drawn at 0.01 has
// 100), for the lengths a style gives in metres (where the second hand holds the weapon).
// `self` (khy/BodyContact.h, made once from the same model): the arms are kept out of the fighter's own body; the
// elbows swing round first, then the weapon or the free hand gives way. Nothing: the pose is the style's as it is.
WeaponFormResult applyWeaponForm(const ModelData& rig, std::vector<glm::mat4>& bones, const WeaponFormRig& parts, const WeaponFormData& data,
                                 const WeaponFormPose& pose, const glm::vec3& alongInHand, const glm::vec3& edgeInHand, bool left, float weight,
                                 float unitsPerMetre = 1.0f, const BodyContact* self = nullptr, WeaponFormContactState* state = nullptr);

} // namespace khy
