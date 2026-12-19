#pragma once
// A powered ragdoll for a fighter (task 196): hits land on the body part they touch, a
// balance controller decides what the whole body does, a limp body keeps some muscle tone,
// and a fallen body gets up by itself. Pure CPU, physics-agnostic: it says what to drive
// (khy::RagdollDrive, for IRagdollPhysics::driveRagdoll) and the game (ScriptRagdoll for
// Lua's ragdoll.*) moves the bodies and skins from them. tests/test_powered_ragdoll.cpp.
//
// Kees 2026-11-15: "these are just rule sets in numbers". The rules:
//
//   push (m/s at the struck part, the hit's impulse over the target's mass) against
//   what the body can take now: absorb x balance + braceAbsorb x brace.
//     push < flinchShare x that   -> Flinch:  the struck part gives (a thigh hit moves the
//                                    thigh), its joints weaken and come back; no step.
//     push < that                 -> Stagger: the balance takes it; if the capture point
//                                    leaves the feet, the legs step toward it (an upper-body
//                                    hit makes the legs step), up to maxSteps steps.
//     push >= that, or a fall     -> Fall:    the body goes limp (with tone) and drops loose;
//                                    what the absorb couldn't take is the speed it flies at.
//     braced (blocking) and taken -> Braced:  the guard leans into the hit and the feet slide
//                                    back a little (slide), no step.
//
//   Animated --hit--> Reacting --steady, or its time is up--> Settling (skin back to the clip) --> Animated
//                       |  off balance or Fall
//                       v
//                     Limp (tone) --still for riseDelay--> Rising (procedural get-up) --> Settling
//
// Task 196b (the 196 PC run: after one flinch the partner leaned back ~40 degrees, stiff, for
// seconds, so the next swings passed over it): a reaction has a time. A flinch gives and is back
// within reactSeconds, a stagger within staggerSeconds (its steps included); meanwhile the pelvis
// and, after the first give, the chest are pulled back toward the clip (recover), the struck
// joints' muscle dips and comes back, and the body turns back toward its attacker (turnRate). When
// the time is up it hands back to the clip unless it is leaning past fallTilt: then it falls, and
// fallCause() says why (a fall is never silent). A hit on the body (not a limb) steps back once,
// the stance leg planted.
//
// Credit: the balance rule (the "capture point": where the body must step so it can stop) is
// Pratt, Carff, Drakunov and Goswami 2006, "Capture Point: A Step toward Humanoid Push Recovery"
// (IEEE-RAS Humanoids 2006). Idea only, nothing copied; we use it as a rule in numbers that
// drives a Jolt ragdoll (flinch, stagger, fall), not as a walking controller. The muscle tone
// idea is from the video named below, cited by its link (task 60: its author could not be found, so none is named).
// Muscle tone (Kees's video "Improving ragdolls forever", youtu.be/yY6vck8SuCY): even limp,
// every joint keeps `tone` of its muscle, springing toward its rest (RagdollJoint::
// restDegrees: knees ~12, elbows ~15 degrees bent; ball joints the middle of their range),
// and the fingers rest curled (fingerCurl). So a body never lies like a plank or a rag.
//
// Getting up is procedural, not a clip: from where the body lies, the target pose is the
// clip's (a crouch, then the stance) at the pelvis's place on the floor, turned the way the
// body lies (face up: toward the feet; face down: toward the head); the targets ease from the
// lying bodies to it over riseSeconds while the muscles come back from tone to full and the
// pelvis and chest are lifted (the balance assist). The bodies keep colliding with the floor,
// so nothing goes through it.
#include "khy/ProceduralAnim.h"
#include "khy/Ragdoll.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace khy {

// How the fighter reacts to hits: how much it absorbs, when it flinches, staggers or falls, and how it gets up.
struct PoweredRagdollSettings {
    // ---- the hit rules (m/s of push at the struck part)
    float absorb = 4.5f;          // what full balance takes without falling
    float flinchShare = 0.4f;     // under this share of it: only the part moves
    float chainShare = 0.7f;      // share of a recent blow (m/s) still counted when the next one lands
    float buckleDrop = 0.22f;     // m the hips sink when a blow on a leg buckles the knee (one-knee drop)
    float buckleSeconds = 0.55f;  // s a buckle lasts (down fast, up slowly)
    float buckleMinSpeed = 2.0f;  // m/s a blow on a leg needs to buckle it
    float chainDecay = 0.9f;      // per second: how fast a recent blow stops counting
    float braceAbsorb = 2.6f;     // extra a braced guard takes (x brace 0..1)
    float braceSlide = 0.10f;     // s of the push a braced body slides back (m = push x this)
    float braceLean = 8.0f;       // degrees the braced torso leans into the hit
    float fallFling = 0.35f;       // share of the push past the absorb the falling body flies with
    // ---- the shield side (task 176, Kees: "if you hit somebody from the side, but they have the shield on that side, it should react to that shield")
    float braceArc = 70.0f;       // degrees either side of the guard's facing a blow still meets the guard whole
    float braceFade = 40.0f;      // degrees past that over which the guard's share fades to nothing (a blow from behind it meets no guard)
    // ---- walls (task 176: "knocked into the wall")
    float wallReach = 0.7f;       // m: a wall this close behind a body being pushed back is hit, the harder the closer
    float wallStagger = 1.5f;     // x balanceLoss per m/s the wall is hit with
    float wallDamage = 3.0f;      // health per m/s (the game reads PoweredRagdoll::wallDamage)
    float wallFallSpeed = 3.0f;   // m/s into a wall at or over which the body falls (FallCause::Wall)
    // ---- muscles
    float hitWeakening = 0.14f;   // strength lost per m/s at the struck part (spread to neighbours, halving)
    int hitSpread = 1;            // joints away from the struck one that weaken too
    float minStrength = 0.25f;    // a reacting joint never goes below this
    float recoverPerSecond = 1.4f;
    float balanceLoss = 0.22f;    // balance lost per m/s of push
    float balanceRecover = 1.0f;  // per second
    float tone = 0.07f;           // share of muscle a limp joint keeps (RagdollJoint::tone overrides)
    float toneFrequency = 0.45f;  // x the drive's frequency for limp joints: soft springs
    float fingerCurl = 0.35f;     // 0 open .. 1 a fist: how curled the fingers rest when limp
    // ---- stepping
    float stepThreshold = 0.10f;  // m the capture point may leave the feet before a step
    float stepTime = 0.26f;       // s per step
    float maxStep = 0.45f;        // m one step reaches at most (a person's quick step)
    int maxSteps = 3;
    float stepHeight = 0.07f;     // m the swinging foot lifts
    // ---- falling and getting up
    float fallTilt = 50.0f;       // degrees the torso may lean from its target before it falls
    float fallDrop = 0.35f;       // share of the pelvis's height it may sink before it falls
    float calmSeconds = 0.2f;     // steady this long = back to the clip
    // ---- coming back (task 196b)
    float reactSeconds = 0.5f;    // s a flinch (or a braced block) lasts at most before the clip has it again
    float staggerSeconds = 1.1f;  // s a stagger lasts at most (its steps included)
    float recover = 1.0f;         // pull of pelvis and chest back toward the clip while reacting (ramps in)
    float turnRate = 240.0f;      // degrees a second the body turns back toward its attacker
    float stepBack = 0.12f;       // m a hit on the body (not a limb) steps back, plus stepPerPush x the push
    float stepPerPush = 0.05f;
    float calmTilt = 18.0f;
    float riseDelay = 1.1f;       // s lying still before getting up
    float stillSpeed = 0.35f;     // m/s the pelvis may still move and count as still
    float getUpLean = 25.0f;      // degrees the upper body leans forward over the feet in the squat of a face-up get-up (0 = upright all the way)
    float getUpStagger = 0.08f;   // face down: the second foot comes in this share of the rise after the first (0 = both together)
    float getUpBaseWait = 0.8f;   // s a get-up may wait at most, before the hips lift, for the centre of mass to come over a planted foot
    float getUpBaseStep = 0.35f;  // m: face down, the front foot is planted this far ahead of the kneeling hips and the body stands up over it
    bool pushOffGetUp = true;     // face up: sit up with the feet drawn in, the hands plant beside the hips and push the hips up in an arc over the feet (false: the 2026-11-25 slide: the hips scoot over the floor)
    float riseSeconds = 1.8f;     // s from lying to standing: sitting up (30 %), the feet in (25 %), the hips over them and up (45 %)
    float settleSeconds = 0.25f;  // s the skin blends back to the clip
    float assist = 1.0f;          // the balance assist on pelvis and chest at full balance
};

// How a hit was taken: none, flinch, stagger, fall or braced.
enum class HitReaction : uint8_t { None, Flinch, Stagger, Fall, Braced };
// The reaction's name.
const char* toString(HitReaction r);
// Why a body went limp: a hit past what it takes, the combat said so (knocked down, killed), or
// while reacting it leaned past fallTilt, sank past fallDrop, or ran out of balance.
enum class FallCause : uint8_t { None, Hit, Forced, Tilt, Drop, Balance, Limp, Wall };
const char* toString(FallCause c); // the cause's name, for logs

// The rule above, alone: what a push of `speed` m/s does to a body at `balance` 0..1 with a
// guard braced `brace` 0..1. `forceFall` (the combat says knocked down or killed) always falls.
HitReaction hitReaction(float speed, float balance, float brace, bool forceFall, const PoweredRagdollSettings& s);

// Where the body has to step to stop (the linear inverted pendulum's capture point): the
// pelvis's ground point plus its horizontal velocity x sqrt(height / g).
glm::vec3 capturePoint(const glm::vec3& pelvisGround, const glm::vec3& velocity, float pelvisHeight);

// A ragdoll that holds its animated pose with motors, and goes limp when hit hard.
class PoweredRagdoll {
// What the body is doing: animated, reacting, limp, rising or settling.
public:
    enum class State : uint8_t { Animated, Reacting, Limp, Rising, Settling };
    using Settings = PoweredRagdollSettings;

    PoweredRagdoll() = default;
    explicit PoweredRagdoll(const RagdollDesc& desc, const Settings& settings = Settings{});
    // True when it is set up.
    bool valid() const { return !m_strength.empty(); }
    // The ragdoll's description.
    const RagdollDesc& desc() const { return m_desc; }
    // The ragdoll's description, to change.
    RagdollDesc& desc() { return m_desc; }
    // The settings, to change.
    Settings& settings() { return m_s; }
    // The settings.
    const Settings& settings() const { return m_s; }

    // What a hit does (the rule above) and the muscles it weakens. `body`: the struck body
    // (nearest to the hit point), `push` m/s. The caller gives the bodies the push itself:
    // pushFor() says how much each gets. `attacker`: where the blow came from (the braced lean).
    // `guardFacing` (world, flat; zero = the guard covers every side): the way the shield or guard faces. A blow from outside braceArc (+ braceFade)
    // of it meets no guard (`brace` counts for nothing), one from the shield side meets it whole.
    HitReaction hit(int body, const glm::vec3& push, float brace, bool forceFall, const glm::vec3& towardAttacker = glm::vec3(0.0f),
                    const glm::vec3& guardFacing = glm::vec3(0.0f));
    // The distance to a wall from a point along a direction (m; negative: none within reach): with it a blow that pushes the body back toward
    // a wall closer than wallReach cuts the step or slide short and hits the wall with what is left (wallImpact: extra stagger, damage, a fall
    // when hard enough).
    void setWallQuery(std::function<float(const glm::vec3&, const glm::vec3&)> distanceTo) { m_wallAt = std::move(distanceTo); }
    // The speed the last hit hit a wall with (m/s, 0: none).
    float wallImpact() const { return m_wallImpact; }
    // The damage the last hit's wall impact asks the game to take (wallImpact x Settings::wallDamage).
    float wallDamage() const { return m_wallImpact * m_s.wallDamage; }
    // The velocity change for each body from the last hit (empty if none): the struck body
    // takes it all, a stagger moves the pelvis a little, a fall sends the whole body.
    const std::vector<glm::vec3>& pushes() const { return m_pushes; }
    // Everything limp now (no hit needed): a fall from a height, a death.
    void goLimp();

    // Every frame while physical(). `bodyWorld`: the bodies as the physics has them now;
    // `animTargets`: the bodies as the clip has them at `root` (ragdollTargetsFromPose of the
    // animated skeleton, world space; the caller recomputes them at root() every frame).
    void update(float dt, const std::vector<glm::mat4>& bodyWorld, const std::vector<glm::mat4>& animTargets);
    // What the joint motors should do now: the clip's targets (with the braced lean and a
    // buckled knee), each joint's strength and the balance assist. Empty while animated.
    RagdollDrive drive() const;

    // What the body is doing.
    State state() const { return m_state; }
    // True when physics is moving the body (not the animation).
    bool physical() const { return m_state != State::Animated; }
    // Settling: 0..1 from the ragdoll's pose back to the clip.
    float skinBlend() const;
    // Rising: 0..1 of the way up.
    float rise() const;
    float balance() const { return m_balance; } // 0..1: what the body has left to stay up with
    float jointStrength(int joint) const { return m_strength[static_cast<size_t>(joint)]; } // 0..1 of joint's motor (hits near it weaken it)
    float stateTime() const { return m_time; } // seconds in the current state
    float buckle() const { return m_buckle; } // how far a leg hit has buckled the knees now (0 none, 1 full)
    int pelvisIndex() const { return m_pelvis; } // the pelvis part's index (-1: none), for traces and tests
    // Reacting: how long this reaction may last (reactSeconds or staggerSeconds).
    float reactBudget() const { return m_budget; }
    // The torso's lean from its target (degrees), as the last update measured it.
    float tilt() const { return m_tilt; }
    // Why it last went limp (None until it has).
    FallCause fallCause() const { return m_fallCause; }
    // Falls so far (any cause): a game compares it to say "fall" once per fall.
    int falls() const { return m_falls; }

    // Where the body stands (feet on the floor) and faces, for the game to put the character's
    // root (and its combat feet) there while the ragdoll is physical. Stepping moves it; a
    // braced hit slides it; lying and rising it is under the pelvis.
    const glm::vec3& root() const { return m_root; }
    const glm::vec3& facing() const { return m_facing; } // flat unit direction
    // Puts the root (and the way it faces) there; the pelvis height is measured from it.
    void setRoot(const glm::vec3& root, const glm::vec3& facing);
    // The floor's height under a world point (the face-down get-up's hands go on it). Unset: the floor is flat, as the lying body has it.
    void setFloorQuery(std::function<float(const glm::vec3&)> floorAt) { m_floorAt = std::move(floorAt); }
    // The body lies face up (rising sits up toward the feet) or down (pushes up toward the head).
    bool faceUp() const { return m_faceUp; }

    // Stepping: the feet's planned places (world, on the floor) and how far through the swing
    // the moving foot is (0..1, -1 = both planted). Leg 0 left, 1 right.
    const glm::vec3& footTarget(int leg) const { return m_foot[leg & 1]; }
    int steppingLeg() const { return m_stepLeg; } // the leg in the air (-1: both planted)
    float stepPhase() const { return m_stepLeg >= 0 ? m_stepT : -1.0f; } // 0..1 through the swing, -1 planted
    int stepsTaken() const { return m_steps; } // steps since this reaction began
    // Plants the feet where the clip has them now (on entering Reacting the caller passes them).
    void plantFeet(const glm::vec3& left, const glm::vec3& right);
    // How far a foot lifts on the way at phase t (0..1).
    float footLift(float t) const;

    // The lean the braced guard adds to the torso target (degrees, about this axis), easing out.
    float braceLeanDegrees() const { return m_lean; }
    const glm::vec3& braceLeanAxis() const { return m_leanAxis; } // the axis braceLeanDegrees turns about

private:
    void enter(State s);                     // switches state and resets what the new state starts from
    void fall(FallCause why);                // goes limp for `why` and counts the fall
    bool isLimb(int body) const;             // an arm or leg part, by its name
    void planStep(const glm::vec3& capture); // the foot further from `capture` steps toward it (at most maxStep)
    void weaken(int body, float speed);      // a hit on `body` weakens its joints and, less, those hitSpread joints on
    RagdollDesc m_desc;
    Settings m_s;
    State m_state = State::Animated;
    std::vector<float> m_strength;
    std::vector<std::vector<int>> m_adjacent;
    std::vector<int> m_bodyJoint;
    std::vector<glm::mat4> m_targets, m_lying;
    std::vector<glm::vec3> m_pushes;
    int m_pelvis = 0, m_torso = -1;
    std::function<float(const glm::vec3&)> m_floorAt;
    std::function<float(const glm::vec3&, const glm::vec3&)> m_wallAt;
    float m_wallImpact = 0.0f;
    int m_upperArm[2] = { -1, -1 }; // upperarm_l/_r (the face-down get-up hangs the arms straight down to the floor)
    int m_forearm[2] = { -1, -1 }; // lowerarm_l/_r: held on the floor by the assist in the face-down get-up
    int m_thigh[2] = { -1, -1 }, m_calf[2] = { -1, -1 }; // left, right (the sit-up of the rise)
    glm::vec3 m_ankleInCalf[2]{ glm::vec3(0.0f), glm::vec3(0.0f) }; // each ankle in its calf body's frame (opposite the knee)
    bool m_baseSet = false; // this rise has put its stand over where the base foot was planted
    float m_baseWait = 0.0f; // s this rise has waited for the weight to come over the base foot before the hips lift
    float m_buckle = 0.0f; // 0..1 how far a struck leg's knee has given way (decays); m_buckleLeg is 0 or 1
    float m_buckleT = 1.0f;
    int m_buckleLeg = 0;
    float m_load = 0.0f;   // recent blows (m/s), decaying: a second blow while reeling counts more
    float m_balance = 1.0f, m_time = 0.0f, m_calm = 0.0f, m_still = 0.0f, m_lean = 0.0f, m_budget = 0.0f, m_tilt = 0.0f;
    glm::vec3 m_toward{0.0f};
    FallCause m_fallCause = FallCause::None;
    int m_falls = 0;
    glm::vec3 m_leanAxis{1.0f, 0.0f, 0.0f};
    glm::vec3 m_root{0.0f}, m_facing{0.0f, 0.0f, 1.0f}, m_lastPelvis{0.0f};
    bool m_haveLast = false, m_faceUp = true;
    // stepping
    glm::vec3 m_foot[2]{ glm::vec3(0.0f), glm::vec3(0.0f) }, m_from{0.0f}, m_landed{0.0f}, m_rootFrom{0.0f}, m_rootTo{0.0f};
    glm::vec3 m_slide{0.0f};
    int m_stepLeg = -1, m_steps = 0;
    float m_stepT = 0.0f;
    float m_pelvisHeight = 0.95f;
};

} // namespace khy
