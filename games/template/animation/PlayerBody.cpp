#include "PlayerBody.h"
#include "khy/Mannequin.h"
#include "khy/CarryFit.h"
#include "khy/LowGap.h"
#include "khy/JumpArms.h"
#include "khy/AssetWarnings.h"
#include "khy/Text.h"
#include "khy/Parse.h"
#include "PlayerFingers.h"

#include "khy/Equipment.h"
#include "khy/HoldInHand.h"
#include "khy/DevTools.h"
#include "khy/JobBatch.h"
#include "khy/RuntimeFolder.h"

#include "khy/AnimEdits.h"
#include "khy/AnimRig.h"
#include "khy/LiveWatch.h"
#include "khy/AssetCatalog.h"
#include "khy/KnownPacks.h"
#include "khy/Locomotion.h"
#include "khy/Log.h"
#include "khy/MotionVerifier.h"

#include <chrono>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
// KHY_PLAYER_MS=1: where the body's frame goes, averaged over 600 frames and logged (2026-11-26).
struct BodyTiming {
    static constexpr int kParts = 10;
    static constexpr const char* kNames[kParts] = { "animate", "clips", "placing", "pose until feet", "feet..handoff", "handoff..held",
                                                    "held..gestures", "gestures..ik", "ik", "after ik" };
    bool on = [] { const char* e = std::getenv("KHY_PLAYER_MS"); return e && e[0] == '1'; }();
    std::chrono::steady_clock::time_point last;
    double sum[kParts] = {};
    int frames = 0;
    void start() { if (on) last = std::chrono::steady_clock::now(); } // determinism: ok (KHY_PLAYER_MS timing log only)
    void mark(int i) {
        if (!on) return;
        const auto now = std::chrono::steady_clock::now();
        sum[i] += std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
    }
    void end() {
        if (!on || ++frames < 600) return;
        std::string line;
        for (int i = 0; i < kParts; ++i) line += fmt::format("{}{} {:.3f}", i ? ", " : "", kNames[i], sum[i] / frames);
        khy::log::get("Player")->info("body ms per frame: {}", line);
        frames = 0;
        std::fill(std::begin(sum), std::end(sum), 0.0);
    }
};
BodyTiming g_bodyTiming;
} // namespace

namespace starter {

namespace {
constexpr float kJumpSpeed = 1.4f, kJumpFrom = 0.3f; // task 122e: the jump clip's speed and where it starts (share of its length)
constexpr float kWindupTo = 0.05f; // task 241: the jump clip's crouch ends here (share of its length); its feet lift after (at 0.09 the left ankle rose 17 cm in a held squat)

// The Universal Animation Library 2 clips this body plays, when the file
// is there: climbs and the vault from the root-motion export (UAL2_RM.fbx:
// the in-place UAL2.fbx has their rise taken out), wall runs from UAL2.fbx.
constexpr const char* kUal2RootMotionClips[] = { "ClimbUp_1m", "ClimbUp_2m", "SafetyVault" };
constexpr const char* kUal2InPlaceClips[] = { "WallRun_L_Loop", "WallRun_R_Loop",
                                              // Task 175: the sword swings (Sword_Regular_A/B/C, Sword_Heavy_*), played by strike().
                                              "Sword_",
                                              // Task 122g: the walk demo's stone, thrown overarm by strike().
                                              "OverhandThrow",
                                              // Kees 9 Dec: the slide (Start/Loop/Exit) and the CB weapon pick lists (weapon_clip.*)
                                              "Slide_", "Melee_", "TreeChopping_Loop", "Mining_Loop" };
// Task 175: the clips strike() can play from the other side: a mirrored copy of each is made at load.
constexpr const char* kStrikeClips[] = { "Sword_", "Punch_", "Spell_Simple_Shoot", "Bow_", "OverhandThrow" };

// A file name reduced to letters and digits, lower case: "Hanging Idle.fbx"
// and "Hanging_Idle.fbx" are both "hangingidle". A " (1)" at the end is what a
// browser adds to a file downloaded twice, so it is dropped: "Hanging Idle (1).fbx"
// is "hangingidle" too ("Hanging Idle 2.fbx" stays "hangingidle2").
std::string simpleName(std::string stem) {
    if (const size_t open = stem.rfind(" ("); open != std::string::npos && stem.size() > open + 3 && stem.back() == ')' &&
        std::all_of(stem.begin() + std::ptrdiff_t(open) + 2, stem.end() - 1, [](unsigned char c) { return std::isdigit(c) != 0; }))
        stem.erase(open);
    std::string out;
    for (char c : stem)
        if (std::isalnum(static_cast<unsigned char>(c))) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The Mixamo hang clips and what they play. `files` are tried in order
// (simpleName of the downloaded file). `align`: when the hands are on the
// edge (0 = the first frame, 1 = the last); the clip is moved so they sit
// where Locomotion holds the edge. `inPlace`: the body's travel comes out
// (the capsule does the moving). `mirrorOf`: made from that role mirrored
// when its own file is missing.
struct HangRole {
    const char* clip;        // the clip's name in our set
    const char* files[3];
    float align;
    bool inPlace;
    bool loop;
    const char* mirrorOf;
};
constexpr HangRole kHangRoles[] = {
    { "mx_braced_idle", { "hangingidle", "hangingidle1", "bracedhangidle" }, 0.0f, false, true, nullptr },
    { "mx_free_idle", { "hangingidle2", "hangingidle" }, 0.0f, false, true, nullptr },
    { "mx_braced_shimmy_l", { "bracedhangshimmy", "bracedhangshimmyleft" }, 0.0f, false, true, "mx_braced_shimmy_r" },
    { "mx_braced_shimmy_r", { "bracedhangshimmyright", nullptr }, 0.0f, false, true, "mx_braced_shimmy_l" },
    { "mx_free_shimmy_l", { "leftshimmy", nullptr }, 0.0f, false, true, "mx_free_shimmy_r" },
    { "mx_free_shimmy_r", { "rightshimmy", nullptr }, 0.0f, false, true, "mx_free_shimmy_l" },
    { "mx_braced_grab", { "jumpingtohanging", "bracedhang" }, 1.0f, true, false, nullptr },
    { "mx_free_grab", { "jumptohang", nullptr }, 1.0f, true, false, nullptr },
    { "mx_braced_drop", { "bracedhangdrop", "bracedhangdrop1", nullptr }, 0.0f, true, false, nullptr },
    { "mx_free_drop", { "freehangdrop", nullptr }, 0.0f, true, false, nullptr },
    { "mx_braced_hop_l", { "bracedhanghopleft", nullptr }, 0.0f, true, false, "mx_braced_hop_r" },
    { "mx_braced_hop_r", { "bracedhanghopright", nullptr }, 0.0f, true, false, "mx_braced_hop_l" },
    { "mx_braced_hop_up", { "bracedhanghopup", nullptr }, 0.0f, true, false, nullptr },
    { "mx_free_hop_l", { "freehanghopleft", nullptr }, 0.0f, true, false, "mx_free_hop_r" },
    { "mx_free_hop_r", { "freehanghopright", nullptr }, 0.0f, true, false, "mx_free_hop_l" },
    // Climbing up from the hang: baked into the fromHang mantle (bakeMantles).
    { "mx_climb_from_hang", { "bracedhangtocrouch", nullptr }, 0.0f, false, false, nullptr },
};
// A shimmy clip's step (m per cycle): its play rate follows the shimmy speed.
constexpr float kShimmyStep = 0.6f;
// Where the hands hold the edge, from the hanging feet (khy::Locomotion's
// findEdge: the feet hangReach below the top, radius + 0.05 out from the
// face; the wrists 0.08 in from the face, 0.06 below the top so the fingers curl over it).
// With the fixes (task 121b) the clip's wrists go where gripEdge holds them
// instead: 1.5 cm over the top and 3 cm out from the face. Lined up 8 cm in
// and 6 cm down, a clip with nearly straight arms (Mixamo's Hanging Idle)
// put the elbows in the wall and left the arm too short to bring the hand
// out over the corner: the forearm went 7-8 cm into it.
glm::vec3 handsOnEdge(const khy::Locomotion::Settings& s, bool fixes) {
    return fixes ? glm::vec3(0.0f, s.hangReach + 0.015f, s.radius + 0.05f - 0.03f) : glm::vec3(0.0f, s.hangReach - 0.06f, s.radius + 0.05f + 0.08f);
}

// The arms' skin round the bone line, estimated for an adult (a forearm about 7.5 cm thick, an upper arm about 9.5),
// for the carried piece's clearance and the carry grips' fit (Kees 2026-12-01: the forearms clip a carried plank).
constexpr float kChestDepthHalf = 0.11f; // m: half a chest front to back (adult, about 22 cm)
constexpr float kForearmR = 0.038f, kUpperArmR = 0.048f;

int boneNamed(const khy::ModelData& m, const char* canonical) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (khy::canonicalBoneName(m.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

} // namespace

// The held item (hold()).
struct PlayerBody::Held {
    khy::ModelModule::ModelId model = 0;
    khy::ModelModule::InstanceId instance = 0;
    khy::Equippable item;
    float raise = 0.0f;        // 0 at the side .. 1 up
    float raiseRate = 2.0f;    // per second
    bool lowering = false;     // put away: lowered, then hidden
    float bob = 0.0f;          // walk phase, radians
    glm::mat4 world{1.0f};
    bool placed = false;
    khy::Equipment equip;      // the palms, measured on the mannequin's skin
    std::optional<glm::vec3> from; // where the hand took it (world), task 122: the raise starts there
    bool low = false;          // carried low at the side (a lantern), not held up (a torch); task 122
    float lowW = -1.0f;        // task 122d: low (1) .. up (0), eased when a held item goes up or down (-1: not set yet)
    std::optional<glm::mat4> fromFrame; // the item where it stood when the hand took it (world), task 122b: it turns from there
    // Task 122b: the hand as drawn when it took the item (world). The hold's
    // first target is somewhere else (the pick-up's IK and the hold's place
    // the arm differently: 11 cm and 30 degrees, snapped in one frame while
    // the limits were still eased off from the grab), so the difference
    // eases away over handoffSeconds instead.
    std::optional<glm::mat4> handFrom;
    glm::vec3 handShift{0.0f};
    glm::quat handTurn{1.0f, 0.0f, 0.0f, 0.0f};
    float handoff = -1.0f; // s into the hand-over (-1: none, or not started)
    float handoffSeconds = 0.35f;
    int support = -1;             // D-43: the lower hand's grip (item.grips), -1 = one hand
    // The arm as the editor set it for this thing (interactions.json "still" and "hold_pose", Animation Studio > Hold in
    // hand): the engine's, the same in every game (khy/HoldInHand.h).
    khy::HoldInHand arm;
    float length = 0.7f;          // D-46: the upper grip -> the middle of the head (m)
    float faceOffset = 0.0f;      // D-51: the striking face ahead of the handle's axis (m)
    glm::vec3 face{ 0.0f, 0.0f, 1.0f }; // D-43: model space, the way the head's face looks
    float gripSlide = 0.0f;       // R11 (Kees 2026-11-26): m the lower hand may slide along the handle; 0 = none
    bool stowed = false;          // D-44: on the back, the hands free
    std::optional<glm::mat4> posed; // D-43: where poseTwoHands put the tool this frame (world): drawn there
};

PlayerBody::PlayerBody() : m_fingers(std::make_unique<Fingers>()), m_held(std::make_unique<Held>()) {
    // Kees 2026-11-25 19:44 chose from pictures: upright by the shoulder is the standing hold (the engine's
    // default); KHY_OPTION_HOLD=low brings back the low one across the hips, which he also called fine.
    if (const char* h = std::getenv("KHY_OPTION_HOLD"); h && *h) {
        const std::string hold(h);
        if (hold == "low") m_twoHand.holdIdle = m_twoHand.holdLow;
        else if (hold != "shoulder") khy::log::get("Player")->warn("KHY_OPTION_HOLD={}: not a hold (shoulder or low)", hold);
        khy::log::get("Player")->info("standing hold: {}", hold);
    }
}

bool PlayerBody::holding() const { return m_held->model != 0; }

khy::ModelModule::InstanceId PlayerBody::heldInstance() const { return m_held->model ? m_held->instance : 0; }

float PlayerBody::heldRaise() const { return m_held->raise; }
PlayerBody::~PlayerBody() {
    if (m_statsOn && m_player) logStats("at the end");
    if (m_verify) khy::log::get("Player")->info("motion verifier at the end: {}", m_verify->report().text());
}

void PlayerBody::verifyMotion(bool on) {
    if (on && !m_verify && !m_rig.bones.empty()) {
        m_verify = std::make_unique<khy::MotionVerifier>(m_rig, &m_rig);
        m_verifyHavePos = false;
    } else if (!on && m_verify) {
        khy::log::get("Player")->info("motion verifier: {}", m_verify->report().text());
        m_verify.reset();
    }
}

std::string PlayerBody::motionReport(bool json) const {
    if (!m_verify) return json ? "{\"pass\": true, \"frames\": 0, \"framesBad\": 0, \"violations\": [], \"off\": true}" : "the motion verifier is off (player.verifyMotion(true))";
    const khy::MotionVerifier::Report r = m_verify->report();
    return json ? r.json() : r.text();
}

// Bug 218-34 / Kees's verifier: this frame's drawn body checked (joints, the arms and the held thing out of
// the body, the hands on their grips, balance, a foot down, twitches). D-51: in two hands, both hands' grips
// on the sledgehammer and the tool itself (from its lower grip to its head) as the held capsule.
void PlayerBody::verifyFrame(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose, float dt) {
    if (!m_verify || !m_models || !m_instance) return;
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const glm::vec3 at(toWorld[3]);
    khy::MotionVerifier::Frame f;
    f.pose = &pose;
    const khy::Pose clip = m_player->pose();
    f.clip = clip.size() == pose.size() ? &clip : nullptr;
    f.toWorld = toWorld;
    f.dt = dt;
    f.velocity = m_verifyHavePos && dt > 0.0f ? (at - m_verifyLastPos) / dt : glm::vec3(0.0f);
    m_verifyLastPos = at;
    m_verifyHavePos = true;
    f.feetDown = (m_ik.footDown(khy::CharacterIk::Left) ? 1 : 0) | (m_ik.footDown(khy::CharacterIk::Right) ? 2 : 0);
    f.airOk = loco.state() != khy::Locomotion::State::Ground; // a jump, a fall, a hang, a vault, a ragdoll
    contactTargets(loco, world, pose, f);
    // R11: limbs and the held item never in a wall or the floor (the level's static bodies, by ray: what is carried or
    // knocked about moves out of the way itself).
    f.solid = [&world](const glm::vec3& a, const glm::vec3& b, float& fraction) {
        const float len = glm::length(b - a);
        if (len < 1e-4f) return false;
        const khy::RigidWorld::RayHit h =
            world.raycast(a, (b - a) / len, len, [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m == khy::RigidWorld::Motion::Static; });
        fraction = h.hit ? h.distance / len : 1.0f;
        return h.hit;
    };
    const bool twoHanded = m_held->model && m_held->support >= 0 && !m_held->stowed;
    if (!twoHanded) m_socketed[0] = m_socketed[1] = false;
    if (twoHanded) {
        for (int s = 0; s < 2; ++s)
            if (const auto& hand = m_wanted.hand[s]) f.grips.push_back({ s, glm::vec3(toWorld * glm::vec4(*hand, 1.0f)), -1.0f, "sledgehammer handle" });
        if (m_wanted.tool)
            f.held.push_back({ glm::vec3(toWorld * glm::vec4(m_wanted.tool->a, 1.0f)), glm::vec3(toWorld * glm::vec4(m_wanted.tool->b, 1.0f)), m_wanted.tool->radius });
        // Kees 2026-11-26: both hands are socketed to the sledgehammer once it is up in them; the verifier fails a
        // hand that moves on it (in the item's own space), whatever the targets asked for.
        // A hand counts from when it has arrived on its grip (within 1 cm): taking hold is a reach, not a slide.
        if (m_wanted.hand[0] && m_wanted.hand[1] && m_held->placed) {
            const std::vector<glm::mat4> drawnM = khy::poseToModel(m_rig, pose);
            const glm::mat4 item = m_held->posed.value_or(m_held->world);
            for (int s = 0; s < 2; ++s) {
                const glm::mat4 rest = m_held->equip.handFor(s, m_held->item, s == m_holdSide ? 0 : m_held->support, glm::mat4(1.0f));
                const int hb = m_handBone[s];
                if (!m_socketed[s] && hb >= 0) {
                    const glm::vec3 wrist(toWorld * drawnM[static_cast<size_t>(hb)][3]);
                    m_socketed[s] = glm::length(glm::vec3(glm::inverse(item) * glm::vec4(wrist, 1.0f)) - glm::vec3(rest[3])) < 0.01f;
                }
                if (m_socketed[s]) f.sockets.push_back({ s, item, glm::vec3(rest[3]), m_held->gripSlide + 0.02f, "sledgehammer" });
                static const bool socketLog = std::getenv("KHY_SWING_LOG") != nullptr; // R11 proof: each hand's drift on the handle
                if (socketLog && hb >= 0) {
                    const glm::vec3 wrist(toWorld * drawnM[static_cast<size_t>(hb)][3]);
                    khy::log::get("Player")->info("socket t {:.3f} hand {} drift {:.4f} m{}", m_twoHand.t, s, glm::length(glm::vec3(glm::inverse(item) * glm::vec4(wrist, 1.0f)) - glm::vec3(rest[3])), m_socketed[s] ? "" : " (not yet on)");
                }
            }
        } else {
            m_socketed[0] = m_socketed[1] = false;
        }
        f.heldBy = -1; // both hands hold it
        // KHY_SWING_LOG=1: also the drawn wrists (world), to set beside the swing's targets (B23: a lag here is a twitch).
        static const bool drawnLog = std::getenv("KHY_SWING_LOG") != nullptr;
        if (drawnLog && m_handBone[0] >= 0 && m_handBone[1] >= 0) {
            const std::vector<glm::mat4> drawnM = khy::poseToModel(m_rig, pose);
            const glm::vec3 wl(toWorld * drawnM[static_cast<size_t>(m_handBone[0])][3]), wr(toWorld * drawnM[static_cast<size_t>(m_handBone[1])][3]);
            const glm::vec3 el(toWorld * drawnM[static_cast<size_t>(m_rig.bones[static_cast<size_t>(m_handBone[0])].parent)][3]), er(toWorld * drawnM[static_cast<size_t>(m_rig.bones[static_cast<size_t>(m_handBone[1])].parent)][3]);
            khy::log::get("Player")->info("drawn t {:.3f} wristL ({:.3f},{:.3f},{:.3f}) wristR ({:.3f},{:.3f},{:.3f}) elbowL ({:.3f},{:.3f},{:.3f}) elbowR ({:.3f},{:.3f},{:.3f})", m_twoHand.t, wl.x, wl.y, wl.z, wr.x, wr.y, wr.z, el.x, el.y, el.z, er.x, er.y, er.z);
        }
    } else if (m_heldCapsule && m_held->model && m_handBone[m_holdSide == 0 ? 0 : 1] >= 0) {
        const glm::mat4 hand = toWorld * khy::poseToModel(m_rig, pose)[static_cast<size_t>(m_handBone[m_holdSide == 0 ? 0 : 1])];
        f.held.push_back({ glm::vec3(hand * glm::vec4(m_heldCapsule->a, 1.0f)), glm::vec3(hand * glm::vec4(m_heldCapsule->b, 1.0f)), m_heldCapsule->radius });
        f.heldBy = m_holdSide;
    }
    const khy::AnimState* cur = m_player->layer(0).current();
    f.context = std::string(cur ? cur->key() : std::string("-")) + " / state " + std::to_string(static_cast<int>(loco.state()));
    // D-51: a swing is meant to be fast (the hands at 3-5 m/s, the head stopping dead on a wall), faster than
    // the verifier's twitch limits (2.5 m/s, 60 m/s^2), which are for motion past the clip's own. Round each
    // frame of a swing the limits are the swing's own planned hand speed and acceleration (TwoHandSwing::
    // plannedMotion, 3 frames either side) plus a quarter, never below the defaults: only motion faster than
    // the plan counts as a twitch. Everything else (joints, grips, overlaps, balance, feet) is checked as is.
    if (!m_verifyLimits) m_verifyLimits = m_verify->limits();
    m_verify->limits() = *m_verifyLimits;
    if (twoHanded && m_twoHand.active()) {
        float speed = 0.0f, accel = 0.0f;
        // The twitch check judges the frame `window` frames back, against its own path smoothed over `window`
        // frames each side (TwitchMeter::Limits::smoothed), so the plan is read round that frame and as wide as that
        // path. (B23: centred on now, the head stopping dead on the wall at the hit was judged 4 frames later
        // against the gentle recoil's plan, and failed every swing at a wall at 135 m/s^2.)
        const khy::TwitchMeter::Limits& tw = m_verify->limits().twitch;
        const float back = tw.smoothed ? float(tw.window) / 60.0f : 0.0f;
        m_twoHand.plannedMotion(m_twoHand.t - back, 3.0f / 60.0f + 2.0f * back, 0.25f, speed, accel);
        khy::MotionVerifier::Limits& lim = m_verify->limits();
        lim.twitch.speed = std::max(lim.twitch.speed, speed * 1.25f);
        lim.twitch.accel = std::max(lim.twitch.accel, accel * 1.25f);
    }
    if (twoHanded && m_twoHand.active()) {
        char sw[48];
        std::snprintf(sw, sizeof sw, " / swing %.2f s", double(m_twoHand.t));
        f.context += sw;
    }
    m_verifyClock += double(dt);
    ++m_verifyFrames;
    // Every frame with a problem for the first 300, then at most four lines a second; each with what
    // the body did (the frame time, its speed, which feet stand, its height) so a log from another
    // machine shows the cause.
    if (m_verify->feed(f) && (++m_verifyLines <= 300 || m_verifyClock - m_verifyLogClock > 0.25)) {
        m_verifyLogClock = m_verifyClock;
        khy::log::get("Player")->info("motion verifier at {:.2f} s ({}): {} [frame {}, dt {:.4f} s, speed {:.2f} m/s, up {:.2f} m/s, feet {}{}, y {:.3f}]",
                                      m_verifyClock, f.context, m_verify->lastLine(), m_verifyFrames, dt,
                                      glm::length(glm::vec2(f.velocity.x, f.velocity.z)), f.velocity.y, f.feetDown & 1, (f.feetDown >> 1) & 1, at.y);
    }
}

// Task 46b: where the hands and feet should be while a move has them on something, found again from the world (not from what contactIk
// aimed at). Intent: the clip's own contact windows (WarpTrack::contacts: a hand on the edge, a foot on the floor or the top) through a
// warped mantle; through a vault (windows, no contact list) the hands on the fence from where they land to where they leave, the one
// nearer the top being the one that holds (the other swings over), the feet on the floor beyond it from where they land; in a hang both
// hands on the edge. Where: a hand on the move's obstacle (Locomotion::lastObstacle): its top, a palm's thickness under the wrist,
// anywhere along the edge and up to a hand's depth in; a foot on the floor or top under it (a ray down). The target is the bone's own
// place moved onto that surface, so the distance the verifier reports is just the miss.
void PlayerBody::contactTargets(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose, khy::MotionVerifier::Frame& f) {
    using State = khy::Locomotion::State;
    const State st = loco.state();
    const khy::WarpTrack* track = nullptr;
    float clipTime = 0.0f;
    if (st == State::Climb && loco.mantling() && loco.mantle().warping()) {
        track = &loco.mantle().asset().warp;
        clipTime = loco.mantle().clipTime();
    } else if (loco.vaultWarping()) {
        track = loco.vaultWarp().track();
        clipTime = loco.vaultClipTime();
    }
    const bool hang = st == State::Hang;
    if (!track && !hang) {
        for (int l = 0; l < 4; ++l) { m_contactSince[l] = 0.0f; m_contactArrived[l] = false; }
        return;
    }
    if (m_limb[0] == -2) return; // contactIk has not looked the bones up yet
    const std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const khy::Locomotion::Obstacle& o = loco.lastObstacle();
    glm::vec3 out = o.normal; // toward the character
    out.y = 0.0f;
    const bool haveFace = o.kind != khy::Locomotion::Obstacle::Kind::None && glm::length(out) > 0.5f;
    if (haveFace) out = glm::normalize(out);
    constexpr float kWristUp = 0.035f, kHandDepth = 0.4f;
    // The top of the obstacle (y), a little inside its face.
    float topY = 0.0f;
    bool haveTop = false;
    if (haveFace) {
        const khy::RigidWorld::RayHit top = world.raycast(o.face - out * 0.05f + glm::vec3(0.0f, 4.0f, 0.0f), glm::vec3(0, -1, 0), 5.0f);
        if (top.hit && top.normal.y > 0.5f) {
            topY = top.point.y;
            haveTop = true;
        }
    }
    std::vector<std::pair<int, khy::MotionVerifier::Target>> vaultHands;
    const bool vaultWindows = track && loco.vaultWarping() && track->windows.size() >= 3; // (the feet: on the floor beyond the fence from where they land)
    for (int l = 0; l < 4; ++l) {
        if (m_limb[l] < 0 || static_cast<size_t>(m_limb[l]) >= model.size()) continue;
        const bool hand = l < 2;
        // (the mirrored vault clip has its planted hand on the other side)
        const int trackLimb = loco.vaultWarping() && m_vaultMirror && m_vaultNow == m_vaultMirror ? (l ^ 1) : l;
        bool wanted = hang ? hand : (track && !loco.vaultWarping() && track->contactAt(static_cast<uint8_t>(trackLimb), clipTime) != nullptr);
        if (loco.vaultWarping() && hand && track && track->windows.size() >= 3) wanted = clipTime >= track->windows[0].end && clipTime <= track->windows[1].end; // (the planted one is picked below)
        // A mantle's hand that touched the top is supporting the body until the arm is stretched (the latch in gripEdge): judged to the end
        // of its push, not only through the clip's contact window (Kees: the hands pushed on thin air once the window ended).
        if (!wanted && hand && track && !loco.vaultWarping() && m_mantleLatch[l]) wanted = true;
        if (!wanted && vaultWindows && !hand) wanted = clipTime >= track->windows[2].end;
        if (!wanted) {
            m_contactSince[l] = 0.0f;
            m_contactArrived[l] = false;
            continue;
        }
        m_contactSince[l] += m_dt;
        const glm::vec3 p(toWorld * model[static_cast<size_t>(m_limb[l])][3]);
        glm::vec3 point = p;
        std::string what;
        if (hand && haveTop) {
            const glm::vec3 in = -out;
            const float depth = std::clamp(glm::dot(p - o.face, in), 0.0f, std::min(kHandDepth, std::max(0.05f, o.depth)));
            const float s = glm::dot(p - o.face, in);
            point = p + in * (depth - s); // onto the top's strip: along the edge it is free
            point.y = topY + kWristUp;
            what = "top";
            // A vault's hand lets go once the arm is stretched out to its full length: the body is over it, the contact is done.
            if (loco.vaultWarping() && m_upperArm[l] >= 0 && m_armLength[l] > 0.0f &&
                glm::length(glm::vec3(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]) - point) > 1.0f * m_armLength[l])
                continue;
        } else if (!hand) {
            const khy::RigidWorld::RayHit down = world.raycast(p + glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0, -1, 0), 0.45f + 0.6f);
            if (!down.hit || down.normal.y <= 0.5f) continue; // over nothing (a catch in the air): nothing to be on yet
            point.y = down.point.y + m_ankleRest;
            what = "floor";
        } else {
            const khy::RigidWorld::RayHit down = world.raycast(p + glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0, -1, 0), 0.45f + 0.6f);
            if (!down.hit || down.normal.y <= 0.5f) continue;
            point.y = down.point.y + kWristUp;
            what = "top";
        }
        // (A mantle's push: judged while the arm to the target is under 80% stretched; stretched past that the hand is let go of, easing back to the clip.)
        if (hand && track && !loco.vaultWarping() && m_mantleLatch[l] && m_upperArm[l] >= 0 && m_armLength[l] > 0.0f &&
            glm::length(glm::vec3(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]) - point) >= 0.80f * m_armLength[l])
            continue;
        khy::MotionVerifier::Target t;
        t.side = l % 2;
        t.point = point;
        t.tolerance = 0.04f; // Kees: a few cm at most
        t.what = what;
        // The approach is not a miss: a limb is judged once it has reached what it is to be on (within 6 cm), or when its window has run
        // 0.45 s without it getting there (a hand that never lands).
        const float miss = glm::length(p - point);
        if (miss < 0.06f) m_contactArrived[l] = true;
        if (!m_contactArrived[l] && m_contactSince[l] < 0.45f) continue;
        if (hand && loco.vaultWarping()) vaultHands.push_back({ l, t });
        else (hand ? f.handTargets : f.footTargets).push_back(t);
    }
    // A vault: the hand nearer the fence is the planted one, the other swings over.
    if (!vaultHands.empty()) {
        auto miss = [&](const std::pair<int, khy::MotionVerifier::Target>& h) {
            return glm::length(h.second.point - glm::vec3(toWorld * model[static_cast<size_t>(m_limb[h.first])][3]));
        };
        size_t best = 0;
        for (size_t i = 1; i < vaultHands.size(); ++i)
            if (miss(vaultHands[i]) < miss(vaultHands[best])) best = i;
        f.handTargets.push_back(vaultHands[best].second);
    }
}


namespace {
// KHY_<name>=0 or 1 sets a switch; anything else leaves it.
void envSwitch(const char* name, bool& value) {
    if (const char* e = std::getenv(name); e && (e[0] == '0' || e[0] == '1') && e[1] == '\0') value = e[0] == '1';
}
} // namespace

void PlayerBody::setWeight(const Weight& w) {
    m_weight = w;
    if (m_player) {
        m_player->inertialization.byDefault = w.inertia;
        m_player->inertialization.halfLife = w.inertiaHalfLife;
    }
    khy::CharacterIk::Settings& s = m_ik.settings();
    s.footLock.on = w.footLock;
    s.turn.on = w.turnOrder;
    s.settle.on = w.settle;
    const khy::FootPlacer::Settings stairs;
    s.feet.swingRiseSpeed = w.fixes ? stairs.swingRiseSpeed : 0.0f;
    s.feet.lookAhead = w.fixes ? stairs.lookAhead : 0.0f;
    m_limiter.settings().on = w.limits;
    // The standing foot held by its ball until the other takes the weight (task 122b), with the push.
    s.footLock.ballPivot = s.footLock.weightTransfer = w.stancePush;
    s.tall.on = w.standTall; // task 122c
    // The feet on the ground (task 122c): a sole flush on the floor, a held
    // foot following the clip down, a slope's plane under a foot, the
    // look-ahead step only while rising, a toe off the next stair's edge.
    s.feet.soleSnap = w.feetFlush ? w.feetFlushWithin : 0.0f;
    s.footLock.followDown = s.feet.slopePlane = s.feet.lookAheadUntilDown = w.feetFlush;
    s.feet.toeBackOff = w.feetFlush ? khy::FootPlacer::Settings{}.toeBackOff : 0.0f;
    // Task 122d: the whole foot on one tread, and no jolt as the pelvis comes back up off a lower stair.
    s.feet.heelOnTread = w.feetFlush ? khy::FootPlacer::Settings{}.heelOnTread : 0.0f;
    s.feet.pelvisRiseAccel = w.feetFlush ? khy::FootPlacer::Settings{}.pelvisRiseAccel : 0.0f;
    // Task 122g: the step plan (Johansen 2009's footstep prediction), off to compare.
    s.feet.planFoothold = w.stepPlan ? khy::FootPlacer::Settings{}.planFoothold : 0.0f;
    {
        const khy::FootPlacer::Settings feet;
        const khy::CharacterIk::Settings ik;
        s.feet.stepUpAtOnce = w.riserEase ? feet.stepUpAtOnce : 10.0f; // off: the 122g rule (a sole that is down goes up at once)
        s.feet.swingRiseAccel = w.riserEase ? feet.swingRiseAccel : 0.0f;
        s.footLock.groundSettle = w.groundSettle ? ik.footLock.groundSettle : 0.0f;
        s.stairs.on = w.stairGait; // task 122i
    }
}

PlayerBody::Stats PlayerBody::stats() const {
    Stats st;
    st.slide = m_ik.footSlide();
    st.pops = m_pops.popCount();
    st.popsAdded = m_pops.addedCount();
    st.popsPerMinute = m_pops.popsPerMinute();
    st.seconds = m_pops.seconds();
    st.poseMs = m_poseFrames ? m_poseSeconds * 1000.0 / double(m_poseFrames) : 0.0;
    st.hangFrames = m_hangFrames;
    st.handInsideFrames = m_insideFrames;
    st.handInsideWorstCm = m_insideWorst * 100.0;
    st.handInsideWorstPart = m_insidePart;
    st.twitchFrames = m_twitch.frames();
    st.twitchOver = m_twitch.framesOver();
    st.twitchSpeed = m_twitch.worstSpeed();
    st.twitchAccel = m_twitch.worstAccel();
    if (m_twitch.valid()) {
        const std::vector<khy::TwitchMeter::Joint> r = m_twitch.report();
        if (!r.empty()) {
            st.twitchJoint = r.front().name;
            st.twitchWhen = r.front().worstContext;
        }
    }
    st.stance = m_stance.result();
    st.limitedFrames = m_limitedFrames;
    st.limitWorstLagDeg = m_limitWorst;
    st.pickInsideWorstMm = m_pickWorst * 1000.0f;
    st.pickFrames = m_pickFrames;
    st.grabGapCm = m_gestures.grabGap() >= 0.0f ? m_gestures.grabGap() * 100.0f : -1.0f;
    st.hangInsideCm = m_hangInsideWorst;
    st.hangOverReachCm = m_hangReachWorst;
    st.hangInsideClipCm = m_hangInsideBefore;
    st.hangOverReachClipCm = m_hangReachBefore;
    st.hangCatchFrames = std::max(m_hangCatchWorst, m_hangHolding ? 0 : m_hangCatchFrames);
    st.gait = m_gait.result();
    st.carryInsideMm = m_carryInsideWorst;
    st.carryFrames = m_carryFrames;
    st.carryInsideFrames = m_carryInsideFrames;
    return st;
}

namespace {
bool carryKneesEnvOn() { // KHY_CARRY_KNEES=0: off (the before of a before/after)
    static const bool on = [] {
        bool v = true;
        envSwitch("KHY_CARRY_KNEES", v);
        return v;
    }();
    return on;
}
} // namespace

void PlayerBody::logStats(const char* when) const {
    const Stats st = stats();
    khy::log::get("Player")->info("anim weight {} ({:.0f} s; inertia {}, foot lock {}, turn order {}, settle {}, fixes {}): {} plants, foot slide {:.2f} cm "
                                  "mean, {:.2f} cm worst; {} pose pops ({} made after the clip, {:.2f} a minute); pose {:.3f} ms a frame",
                                  when, st.seconds, m_weight.inertia ? "on" : "off", m_weight.footLock ? "on" : "off", m_weight.turnOrder ? "on" : "off",
                                  m_weight.settle ? "on" : "off", m_weight.fixes ? "on" : "off", st.slide.steps, st.slide.meanCm, st.slide.worstCm, st.pops, st.popsAdded, st.popsPerMinute, st.poseMs);
    // Task 122b: twitching, the standing foot, the hand in what it picks up.
    // tools/anim_weight/check_log.py reads these lines.
    khy::log::get("Player")->info("body limits {} (limits {}, stance push {}, stride match {}): twitch worst {:.2f} m/s, {:.1f} m/s^2 ({}, {}), "
                                  "{} of {} frames past the limits; stance slide {:.2f} cm mean, {:.2f} cm p95, {:.2f} cm worst over {} single steps "
                                  "({:.1f} cm/s); limits held a bone back in {} frames, worst lag {:.1f} degrees",
                                  when, m_weight.limits ? "on" : "off", m_weight.stancePush ? "on" : "off", m_weight.strideMatch ? "on" : "off", st.twitchSpeed,
                                  st.twitchAccel, st.twitchJoint.empty() ? "-" : st.twitchJoint, st.twitchWhen.empty() ? "-" : st.twitchWhen, st.twitchOver,
                                  st.twitchFrames, st.stance.meanCm, st.stance.p95Cm, st.stance.worstCm, st.stance.phases, st.stance.meanSpeedCmS,
                                  st.limitedFrames, st.limitWorstLagDeg);
    // G731: the foot slide by the part of the foot lock (taking hold, held, letting go, no hold) and the plants that slid
    // furthest, so a foot slide number points at one part of the lock (tools/anim_weight/check_log.py --phases).
    if (m_ik.footLockTrace().plants()) khy::log::get("Player")->info("foot lock phases {}: {}", when, m_ik.footLockTrace().report());
    // Task 122c: which joints go past the limits, and when (the worst four).
    if (m_twitch.valid() && st.twitchOver) {
        std::string joints;
        int listed = 0;
        for (const khy::TwitchMeter::Joint& j : m_twitch.report()) {
            if (j.overSpeed + j.overAccel == 0 || listed == 4) continue;
            joints += fmt::format("{}{} {}+{} frames (worst {:.1f} m/s^2 at {})", listed ? "; " : "", j.name, j.overSpeed, j.overAccel, j.worstAccel, j.worstContext);
            ++listed;
        }
        khy::log::get("Player")->info("twitch by joint {} (frames past the speed + acceleration limits): {}", when, joints);
    }
    if (st.pickFrames)
        khy::log::get("Player")->info("body limits {}: picking up {} frames, the hand's skin at most {:.1f} mm inside the thing's body, {:.1f} cm from the grip "
                                      "when it took it",
                                      when, st.pickFrames, st.pickInsideWorstMm, st.grabGapCm);
    if (st.hangFrames)
        khy::log::get("Player")->info("anim weight {}: hanging {} frames, a hand or forearm over 1 cm inside the ledge in {} of them, worst {:.1f} cm ({})", when,
                                      st.hangFrames, st.handInsideFrames, st.handInsideWorstCm,
                                      st.handInsideWorstPart.empty() ? "-" : st.handInsideWorstPart);
    if (fingerStats().frames) logFingerStats(when); // task 121c
    // Task 122c: the walk's shape and the hanging body (check_log.py reads these).
    khy::log::get("Player")->info("gait {} (stand tall {}, feet flush {}): {} walking frames, the pelvis {:.1f} cm lower than standing (worst {:.1f}), "
                                  "the standing knee {:.1f} degrees at mid-stance (most bent {:.1f}, {} frames), standing soles {:.1f} mm off the ground "
                                  "(p95 {:.1f}, {:.1f} mm in at worst, {} frames)",
                                  when, m_weight.standTall ? "on" : "off", m_weight.feetFlush ? "on" : "off", st.gait.frames, st.gait.pelvisLowCm,
                                  st.gait.pelvisLowWorstCm, st.gait.stanceKneeDeg, st.gait.stanceKneeMinDeg, st.gait.midStances, st.gait.soleGapMm,
                                  st.gait.soleGapP95Mm, st.gait.soleInsideWorstMm, st.gait.soleFrames);
    if (st.carryFrames)
        khy::log::get("Player")->info("carry clear {} ({}): carrying {} frames, the carried thing over 5 mm inside the body in {} of them, {:.1f} mm at worst; "
                                      "the carrying arm let past its speed limit to stay clear in {} frames",
                                      when, m_weight.carryClear ? "on" : "off", st.carryFrames, st.carryInsideFrames, st.carryInsideMm, m_carryGuardFrames);
    if (st.carryFrames || m_carryBoxFrames)
        khy::log::get("Player")->info("carry knees {} ({}): {} frames carrying on the ground; a knee turned back out of the carried piece in {} leg-frames, "
                                      "{:.1f} degrees at most; a STANDING knee in the piece (left alone: the carry pose) in {} leg-frames, {:.1f} degrees "
                                      "it would need at most (G409)",
                                      when, m_ik.settings().carryKnees.on && carryKneesEnvOn() ? "on" : "off (KHY_CARRY_KNEES=0 or the editor setting)",
                                      m_carryBoxFrames, m_carryKneeFrames, m_carryKneeMost, m_carryStandKneeFrames, m_carryStandKneeMost);
    if (m_crawlFrames)
        khy::log::get("Player")->info("crawl {}: {} frames on hands and knees, {} planted hand/knee phases, sliding {:.1f} cm a phase on average ({:.1f} worst); "
                                      "limbs at most {:.2f} m/s, {:.0f} m/s^2, {} frames past the twitch limits",
                                      when, m_crawlFrames, m_crawlPhases, m_crawlPhases ? m_crawlSlideSum * 100.0 / static_cast<double>(m_crawlPhases) : 0.0, m_crawlSlideWorst * 100.0f,
                                      m_crawlSpeedWorst, m_crawlAccelWorst, m_crawlFramesOver);
    if (st.hangFrames)
        khy::log::get("Player")->info("hang fit {} ({}): the body {:.1f} cm in the wall at worst ({:.1f} as the clip has it), a shoulder {:.1f} cm past "
                                      "the arm's reach ({:.1f}) while the hands hold; the hands on the edge {} frames after a hang starts at most",
                                      when, m_weight.hangFit ? "on" : "off", st.hangInsideCm, st.hangInsideClipCm, st.hangOverReachCm, st.hangOverReachClipCm,
                                      st.hangCatchFrames);
}

float PlayerBody::handsInsideLedge(const khy::Locomotion& loco, const khy::Pose& pose, std::string* part) const {
    // The block's corner: the top at the edge's height, the face where the
    // edge is, facing out along the obstacle's normal. Inside = under the
    // top and behind the face, by the smaller of the two (the way out).
    const glm::vec3 edge = loco.hangEdge();
    glm::vec3 out = loco.lastObstacle().normal;
    out.y = 0.0f;
    if (glm::length(out) < 1e-4f) return 0.0f;
    out = glm::normalize(out);
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
    float worst = 0.0f;
    for (const ArmPoint& a : m_armPoints) {
        const glm::vec3 p0 = glm::vec3(toWorld * model[static_cast<size_t>(a.bone)][3]);
        const glm::vec3 p1 = a.toward >= 0 ? glm::vec3(toWorld * model[static_cast<size_t>(a.toward)][3]) : p0;
        const glm::vec3 p = glm::mix(p0, p1, a.along);
        // Task 121c: the skin's depth in the block with its corner round
        // (khy::EdgeSolid): a point out past the corner and above the top
        // counts by its distance to the corner, not by the smaller of how
        // far it is under the top and behind the face (that counted a palm
        // resting over the lip, 12 mm from the corner, as 11 mm inside).
        khy::EdgeSolid solid;
        solid.corner = edge;
        solid.out = out;
        const float inside = a.radius - solid.distance(p);
        if (inside > worst) {
            worst = inside;
            if (part) *part = m_rig.bones[static_cast<size_t>(a.bone)].name + (a.toward >= 0 ? " to " + m_rig.bones[static_cast<size_t>(a.toward)].name : std::string());
        }
    }
    return worst;
}

bool PlayerBody::load(khy::ModelModule& models, const khy::Locomotion::Settings& speeds) {
    m_models = &models;
    const auto started = std::chrono::steady_clock::now();
    const char* base = khy::runtimeBasePath();
    const std::string exeDir = base ? base : "";
    const std::string dir = khy::findAssetFolder("assets/animations", { "KHY_ANIMATIONS_DIR" }, exeDir);
    const std::filesystem::path file = dir.empty() ? std::filesystem::path() : std::filesystem::path(dir) / "UAL1_Standard.fbx";
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec)) {
        khy::log::get("Player")->info("assets/animations/UAL1_Standard.fbx not found: the player is a block");
        return false;
    }

    // Volume 2's files: real climb, vault and wall-run clips, added by bone name after the mannequin's.
    // Each file is looked for on its own: the nearest assets/animations
    // (play/runtime/ or bin/runtime/) has only UAL1_Standard.fbx, UAL2 and
    // mixamo/ sit in khymera-engine/assets/animations above it (task 138).
    // A game's own copies come first (setOwnAnimations: KD keeps its paid clips outside git, the engine and its download ship
    // only the free edition's). Not in an exported game, which looks in its own folders anyway.
    const std::filesystem::path& own = ownAnimationsDir();
    std::string ual2 = !own.empty() && !khy::isolatedProject() && std::filesystem::exists(own / "UAL2.fbx", ec) ? (own / "UAL2.fbx").string()
                                                                                                         : khy::findAnimationFile("UAL2.fbx", exeDir);
    if (ual2.empty()) ual2 = khy::findPackFile("Universal Animation Library 2", "UAL2.fbx", exeDir);
    std::string ual2rm; // the one next to UAL2.fbx first: the two come as a pair
    if (!ual2.empty()) {
        const std::filesystem::path next = std::filesystem::path(ual2).parent_path() / "UAL2_RM.fbx";
        if (std::filesystem::exists(next, ec)) ual2rm = next.string();
    }
    if (ual2rm.empty()) ual2rm = khy::findAnimationFile("UAL2_RM.fbx", exeDir);
    // Without volume 2 itself, the 1 m climb of its free edition, cut out of it (tools/assets/fbx_keep_clips.py) and
    // shipped in the download beside the mannequin; the vault, the 2 m climb and wall runs then use stand-in poses.
    if (ual2.empty() && ual2rm.empty()) ual2rm = khy::findAnimationFile("UAL2_Starter_RM.fbx", exeDir);
    const bool haveUal2 = !(ual2.empty() && ual2rm.empty());

    // G400: the two files are parsed on their own threads while the mannequin loads here, and only the clips kept
    // are sampled (each file once: the game's extra clips come with the in-place ones). Both cut a cold start by about
    // a second with the paid UAL2 (33 of its clips kept). KHY_PLAYER_CLIP_LOAD=old: every clip, one file after the other.
    const bool oldLoad = [] {
        const char* v = khy::dev::env("KHY_PLAYER_CLIP_LOAD");
        return v && std::string(v) == "old";
    }();
    struct ClipFile {
        std::string path;
        std::vector<std::string> keep; // what the file is asked for (all of its clips the old way)
        khy::ModelData data;
        std::string error;
        double ms = 0.0;
    };
    std::vector<std::string> inPlaceKeep(std::begin(kUal2InPlaceClips), std::end(kUal2InPlaceClips));
    for (const std::string& k : m_extraClips.ual2) inPlaceKeep.push_back(k);
    ClipFile rootMotion{ ual2rm.empty() ? ual2 : ual2rm, { std::begin(kUal2RootMotionClips), std::end(kUal2RootMotionClips) }, {}, {}, 0.0 };
    ClipFile inPlace{ ual2.empty() ? ual2rm : ual2, inPlaceKeep, {}, {}, 0.0 };
    // One file for both (only the free edition's root-motion cut, or one of the pair missing): parsed once, for both lists.
    const bool oneFile = !oldLoad && inPlace.path == rootMotion.path;
    if (oneFile) {
        rootMotion.keep.insert(rootMotion.keep.end(), inPlace.keep.begin(), inPlace.keep.end());
        inPlace.path.clear();
    }
    const ClipFile& inPlaceSource = oneFile ? rootMotion : inPlace;
    auto parse = [oldLoad](ClipFile& f) {
        if (f.path.empty()) return;
        const auto t0 = std::chrono::steady_clock::now();
        try {
            khy::ModelLoadOptions o;
            o.allowNoMeshes = true;
            if (!oldLoad) o.clipsContaining = f.keep;
            f.data = khy::loadModel(f.path, o);
        } catch (const std::exception& e) {
            f.error = e.what();
        }
        f.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    khy::JobBatch clipFiles;
    if (haveUal2) {
        clipFiles.add(1, [&] { parse(rootMotion); });
        if (!inPlace.path.empty()) clipFiles.add(2, [&] { parse(inPlace); });
    }
    clipFiles.start(oldLoad ? 1 : 2);

    const auto mannequinStarted = std::chrono::steady_clock::now();
    m_model = models.load(file.string());
    const double mannequinMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - mannequinStarted).count();
    const khy::ModelData* data = m_model ? models.model(m_model) : nullptr;
    clipFiles.finish(); // (its jobs keep their own errors)
    if (!data || data->bones.empty() || data->animations.empty()) return false;
    m_rig.bones = data->bones;
    m_rig.animations = data->animations;

    // The clips of `from` whose name holds one of `keep` and that the rig hasn't got yet, added by bone name in the
    // file's order (as one load per list did before G400). An old-way load (every clip) is cut here the same way.
    auto addUal2 = [&](const ClipFile& from, const std::vector<std::string>& keep) {
        if (from.path.empty()) return size_t(0);
        if (!from.error.empty()) {
            khy::log::get("Player")->warn("{}: {}", from.path, from.error);
            return size_t(0);
        }
        khy::ModelData more;
        more.bones = from.data.bones;
        for (const khy::ModelAnimation& a : from.data.animations) {
            const bool wanted = std::any_of(keep.begin(), keep.end(), [&](const std::string& k) { return a.name.find(k) != std::string::npos; });
            const bool have = std::any_of(m_rig.animations.begin(), m_rig.animations.end(), [&](const khy::ModelAnimation& h) { return h.name == a.name; });
            if (wanted && !have) more.animations.push_back(a);
        }
        const size_t added = khy::appendClipsByBoneName(m_rig, more);
        khy::log::get("Player")->info("{}: {} clips", from.path, added);
        return added;
    };
    if (!haveUal2) {
        khy::assetwarn::report("ual2", std::string("UAL2.fbx not found: climbs and vaults use stand-in poses; ") + khy::assetwarn::kGetUal2);
    } else {
        if (ual2rm.empty())
            khy::log::get("Player")->warn("UAL2_RM.fbx not found next to {}: its in-place climbs have no rise to follow", ual2);
        addUal2(rootMotion, { std::begin(kUal2RootMotionClips), std::end(kUal2RootMotionClips) });
        addUal2(inPlaceSource, { std::begin(kUal2InPlaceClips), std::end(kUal2InPlaceClips) });
        if (!m_extraClips.ual2.empty()) addUal2(inPlaceSource, m_extraClips.ual2);
    }
    khy::log::get("Player")->info("clip files: mannequin {:.0f} ms here; volume 2 {:.0f} ms ({}) and {:.0f} ms ({}) {}, {:.0f} ms in all",
                                  mannequinMs, rootMotion.ms, rootMotion.path.empty() ? "-" : std::filesystem::path(rootMotion.path).filename().string(),
                                  inPlace.ms, oneFile ? "the same file, parsed once" : inPlace.path.empty() ? "-" : std::filesystem::path(inPlace.path).filename().string(),
                                  oldLoad ? "one after the other, every clip (KHY_PLAYER_CLIP_LOAD=old)" : "beside it, kept clips only",
                                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    if (m_extraClips.ual1Full) khy::appendMissingClips(m_rig, khy::findMannequinFiles(exeDir).ual1Full, "Player");
    loadHangClips(exeDir);
    // The vault on the other foot: GASP-style, the lead foot picks the clip.
    for (const khy::ModelAnimation& a : m_rig.animations)
        if (a.name.find("SafetyVault") != std::string::npos) {
            khy::ModelAnimation m = khy::mirrorAnimation(m_rig, a);
            m.name = "Vault_Mirrored";
            m_rig.animations.push_back(std::move(m));
            break;
        }

    // Task 175: every swing also from the other side (a left swing is the right one mirrored, and a
    // left-handed fighter plays them all mirrored): "<clip>_Mirrored".
    {
        const size_t count = m_rig.animations.size();
        for (size_t i = 0; i < count; ++i) {
            const std::string name = m_rig.animations[i].name;
            if (std::none_of(std::begin(kStrikeClips), std::end(kStrikeClips), [&](const char* k) { return name.find(k) != std::string::npos; })) continue;
            khy::ModelAnimation m = khy::mirrorAnimation(m_rig, m_rig.animations[i]);
            m.name = name + "_Mirrored";
            m_rig.animations.push_back(std::move(m));
        }
    }

    m_set = std::make_unique<khy::AnimationSet>(m_rig);
    // Before the player exists: these edit the clips.
    alignHangClips();
    if (const int pelvis = boneNamed(m_rig, "pelvis"); pelvis >= 0) {
        const int vault = m_set->find("SafetyVault");
        if (vault >= 0) {
            // Motion warping: the clip's own rise and fall and its windows
            // (hands land, hands leave, feet land), read before its travel
            // comes out; Locomotion bends that path onto each fence.
            khy::WarpTrack track = khy::bakeWarpTrack(*m_set, m_rig, vault, pelvis);
            if (khy::findVaultWindows(track, m_set.get(), &m_rig, vault, boneNamed(m_rig, "hand_l"), boneNamed(m_rig, "hand_r"))) {
                khy::log::get("Player")->info("vault warp: {} rises {:.2f} m, made for a {:.2f} m fence, hands land {:.2f} s, leave {:.2f} s, feet {:.2f} s",
                                              track.clip, track.peak(), track.obstacleHeight, track.windows[0].end, track.windows[1].end,
                                              track.windows[2].end);
                // KHY_VAULT_PIN=0: the clip's hands, as before task 46b (no planted hand pinned on the fence).
                if (const char* e = std::getenv("KHY_VAULT_PIN"); e && e[0] == '0') track.contacts.clear();
                m_vaultWarp = std::make_shared<const khy::WarpTrack>(std::move(track));
                khy::watch::addWarp(m_vaultWarp); // the editor's clip viewer shows it and moves its windows (task 46b)
            }
            // The clip's lead foot: the one in front as it takes off.
            const int footL = boneNamed(m_rig, "foot_l"), footR = boneNamed(m_rig, "foot_r");
            if (footL >= 0 && footR >= 0) {
                const glm::vec3 fwd = khy::modelForward(m_rig);
                const float l = glm::dot(m_set->boneTrack(m_rig, footL, vault, 2).front(), fwd);
                const float r = glm::dot(m_set->boneTrack(m_rig, footR, vault, 2).front(), fwd);
                m_vaultLead = l >= r ? 0 : 1;
            }
            m_set->removeTravel(m_rig, pelvis, vault); // the body carries it
        }
        if (const int mirror = m_set->find("Vault_Mirrored"); mirror >= 0) m_set->removeTravel(m_rig, pelvis, mirror);
    }
    bakeMantles();
    m_player = std::make_unique<khy::AnimPlayer>(*m_set);
    m_action = nullptr; // playAction (G185): its state went with the old player
    m_actionName.clear();
    khy::AnimPlayer& p = *m_player;

    // One number, the speed, blends standing, walking, jogging and
    // sprinting (Locomotion's speeds, so the feet never slide); the mixer
    // keeps its phase when the weights move (no catching-up feet). `speeds`: the game's own (load's argument; Chaos
    // Buddies runs 5 and sprints 8, Kees 12 Dec, so the jog and sprint clips' strides fit the ground they cover).
    // Task 122b: how fast each clip's own stride carries the body (measured,
    // khy::clipStrideSpeed). UAL's walk covers 0.98 m/s and its jog 5.9: the
    // controller's 1.6 and 3.6 dragged the standing foot 60 % of the way
    // after the body walking (and pushed it ahead jogging). The mixer keeps
    // the controller's speeds (they pick the pose: a walk at a walk), and
    // plays faster or slower so the stride covers the ground (animate()).
    const float walkAt = speeds.walkSpeed, jogAt = speeds.runSpeed, sprintAt = speeds.sprintSpeed;
    {
        bool all = true, match = true;
        envSwitch("KHY_ANIM_WEIGHT", all);
        match = all;
        envSwitch("KHY_STRIDE_MATCH", match);
        m_weight.strideMatch = match;
        const float w = khy::clipStrideSpeed(m_rig, *m_set, m_set->find("Walk_Loop"));
        const float j = khy::clipStrideSpeed(m_rig, *m_set, m_set->find("Jog_Fwd_Loop"));
        const float r = khy::clipStrideSpeed(m_rig, *m_set, m_set->find("Sprint_Loop"));
        m_strideOk = w > 0.3f && j > 0.3f && r > 0.3f;
        m_stride[1] = w;
        m_stride[2] = j;
        m_stride[3] = r;
        m_strideAt[1] = walkAt;
        m_strideAt[2] = jogAt;
        m_strideAt[3] = sprintAt;
        khy::log::get("Player")->info("stride match {}: the walk's stride covers {:.2f} m/s, the jog's {:.2f}, the sprint's {:.2f} (played at {:.1f} / {:.1f} / {:.1f})",
                                      match && m_strideOk ? "on" : "off", w, j, r, walkAt, jogAt, sprintAt);
    }
    m_move = p.linearMixer("move", { { "Idle_Loop", 0.0f },
                                     { "Walk_Loop", walkAt },
                                     { "Jog_Fwd_Loop", jogAt },
                                     { "Sprint_Loop", sprintAt } });
    // Footwork facing one way and stepping another (setStrafe): each walk at the controller's walk speed, played as
    // fast as its own stride needs to cover the ground (animate()); the side and back jogs where the rig has them.
    if (p.findClip("Walk_L_Loop") >= 0 && p.findClip("Walk_R_Loop") >= 0 && p.findClip("Walk_Bwd_Loop") >= 0) {
        std::vector<khy::AnimPlayer::Child2D> pts = { { "Idle_Loop", { 0.0f, 0.0f } },        { "Walk_Loop", { 0.0f, walkAt } },
                                                      { "Walk_Bwd_Loop", { 0.0f, -walkAt } }, { "Walk_L_Loop", { -walkAt, 0.0f } },
                                                      { "Walk_R_Loop", { walkAt, 0.0f } } };
        const char* const walks[4] = { "Walk_Loop", "Walk_Bwd_Loop", "Walk_L_Loop", "Walk_R_Loop" };
        for (int k = 0; k < 4; ++k) {
            const float st = khy::clipStrideSpeed(m_rig, *m_set, m_set->find(walks[k]));
            m_strafeStride[k] = st > 0.3f ? st : (m_stride[1] > 0.3f ? m_stride[1] : walkAt); // (a side step's feet may not go "back")
        }
        if (p.findClip("Jog_Fwd_Loop") >= 0 && p.findClip("Jog_Bwd_Loop") >= 0 && p.findClip("Jog_Left_Loop") >= 0 && p.findClip("Jog_Right_Loop") >= 0) {
            m_strafeJogAt = jogAt;
            for (auto& [clip, at] : { std::pair<const char*, glm::vec2>{ "Jog_Fwd_Loop", { 0.0f, jogAt } }, { "Jog_Bwd_Loop", { 0.0f, -jogAt } },
                                      { "Jog_Left_Loop", { -jogAt, 0.0f } }, { "Jog_Right_Loop", { jogAt, 0.0f } } })
                pts.push_back({ clip, at });
        }
        m_strafeMove = p.mixer2D("strafe", pts, true);
        khy::log::get("Player")->info("strafe footwork: walks' strides forward {:.2f}, back {:.2f}, left {:.2f}, right {:.2f} m/s{}", m_strafeStride[0],
                                      m_strafeStride[1], m_strafeStride[2], m_strafeStride[3], m_strafeJogAt > 0.0f ? ", with side and back jogs" : "");
    }
    // Task 122d: the crouch walk for low spaces (and, made over from it, the crawl: PlayerCrawl.h).
    m_crouchAt = speeds.crouchSpeed;
    if (p.findClip("Crouch_Fwd_Loop") >= 0) {
        m_crouchStride = khy::clipStrideSpeed(m_rig, *m_set, m_set->find("Crouch_Fwd_Loop"));
        m_crouchMove = p.linearMixer("crouch", { { "Crouch_Idle_Loop", 0.0f }, { "Crouch_Fwd_Loop", m_crouchAt } });
        khy::log::get("Player")->info("crouch: the crouch walk's stride covers {:.2f} m/s (played at {:.1f})", m_crouchStride, m_crouchAt);
    }
    // The charged jump from clips (Kees 2026-12-09, CB: "when you hold A, he goes down more and more ... at maximum charge he's
    // almost at maximum depth, and then he jumps up higher"): a standing hold blends the idle into the crouch idle by its load.
    if (p.findClip("Idle_Loop") >= 0 && p.findClip("Crouch_Idle_Loop") >= 0)
        m_jumpCharge = p.linearMixer("jumpcharge", { { "Idle_Loop", 0.0f }, { "Crouch_Idle_Loop", 1.0f } });
    // Task 122c: how high the idle stands (its pelvis, averaged over the loop: what the walk is measured
    // against) and how high straight legs stand (the rest pose: as tall as the walk may go).
    if (const int pelvis = boneNamed(m_rig, "pelvis"); pelvis >= 0) m_restPelvisY = khy::computeRestPose(m_rig)[static_cast<size_t>(pelvis)][3].y;
    // The standing pose the arms keep while a piece is carried in both hands (the idle's first frame, else the rest pose).
    if (const int idle = m_set->find("Idle_Loop"); idle >= 0) m_set->sample(idle, 0.0f, true, m_standPose);
    else m_standPose = m_set->restPose();
    if (const int idle = p.findClip("Idle_Loop"), pelvis = boneNamed(m_rig, "pelvis"); idle >= 0 && pelvis >= 0) {
        const std::vector<glm::vec3> track = m_set->boneTrack(m_rig, pelvis, idle, 31);
        float sum = 0.0f;
        for (const glm::vec3& v : track) sum += v.y;
        m_idlePelvisY = track.empty() ? 0.0f : sum / static_cast<float>(track.size());
    }
    m_jump = clip("Jump_Start", false);
    m_fall = clip("Jump_Loop", true);
    m_land = clip("Jump_Land", false);
    // Task 122e: at 2x the take-off turned the calves 25-30 degrees a frame (the clip's own
    // motion, 72 in the first frame): 1.4x, from 30 % in (playJump).
    if (m_jump) m_jump->speed = kJumpSpeed;
    if (m_land) m_land->speed = 1.8f;
    // Stand-ins without UAL2: the tucked jump for vaults, the take-off reach for climbs.
    m_vaultStandIn = p.clipState(p.findClip("Jump_Loop"), "vault_standin");
    m_climbStandIn = p.clipState(p.findClip("Jump_Start"), "climb_standin");
    m_vault = clip("SafetyVault", false);
    m_vaultMirror = clip("Vault_Mirrored", false);
    m_wallRunL = clip("WallRun_L_Loop", true);
    // The slide from clips (Kees 9 Dec 19:33 "there's no slide animation"; BUILD: UAL2.fbx has Slide_Start 0.83 s,
    // Slide_Loop 2.00 s, Slide_Exit 0.50 s): Start into the Loop while it slides, Exit as it ends. Without them the
    // slide poses on the crouch clips (slidePose).
    for (const char* n : { "Slide_Loop", "Slide", "Running_Slide" })
        if (!m_slideClip) m_slideClip = clip(n, true);
    m_slideStart = clip("Slide_Start", false);
    m_slideExit = clip("Slide_Exit", false);
    if (!m_slideClip && m_slideStart) { m_slideClip = m_slideStart; m_slideStart = nullptr; }
    m_wallRunR = clip("WallRun_R_Loop", true);
    for (int t = 0; t < khy::kMantleTypes; ++t) {
        const std::string& name = m_mantles->get(static_cast<khy::MantleType>(t)).clip;
        const int c = m_realMantle[t] ? p.findClip(name) : -1;
        m_mantleState[t] = c >= 0 ? p.clipState(c, std::string("mantle_") + khy::mantleTypeName(static_cast<khy::MantleType>(t))) : nullptr;
    }
    for (int k = 0; k < 2; ++k) {
        const std::string kind = k == 0 ? "mx_braced_" : "mx_free_";
        HangStates& h = m_hang[k];
        h.idle = clip((kind + "idle").c_str(), true);
        h.shimmyL = clip((kind + "shimmy_l").c_str(), true);
        h.shimmyR = clip((kind + "shimmy_r").c_str(), true);
        h.grab = clip((kind + "grab").c_str(), false);
        h.drop = clip((kind + "drop").c_str(), false);
        h.hopL = clip((kind + "hop_l").c_str(), false);
        h.hopR = clip((kind + "hop_r").c_str(), false);
        h.hopUp = clip((kind + "hop_up").c_str(), false);
        m_hangClips = m_hangClips || h.idle;
    }
    // A missing kind plays the other one.
    for (int k = 0; k < 2; ++k) {
        HangStates& h = m_hang[k];
        const HangStates& o = m_hang[1 - k];
        for (auto [mine, theirs] : { std::pair{ &h.idle, o.idle }, { &h.shimmyL, o.shimmyL }, { &h.shimmyR, o.shimmyR }, { &h.grab, o.grab },
                                     { &h.drop, o.drop }, { &h.hopL, o.hopL }, { &h.hopR, o.hopR }, { &h.hopUp, o.hopUp } })
            if (!*mine) *mine = theirs;
    }
    // Clips posed from Locomotion's progress don't run on their own.
    for (khy::AnimState* s : { m_vaultStandIn, m_climbStandIn, m_vault, m_vaultMirror, m_mantleState[0], m_mantleState[1], m_mantleState[2], m_mantleState[3],
                               m_hang[0].hopL, m_hang[0].hopR, m_hang[0].hopUp, m_hang[1].hopL, m_hang[1].hopR, m_hang[1].hopUp })
        if (s) s->speed = 0.0f;
    if (m_move) {
        khy::AnimPlay now;
        now.fade = 0.0f;
        p.play(*m_move, now);
    }
    // Task 175: the arms' layer for swings, from the spine up, so the legs keep their footwork.
    p.layer(1).mask = khy::boneMask(m_rig, { "spine_01" });
    p.layer(1).setWeight(0.0f);
    // The same layer for tools in the hands (setUpper, playOnce): guns low or aimed (Pistol_Aim_*
    // blended by the camera's pitch), a shot's kick, a throw, a press.
    m_upperMask = p.layer(1).mask;
    m_gunLow = clip("Pistol_Idle_Loop", true);
    m_gunAim = p.linearMixer("gun_aim", { { "Pistol_Aim_Down", -45.0f }, { "Pistol_Aim_Neutral", 0.0f }, { "Pistol_Aim_Up", 45.0f } });
    m_shoot = clip("Pistol_Shoot", false);
    m_throw = p.findClip("OverhandThrow") >= 0 ? clip("OverhandThrow", false) : clip("Spell_Simple_Shoot", false);
    m_place = clip("Interact", false);
    m_reload = clip("Pistol_Reload", false); // Kees 9 Dec 20:21
    if (m_shoot) m_shoot->speed = 1.6f;
    if (m_throw) m_throw->speed = 1.4f;
    if (m_place) m_place->speed = 1.5f;
    for (int i = 0; i < 3; ++i) m_spine[i] = boneNamed(m_rig, ("spine_0" + std::to_string(i + 1)).c_str());
    for (int side = 0; side < 2; ++side) {
        const std::string s = side == 0 ? "_l" : "_r";
        m_toolShoulder[side] = boneNamed(m_rig, ("upperarm" + s).c_str());
        m_toolElbow[side] = boneNamed(m_rig, ("lowerarm" + s).c_str());
        m_toolWrist[side] = boneNamed(m_rig, ("hand" + s).c_str());
    }

    m_ik = khy::CharacterIk(m_rig, data);
    // Weight (task 121): on unless the environment says otherwise.
    {
        Weight w;
        bool all = true;
        envSwitch("KHY_ANIM_WEIGHT", all);
        w.inertia = w.footLock = w.turnOrder = w.settle = w.fixes = all;
        envSwitch("KHY_ANIM_FIXES", w.fixes);
        envSwitch("KHY_INERTIA", w.inertia);
        envSwitch("KHY_FOOT_LOCK", w.footLock);
        envSwitch("KHY_TURN_ORDER", w.turnOrder);
        envSwitch("KHY_SETTLE", w.settle);
        w.limits = w.stancePush = all;
        w.strideMatch = m_weight.strideMatch; // decided with the mixer, above
        envSwitch("KHY_BODY_LIMITS", w.limits);
        envSwitch("KHY_STANCE_PUSH", w.stancePush);
        w.standTall = w.feetFlush = all;
        envSwitch("KHY_STAND_TALL", w.standTall);
        w.hangFit = all;
        envSwitch("KHY_HANG_FIT", w.hangFit);
        w.carryClear = all;
        envSwitch("KHY_CARRY_CLEAR", w.carryClear);
        envSwitch("KHY_FEET_FLUSH", w.feetFlush);
        w.strideWarp = all;
        envSwitch("KHY_STRIDE_WARP", w.strideWarp);
        envSwitch("KHY_STRIDE_NATURAL", w.naturalPace);
        if (const char* e = std::getenv("KHY_RUN_RATE_MIN")) { // the run's least play rate (Weight::runRateMin), A/B on the PC
            const float x = std::strtof(e, nullptr);
            if (std::isfinite(x) && x > 0.0f) w.runRateMin = x;
        }
        w.stepPlan = all;
        envSwitch("KHY_STEP_PLAN", w.stepPlan);
        w.riserEase = w.groundSettle = w.stairBody = all;
        envSwitch("KHY_STAIR_BODY", w.stairBody);
        envSwitch("KHY_RUBBLE_GLIDE", w.rubbleGlide); // off unless asked (Weight::rubbleGlide)
        w.stairGait = all;
        envSwitch("KHY_STAIR_GAIT", w.stairGait);
        envSwitch("KHY_RISER_EASE", w.riserEase);
        envSwitch("KHY_GROUND_SETTLE", w.groundSettle);
        m_limiter = khy::PoseRateLimiter(m_rig);
        m_twitch = khy::TwitchMeter(m_rig);
        m_gait = khy::GaitMeter(m_rig, m_idlePelvisY);
        m_handBone[0] = boneNamed(m_rig, "hand_l");
        m_handBone[1] = boneNamed(m_rig, "hand_r");
        {
            const std::vector<glm::mat4> rest = khy::computeRestPose(m_rig);
            for (int i = 0; i < 2; ++i) {
                const int up = boneNamed(m_rig, i == 0 ? "upperarm_l" : "upperarm_r"), lo = boneNamed(m_rig, i == 0 ? "lowerarm_l" : "lowerarm_r"),
                          hd = boneNamed(m_rig, i == 0 ? "hand_l" : "hand_r");
                if (up >= 0 && lo >= 0 && hd >= 0)
                    m_armLength[i] = glm::length(glm::vec3(rest[size_t(lo)][3] - rest[size_t(up)][3])) + glm::length(glm::vec3(rest[size_t(hd)][3] - rest[size_t(lo)][3]));
            }
        }
        for (int i = 0; i < 2; ++i) {
            m_ballBone[i] = boneNamed(m_rig, i == 0 ? "ball_l" : "ball_r");
            if (m_ballBone[i] < 0) m_ballBone[i] = boneNamed(m_rig, i == 0 ? "foot_l" : "foot_r");
        }
        {
            const std::vector<glm::mat4> rest = khy::computeRestPose(m_rig);
            for (int i = 0; i < 2; ++i)
                if (m_ballBone[i] >= 0) m_ballRestY[i] = rest[static_cast<size_t>(m_ballBone[i])][3].y;
        }
        setWeight(w);
        envSwitch("KHY_ANIM_STATS", m_statsOn);
        envSwitch("KHY_POSE_POPS", m_popLog);
        {
            bool verify = false;
            envSwitch("KHY_VERIFY_MOTION", verify);
            if (verify) verifyMotion(true);
        }
        m_ik.settings().measure = m_statsOn;
        // The arm points the ledge check looks at: along each forearm, the
        // wrist, the palm and the fingers, with the skin's rough radius there.
        for (const char* sfx : { "_l", "_r" }) {
            const std::string x = sfx;
            const int lower = boneNamed(m_rig, ("lowerarm" + x).c_str()), hand = boneNamed(m_rig, ("hand" + x).c_str());
            const int middle = boneNamed(m_rig, ("middle_01" + x).c_str()), middleTip = boneNamed(m_rig, ("middle_03" + x).c_str());
            const int index = boneNamed(m_rig, ("index_01" + x).c_str()), pinky = boneNamed(m_rig, ("pinky_01" + x).c_str());
            if (lower >= 0 && hand >= 0)
                for (float along : { 0.4f, 0.7f, 1.0f }) m_armPoints.push_back({ lower, hand, along, along < 1.0f ? 0.035f : 0.028f });
            if (hand >= 0 && middle >= 0) m_armPoints.push_back({ hand, middle, 0.6f, 0.02f }); // the palm's middle
            for (int b : { middle, index, pinky, middleTip })
                if (b >= 0) m_armPoints.push_back({ b, -1, 0.0f, 0.011f });
        }
    }
    m_gestures = Gestures(m_rig);
    m_crawl = Crawl(m_rig);
    m_gaze = khy::Gaze(m_rig);
    m_gazeOn = true; // KHY_GAZE=0: the old head turn (Gestures' LookAt), to compare (task 122d)
    envSwitch("KHY_GAZE", m_gazeOn);
    m_gestures.settings().headLayer = !m_gazeOn || !m_gaze.valid();
    {
        bool crawl = true; // KHY_CRAWL=0: crouch only under low roofs, to compare (task 122d)
        envSwitch("KHY_CRAWL", crawl);
        m_crawl.settings().on = crawl;
    }
    m_held->equip = khy::Equipment(*data); // the palms, measured on the mannequin's skin (hold())
    m_holdRig = khy::HoldClimbRig::build(m_rig, m_set->restPose(), *data); // climbHolds()
    const glm::vec3 fwd = khy::modelForward(m_rig);
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
    m_instance = models.spawn(m_model);
    // The editor's Animation panel lists it as "Player"; with the set and rig
    // the project's clip edits apply to it and the clip viewer can show its clips.
    m_watch.watch("Player", *m_player, m_instance, m_set.get(), &m_rig);
    // Its "Check motion" switch there (the motion verifier, verifyMotion).
    khy::watch::setMotionCheck(*m_player, { [this] { return m_verify != nullptr; }, [this](bool on) { verifyMotion(on); },
                                            [this] { return motionReport(false); } });
    return true;
}

int PlayerBody::leadFoot(const khy::Pose& pose) const {
    const int foot[2] = { boneNamed(m_rig, "foot_l"), boneNamed(m_rig, "foot_r") };
    if (foot[0] < 0 || foot[1] < 0 || pose.size() < m_rig.bones.size()) return -1;
    const glm::vec3 fwd = khy::modelForward(m_rig);
    float ahead[2];
    for (int i = 0; i < 2; ++i) {
        glm::mat4 m(1.0f);
        std::vector<int> chain;
        for (int b = foot[i]; b >= 0; b = m_rig.bones[static_cast<size_t>(b)].parent) chain.push_back(b);
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            const khy::BoneTRS& k = pose[static_cast<size_t>(*it)];
            m = m * glm::translate(glm::mat4(1.0f), k.t) * glm::mat4_cast(k.r) * glm::scale(glm::mat4(1.0f), k.s);
        }
        ahead[i] = glm::dot(glm::vec3(m[3]), fwd);
    }
    return ahead[0] >= ahead[1] ? 0 : 1;
}

bool PlayerBody::strike(const std::string& name, float rate, bool mirror, float fade, float hitAt, const std::vector<std::string>& mask) {
    if (!m_player || name.empty()) return false;
    const int c = m_player->findClip(mirror ? name + "_Mirrored" : name);
    if (c < 0) return false;
    khy::AnimState* s = m_player->clipState(c);
    if (!s) return false;
    // the release of a wind-up: the held clip plays on from where the charge left it, the chest turns back
    if (m_windClip == c && m_strike == s) {
        m_windClip = -1;
        m_twistWant = 0.0f;
        m_armBackWant = 0.0f;
        s->speed = std::clamp(rate, 0.1f, 4.0f);
        // the swing out: the arm goes all the way out in front, straight, reaching the hit when the clip's hand is
        // fastest (Kees 2026-11-28: "to give the slap more range you extend the arm entirely")
        const int handBone = boneNamed(m_rig, m_windLeft ? "hand_l" : "hand_r");
        const float hit = m_set ? khy::boneStrikeAt(*m_set, m_rig, handBone, c, boneNamed(m_rig, "pelvis")) : -1.0f;
        m_reachOutHitS = std::max(0.08f, ((hit > s->time() ? hit : s->time() + 0.25f) - s->time()) / s->speed);
        m_reachOutT = 0.0f;
        return true;
    }
    m_windClip = -1;
    m_twistWant = 0.0f;
    m_armBackWant = 0.0f;
    m_reachOutT = -1.0f; // a new swing: no swing out of an old wind-up
    khy::BoneMask bones = khy::boneMask(m_rig, mask.empty() ? std::vector<std::string>{ "spine_01" } : mask);
    if (std::none_of(bones.begin(), bones.end(), [](float w) { return w > 0.0f; })) return false;
    m_player->layer(1).mask = std::move(bones);
    s->loop = false;
    khy::AnimPlay how;
    how.layer = 1;
    how.fade = std::max(0.0f, fade);
    how.mode = khy::FadeMode::FromStart;
    // Task 175b: hitAt (combat's windup + half its active time) puts the clip's fastest moment of the
    // weapon hand there, so the blade is in the target while combat tests it (khy::boneStrikeAt).
    if (hitAt > 0.0f && m_set) {
        const int handBone = boneNamed(m_rig, m_holdSide == 0 ? "hand_l" : "hand_r");
        rate = khy::rateToReachAt(khy::boneStrikeAt(*m_set, m_rig, handBone, c, boneNamed(m_rig, "pelvis")), hitAt, rate);
    }
    how.speed = std::clamp(rate, 0.1f, 4.0f);
    m_strikeHitAt = hitAt;
    m_strikeRate = std::clamp(rate, 0.1f, 4.0f);
    how.inertialize = false;
    m_player->play(*s, how);
    m_player->layer(1).fadeTo(1.0f, std::max(0.02f, fade));
    m_strike = s;
    return true;
}

void PlayerBody::holdWindUp(bool hold, float windBack, float extraWind, float extraTwist) {
    m_windHold = hold;
    if (!hold) return;
    m_windBack = std::clamp(windBack, 0.0f, 1.0f);
    if (m_twoHand.active()) {
        if (m_windBaseDegrees < 0.0f) {
            m_windBaseDegrees = m_twoHand.windupDegrees;
            m_windBaseTwist = m_twoHand.windupTwist;
        }
        m_twoHand.windupDegrees = m_windBaseDegrees * (1.0f + std::max(0.0f, extraWind) * m_windBack);
        m_twoHand.windupTwist = m_windBaseTwist * (1.0f + std::max(0.0f, extraTwist) * m_windBack);
    }
}

bool PlayerBody::windup(const std::string& name, float windBack, float twistDeg, bool mirror, const std::vector<std::string>& mask) {
    if (!m_player || name.empty()) return false;
    const int c = m_player->findClip(mirror ? name + "_Mirrored" : name);
    if (c < 0) return false;
    if (m_windClip != c || !m_strike) {
        if (!strike(name, 1.0f, mirror, 0.12f, 0.0f, mask)) return false;
        m_windClip = c;
            const int handBone = boneNamed(m_rig, mirror ? "hand_l" : "hand_r");
        // the wind-up: from the clip's start to where that hand is furthest back before the hit
        m_windHitS = m_set ? khy::boneWindUpAt(*m_set, m_rig, handBone, c, boneNamed(m_rig, "pelvis")) : 0.0f;
        if (!(m_windHitS >= 0.0f)) m_windHitS = 0.0f;
        khy::log::get("Player")->info("wind-up: {} winds back to {:.2f} s of {:.2f} s", name, m_windHitS, m_strike->length());
    }
    const float w = std::clamp(windBack, 0.0f, 1.0f);
    m_strike->speed = 0.0f;
    m_strike->setTime(w * m_windHitS);
    // the hand goes back, so that shoulder turns back: the right hand turns the chest right (- about up)
    m_twistWant = glm::radians(std::clamp(twistDeg, -90.0f, 90.0f)) * w * (mirror ? 1.0f : -1.0f);
    // the arm is drawn back by hand (twistPose), straightening as the charge grows (Kees 2026-11-28: "the arm at full
    // strength ... extend the arm entirely with the hand open"); the hand opens for the whole slap
    m_armBackWant = w;
    m_openWant = 1.0f;
    m_windLeft = mirror;
    return true;
}

// The wind-up's chest turn (windup()): the spine turns about the body's up, half low, half high, eased. A clip with
// no wind-up of its own also has the striking arm drawn back: the upper arm out and behind the shoulder, the elbow
// bent and the hand up beside the head (a slap's or a hook's wind-up).
void PlayerBody::twistPose(khy::Pose& pose, const glm::vec3& facing, float dt) {
    constexpr float kEase = 14.0f; // 1/s
    m_twistNow += (m_twistWant - m_twistNow) * std::min(1.0f, kEase * dt);
    m_armBackNow += (m_armBackWant - m_armBackNow) * std::min(1.0f, kEase * dt);
    if (!m_strike && m_reachOutT < 0.0f) m_openWant = 0.0f; // the swing is over: the hand goes back to the clip's
    // the swing out after a wind-up: up to the arm straight out in front at the hit, held a moment, then let go
    float reachOut = 0.0f;
    if (m_reachOutT >= 0.0f) {
        m_reachOutT += dt;
        constexpr float kHold = 0.12f, kBack = 0.25f;
        const float t = m_reachOutT, hit = m_reachOutHitS;
        if (t < hit) reachOut = glm::smoothstep(0.0f, 1.0f, t / hit);
        else if (t < hit + kHold) reachOut = 1.0f;
        else if (t < hit + kHold + kBack) reachOut = 1.0f - glm::smoothstep(0.0f, 1.0f, (t - hit - kHold) / kBack);
        else m_reachOutT = -1.0f;
    }
    m_openNow += (m_openWant - m_openNow) * std::min(1.0f, kEase * dt);
    if ((std::abs(m_twistNow) < 1e-3f && m_armBackNow < 1e-3f && m_openNow < 1e-3f && reachOut < 1e-3f) || pose.size() != m_rig.bones.size())
        return;
    // the open hand: that side's fingers to their rest (the mannequin's rest hand is open and flat)
    if (m_openNow > 1e-3f) {
        static const char* const kFingers[] = { "thumb_01", "thumb_02", "thumb_03", "index_01", "index_02", "index_03", "middle_01", "middle_02",
                                                "middle_03", "ring_01", "ring_02", "ring_03", "pinky_01", "pinky_02", "pinky_03" };
        for (const char* f : kFingers) {
            const int b = boneNamed(m_rig, (std::string(f) + (m_windLeft ? "_l" : "_r")).c_str());
            if (b < 0) continue;
            const glm::mat3 r(m_rig.bones[size_t(b)].localRest);
            const glm::quat rest = glm::quat_cast(glm::mat3(glm::normalize(r[0]), glm::normalize(r[1]), glm::normalize(r[2])));
            pose[size_t(b)].r = glm::normalize(glm::slerp(pose[size_t(b)].r, rest, m_openNow));
        }
    }
    const glm::mat3 toModel = glm::inverse(glm::mat3(m_models->transform(m_instance)));
    const glm::vec3 up = glm::normalize(toModel * glm::vec3(0.0f, 1.0f, 0.0f));
    if (m_armBackNow > 1e-3f && glm::length(glm::vec2(facing.x, facing.z)) > 1e-3f) {
        const glm::vec3 fwd = glm::normalize(toModel * glm::vec3(facing.x, 0.0f, facing.z));
        const glm::vec3 out = m_windLeft ? glm::normalize(glm::cross(up, fwd)) : glm::normalize(glm::cross(fwd, up));
        const int upper = boneNamed(m_rig, m_windLeft ? "upperarm_l" : "upperarm_r");
        const int lower = boneNamed(m_rig, m_windLeft ? "lowerarm_l" : "lowerarm_r");
        const int hand = boneNamed(m_rig, m_windLeft ? "hand_l" : "hand_r");
        if (upper >= 0 && lower >= 0 && hand >= 0) {
            // the upper arm out and back at about shoulder height; the elbow bent at a small charge (the hand up by the
            // head) and the arm straight out behind at a full one, for the longest swing
            const glm::vec3 upperDir = glm::normalize(out * 0.75f - fwd * 0.6f + up * 0.15f);
            const float straight = glm::smoothstep(0.35f, 0.9f, m_armBackNow);
            const glm::vec3 bent = glm::normalize(up * 0.8f + fwd * 0.35f - out * 0.1f);
            aimBone(pose, upper, lower, upperDir, m_armBackNow);
            aimBone(pose, lower, hand, glm::normalize(bent + (upperDir - bent) * straight), m_armBackNow);
        }
    }
    if (reachOut > 1e-3f && glm::length(glm::vec2(facing.x, facing.z)) > 1e-3f) {
        const glm::vec3 fwd = glm::normalize(toModel * glm::vec3(facing.x, 0.0f, facing.z));
        const glm::vec3 out = m_windLeft ? glm::normalize(glm::cross(up, fwd)) : glm::normalize(glm::cross(fwd, up));
        const int upper = boneNamed(m_rig, m_windLeft ? "upperarm_l" : "upperarm_r");
        const int lower = boneNamed(m_rig, m_windLeft ? "lowerarm_l" : "lowerarm_r");
        const int hand = boneNamed(m_rig, m_windLeft ? "hand_l" : "hand_r");
        if (upper >= 0 && lower >= 0 && hand >= 0) {
            // straight out in front at shoulder height, a little across toward the middle
            const glm::vec3 dir = glm::normalize(fwd - out * 0.12f + up * 0.05f);
            aimBone(pose, upper, lower, dir, reachOut);
            aimBone(pose, lower, hand, dir, reachOut);
        }
    }
    if (std::abs(m_twistNow) < 1e-3f) return;
    const std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
    const int bones[] = { boneNamed(m_rig, "spine_01"), boneNamed(m_rig, "spine_03") };
    for (const int bone : bones) {
        if (bone < 0) continue;
        const int parent = m_rig.bones[size_t(bone)].parent;
        glm::quat pr(1.0f, 0.0f, 0.0f, 0.0f);
        if (parent >= 0) {
            const glm::mat3 m(world[size_t(parent)]);
            pr = glm::quat_cast(glm::mat3(glm::normalize(m[0]), glm::normalize(m[1]), glm::normalize(m[2])));
        }
        // a turn about up leaves up where it is, so the parent's frame from before the first turn still holds
        const glm::quat turn = glm::angleAxis(m_twistNow * 0.5f, up);
        pose[size_t(bone)].r = glm::normalize(glm::inverse(pr) * turn * pr * pose[size_t(bone)].r);
    }
}

void PlayerBody::endStrike(float fade) {
    m_windClip = -1;
    m_twistWant = 0.0f;
    m_armBackWant = 0.0f;
    if (!m_player) return;
    m_player->layer(1).fadeTo(0.0f, std::max(0.02f, fade));
    m_strike = nullptr;
    m_armsTarget = -1.0f; // arms() takes them back
}

void PlayerBody::setUpper(Upper upper, float pitchDegrees) {
    m_pitch = pitchDegrees;
    if (m_gunAim) m_gunAim->setParameter(std::clamp(pitchDegrees, -45.0f, 45.0f));
    m_upper = upper;
    m_armsUsed = m_armsUsed || upper != Upper::None;
}

void PlayerBody::playOnce(Once what) {
    khy::AnimState* s = what == Once::Shoot ? m_shoot : what == Once::Throw ? m_throw : what == Once::Reload ? m_reload : m_place;
    if (!m_player || !s) return;
    m_strike = nullptr;
    m_player->layer(1).mask = m_upperMask;
    khy::AnimPlay how;
    how.layer = 1;
    how.fade = what == Once::Shoot ? 0.04f : 0.1f;
    how.startTime = 0.0f;
    m_player->play(*s, how);
    m_player->layer(1).fadeTo(1.0f, 0.06f);
    m_once = s;
    m_armsUsed = true;
}

// G185: the whole-body moves (playAction) play on a layer of their own over the base (0) and the arms (1), every bone.
// Layer 2 is left free; AnimSync sends layers 0..3, but an action's state ("action:" + its clip) is not in syncNames(),
// so a remote copy does not get it from captureAnim (a game sends its own move, as Goblin Horde's Net.cpp does).
static constexpr int kActionLayer = 3;

bool PlayerBody::playAction(const std::vector<std::string>& names, float fade, float seconds, bool loop, bool hold, float fadeOut) {
    if (!m_player) return false;
    int clip = -1;
    std::string found;
    for (const std::string& n : names)
        if (!n.empty() && (clip = m_player->findClip(n)) >= 0) {
            found = n;
            break;
        }
    if (clip < 0) return false;
    khy::AnimState* s = m_player->clipState(clip, "action:" + found);
    if (!s) return false;
    khy::AnimLayer& layer = m_player->layer(kActionLayer);
    layer.mask.clear(); // every bone
    fade = std::max(0.0f, fade);
    // From the walk, not a pop: the layer fades in (play() sets an unfaded layer to 1 at once otherwise).
    if (layer.weight() <= 0.0f && fade > 0.0f) {
        layer.setWeight(0.0f);
        layer.fadeTo(1.0f, fade);
    } else {
        layer.fadeTo(1.0f, std::max(0.02f, fade));
    }
    khy::AnimPlay how;
    how.layer = kActionLayer;
    how.fade = fade;
    how.startTime = 0.0f;
    how.loop = loop;
    const float length = s->length();
    how.speed = seconds > 0.0f && length > 1e-4f ? length / seconds : 1.0f;
    m_player->play(*s, how);
    m_action = s;
    m_actionName = found;
    m_actionHold = hold || loop;
    m_actionFadeOut = std::max(0.02f, fadeOut);
    return true;
}

void PlayerBody::stopAction(float fade) {
    if (!m_player || !m_action) return;
    m_player->layer(kActionLayer).fadeTo(0.0f, std::max(0.02f, fade));
    m_action = nullptr;
    m_actionName.clear();
}

bool PlayerBody::actionPlaying() const { return m_action != nullptr && (m_actionHold || !m_action->isFinished()); }

float PlayerBody::actionTime() const {
    if (!m_action) return -1.0f;
    const float n = m_action->normalizedTime();
    return m_action->loop ? n - std::floor(n) : std::clamp(n, 0.0f, 1.0f);
}

void PlayerBody::action() {
    if (m_action && !m_actionHold && m_action->isFinished()) stopAction(m_actionFadeOut);
}

void PlayerBody::arms() {
    if (!m_armsUsed || m_strike) return;
    if (m_once) {
        if (!m_once->isFinished()) return; // a shot or a throw finishes first
        m_once = nullptr;
        m_armsTarget = -1.0f;
    }
    khy::AnimState* want = m_upper == Upper::GunLow ? m_gunLow : m_upper == Upper::GunAim ? m_gunAim : nullptr;
    khy::AnimLayer& layer = m_player->layer(1);
    if (!want) {
        // Started once (each new start would fade from where it is: it would never get there).
        if (m_armsTarget != 0.0f) layer.fadeTo(0.0f, 0.15f);
        m_armsTarget = 0.0f;
        return;
    }
    if (layer.current() != want || m_armsTarget != 1.0f) {
        layer.mask = m_upperMask;
        khy::AnimPlay how;
        how.layer = 1;
        how.fade = 0.12f;
        m_player->play(*want, how);
        layer.fadeTo(1.0f, 0.12f);
        m_armsTarget = 1.0f;
    }
}

void PlayerBody::hand(int side, const glm::vec3& point, const std::optional<glm::vec3>& elbow, const std::optional<glm::quat>& rotation) {
    m_ik.hand(side == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, point, elbow, rotation);
    m_handsPlaced = true;
}

// G540 (Weight::rubbleGlide): over loose rubble the capsule catches on a piece's edge (a third of its speed for a frame), is
// stepped up onto it and shoots on to make up the distance; drawn with it, the body stuttered with every stone. The body
// glides at the capsule's speed smoothed by a critically damped spring instead, a few cm off it at most, and eases back
// onto it once the ground has been even for a while. Flat ground and stairs (their own spring): the capsule, as before.
void PlayerBody::glideOverRubble(const glm::vec3& capsuleMoved, bool grounded, float dt) {
    const glm::vec2 vel = dt > 0.0f ? glm::vec2(capsuleMoved.x, capsuleMoved.z) / dt : glm::vec2(0.0f);
    const bool jumped = glm::length(capsuleMoved) > 1.0f; // a teleport or a reset: no glide across it
    const bool rough = grounded && !m_ik.onStairs() && (std::abs(capsuleMoved.y) > 0.015f || m_stairAirTime > 0.0f);
    m_sinceRough = rough ? 0.0f : m_sinceRough + dt;
    constexpr float kRoughFor = 0.6f, kBack = 8.0f; // s it stays on after the last rough frame; 1/s back onto the capsule
    if (!m_weight.rubbleGlide || jumped || dt <= 0.0f || !grounded || m_ik.onStairs() || m_sinceRough > kRoughFor) {
        m_glideOff *= dt > 0.0f && !jumped ? std::exp(-kBack * dt) : 0.0f;
        if (glm::length(m_glideOff) < 1e-4f) m_glideOff = glm::vec2(0.0f);
        m_glideVel = vel;
        return;
    }
    const float y = 2.0f * 0.69314718f / std::max(m_weight.rubbleGlideHalfLife, 1e-3f);
    const glm::vec2 gap = m_glideVel - vel;
    const glm::vec2 j1 = gap * y;
    const float e = std::exp(-y * dt);
    m_glideVel = vel + e * (gap + j1 * dt);
    m_glideOff += (m_glideVel - vel) * dt; // the body moves at the smoothed speed, the capsule at its own
    const float most = std::max(m_weight.rubbleGlideMax, 0.0f), off = glm::length(m_glideOff);
    if (off > most) m_glideOff *= most / off;
}

// Bent over from the waist: spread over the spine, each bone turned round the body's right, forward.
void PlayerBody::stancePose(khy::Pose& pose) {
    const float w = std::clamp(m_stanceSet.weight, 0.0f, 1.0f);
    if (w <= 0.001f) return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 fwd = khy::modelForward(m_rig);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    std::vector<glm::mat4> now = khy::poseToModel(m_rig, pose);
    // A bone turned `degrees` about a model-space axis, what hangs from it with it.
    const auto turn = [&](const char* name, const glm::vec3& axis, float degrees) {
        const int b = boneNamed(m_rig, name);
        if (b < 0 || std::fabs(degrees) < 1e-3f) return;
        const int parent = m_rig.bones[static_cast<size_t>(b)].parent;
        const glm::quat parentW = parent >= 0 ? glm::quat_cast(glm::mat3(now[static_cast<size_t>(parent)])) : glm::quat(1, 0, 0, 0);
        const glm::quat boneW = glm::quat_cast(glm::mat3(now[static_cast<size_t>(b)]));
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(parentW) * glm::angleAxis(glm::radians(degrees * w), axis) * boneW);
        khy::updateModelBelow(m_rig, pose, b, now);
    };
    turn("spine_01", up, -m_stanceSet.blade);
    turn("spine_02", -right, m_stanceSet.lean * 0.6f);
    turn("spine_03", -right, m_stanceSet.lean * 0.4f);
    turn("neck_01", -right, m_stanceSet.chin);
}

void PlayerBody::bendSpine(khy::Pose& pose, const glm::mat4& toWorld) {
    m_bendDrawn = 0.0f;
    if (std::fabs(m_bend) <= 0.01f || m_spine[0] < 0) return;
    std::vector<glm::mat4> now = khy::poseToModel(m_rig, pose);
    const glm::vec3 axis = glm::normalize(glm::transpose(glm::mat3(toWorld)) * m_bendRight); // a turn and a move
    int n = 0;
    for (int b : m_spine) n += b >= 0 ? 1 : 0;
    const glm::quat turn = glm::angleAxis(-glm::radians(m_bend) / static_cast<float>(n), axis);
    for (int b : m_spine) {
        if (b < 0) continue;
        const int parent = m_rig.bones[static_cast<size_t>(b)].parent;
        const glm::quat parentW = parent >= 0 ? glm::quat_cast(glm::mat3(now[static_cast<size_t>(parent)])) : glm::quat(1, 0, 0, 0);
        const glm::quat boneW = glm::quat_cast(glm::mat3(now[static_cast<size_t>(b)]));
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(parentW) * turn * boneW);
        khy::updateModelBelow(m_rig, pose, b, now);
    }
    m_bendDrawn = m_bend;
}

glm::vec3 PlayerBody::bendPivot() const {
    const int up = m_spine[0] >= 0 ? m_rig.bones[static_cast<size_t>(m_spine[0])].parent : -1;
    const int at = up >= 0 ? up : m_spine[0];
    if (at < 0 || size_t(at) >= m_bones.size()) return glm::vec3(m_toWorld[3]) + glm::vec3(0.0f, 1.0f, 0.0f);
    return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(at)][3]);
}

glm::vec3 PlayerBody::ankles() const {
    const int l = boneNamed(m_rig, "foot_l"), r = boneNamed(m_rig, "foot_r");
    if (l < 0 || r < 0 || size_t(std::max(l, r)) >= m_bones.size()) return glm::vec3(m_toWorld[3]);
    return 0.5f * (glm::vec3(m_toWorld * m_bones[static_cast<size_t>(l)][3]) + glm::vec3(m_toWorld * m_bones[static_cast<size_t>(r)][3]));
}

glm::vec3 PlayerBody::shoulder(int side) const {
    const int b = m_toolShoulder[side & 1];
    if (b < 0 || size_t(b) >= m_bones.size()) return glm::vec3(m_toWorld[3]) + glm::vec3(0.0f, 1.45f, 0.0f);
    return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(b)][3]);
}

float PlayerBody::armLength(int side) const {
    const int u = m_toolShoulder[side & 1], l = m_toolElbow[side & 1], h = m_toolWrist[side & 1];
    if (u < 0 || l < 0 || h < 0 || size_t(std::max({ u, l, h })) >= m_bones.size()) return 0.55f;
    const auto at = [this](int b) { return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(b)][3]); };
    return glm::length(at(l) - at(u)) + glm::length(at(h) - at(l));
}

void PlayerBody::setLean(bool on) {
    if (!on && !m_leanWas) {
        m_leanWas = m_ik.settings().lean;
        m_ik.settings().lean = 0.0f;
    } else if (on && m_leanWas) {
        m_ik.settings().lean = *m_leanWas;
        m_leanWas.reset();
    }
}

const khy::ModelData* PlayerBody::skinned() const { return m_models && m_model ? m_models->model(m_model) : nullptr; }

const std::vector<std::string>& PlayerBody::syncNames() {
    // The base layer's states that walk, run, crouch, charge, jump, fall and land (load(): the mixers by their keys,
    // the clips by their names). Never reordered: an index is what is sent.
    static const std::vector<std::string> names = { "move", "strafe", "crouch", "jumpcharge", "Jump_Start", "Jump_Loop", "Jump_Land" };
    return names;
}

khy::net::AnimSync& PlayerBody::animSync() {
    if (!m_animSync) m_animSync = std::make_unique<khy::net::AnimSync>(syncNames());
    return *m_animSync;
}

std::vector<uint8_t> PlayerBody::captureAnim(double clock) {
    if (!m_player) return {};
    khy::net::AnimSyncState s = animSync().capture(*m_player, clock);
    // The base layer only: the arms' layer (strikes, gestures, carrying) is posed on each machine from what it is told.
    s.layers.erase(std::remove_if(s.layers.begin(), s.layers.end(), [](const khy::net::AnimSyncLayer& l) { return l.layer != 0; }), s.layers.end());
    s.parameters.clear();
    if (s.layers.empty()) return {};
    return animSync().write(s);
}

void PlayerBody::showRemoteAnim(const std::vector<uint8_t>& bytes, double clock) {
    m_remoteAnimOn = !bytes.empty() && animSync().read(bytes, clock, m_remoteAnim);
    m_remoteAnimClock = clock;
}

void PlayerBody::syncRemoteAnim(float dt) {
    const khy::AnimState* cur = m_player->layer(0).current();
    if (!cur) return;
    const std::vector<std::string>& names = syncNames();
    khy::net::AnimSyncState same;
    for (const khy::net::AnimSyncLayer& l : m_remoteAnim.layers)
        if (l.layer == 0 && l.state < names.size() && cur->key() == names[l.state]) same.layers.push_back(l);
    // A state this machine hasn't switched to yet (or left already) is not forced on it: the next frames agree.
    if (!same.layers.empty()) animSync().apply(*m_player, same, m_remoteAnimClock, dt);
}

khy::AnimState* PlayerBody::clip(const char* name, bool loop) {
    const int c = m_player->findClip(name);
    if (c < 0) return nullptr;
    khy::AnimState* s = m_player->clipState(c);
    if (s) s->loop = loop;
    return s;
}

// ALS mantles from the clips: each one's pelvis path becomes its curve
// (khy::bakeMantle) and the clip plays in place, the body carrying it.
// A type without its clip keeps the hand-made curve.
void PlayerBody::bakeMantles() {
    khy::MantleSet set = khy::MantleSet::defaults();
    int pelvis = -1;
    for (size_t b = 0; b < m_rig.bones.size() && pelvis < 0; ++b)
        if (khy::canonicalBoneName(m_rig.bones[b].name) == "pelvis") pelvis = static_cast<int>(b);
    auto bake = [&](khy::MantleType type) {
        khy::MantleAsset& a = set.get(type);
        const int c = m_set->find(a.clip);
        if (c < 0 || pelvis < 0) return;
        const khy::MantleBake b = khy::bakeMantle(*m_set, m_rig, c, pelvis, true);
        if (!b.ok) {
            khy::log::get("Player")->warn("mantle {}: {} ({}), the hand-made curve stays", khy::mantleTypeName(type), b.why, a.clip);
            return;
        }
        // Keep the type's own height range; the curve, offsets and clip are the clip's.
        const float lowH = a.lowHeight, highH = a.highHeight, rateLow = a.lowPlayRate;
        a = b.asset;
        a.lowHeight = lowH;
        a.highHeight = highH;
        a.lowPlayRate = rateLow;
        a.lowStartPosition = a.highStartPosition = 0.0f;
        a.fitStartPositions();
        m_realMantle[static_cast<int>(type)] = true;
        khy::log::get("Player")->info("mantle {}: {} rises {:.2f} m, in {:.2f} m, {:.2f} s, {} ({} holds)", khy::mantleTypeName(type), a.clip, b.rise,
                                      b.forward, a.curve.length(), a.follow == khy::MantleFollow::Warp ? "follows its hands and feet" : "follows the curve",
                                      a.warp.contacts.size());
        for (const khy::WarpContact& hold : a.warp.contacts)
            khy::log::get("Player")->debug("  hold {} {:.2f}-{:.2f} s", static_cast<int>(hold.limb), hold.start, hold.end);
    };
    bake(khy::MantleType::Low);
    bake(khy::MantleType::High);
    // The falling catch uses the high clip (already baked and in place).
    if (m_realMantle[static_cast<int>(khy::MantleType::High)]) {
        const khy::MantleAsset catchDefaults = set.fallingCatch;
        set.fallingCatch = set.high;
        set.fallingCatch.lowHeight = catchDefaults.lowHeight;
        set.fallingCatch.lowPlayRate = catchDefaults.lowPlayRate;
        set.fallingCatch.blendIn = catchDefaults.blendIn;
        set.fallingCatch.lowStartPosition = set.fallingCatch.highStartPosition = 0.0f;
        set.fallingCatch.fitStartPositions();
        m_realMantle[static_cast<int>(khy::MantleType::FallingCatch)] = true;
    }
    // Up from a hang: Mixamo's braced climb (aligned to the hang already),
    // baked like the others; without it the high mantle does the job.
    set.fromHang.clip = "mx_climb_from_hang";
    if (m_set->find(set.fromHang.clip) >= 0) {
        bake(khy::MantleType::FromHang);
        khy::MantleAsset& a = set.fromHang;
        if (m_realMantle[static_cast<int>(khy::MantleType::FromHang)]) {
            // Every hang is the same height (hangReach): the whole clip plays.
            a.lowHeight = std::max(0.3f, a.down * 0.5f);
            a.highHeight = a.down;
            a.lowStartPosition = a.highStartPosition = 0.0f;
        }
    }
    if (!m_realMantle[static_cast<int>(khy::MantleType::FromHang)] && m_realMantle[static_cast<int>(khy::MantleType::High)]) {
        const khy::MantleAsset hangDefaults = set.fromHang;
        set.fromHang = set.high;
        set.fromHang.lowHeight = hangDefaults.lowHeight;
        set.fromHang.highHeight = hangDefaults.highHeight;
        set.fromHang.blendIn = hangDefaults.blendIn;
        set.fromHang.lowStartPosition = set.fromHang.highStartPosition = 0.0f;
        set.fromHang.fitStartPositions();
        m_realMantle[static_cast<int>(khy::MantleType::FromHang)] = true;
    } else if (!m_realMantle[static_cast<int>(khy::MantleType::FromHang)]) {
        set.fromHang = khy::MantleSet::defaults().fromHang; // hand-made curve, stand-in pose
    }
    m_mantles = std::make_shared<const khy::MantleSet>(std::move(set));
    for (const khy::MantleAsset* a : { &m_mantles->low, &m_mantles->high, &m_mantles->fallingCatch, &m_mantles->fromHang })
        if (!a->warp.clip.empty() && a->warp.path.size() > 1) khy::watch::addWarp(std::make_shared<const khy::WarpTrack>(a->warp));
}

std::shared_ptr<const khy::WarpTrack> PlayerBody::vaultWarp() const { return khy::editedWarp(m_vaultWarp, khy::watch::animEdits().get()); }

std::shared_ptr<const khy::MantleSet> PlayerBody::mantles() const {
    const khy::AnimEdits* edits = khy::watch::animEdits().get();
    if (!m_mantles || !edits) return m_mantles;
    std::shared_ptr<khy::MantleSet> copy;
    for (khy::MantleType t : { khy::MantleType::Low, khy::MantleType::High, khy::MantleType::FallingCatch, khy::MantleType::FromHang }) {
        const khy::ClipEdit* e = edits->clip(m_mantles->get(t).warp.clip);
        if (!e || (e->warpWindows.empty() && e->warpContacts.empty())) continue;
        if (!copy) copy = std::make_shared<khy::MantleSet>(*m_mantles);
        khy::applyWarpEdit(copy->get(t).warp, *e);
    }
    return copy ? copy : m_mantles;
}

// Mixamo hang clips (KHY_MIXAMO_DIR, or the first assets/animations that
// has a mixamo/ folder): each file is retargeted onto the mannequin and
// named after its role (kHangRoles); a role with only the other side is
// that side mirrored.
void PlayerBody::loadHangClips(const std::string& exeDir) {
    namespace fs = std::filesystem;
    std::vector<std::string> roots;
    if (const char* env = std::getenv("KHY_MIXAMO_DIR"); env && *env && !khy::isolatedProject()) roots.emplace_back(env); // R7: an isolated program ignores the setting
    if (std::string mixamo = khy::findAnimationFile("mixamo", exeDir); !mixamo.empty()) roots.push_back(std::move(mixamo));
    std::map<std::string, std::string> files; // simpleName -> path (the first found wins)
    for (const std::string& root : roots) {
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (it.depth() > 3) {
                it.disable_recursion_pending();
                continue;
            }
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".fbx" && it->is_regular_file(ec)) files.emplace(simpleName(it->path().stem().string()), it->path().string());
        }
    }
    if (files.empty()) {
        khy::log::get("Player")->info("no Mixamo hang clips (assets/animations/mixamo/, docs/LOCOMOTION_ALS.md): "
                                      "hanging uses the stand-in pose");
        return;
    }
    khy::ModelData target;
    target.bones = m_rig.bones;
    auto has = [this](const char* name) {
        return std::any_of(m_rig.animations.begin(), m_rig.animations.end(), [&](const khy::ModelAnimation& a) { return a.name == name; });
    };
    int loaded = 0;
    for (const HangRole& role : kHangRoles) {
        for (const char* want : role.files) {
            if (!want) continue;
            const auto f = files.find(want);
            if (f == files.end()) continue;
            try {
                khy::ModelLoadOptions o;
                o.allowNoMeshes = true;
                const khy::ModelData src = khy::loadModel(f->second, o);
                std::vector<khy::ModelAnimation> clips = khy::retargetAnimations(src, target, khy::matchBones(src, target), true);
                if (clips.empty()) continue;
                clips.front().name = role.clip; // Mixamo names every clip "mixamo.com"
                m_rig.animations.push_back(std::move(clips.front()));
                ++loaded;
                break;
            } catch (const std::exception& e) {
                khy::log::get("Player")->warn("{}: {}", f->second, e.what());
            }
        }
    }
    int mirrored = 0;
    for (const HangRole& role : kHangRoles) {
        if (!role.mirrorOf || has(role.clip)) continue;
        const auto other = std::find_if(m_rig.animations.begin(), m_rig.animations.end(),
                                        [&](const khy::ModelAnimation& a) { return a.name == role.mirrorOf; });
        if (other == m_rig.animations.end()) continue;
        khy::ModelAnimation m = khy::mirrorAnimation(m_rig, *other);
        m.name = role.clip;
        m_rig.animations.push_back(std::move(m));
        ++mirrored;
    }
    khy::log::get("Player")->info("Mixamo hang clips: {} loaded, {} mirrored", loaded, mirrored);
}

// Lines the hang clips up with Locomotion's hang: the hands where it holds
// the edge (at the role's align time), travel out of the one-shots the
// capsule carries. Runs on m_set before the player exists.
void PlayerBody::alignHangClips() {
    const int pelvis = boneNamed(m_rig, "pelvis");
    const int handL = boneNamed(m_rig, "hand_l"), handR = boneNamed(m_rig, "hand_r");
    if (pelvis < 0 || handL < 0 || handR < 0) return;
    const glm::vec3 fwd = khy::modelForward(m_rig);
    bool fixes = true; // read here: the clips are lined up before setWeight()
    {
        bool all = true;
        envSwitch("KHY_ANIM_WEIGHT", all);
        fixes = all;
        envSwitch("KHY_ANIM_FIXES", fixes);
    }
    const glm::vec3 grip = handsOnEdge(khy::Locomotion::Settings{}, fixes);
    const glm::vec3 want(0.0f, grip.y, 0.0f);
    constexpr int kSamples = 31;
    for (const HangRole& role : kHangRoles) {
        const int c = m_set->find(role.clip);
        if (c < 0) continue;
        if (role.inPlace) m_set->removeTravel(m_rig, pelvis, c);
        const std::vector<glm::vec3> l = m_set->boneTrack(m_rig, handL, c, kSamples);
        const std::vector<glm::vec3> r = m_set->boneTrack(m_rig, handR, c, kSamples);
        if (l.size() != kSamples || r.size() != kSamples) continue;
        const size_t at = role.align >= 1.0f ? kSamples - 1 : 0;
        const glm::vec3 hands = (l[at] + r[at]) * 0.5f;
        // Only up and toward the wall: sideways the clip keeps its own balance.
        const glm::vec3 delta = glm::vec3(0.0f, want.y - hands.y, 0.0f) + fwd * (grip.z - glm::dot(hands, fwd));
        m_set->offsetBone(m_rig, pelvis, c, delta);
        // A grab plays from where the hands first come within 0.15 m of the edge.
        for (int k = 0; k < 2; ++k) {
            if (std::string(role.clip) != (k == 0 ? "mx_braced_grab" : "mx_free_grab")) continue;
            const float endY = hands.y; // before the offset, like l and r
            size_t first = kSamples - 1;
            for (size_t i = 0; i < kSamples; ++i)
                if ((l[i].y + r[i].y) * 0.5f > endY - 0.15f) {
                    first = i;
                    break;
                }
            m_grabFrom[k] = m_set->duration(c) * static_cast<float>(first) / static_cast<float>(kSamples - 1);
        }
    }
}

bool PlayerBody::wallUnderEdge(const khy::Locomotion& loco, khy::RigidWorld& world) const {
    const glm::vec3 n = loco.lastObstacle().normal;
    const glm::vec3 edge = loco.hangEdge();
    // Where braced feet would be: a little below the hips, toward the wall.
    const glm::vec3 from = edge + n * 0.5f - glm::vec3(0.0f, 1.3f, 0.0f);
    const khy::RigidWorld::RayHit h = world.raycast(from, -n, 0.75f);
    return h.hit && std::abs(h.normal.y) < 0.64f;
}

// Task 122c: the hanging body out of the wall, the shoulders within reach
// of the grips. The wall is the face under the held edge (Locomotion's
// hang edge, its normal toward the character). Each trunk capsule (pelvis
// to neck), the thighs and the knees must be in front of the face by their
// radius, less a 5 mm squeeze of clothes on stone; the head may go over the
// top. Then each shoulder (the upper arm's root) must be within 97 % of the
// arm's length of where its hand grips (the clip's wrist on the edge): the
// body moves toward the grip by what is missing, never back into the wall.
// The feet are contactIk's (on the face for a braced hang).
glm::vec3 PlayerBody::hangFit(const khy::Locomotion& loco, const glm::mat4& toWorld, const khy::Pose& clip, float* insideCm, float* overReachCm,
                               glm::vec3* wallPart, float holdWithin) const {
    if (wallPart) *wallPart = glm::vec3(0.0f);
    constexpr float kSqueeze = 0.005f, kReach = 0.97f, kWristUp = 0.035f, kWristOut = 0.02f;
    glm::vec3 out = loco.lastObstacle().normal;
    out.y = 0.0f;
    if (glm::length(out) < 0.5f || !m_ik.bodyShape().valid() || clip.size() != m_rig.bones.size()) return glm::vec3(0.0f);
    out = glm::normalize(out);
    const glm::vec3 edge = loco.hangEdge();
    const glm::vec3 along(-out.z, 0.0f, out.x);
    const std::vector<glm::mat4> model = khy::poseToModel(m_rig, clip);
    // 1. Out of the wall.
    float push = 0.0f;
    for (const khy::BodyShape::Part& part : m_ik.bodyShape().parts()) {
        using P = khy::BodyPart;
        const bool trunk = part.part == P::Pelvis || part.part == P::Belly || part.part == P::Chest || part.part == P::UpperChest || part.part == P::Neck;
        const bool thigh = part.part == P::ThighL || part.part == P::ThighR, calf = part.part == P::CalfL || part.part == P::CalfR;
        if (!trunk && !thigh && !calf) continue;
        const khy::Capsule c = m_ik.bodyShape().posed(part, model);
        for (int end = 0; end < (calf ? 1 : 2); ++end) { // a calf: the knee only, the foot is on the face (contactIk)
            const glm::vec3 p(toWorld * glm::vec4(end == 0 ? c.a : c.b, 1.0f));
            if (p.y > edge.y + 0.02f) continue; // over the top there is no wall
            push = std::max(push, c.radius - kSqueeze - glm::dot(p - edge, out));
        }
    }
    if (insideCm) *insideCm = push * 100.0f;
    if (wallPart) *wallPart = out * std::max(0.0f, push);
    glm::vec3 shift = out * push;
    // 2. The arms within reach (twice: the second sees the first's move).
    float worst = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        glm::vec3 more(0.0f);
        for (int i = 0; i < 2; ++i) {
            const int up = boneNamed(m_rig, i == 0 ? "upperarm_l" : "upperarm_r"), hand = m_limb[i] >= 0 ? m_limb[i] : boneNamed(m_rig, i == 0 ? "hand_l" : "hand_r");
            if (up < 0 || hand < 0 || m_armLength[i] <= 0.0f) continue;
            const glm::vec3 shoulder = glm::vec3(toWorld * model[size_t(up)][3]) + shift;
            const glm::vec3 wrist(toWorld * model[size_t(hand)][3]);
            const glm::vec3 grip = edge + along * glm::dot(wrist - edge, along) + glm::vec3(0.0f, kWristUp, 0.0f) + out * kWristOut;
            const float gap = glm::length(grip - shoulder) - kReach * m_armLength[i];
            if (holdWithin > 0.0f && glm::length(grip - wrist) > holdWithin) continue; // this hand is not holding (measure only)
            if (pass == 0) worst = std::max(worst, gap);
            if (gap > 0.0f) {
                const glm::vec3 toward = glm::normalize(grip - shoulder) * gap;
                if (glm::dot(toward, more) <= 0.0f || glm::length(toward) > glm::length(more)) more = toward; // the arm furthest out decides
            }
        }
        shift += more;
        // Never back into the wall.
        const float o = glm::dot(shift, out);
        if (o < push) shift += out * (push - o);
    }
    if (overReachCm) *overReachCm = std::max(0.0f, worst) * 100.0f;
    return shift;
}

void PlayerBody::kneesOffWall(const khy::Locomotion& loco, khy::Pose& pose, const glm::mat4& toWorld, float dt) {
    constexpr float kSqueeze = 0.005f; // as hangFit: clothes on stone
    glm::vec3 out = loco.lastObstacle().normal;
    out.y = 0.0f;
    if (glm::length(out) < 0.5f || !m_ik.bodyShape().valid() || pose.size() != m_rig.bones.size()) return;
    out = glm::normalize(out);
    if (!m_legChain[0].valid()) {
        m_legChain[0] = khy::findChain(m_rig, "thigh_l", "calf_l", "foot_l");
        m_legChain[1] = khy::findChain(m_rig, "thigh_r", "calf_r", "foot_r");
    }
    const glm::vec3 edge = loco.hangEdge();
    const glm::mat4 toModel = glm::inverse(toWorld);
    const glm::vec3 outModel = glm::normalize(glm::vec3(toModel * glm::vec4(out, 0.0f)));
    std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
    // How deep the knee is (m, > 0 in the wall): the thigh's knee end and the calf's middle.
    auto depth = [&](int i) {
        float d = -1.0f;
        for (const khy::BodyShape::Part& part : m_ik.bodyShape().parts()) {
            const bool thigh = part.part == (i == 0 ? khy::BodyPart::ThighL : khy::BodyPart::ThighR);
            const bool calf = part.part == (i == 0 ? khy::BodyPart::CalfL : khy::BodyPart::CalfR);
            if (!thigh && !calf) continue;
            const khy::Capsule c = m_ik.bodyShape().posed(part, model);
            const glm::vec3 p(toWorld * glm::vec4(thigh ? c.b : (c.a + c.b) * 0.5f, 1.0f));
            if (p.y > edge.y + 0.02f) continue;
            d = std::max(d, c.radius - kSqueeze - glm::dot(p - edge, out));
        }
        return d;
    };
    for (int i = 0; i < 2; ++i) {
        const khy::TwoBoneChain& c = m_legChain[i];
        if (!c.valid()) continue;
        // Eased down (about 0.2 s), so a knee that had to swing out does not drop back at once.
        m_kneeOut[i] *= std::exp(-5.0f * dt);
        const khy::Pose before = pose;
        const glm::vec3 foot(model[static_cast<size_t>(c.end)][3]);
        const glm::vec3 knee(model[static_cast<size_t>(c.lower)][3]);
        const glm::vec3 pole = knee + outModel * 0.6f;
        auto swing = [&](float w) {
            pose = before;
            model = khy::poseToModel(m_rig, pose);
            if (w > 0.0f) khy::solveTwoBone(m_rig, pose, c, foot, pole, w, model);
        };
        swing(m_kneeOut[i]);
        // As far as it takes: in steps of a tenth until the knee is out (or swung all the way).
        while (depth(i) > 0.0f && m_kneeOut[i] < 1.0f) {
            m_kneeOut[i] = std::min(1.0f, m_kneeOut[i] + 0.1f);
            swing(m_kneeOut[i]);
        }
        // Swung all the way and still in: the hips are too near the wall for a leg with its foot on
        // it (as a clip changes, before the body's fit catches up). The foot comes off the face
        // by what is missing (twice the knee's depth: the knee is about half way), at most 15 cm.
        float off = 0.0f;
        for (int k = 0; k < 3; ++k) {
            const float d = depth(i);
            if (d <= 0.0f || off >= 0.15f) break;
            off = std::min(0.15f, off + d * 2.0f);
            pose = before;
            model = khy::poseToModel(m_rig, pose);
            khy::solveTwoBone(m_rig, pose, c, foot + outModel * off, pole + outModel * off, 1.0f, model);
        }
    }
}

// Task 122b, Kees: "the bones of your feet will move the bones of your leg,
// will move the bones of your hips". The capsule glides at the walking
// speed; a person doesn't: the standing foot pushes the hips on, faster
// as the step rolls through, and the hips cannot get ahead of what it
// pushes. Each frame the clip's standing foot (the ball that is down, both
// averaged in double support) going back under the body by d in the
// model says the body goes on by d in the world. The drawn body follows
// that, and eases back toward the capsule (stancePushHalfLife), never
// more than stancePushMax off it: the capsule still decides where the
// player is; the body only rides the push within a few centimetres.
// (The inverted pendulum walk, Kuo 2007, "The six determinants of gait
// and the inverted pendulum analogy", Human Movement Science 26: the body
// vaults over the stiff standing leg rather than gliding.)
void PlayerBody::stancePush(const khy::Locomotion& loco, float dt) {
    using State = khy::Locomotion::State;
    const bool on = m_weight.stancePush && loco.state() == State::Ground && m_ballBone[0] >= 0 && m_ballBone[1] >= 0 && dt > 0.0f;
    const float ease = m_weight.stancePushHalfLife > 1e-3f ? std::exp(-0.69314718f / m_weight.stancePushHalfLife * dt) : 0.0f;
    if (!on) {
        m_push *= ease;
        m_pushHave = false;
        return;
    }
    const std::vector<glm::mat4> clip = khy::poseToModel(m_rig, m_player->pose());
    glm::vec3 ball[2];
    for (int i = 0; i < 2; ++i) ball[i] = glm::vec3(clip[static_cast<size_t>(m_ballBone[i])][3]);
    if (m_pushHave) {
        // Down: within 3.5 cm of the ball's rest height (both: double support).
        glm::vec3 back(0.0f);
        float weight = 0.0f;
        for (int i = 0; i < 2; ++i) {
            const float lift = ball[i].y - m_ballRestY[i];
            const float w = std::clamp(1.0f - lift / 0.035f, 0.0f, 1.0f);
            glm::vec3 d = m_pushLastFoot[i] - ball[i]; // the foot going back = the body going on
            d.y = 0.0f;
            if (glm::length(d) > 0.1f) continue; // a loop's wrap, not a step
            back += d * w;
            weight += w;
        }
        if (weight > 0.05f) {
            glm::mat3 r(m_models->transform(m_instance));
            for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
            glm::vec3 pushed = r * (back / weight);
            pushed.y = 0.0f;
            glm::vec3 moved = m_pushMoved;
            moved.y = 0.0f;
            m_push += pushed - moved;
        }
    }
    m_push *= ease;
    m_push.y = 0.0f;
    const float len = glm::length(m_push);
    if (len > m_weight.stancePushMax) m_push *= m_weight.stancePushMax / len;
    m_pushLastFoot[0] = ball[0];
    m_pushLastFoot[1] = ball[1];
    m_pushHave = true;
}

void PlayerBody::update(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, const glm::vec3& feet,
                        bool visible, float dt) {
    if (!m_instance) return;
    m_visible = visible;
    m_models->setVisible(m_instance, visible);
    // A jump in place (a teleport, a respawn): nothing carries over.
    // (More than 0.75 m in one frame is 45 m/s: a teleport too, task 121b.)
    if (m_haveFeet && (m_teleported || glm::length(feet - m_lastFeet) > (m_weight.fixes ? 0.75f : 3.0f))) {
        m_teleported = false;
        ++m_resets;
        m_verifyHavePos = false;
        m_drawnYVel = 0.0f;
        m_animSpeedVel = 0.0f;
        m_ik.reset();
        m_player->resetInertialization();
        m_pops.skipNext();
        m_haveDrawnY = false;
        m_limiter.reset();
        m_gaze.reset();
        m_hangResidual = m_hangWallResidual = m_hangWallClip = glm::vec3(0.0f);
        m_twitch.skipNext();
        m_stance.skipNext();
        m_push = glm::vec3(0.0f);
        m_pushHave = false;
    }
    if (m_holdIn) {
        updateOnHolds(feet, dt);
        return;
    }
    const glm::vec3 capsuleMoved = m_haveFeet ? feet - m_lastFeet : glm::vec3(0.0f);
    m_lastFeet = feet;
    if (dt > 0.0f) m_capsuleVel = glm::vec3(capsuleMoved.x, 0.0f, capsuleMoved.z) / dt; // (setStrafe's way of stepping)
    m_haveFeet = true;
    using State = khy::Locomotion::State;
    const State st = loco.state();
    // Turn order: on the ground and in the air the hips trail the turn and
    // the head leads; on walls and ledges the body squares up at once.
    const float yaw = m_ik.turnTo(m_modelYaw - loco.facingYaw(), dt, st == State::Ground || st == State::Air);
    // Steps (task 121b): the controller snaps the capsule up or down a stair
    // in one frame; the body follows over a few frames, so the leg on the
    // other step isn't bent or stretched 25 cm at once (the knee and foot
    // popped 50-90 degrees walking down the starter game's stairs). Only on
    // the ground, and never more than kStepLag behind.
    glm::vec3 drawnFeet = feet;
    // Task 122i: running down stairs the capsule leaves the ground off each riser's edge for a few
    // frames (State::Air). That is still a step down the stairs, not a fall: the stair gait keeps
    // the feet and the body stays drawn over them (the gait snapped to the clip and the body to
    // the capsule: legs turned 100-170 degrees in a frame). A real jump or a fall lets go.
    const bool stairCarry = m_stairWalkPrev && m_ik.stairGait().active() && (st == State::Ground || (st == State::Air && m_stairAirTime < 0.35f));
    // Rubble (Kees 2026-12-09 CB: "you can see him like shaking ... the character needs to be smoothed out when walking over
    // rubble"): the capsule hops off each loose piece for a frame or two (State::Air) and drops back; that reset the drawn
    // body to the capsule every time, so it shook with every stone. A short drop that is no jump keeps the body eased.
    const glm::vec3 capsuleVel = world.characterVelocity(id);
    // (only a hop of a few frames: a real fall off a ledge lets go before the body lags more than a few cm)
    const bool rubbleCarry = st == State::Air && m_haveDrawnY && m_stairAirTime < 0.12f && capsuleVel.y < 0.5f && capsuleVel.y > -1.5f &&
                             feet.y > m_drawnY - 0.1f &&
                             (m_lastState == State::Ground || m_lastState == State::Air);
    if (m_weight.fixes && (st == State::Ground || stairCarry || rubbleCarry) && (m_lastState == State::Ground || stairCarry || rubbleCarry) &&
        m_haveDrawnY &&
        std::abs(feet.y - m_drawnY) < 0.45f &&
        // Task 241: not just after landing. The capsule lands on its predictive contact up to 8 cm over the floor and comes
        // down to it over the next frame or two; the drawn body followed at kStepFollow and hung 7 cm up for a quarter second
        // (the held jump's landing hips at 1.04 of standing with the feet off the floor, "stiff", the jump proof 2026-11-30).
        !(m_sinceLand < 0.25f && feet.y < m_drawnY && !m_ik.onStairs())) {
        constexpr float kStepLag = 0.3f, kStepFollow = 14.0f; // m, 1/s
        // Task 122i (Kees: "it looks like it hits the air and not really the physical object"):
        // going up stairs the capsule steps up a riser as its round bottom touches it, before
        // either foot is on that tread, and the body went up with it. Up stairs the body is
        // drawn over the floor of the foot that landed last instead (never above the capsule):
        // it rises only once a foot stands on the higher tread, as that leg pushes it up, on a
        // critically damped spring (half-life kRiseHalfLife), never more than kStepLag behind.
        // Down stairs: the stair gait's eased floor (below). On flat ground and slopes, as before: the capsule, followed at kStepFollow.
        float target = feet.y;
        float lead = 0.0f;
        // Not going down (2026-12-07): there the foot that lands on the next tread down is under the capsule too, and this
        // rule (never above the capsule) pulled the body down to it in one frame, 13 cm, every step down a flight the clip
        // walks (the stair gait off): the plant Kees saw "jerk into the spot".
        const bool climbing = m_weight.stairBody && m_ik.onStairs() && !m_ik.stairGait().goingDown() && m_ik.leadFloor(lead) &&
                              lead < feet.y - 0.005f && lead > feet.y - kStepLag;
        // Going down, the capsule drops off each riser's edge at once: the body is drawn over the
        // stair gait's eased floor instead (StairGait::bodyFloor), above the capsule when it must be.
        const bool descending = !climbing && m_weight.stairBody && m_ik.onStairs() && m_ik.stairGait().goingDown() &&
                                m_ik.stairGait().weight() > 0.5f && m_ik.leadFloor(lead) && std::abs(lead - feet.y) < kStepLag;
        if (climbing || descending) target = lead;
        // Climbing, never wanted above the capsule (it is where the body is): since the capsule rides each step's edge up
        // at the walk's speed (RigidWorld constantFloorSpeed) the lead foot's tread is often above it for a few frames,
        // and the hard stop at the capsule below then jerked the pelvis +-90 m/s^2 (the stairs proof, 2026-12-01).
        if (climbing) target = std::min(target, feet.y);
        // Off the stairs too, uneven ground (rubble, debris) rides the same spring, so the body never jerks with each stone:
        // a critically damped spring keeps its speed smooth where following at kStepFollow turned at every bump.
        const bool rough = !m_ik.onStairs() && (rubbleCarry || std::abs(target - m_drawnY) > 0.015f);
        if (m_weight.stairBody && dt > 0.0f && (m_ik.onStairs() || rough || std::abs(m_drawnYVel) > 1e-3f)) {
            const float kRiseHalfLife = m_ik.onStairs() ? 0.09f : 0.07f; // s (rough ground a little quicker: slopes lag less)
            const float y = 2.0f * 0.69314718f / kRiseHalfLife;
            const float gap = m_drawnY - target;
            const float j1 = m_drawnYVel + gap * y;
            const float e = std::exp(-y * dt);
            m_drawnY = target + e * (gap + j1 * dt);
            m_drawnYVel = e * (m_drawnYVel - j1 * y * dt);
            if (climbing && m_drawnY > feet.y) { // never over the capsule climbing: it is where the body is
                m_drawnY = feet.y;
                m_drawnYVel = std::min(m_drawnYVel, 0.0f);
            }
        } else {
            m_drawnY += (target - m_drawnY) * (1.0f - std::exp(-kStepFollow * dt));
            m_drawnYVel = 0.0f;
        }
        // Sprinting up a flight the clip's legs run it (StairGait's jog), and they land two treads up while the capsule rides
        // the edges: the body drawn on the stair spring hung 0.26-0.3 m under the capsule (the spring lags a 2 m/s climb by
        // kStepLag), the landing foot 0.58 m over the drawn feet: hips at 0.27 of standing, a toe 195 mm in a step (the run-up
        // proof's everyday steps, PC 2026-12-01). Then the body is kept within kJogLag of the capsule.
        constexpr float kJogLag = 0.1f; // m
        const bool clipJogUp = m_ik.onStairs() && m_ik.stairGait().weight() < 0.5f && !m_ik.stairGait().goingDown() && loco.groundSpeed() > 2.0f;
        m_drawnY = std::clamp(m_drawnY, feet.y - (clipJogUp ? kJogLag : kStepLag), feet.y + kStepLag);
        drawnFeet.y = m_drawnY;
    } else {
        m_drawnY = feet.y;
        m_drawnYVel = 0.0f;
    }
    m_haveDrawnY = true;
    glideOverRubble(capsuleMoved, st == State::Ground || rubbleCarry, dt);
    drawnFeet.x += m_glideOff.x;
    drawnFeet.z += m_glideOff.y;
    const auto t0 = std::chrono::steady_clock::now();
    g_bodyTiming.start();
    // The clip first (task 122b): where its standing foot pushes the body
    // decides where the body is drawn (stancePush), before the IK sees it.
    if (m_strike && m_windHold && m_strikeHitAt > 0.0f) {
        // Charging a one-handed strike: the clip waits in its wind-up, windBack of the way to the hit (CB's slap does the same).
        const float holdAt = m_windBack * m_strikeHitAt * m_strikeRate;
        if (m_strike->time() > holdAt) m_strike->setTime(holdAt);
    }
    if (m_rebound.strike) { // rebound(): the strike back toward its wind-up, easing out, then back to the walk
        if (!m_strike) m_rebound.strike = false;
        else {
            m_rebound.t += dt;
            const float x = std::min(1.0f, m_rebound.t / m_rebound.seconds);
            m_strike->setTime(m_rebound.from + (m_rebound.to - m_rebound.from) * (1.0f - (1.0f - x) * (1.0f - x)));
            if (x >= 1.0f) {
                m_rebound.strike = false;
                endStrike(0.2f);
            }
        }
    }
    animate(loco, world, dt);
    g_bodyTiming.mark(0);
    // Task 175: a swing that has played out hands the arms back to the walk.
    if (m_strike && m_strike->isFinished()) endStrike(0.15f);
    arms();
    action(); // G185: a whole-body move that has played out goes back to the walk
    if (m_remoteAnimOn && (st == State::Ground || st == State::Air)) syncRemoteAnim(dt);
    m_player->update(dt);
    g_bodyTiming.mark(1);
    m_pushMoved = capsuleMoved;
    stancePush(loco, dt);
    drawnFeet += m_push;
    // Task 122c: hanging, the body out of the wall and the arms within reach.
    {
        glm::vec3 want(0.0f), wall(0.0f);
        if (m_weight.hangFit && st == State::Hang && m_hang[m_hangKind].idle) {
            const glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), drawnFeet), glm::radians(yaw), glm::vec3(0, 1, 0));
            float inside = 0.0f, reach = 0.0f;
            want = hangFit(loco, at, m_player->pose(), &inside, &reach, &wall);
            m_hangInsideBefore = std::max(m_hangInsideBefore, inside);
            m_hangReachBefore = std::max(m_hangReachBefore, reach);
        }
        // What the drawn pose still lacked (task 122d): the reach and, apart, the wall (task 122e).
        if (m_weight.hangFit && st == State::Hang) want += m_hangResidual;
        // Eased both ways: in as the hang starts, out as it ends (no pop). Task 122e (the knees
        // 7.2 cm in the wall as the catch blends in): only the reach is eased; the wall's part
        // follows the clip as it moves (the clip itself moves smoothly), and lets go eased.
        m_hangShift += (want - wall - m_hangShift) * (1.0f - std::exp(-(st == State::Hang ? 14.0f : 8.0f) * dt));
        if (m_weight.hangFit && st == State::Hang) m_hangWallClip = wall;
        else m_hangWallClip *= std::exp(-8.0f * dt);
        drawnFeet += m_hangShift + m_hangWallClip;
        // The drawn pose's own wall part is not eased again either (it builds up over a few frames itself).
        drawnFeet += m_hangWallResidual;
    }
    m_models->setTransform(m_instance, glm::rotate(glm::translate(glm::mat4(1.0f), drawnFeet), glm::radians(yaw), glm::vec3(0, 1, 0)));
    // Touch-down: the pelvis takes the landing (falling speed from the height).
    // (less at a run: the legs take the landing as the next stride, not a squat; the run tap jump's landing sank the hips to
    // 0.65 of standing, the jump proof 2026-11-30 on the PC, f1007)
    if (loco.landed() && st == State::Ground)
        m_ik.land(std::sqrt(2.0f * 9.81f * std::max(0.0f, loco.fallHeight())) * (1.0f - 0.5f * std::clamp((loco.groundSpeed() - 1.5f) / 3.0f, 0.0f, 1.0f)));
    { // the hold for the pace (Kees 2026-11-25), eased so the hands don't jump between holds
        const float v = loco.groundSpeed(), walk = std::max(0.1f, m_holdWalk), run = std::max(walk + 0.1f, m_holdRun);
        const float want = v <= walk ? v / walk : 1.0f + std::min(1.0f, (v - walk) / (run - walk));
        // B26 (2026-11-25): a critically damped spring, not a capped rate: the rate cap (8/s, the CB thread's
        // fix for the hold lagging a run start) started and stopped the hands' move at full speed, 400-800 m/s^2
        // on the hands at each run start and stop. Settles in about 0.25 s, as the 8/s cap did for 0 -> 2.
        const float w = 18.0f; // 1/s
        // Explicit Euler on this spring blows up once a frame is longer than about 0.11 s (Kees 2026-12-09, the editor's
        // 90 ms frames and a hitch: the pace went to -nan for good, the sledgehammer's carry grip with it, and the
        // character and the weapon vanished): steps of at most 1/60 s, and a pace that is not a number starts over.
        float left = std::clamp(dt, 0.0f, 0.5f);
        while (left > 0.0f) {
            const float h = std::min(left, 1.0f / 60.0f);
            const float a = w * w * (want - m_holdPace) - 2.0f * w * m_holdPaceVel;
            m_holdPaceVel += a * h;
            m_holdPace += m_holdPaceVel * h;
            left -= h;
        }
        if (!std::isfinite(m_holdPace) || !std::isfinite(m_holdPaceVel)) {
            m_holdPace = std::isfinite(want) ? want : 0.0f;
            m_holdPaceVel = 0.0f;
        }
        m_twoHand.setHold(m_holdPace, m_holdFirstPerson);
    }
    carryClearOfWalls(loco, world, feet, dt);
    g_bodyTiming.mark(2);
    pose(loco, world, id, dt);
    g_bodyTiming.mark(9);
    g_bodyTiming.end();
    if (!m_statsOn && !m_popLog) return;
    m_poseSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ++m_poseFrames;
    if (st != State::Hang) {
        m_hangHolding = false;
        m_hangCatchFrames = 0;
    }
    if (st == State::Hang && !m_drawn.empty()) {
        ++m_hangFrames;
        std::string part;
        const float inside = handsInsideLedge(loco, m_drawn, &part);
        if (inside > 0.01f) ++m_insideFrames; // more than a centimetre (less is skin resting on it)
        if (inside > 0.01f && m_popLog)
            khy::log::get("Player")->info("hang inside {:.1f} cm: {} (clip {}, {:.2f} s into it)", inside * 100.0f, part,
                                          m_player->layer(0).current() ? m_player->layer(0).current()->key() : std::string("-"),
                                          m_player->layer(0).current() ? m_player->layer(0).current()->time() : 0.0f);
        if (double(inside) > m_insideWorst) {
            m_insideWorst = double(inside);
            m_insidePart = part;
        }
        measureFingers(m_drawn); // task 121c
        // Task 122c: the drawn body against the wall and its reach (0 when the fit holds).
        float in = 0.0f, over = 0.0f;
        (void)hangFit(loco, m_models->transform(m_instance), m_drawn, &in, &over, nullptr, 0.12f);
        m_hangInsideWorst = std::max(m_hangInsideWorst, in);
        // Task 122e: a shoulder "past its reach" means an arm pulled long while its hand
        // holds. As the hang starts the hands are still on their way up to the edge (the
        // 122d PC run's 23.3 cm was the first frame of the catch, the hand a metre off):
        // that is how long the catch takes (catch frames), not a stretched arm.
        if (!m_hangHolding) {
            ++m_hangCatchFrames;
            const glm::mat4 toWorld = m_models->transform(m_instance);
            const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, m_drawn);
            const glm::vec3 edge = loco.hangEdge();
            glm::vec3 out = loco.lastObstacle().normal;
            out.y = 0.0f;
            out = glm::length(out) > 0.5f ? glm::normalize(out) : glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::vec3 along(-out.z, 0.0f, out.x);
            bool both = true;
            for (int i = 0; i < 2; ++i) {
                const int b = m_limb[i] >= 0 ? m_limb[i] : boneNamed(m_rig, i == 0 ? "hand_l" : "hand_r");
                if (b < 0) continue;
                const glm::vec3 w(toWorld * drawn[static_cast<size_t>(b)][3]);
                // The wrist within 12 cm of its grip (hangFit's: on the lip, 3.5 cm up, 2 cm out; Mixamo's
                // idle holds about 10 cm in front of it, the fingers over the lip).
                const glm::vec3 grip = edge + along * glm::dot(w - edge, along) + glm::vec3(0.0f, 0.035f, 0.0f) + out * 0.02f;
                both = both && glm::length(w - grip) < 0.12f;
            }
            if (both) {
                m_hangHolding = true;
                m_hangCatchWorst = std::max(m_hangCatchWorst, m_hangCatchFrames);
            }
        }
        if (m_hangHolding) m_hangReachWorst = std::max(m_hangReachWorst, over);
    }
    // Task 122b: twitching (what the layers add, per joint) and the standing foot.
    if (!m_drawn.empty()) {
        const khy::AnimState* cur = m_player->layer(0).current();
        m_twitch.note(std::string(cur ? cur->key() : std::string("-")) + " / state " + std::to_string(static_cast<int>(st)) + " / " +
                      khy::floatText(m_statsClockAll) + " s");
        const glm::mat4 toWorld = m_models->transform(m_instance);
        // Crawling, the drawn body is the crawl's, not the clip's plus a little: the twitch
        // meter (motion past the clip's own) would count the whole crawl. While the crawl
        // owns most of the body, measureCrawl watches the limbs' own speeds instead (task 122e).
        // Task 122g: with any crawl in it (the way down and up too), the crawl's meter counts it:
        // the twitch meter and check_log counted the blend into the crawl as walking.
        if (m_crawl.state().weight > 0.01f) m_twitch.skipNext();
        else m_twitch.feed(m_rig, m_player->pose(), m_drawn, dt, toWorld);
        // Every twitch with what the body was doing (KHY_POSE_POPS=1, with the pops).
        if (m_popLog && !m_twitch.lastOver().empty()) {
            const Gestures::State& g = m_gestures.state();
            khy::log::get("Player")->info("twitch at {:.2f} s: {} (picking {}, crouch {:.2f}, hand on contact {}, holding {} raise {:.2f}, limits held {} bones)",
                                          m_statsClockAll, m_twitch.lastOver(), g.picking ? 1 : 0, g.crouch, g.handOnContact ? 1 : 0,
                                          m_held->model != 0 ? 1 : 0, m_held->raise, m_limiter.stats().limited);
        }
        // Task 122e (the 122d PC run: 14 cm a step, crawling): on hands and knees the feet are
        // not standing feet (the crawl draws them; the crouch clip under it still says which is
        // down): the crawl's own meter counts its hands and knees (crawlSlide) instead.
        const bool crawling = m_crawl.state().weight > 0.01f;
        if (crawling) measureCrawl(toWorld); // the crawl's body, going down and up included (planted phases only at full crawl)
        else m_crawlHave = false;
        if (st == State::Ground && m_ballBone[0] >= 0 && m_ballBone[1] >= 0 && !crawling) {
            const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, m_drawn);
            glm::vec3 foot[2];
            bool down[2];
            for (int i = 0; i < 2; ++i) {
                foot[i] = glm::vec3(toWorld * drawn[static_cast<size_t>(m_ballBone[i])][3]);
                down[i] = m_ik.footDown(static_cast<khy::CharacterIk::Side>(i));
            }
            m_stance.feed(foot, down, dt);
            glm::vec3 balCom(0.0f);
            const glm::vec3 balFwd = measureBalance(drawn, toWorld, foot, down, loco.facing(), loco.groundSpeed(), dt, &balCom);
            // Task 122c: the walk's height, knees and soles.
            auto ground = [&world](const glm::vec3& from, glm::vec3& hit) {
                const khy::RigidWorld::RayHit h = world.raycast(from, glm::vec3(0, -1, 0), 1.2f);
                if (!h.hit) return false;
                hit = h.point;
                return true;
            };
            // Task 122h: a foot the lock is stepping (the small step a standing foot takes when the
            // body turns over it, lifted stepHeight on purpose) is not standing: the turn after the
            // throw counted 14 frames of "a standing sole 5-6 cm up".
            bool standing[2];
            for (int i = 0; i < 2; ++i) standing[i] = down[i] && !m_ik.footStepping(static_cast<khy::CharacterIk::Side>(i));
            m_gait.feed(m_rig, m_drawn, toWorld, standing, loco.facing(), loco.groundSpeed() > 1.0f && !m_gestures.state().picking, ground);
            // KHY_GAIT_TRACE=<mm>: every standing sole over that far off (or into) the ground, where (task 122h).
            static const float traceMm = [] {
                const char* e = std::getenv("KHY_GAIT_TRACE");
                return e && *e ? static_cast<float>(khy::toDouble(e)) : -1.0f;
            }();
            if (traceMm >= 0.0f)
                for (const khy::GaitMeter::Sample& g : m_gait.lastFrame())
                    if (std::abs(g.gapMm) > traceMm)
                        khy::log::get("Player")->info("gait trace: {} sole {:.1f} mm at {:.2f} {:.2f} {:.2f}, knee {:.0f}, speed {:.2f}, frame {}", g.foot ? "right" : "left", g.gapMm,
                                                      g.at.x, g.at.y, g.at.z, g.kneeDeg, loco.groundSpeed(), m_pops.frames());
            // KHY_STAIR_TRACE=1 (task 122i): every frame on the ground, the capsule's and the drawn
            // body's height, the pelvis, and per foot the drawn ankle, ball and toe tip, the ground
            // under the toe tip and whether the clip has the foot down: what tools/anim_weight/
            // stair_trace.py turns into treads per step, toe-in-riser depth and body-rise timing.
            static const bool stairTrace = std::getenv("KHY_STAIR_TRACE") && std::getenv("KHY_STAIR_TRACE")[0] == '1';
            if (stairTrace) {
                static const int pelvisBone = boneNamed(m_rig, "pelvis");
                std::string line = fmt::format("stair trace: f {} cap {:.4f} drawn {:.4f} z {:.4f} v {:.2f} sw {:.2f}", m_pops.frames(), feet.y,
                                               toWorld[3].y, feet.z, loco.groundSpeed(), m_ik.stairGait().weight());
                line += fmt::format(" lim {:.2f} lag {} cmd {:.2f} st {}", stairSpeedLimit(), m_ik.stairGait().lagging() ? 1 : 0, loco.commandedSpeed(), int(loco.state()));
                if (pelvisBone >= 0) line += fmt::format(" pelvis {:.4f}", glm::vec3(toWorld * drawn[static_cast<size_t>(pelvisBone)][3]).y);
                {
                    const khy::StairGait& sg = m_ik.stairGait();
                    line += fmt::format(" drop {:.3f} t {:.2f} {:.2f} heel {:.3f} {:.3f}", m_ik.stairDrop(), sg.foot(0).planted ? -1.0f : sg.foot(0).t,
                                        sg.foot(1).planted ? -1.0f : sg.foot(1).t, sg.foot(0).heel, sg.foot(1).heel);
                }
                for (int i = 0; i < 2; ++i) {
                    const int footBone = boneNamed(m_rig, i == 0 ? "foot_l" : "foot_r");
                    if (footBone < 0) continue;
                    const glm::vec3 ankle(toWorld * drawn[static_cast<size_t>(footBone)][3]);
                    const glm::vec3 ball = foot[i];
                    glm::vec3 along = ball - ankle;
                    along.y = 0.0f;
                    const glm::vec3 tip = ball + along * 0.4f;
                    glm::vec3 hit(0.0f);
                    const bool under = ground(glm::vec3(tip.x, tip.y + 0.6f, tip.z), hit);
                    // The sole's deepest point in the ground (Kees 2026-11-30: a heel through a stair's edge): every sole vertex of the mesh
                    // (CharacterIk::sole), each against the top of what is under it; 0 when every one is on or over it. Printed with how
                    // far along the foot it is (0 heel, 1 toe).
                    float soleIn = 0.0f;
                    float soleAt = -1.0f;
                    if (const khy::CharacterIk::Sole& sole = m_ik.sole(static_cast<khy::CharacterIk::Side>(i)); sole.valid) {
                        for (int k = 0; k < static_cast<int>(sole.points.size()); ++k) {
                            const glm::vec3 p(toWorld * glm::vec4(m_ik.solePoint(static_cast<khy::CharacterIk::Side>(i), k, drawn), 1.0f));
                            glm::vec3 top(0.0f);
                            if (ground(glm::vec3(p.x, p.y + 0.6f, p.z), top) && top.y - p.y > soleIn) {
                                soleIn = top.y - p.y;
                                soleAt = sole.along[static_cast<size_t>(k)];
                            }
                        }
                    }
                    line += fmt::format(" | {} a {:.4f} {:.4f} {:.4f} b {:.4f} {:.4f} t {:.4f} {:.4f} g {:.4f} d {} L {} sole {:.4f} {:.2f}", i == 0 ? "L" : "R", ankle.x, ankle.y,
                                        ankle.z, ball.y, ball.z, tip.y, tip.z, under ? hit.y : -9.0f, (m_ik.stairGait().weight() > 0.5f ? m_ik.stairGait().foot(i).planted : down[i]) ? 1 : 0,
                                        m_ik.footLocked(static_cast<khy::CharacterIk::Side>(i)) ? 1 : 0, soleIn, soleAt);
                }
                line += fmt::format(" | state {} carry {} drawnY {:.4f} onStairs {} down {} wf {:.2f} {:.2f} sp {} {} act {}", static_cast<int>(st), m_stairWalkPrev ? 1 : 0, m_drawnY, m_ik.onStairs() ? 1 : 0, m_ik.stairGait().goingDown() ? 1 : 0, m_ik.stairFootWeight(khy::CharacterIk::Left), m_ik.stairFootWeight(khy::CharacterIk::Right), m_ik.stairGait().foot(0).planted ? 1 : 0, m_ik.stairGait().foot(1).planted ? 1 : 0, m_ik.stairGait().active() ? 1 : 0);
                // Balance (Kees 2026-12-01): the pelvis's facing, the pelvis, the centre of mass, both balls.
                {
                    const glm::vec3 pel = pelvisBone >= 0 ? glm::vec3(toWorld * drawn[static_cast<size_t>(pelvisBone)][3]) : glm::vec3(toWorld[3]);
                    line += fmt::format(" | bal {:.3f} {:.3f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f} {:.4f}", balFwd.x, balFwd.z, pel.x, pel.z, balCom.x, balCom.z, foot[0].x, foot[1].x);
                }
                // The trunk's lean (Kees 2026-12-07: "leans almost 100 degrees forward" at the foot and the top of the stairs): pelvis to
                // neck against straight up, degrees, + forward along the facing, and sideways.
                {
                    static const int neckBone = boneNamed(m_rig, "neck_01");
                    if (pelvisBone >= 0 && neckBone >= 0) {
                        const glm::vec3 pel(toWorld * drawn[static_cast<size_t>(pelvisBone)][3]);
                        const glm::vec3 trunk = glm::vec3(toWorld * drawn[static_cast<size_t>(neckBone)][3]) - pel;
                        const glm::vec3 fwd = glm::normalize(glm::vec3(balFwd.x, 0.0f, balFwd.z) + glm::vec3(1e-6f, 0.0f, 0.0f));
                        const glm::vec3 side = glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f));
                        line += fmt::format(" | lean {:.1f} {:.1f}", glm::degrees(std::atan2(glm::dot(trunk, fwd), trunk.y)),
                                            glm::degrees(std::atan2(glm::dot(trunk, side), trunk.y)));
                    }
                }
                // G405: where the stair gait wants each ankle (world y, z), beside where it was drawn ("a" above): a landing that
                // pops shows whether the gait's target or a later layer (the sole kept on top, the reach) moved the foot.
                {
                    const khy::StairGait& sg = m_ik.stairGait();
                    line += fmt::format(" | gait L {:.4f} {:.4f} to {:.4f} {:.4f} R {:.4f} {:.4f} to {:.4f} {:.4f}", sg.foot(0).at.y, sg.foot(0).at.z, sg.foot(0).to.y,
                                        sg.foot(0).to.z, sg.foot(1).at.y, sg.foot(1).at.z, sg.foot(1).to.y, sg.foot(1).to.z);
                    // G405 r5: the sole kept on top, per foot: lift, turn (deg) about which half, and each half's own need (m).
                    for (int i = 0; i < 2; ++i) {
                        const auto sd = static_cast<khy::CharacterIk::Side>(i);
                        line += fmt::format(" {} soletop {:.4f} {:.1f} {} need {:.4f} {:.4f}", i == 0 ? "| L" : "R", m_ik.soleLift(sd),
                                            glm::degrees(m_ik.solePitch(sd)), m_ik.solePivot(sd) == 0 ? "heel" : "ball", m_ik.soleRise(sd, 0), m_ik.soleRise(sd, 1));
                    }
                }
                khy::log::get("Player")->info("{}", line);
                static int stepsSeen = 0;
                const khy::StairGait& sg = m_ik.stairGait();
                if (sg.stats().steps != stepsSeen) {
                    stepsSeen = sg.stats().steps;
                    const khy::StairGait::Plan& p = sg.lastPlan();
                    std::string treads;
                    for (const khy::StairGait::Tread& t : sg.treads()) treads += fmt::format(" [{:.2f} {:.2f} y {:.2f}]", t.s0, t.s1, t.y);
                    khy::log::get("Player")->info("stair step: foot {} onto tread {} ({} wanted past {}) at {:.2f} m, front {:.2f}, from {:.2f}, {:.2f} s, peak {:.2f}{}; treads{}",
                                                  p.foot, p.tread, p.wanted, p.frontTread, p.s, p.frontS, p.footS, p.duration, p.peak, p.forced ? " (forced)" : "", treads);
                }
            }
        } else {
            m_stance.skipNext();
            m_balance = {};
            m_balanceStill = 0.0f;
        }
        m_limitedFrames += m_limiter.stats().limited > 0 ? 1 : 0;
        m_limitWorst = std::max(m_limitWorst, m_limiter.stats().worstLagDeg);
    }
    m_statsClockAll += double(dt);
    // Pops in the pose as drawn (after every layer and IK).
    if (!m_drawn.empty()) {
        const khy::AnimState* cur = m_player->layer(0).current();
        m_pops.note(std::string(cur ? cur->key() : std::string("-")) + " / state " + std::to_string(static_cast<int>(st)));
        const int popped = m_pops.feed(m_drawn, dt, &m_player->pose());
        if (popped > 0 && m_popLog) {
            const std::vector<khy::PosePopDetector::Pop>& all = m_pops.pops();
            for (size_t i = all.size() - std::min(all.size(), static_cast<size_t>(popped)); i < all.size(); ++i)
                khy::log::get("Player")->info("pose pop: {} turned {:.0f} degrees in one frame (frame {}, {}; {})", m_rig.bones[static_cast<size_t>(all[i].bone)].name,
                                              all[i].degrees, all[i].frame, all[i].context, all[i].inClip ? "the clip does it too" : "made after the clip: IK or a layer");
        }
    }
    m_statsClock += double(dt);
    if (m_statsOn && m_statsClock >= 10.0) {
        m_statsClock = 0.0;
        logStats("so far");
    }
}

// Task 122e: the crawl's hands and knees, as drawn. A limb the crawl has down
// should stay where it was put (it is not a standing foot: the stance meter
// does not see it); and no limb should move faster than a person's.
// How far point p (x, z) lies outside the convex hull of pts (0 inside): the hull by Andrew's monotone chain (A. M. Andrew,
// "Another efficient algorithm for convex hulls in two dimensions", 1979), as tools/anim_weight/stairs_proof.py measures it.
static float outsideHull(glm::vec2 p, std::vector<glm::vec2> pts) {
    std::sort(pts.begin(), pts.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (pts.size() < 3) return 0.0f;
    const auto cross = [](glm::vec2 o, glm::vec2 a, glm::vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<glm::vec2> h(2 * pts.size());
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0.0f) --k;
        h[k++] = pts[i];
    }
    for (size_t i = pts.size() - 1, t = k + 1; i-- > 0;) {
        while (k >= t && cross(h[k - 2], h[k - 1], pts[i]) <= 0.0f) --k;
        h[k++] = pts[i];
    }
    h.resize(k - 1);
    if (h.size() < 3) return 0.0f;
    bool inside = true;
    float best = 1e9f;
    for (size_t i = 0; i < h.size(); ++i) {
        const glm::vec2 a = h[i], b = h[(i + 1) % h.size()];
        if (cross(a, b, p) < 0.0f) inside = false;
        const glm::vec2 d = b - a;
        const float t = std::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-12f), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - a - t * d));
    }
    return inside ? 0.0f : best;
}

glm::vec3 PlayerBody::bodyCentreOfMass(const std::vector<glm::mat4>& drawn, const glm::mat4& toWorld) const {
    static const int pelvisBone = boneNamed(m_rig, "pelvis"), chestBone = boneNamed(m_rig, "spine_03"), headBone = boneNamed(m_rig, "head");
    const auto at = [&](int b) { return b >= 0 ? glm::vec3(toWorld * drawn[static_cast<size_t>(b)][3]) : glm::vec3(toWorld[3]); };
    // The centre of mass from every segment by its share of the body's mass (Winter, Biomechanics and Motor Control of Human
    // Movement, table 4.1: head and neck 0.081, trunk 0.497, upper arm 0.028, forearm 0.016, hand 0.006, thigh 0.100, leg
    // 0.0465, foot 0.0145), each at its middle. (The trunk alone, as before, put it 2-3 cm further off the feet than the
    // whole body: the legs and feet, a third of the mass, stand over the feet. Turning on the spot and standing at the top of
    // the everyday steps that read as off balance, the proofs 2026-12-02.)
    static const int segBones[][2] = {
        { boneNamed(m_rig, "pelvis"), boneNamed(m_rig, "spine_03") },     { boneNamed(m_rig, "head"), boneNamed(m_rig, "head") },
        { boneNamed(m_rig, "upperarm_l"), boneNamed(m_rig, "lowerarm_l") }, { boneNamed(m_rig, "upperarm_r"), boneNamed(m_rig, "lowerarm_r") },
        { boneNamed(m_rig, "lowerarm_l"), boneNamed(m_rig, "hand_l") },   { boneNamed(m_rig, "lowerarm_r"), boneNamed(m_rig, "hand_r") },
        { boneNamed(m_rig, "hand_l"), boneNamed(m_rig, "hand_l") },       { boneNamed(m_rig, "hand_r"), boneNamed(m_rig, "hand_r") },
        { boneNamed(m_rig, "thigh_l"), boneNamed(m_rig, "calf_l") },      { boneNamed(m_rig, "thigh_r"), boneNamed(m_rig, "calf_r") },
        { boneNamed(m_rig, "calf_l"), boneNamed(m_rig, "foot_l") },       { boneNamed(m_rig, "calf_r"), boneNamed(m_rig, "foot_r") },
        { boneNamed(m_rig, "foot_l"), boneNamed(m_rig, "ball_l") },       { boneNamed(m_rig, "foot_r"), boneNamed(m_rig, "ball_r") } };
    static constexpr float segMass[] = { 0.497f, 0.081f, 0.028f, 0.028f, 0.016f, 0.016f, 0.006f, 0.006f, 0.100f, 0.100f, 0.0465f, 0.0465f, 0.0145f, 0.0145f };
    glm::vec3 com(0.0f);
    float mass = 0.0f;
    for (size_t k = 0; k < std::size(segMass); ++k) {
        if (segBones[k][0] < 0 || segBones[k][1] < 0) continue;
        com += segMass[k] * 0.5f * (at(segBones[k][0]) + at(segBones[k][1]));
        mass += segMass[k];
    }
    com = mass > 0.5f ? com / mass : 0.5f * at(pelvisBone) + 0.35f * at(chestBone) + 0.15f * at(headBone);
    return com;
}

glm::vec3 PlayerBody::measureBalance(const std::vector<glm::mat4>& drawn, const glm::mat4& toWorld, const glm::vec3 (&ball)[2], const bool (&down)[2],
                                     const glm::vec3& facing, float speed, float dt, glm::vec3* comOut) {
    static const int pelvisBone = boneNamed(m_rig, "pelvis");
    static const int ankleBone[2] = { boneNamed(m_rig, "foot_l"), boneNamed(m_rig, "foot_r") };
    const auto at = [&](int b) { return b >= 0 ? glm::vec3(toWorld * drawn[static_cast<size_t>(b)][3]) : glm::vec3(toWorld[3]); };
    const glm::vec3 com = bodyCentreOfMass(drawn, toWorld);
    if (comOut) *comOut = com;
    // The pelvis's own forward as drawn (the controller's facing turns at once; the body follows at the hips' pace).
    if (m_restModel.empty() && m_set) m_restModel = khy::poseToModel(m_rig, m_set->restPose());
    glm::vec3 fwd = facing;
    if (pelvisBone >= 0 && static_cast<size_t>(pelvisBone) < m_restModel.size()) {
        const glm::mat3 turn = glm::mat3(drawn[static_cast<size_t>(pelvisBone)]) * glm::inverse(glm::mat3(m_restModel[static_cast<size_t>(pelvisBone)]));
        fwd = glm::mat3(toWorld) * (turn * khy::modelForward(m_rig));
    }
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : facing;
    const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
    glm::vec3 mid[2];
    std::vector<glm::vec2> pts;
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 a = at(ankleBone[i]);
        mid[i] = 0.5f * (a + ball[i]);
        // The sole: from the heel (behind the ankle) to the toe tip (past the ball), as the stair trace's tip.
        glm::vec3 along = ball[i] - a;
        along.y = 0.0f;
        const glm::vec3 heel = a - along * 0.45f, tip = ball[i] + along * 0.4f;
        pts.emplace_back(heel.x, heel.z);
        pts.emplace_back(tip.x, tip.z);
    }
    glm::vec3 across = mid[1] - mid[0];
    across.y = 0.0f;
    m_balance.sep = glm::dot(across, right);
    m_balance.crossed = m_balance.sep < -0.02f; // (2 cm: the proof's own bound)
    const bool still = down[0] && down[1] && speed < 0.05f;
    m_balanceStill = still ? m_balanceStill + dt : 0.0f;
    // Standing still half a second, the centre of mass over the feet (walking is a controlled fall: not measured then).
    m_balance.off = m_balanceStill >= 0.5f ? outsideHull(glm::vec2(com.x, com.z), pts) : 0.0f;
    const bool bad = m_balance.crossed || m_balance.off > 0.03f;
    m_balance.badFor = bad ? m_balance.badFor + dt : 0.0f;
    return fwd;
}

void PlayerBody::measureCrawl(const glm::mat4& toWorld) {
    if (m_crawlBone[0] == -2) {
        const char* names[4] = { "hand_l", "hand_r", "calf_l", "calf_r" }; // a calf's root is the knee
        for (int i = 0; i < 4; ++i) m_crawlBone[i] = boneNamed(m_rig, names[i]);
    }
    const Crawl::State& c = m_crawl.state();
    const bool full = c.weight > 0.95f;
    const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, m_drawn);
    glm::vec3 at[4]{};
    for (int i = 0; i < 4; ++i)
        if (m_crawlBone[i] >= 0) at[i] = glm::vec3(toWorld * drawn[static_cast<size_t>(m_crawlBone[i])][3]);
    // Task 122g (the 122e PC route: huge crawl numbers): a frame after a gap (the crawl let go
    // and came back, a Reset or a station's teleport) is not a limb's motion. Half a metre in
    // one frame is past any limb (30 m/s at 60 fps): the body was moved, so the meter starts
    // again there (no speed, no slide, no half phase carried over).
    bool jumped = !m_crawlHave;
    for (int i = 0; i < 4 && !jumped; ++i)
        if (m_crawlBone[i] >= 0 && glm::length(at[i] - m_crawlLast[i]) > 0.5f) jumped = true;
    if (jumped) {
        m_crawlHave = m_crawlVelHave = false;
        for (int i = 0; i < 4; ++i) {
            m_crawlPhase[i] = 0.0f;
            m_crawlDown[i] = false;
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (m_crawlBone[i] < 0) continue;
        const glm::vec3 p = at[i];
        if (m_crawlHave && m_dt > 1e-4f) {
            const glm::vec3 v = (p - m_crawlLast[i]) / m_dt;
            if (m_crawlVelHave) {
                const float speed = glm::length(v), accel = glm::length(v - m_crawlVel[i]) / m_dt;
                // KHY_GAIT_TRACE: each new fastest crawl limb over 3 m/s, with when (task 122h).
                if (speed > m_crawlSpeedWorst && speed > 3.0f && std::getenv("KHY_GAIT_TRACE"))
                    khy::log::get("Player")->info("crawl trace: limb {} at {:.2f} m/s, crawl {:.2f}, frame {}", i, speed, m_crawl.state().weight, m_pops.frames());
                m_crawlSpeedWorst = std::max(m_crawlSpeedWorst, speed);
                m_crawlAccelWorst = std::max(m_crawlAccelWorst, accel);
                const khy::TwitchMeter::Limits lim;
                if (speed > lim.speed || accel > lim.accel) ++m_crawlFramesOver;
            }
            m_crawlVel[i] = v;
            // A planted phase: down this frame and the last, at full crawl.
            const bool down = full && c.limbDown[i] && m_crawlDown[i];
            if (down) {
                glm::vec3 d = p - m_crawlLast[i];
                d.y = 0.0f;
                m_crawlPhase[i] += glm::length(d);
            } else if (m_crawlDown[i] && m_crawlPhase[i] >= 0.0f && !c.limbDown[i]) {
                // The phase ended (the limb lifts): its slide counts.
                m_crawlSlideSum += double(m_crawlPhase[i]);
                m_crawlSlideWorst = std::max(m_crawlSlideWorst, m_crawlPhase[i]);
                ++m_crawlPhases;
                m_crawlPhase[i] = 0.0f;
            }
            if (!c.limbDown[i]) m_crawlPhase[i] = 0.0f;
        }
        m_crawlLast[i] = p;
        m_crawlDown[i] = full && c.limbDown[i];
    }
    m_crawlVelHave = m_crawlHave;
    m_crawlHave = true;
    ++m_crawlFrames;
}

// ---------------------------------------------------------------- something in the hand (task 133c)

std::optional<glm::mat4> PlayerBody::handToTake(const glm::mat4& grip, float radius, const glm::mat4& itemWorld) const {
    if (!m_models || !m_instance || !m_held->equip.valid()) return std::nullopt;
    khy::ItemGrip g;
    g.name = "main";
    g.frame = grip;
    g.radius = std::max(0.005f, radius);
    g.halfLength = 0.05f;
    khy::Equippable item;
    item.name = "to take";
    item.slots = khy::slotBit(khy::EquipSlot::RightHand);
    item.grips = { g };
    const glm::mat4 toWorld = m_models->transform(m_instance);
    // Taken the way poseHeld carries it (upright, the palm facing in, toward
    // the body's left) wherever the item faces: its own turn would ask the
    // wrist to twist past what a wrist does (the hand stopped 20 cm short).
    glm::mat3 r(toWorld);
    for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
    glm::vec3 fwd = r * khy::modelForward(m_rig);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    const glm::vec3 z = -right, x = glm::cross(up, z);
    const glm::mat4 frame(glm::vec4(x, 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), itemWorld[3]);
    return toWorld * m_held->equip.handFor(1, item, 0, glm::inverse(toWorld) * frame);
}

// Task 175b: the hand that carries what hold() is given (0 left, 1 right). Changed while
// something is held, the item moves to the other hand.
void PlayerBody::followInteraction(std::function<const khy::interact::Entry*()> source) {
    if (m_held->model) m_held->arm.follow(std::move(source));
}

void PlayerBody::holdHand(int side) {
    side = side == 0 ? 0 : 1;
    if (side == m_holdSide) return;
    m_holdSide = side;
    if (m_held->model && m_held->equip.valid()) {
        m_held->equip.unequip(khy::EquipSlot::LeftHand);
        m_held->equip.unequip(khy::EquipSlot::RightHand);
        m_held->item.slots = khy::slotBit(holdSlot());
        m_held->equip.equip(holdSlot(), m_held->item, 0);
        m_held->placed = false;
    }
}

void PlayerBody::hold(khy::ModelModule::ModelId model, const glm::mat4& grip, float radius, float raiseSeconds,
                      const std::optional<glm::vec3>& from, bool low, const std::optional<glm::mat4>& fromFrame,
                      const khy::interact::Entry* interaction) {
    if (!m_models || !m_instance) return;
    m_held->raiseRate = 1.0f / std::max(0.05f, raiseSeconds);
    if (!model) { // lowered first, hidden when it's down (poseHeld)
        m_held->lowering = m_held->model != 0;
        return;
    }
    if (model != m_held->model) {
        m_held->arm.clear(); // the new thing's comes with its grip (applyEditorGrip)
        if (m_held->instance) m_models->remove(m_held->instance);
        m_held->instance = m_models->spawn(model, m_models->transform(m_instance));
        m_models->setPointShadowCaster(m_held->instance, false); // the light it carries isn't shaded by it
        m_models->setSeeThrough(m_held->instance, false); // the camera's see-through never hides what you hold (Kees 2026-11-26)
        m_models->setVisible(m_held->instance, false); // until placeHeld puts it in the palm
        m_held->raise = 0.0f;
        m_held->placed = false;
        m_held->from = fromFrame ? std::optional<glm::vec3>(glm::vec3((*fromFrame)[3])) : from;
        m_held->fromFrame = fromFrame;
        m_held->handFrom.reset();
        m_held->handoff = -1.0f;
        const int hand = boneNamed(m_rig, m_holdSide == 0 ? "hand_l" : "hand_r");
        if ((from || fromFrame) && hand >= 0 && m_drawn.size() == m_rig.bones.size())
            m_held->handFrom = m_models->transform(m_instance) * khy::poseToModel(m_rig, m_drawn)[static_cast<size_t>(hand)];
    }
    m_held->model = model;
    m_held->lowering = false;
    m_held->low = low;
    khy::ItemGrip g;
    g.name = "main";
    g.frame = grip;
    g.radius = std::max(0.005f, radius);
    g.halfLength = 0.05f;
    // The grip the editor chose (Power, Pinch or Trigger fingers, and the grip blocks the fingers stop on), if the model's
    // entry in interactions.json has any (Assets view, "Where a hand holds it").
    if (interaction) khy::applyInteractionGrip(*interaction, g);
    m_held->arm.set(m_rig, interaction, m_holdSide == 0 ? 0 : 1);
    if (!m_held->arm.still().empty())
        khy::log::get("Player")->info("held: {} bones kept still on the ground (interactions.json \"still\")", m_held->arm.still().size());
    m_held->item = khy::Equippable{};
    m_held->item.name = "held";
    m_held->item.slots = khy::slotBit(holdSlot());
    m_held->item.grips = { g };
    m_held->support = -1;
    m_held->stowed = false;
    m_twoHand.t = -1.0f;
    m_held->equip.unequip(khy::EquipSlot::LeftHand);
    m_held->equip.unequip(khy::EquipSlot::RightHand);
    m_held->equip.unequip(khy::EquipSlot::Back);
    m_held->equip.equip(holdSlot(), m_held->item, 0);
}

void PlayerBody::holdTwoHands(const glm::mat4& support, float radius, const glm::vec3& face, float length, float faceOffset) {
    if (!m_held->model || m_held->item.grips.empty()) return;
    // The lower hand's palm faces the other way round the handle (as a bat or a two-handed
    // backhand is held: games/tennis' support grip).
    const glm::mat4 flip = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
    khy::ItemGrip g;
    g.name = "support";
    g.frame = support * flip;
    g.kind = m_held->item.grips[0].kind; // the editor's hand (applyEditorGrip) for both
    g.radius = std::max(0.005f, radius);
    g.halfLength = 0.05f;
    if (m_held->item.grips.size() > 1) m_held->item.grips.resize(1);
    m_held->item.grips.push_back(g);
    m_held->item.slots = khy::kBothHands | khy::slotBit(khy::EquipSlot::Back);
    m_held->support = 1;
    m_held->face = glm::length(face) > 1e-5f ? glm::normalize(face) : glm::vec3(0, 0, 1);
    m_held->length = std::max(0.2f, length);
    m_held->faceOffset = std::clamp(faceOffset, 0.0f, 0.3f);
    m_twoHand.setSide(m_holdSide == 0 ? -1.0f : 1.0f); // D-51: the swing comes from the top hand's side
    if (!m_twoHand.active()) m_twoHand.setStyle(m_twoHand.style);
    // On the back (D-44): the handle across it, the head up over the right shoulder, the
    // middle of the handle on the spine a few cm out (socket frame: y up, z out of the back).
    const glm::mat4& main = m_held->item.grips[0].frame;
    glm::vec3 lo(0.0f), hi(0.0f);
    if (const khy::ModelData* d = m_models ? m_models->model(m_held->model) : nullptr) {
        lo = d->boundsMin;
        hi = d->boundsMax;
    }
    glm::mat4 centre = main;
    for (int k = 0; k < 3; ++k) centre[k] = glm::vec4(glm::normalize(glm::vec3(main[k])), 0.0f);
    centre[3] = glm::vec4((lo + hi) * 0.5f, 1.0f);
    m_held->item.worn[static_cast<size_t>(khy::EquipSlot::Back)] =
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.07f)) *
        glm::rotate(glm::mat4(1.0f), glm::radians(-35.0f), glm::vec3(0, 0, 1)) * glm::inverse(centre);
    m_held->equip.unequip(khy::EquipSlot::Back);
    m_held->equip.unequip(khy::EquipSlot::LeftHand);
    m_held->equip.unequip(khy::EquipSlot::RightHand);
    m_held->equip.equip(holdSlot(), m_held->item, 0);
}

bool PlayerBody::twoHands() const { return m_held->model && m_held->support >= 0; }

float PlayerBody::twoHandLength() const { return twoHands() ? m_held->length : 0.0f; }
float PlayerBody::twoHandFaceOffset() const { return twoHands() ? m_held->faceOffset : 0.0f; }

void PlayerBody::setSwingStyle(TwoHandSwing::Style st) {
    if (!m_twoHand.active()) m_twoHand.setStyle(st);
    else khy::log::get("Player")->info("swing style not changed: a swing is still on (t {:.2f} of {:.2f} s)", m_twoHand.t, m_twoHand.seconds);
}

void PlayerBody::rebound(float amount, float seconds) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    seconds = std::clamp(seconds, 0.04f, 0.6f);
    khy::log::get("Player")->info("rebound {:.2f} over {:.2f} s: {}", amount, seconds,
                                  m_twoHand.active() ? fmt::format("two-handed swing at {:.2f} s (hit {:.2f})", m_twoHand.t, m_twoHand.hitAt)
                                  : m_strike ? fmt::format("strike at clip {:.2f} s", m_strike->time()) : std::string("nothing swinging"));
    const bool beforeHit = m_twoHand.active() ? m_twoHand.t < m_twoHand.hitAt - 0.02f : !m_strike;
    if (beforeHit) {
        m_rebound.pendingAmount = amount;
        m_rebound.pendingSeconds = seconds;
        m_rebound.pendingFor = 1.5f;
        return;
    }
    m_rebound.pendingAmount = -1.0f;
    if (m_twoHand.active()) {
        // The swing's own wall stop (TwoHandSwing solid: back recoilDegrees over throughSeconds, eased out by a quarter
        // sine, then to the carry), sized by the hit: a share of the wind-up's arc.
        if (!m_rebound.swingSaved) {
            m_rebound.swingSaved = true;
            m_rebound.solid = m_twoHand.solid;
            m_rebound.recoil = m_twoHand.recoilDegrees;
            m_rebound.through = m_twoHand.throughSeconds;
        }
        m_twoHand.solid = true;
        m_twoHand.recoilDegrees = amount * m_twoHand.windupDegrees;
        m_twoHand.throughSeconds = seconds;
        if (m_twoHand.t > m_twoHand.hitAt) m_twoHand.hitAt = m_twoHand.t; // a late call: the bounce starts now
        m_twoHand.seconds = std::max(m_twoHand.seconds, m_twoHand.hitAt + seconds + 0.3f);
        m_limiter.unlimited(seconds + 0.05f); // faster than the walk's arm limits, as the swing itself
        return;
    }
    if (m_strike && m_strikeHitAt > 0.0f) {
        // The strike clip played backwards from where it is toward its wind-up's end (windup(): m_windHitS, else the
        // clip's start), `amount` of the way, then handed back to the walk.
        const float hitClip = m_strikeHitAt * m_strikeRate;
        const float windClip = m_windHitS > 0.0f && m_windHitS < hitClip ? m_windHitS : 0.0f;
        m_rebound.strike = true;
        m_rebound.from = m_strike->time();
        m_rebound.to = std::max(0.0f, std::min(m_rebound.from, hitClip) - amount * (hitClip - windClip));
        m_rebound.seconds = seconds;
        m_rebound.t = 0.0f;
        m_strike->speed = 0.0f;
        m_limiter.unlimited(seconds + 0.05f);
    }
}

bool PlayerBody::swingTwoHands(float seconds, float hitAt, const std::optional<glm::vec3>& target, const glm::vec3& face) {
    if (!twoHands() || m_held->stowed || m_held->lowering) return false;
    if (m_rebound.swingSaved) { // the last swing's rebound settings back to the swing's own
        m_twoHand.recoilDegrees = m_rebound.recoil;
        m_twoHand.throughSeconds = m_rebound.through;
        m_rebound.swingSaved = false;
    }
    // D-46: aimed at the target (the crosshair's hit), else at a point ahead at chest height.
    if (m_windBaseDegrees >= 0.0f) { // the last charged swing's deeper wind-up back to the swing's own
        m_twoHand.windupDegrees = m_windBaseDegrees;
        m_twoHand.windupTwist = m_windBaseTwist;
        m_windBaseDegrees = -1.0f;
    }
    m_twoHand.aim(target ? *target : glm::vec3(0.35f * m_twoHand.side, 1.25f, 0.9f), face, m_held->length, m_held->faceOffset);
    m_twoHand.solid = target.has_value(); // aimed at a surface: the head stops on it (D-51)
    if (!target) m_twoHand.reached = true; // a swing through the air: the point ahead is only a direction, nothing to reach
    m_twoHand.start(seconds, hitAt);
    khy::log::get("Player")->info("two-handed swing: {} (wind-up {:.0f} degrees, bow up to {:.0f} degrees), target ({:.2f}, {:.2f}, {:.2f}) body axes",
        m_twoHand.style == TwoHandSwing::Style::Overhead ? "overhead" : "side", m_twoHand.windupDegrees, m_twoHand.lowBowMax,
        m_twoHand.contact.grip.x, m_twoHand.contact.grip.y, m_twoHand.contact.grip.z);
    khy::log::get("Player")->info("two-handed swing starts from (twist {:.0f}, wind-up grip ({:.2f}, {:.2f}, {:.2f})): carry grip ({:.2f}, {:.2f}, {:.2f}) lift {:.2f} away ({:.2f}, {:.2f}) pace {:.2f} steady {:.2f} raise {:.2f} side {:.0f} lowBow {:.1f} lowDrop {:.2f}",
        m_twoHand.windupTwist, m_twoHand.windupGrip.x, m_twoHand.windupGrip.y, m_twoHand.windupGrip.z,
        m_twoHand.carry.grip.x, m_twoHand.carry.grip.y, m_twoHand.carry.grip.z, m_twoHand.carryLift, m_carryAwayNow.x, m_carryAwayNow.z,
        m_holdPace, m_steadyNow, m_held->raise, m_twoHand.side, m_twoHand.lowBow, m_twoHand.lowDrop);
    // A swing is faster than the walk's arm limits allow (khy::PoseRateLimiter eases them): off
    // for the swing, as player.superpower does, so the arms keep up with the head.
    m_limiter.unlimited(m_twoHand.seconds);
    return true;
}

// The editor's grip for the held thing (Chaos Buddies): its interactions entry's hand and grip blocks.
void PlayerBody::applyEditorGrip(const khy::interact::Entry& entry) {
    if (m_held->model) m_held->arm.set(m_rig, &entry, m_holdSide == 0 ? 0 : 1);
    if (!m_held->model || m_held->item.grips.empty()) return;
    if (!khy::applyInteractionGrip(entry, m_held->item.grips[0])) return;
    for (size_t i = 1; i < m_held->item.grips.size(); ++i) m_held->item.grips[i].kind = m_held->item.grips[0].kind;
    khy::log::get("Player")->info("held item: the editor's grip ({}, {} grip block(s))", khy::gripKindName(m_held->item.grips[0].kind),
                                  m_held->item.grips[0].boxes.size());
    m_held->equip.unequip(holdSlot());
    m_held->equip.equip(holdSlot(), m_held->item, 0);
}

bool PlayerBody::stowed() const { return m_held->model && m_held->stowed; }

void PlayerBody::setHolster(const Holster& h) {
    const bool was = stowed();
    if (was) stow(false);
    m_holster = h;
    if (m_holster.slot != khy::EquipSlot::HipLeft && m_holster.slot != khy::EquipSlot::HipRight) m_holster.slot = khy::EquipSlot::Back;
    m_holster.maxDegrees = std::clamp(m_holster.maxDegrees, 0.0f, 120.0f);
    if (was) stow(true);
}

// On a hip the tool hangs head up from a belt loop just under its top, the handle down along the thigh (its grip's
// +Y, the handle toward the thumb, is up; the socket's +Z is out from the hip).
void PlayerBody::holsterWorn() {
    const size_t slot = static_cast<size_t>(m_holster.slot);
    if (m_held->item.grips.empty()) return;
    const glm::mat4& main = m_held->item.grips[0].frame;
    glm::mat4 grip = main;
    for (int k = 0; k < 3; ++k) grip[k] = glm::vec4(glm::normalize(glm::vec3(main[k])), 0.0f);
    const glm::mat4 toGrip = glm::inverse(grip);
    float top = 0.1f;
    if (const khy::ModelData* d = m_models ? m_models->model(m_held->model) : nullptr) {
        top = -1e9f;
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 corner((c & 1) ? d->boundsMax.x : d->boundsMin.x, (c & 2) ? d->boundsMax.y : d->boundsMin.y,
                                   (c & 4) ? d->boundsMax.z : d->boundsMin.z);
            top = std::max(top, glm::vec3(toGrip * glm::vec4(corner, 1.0f)).y);
        }
    }
    const float loop = top - m_holster.loopBelowTop;
    m_held->item.worn[slot] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, m_holster.out)) *
                              glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -loop, 0.0f)) * toGrip;
}

void PlayerBody::stow(bool on) {
    if (!m_held->model || on == m_held->stowed) return;
    m_held->stowed = on;
    m_twoHand.t = -1.0f;
    m_held->equip.unequip(khy::EquipSlot::LeftHand);
    m_held->equip.unequip(khy::EquipSlot::RightHand);
    m_held->equip.unequip(khy::EquipSlot::Back);
    m_held->equip.unequip(khy::EquipSlot::HipLeft);
    m_held->equip.unequip(khy::EquipSlot::HipRight);
    m_swingOn = false;
    if (on) {
        if (m_holster.slot != khy::EquipSlot::Back) holsterWorn();
        m_held->item.slots |= khy::slotBit(m_holster.slot);
        m_held->equip.equip(m_holster.slot, m_held->item, 0);
    } else {
        m_held->equip.equip(holdSlot(), m_held->item, 0);
        m_held->raise = 0.3f; // brought round from the back, not snapped into the hands
    }
}

// B9 (the frames: the shouldered sledge's head 4 cm in a wall the body stood 0.5 m from): a ray from the
// top hand along the carried handle, past the head; a wall nearer than that lifts the handle toward
// upright (TwoHandSwing::setCarryLift), easing in and out, so the head stays out of it. Only between swings.
void PlayerBody::carryClearOfWalls(const khy::Locomotion& loco, khy::RigidWorld& world, const glm::vec3& feet, float dt) {
    float want = 0.0f;
    if (carryGuard && twoHands() && !m_twoHand.active()) {
        glm::vec3 fwd = loco.facing();
        fwd.y = 0.0f;
        fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
        auto body = [&](const glm::vec3& v) { return right * v.x + up * v.y + fwd * v.z; };
        const TwoHandSwing::Key& rest = m_twoHand.carryRest;
        const glm::vec3 grip = feet + body(rest.grip);
        const glm::vec3 dir = glm::normalize(body(rest.handle));
        const float need = m_held->length + carryClearance;
        const khy::RigidWorld::RayHit hit = world.raycast(grip, dir, need);
        if (hit.hit) {
            want = glm::clamp((need - hit.distance) / 0.12f, 0.0f, 1.0f);
            // The way out of the wall in body axes, flat; eased so the lean doesn't jump between walls.
            glm::vec3 n(glm::dot(hit.normal, right), 0.0f, glm::dot(hit.normal, fwd));
            if (glm::dot(n, n) > 1e-4f) m_carryAwayWant = glm::normalize(n);
        }
    }
    // Eased (about a fifth of a second), never a jump.
    const float rate = 5.0f * dt;
    m_carryAwayNow = glm::mix(m_carryAwayNow, m_carryAwayWant, std::min(1.0f, 8.0f * dt));
    m_twoHand.setCarryLift(m_twoHand.carryLift + glm::clamp(want - m_twoHand.carryLift, -rate, rate), m_carryAwayNow);
}

// D-43: the tool posed in both hands (TwoHandSwing), the arms brought to it with IK.
void PlayerBody::poseTwoHands(const khy::Locomotion& loco, khy::Pose& pose, const glm::mat4& toWorld) {
    m_twoHand.advance(m_dt);
    if (m_rebound.pendingAmount >= 0.0f) { // rebound() called early: when the swing reaches its hit
        m_rebound.pendingFor -= m_dt;
        if (m_twoHand.active() && m_twoHand.t >= m_twoHand.hitAt) rebound(m_rebound.pendingAmount, m_rebound.pendingSeconds);
        else if (m_rebound.pendingFor <= 0.0f) m_rebound.pendingAmount = -1.0f;
    }
    if (m_rebound.swingSaved && !m_twoHand.active()) { // the swing is over: its own wall stop back (rebound)
        m_twoHand.solid = m_rebound.solid;
        m_twoHand.recoilDegrees = m_rebound.recoil;
        m_twoHand.throughSeconds = m_rebound.through;
        m_rebound.swingSaved = false;
    }
    if (m_windHold && m_twoHand.active()) {
        // Charging: the swing goes into its wind-up as far as the charge says and waits there (TwoHandSwing::at:
        // the wind-up is reached at 0.55 of hitAt), the arms' speed limits kept off while it waits.
        const float wind = m_twoHand.hitAt * 0.55f;
        m_twoHand.t = std::min(m_twoHand.t, wind * m_windBack);
        m_limiter.unlimited(m_twoHand.seconds - m_twoHand.t);
    }
    // The body's part and the hands' targets are the engine's (khy/TwoHandBody.h), shared with every game.
    m_steadyNow = khy::steadyChest(m_rig, pose, m_twoHand, loco.facing(), toWorld, m_steadyNow, m_dt, steadyShare);
    khy::twistSpine(m_rig, pose, m_twoHand);
    khy::bendForLowBlow(m_rig, pose, m_twoHand, loco.facing(), toWorld);
    khy::TwoHandHeld held;
    held.equip = &m_held->equip;
    held.item = &m_held->item;
    held.topSide = m_holdSide;
    held.support = m_held->support;
    held.face = m_held->face;
    held.length = m_held->length;
    khy::TwoHandFrame frame;
    frame.facing = loco.facing();
    frame.toWorld = toWorld;
    frame.raise = m_held->raise;
    frame.shoulderWorld[0] = m_shoulderWorld[0];
    frame.shoulderWorld[1] = m_shoulderWorld[1];
    frame.armReach[0] = m_armReach[0];
    frame.armReach[1] = m_armReach[1];
    // The forearms as the hands see them at rest (the elbow hint lines each forearm up with its hand's planned turn).
    if (!m_forearmMeasured && m_set && m_set->restPose().size() == m_rig.bones.size()) {
        const std::vector<glm::mat4> rest = khy::poseToModel(m_rig, m_set->restPose());
        for (int i = 0; i < 2; ++i)
            m_forearmLen[i] = khy::forearmInHand(rest, boneNamed(m_rig, i == 0 ? "lowerarm_l" : "lowerarm_r"), m_handBone[i], m_forearmDir[i]);
        m_forearmMeasured = true;
    }
    static const bool oldElbowHint = std::getenv("KHY_OLD_ELBOW_HINT") != nullptr;
    for (int i = 0; i < 2 && m_forearmHint && !oldElbowHint; ++i) {
        frame.forearmInHand[i] = m_forearmDir[i];
        frame.forearmLength[i] = m_forearmLen[i];
    }
    // pinItem (the crowbar in a joint): the tool held still where the script put it, eased in and out.
    m_pinWeight = std::clamp(m_pinWeight + (m_pinOn ? 1.0f : -1.0f) * m_pinRate * m_dt, 0.0f, 1.0f);
    if (m_pinWeight > 0.0f) {
        frame.itemPin = &m_itemPin;
        frame.pinWeight = m_pinWeight * m_pinWeight * (3.0f - 2.0f * m_pinWeight);
    }
    const khy::TwoHandTargets tg = khy::twoHandTargets(m_twoHand, held, frame);
    // KHY_SWING_LOG=1: each frame of a two-handed swing (KHY_HOLD_LOG=1: also the carry), the swing's time
    // and twist, its grip (body axes: x right, z forward, from the feet) and where the shoulders and hands
    // are as drawn, with each hand's distance from its shoulder (D-51: this log found the chest turning the
    // wrong way; 2026-11-25 it found the run clip turning the shoulders 0.2 m back and forth).
    static const bool swingLog = std::getenv("KHY_SWING_LOG") != nullptr;
    if (swingLog && (m_twoHand.active() || std::getenv("KHY_HOLD_LOG"))) {
        const TwoHandSwing::Key k = m_twoHand.now();
        const glm::vec3 feet(toWorld[3]);
        const glm::vec3 flat(loco.facing().x, 0.0f, loco.facing().z);
        const glm::vec3 fwd = glm::dot(flat, flat) > 1e-6f ? glm::normalize(flat) : glm::vec3(0, 0, -1);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
        auto bodyOf = [&](const glm::vec3& w) { const glm::vec3 d = w - feet; return glm::vec3(glm::dot(d, right), d.y, glm::dot(d, fwd)); };
        const glm::vec3 hl = bodyOf(tg.hand[0]), hr = bodyOf(tg.hand[1]);
        const glm::vec3 sl = bodyOf(m_shoulderWorld[0]), sr = bodyOf(m_shoulderWorld[1]);
        khy::log::get("Player")->info("swing t {:.3f} tw {:.0f} kgrip ({:.3f},{:.3f},{:.3f}) shL ({:.3f},{:.3f},{:.3f}) shR ({:.3f},{:.3f},{:.3f}) hL ({:.3f},{:.3f},{:.3f}) {:.3f} hR ({:.3f},{:.3f},{:.3f}) {:.3f} reach {:.2f} yaw {:.2f} feet ({:.3f},{:.3f},{:.3f}) handR ({:.3f},{:.3f},{:.3f})",
            m_twoHand.t, k.twist, k.grip.x, k.grip.y, k.grip.z, sl.x, sl.y, sl.z, sr.x, sr.y, sr.z, hl.x, hl.y, hl.z, glm::length(hl - sl), hr.x, hr.y, hr.z, glm::length(hr - sr), m_armReach[0],
            glm::degrees(std::atan2(fwd.x, fwd.z)), feet.x, feet.y, feet.z, tg.hand[1].x, tg.hand[1].y, tg.hand[1].z);
    }
    m_held->posed = tg.itemWorld; // the tool is drawn as posed; the hands go to its grips as near as the arms reach
    // D-51: what was asked, for the pose check (model space).
    m_wanted = PoseCheck::Wanted{};
    m_wanted.forward = tg.forwardModel;
    m_wanted.up = tg.upModel;
    m_wanted.reached = m_twoHand.reached || !m_twoHand.active();
    m_wanted.at = m_twoHand.active() ? m_twoHand.t : -1.0f;
    m_wanted.tool = tg.toolModel;
    if (tg.raised >= 1.0f) { // the hands only count once it is up in them
        m_wanted.hand[0] = tg.handModel[0];
        m_wanted.hand[1] = tg.handModel[1];
    }
    // R11/B23: both hands are anchors on the item, so the arm solver may not move a hand off its grip to clear the
    // body (fast swing: the top hand aimed at the other arm for one frame was pushed 4 cm off it and back, 288 m/s^2);
    // it keeps the arms clear with the elbows. (poseHeld sets the default back each frame first.)
    m_ik.settings().avoid.maxShift = 0.0f;
    auto handTo = [&](int side) { m_ik.hand(side == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, tg.hand[side], tg.elbow[side], tg.handTurn[side]); };
    handTo(m_holdSide); // the top hand (D-51)
    if (tg.raised > 0.6f) handTo(1 - m_holdSide);
}

// Where the held thing is drawn: its place, scaled by setHeldScale about its grip (model space), so the palm stays put.
glm::mat4 PlayerBody::drawnHeld() const {
    if (m_heldScale == 1.0f || m_held->item.grips.empty()) return m_held->world;
    const glm::mat4& g = m_held->item.grips[0].frame;
    const glm::vec3 at(g[3]);
    return m_held->world * glm::translate(glm::mat4(1.0f), at) * glm::scale(glm::mat4(1.0f), glm::vec3(m_heldScale)) *
           glm::translate(glm::mat4(1.0f), -at);
}

std::optional<glm::mat4> PlayerBody::heldTransform() const {
    if (!m_held->model || !m_held->placed) return std::nullopt;
    return m_held->world;
}

bool PlayerBody::carryClearOff() {
    static const bool off = std::getenv("KHY_CARRY_CLEAR") && std::getenv("KHY_CARRY_CLEAR")[0] == '0';
    return off;
}

// Kreative Destruction, Kees 2026-12-15 23:16: the back grip as a backpack (the piece centred on the middle of the back, a
// little off it, the trunk hardly bent, the arms pointing down and back ~60 degrees below level at a fixed place, no
// chasing the piece's faces: "it doesn't really matter if the hands are not really aligned"), and under the arm as a
// hook (the upper arm straight down, the elbow at 90 degrees, the forearm level under the piece, the fist turned in).
// KHY_CARRY_POSE_1215=0: the poses before.
bool PlayerBody::carryPose1215() {
    static const bool on = !(std::getenv("KHY_CARRY_POSE_1215") && std::getenv("KHY_CARRY_POSE_1215")[0] == '0');
    return on;
}
// Kreative Destruction, Kees 2026-12-16 00:22: while a piece in both hands is picked up, the hands go side by side round
// the middle of its upper face (where it lies, found on its own box), the left one always left of the right one, instead of
// the carry's slots mapped back onto it as it lies (they could land at its far ends or crossed). Once it is up the slots
// are chosen as before. KHY_OPTION_GRIP_CENTRE=0: the slots from the start (before).
namespace {
bool gripCentreOn() {
    static const bool on = !(std::getenv("KHY_OPTION_GRIP_CENTRE") && std::getenv("KHY_OPTION_GRIP_CENTRE")[0] == '0');
    return on;
}
bool gripCentreKeepOn() {
    static const bool on = gripCentreOn() && !(std::getenv("KHY_OPTION_GRIP_CENTRE_KEEP") && std::getenv("KHY_OPTION_GRIP_CENTRE_KEEP")[0] == '0');
    return on;
}
bool gripUncrossOn() {
    static const bool on = !(std::getenv("KHY_OPTION_GRIP_UNCROSS") && std::getenv("KHY_OPTION_GRIP_UNCROSS")[0] == '0');
    return on;
}
} // namespace
float PlayerBody::backLeanDegrees() { return carryPose1215() ? kBackpackLeanDegrees : kBackLeanDegrees; }

// G240: the way out of the carried piece at a hand (world), as the palm is turned onto it in poseCarry.
glm::vec3 PlayerBody::carryClearOut(int side) const {
    const int i = side == 0 ? 0 : 1;
    if (m_faceOutSet[i] && m_carryBox) {
        const glm::vec3 o = glm::mat3(*m_carryBox) * m_faceOut[i];
        if (glm::dot(o, o) > 1e-6f) return glm::normalize(o);
    }
    const glm::vec3 f = m_carryFace[i];
    return glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f);
}

// G409: a leg in the air keeps its knee out of a piece carried in front (CarryKnees.h). On the clip's pose before the IK, so
// the foot lands where the turned leg puts it (a shorter step, the foot lock plants it there) and the IK keeps the knee
// where it is; a standing leg is left alone (its knee is where the hip and the planted foot put it).
void PlayerBody::carryKneesClear(khy::Pose& pose, const glm::vec3& facing, const glm::mat4& toWorld, bool ground, float dt) {
    const khy::CharacterIk::Settings::CarryKnees& set = m_ik.settings().carryKnees;
    const bool on = carryKneesEnvOn();
    const bool carrying = m_carryBox && !(m_held->model && !m_held->stowed) && glm::length(m_carryHalf) > 0.01f;
    glm::vec3 flat(facing.x, 0.0f, facing.z);
    // G409 r2 (BUILD 149e44c85: the "carry knees" stats line never showed): it was printed only for a carried model,
    // not for a carried piece (player.carry's crate). Counted here, on or off, so the before has its line too.
    if (carrying && ground && (m_statsOn || m_popLog)) ++m_carryBoxFrames;
    if (!on || !set.on || !carrying || !ground || glm::length(flat) < 1e-4f || pose.size() != m_rig.bones.size()) {
        m_carryKneeTurn[0] = m_carryKneeTurn[1] = 0.0f;
        return;
    }
    flat = glm::normalize(flat);
    if (!m_legChain[0].valid()) {
        m_legChain[0] = khy::findChain(m_rig, "thigh_l", "calf_l", "foot_l");
        m_legChain[1] = khy::findChain(m_rig, "thigh_r", "calf_r", "foot_r");
    }
    const glm::mat4 box = carrySurfaceBox();
    const glm::vec3 backWorld = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flat); // a + turn takes a knee ahead back and down
    std::vector<glm::mat4> now = khy::poseToModel(m_rig, pose);
    const glm::mat3 toModel = glm::inverse(glm::mat3(toWorld));
    for (int i = 0; i < 2; ++i) {
        const khy::TwoBoneChain& leg = m_legChain[i];
        if (!leg.valid()) continue;
        const bool standing = m_ik.footDown(i == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right); // last frame's
        const glm::vec3 hip(toWorld * now[static_cast<size_t>(leg.upper)][3]);
        const glm::vec3 knee(toWorld * now[static_cast<size_t>(leg.lower)][3]);
        const float want = carryKneeTurn(box, m_carryHalf, hip, knee, backWorld, set.margin, set.most);
        // G409 r2: a standing leg is left alone (its foot is planted), so a knee in the piece on it stays: counted, as
        // that is where the piece sits against the legs (a carry pose: Fix together in the editor), not this turn.
        if (standing && want >= 0.05f && (m_statsOn || m_popLog)) {
            ++m_carryStandKneeFrames;
            m_carryStandKneeMost = std::max(m_carryStandKneeMost, want);
        }
        const float need = standing ? 0.0f : want;
        m_carryKneeTurn[i] = std::min(carryKneeEase(m_carryKneeTurn[i], need, dt, set.letGo), std::max(0.0f, set.most));
        if (m_carryKneeTurn[i] < 0.05f) continue;
        // The thigh turned about the hip, what hangs from it with it (as poseStance's turn).
        const int b = leg.upper;
        const int parent = m_rig.bones[static_cast<size_t>(b)].parent;
        const glm::quat parentW = parent >= 0 ? glm::quat_cast(glm::mat3(now[static_cast<size_t>(parent)])) : glm::quat(1, 0, 0, 0);
        const glm::quat boneW = glm::quat_cast(glm::mat3(now[static_cast<size_t>(b)]));
        const glm::vec3 axis = glm::normalize(toModel * backWorld);
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(parentW) * glm::angleAxis(glm::radians(m_carryKneeTurn[i]), axis) * boneW);
        khy::updateModelBelow(m_rig, pose, b, now);
        ++m_carryKneeFrames;
        m_carryKneeMost = std::max(m_carryKneeMost, m_carryKneeTurn[i]);
    }
}

// G155 (Kees 2026-11-28: "the hands are fists"): carrying a piece, each hand opens (the fingers at rest) and its
// fingers close only until they touch the piece (khy::wrapFingers on its box): flat under a board, round its edge
// where they pass it. After the arm IK, on the pose as it will be drawn.
glm::mat4 PlayerBody::carrySurfaceBox() const {
    // KHY_CARRY_DRAWN=0: the box where the piece should be, as before G240 r3
    static const bool off = std::getenv("KHY_CARRY_DRAWN") && std::getenv("KHY_CARRY_DRAWN")[0] == '0';
    if (m_carryDrawnLocal && !off && m_models && m_instance != 0) return m_models->transform(m_instance) * *m_carryDrawnLocal;
    return m_carryBox.value_or(glm::mat4(1.0f));
}

khy::GripSurface PlayerBody::carrySurface(bool world) const {
    const glm::mat4 toModel = world ? glm::mat4(1.0f) : glm::inverse(m_models->transform(m_instance));
    khy::GripSurface surface;
    const glm::mat4 drawn = carrySurfaceBox(); // G240 r3: where the piece is drawn
    if (!m_carryHulls.empty()) { // the piece's own chunks (G163), moved with the box
        const glm::mat4 m = toModel * drawn;
        const glm::mat3 r(m);
        for (const khy::GripSurface::Hull& h : m_carryHulls) {
            khy::GripSurface::Hull mh;
            for (const khy::GripSurface::Plane& p : h.planes) mh.planes.push_back({ glm::vec3(m * glm::vec4(p.point, 1.0f)), glm::normalize(r * p.normal) });
            surface.hulls.push_back(std::move(mh));
        }
    } else {
        khy::GripSurface::Box b;
        b.frame = toModel * drawn;
        b.half = m_carryHalf;
        surface.boxes.push_back(b);
    }
    return surface;
}

void PlayerBody::carryFingers(khy::Pose& pose) {
    if (!m_carryBox || (m_held->model && !m_held->stowed) || !m_held->equip.valid()) {
        m_fingerPrev[0].clear();
        m_fingerPrev[1].clear();
        m_liftSet[0] = m_liftSet[1] = false;
        m_handDepth[0] = m_handDepth[1] = 0.0f;
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const khy::GripSurface surface = carrySurface();
    for (int side = carryHandFrom(); side < carryHandTo(); ++side) {
        const khy::HandRig& hand = m_held->equip.hand(side);
        if (!hand.valid()) continue;
        openFingers(pose, side);
        // Kees 2026-11-28 (the palm first, then the fingers): the open hand, straight from the wrist to the middle
        // fingertip, bends back at the wrist (never curls there) until its fingers are out of the piece, at most
        // m_palmLift degrees; the same chain solver as the fingers, with the wrist as its only moving joint.
        if (hand.finger[1][0] >= 0 && hand.finger[1][1] >= 0 && hand.finger[1][2] >= 0 && m_palmLift > 0.0f) {
            khy::BendChain palm;
            palm.bones = { hand.hand, hand.finger[1][0], hand.finger[1][1], hand.finger[1][2] };
            if (hand.finger[1][3] >= 0) palm.bones.push_back(hand.finger[1][3]);
            else palm.tipLength = hand.fingerTip[1];
            palm.hinges = { glm::cross(hand.fingers, hand.palmNormal) };
            palm.maxDegrees = { 0.0f, 0.0f, 0.0f, 0.0f };
            palm.extendDegrees = { m_palmLift };
            palm.radius = hand.fingerRadius;
            khy::BoneTRS& wrist = pose[static_cast<size_t>(hand.hand)];
            const glm::quat before = wrist.r;
            khy::conformChain(m_rig, pose, khy::poseToModel(m_rig, pose), palm, surface, 1.0f);
            // The lift is all or nothing on a thin edge too (the fingers just in or just out of it): the wrist flipped
            // 30-58 degrees frame to frame and the fingertips with it (carry_walk, KHY_CARRY_LOG=2). The lift turns at
            // most kLiftDegPerS toward this frame's answer.
            constexpr float kLiftDegPerS = 200.0f;
            glm::quat lift = glm::normalize(wrist.r * glm::inverse(before));
            if (m_liftSet[side]) {
                const glm::quat from = glm::dot(m_liftPrev[side], lift) < 0.0f ? -m_liftPrev[side] : m_liftPrev[side];
                const float ang = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(from, lift))));
                const float cap = glm::radians(kLiftDegPerS) * m_dt;
                if (ang > cap) lift = glm::normalize(glm::slerp(from, lift, cap / ang));
            }
            m_liftPrev[side] = lift;
            m_liftSet[side] = true;
            wrist.r = glm::normalize(lift * before);
        }
        // The thumb in beside the fingers (in the palm's plane, about its normal), so it lies along the piece
        // with them rather than standing up off the hand; then it closes onto the piece with the fingers.
        if (hand.thumb[0] >= 0 && hand.thumb[1] >= 0 && m_carryThumbAlong < 90.0f) {
            const std::vector<glm::mat4> w = khy::poseToModel(m_rig, pose);
            const auto rot = [](const glm::mat4& m) {
                return glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2]))));
            };
            const glm::quat handRot = rot(w[static_cast<size_t>(hand.hand)]);
            const glm::vec3 n = glm::normalize(handRot * hand.palmNormal);
            const glm::vec3 f = glm::normalize(handRot * hand.fingers);
            const int tipBone = hand.thumb[2] >= 0 ? hand.thumb[2] : hand.thumb[1];
            glm::vec3 d = glm::vec3(w[static_cast<size_t>(tipBone)][3]) - glm::vec3(w[static_cast<size_t>(hand.thumb[0])][3]);
            d -= n * glm::dot(d, n); // in the palm's plane
            if (glm::dot(d, d) > 1e-8f) {
                d = glm::normalize(d);
                const float now = std::acos(glm::clamp(glm::dot(d, f), -1.0f, 1.0f));
                const float want = glm::radians(m_carryThumbAlong);
                if (now > want) {
                    // about the palm's normal, the way that turns the thumb toward the fingers
                    const float sign = glm::dot(glm::cross(d, f), n) >= 0.0f ? 1.0f : -1.0f;
                    const glm::vec3 axis = n * sign;
                    const int parent = m_rig.bones[static_cast<size_t>(hand.thumb[0])].parent;
                    const glm::quat parentRot = parent >= 0 ? rot(w[static_cast<size_t>(parent)]) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                    khy::BoneTRS& bt = pose[static_cast<size_t>(hand.thumb[0])];
                    bt.r = glm::normalize(glm::angleAxis(now - want, glm::inverse(parentRot) * axis) * bt.r);
                }
            }
        }
        khy::wrapFingers(m_rig, pose, hand, surface, 1.0f, 0.6f);
        // Eased over frames (Kees 2026-11-30 11:47, "he breaks all his fingers"): the wrap is solved fresh each frame
        // and on a thin board it flipped between two answers frame to frame (the left index tip 17 cm back and forth,
        // carry_walk). The fingers now turn toward this frame's answer at kFingerRate.
        {
            constexpr float kFingerRate = 18.0f; // 1/s
            constexpr float kFingerMaxDegPerS = 240.0f; // a finger closes in about a third of a second
            std::vector<int> bones; // not the wrist: eased, it lagged the arm and the palm fix rang against it
            for (const auto& fing : hand.finger)
                for (const int b : fing)
                    if (b >= 0) bones.push_back(b);
            for (const int b : hand.thumb)
                if (b >= 0) bones.push_back(b);
            std::vector<glm::quat>& prev = m_fingerPrev[side];
            const float k = 1.0f - std::exp(-kFingerRate * m_dt);
            static const bool every = std::getenv("KHY_CARRY_LOG") && std::getenv("KHY_CARRY_LOG")[0] == '2';
            if (every && side == 0 && prev.size() == bones.size()) {
                const std::vector<glm::mat4> w = khy::poseToModel(m_rig, pose);
                static glm::quat lastWrist(1.0f, 0.0f, 0.0f, 0.0f);
                const glm::quat wr = glm::quat_cast(glm::mat3(w[static_cast<size_t>(hand.hand)]));
                float worstF = 0.0f;
                int worstB = -1;
                for (size_t j = 0; j < bones.size(); ++j) {
                    const float a = glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(prev[j], pose[static_cast<size_t>(bones[j])].r)))));
                    if (a > worstF) { worstF = a; worstB = bones[j]; }
                }
                khy::log::get("Player")->info("carry fingers left: wrist turned {:.1f} deg since last frame, a finger joint's wrap {:.1f} deg off last frame's ({})",
                                              glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(lastWrist, wr))))), worstF,
                                              worstB >= 0 ? m_rig.bones[static_cast<size_t>(worstB)].name : std::string("-"));
                lastWrist = wr;
            }
            std::vector<glm::quat> fresh(bones.size()); // this frame's wrap, before the ease (G240 r9)
            for (size_t j = 0; j < bones.size(); ++j) fresh[j] = pose[static_cast<size_t>(bones[j])].r;
            if (prev.size() == bones.size()) {
                for (size_t j = 0; j < bones.size(); ++j) {
                    glm::quat& r = pose[static_cast<size_t>(bones[j])].r;
                    const glm::quat from = glm::dot(prev[j], r) < 0.0f ? -prev[j] : prev[j];
                    // eased, and never faster than kFingerMaxDegPerS: on a thin edge the wrap is all or nothing (a
                    // finger that just misses the edge closes into a fist), and eased alone it still swung 60-90
                    // degrees a frame
                    const float ang = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(from, r))));
                    const float cap = glm::radians(kFingerMaxDegPerS) * m_dt;
                    const float step = ang > 1e-5f ? std::min(k, cap / ang) : 1.0f;
                    r = glm::normalize(glm::slerp(from, r, step));
                }
            }
            // G240 r9 (BUILD 4e75014fb, r8: 300 of the 337 lines over 10 mm were finger and thumb segments 10-36 mm in the
            // plank while it turned and rose, the palms on it): the ease kept a finger where it was while the piece came
            // through it. A finger the ease leaves deeper in the piece than this frame's wrap goes to the wrap at once (out
            // of the piece is never eased; closing still is). KHY_CARRY_FINGERS_OUT=0: before.
            static const bool fingersOut = !(std::getenv("KHY_CARRY_FINGERS_OUT") && std::getenv("KHY_CARRY_FINGERS_OUT")[0] == '0');
            if (fingersOut && prev.size() == bones.size()) {
                const auto chainDepth = [&](const std::vector<glm::mat4>& w, const int* chainBones, float tip) {
                    if (chainBones[0] < 0 || chainBones[1] < 0 || chainBones[2] < 0) return 0.0f;
                    const auto pos = [&](int b) { return glm::vec3(w[static_cast<size_t>(b)][3]); };
                    glm::vec3 q[4] = { pos(chainBones[0]), pos(chainBones[1]), pos(chainBones[2]), glm::vec3(0.0f) };
                    q[3] = chainBones[3] >= 0 ? pos(chainBones[3]) : q[2] + glm::normalize(q[2] - q[1]) * tip;
                    float most = 0.0f;
                    for (int j = 0; j < 3; ++j) most = std::max(most, khy::surfaceDepth({ q[j], q[j + 1], hand.fingerRadius }, surface));
                    return most;
                };
                const std::vector<glm::mat4> easedWorld = khy::poseToModel(m_rig, pose);
                std::vector<glm::quat> eased(bones.size());
                for (size_t j = 0; j < bones.size(); ++j) {
                    eased[j] = pose[static_cast<size_t>(bones[j])].r;
                    pose[static_cast<size_t>(bones[j])].r = fresh[j];
                }
                const std::vector<glm::mat4> freshWorld = khy::poseToModel(m_rig, pose);
                for (size_t j = 0; j < bones.size(); ++j) pose[static_cast<size_t>(bones[j])].r = eased[j];
                const auto takeFresh = [&](const int* chainBones) {
                    for (int c = 0; c < 4; ++c)
                        for (size_t j = 0; j < bones.size(); ++j)
                            if (chainBones[c] >= 0 && bones[j] == chainBones[c]) pose[static_cast<size_t>(bones[j])].r = fresh[j];
                };
                constexpr float kFingerOutBy = 0.002f; // m deeper than the wrap before it is taken at once
                for (int fi = 0; fi < 4; ++fi)
                    if (chainDepth(easedWorld, hand.finger[fi], hand.fingerTip[fi]) > chainDepth(freshWorld, hand.finger[fi], hand.fingerTip[fi]) + kFingerOutBy)
                        takeFresh(hand.finger[fi]);
                if (chainDepth(easedWorld, hand.thumb, hand.thumbTip) > chainDepth(freshWorld, hand.thumb, hand.thumbTip) + kFingerOutBy) takeFresh(hand.thumb);
            }
            prev.resize(bones.size());
            for (size_t j = 0; j < bones.size(); ++j) prev[j] = pose[static_cast<size_t>(bones[j])].r;
        }
    }
    const float us = std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - t0).count();
    m_carryClear.fingerUs += us;
    m_carryClear.fingerUsMax = std::max(m_carryClear.fingerUsMax, us);
    ++m_carryClear.fingerCalls;
    // Kees 2026-11-28 ("I still see clipping"): the hands' skin against the piece as drawn, every carry frame.
    const std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
    const auto at = [&](int b) { return glm::vec3(world[static_cast<size_t>(b)][3]); };
    static const bool inLog = std::getenv("KHY_CARRY_LOG") != nullptr;
    for (int side = carryHandFrom(); side < carryHandTo(); ++side) {
        const khy::HandRig& hand = m_held->equip.hand(side);
        m_handDepth[side] = 0.0f;
        if (!hand.valid()) continue;
        const auto chain = [&](const int* bones, float tip, const char* name) {
            if (bones[0] < 0 || bones[1] < 0 || bones[2] < 0) return;
            glm::vec3 p[4] = { at(bones[0]), at(bones[1]), at(bones[2]), glm::vec3(0.0f) };
            p[3] = bones[3] >= 0 ? at(bones[3]) : p[2] + glm::normalize(p[2] - p[1]) * tip;
            for (int j = 0; j < 3; ++j) {
                const float d = khy::surfaceDepth({ p[j], p[j + 1], hand.fingerRadius }, surface);
                if (j == 0) m_handDepth[side] = std::max(m_handDepth[side], d); // the bone the palm carries (G240)
                if (d > 0.0005f && inLog) khy::log::get("Player")->info("hand in piece: {} {} segment {} {:.1f} mm", side == 0 ? "left" : "right", name, j + 1, d * 1000.0f);
                if (d > m_carryClear.worstMm * 0.001f) { m_carryClear.worstMm = d * 1000.0f; m_carryClear.worstPart = fmt::format("{} {} segment {}", side == 0 ? "left" : "right", name, j + 1); }
                m_carryClear.frameMm = std::max(m_carryClear.frameMm, d * 1000.0f);
            }
        };
        static const char* kNames[4] = { "index", "middle", "ring", "pinky" };
        for (int f = 0; f < 4; ++f) chain(hand.finger[f], hand.fingerTip[f], kNames[f]);
        chain(hand.thumb, hand.thumbTip, "thumb");
        // The palm: from the wrist to the middle knuckle, as thick as the hand bone's line is from the palm's skin.
        if (hand.finger[1][0] >= 0) {
            const glm::vec3 w = at(hand.hand), k = at(hand.finger[1][0]);
            const glm::vec3 skin(world[static_cast<size_t>(hand.hand)] * hand.palm[3]);
            const glm::vec3 wk = k - w;
            const float t = glm::clamp(glm::dot(skin - w, wk) / std::max(1e-8f, glm::dot(wk, wk)), 0.0f, 1.0f);
            const float r = std::max(hand.fingerRadius, glm::length(skin - (w + wk * t)));
            const float d = khy::surfaceDepth({ w, k, r }, surface);
            m_handDepth[side] = std::max(m_handDepth[side], d);
            { // G240 r2: the palm as drawn, in the world, with the target it was drawn for (poseCarry's look ahead)
                const glm::mat4 toWorld = m_models->transform(m_instance);
                m_palmDrawn[side] = { glm::vec3(toWorld * glm::vec4(w, 1.0f)), glm::vec3(toWorld * glm::vec4(k, 1.0f)), r };
                m_palmDrawnFor[side] = m_carryHandAt[side];
                m_palmDrawnSet[side] = true;
            }
            if (d > 0.0005f && inLog) khy::log::get("Player")->info("hand in piece: {} palm {:.1f} mm (palm radius {:.0f} mm)", side == 0 ? "left" : "right", d * 1000.0f, r * 1000.0f);
            if (d > m_carryClear.worstMm * 0.001f) { m_carryClear.worstMm = d * 1000.0f; m_carryClear.worstPart = fmt::format("{} palm", side == 0 ? "left" : "right"); }
            m_carryClear.frameMm = std::max(m_carryClear.frameMm, d * 1000.0f);
        }
    }
    // Kees 2026-12-01 ("the forearms clip ... you are not letting the plank rest well on it"): the arms too, the upper arm
    // and the forearm as capsules (kForearmR, kUpperArmR: this mannequin's skin round the bone line) against the piece.
    for (int side = carryHandFrom(); side < carryHandTo(); ++side) {
        const int arms[2][3] = { { boneNamed(m_rig, "upperarm_l"), boneNamed(m_rig, "lowerarm_l"), boneNamed(m_rig, "hand_l") },
                                 { boneNamed(m_rig, "upperarm_r"), boneNamed(m_rig, "lowerarm_r"), boneNamed(m_rig, "hand_r") } };
        const int* a = arms[side];
        if (a[0] < 0 || a[1] < 0 || a[2] < 0) continue;
        const char* names[2] = { "upper arm", "forearm" };
        const float radius[2] = { kUpperArmR, kForearmR };
        for (int j = 0; j < 2; ++j) {
            // The forearm stops a hand's width short of the wrist: the palm and fingers are measured above.
            glm::vec3 from = at(a[j]), to = at(a[j + 1]);
            if (j == 1) to = from + (to - from) * 0.85f;
            const float d = khy::surfaceDepth({ from, to, radius[j] }, surface);
            if (d > 0.0005f && inLog) khy::log::get("Player")->info("arm in piece: {} {} {:.1f} mm", side == 0 ? "left" : "right", names[j], d * 1000.0f);
            if (d > m_carryClear.worstMm * 0.001f) { m_carryClear.worstMm = d * 1000.0f; m_carryClear.worstPart = fmt::format("{} {}", side == 0 ? "left" : "right", names[j]); }
            m_carryClear.armMm = std::max(m_carryClear.armMm, d * 1000.0f);
            m_carryClear.frameMm = std::max(m_carryClear.frameMm, d * 1000.0f);
        }
    }
    ++m_carryClear.frames;
    if (m_carryClear.frameMm > 0.5f) ++m_carryClear.inFrames;
    m_carryClear.frameMm = 0.0f;
}

// G155 (Kees 2026-11-28: "I have a very big problem with clipping"): the piece carried in both arms
// (carryBox). Before, CarryModule floated it 0.75 m past the chest with the arms hanging at the sides. Now
// each hand takes the side of the piece facing it, near the body's end of it, a little under its middle;
// a piece wider than the shoulders is held from under, the hands a shoulder apart. The elbows go out,
// back and down, as a person carrying a box holds them; the hands stay out of the piece (handKeepOut)
// and the body leans against its weight (holdSteady). Only with the hands free: nothing held, or the
// tool on the back.
// ---- Carry grips (Kees 2026-12-01: in front, under the arm, over the head; the one that clips least) ----------------

const char* PlayerBody::carryGripName(CarryGrip g) {
    switch (g) {
    case CarryGrip::Under: return "under";
    case CarryGrip::Top: return "top";
    case CarryGrip::Back: return "back";
    case CarryGrip::Front: break;
    }
    return "front";
}

std::optional<PlayerBody::CarryGrip> PlayerBody::carryGripNamed(const std::string& name) {
    for (int g = 0; g < kCarryGrips; ++g)
        if (name == carryGripName(static_cast<CarryGrip>(g))) return static_cast<CarryGrip>(g);
    return std::nullopt;
}

PlayerBody::BodyMeasures PlayerBody::bodyMeasures() const {
    BodyMeasures m;
    if (!m_models || m_instance == 0 || (m_bones.empty() && m_standPose.empty())) return m;
    // The drawn pose as it stands now: bone lengths and the trunk's heights do not change while carrying, and the
    // idle clip's own pose can carry a root offset of its own (KD's measured half height from it).
    // Without it the rest pose: the idle clip's own bones may come from another skeleton (KD's paid clips put the
    // shoulders 0.86 m up, the mesh's own at 1.46), the rest pose is the mesh's own.
    const std::vector<glm::mat4> model = m_bones.empty() ? khy::poseToModel(m_rig, m_set ? m_set->restPose() : m_standPose) : m_bones;
    // In the world, over the feet: the model's own axes and units may be anything (a Z-up FBX in centimetres).
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const float scale = glm::length(glm::vec3(toWorld[0]));
    const auto at = [&](const char* name, glm::vec3& out) {
        const int b = boneNamed(m_rig, name);
        if (b < 0 || size_t(b) >= model.size()) return false;
        out = glm::vec3(toWorld * model[size_t(b)][3]) - glm::vec3(toWorld[3]);
        return true;
    };
    // Heights from the soles: the instance's origin need not be at the feet (a model centred on its capsule).
    glm::vec3 foot, ball;
    float floorBias = 0.0f;
    if (at("ball_l", ball)) floorBias = ball.y - 0.03f * scale; // the ball joint sits about 3 cm over the sole
    else if (at("foot_l", foot)) floorBias = foot.y - 0.08f * scale; // the ankle about 8 cm
    const auto atFloor = [&](const char* name, glm::vec3& out) {
        if (!at(name, out)) return false;
        out.y -= floorBias;
        return true;
    };
    glm::vec3 ul, ur, ll, hl, head, pelvis;
    if (atFloor("upperarm_l", ul) && atFloor("upperarm_r", ur)) {
        m.shoulderY = 0.5f * (ul.y + ur.y);
        m.shoulderHalf = 0.5f * glm::length(ul - ur);
        m.chestHalf = std::max(0.08f, m.shoulderHalf - 0.03f); // the ribs inside the shoulder joints
    }
    if (at("upperarm_l", ul) && at("lowerarm_l", ll) && at("hand_l", hl)) {
        m.upperArm = glm::length(ll - ul);
        m.forearm = glm::length(hl - ll);
    }
    if (atFloor("head", head)) m.headTop = head.y + 0.16f * scale; // the head bone sits at the skull's base
    if (atFloor("pelvis", pelvis)) m.hipY = pelvis.y;
    return m;
}

bool PlayerBody::gripHand(CarryGrip grip, int side, const glm::mat4& box, const glm::vec3& half, const glm::vec3& feet, const glm::vec3& fwd,
                          glm::vec3& hand, glm::vec3& face, glm::vec3& pole) const {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(fwd, up);
    const float s = side == 0 ? -1.0f : 1.0f;
    const BodyMeasures m = bodyMeasures();
    const glm::vec3 c(box[3]);
    // The box's axes as the body sees them: the most upright one is its height, of the other two the one most across.
    glm::vec3 ax[3];
    for (int k = 0; k < 3; ++k) ax[k] = glm::normalize(glm::vec3(box[k]));
    int upK = 0;
    for (int k = 1; k < 3; ++k)
        if (std::abs(ax[k].y) > std::abs(ax[upK].y)) upK = k;
    int acrossK = (upK + 1) % 3, depthK = (upK + 2) % 3;
    if (std::abs(glm::dot(ax[depthK], right)) > std::abs(glm::dot(ax[acrossK], right))) std::swap(acrossK, depthK);
    const glm::vec3 upAx = ax[upK] * (ax[upK].y >= 0.0f ? 1.0f : -1.0f);
    const glm::vec3 acrossAx = ax[acrossK] * (glm::dot(ax[acrossK], right) * s >= 0.0f ? 1.0f : -1.0f); // toward this hand's side
    const glm::vec3 depthAx = ax[depthK] * (glm::dot(ax[depthK], fwd) >= 0.0f ? 1.0f : -1.0f);
    const float hU = half[upK], hA = half[acrossK], hD = half[depthK];
    const glm::vec3 shoulder = feet + up * m.shoulderY + right * (s * m.shoulderHalf);
    switch (grip) {
    case CarryGrip::Front: {
        // As poseCarry's own (a box by its sides, a flat piece or a wide one from under).
        const bool under = hU < 0.6f * hA ? hA > 0.14f : hA > 0.42f;
        const glm::vec3 nearSide = c - depthAx * std::max(0.0f, hD - 0.09f);
        if (!under) {
            hand = nearSide + acrossAx * hA - upAx * (0.25f * hU);
            face = acrossAx;
        } else {
            hand = nearSide + acrossAx * std::min(0.21f, hA) - upAx * hU;
            face = -upAx;
            float ahead = 0.0f, height = 0.0f;
            if (cradleElbow(c.y - hU - feet.y, ahead, height)) { // level forearms under it (cradleElbow)
                const glm::vec3 elbow = feet + up * height + right * (s * m.shoulderHalf) + fwd * ahead;
                hand = elbow + fwd * (0.98f * m.forearm) + up * (kForearmR - 0.025f); // the palm's face flush with the forearm's top
                pole = elbow - up * 0.15f;
                return true;
            }
        }
        pole = hand + right * (s * 0.25f) - fwd * 0.3f - up * 0.35f;
        return true;
    }
    case CarryGrip::Under: {
        if (side != m_carryUnderSide) return false; // that arm holds it (carryUnderSide); the other swings free
        const glm::vec3 outW = right * s; // out of the body on that side
        // The upper arm down its outer face, a little out, the forearm forward along it, the palm flat on that face ahead of
        // the hip: the piece pinned between the arm and the ribs. Never through it: the hand and the elbow stay an arm's
        // thickness outside the outer face.
        const glm::mat4 inv = glm::inverse(glm::mat4(glm::vec4(glm::normalize(glm::vec3(box[0])), 0.0f), glm::vec4(glm::normalize(glm::vec3(box[1])), 0.0f),
                                                     glm::vec4(glm::normalize(glm::vec3(box[2])), 0.0f), box[3]));
        const glm::vec3 outLocal = glm::vec3(inv * glm::vec4(outW, 0.0f));
        int outK = 0;
        for (int k = 1; k < 3; ++k)
            if (std::abs(outLocal[k]) > std::abs(outLocal[outK])) outK = k;
        const float outFace = half[outK]; // the outer face's distance from the middle
        const glm::vec3 outer = c + outW * outFace; // on the outer face, level with the middle
        if (carryPose1215()) {
            // The hook: the elbow straight under the shoulder (just outside the piece), the forearm level and forward
            // under its bottom edge, the palm up and the fist turned in. (carryPlace Under sets the piece on the forearm.)
            const glm::vec3 elbow = glm::vec3(outer.x, feet.y + m.shoulderY - m.upperArm, outer.z) + outW * (kForearmR + 0.01f);
            hand = elbow + fwd * (0.9f * m.forearm) - outW * 0.04f;
            face = -up; // under its bottom face: the palm up
            pole = elbow + outW * 0.4f - fwd * 0.3f - up * 0.2f;
            return true;
        }
        const float elbowDrop = 0.85f * m.upperArm;
        const float handY = m.shoulderY - elbowDrop - 0.04f; // the forearm about level, a little down
        const float ahead = std::min(0.85f * m.forearm, 0.24f);
        hand = glm::vec3(outer.x, feet.y + handY, outer.z) + outW * (kForearmR + 0.02f) + fwd * (ahead + 0.02f);
        hand.y = std::max(hand.y, c.y - hU + 0.04f); // on the piece, never under it
        face = -outW; // the palm in, flat on the face
        pole = shoulder + outW * (outFace + 0.8f) - up * elbowDrop - fwd * 0.10f; // the elbow out and a little back
        return true;
    }
    case CarryGrip::Back: {
        // Behind, under its bottom edge (as a board or a sack is carried on a bent back): the upper arms hang by the trunk,
        // the forearms reach back out of it, the palms up under the bottom face near the back, a little wider than the
        // shoulders. The first try reached over the shoulders for its top edge: the upper arms went through it (73 mm).
        const float lean = glm::radians(backLeanDegrees());
        if (carryPose1215()) {
            // The backpack: each arm from its shoulder down and back, kBackpackArmDegrees below level, a little bent; the
            // palm toward the piece behind. A fixed place on the body, not on the piece's faces.
            const glm::vec3 spineB = up * std::cos(lean) + fwd * std::sin(lean);
            const glm::vec3 shoulderAt = feet + up * m.hipY + spineB * (m.shoulderY - m.hipY) + right * (s * (m.shoulderHalf + 0.03f));
            const float a = glm::radians(kBackpackArmDegrees);
            const glm::vec3 armWay = glm::normalize(-up * std::sin(a) - fwd * std::cos(a) + right * (s * 0.12f));
            hand = shoulderAt + armWay * (0.9f * (m.upperArm + m.forearm));
            face = fwd; // the palm faces back, toward the piece
            pole = shoulderAt + armWay * m.upperArm - fwd * 0.3f + right * (s * 0.25f);
            return true;
        }
        const glm::vec3 spine = up * std::cos(lean) + fwd * std::sin(lean);
        const glm::vec3 out = -fwd * std::cos(lean) + up * std::sin(lean);
        const glm::mat3 r(glm::normalize(glm::vec3(box[0])), glm::normalize(glm::vec3(box[1])), glm::normalize(glm::vec3(box[2])));
        const glm::mat3 toLocal = glm::transpose(r);
        const auto most = [&](const glm::vec3& way, float& sign) {
            const glm::vec3 l = toLocal * way;
            int k = 0;
            for (int a = 1; a < 3; ++a)
                if (std::abs(l[a]) > std::abs(l[k])) k = a;
            sign = l[k] >= 0.0f ? 1.0f : -1.0f;
            return k;
        };
        float downS = 1.0f, acrossS = 1.0f, outS = 1.0f;
        const int downK = most(-spine, downS), acrossK2 = most(right * s, acrossS), outK = most(out, outS);
        glm::vec3 local(0.0f);
        local[downK] = downS * half[downK];
        local[acrossK2] = acrossS * std::min(std::max(0.0f, half[acrossK2] - 0.03f), m.shoulderHalf + 0.05f);
        local[outK] = -outS * std::max(0.0f, half[outK] - 0.04f); // by the inner face (the back)
        hand = c + r * local;
        face = -spine; // the bottom face's way: the palm up under it
        const glm::vec3 leaned = feet + up * m.hipY + spine * (m.shoulderY - m.hipY) + right * (s * m.shoulderHalf);
        pole = leaned - spine * 0.35f + right * (s * 0.15f) + fwd * 0.10f; // the elbows down by the trunk, a little out
        return true;
    }
    case CarryGrip::Top: {
        // On the raised palms under it, a little narrower than the shoulders' width apart, by the middle of its depth.
        const float apart = std::min(std::max(0.05f, hA - 0.04f), m.shoulderHalf + 0.08f);
        hand = c + acrossAx * apart - upAx * hU;
        face = -upAx;
        pole = hand + right * (s * 0.4f) + fwd * 0.15f - up * 0.35f; // the elbows out to the sides and a little forward
        return true;
    }
    }
    return false;
}

float PlayerBody::cradleBottomY() const {
    const BodyMeasures m = bodyMeasures();
    const float drop = std::sqrt(std::max(0.0f, m.upperArm * m.upperArm - kCradleElbowAhead * kCradleElbowAhead));
    return m.shoulderY - drop + kForearmR;
}

bool PlayerBody::cradleElbow(float bottomY, float& ahead, float& height) const {
    const BodyMeasures m = bodyMeasures();
    height = bottomY - kForearmR; // the forearm's axis under the bottom face
    const float drop = m.shoulderY - height;
    if (drop <= 0.0f || drop >= m.upperArm) return false;
    ahead = std::sqrt(m.upperArm * m.upperArm - drop * drop);
    return true;
}

PlayerBody::CarryPlace PlayerBody::carryPlace(CarryGrip grip, const glm::vec3& sortedHalf, const glm::vec3& feet, const glm::vec3& facing) const {
    CarryPlace p;
    p.set = grip != CarryGrip::Front;
    glm::vec3 f(facing.x, 0.0f, facing.z);
    f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(f, up);
    const BodyMeasures m = bodyMeasures();
    const float hMid = sortedHalf.y, hThin = sortedHalf.z; // (the longest side only sets which way it lies)
    p.way[0] = right;
    p.way[1] = f;
    p.way[2] = up;
    if (grip == CarryGrip::Front) {
        // Cradled: only a flat piece too wide for its sides (as poseCarry decides: thinner than 0.6 of its width).
        const float hLong = sortedHalf.x;
        static const bool noCradle = std::getenv("KHY_NO_CRADLE") != nullptr; // the old hold at the fingertips, for proofs
        if (noCradle || hThin >= 0.6f * hLong || hLong <= kFlatSide) return p;
        // Its longest side across, flat; the elbows just ahead of the belly (the upper arms a little forward, so the
        // near edge clears it), the forearms level under it from there: the bottom face rests on both forearms and both
        // palms. The deeper side runs along the forearms.
        const float bottom = cradleBottomY();
        p.set = true;
        p.way[0] = right;
        p.way[1] = f;
        p.way[2] = up;
        p.middle = feet + up * (bottom + hThin) + f * (kCradleElbowAhead + 0.01f + hMid);
        return p;
    }
    if (grip == CarryGrip::Under) {
        // On edge along the right side: the longest side along the walk, the thinnest across, its top in the armpit (14 cm
        // under the shoulder joint), its inner face against the ribs (narrower there than at the shoulders), so the upper
        // arm, a little out, presses it in (the first try, at the shoulders' width, put the plank where the arm hangs: 72 mm).
        p.way[0] = f;
        p.way[1] = up;
        p.way[2] = right;
        const float top = m.shoulderY - 0.18f;
        const glm::vec3 out = m_carryUnderSide == 0 ? -right : right; // under the arm carryUnderSide says
        p.way[2] = out;
        p.middle = feet + out * (m.chestHalf - 0.02f + hThin) + up * (top - hMid) + f * 0.05f;
        if (carryPose1215()) // on the hooked forearm (gripHand Under): its bottom edge on the forearm, level with the elbow
            p.middle = feet + out * (m.chestHalf - 0.02f + hThin) + up * (m.shoulderY - m.upperArm + kForearmR + hMid) + f * 0.12f;
    } else if (grip == CarryGrip::Top) {
        // Flat over the head: the longest side across, the thinnest up; its bottom on the palms of arms nearly straight up,
        // never lower than a hand over the head.
        const float bottom = std::max(m.headTop + 0.06f, m.shoulderY + 0.92f * (m.upperArm + m.forearm));
        p.middle = feet + up * (bottom + hThin) + f * 0.04f;
    } else if (grip == CarryGrip::Back) {
        // On the upper back of a trunk bent kBackLeanDegrees forward about the hips: its thinnest side out of the back, its
        // middle side up along the spine, the longest across; its lower part on the shoulder blades, the top over the neck.
        const float lean = glm::radians(backLeanDegrees());
        const glm::vec3 spine = up * std::cos(lean) + f * std::sin(lean);      // hips to the neck, bent
        const glm::vec3 out = -f * std::cos(lean) + up * std::sin(lean);       // out of the back
        const glm::vec3 shoulders = feet + up * m.hipY + spine * (m.shoulderY - m.hipY);
        constexpr float kBackHalfDepth = 0.11f; // the spine to the skin of the upper back
        p.way[0] = right;
        p.way[1] = spine;
        p.way[2] = out;
        constexpr float kBladesBelow = 0.25f;   // the shoulder blades' lower edge, below the shoulders along the spine
        p.middle = shoulders + spine * (hMid - kBladesBelow) + out * (kBackHalfDepth + hThin);
        if (carryPose1215()) { // the backpack: its middle on the middle of the back, kBackpackGap off it
            const glm::vec3 midBack = feet + up * m.hipY + spine * (0.6f * (m.shoulderY - m.hipY));
            p.middle = midBack + out * (kBackHalfDepth + kBackpackGap + hThin);
        }
    } else {
        p.middle = feet + up * 1.12f + f * (0.28f + hMid); // a stand-in: the game places Front itself
    }
    return p;
}

namespace {
// A box's signed distance (inside negative) at p (box: world axes as columns, unit or scaled, and its middle; half: its half sizes).
float boxDistance(const glm::mat4& box, const glm::vec3& half, const glm::vec3& p) {
    glm::vec3 q;
    for (int k = 0; k < 3; ++k) {
        const glm::vec3 ax = glm::normalize(glm::vec3(box[k]));
        q[k] = std::abs(glm::dot(p - glm::vec3(box[3]), ax)) - half[k];
    }
    return glm::length(glm::max(q, glm::vec3(0.0f))) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
}
// How deep a capsule (a to b, radius r) is in the box: its deepest of nine points along it.
float capsuleDepth(const glm::mat4& box, const glm::vec3& half, const glm::vec3& a, const glm::vec3& b, float r) {
    float worst = 0.0f;
    for (int i = 0; i <= 8; ++i) worst = std::max(worst, r - boxDistance(box, half, glm::mix(a, b, float(i) / 8.0f)));
    return worst;
}
// The elbow of a two-bone arm from `shoulder` to `wrist` (bones l1, l2) bent toward `pole`; `short_` how far the wrist is
// past its reach.
glm::vec3 elbowToward(const glm::vec3& shoulder, const glm::vec3& wrist, const glm::vec3& pole, float l1, float l2, float& short_) {
    const glm::vec3 to = wrist - shoulder;
    const float dist = glm::length(to);
    short_ = std::max(0.0f, dist - (l1 + l2));
    if (dist < 1e-4f) return shoulder + glm::vec3(0.0f, -l1, 0.0f);
    const glm::vec3 dir = to / dist;
    const float d = std::min(dist, l1 + l2 - 1e-4f);
    const float a = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    const float h = std::sqrt(std::max(0.0f, l1 * l1 - a * a));
    glm::vec3 side = (pole - shoulder) - dir * glm::dot(pole - shoulder, dir);
    side = glm::length(side) > 1e-5f ? glm::normalize(side) : glm::vec3(0.0f, -1.0f, 0.0f);
    return shoulder + dir * a + side * h;
}
} // namespace

PlayerBody::CarryGrip PlayerBody::chooseCarryGrip(const glm::vec3& sortedHalf, const glm::mat4& frontBox, const glm::vec3& frontHalf, const glm::vec3& feet, const glm::vec3& facing,
                                                  float scoresMm[kCarryGrips]) const {
    glm::vec3 f(facing.x, 0.0f, facing.z);
    f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(f, up);
    const BodyMeasures m = bodyMeasures();
    khy::log::get("Player")->info("carry grip body: shoulders {:.2f} m up, {:.2f} apart, arm {:.2f} + {:.2f}, head top {:.2f}, hips {:.2f}", m.shoulderY,
                                  2.0f * m.shoulderHalf, m.upperArm, m.forearm, m.headTop, m.hipY);
    // Front holds on a tie, then under the arm: over the head costs a little (kTopCost) as it hides the view ahead.
    // On the back costs the most: bent over, a body carries only what it must so (Kees's photos: a sack, a stone).
    constexpr float kUnderCost = 2.0f, kTopCost = 6.0f, kBackCost = 8.0f; // mm
    CarryGrip best = CarryGrip::Front;
    float bestScore = 1e9f;
    for (int g = 0; g < kCarryGrips; ++g) {
        const CarryGrip grip = static_cast<CarryGrip>(g);
        glm::mat4 box = frontBox;
        glm::vec3 half;
        const CarryPlace p = carryPlace(grip, sortedHalf, feet, f);
        if (!p.set) { // the game's own place in front
            half = frontHalf;
        } else {
            box = glm::mat4(1.0f);
            for (int k = 0; k < 3; ++k) box[k] = glm::vec4(p.way[k], 0.0f);
            box[3] = glm::vec4(p.middle, 1.0f);
            half = sortedHalf;
        }
        float worst = 0.0f;
        std::vector<khy::CarryCapsule> body;
        float reachShort = 0.0f;
        static const bool noFit = std::getenv("KHY_NO_CARRY_FIT") != nullptr; // the old box check alone, for proofs
        // Bent forward under a piece on the back: the shoulders, chest and head too.
        const float lean = grip == CarryGrip::Back ? glm::radians(backLeanDegrees()) : 0.0f;
        const glm::vec3 spine = up * std::cos(lean) + f * std::sin(lean);
        const glm::vec3 hips = feet + up * m.hipY;
        for (int side = 0; side < 2; ++side) {
            glm::vec3 hand, face, pole;
            if (!gripHand(grip, side, box, half, feet, f, hand, face, pole)) {
                // A free arm hangs at the side: only the chest and head below can touch the piece.
                continue;
            }
            const float s = side == 0 ? -1.0f : 1.0f;
            const glm::vec3 shoulder = hips + spine * (m.shoulderY - m.hipY) + right * (s * m.shoulderHalf);
            // The wrist a palm's thickness out of the face, the forearm stopping short of it (the palm itself touches).
            const glm::vec3 wrist = hand + face * 0.03f;
            float shortBy = 0.0f;
            const glm::vec3 elbow = elbowToward(shoulder, wrist, pole, m.upperArm, m.forearm, shortBy);
            worst = std::max(worst, capsuleDepth(box, half, shoulder, elbow, kUpperArmR));
            worst = std::max(worst, capsuleDepth(box, half, elbow, glm::mix(elbow, wrist, 0.85f), kForearmR));
            worst = std::max(worst, shortBy);
            reachShort = std::max(reachShort, shortBy); // past reach: as bad as that deep a clip
            const char* sideName = side == 0 ? "left " : "right ";
            body.push_back({ shoulder, elbow, kUpperArmR, grip == CarryGrip::Under, std::string(sideName) + "upper arm" });
            body.push_back({ elbow, glm::mix(elbow, wrist, 0.85f), kForearmR, true, std::string(sideName) + "forearm" });
            body.push_back({ wrist, hand, 0.022f, true, std::string(sideName) + "palm" });
            if (grip == CarryGrip::Back) body.push_back({ shoulder - right * (s * 0.08f), shoulder, 0.06f, true, std::string(sideName) + "shoulder" });
        }
        // The chest (hips to the base of the neck) and the head.
        worst = std::max(worst, capsuleDepth(box, half, hips, hips + spine * (m.shoulderY - 0.05f - m.hipY), m.chestHalf));
        worst = std::max(worst, capsuleDepth(box, half, hips + spine * (m.headTop - 0.12f - m.hipY), hips + spine * (m.headTop - 0.10f - m.hipY), 0.11f));
        // The chest is wider than it is deep: two capsules side by side, each as thick as the chest front to back
        // (kChestDepthHalf), together as wide as chestHalf. One capsule of radius chestHalf bulged 5 cm out in front.
        {
            const float r = std::min(kChestDepthHalf, m.chestHalf);
            const glm::vec3 chestTop = hips + spine * (m.shoulderY - 0.05f - m.hipY);
            for (const float s : { -1.0f, 1.0f }) {
                const glm::vec3 off = right * (s * (m.chestHalf - r));
                body.push_back({ hips + off, chestTop + off, r, false, s < 0.0f ? "chest left" : "chest right" });
            }
        }
        body.push_back({ hips + spine * (m.headTop - 0.12f - m.hipY), hips + spine * (m.headTop - 0.10f - m.hipY), 0.11f, false, "head" });
        // RIL's carry fit (khy/CarryFit.h, the contact theory thread): true depth in thin pieces, and the spots it rests on
        // (palms, forearms; the upper arm under the arm, the shoulders on the back). Its score, plus the grip's own cost.
        const khy::CarryHull hull = khy::carryBox(half);
        glm::mat4 place = box;
        for (int k = 0; k < 3; ++k) place[k] = glm::vec4(glm::normalize(glm::vec3(box[k])), 0.0f);
        const khy::CarryFit fit = khy::fitGrip(std::span<const khy::CarryHull>(&hull, 1), place, body);
        khy::log::get("Player")->info("carry fit {}: deepest {:.1f} mm ({}), {} parts clip, rests on {} parts, overhang {:.0f} mm, score {:.1f} (old box check {:.1f} mm)",
                                      carryGripName(grip), fit.deepest * 1000.0f, fit.worstPart.empty() ? "-" : fit.worstPart, fit.clippedParts, fit.restParts,
                                      fit.overhang * 1000.0f, fit.score, worst * 1000.0f);
        const float score = (noFit ? worst * 1000.0f : fit.score + reachShort * 1000.0f) + (grip == CarryGrip::Under ? kUnderCost : grip == CarryGrip::Top ? kTopCost
                                               : grip == CarryGrip::Back ? kBackCost : 0.0f);
        if (scoresMm) scoresMm[g] = score;
        if (score < bestScore) {
            bestScore = score;
            best = grip;
        }
    }
    return best;
}

glm::mat4 PlayerBody::reverseGrip(float t) const {
    if (t <= 0.0f || m_held->item.grips.empty()) return glm::mat4(1.0f);
    const glm::mat4& g = m_held->item.grips[0].frame;
    return g * glm::rotate(glm::mat4(1.0f), glm::radians(180.0f) * std::min(t, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::inverse(g);
}

void PlayerBody::poseCarry(const khy::Locomotion& loco) {
    m_carryContact = false;
    m_ik.settings().arm.supination = -1.0f; // as the rest of the time, unless held from under (below)
    if (!m_carryBox) {
        m_carryAcrossK = m_carryUpK = -1;
        m_carrySlotSet[0] = m_carrySlotSet[1] = false;
        return;
    }
    if (m_held->model && !m_held->stowed) return; // a tool in the hands: CarryModule never carries then
    using State = khy::Locomotion::State;
    if (loco.state() != State::Ground && loco.state() != State::Air) return;
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const glm::vec3 feet(toWorld[3]);
    if (m_carryBoxLocal) m_carryBox = toWorld * *m_carryBoxLocal; // where the body is now (G163)
    const glm::mat4& realBox = *m_carryBox;
    m_carryPosedBox = realBox;
    const glm::vec3 c(realBox[3]);
    // G240 r8 (BUILD a8252948f: a 2 m plank standing on its edge; the "flat, wide: from under" rule read the box as it
    // stood and put both slots under its bottom edge, in the ground; the palms stopped 15-65 cm short and the plank then
    // turned flat through the fingers, 300 lines of fingers 10-36 mm in it): while it is picked up, the hands' places
    // are chosen on the piece turned as it will be held (box), and toReal takes them onto it as it lies (realBox).
    glm::mat4 box = realBox;
    glm::mat3 toReal(1.0f);
    if (m_carryHoldTurn) {
        box = glm::mat4(glm::mat3_cast(*m_carryHoldTurn));
        box[3] = realBox[3];
        toReal = glm::mat3(realBox) * glm::transpose(glm::mat3(box));
    }
    // The way to the piece (it swings round the body when you turn, CarryModule), else the facing. Under the arm, over
    // the head or on the back the piece is not ahead: the facing (the way to a piece under the right arm pointed the
    // hands a quarter turn round, 1 m out to the side).
    glm::vec3 fwd = c - feet;
    fwd.y = 0.0f;
    if (glm::dot(fwd, fwd) < 0.01f || m_carryGrip != CarryGrip::Front) fwd = loco.facing();
    fwd.y = 0.0f;
    if (glm::dot(fwd, fwd) < 1e-6f) return;
    fwd = glm::normalize(fwd);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::cross(fwd, up);
    constexpr float kSideMax = 0.42f;  // m: a box wider than this either side of the middle is held from under
    constexpr float kUnderApart = 0.21f; // m either side of the middle, held from under
    constexpr float kGrip = 0.09f;     // m in from the near end along the facing (further out the arms fall short: palms 12-17 cm off)
    // Kees 2026-11-29 ("the left hand has taken a completely different rotation, while it should have detected the
    // same surface"): a piece turned a little off square (it swings as you turn: a 2 m plank 24 degrees round reaches
    // 0.4 m further across and 0.6 m further along than it is wide), so hands put at that reach held the air beside it.
    // The hands go on the piece's own faces: its most upright axis is its height, of the other two the one most across
    // the body is its width, the third its depth from the body. Narrow: both hands on the two side faces, near the
    // body's side of it; wide: under it, a shoulder apart.
    int upK = 0;
    const auto upness = [&](int k) { return std::abs(glm::dot(glm::normalize(glm::vec3(box[k])), up)); };
    for (int k = 1; k < 3; ++k)
        if (upness(k) > upness(upK)) upK = k;
    if (m_carryUpK >= 0 && upK != m_carryUpK && upness(upK) < upness(m_carryUpK) + 0.25f) upK = m_carryUpK; // sticky too
    if (upK != m_carryUpK) m_carryAcrossK = -1;
    m_carryUpK = upK;
    int acrossK = (upK + 1) % 3, depthK = (upK + 2) % 3;
    // Sticky: a piece turning through 45 degrees to the body (as it comes up off the ground) would swap which side is
    // across with every wobble, and the hands with it (the carry_pickup test: the plank stepped 17 cm in one frame).
    const float acrossNow = std::abs(glm::dot(glm::normalize(glm::vec3(box[acrossK])), right));
    const float depthNow = std::abs(glm::dot(glm::normalize(glm::vec3(box[depthK])), right));
    constexpr float kSticky = 0.25f;
    const bool swap = m_carryAcrossK == acrossK ? depthNow > acrossNow + kSticky
                    : m_carryAcrossK == depthK ? !(acrossNow > depthNow + kSticky)
                                               : depthNow > acrossNow;
    if (swap) std::swap(acrossK, depthK);
    m_carryAcrossK = acrossK;
    const glm::vec3 upAx = glm::normalize(glm::vec3(box[upK])) * (glm::dot(glm::vec3(box[upK]), up) >= 0.0f ? 1.0f : -1.0f);
    const glm::vec3 acrossAx = glm::normalize(glm::vec3(box[acrossK]));
    const glm::vec3 depthAx = glm::normalize(glm::vec3(box[depthK])) * (glm::dot(glm::vec3(box[depthK]), fwd) >= 0.0f ? 1.0f : -1.0f);
    const float hU = m_carryHalf[upK], hA = m_carryHalf[acrossK], hD = m_carryHalf[depthK];
    const glm::vec3 nearSide = c - depthAx * std::max(0.0f, hD - kGrip); // kGrip in from the side nearest the body
    // PC check 2026-11-30 (kd-carry-pc-hands-on-top.png): a flat board wider than the shoulders' reach round it, held by
    // its side edges, had the forearms and fingers through its top face (the elbows are above it, the hands at its
    // edges, the forearms cross the top). A flat piece (thinner than it is wide) wider than kFlatSide either side is
    // held from under; a box (as tall as wide) keeps its sides.
    // A box (as tall as it is wide) is held by its sides up to kSideMax, the arms spread round it as a person carries a
    // moving box (PC check 2026-12-01: with kSideMax 0.30 Chaos Buddies' 0.7 m crate was held from under, both hands on
    // its near face); only a wider one goes under.
    const bool flat = hU < 0.6f * hA;
    const bool under = m_carryHands == 2 && (flat ? hA > kFlatSide : hA > kSideMax);
    const int faceK = !under ? acrossK : upK;
    std::optional<khy::GripSurface> surfaceWorld; // G240 r2: the piece where it is this frame, world (made when needed)
    // Never crossed (Kees 2026-12-16 00:22, KD): the slots are chosen once, and with the quick pick (CarryModule) there is
    // no bend for the centre grip above to set them, so a piece taken up turned had the left hand on its right end and
    // the arms crossed. Once both are set, a left slot that lies to the right of the right one (along the body's right)
    // trades places with it. KHY_OPTION_GRIP_UNCROSS=0: as before.
    if (m_carryHands == 2 && m_carrySlotSet[0] && m_carrySlotSet[1] && gripUncrossOn()) {
        const glm::vec3 l(realBox * glm::vec4(m_carrySlotEased[0], 1.0f)), r(realBox * glm::vec4(m_carrySlotEased[1], 1.0f));
        if (glm::dot(l - r, right) > 0.02f) std::swap(m_carrySlotEased[0], m_carrySlotEased[1]);
    }
    for (int i = carryHandFrom(); i < carryHandTo(); ++i) {
        const auto side = static_cast<khy::CharacterIk::Side>(i);
        const float s = side == khy::CharacterIk::Left ? -1.0f : 1.0f;
        const glm::vec3 toSide = acrossAx * (glm::dot(acrossAx, right) * s >= 0.0f ? 1.0f : -1.0f);
        glm::vec3 hand, face; // face: the way out of the piece where the hand is on it
        glm::vec3 pole(0.0f); // the elbow's pole: gripHand's (ownPole), else the carry's own below
        bool ownPole = false;
        m_carryUnder = m_carryGrip == CarryGrip::Front ? under : m_carryGrip == CarryGrip::Top;
        if (m_carryUnder) m_ik.settings().arm.supination = m_carrySupination; // palms up under it
        if (m_carryGrip != CarryGrip::Front) {
            // Under the arm or over the head (carryGrip): where gripHand says, the elbow toward its pole.
            if (!gripHand(m_carryGrip, i, box, m_carryHalf, feet, fwd, hand, face, pole)) continue;
            ownPole = true;
            if (face.y < -0.5f) m_ik.settings().arm.supination = m_carrySupination; // palm up under its bottom edge
        } else if (m_carryHands == 1) {
            // One hand (Kees 2026-11-30: "one slot if hand-sized, or long but light"): the piece stands on edge beside
            // the right leg (CarryModule), the palm on its top edge, the fingers over its far side and the thumb on the
            // near one, like a briefcase's handle.
            hand = c + upAx * hU;
            face = upAx;
        } else if (!m_carryUnder) {
            hand = nearSide + toSide * hA - upAx * (0.25f * hU);
            face = toSide;
        } else {
            hand = nearSide + toSide * kUnderApart - upAx * hU;
            face = -upAx;
            // A flat piece at a level forearm's height (CarryPlace Front): on both forearms and palms, the wrists
            // straight (Kees 2026-12-01; held at the fingertips, the forearms rose into it, 54-63 mm).
            // Only where carryPlace(Front) put it (a game that places the piece itself keeps its own hold).
            const float cradleBottom = cradleBottomY();
            if (flat && !std::getenv("KHY_NO_CRADLE") && std::abs(c.y - hU - feet.y - cradleBottom) < 0.05f) {
                glm::vec3 g, gf, gp;
                if (gripHand(CarryGrip::Front, i, box, m_carryHalf, feet, fwd, g, gf, gp) && gf.y < -0.5f) {
                    hand = g;
                    pole = gp;
                    ownPole = true;
                }
            }
        }
        // (picked up: side by side round the middle of its upper face, gripCentreOn above)
        const bool centreGrip = m_carryHoldTurn && m_carryHands == 2 && m_carryGrip == CarryGrip::Front && gripCentreOn();
        if (centreGrip) {
            glm::vec3 ax[3];
            for (int k = 0; k < 3; ++k) ax[k] = glm::normalize(glm::vec3(realBox[k]));
            int topK = 0;
            for (int k = 1; k < 3; ++k)
                if (std::abs(ax[k].y) > std::abs(ax[topK].y)) topK = k;
            const glm::vec3 n = ax[topK] * (ax[topK].y >= 0.0f ? 1.0f : -1.0f);
            glm::vec3 across = right - n * glm::dot(right, n); // the body's right, on that face
            across = glm::length(across) > 1e-4f ? glm::normalize(across) : right;
            float reach = 1e3f; // how far along `across` the face goes from its middle
            for (int k = 0; k < 3; ++k)
                if (k != topK) reach = std::min(reach, m_carryHalf[k] / std::max(std::abs(glm::dot(ax[k], across)), 1e-3f));
            constexpr float kCentreApart = 0.18f; // m either side of the middle
            hand = c + n * m_carryHalf[topK] + across * (s * std::min(kCentreApart, 0.85f * reach));
            face = n;
            ownPole = false;
            // Kept once it is up (KD, 16 Dec: the quick pick bends for a moment only, and then the slots were chosen
            // afresh at the piece's ends, so the centre grip never showed): the slot is taken from here, on the piece.
            // KHY_OPTION_GRIP_CENTRE_KEEP=0: chosen afresh once up (chunk B).
            if (gripCentreKeepOn()) {
                m_carrySlotEased[i] = glm::vec3(glm::inverse(realBox) * glm::vec4(hand, 1.0f));
                m_carrySlotSet[i] = true;
                m_carryRegripFrames = 0; // (a regrip still counting would choose them afresh the frame it is up)
            }
        }
        // Where it holds the piece is chosen once, when it is picked up, and kept on the piece from then on (Kees
        // 2026-11-30: "determine it once and then grab it, not every frame"; re-chosen every frame the hands crawled
        // over the piece into impossible poses). The box is the piece's place in front of the body (CarryModule), so
        // the slot stays where the hands can hold it as the body walks and turns.
        if (!centreGrip) {
            if (!m_carrySlotSet[i] || m_carryRegripFrames > 0) m_carrySlotEased[i] = glm::vec3(glm::inverse(box) * glm::vec4(hand, 1.0f));
            m_carrySlotSet[i] = true;
            if (i == 1 && m_carryRegripFrames > 0) --m_carryRegripFrames;
            hand = glm::vec3(realBox * glm::vec4(m_carrySlotEased[i], 1.0f)); // (the slot is on the piece: its own frame)
            face = toReal * face;
        }
        m_carryFace[i] = face; // the face this hand holds (CarryModule measures the drawn faces that way only)
        // Where the piece's drawn face really is (CarryModule, G163). Its game measures the faces of its own front hold:
        // under the arm, over the head or on the back it read 0.14-0.5 m and threw the hand off the piece (KD, carry_poses),
        // so there only a fix of a few cm counts.
        if (!centreGrip && (m_carryGrip == CarryGrip::Front || glm::length(m_surfaceFix[i]) < 0.03f)) hand += m_surfaceFix[i];
        // (the carry's first frame: no palm drawn on the piece yet to measure, so the hand comes in from a palm's thickness
        // off the face and settles onto it: g38's first frame had the palms 42-44 mm in)
        const bool fixedHands = centreGrip || (carryPose1215() && (m_carryGrip == CarryGrip::Back || m_carryGrip == CarryGrip::Under)); // backpack, hook, picking: no chasing the faces
        if (!m_clearStarted[i] && !carryClearOff() && !fixedHands) m_clearOut[i] = std::max(m_clearOut[i], starter::kCarryClearFirst);
        if (!centreGrip) m_clearStarted[i] = true; // (the first carried frame after a centre grip still comes in off the face)
        if (!fixedHands) hand += carryClearOut(i) * m_clearOut[i]; // G240: out of the piece by what the drawn hand was in it
        // G240 r2 (BUILD g38 on 15ad44dee: 352 lines over 20 mm down to 6, all in the first frames of the carry, the
        // plank pinned up onto the hands): the measure above is a frame late. So the palm as last drawn, moved with its
        // target to this one, is also measured against the piece where it is now, and the target goes out by that
        // depth this frame.
        if (m_palmDrawnSet[i] && !carryClearOff() && !fixedHands) {
            if (!surfaceWorld) surfaceWorld = carrySurface(true);
            const glm::vec3 move = hand - m_palmDrawnFor[i];
            const float ahead = khy::surfaceDepth({ m_palmDrawn[i].a + move, m_palmDrawn[i].b + move, m_palmDrawn[i].radius }, *surfaceWorld);
            if (ahead > 0.001f) {
                const float add = std::min(ahead, starter::kCarryClearMost - m_clearOut[i]);
                hand += carryClearOut(i) * add;
                m_clearOut[i] += add;
            }
        }
        m_carryHandAt[i] = hand;
        m_carrySlotInBox[i] = glm::vec3(glm::inverse(realBox) * glm::vec4(hand, 1.0f));
        // Kees 2026-11-28 ("the hands are fists and not with the palm open and fingers touching the piece"): the
        // palm flat on the face it holds (its normal into the piece), the fingers pointing forward along it; the
        // fingers then close until they touch it (after the IK, carryFingers).
        std::optional<glm::quat> turn;
        if (m_held->equip.valid() && m_held->equip.hand(i).valid()) {
            const khy::HandRig& rig = m_held->equip.hand(i);
            auto frame = [](glm::vec3 n, glm::vec3 f) {
                n = glm::normalize(n);
                f = glm::normalize(f - n * glm::dot(f, n));
                return glm::mat3(n, f, glm::cross(n, f));
            };
            const glm::mat3 local = frame(rig.palmNormal, rig.fingers);
            // The palm flat on the face it is really on (CarryModule measures it on the drawn faces), else the box's face.
            glm::vec3 out = face;
            if (m_faceOutSet[i] && !centreGrip) {
                const glm::vec3 o = glm::mat3(realBox) * m_faceOut[i];
                if (glm::dot(o, o) > 1e-6f) out = glm::normalize(o);
            }
            // Under a piece the fingers point in toward the other hand as well as forward: palm up with the
            // fingers straight ahead is a half turn of the forearm from the rig's rest, past what a forearm turns
            // (the left palm came out 52 degrees rolled off the right one), and hands under a box do turn in.
            // Over the head the wrists turn back (the fingers toward the back, a little in, as a waiter holds a tray up);
            // under the arm the fingers curl in round the bottom edge, or point ahead on its outer face.
            const glm::vec3 fingersHeld = m_carryGrip == CarryGrip::Top ? glm::normalize(-fwd * 0.75f - toSide * 0.35f)
                                       : m_carryGrip == CarryGrip::Under ? (carryPose1215() ? glm::normalize(fwd * 0.4f - toSide) : face.y < -0.5f ? -right : fwd)
                                       : m_carryGrip == CarryGrip::Back ? (carryPose1215() ? -up : -fwd) // backpack: fingers down
                                       : m_carryHands == 1 ? toSide // over the top edge, away from the body
                                       : m_carryUnder ? glm::normalize(fwd - toSide * m_carryUnderInward) : fwd;
            const glm::vec3 fingersWay = centreGrip ? fwd : toReal * fingersHeld; // the fingers ride the piece's turn too (G240 r8)
            const glm::mat3 world = frame(-out, fingersWay);
            turn = glm::normalize(glm::quat_cast(world * glm::transpose(local)));
        }
        // The IK puts the hand bone (the wrist) on the point: the wrist goes where it must for the palm to be on it.
        glm::vec3 wrist = hand;
        if (turn) wrist = hand - *turn * glm::vec3(m_held->equip.hand(i).palm[3]);
        wrist += m_palmFix[i]; // where the palm fell short last frame (G163)
        m_ik.hand(side, wrist, ownPole ? pole + (wrist - hand) : wrist + right * (s * 0.25f) - fwd * 0.3f - up * 0.35f, turn);
        // No keep-out box here (Kees 2026-11-30 11:47, "the arms are still flailing"): the IK's keep-out pushes a hand
        // out through the face toward the shoulder, which for a plank held from under is the back face, so the
        // hands were shoved 40-60 cm off their slots and the arm snapped between bent and straight every frame.
        // The slot (chosen once), the drawn-face fix above and the finger contact (carryFingers) already put the
        // palm on the face it holds. KHY_CARRY_KEEPOUT=1 brings the old box back for comparison.
        static const bool keepOutOn = std::getenv("KHY_CARRY_KEEPOUT") && std::getenv("KHY_CARRY_KEEPOUT")[0] == '1';
        if (keepOutOn) {
            constexpr float kDeeper = 0.5f;
            glm::mat4 keep(1.0f);
            for (int k = 0; k < 3; ++k) keep[k] = glm::vec4(glm::normalize(glm::vec3(realBox[k])), 0.0f);
            glm::vec3 keepHalf = m_carryHalf;
            keepHalf[faceK] += 0.5f * kDeeper;
            keep[3] = glm::vec4(c - face * (0.5f * kDeeper), 1.0f);
            m_ik.handKeepOut(side, keep, keepHalf);
        }
        m_ik.holdSteady(side, (carryOneHand() ? 1.0f : 0.5f) * m_carryKg);
    }
    if (carryOneHand()) { // the left hand's slot is the right one's: CarryModule's two-slot fit then holds it there
        m_carryFace[0] = m_carryFace[1];
        m_carryHandAt[0] = m_carryHandAt[1];
        m_carrySlotInBox[0] = m_carrySlotInBox[1];
        m_carrySlotEased[0] = m_carrySlotEased[1];
    }
}

// Where the right hand goes this frame: the item held up in front of the
// shoulder, upright and a little forward, bobbing with the steps; brought
// up from the side when taken out, lowered when put away. Only on the
// ground or in a jump: climbing and hanging need the hand (the item stays
// in it, following the clip).
void PlayerBody::poseHeld(const khy::Locomotion& loco, khy::Pose& pose) {
    m_ik.settings().avoid.maxShift = khy::BodyAvoid{}.maxShift; // the hands may give way to the body (two hands on an item: below)
    if (!m_held->model || !m_held->equip.valid()) return;
    const float dt = m_dt;
    if (m_held->lowering) {
        m_held->raise -= m_held->raiseRate * dt;
        if (m_held->raise <= 0.0f) {
            m_models->remove(m_held->instance);
            m_held->equip.unequip(holdSlot());
            khy::Equipment hands = m_held->equip; // the palms stay; the item goes
            *m_held = Held{};
            m_held->equip = hands;
            return;
        }
    } else {
        m_held->raise = std::min(1.0f, m_held->raise + m_held->raiseRate * dt);
    }
    using State = khy::Locomotion::State;
    const State st = loco.state();
    if (st != State::Ground && st != State::Air) return;
    const glm::mat4 toWorld = m_models->transform(m_instance);
    if (m_held->stowed) return; // D-44: on the back, the hands free (placeHeld puts it there)
    // D-43: in both hands. A clip swing (strike(): CB's sledgehammer plays UAL's Sword_Heavy_A) is the clip's: both
    // hands go where the clip puts them and the item rides the top hand (placeHeld: no posed grip this frame). Before,
    // the two-hand grip held the hammer still in front while the body swung (Kees 9 Dec 20:04: "the character does some
    // kind of motion, but the sledgehammer doesn't move").
    if (m_held->support >= 0 && !(m_strike && !m_twoHand.active())) {
        poseTwoHands(loco, pose, toWorld);
        return;
    }
    // Task 175b: a swing (strike()) moves the arm, the item in its hand. Before, the carry's IK
    // held the hand up where a torch is carried and only the empty other arm swung. Now the IK's
    // goal is the clip's own hand (where the swing puts it this frame), so the arm follows the
    // swing exactly, and the solver's body avoidance (BodyAvoid::held, the item's capsule) still
    // keeps the arm and the blade out of the swinger's own body (Kees: the knife arm went through
    // the attacker when settling).
    // The arms' gun layer too (setUpper GunAim / GunLow, playOnce: Pistol_Aim_*, Pistol_Idle_Loop, Pistol_Shoot). Before,
    // only a strike counted here, so with the pistol up the hand still went to the carry spot below (a torch's, low in
    // front of the shoulder) while the other arm followed the clip: the free hand held out where the gun should be and
    // the gun hand low (Kees 9 Dec 21:49: "he's aiming it like it is a rifle"). Now the gun hand is the clip's, with the
    // clip's fingers and its editor fixes (the trigger finger).
    // (G581: a small thing with armSwing rides the clip's hand the same way: the run's own arm swing, the thing in the hand.)
    // A pinned tool (player.pin: the claw on a nail) is not the clip's: the hand goes to its grip on the pinned tool below,
    // also with armSwing (KD's small tools ride the run's hand, Kees 14 Dec 15:13, and the claw still pulls nails).
    const bool armsClip = m_upper == Upper::GunAim || m_upper == Upper::GunLow || m_once != nullptr ||
                          (m_heldArmSwing && !m_pinOn && m_pinWeight <= 0.0f);
    if (m_strike || armsClip) {
        const int handBone = m_handBone[m_holdSide == 0 ? 0 : 1];
        if (handBone < 0 || static_cast<size_t>(handBone) >= m_rig.bones.size()) return;
        const std::vector<glm::mat4> clipWorld = khy::poseToModel(m_rig, pose);
        const glm::mat4 hand = toWorld * clipWorld[static_cast<size_t>(handBone)];
        glm::mat3 hr(hand);
        for (int k = 0; k < 3; ++k) hr[k] = glm::normalize(hr[k]);
        std::optional<glm::vec3> elbow;
        if (const int lower = m_rig.bones[static_cast<size_t>(handBone)].parent; lower >= 0)
            elbow = glm::vec3((toWorld * clipWorld[static_cast<size_t>(lower)])[3]);
        m_ik.hand(m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, glm::vec3(hand[3]), elbow,
                  glm::normalize(glm::quat_cast(hr)));
        m_ik.holdSteady(m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, m_heldKg); // the body against its weight
        if (m_held->support >= 0) { // the other hand on the handle as the clip has it (a two-hand clip keeps them together)
            const int other = m_handBone[m_holdSide == 0 ? 1 : 0];
            if (other >= 0 && static_cast<size_t>(other) < m_rig.bones.size()) {
                const glm::mat4 oh = toWorld * clipWorld[static_cast<size_t>(other)];
                glm::mat3 orr(oh);
                for (int k = 0; k < 3; ++k) orr[k] = glm::normalize(orr[k]);
                std::optional<glm::vec3> oElbow;
                if (const int lower = m_rig.bones[static_cast<size_t>(other)].parent; lower >= 0)
                    oElbow = glm::vec3((toWorld * clipWorld[static_cast<size_t>(lower)])[3]);
                m_ik.hand(m_holdSide == 0 ? khy::CharacterIk::Right : khy::CharacterIk::Left, glm::vec3(oh[3]), oElbow,
                          glm::normalize(glm::quat_cast(orr)));
            }
        }
        return;
    }
    const glm::vec3 feet(toWorld[3]);
    glm::vec3 fwd = loco.facing();
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // The holding hand's side of the body (task 175b: the left hand for a left-handed fighter).
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up)) * (m_holdSide == 0 ? -1.0f : 1.0f);
    // The steps rock it a little: one bob per step (two per stride).
    const float speed = loco.groundSpeed();
    m_held->bob = std::fmod(m_held->bob + dt * (2.0f + speed * 1.6f), glm::two_pi<float>());
    const float bob = std::min(1.0f, speed / 3.0f) * 0.018f * std::sin(2.0f * m_held->bob);
    const float t = m_held->raise * m_held->raise * (3.0f - 2.0f * m_held->raise); // smoothstep
    // Task 122d: held up from low (a lantern held up to a brazier) or back: eased over about 0.6 s,
    // not in one frame (the hand jumped 40 cm).
    const float lowTarget = m_held->low ? 1.0f : 0.0f;
    if (m_held->lowW < 0.0f || m_held->raise < 1.0f) m_held->lowW = lowTarget;
    else m_held->lowW += std::clamp(lowTarget - m_held->lowW, -dt * 1.7f, dt * 1.7f);
    const float lw = m_held->lowW * m_held->lowW * (3.0f - 2.0f * m_held->lowW);
    const glm::vec3 down = feet + up * 0.86f + right * 0.22f + fwd * 0.06f;
    // Held up in front of the shoulder (a torch), or low at the side, the arm hanging (a lantern, task 122).
    const glm::vec3 raised = glm::mix(feet + up * (1.2f + bob) + right * 0.24f + fwd * 0.32f, feet + up * (0.8f + bob * 0.5f) + right * 0.27f + fwd * 0.12f, lw);
    glm::vec3 at = glm::mix(down, raised, t);
    // Taken off the ground (task 122): up from where the hand took it, not from the side.
    if (const auto& from = m_held->from; from && !m_held->lowering) at = glm::mix(*from, raised, t);
    // Upright, leaning a little forward; the palm faces in (toward the left), round the handle.
    const float lean = glm::radians(m_restTilt);
    const glm::vec3 y = glm::normalize(glm::mix(up + fwd * glm::mix(0.6f, 0.18f, t), up * std::cos(lean) + fwd * std::sin(lean), lw));
    const glm::vec3 z = glm::normalize(-right - y * glm::dot(-right, y));
    const glm::vec3 x = glm::cross(y, z);
    glm::mat4 itemWorld(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(at, 1.0f));
    // A handle that doesn't run up the model (a hammer lying in its file, held flat into the body: Kees 2026-11-27): the
    // item is turned so its grip stands as above, handle up and the grip's -X leading, the grip point where the hand is.
    if (!m_held->item.grips.empty()) {
        const glm::mat4& g = m_held->item.grips.front().frame;
        const glm::mat3 axes(glm::normalize(glm::vec3(g[0])), glm::normalize(glm::vec3(g[1])), glm::normalize(glm::vec3(g[2])));
        if (axes[1].y < 0.7f) {
            const glm::mat3 turn = glm::mat3(x, y, z) * glm::transpose(axes);
            itemWorld = glm::mat4(turn);
            itemWorld[3] = glm::vec4(at - turn * glm::vec3(g[3]), 1.0f);
        }
    }
    // Taken as it stood (task 122b): it turns from there to how it is carried.
    if (const auto& fromFrame = m_held->fromFrame; fromFrame && !m_held->lowering) {
        glm::mat3 a(*fromFrame), b(itemWorld);
        for (int k = 0; k < 3; ++k) {
            a[k] = glm::normalize(a[k]);
            b[k] = glm::normalize(b[k]);
        }
        const glm::mat3 r = glm::mat3_cast(glm::slerp(glm::normalize(glm::quat_cast(a)), glm::normalize(glm::quat_cast(b)), t));
        itemWorld = glm::mat4(glm::vec4(r[0], 0.0f), glm::vec4(r[1], 0.0f), glm::vec4(r[2], 0.0f), itemWorld[3]);
    }
    if (m_held->raise >= 1.0f) {
        m_held->from.reset();
        m_held->fromFrame.reset();
    }
    // pinItem (Kees 2026-11-29, the claw on a nail: "the claw hovers a few cm off the wall"): the tool held still where
    // the script put it, eased in and out; the hand goes to its grip on it, so the claw is where the script said.
    m_pinWeight = std::clamp(m_pinWeight + (m_pinOn ? 1.0f : -1.0f) * m_pinRate * dt, 0.0f, 1.0f);
    // The hand goes from its hold to its grip on the pinned tool (and back), carrying the tool (Kees 2026-11-29: "the
    // hammer suddenly gets removed from the hand and placed"; easing the tool itself between the two took the hand up
    // past the face on the way back). With `reverse` the grip turns round the handle on the way (placeHeld draws the
    // tool turned in the hand as far).
    const glm::mat4 itemModel = glm::inverse(toWorld) * itemWorld;
    glm::mat4 handWorld = toWorld * m_held->equip.handFor(m_holdSide, m_held->item, 0, itemModel);
    if (m_pinWeight > 0.0f) {
        const float w = m_pinWeight * m_pinWeight * (3.0f - 2.0f * m_pinWeight);
        const glm::mat4 pin = pinNow(toWorld);
        const float flip = m_pinReverse && m_held->support < 0 ? 1.0f : 0.0f;
        const glm::mat4 onPin = toWorld * m_held->equip.handFor(m_holdSide, m_held->item, 0, glm::inverse(toWorld) * pin * reverseGrip(flip));
        glm::mat3 a(handWorld), b(onPin);
        for (int k = 0; k < 3; ++k) {
            a[k] = glm::normalize(a[k]);
            b[k] = glm::normalize(b[k]);
        }
        const glm::mat3 r = glm::mat3_cast(glm::slerp(glm::normalize(glm::quat_cast(a)), glm::normalize(glm::quat_cast(b)), w));
        handWorld = glm::mat4(glm::vec4(r[0], 0.0f), glm::vec4(r[1], 0.0f), glm::vec4(r[2], 0.0f),
                              glm::vec4(glm::mix(glm::vec3(handWorld[3]), glm::vec3(onPin[3]), w), 1.0f));
    }
    glm::mat3 r(handWorld);
    for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
    const glm::vec3 elbow = glm::mix(feet + up * 0.95f + right * 0.5f - fwd * 0.08f, feet + up * 1.05f + right * 0.34f - fwd * 0.12f, lw);
    glm::vec3 handAt(handWorld[3]);
    glm::quat handRot = glm::normalize(glm::quat_cast(r));
    if (const auto& handFrom = m_held->handFrom; handFrom && !m_held->lowering) {
        if (m_held->handoff < 0.0f) {
            // The first frame of the hold: how far its target is from the hand.
            glm::mat3 f(*handFrom);
            for (int k = 0; k < 3; ++k) f[k] = glm::normalize(f[k]);
            m_held->handShift = glm::vec3((*handFrom)[3]) - handAt;
            m_held->handTurn = glm::normalize(glm::quat_cast(f) * glm::inverse(handRot));
            m_held->handoff = 0.0f;
        } else {
            m_held->handoff += dt;
        }
        const float s = std::clamp(m_held->handoff / std::max(0.05f, m_held->handoffSeconds), 0.0f, 1.0f);
        const float left = 1.0f - s * s * s * (10.0f + s * (-15.0f + 6.0f * s)); // minimum jerk
        handAt += m_held->handShift * left;
        handRot = glm::normalize(glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), m_held->handTurn, left) * handRot);
        if (s >= 1.0f) m_held->handFrom.reset();
    }
    m_ik.hand(m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, handAt, elbow, handRot);
    m_pinHandTarget = handAt;
    m_pinHandElbow = elbow;
    m_pinHandTurn = handRot;
    // Bug 218-34 (Kees: "shift my weight"): the body leans against what the hand holds.
    m_ik.holdSteady(m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, m_heldKg);
}

// Task 122e: how deep the carried thing (its capsule, in the right hand) is in the
// body as `pose` draws it, m; 0 when nothing is carried or it is clear.
// The whole held tool (its model's bounds, a capsule along its longest side) against the body's own capsules, the arms
// and hands left out (they hold it): how deep it is in (m). For the two-handed tool, which heldInBody does not see (its
// capsule is the one-handed hold's).
float PlayerBody::toolInBody(const khy::Pose& pose, const glm::mat4& bodyToWorld, const glm::mat4& toolWorld) const {
    if (!m_held->model || !m_ik.bodyShape().valid() || pose.size() != m_rig.bones.size()) return 0.0f;
    const khy::ModelData* d = m_models->model(m_held->model);
    if (!d) return 0.0f;
    const glm::vec3 lo = d->boundsMin, hi = d->boundsMax, size = hi - lo, mid = (lo + hi) * 0.5f;
    int axis = 0;
    for (int k = 1; k < 3; ++k)
        if (size[k] > size[axis]) axis = k;
    // The handle's thickness, not the head's: the thinner of the two other sides (a sledge's head is a lump at one end).
    float radius = 1e9f;
    for (int k = 0; k < 3; ++k)
        if (k != axis) radius = std::min(radius, size[k] * 0.5f);
    radius = std::min(radius, 0.03f);
    glm::vec3 a = mid, b = mid;
    a[axis] = lo[axis] + radius;
    b[axis] = hi[axis] - radius;
    const glm::mat4 toModel = glm::inverse(bodyToWorld) * toolWorld;
    const khy::Capsule c{ glm::vec3(toModel * glm::vec4(a, 1.0f)), glm::vec3(toModel * glm::vec4(b, 1.0f)), radius };
    const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, pose);
    float worst = 0.0f;
    for (const khy::BodyShape::Part& part : m_ik.bodyShape().parts()) {
        if (khy::isArmPart(part.part, false) || khy::isArmPart(part.part, true)) continue;
        glm::vec3 dir;
        worst = std::max(worst, khy::capsuleOverlap(c, m_ik.bodyShape().posed(part, drawn), dir));
    }
    return worst;
}

float PlayerBody::heldInBody(const khy::Pose& pose) const {
    if (!m_heldCapsule || !m_held->model || m_handBone[1] < 0 || !m_ik.bodyShape().valid() || pose.size() != m_rig.bones.size()) return 0.0f;
    const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, pose);
    const glm::mat4& hand = drawn[static_cast<size_t>(m_handBone[1])];
    const khy::Capsule c{ glm::vec3(hand * glm::vec4(m_heldCapsule->a, 1.0f)), glm::vec3(hand * glm::vec4(m_heldCapsule->b, 1.0f)), m_heldCapsule->radius };
    float worst = 0.0f;
    for (const khy::BodyShape::Part& part : m_ik.bodyShape().parts()) {
        if (khy::isArmPart(part.part, false)) continue; // the right arm holds it
        glm::vec3 dir;
        worst = std::max(worst, khy::capsuleOverlap(c, m_ik.bodyShape().posed(part, drawn), dir));
    }
    return worst;
}

// D-51: the drawn pose (after the IK) against what poseTwoHands asked for: hands on the grips, the arms in
// their human ranges, nothing through the trunk (animation/PoseCheck.h).
void PlayerBody::checkTwoHandPose(const khy::Pose& pose) {
    if (!m_poseCheck.on || pose.size() != m_rig.bones.size()) return;
    if (!m_poseCheckFitted) {
        // The clips' rest pose, in the same space as the drawn pose (the rig's own bind can differ in scale).
        if (!m_set || m_set->restPose().size() != m_rig.bones.size()) return;
        const std::vector<glm::mat4> rest = khy::poseToModel(m_rig, m_set->restPose());
        PoseCheck::Arm arm[2];
        for (int i = 0; i < 2; ++i)
            arm[i] = { boneNamed(m_rig, i == 0 ? "upperarm_l" : "upperarm_r"), boneNamed(m_rig, i == 0 ? "lowerarm_l" : "lowerarm_r"), m_handBone[i] };
        m_poseCheck.fit(arm[0], arm[1], boneNamed(m_rig, "spine_03"), rest);
        m_poseCheckFitted = true;
    }
    m_poseCheck.feed(khy::poseToModel(m_rig, pose), m_ik.bodyShape(), m_wanted);
    // B19 (2026-11-25): KHY_FAULT_LOG=1 logs every pose-check fault of every frame (the report keeps only the worst).
    static const bool faultLog = std::getenv("KHY_FAULT_LOG") != nullptr;
    if (faultLog) for (const auto& f : m_poseCheck.last) khy::log::get("Player")->info("pose fault {} {} {:.3f} at {:.3f} s", f.rule, f.part, f.amount, f.at);
}

// D-51: one hand's fingers and thumb back to the rest pose (open), before closeHand wraps them round a grip.
void PlayerBody::openFingers(khy::Pose& pose, int side) {
    if (!m_set || m_set->restPose().size() != pose.size()) return;
    if (m_fingerBones[side].empty()) {
        static const char* const kNames[] = { "thumb", "index", "middle", "ring", "pinky" };
        for (const char* n : kNames)
            for (int k = 1; k <= 3; ++k) {
                const int b = boneNamed(m_rig, (std::string(n) + "_0" + std::to_string(k) + (side == 0 ? "_l" : "_r")).c_str());
                if (b >= 0) m_fingerBones[side].push_back(b);
            }
        if (m_fingerBones[side].empty()) m_fingerBones[side].push_back(-1); // looked: none
    }
    const khy::Pose& rest = m_set->restPose();
    for (int b : m_fingerBones[side])
        if (b >= 0) pose[static_cast<size_t>(b)].r = rest[static_cast<size_t>(b)].r;
}

// After the arm IK: the fingers close round the handle and the item goes
// where the hand holds it.
void PlayerBody::placeHeld(const khy::Pose& pose) {
    if (!m_held->instance) {
        m_holsterHip.reset();
        return;
    }
    const std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
    // D-51: each shoulder as drawn and how far its arm reaches (95% of its length), for poseTwoHands' reach guard.
    if (m_held->support >= 0 && m_models) {
        const glm::mat4 toWorld = m_models->transform(m_instance);
        for (int s = 0; s < 2; ++s) {
            if (m_armBones[s][0] == -2) {
                m_armBones[s][0] = boneNamed(m_rig, s == 0 ? "upperarm_l" : "upperarm_r");
                m_armBones[s][1] = boneNamed(m_rig, s == 0 ? "lowerarm_l" : "lowerarm_r");
            }
            const int up = m_armBones[s][0], lo = m_armBones[s][1];
            const int hb = m_handBone[s];
            if (up < 0 || lo < 0 || hb < 0) continue;
            const glm::vec3 sh(toWorld * world[size_t(up)][3]), el(toWorld * world[size_t(lo)][3]), ha(toWorld * world[size_t(hb)][3]);
            m_shoulderWorld[s] = sh;
            m_armReach[s] = 0.95f * (glm::length(el - sh) + glm::length(ha - el));
        }
    }
    m_holsterHip.reset(); // set again below while the tool hangs on a hip
    if (m_held->stowed) { // D-44: on the back (or a hip, setHolster)
        const glm::mat4 toWorld = m_models->transform(m_instance);
        m_held->world = toWorld * m_held->equip.itemTransform(m_holster.slot, world);
        // On a hip it swings like keys on a ring: its bottom a weight on a rod from the belt loop, pulled back to
        // hanging straight (spring), slowed (damping), left behind when the hip moves; the tool turns with it.
        const khy::Socket& sock = m_held->equip.socket(m_holster.slot);
        if (m_holster.slot != khy::EquipSlot::Back && sock.valid()) m_holsterHip = toWorld * sock.world(world);
        if (m_holster.swing && m_holsterHip) {
            const glm::mat4 hip = *m_holsterHip;
            const glm::vec3 pivot(hip * glm::vec4(0.0f, 0.0f, m_holster.out, 1.0f));
            const glm::vec3 outDir = glm::normalize(glm::vec3(hip[2]));
            const float tilt = glm::radians(m_holster.tiltOut);
            const glm::vec3 hang = glm::normalize(-glm::normalize(glm::vec3(hip[1])) * std::cos(tilt) + outDir * std::sin(tilt)); // down the thigh, out a little
            const float len = 0.25f;
            const glm::vec3 rest = pivot + hang * len;
            const float dt = std::clamp(m_dt, 0.0f, 0.05f);
            if (!m_swingOn) {
                m_swingTip = rest;
                m_swingVel = glm::vec3(0.0f);
                m_swingOn = true;
            }
            m_swingVel += (rest - m_swingTip) * (m_holster.spring * dt);
            m_swingVel *= std::exp(-m_holster.damping * dt);
            m_swingTip += m_swingVel * dt;
            glm::vec3 dir = m_swingTip - pivot;
            if (glm::length(dir) < 1e-4f) dir = hang;
            dir = glm::normalize(dir);
            const float maxCos = std::cos(glm::radians(m_holster.maxDegrees));
            if (glm::dot(dir, hang) < maxCos) { // no further than maxDegrees: along the arc back to it
                const glm::vec3 side = glm::normalize(dir - hang * glm::dot(dir, hang));
                dir = hang * maxCos + side * std::sqrt(std::max(0.0f, 1.0f - maxCos * maxCos));
                m_swingVel -= dir * glm::dot(m_swingVel, dir);
            }
            m_swingTip = pivot + dir * len;
            const glm::vec3 axis = glm::cross(hang, dir);
            const glm::quat turn = glm::normalize(glm::quat(1.0f + glm::dot(hang, dir), axis.x, axis.y, axis.z)); // hang -> dir
            m_held->world = glm::translate(glm::mat4(1.0f), pivot) * glm::mat4_cast(turn) * glm::translate(glm::mat4(1.0f), -pivot) * m_held->world;
        }
        m_heldCapsule.reset();
        m_ik.settings().avoid.held.clear();
        m_held->placed = true;
        m_models->setTransform(m_held->instance, drawnHeld());
        m_models->setVisible(m_held->instance, m_visible);
        return;
    }
    m_held->world = m_models->transform(m_instance) * m_held->equip.itemTransform(holdSlot(), world);
    if (m_held->support >= 0 && m_held->posed) { // D-43: in both hands, as posed
        checkTwoHandPose(pose);
        m_held->world = m_held->posed.value_or(m_held->world);
        m_held->posed.reset();
        m_heldCapsule.reset();
        m_ik.settings().avoid.held.clear();
        m_held->placed = true;
        m_models->setTransform(m_held->instance, drawnHeld());
        m_models->setVisible(m_held->instance, m_visible);
        return;
    }
    // A tool pinned in one hand (player.pin: the claw on a nail) is drawn where the script put it: the arm takes the hand
    // to its grip (poseHeld) but the wrist's range leaves the hand 30-40 degrees off the grip's turn, which drawn off the
    // hand put the claw 75-110 mm off the nail (KHY_PIN_LOG). The contact the eye reads is the claw on the nail.
    if (m_pinReverse && m_held->support < 0 && m_pinWeight > 0.0f) {
        const float flip = m_pinWeight * m_pinWeight * (3.0f - 2.0f * m_pinWeight);
        m_held->world = m_held->world * glm::inverse(reverseGrip(flip)); // in the hand turned round the handle
    }
    // Kees 2026-11-29 (the clip: "the hammer is suddenly removed from the hand and placed on the location"): the tool
    // goes with the hand; only with the hand on its grip (within 4 cm) is it drawn at the pin itself.
    if (m_pinWeight > 0.0f && m_held->support < 0) {
        const float w = m_pinWeight * m_pinWeight * (3.0f - 2.0f * m_pinWeight) * std::clamp(1.0f - m_pinHandErr / 0.04f, 0.0f, 1.0f);
        const glm::mat4 pin = pinNow(m_models->transform(m_instance));
        glm::mat3 a(m_held->world), b(pin);
        for (int k = 0; k < 3; ++k) {
            a[k] = glm::normalize(a[k]);
            b[k] = glm::normalize(b[k]);
        }
        const glm::mat3 r = glm::mat3_cast(glm::slerp(glm::normalize(glm::quat_cast(a)), glm::normalize(glm::quat_cast(b)), w));
        const glm::vec3 scale(glm::length(glm::vec3(m_held->world[0])), glm::length(glm::vec3(m_held->world[1])), glm::length(glm::vec3(m_held->world[2])));
        m_held->world = glm::mat4(glm::vec4(r[0] * scale.x, 0.0f), glm::vec4(r[1] * scale.y, 0.0f), glm::vec4(r[2] * scale.z, 0.0f),
                                  glm::vec4(glm::mix(glm::vec3(m_held->world[3]), glm::vec3(pin[3]), w), 1.0f));
    }
    // Task 122c (the lantern went through her chest as she lifted it): the
    // item as a capsule in the hand's space, which the arm solver keeps out
    // of the body from the next frame on (BodyAvoid::held), the holding hand only.
    const int hb = m_handBone[m_holdSide == 0 ? 0 : 1];
    if (const khy::ModelData* d = m_models->model(m_held->model); d && hb >= 0) { // built either way: the stats measure it
        const glm::mat4 itemModel = m_held->equip.itemTransform(holdSlot(), world);
        const glm::mat4 toHand = glm::inverse(world[static_cast<size_t>(hb)]) * itemModel;
        const glm::vec3 lo = d->boundsMin, hi = d->boundsMax, size = hi - lo, mid = (lo + hi) * 0.5f;
        int axis = 0;
        for (int k = 1; k < 3; ++k)
            if (size[k] > size[axis]) axis = k;
        float radius = 0.0f;
        for (int k = 0; k < 3; ++k)
            if (k != axis) radius = std::max(radius, size[k] * 0.5f);
        glm::vec3 a = mid, b = mid;
        const float half = std::max(0.0f, size[axis] * 0.5f - radius);
        a[axis] -= half;
        b[axis] += half;
        // Only what hangs below the grip's hand: the handle is in the hand.
        m_heldCapsule = khy::Capsule{ glm::vec3(toHand * glm::vec4(a, 1.0f)), glm::vec3(toHand * glm::vec4(b, 1.0f)), radius * 0.9f };
        if (m_weight.carryClear) {
            m_ik.settings().avoid.held = { *m_heldCapsule };
            m_ik.settings().avoidHeldSide = m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right;
        }
    }
    m_held->placed = true;
    m_held->world = m_held->world * m_heldAdjust; // task 196: the strike-surface aim, about the handle
    // KHY_PIN_LOG=1: a pinned one-handed tool, where it is drawn against where the script put it (player.pin).
    static const bool pinLog = std::getenv("KHY_PIN_LOG") != nullptr;
    m_pinExcess = 0.0f;
    m_pinHandErr = 1.0f;
    if (m_pinWeight > 0.0f && hb >= 0)
        m_pinHandErr = glm::length(glm::vec3(m_models->transform(m_instance) * world[static_cast<size_t>(hb)][3]) - m_pinHandTarget);
    if (m_pinWeight > 0.0f) {
        const int ub = boneNamed(m_rig, m_holdSide == 0 ? "upperarm_l" : "upperarm_r");
        if (ub >= 0) m_pinExcess = glm::length(m_pinHandTarget - glm::vec3(m_models->transform(m_instance) * world[static_cast<size_t>(ub)][3])) - m_pinReach;
        // The wrist's range left the hand turned off the grip's turn (30-40 degrees; the palm 5 cm off the handle): the
        // tool turns about its pivot toward how the hand is, eased, at most 45 degrees; the arm then reaches its grip.
        if (m_held->support < 0 && hb >= 0) {
            glm::mat3 h(m_models->transform(m_instance) * world[static_cast<size_t>(hb)]);
            for (int k = 0; k < 3; ++k) h[k] = glm::normalize(h[k]);
            const glm::quat err = glm::normalize(glm::quat_cast(h) * glm::inverse(m_pinHandTurn));
            glm::quat want = glm::normalize(err * m_pinFix);
            if (want.w < 0.0f) want = -want;
            const float ang = 2.0f * std::acos(std::clamp(want.w, -1.0f, 1.0f));
            constexpr float kMax = glm::radians(45.0f);
            if (ang > kMax) want = glm::normalize(glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), want, kMax / ang));
            m_pinFix = glm::normalize(glm::slerp(m_pinFix, want, 1.0f - std::exp(-m_dt / 0.1f)));
        }
    }
    if (pinLog && m_pinWeight > 0.0f) {
        const glm::vec3 d(m_held->world[3] - pinNow(m_models->transform(m_instance))[3]);
        const float turn = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(glm::vec3(m_held->world[2])), glm::normalize(glm::vec3(m_itemPin[2]))), -1.0f, 1.0f)));
        const glm::vec3 handNow(m_models->transform(m_instance) * world[static_cast<size_t>(hb)][3]);
        const int ub = boneNamed(m_rig, m_holdSide == 0 ? "upperarm_l" : "upperarm_r");
        const glm::vec3 shoulder = ub >= 0 ? glm::vec3(m_models->transform(m_instance) * world[static_cast<size_t>(ub)][3]) : glm::vec3(0.0f);
        khy::log::get("Player")->info("pin weight {:.2f}: the tool drawn {:.0f} mm from where it is pinned, its +Z {:.0f} deg off; hand {:.0f} mm off its target, target {:.0f} mm from the shoulder (at {:.2f} {:.2f} {:.2f}), bow {:.0f}, tool turned {:.0f} deg about the pivot",
                                      m_pinWeight, glm::length(d) * 1000.0f, turn, glm::length(handNow - m_pinHandTarget) * 1000.0f, glm::length(m_pinHandTarget - shoulder) * 1000.0f, shoulder.x, shoulder.y, shoulder.z, m_pinBow, glm::degrees(2.0f * std::acos(std::clamp(std::abs(m_pinFix.w), 0.0f, 1.0f))));
    }
    m_models->setTransform(m_held->instance, drawnHeld());
    m_models->setVisible(m_held->instance, m_visible);
}

// What plays: Locomotion's state picks it, AnimPlayer fades between them.
void PlayerBody::animate(const khy::Locomotion& loco, khy::RigidWorld& world, float dt) {
    using State = khy::Locomotion::State;
    khy::AnimPlayer& p = *m_player;
    // Inertialized switches (Weight::inertia) for moving about: walking,
    // jumping, falling, landing. Moves whose hands and feet the contacts
    // place (vaults, climbs, hangs) cross-fade as before: there the old
    // clip's momentum would only fight the contacts (fingertips settling
    // into a ledge's top after the catch, task 121).
    auto play = [&p](khy::AnimState* s, float fade, bool restart = false, float from = 0.0f, bool contacts = false) {
        if (!s) return;
        khy::AnimPlay how;
        how.fade = fade;
        if (restart) how.startTime = from;
        if (contacts) how.inertialize = false;
        p.play(*s, how);
    };
    khy::AnimState* cur = p.layer(0).current();
    const State st = loco.state();
    const bool entered = st != m_lastState;
    const State was = m_lastState;
    m_lastState = st;
    if (entered && st == State::Hang) m_hangKind = wallUnderEdge(loco, world) ? 0 : 1;
    if (entered && st == State::Leap) m_hopping = was == State::Hang;
    if (entered && st == State::Air) m_dropping = was == State::Hang && !loco.jumped() && m_hang[m_hangKind].drop;
    if (st == State::Ground || st == State::Climb) m_dropping = false;
    const HangStates& hang = m_hang[m_hangKind];
    // Task 122e: from the push-off: the controller leaves the ground at once, so the clip's
    // crouch before it would happen in the air (and at speed it whipped the legs). Task 241: with a wind-up the crouch
    // was posed on the ground (below), so the push-off carries on from where it left the clip.
    if (loco.jumped()) play(m_jump, cur == m_jump ? 0.0f : 0.08f, cur != m_jump, kJumpFrom);
    const float progress = loco.traversalProgress();
    m_ik.setPlantBoth(false);
    // A slide left any way but on the ground (a slide jump) is over: the crouch is dropped at take-off. Without this
    // m_wasSliding stayed set through the air and the landing played Slide_Exit, the stand-up out of a slide (Kees
    // 10 Dec: "drop the crouch state the moment you take off, so there's no stand-up on landing").
    // (The take-off frame itself still reads Ground: the jump is what says it is over. PC check 10 Dec: Slide_Exit then
    // took over from the jump clip at take-off, the body lay flat through the air and got up again on landing.)
    if (st != State::Ground || loco.jumped()) m_wasSliding = false;
    switch (st) {
    case State::Vault: {
        if (entered) {
            // The lead foot picks the clip (GASP's chooser): the one whose
            // front foot is the foot in front now, so the stride carries on.
            m_vaultNow = m_vault ? m_vault : m_vaultStandIn;
            const int lead = leadFoot(p.pose());
            if (m_vault && m_vaultMirror && m_vaultLead >= 0 && lead >= 0 && lead != m_vaultLead) m_vaultNow = m_vaultMirror;
        }
        khy::AnimState* v = m_vaultNow ? m_vaultNow : (m_vault ? m_vault : m_vaultStandIn);
        if (cur != v) play(v, 0.08f, false, 0.0f, true);
        // Warped: the clip at the warp's own time (the body is on the same
        // path); otherwise spread over Locomotion's arc.
        if (v && loco.vaultWarping() && v != m_vaultStandIn) v->setTime(loco.vaultClipTime());
        else if (v) v->setNormalizedTime(progress);
        break;
    }
    case State::Climb:
        if (loco.mantling() && m_mantleState[static_cast<int>(loco.mantle().type())]) {
            // ALS: the clip at the mantle's own time; the body follows the same curve.
            khy::AnimState* s = m_mantleState[static_cast<int>(loco.mantle().type())];
            if (cur != s) play(s, 0.1f, false, 0.0f, true);
            s->setTime(loco.mantle().clipTime());
        } else if (m_climbStandIn) {
            if (cur != m_climbStandIn) play(m_climbStandIn, 0.1f, false, 0.0f, true);
            m_climbStandIn->setNormalizedTime(std::min(progress, 0.7f));
        }
        break;
    case State::Hang:
        if (hang.idle) {
            // The catch first (from a jump or a fall, not after a hop), then idle or shimmy.
            if (entered && was == State::Air && hang.grab) play(hang.grab, 0.08f, true, m_grabFrom[m_hangKind], true);
            cur = p.layer(0).current();
            const bool grabbing = cur && cur == hang.grab && !hang.grab->isFinished();
            const float v = loco.shimmySpeed();
            khy::AnimState* want = std::abs(v) > 0.05f ? (v > 0.0f ? hang.shimmyR : hang.shimmyL) : hang.idle;
            if (!want) want = hang.idle;
            // One cycle covers kShimmyStep: the hands keep up with the edge (within reason).
            if (want != hang.idle) want->speed = std::clamp(std::abs(v) * want->length() / kShimmyStep, 0.5f, 2.0f);
            if (!grabbing && cur != want) play(want, 0.15f, false, 0.0f, true);
        } else if (m_climbStandIn) {
            if (cur != m_climbStandIn) play(m_climbStandIn, 0.12f, false, 0.0f, true);
            m_climbStandIn->setNormalizedTime(0.35f);
        }
        break;
    case State::Ladder:
        // On a ladder (Locomotion::mountLadder): the standing clip, the limbs put on the rungs after it (KD: poseLadder).
        if (m_move && cur != m_move) play(m_move, 0.15f);
        break;
    case State::WallRun: {
        khy::AnimState* w = loco.wallRunSide() > 0.0f ? m_wallRunR : m_wallRunL;
        if (!w) w = m_move;
        if (cur != w) play(w, 0.12f);
        break;
    }
    case State::Leap:
        if (m_hopping && hang.hopUp) {
            // Ledge to ledge: the hop clip posed along Locomotion's arc.
            const glm::vec3 d = loco.leapTo() - loco.leapFrom();
            const glm::vec3 in = -loco.lastObstacle().normal;
            const glm::vec3 right(-in.z, 0.0f, in.x);
            const float side = glm::dot(d, right);
            khy::AnimState* h = std::abs(side) > 0.3f ? (side > 0.0f ? hang.hopR : hang.hopL) : hang.hopUp;
            if (!h) h = hang.hopUp;
            if (cur != h) play(h, 0.08f, false, 0.0f, true);
            h->setNormalizedTime(progress);
            break;
        }
        [[fallthrough]];
    case State::Air:
        if (m_dropping) {
            // Let go of a ledge: the drop clip, then the fall.
            if (cur != hang.drop && loco.stateTime() < 0.05f) play(hang.drop, 0.1f, true, 0.0f, true);
            else if (cur == hang.drop && hang.drop->isFinished()) play(m_fall, 0.2f);
            else if (cur != hang.drop && cur != m_fall) play(m_fall, 0.2f);
            break;
        }
        if (cur == m_jump && m_jump && m_jump->isFinished()) play(m_fall, 0.15f);
        // Walked off an edge (not a jump): fall after a moment.
        else if (cur != m_jump && cur != m_fall && loco.stateTime() > 0.15f) play(m_fall, 0.2f);
        break;
    case State::Ground: {
        // A charged leap (Locomotion longCharge, CB) is charged on the run: the run clip plays on, the feet keep stepping.
        // A press on the run is a tap until it is held past tapS: with the charged leap on, those first frames keep running
        // too (PC check 10 Dec: the jump clip's crouch with both feet planted for 6 frames, then the run again: the jerk
        // at the start of every charge).
        const bool leapCharging = loco.settings().longCharge &&
            (loco.windup().kind == khy::Locomotion::JumpKind::Long ||
             (loco.windup().kind == khy::Locomotion::JumpKind::Skip && loco.groundSpeed() >= loco.settings().longJumpMinSpeed));
        m_ik.setPlantBoth(loco.windup().active() && m_jump && !leapCharging); // (the wind-up's crouch with both feet on the ground)
        if (const khy::Locomotion::Windup& w = loco.windup(); w.active() && m_jump && !leapCharging) {
            // Task 241: the wind-up is the jump clip's own crouch before its push-off (the part 122e skipped, as the
            // controller used to leave the ground at once), posed by how far it is loaded: a tap's quick dip, a
            // standing hold's squat held at its depth until let go, the long jump's brace over the last stride.
            if (clipsOnly() && m_jumpCharge && w.kind == khy::Locomotion::JumpKind::Standing) {
                // Clips only: down into the crouch idle as the charge grows (eased out: most of the depth early, the last
                // of it slowly, so a full charge reads as "all the way down"); the take-off plays the jump clip (jumped()).
                const float l = std::clamp(w.load, 0.0f, 1.0f);
                if (cur != m_jumpCharge) play(m_jumpCharge, 0.12f);
                m_jumpCharge->setParameter(1.0f - (1.0f - l) * (1.0f - l));
                break;
            }
            if (cur != m_jump) play(m_jump, w.kind == khy::Locomotion::JumpKind::Long ? 0.06f : 0.1f, true, 0.0f, true);
            // Only the clip's crouch, before its feet leave the ground (kWindupTo): posed up to kJumpFrom, the jump proof
            // (2026-11-30) showed both ankles rising 60 cm with the body still on the ground, legs tucked as if in the air,
            // in every wind-up from a tap's (frames 94-100) to a standing hold's (the hips at 0.54 with the feet up).
            m_jump->setTime(kWindupTo * m_jump->length() * std::clamp(w.load, 0.0f, 1.0f));
            break;
        }
        // The landing clip only after a real drop: from a jump's height (0.6 m and more off a held jump) its crouch sat the
        // hips at 0.58 of standing, deeper than a person lands (the jump proof 2026-11-30); the pelvis's dip (CharacterIk's
        // settle) is the quarter squat a jump lands in (gmb.io/jump).
        // (A jump's own fall is not a drop: the held standing jump peaks about 1.5 m up and its landing clip sank the hips to
        // 0.65 of standing in 3 frames, then the eased standing tall threw them over standing, 1.07: the "stiff" landing of
        // the jump proof 2026-11-30, KHY_JUMP_TRACE. From a jump only a drop well past its height plays it.)
        if (loco.landed() && loco.fallHeight() > (m_fromJump ? 2.5f : 1.5f)) play(m_land, 0.06f, true);
        cur = p.layer(0).current();
        const bool landing = cur == m_land && m_land && !m_land->isFinished() && loco.groundSpeed() < 1.0f;
        // (only the take-off: once it has landed the walk takes over at once; PC check 10 Dec: a tap's jump clip played on
        // for half a second on the ground after landing, bent knees and a leg up)
        const bool jumping = cur == m_jump && m_jump && !loco.landed() && (loco.jumped() || m_jump->time() < 0.2f);
        // Task 122d: under something low, the crouch walk (the crawl is made from it).
        // CB 1.33: a slide poses on the crouch idle (slidePose).
        khy::AnimState* walk = m_crouchMove && (std::max(m_wantCrouch, m_wantCrawl) > 0.5f || loco.sliding()) ? m_crouchMove : strafing() ? m_strafeMove : m_move;
        // The slide from its clips (Kees 2026-12-09), every mode: Start (once), then the Loop; as it ends, Exit to the end.
        const bool sliding = loco.sliding() && m_slideClip;
        if (sliding) {
            if (!m_wasSliding && m_slideStart) { play(m_slideStart, 0.08f, true); cur = m_slideStart; }
            walk = (cur == m_slideStart && m_slideStart && !m_slideStart->isFinished()) ? m_slideStart : m_slideClip;
        } else if (m_wasSliding && m_slideExit && loco.state() == khy::Locomotion::State::Ground) {
            play(m_slideExit, 0.1f, true);
            cur = m_slideExit;
        }
        m_wasSliding = sliding;
        const bool exiting = cur == m_slideExit && m_slideExit && !m_slideExit->isFinished();
        if (!landing && !jumping && !exiting && cur != walk) play(walk, loco.landed() ? 0.12f : 0.3f);
        break;
    }
    }
    // The measured speed: the legs match the ground, in turns too. With the
    // fixes, never above what the controller asks for (a step-up's burst
    // threw the arms and legs into the sprint pose for a frame: the pose
    // pop detector's "arm flips" on stairs), and followed on a critically
    // damped spring (Holden's half-life form), so a stall on a step eases.
    float speed = loco.sliding() ? 0.0f : loco.groundSpeed(); // a slide doesn't step
    if (m_weight.fixes) {
        speed = std::min(speed, loco.commandedSpeed() * 1.1f + 0.05f);
        if (m_weight.speedHalfLife > 1e-4f && dt > 0.0f) {
            const float y = 2.0f * 0.69314718f / m_weight.speedHalfLife;
            const float gap = m_animSpeed - speed;
            const float j1 = m_animSpeedVel + gap * y;
            const float e = std::exp(-y * dt);
            m_animSpeed = speed + e * (gap + j1 * dt);
            m_animSpeedVel = e * (m_animSpeedVel - j1 * y * dt);
            speed = std::max(0.0f, m_animSpeed);
        }
    }
    m_animSpeed = speed;
    if (m_move) {
        float param = speed, rate = 1.0f;
        if (m_weight.naturalPace && naturalPace(speed, param, rate)) {
            m_move->setParameter(param);
            m_move->speed = rate;
            m_strideWarp = 1.0f;
        } else {
            m_move->setParameter(speed);
            m_move->speed = strideRate(speed, &m_strideWarp);
        }
    }
    if (strafing() && p.layer(0).current() == m_strafeMove) {
        // The way the body moves against its facing, eased (half-life 0.08 s: a change of step reads, a frame's jitter
        // doesn't), at the eased speed above; each walk played so its stride covers the ground, blended by direction.
        const glm::vec3 fwd = loco.facing(), right(-fwd.z, 0.0f, fwd.x);
        const glm::vec2 local(glm::dot(m_capsuleVel, right), glm::dot(m_capsuleVel, fwd));
        if (dt > 0.0f) m_strafeVel += (local - m_strafeVel) * (1.0f - std::exp(-0.69314718f / 0.08f * dt));
        const float len = glm::length(m_strafeVel);
        const glm::vec2 dir = len > 1e-3f ? m_strafeVel / len : glm::vec2(0.0f, 1.0f);
        m_strafeMove->setParameter2(dir * speed);
        const float cx = std::abs(dir.x), cy = std::abs(dir.y);
        const float stride = (cy * (dir.y >= 0.0f ? m_strafeStride[0] : m_strafeStride[1]) + cx * (dir.x < 0.0f ? m_strafeStride[2] : m_strafeStride[3])) /
                             std::max(1e-3f, cx + cy);
        const float walkAt = m_strideAt[1] > 0.0f ? m_strideAt[1] : 1.6f;
        const float t = std::clamp(speed / walkAt, 0.0f, 1.0f);
        float rate = 1.0f + (walkAt / std::max(0.3f, stride) - 1.0f) * (t * t * (3.0f - 2.0f * t));
        if (speed > walkAt && m_strafeJogAt <= 0.0f) rate *= speed / walkAt; // no side jogs: the walks step faster
        m_strafeMove->speed = m_weight.strideMatch ? std::clamp(rate, 0.5f, 2.5f) : 1.0f;
        m_strideWarp = 1.0f;
    }
    if (m_crouchMove) {
        // Its stride covers the ground, the way the walk's does (task 122b).
        m_crouchMove->setParameter(speed);
        const float t = std::clamp(speed / std::max(0.1f, m_crouchAt), 0.0f, 1.0f);
        const float matched = m_weight.strideMatch && m_crouchStride > 0.2f ? m_crouchAt / m_crouchStride : 1.0f;
        m_crouchMove->speed = std::clamp(1.0f + (matched - 1.0f) * t, 0.5f, 2.0f);
    }
}

// The walk mixer's playback rate for `speed` (task 122b): the blended
// clips' stride speed covers the ground. Between two clips their strides
// blend as the mixer blends them; from standing to walking the idle adds
// no stride, so the rate eases in from 1 with the walk's weight.
bool PlayerBody::setStrafe(bool on) {
    m_strafeOn = on;
    return !on || m_strafeMove != nullptr;
}

bool PlayerBody::naturalPace(float speed, float& param, float& rate) const {
    if (!m_weight.strideMatch || !m_strideOk) return false;
    // the strides (idle covers nothing) and where each clip sits on the mixer's axis
    const float s[4] = { 0.0f, m_stride[1], m_stride[2], m_stride[3] };
    const float a[4] = { 0.0f, m_strideAt[1], m_strideAt[2], m_strideAt[3] };
    if (!(s[1] > 0.1f && s[2] > s[1] + 0.1f && s[3] > s[2] + 0.1f)) return false;
    rate = 1.0f;
    if (speed <= 0.0f) {
        param = 0.0f;
        return true;
    }
    if (speed >= s[3]) { // faster than the sprint's own stride: the sprint, played faster
        param = a[3];
        rate = std::clamp(speed / s[3], 1.0f, 2.0f);
        return true;
    }
    int k = 1;
    while (k < 3 && speed > s[k]) ++k;
    const float t = std::clamp((speed - s[k - 1]) / std::max(1e-3f, s[k] - s[k - 1]), 0.0f, 1.0f);
    param = a[k - 1] + (a[k] - a[k - 1]) * t;
    return true;
}

float PlayerBody::strideRate(float speed, float* warp) const {
    if (warp) *warp = 1.0f;
    if (!m_weight.strideMatch || !m_strideOk || speed <= 0.0f) return 1.0f;
    int k = 1;
    while (k < 3 && speed > m_strideAt[k]) ++k;
    const float lo = m_strideAt[k - 1], hi = m_strideAt[k];
    const float t = std::clamp((speed - lo) / std::max(1e-3f, hi - lo), 0.0f, 1.0f);
    float rate = 1.0f;
    if (k == 1) {
        // Idle to walk: speed = t * walkAt, stride = t * walk's.
        const float matched = m_strideAt[1] / m_stride[1];
        rate = 1.0f + (matched - 1.0f) * (t * t * (3.0f - 2.0f * t));
    } else {
        // Running: never much slower than the clip was made (UAL's jog
        // covers 5.9 m/s: slowed to 3.6 it floats, and its knee's big key
        // steps turn into pops the IK makes worse). Task 122c: down to
        // runRateMin, and what is still too long is taken out of the steps
        // (stride warping, CharacterIk::Settings::strideScale), so the
        // feet cover the ground the body does. Faster when it falls short.
        // (the least rate: Weight::runRateMin, 0.8 by default; CB 12 Dec)
        const float runRateMin = std::clamp(m_weight.runRateMin, 0.5f, 1.5f);
        const float stride = m_stride[k - 1] + (m_stride[k] - m_stride[k - 1]) * t;
        const float ratio = speed / std::max(0.1f, stride);
        rate = std::max(m_weight.strideWarp ? runRateMin : 1.0f, ratio);
        if (warp && m_weight.strideWarp) *warp = std::clamp(ratio / rate, 0.6f, 1.0f);
    }
    return std::clamp(rate, 0.5f, 2.0f);
}


void PlayerBody::aimBone(khy::Pose& pose, int bone, int child, const glm::vec3& dir, float w) const {
    if (bone < 0 || child < 0 || w <= 0.0f || glm::length(dir) < 1e-4f) return;
    const std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
    const glm::vec3 a(world[size_t(bone)][3]), b(world[size_t(child)][3]);
    if (glm::length(b - a) < 1e-4f) return;
    const glm::vec3 from = glm::normalize(b - a), to = glm::normalize(dir);
    const float c = std::clamp(glm::dot(from, to), -1.0f, 1.0f);
    glm::vec3 axis = glm::cross(from, to);
    if (glm::length(axis) < 1e-5f) return; // already there (or straight opposite: leave it)
    const glm::quat swing = glm::angleAxis(std::acos(c) * std::clamp(w, 0.0f, 1.0f), glm::normalize(axis));
    const int parent = m_rig.bones[size_t(bone)].parent;
    glm::quat pr(1.0f, 0.0f, 0.0f, 0.0f);
    if (parent >= 0) {
        const glm::mat3 m(world[size_t(parent)]);
        pr = glm::quat_cast(glm::mat3(glm::normalize(m[0]), glm::normalize(m[1]), glm::normalize(m[2])));
    }
    pose[size_t(bone)].r = glm::normalize(glm::inverse(pr) * swing * pr * pose[size_t(bone)].r);
}

void PlayerBody::slidePose(khy::Pose& pose, bool sliding, const glm::vec3& facing, float dt) {
    constexpr float kEase = 12.0f; // 1/s: in about 0.2 s
    m_slideW += ((sliding ? 1.0f : 0.0f) - m_slideW) * std::min(1.0f, kEase * dt);
    if (m_slideW < 0.01f || pose.size() != m_rig.bones.size()) return;
    if (clipsOnly() || m_slideClip) return; // (the weight still says "sliding" to the feet below; the pose is the clip's)
    const float w = m_slideW;
    // The body's forward, up and left in model space (the model's file may face either way).
    const glm::mat3 toModel = glm::inverse(glm::mat3(m_models->transform(m_instance)));
    const glm::vec3 up = glm::normalize(toModel * glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 fwd = glm::normalize(toModel * glm::vec3(facing.x, 0.0f, facing.z));
    const glm::vec3 left = glm::normalize(glm::cross(up, fwd));
    const int pelvis = boneNamed(m_rig, "pelvis");
    // The hips down near the ground (the capsule is 0.9 m): about 0.45 of standing.
    if (pelvis >= 0 && m_restPelvisY > 0.1f) {
        const std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
        const float y = glm::dot(glm::vec3(world[size_t(pelvis)][3]), up);
        const float drop = std::max(0.0f, y - m_restPelvisY * 0.45f) * w;
        const int parent = m_rig.bones[size_t(pelvis)].parent;
        glm::vec3 d = -up * drop;
        if (parent >= 0) d = glm::inverse(glm::mat3(world[size_t(parent)])) * d;
        pose[size_t(pelvis)].t += d;
    }
    // Leaning back 25 degrees, a little toward the left hip it slides on.
    const int spine = boneNamed(m_rig, "spine_01"), neck = boneNamed(m_rig, "neck_01");
    aimBone(pose, spine, neck, glm::normalize(up - fwd * 0.47f + left * 0.12f), w);
    // The right leg out in front, nearly straight, the heel just off the ground.
    aimBone(pose, boneNamed(m_rig, "thigh_r"), boneNamed(m_rig, "calf_r"), glm::normalize(fwd - up * 0.35f - left * 0.08f), w);
    aimBone(pose, boneNamed(m_rig, "calf_r"), boneNamed(m_rig, "foot_r"), glm::normalize(fwd - up * 0.45f), w);
    // The left leg folded under: knee forward and out to the side, the shin back along the ground.
    aimBone(pose, boneNamed(m_rig, "thigh_l"), boneNamed(m_rig, "calf_l"), glm::normalize(fwd * 0.55f - up * 0.6f + left * 0.45f), w);
    aimBone(pose, boneNamed(m_rig, "calf_l"), boneNamed(m_rig, "foot_l"), glm::normalize(-fwd * 0.8f - up * 0.35f + left * 0.2f), w);
    // The left hand trails low beside the hip, the right arm reaches forward for balance.
    aimBone(pose, boneNamed(m_rig, "upperarm_l"), boneNamed(m_rig, "lowerarm_l"), glm::normalize(-up * 0.8f + left * 0.45f - fwd * 0.3f), w);
    aimBone(pose, boneNamed(m_rig, "lowerarm_l"), boneNamed(m_rig, "hand_l"), glm::normalize(-up * 0.7f + left * 0.2f + fwd * 0.2f), w);
    aimBone(pose, boneNamed(m_rig, "upperarm_r"), boneNamed(m_rig, "lowerarm_r"), glm::normalize(fwd * 0.75f - up * 0.25f - left * 0.35f), w);
    aimBone(pose, boneNamed(m_rig, "lowerarm_r"), boneNamed(m_rig, "hand_r"), glm::normalize(fwd * 0.9f + up * 0.1f - left * 0.1f), w);
}

void PlayerBody::pose(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, float dt) {
    std::vector<glm::mat4>* locals = m_models->boneLocals(m_instance);
    if (!locals) return;
    using State = khy::Locomotion::State;
    khy::Pose pose = m_player->pose();
    const State st = loco.state();
    const float progress = loco.traversalProgress();
    {
        slidePose(pose, loco.sliding(), loco.facing(), dt);
        twistPose(pose, loco.facing(), dt);
    }
    auto ground = [&world](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        const khy::RigidWorld::RayHit h = world.raycast(from, glm::vec3(0, -1, 0), 1.2f);
        if (!h.hit || h.normal.y < 0.5f) return false;
        hit = h.point;
        normal = h.normal;
        return true;
    };
    m_dt = dt;
    setLean(!clipsOnly()); // clips only: the run as authored, no lean into speed changes and turns over it (Kees 2026-12-09)
    const bool realMantle = loco.mantling() && m_mantleState[static_cast<int>(loco.mantle().type())] != nullptr;
    // A real clip places the feet itself on a climb, a hang and a vault:
    // the ground pull goes off at once (fading, it drags the rising body
    // down toward the floor it left and the arms through the top).
    // Task 122i: a moment off the ground going down the stairs (off a riser's edge, running) is
    // still a step down them: the feet stay on the ground and with the stair gait.
    m_stairAirTime = st == State::Air ? m_stairAirTime + dt : 0.0f;
    const bool stairBriefAir = st == State::Air && m_stairWalkPrev && m_stairAirTime < 0.35f && world.characterVelocity(id).y < 0.5f && world.characterVelocity(id).y > -4.0f;
    // Sliding (CB 1.33): the feet ride along with the body, not planted.
    const bool groundOn = (st == State::Ground && m_slideW < 0.5f) || stairBriefAir || (st == State::Climb && progress > (realMantle ? 0.9f : 0.75f));
    const bool clipFeet = (st == State::Climb && realMantle) || (st == State::Hang && m_hang[m_hangKind].idle) || (st == State::Vault && m_vault);
    g_bodyTiming.mark(3);
    m_ik.feetOnGround(groundOn, !groundOn && clipFeet);
    // G120: the duck under a low roof (khy/LowGap.h): the back and neck bend forward until the head fits; the hips and
    // legs stay where the IK put them.
    if (m_headRoom < 2.5f) {
        const glm::mat4 toWorld = m_models->transform(m_instance);
        const glm::vec3 feet = world.characterPosition(id);
        const glm::vec4 roof = glm::inverse(toWorld) * glm::vec4(feet.x, feet.y + m_headRoom, feet.z, 1.0f);
        khy::duckHead(m_rig, pose, roof.y / roof.w);
    }
    // G108: the mannequin's jump clips (Jump_Start, Jump_Loop) hold both arms straight out at the shoulders, a T-pose in
    // the air: turned down while off the ground (khy/JumpArms.h); a hang, climb or vault keeps its clip's arms.
    {
        // On a critically damped spring (half-life 0.08 s): a plain ease jerked the arms at full speed the frame the body
        // landed, the hands 90-170 m/s^2 past the motion verifier's limit (the jump proof 2026-11-30, f603-606).
        const float goal = st == State::Air && !stairBriefAir ? 1.0f : 0.0f;
        const float y = 2.0f * 0.69314718f / 0.08f;
        const float j0 = m_airArms - goal, j1 = m_airArmsVel + j0 * y, e = std::exp(-y * dt);
        m_airArms = std::clamp(e * (j0 + j1 * dt) + goal, 0.0f, 1.0f);
        m_airArmsVel = e * (m_airArmsVel - j1 * y * dt);
    }
    khy::lowerArmsInAir(m_rig, pose, m_airArms);
    // Task 241 (Kees 2026-11-30: "the jumping is still bad"): the body of a jump, by its phases (gmb.io/jump, khy/JumpArms.h):
    // the load hinges the hips (chest over the knees), sinks to a quarter squat and swings the arms back; the take-off
    // extends, the arms swinging forward and up by the ears; in the air they come down and forward as it falls; the
    // landing absorbs (the pelvis's dip) with the chest over the knees and the arms forward for balance, then stands.
    {
        float wantArms = 0.0f, wantTrunk = 0.0f, crouch = 0.0f, rate = 10.0f;
        const khy::Locomotion::Windup& w = loco.windup();
        if (loco.jumped()) {
            m_sinceJump = 0.0f;
            m_fromJump = true;
        } else {
            m_sinceJump += dt;
        }
        if (loco.landed()) m_sinceLand = 0.0f;
        else m_sinceLand += dt;
        const bool inAir = st == State::Air && !stairBriefAir;
        if (st == State::Ground && w.active() && m_jump) {
            const float l = std::clamp(w.load, 0.0f, 1.0f);
            const bool standing = w.kind == khy::Locomotion::JumpKind::Standing, longJump = w.kind == khy::Locomotion::JumpKind::Long;
            crouch = -(standing ? 0.14f : longJump ? 0.08f : 0.06f) * l;
            wantArms = -45.0f * l;
            wantTrunk = (longJump ? 15.0f : 25.0f) * l;
            rate = 20.0f;
        } else if (inAir && m_fromJump && m_sinceJump < 0.22f) {
            const float k = glm::smoothstep(0.0f, 0.2f, m_sinceJump); // the push-off: hips, knees, ankles, arms up
            wantArms = glm::mix(-45.0f, 130.0f, k);
            wantTrunk = glm::mix(25.0f, -5.0f, k);
            rate = 30.0f;
        } else if (inAir && m_fromJump) {
            const float vy = world.characterVelocity(id).y; // rising: arms still up; falling: down and forward
            const float falling = std::clamp(-vy / 3.0f, 0.0f, 1.0f);
            wantArms = glm::mix(120.0f, 35.0f, falling);
            wantTrunk = glm::mix(-3.0f, 12.0f, falling);
        } else if (st == State::Ground && m_fromJump && m_sinceLand < 0.6f) {
            const float k = glm::smoothstep(0.1f, 0.6f, m_sinceLand); // absorbed, then up
            wantArms = 35.0f * (1.0f - k);
            wantTrunk = 20.0f * (1.0f - k);
        } else if (st == State::Ground && m_sinceLand >= 0.6f) {
            m_fromJump = false;
        }
        // On critically damped springs (Holden's half-life form), not a plain ease: the ease starts at full speed whenever
        // the phase changes its target, and the hands jumped 130-230 m/s^2 past the motion verifier's limit at the tap
        // jump's landing and the long jump's take-off (the jump proof on the PC, 2026-11-30, frames 151-155 and 603-606).
        const float halfLife = 0.693f / rate * 1.4f;
        auto spring = [&](float& x, float& v, float goal) {
            const float y = 2.0f * 0.69314718f / halfLife;
            const float j0 = x - goal, j1 = v + j0 * y, e = std::exp(-y * dt);
            x = e * (j0 + j1 * dt) + goal;
            v = e * (v - j1 * y * dt);
        };
        // A piece on the back (carryGrip Back): the trunk bends forward under it, as one carries a sack (Kees's photos).
        if (m_carryBox && m_carryGrip == CarryGrip::Back && !inAir) wantTrunk += backLeanDegrees();
        spring(m_jumpArmSwing, m_jumpArmVel, wantArms);
        spring(m_jumpTrunk, m_jumpTrunkVel, wantTrunk);
        m_ik.setCrouch(clipsOnly() ? 0.0f : crouch);
        if (static const bool trace = std::getenv("KHY_JUMP_TRACE") != nullptr; trace)
            std::fprintf(stderr, "JT st %d act %d kind %d load %.2f crouch %.3f arms %.1f trunk %.1f sinceJ %.2f sinceL %.2f\n", static_cast<int>(st), w.active() ? 1 : 0,
                         static_cast<int>(w.kind), double(w.load), double(crouch), double(m_jumpArmSwing), double(m_jumpTrunk), double(m_sinceJump), double(m_sinceLand));
        static const bool noJumpBody = std::getenv("KHY_NO_JUMP_BODY") != nullptr;
        if (!noJumpBody && !clipsOnly()) khy::jumpBody(m_rig, pose, m_jumpArmSwing, m_jumpTrunk, holding() ? 0.0f : 1.0f);
    }
    // Hands on the top edge while going over it, unless a real clip does it.
    const bool standInVault = st == State::Vault && !m_vault && progress < 0.45f;
    const bool standInClimb = st == State::Climb && !realMantle && progress < 0.7f;
    const bool standInHang = st == State::Hang && !m_hang[m_hangKind].idle;
    if (standInVault || standInClimb || standInHang) {
        const khy::Locomotion::Obstacle& o = loco.lastObstacle();
        const glm::vec3 in = -o.normal;
        const glm::vec3 side(in.z, 0.0f, -in.x);
        const glm::vec3 grip = st == State::Hang ? loco.hangEdge() : glm::vec3(o.face.x, o.target.y, o.face.z);
        const glm::vec3 edge(grip.x + in.x * 0.08f, grip.y + 0.02f, grip.z + in.z * 0.08f);
        // Left hand to the character's left (-side seen facing the wall).
        for (int i = 0; i < 2; ++i) {
            const float s = i == khy::CharacterIk::Left ? 1.0f : -1.0f;
            const glm::vec3 hand = edge + side * (0.22f * s);
            m_ik.hand(static_cast<khy::CharacterIk::Side>(i), hand, hand - in * 0.3f + side * (0.35f * s) - glm::vec3(0, 0.5f, 0));
        }
    }
    // KHY_CONTACT_IK=0 turns the safety net off (to compare with the bare clips).
    static const bool contactOn = [] {
        const char* e = std::getenv("KHY_CONTACT_IK");
        return !(e && e[0] == '0');
    }();
    // Task 121c: a hand a layer still held as a clip took over (a wall
    // touch fading out) is handed over to the clip in the body's own space.
    g_bodyTiming.mark(4);
    handoffBegin(clipFeet && contactOn, *locals);
    m_ik.setElbowFromClip(clipFeet && contactOn && (st == State::Hang || loco.mantling()));
    if (clipFeet && contactOn) contactIk(loco, world, pose);
    else {
        m_prevHandOk[0] = m_prevHandOk[1] = false;
        m_moveW[0] = m_moveW[1] = 0.0f;
        m_gripHave[0] = m_gripHave[1] = false;
    }
    const glm::vec3 velocity = st == State::Ground || st == State::Air ? world.characterVelocity(id) : glm::vec3(0.0f);
    // Kees 2026-11-30: "if you have something in your hand, mostly you try to keep that hand still". The bones the held thing
    // names as still (Animation Studio > Hold, interactions.json "still") keep the standing pose, not the walk's and run's
    // swing, as it comes up into the hand; a swing (strike, two-handed) moves them as it must.
    // Carrying a piece in both arms (Kees 2026-11-30 11:47: "when walking and running the arms are still flailing ... the
    // arms should stop generating movement since he's holding an item"; "he breaks all his fingers"): from the shoulders
    // to the fingertips the arms keep the standing pose, not the walk's and run's swing. The hands' IK (poseCarry) and the
    // fingers' closing then start from a still arm, so nothing of the clip's swing comes through. Eased in over
    // 1 / kCarryStillRate s at the pick-up.
    {
        constexpr float kCarryStillRate = 5.0f;
        static const bool stillOn = !(std::getenv("KHY_CARRY_STILL") && std::getenv("KHY_CARRY_STILL")[0] == '0'); // =0: the old way, to compare
        const bool carryingArms = stillOn && m_carryBox && !(m_held->model && !m_held->stowed);
        m_carryStill = std::clamp(m_carryStill + (carryingArms ? 1.0f : -1.0f) * kCarryStillRate * dt, 0.0f, 1.0f);
        if (m_carryStill > 0.0f && !m_standPose.empty()) {
            for (int side = carryHandFrom(); side < carryHandTo(); ++side) { // one hand: the left arm swings free
                std::vector<int>& chain = m_armChain[side];
                if (chain.empty()) {
                    const int top = boneNamed(m_rig, side == 0 ? "clavicle_l" : "clavicle_r");
                    for (size_t b = 0; top >= 0 && b < m_rig.bones.size(); ++b)
                        for (int p = int(b); p >= 0; p = m_rig.bones[size_t(p)].parent)
                            if (p == top) {
                                chain.push_back(int(b));
                                break;
                            }
                }
                const float w = m_carryStill * m_carryStill * (3.0f - 2.0f * m_carryStill);
                for (const int b : chain)
                    if (size_t(b) < pose.size() && size_t(b) < m_standPose.size())
                        pose[size_t(b)].r = glm::slerp(pose[size_t(b)].r, m_standPose[size_t(b)].r, w);
            }
            // The chest too: the run clip twists the shoulders 15 cm forward and back each step, and with the hands
            // on the piece in front the elbows folded and straightened with it (shoulder to wrist 0.20 to 0.49 m
            // over half a stride, KHY_CARRY_LOG=2). Someone carrying a board in both hands keeps the chest square.
            // Only the twist about the body's up goes (KHY_CARRY_CHEST 0..1, default 0.85, of it): easing the whole
            // spine to the stand pose kept the run's forward hip tilt and he hunched over the board.
            static const float chestK = [] {
                const char* e = std::getenv("KHY_CARRY_CHEST");
                return e ? std::clamp(float(std::atof(e)), 0.0f, 1.0f) : 0.85f;
            }();
            static const int spine1 = boneNamed(m_rig, "spine_01"), chest = boneNamed(m_rig, "spine_03");
            const float wc = chestK * m_carryStill * m_carryStill * (3.0f - 2.0f * m_carryStill);
            if (wc > 0.0f && spine1 >= 0 && chest >= 0 && size_t(chest) < pose.size()) {
                if (m_standChest.w == 0.0f) {
                    const std::vector<glm::mat4> stand = khy::poseToModel(m_rig, m_standPose);
                    m_standChest = glm::quat_cast(glm::mat3(stand[size_t(chest)]));
                }
                const std::vector<glm::mat4> now = khy::poseToModel(m_rig, pose);
                // the chest's turn off its standing turn, and of that the part about up (model y)
                const glm::quat off = glm::quat_cast(glm::mat3(now[size_t(chest)])) * glm::inverse(m_standChest);
                const glm::vec3 ahead = off * glm::vec3(0.0f, 0.0f, 1.0f);
                if (ahead.x * ahead.x + ahead.z * ahead.z > 1e-4f) {
                    const float yaw = std::atan2(ahead.x, ahead.z);
                    const glm::quat undo = glm::angleAxis(-yaw * wc, glm::vec3(0.0f, 1.0f, 0.0f)); // model space
                    const int parent = m_rig.bones[size_t(spine1)].parent;
                    const glm::quat parentR = parent >= 0 ? glm::quat_cast(glm::mat3(now[size_t(parent)])) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                    // turned in the model's space at spine_01: local' = parent^-1 * undo * parent * local
                    pose[size_t(spine1)].r = glm::normalize(glm::inverse(parentR) * undo * parentR * pose[size_t(spine1)].r);
                }
            }
        }
    }
    poseHeld(loco, pose);
    g_bodyTiming.mark(5);
    const bool heldBefore = m_held->model != 0;
    // Task 122: reach, pick up, squeeze, balance, slope lean, wall touch, look.
    // Not while a clip and contactIk own the hands and feet (hanging,
    // climbing, vaulting): a wall touch fading out set the hand after the
    // grip did and the arm popped as the hang began (task 121b).
    if (!(clipFeet && contactOn)) {
        const glm::mat4 toWorld = m_models->transform(m_instance);
        auto ray = [&world](const glm::vec3& from, const glm::vec3& dir, float length) {
            const khy::RigidWorld::RayHit h = world.raycast(from, dir, length);
            Gestures::Ray r;
            r.hit = h.hit;
            r.point = h.point;
            r.normal = h.normal;
            r.distance = h.distance;
            return r;
        };
        const bool toolInHands = m_upper != Upper::None || m_once != nullptr; // setUpper: no wall touch takes a hand
        m_gestures.setStriking(m_strike ? m_player->layer(1).weight() : 0.0f);
        m_gestures.setHandsPlaced(m_handsPlaced);
        // Clips only (Kees 2026-12-09: "the arms flailing around when you're close to the wall, that can be removed"): no
        // wall touch, squeeze, balance arms or slope lean over the run clip; a script's reach (the slap), a pick-up and the
        // head's look stay.
        Gestures::Settings& gs = m_gestures.settings();
        // G879: the numbers live in the IK settings (the editor's Procedural animation page, editor_procedural.json,
        // Lua player.gestures); headLayer is the body's own, set at load from the gaze.
        {
            const bool head = gs.headLayer;
            gs = m_ik.settings().gestures;
            gs.headLayer = head;
        }
        const Gestures::Settings gsWas = gs;
        if (clipsOnly()) gs.wallTouch = gs.squeeze = gs.balance = gs.slope = false;
        m_gestures.apply(m_rig, pose, toWorld, loco.facing(), loco.groundSpeed(), st == State::Ground,
                         (m_held->model != 0 && !m_held->lowering) || toolInHands, m_ik, ray, dt);
        gs = gsWas;
        // The hand took something just now (the pick-up's grab calls hold()):
        // the hold has the hand from this frame on. Before task 122b it only
        // did from the next frame, and in between nothing held the hand: it
        // fell to the clip's for a frame (11 cm, 30 degrees) and came back.
        if (!heldBefore && m_held->model != 0) poseHeld(loco, pose);
        // A tool pinned in one hand (player.pin: the claw on a nail) keeps that hand: the gestures (a wall touch, the
        // squeeze) had taken it 25-50 cm off the grip, the hammer with it (KHY_PIN_LOG).
        if (m_pinWeight > 0.0f && m_held->model && m_held->support < 0 && !m_held->stowed)
            m_ik.hand(m_holdSide == 0 ? khy::CharacterIk::Left : khy::CharacterIk::Right, m_pinHandTarget, m_pinHandElbow, m_pinHandTurn);
    }
    // After the gestures: their squeeze took the carried piece in front of the chest for a tight space and
    // set the hands in front of the belly over the carry's (the hands 20-30 cm off the piece, KHY_CARRY_LOG).
    poseCarry(loco);
    g_bodyTiming.mark(6);
    const glm::mat4 bodyToWorld = m_models->transform(m_instance);
    // Task 122c: stand as tall as the idle on the ground, unless bending to
    // pick something up or under something low (then the clip's height:
    // a low space is the layers' and the clips' to crouch in).
    {
        khy::CharacterIk::Settings::StandTall& tall = m_ik.settings().tall;
        tall.height = m_restPelvisY; // as tall as straight legs: the standing legs decide how tall
        // G516 r5 (BUILD 179adf965: hands 0.12-0.18 m off the drawbar in the game, the unit test passing): a low far reach
        // dips the pelvis after the back's bend (Gestures), and this stand-tall stood it straight back up, so in the game
        // only the bend was left (the unit test's IK has no stand-tall). Stand as tall less that dip.
        tall.height = std::max(0.3f, tall.height - m_gestures.state().reachDrop);
        float w = st == State::Ground && !(clipFeet && contactOn) ? 1.0f - std::clamp(m_gestures.state().crouch, 0.0f, 1.0f) : 0.0f;
        if (w > 0.0f) {
            const glm::vec3 base(bodyToWorld[3]);
            const float headroom = m_idlePelvisY * 1.9f; // about the top of the head over the feet
            const khy::RigidWorld::RayHit h = world.raycast(base + glm::vec3(0.0f, m_idlePelvisY, 0.0f), glm::vec3(0, 1, 0), headroom);
            if (h.hit) w *= std::clamp((m_idlePelvisY + h.distance - headroom * 0.9f) / (headroom * 0.1f), 0.0f, 1.0f);
        }
        // (clips only: a charging jump's crouch is the crouch clip's, not stood back up by the IK)
        if (clipsOnly() && m_jumpCharge && loco.windup().kind == khy::Locomotion::JumpKind::Standing) w = 0.0f;
        tall.weight = w * (1.0f - std::clamp(std::max(m_wantCrouch, m_wantCrawl), 0.0f, 1.0f)) * (1.0f - m_twoHand.lowNow()); // M3k: a low blow bends the knees
    }
    // Task 122c: the run's steps as long as the ground it covers (the walk's already are: strideRate).
    m_ik.settings().strideScale = st == State::Ground && !(clipFeet && contactOn) ? m_strideWarp : 1.0f;
    {
        const glm::vec3 f = loco.facing();
        m_ik.settings().strideAxis = glm::vec3(glm::inverse(bodyToWorld) * glm::vec4(f.x, 0.0f, f.z, 0.0f));
    }
    // Task 122i: the stair gait, walking on the ground (not crouched, crawling, picking up or
    // carrying a clip's contacts), with a long ray down into the world.
    {
        // (on the ground a moment: a spawn or a landing settles first)
        // (a moment off the ground going down the stairs is still walking them: stairBriefAir)
        const bool settled = st == State::Ground && (loco.stateTime() > 0.25f || m_stairWalkPrev);
        const bool walking = (settled || stairBriefAir) && !(clipFeet && contactOn) && m_crawl.state().weight < 0.01f &&
                             std::max(m_wantCrouch, m_wantCrawl) < 0.5f && !m_gestures.state().picking && !m_twoHand.active() && !m_swingStance;
        m_stairWalkPrev = walking;
        m_ik.setStairWalk(walking, [&world](const glm::vec3& top, float length, glm::vec3& hit) {
            // Level geometry and kinematic things only: loose chunks of a broken wall lying in front of the feet read as 5-35 cm
            // risers, and a slab edge plus a chunk is two risers in a row, a flight (KD B21: the gait stayed on at weight 1 standing).
            const khy::RigidWorld::RayHit h = world.raycast(top, glm::vec3(0, -1, 0), length, [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m != khy::RigidWorld::Motion::Dynamic; });
            if (!h.hit || h.normal.y < 0.7f) return false;
            hit = h.point;
            return true;
        });
    }
    stancePose(pose);
    if (const float w = std::clamp(m_stanceSet.weight, 0.0f, 1.0f); w > 0.0f && st == State::Ground)
        m_ik.settings().tall.height = std::max(0.3f, m_ik.settings().tall.height - m_stanceSet.hipDrop * w); // the knees bend, the feet stay
    bendSpine(pose, bodyToWorld);
    m_reachLeanDrawn = 0.0f;
    if (std::fabs(m_reachLean) > 0.01f) { // G335: the whole body into grips up and ahead (lean)
        khy::leanFromFeet(m_rig, pose, glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), m_reachLeanRight), bodyToWorld, m_reachLean);
        m_reachLeanDrawn = m_reachLean;
    }
    if (beforeIk) beforeIk(khy::poseToModel(m_rig, pose), bodyToWorld);
    // The soles on top of what they stand on (Kees 2026-11-30): the sole's hull cast down onto the level (not loose pieces).
    // KHY_NO_SOLE_CAST=1: the feet as before the sole cast (the stairs proof's old run, same build).
    static const bool noSoleCast = std::getenv("KHY_NO_SOLE_CAST") != nullptr;
    if (noSoleCast) m_ik.setSoleCast({});
    else m_ik.setSoleCast([this, &world](const std::vector<glm::vec3>& points, float above) {
        std::vector<glm::vec3> from(points);
        for (glm::vec3& p : from) p.y += above;
        const khy::RigidWorld::ShapeHit h = world.castConvex(from, glm::vec3(0.0f, -above, 0.0f),
                                                             [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m != khy::RigidWorld::Motion::Dynamic; });
        const float lift = h.hit && h.when > 0.0f ? above * (1.0f - h.when) : 0.0f;
        if (keepSoleView) {
            SoleView view;
            view.points = points;
            for (glm::vec3& p : view.points) p.y += lift;
            view.found = h.hit;
            view.hit = h.point;
            view.normal = h.normal;
            view.lift = lift;
            m_soleView.push_back(std::move(view));
        }
        return lift;
    });
    // A tool pinned in one hand out of the arm's reach (the claw on a nail low on a wall, the slab's edge between
    // you and it): the body bows in to it, eased; back up as the pin lets go (pinItem's reach and maxBow).
    {
        const bool one = m_pinWeight > 0.0f && m_held->model && m_held->support < 0 && !m_held->stowed;
        const float want = one ? std::clamp(m_pinBow + 80.0f * m_pinExcess, 0.0f, m_pinMaxBow) : 0.0f;
        m_pinBow += (want - m_pinBow) * (1.0f - std::exp(-dt / 0.12f));
        if (m_pinBow > 0.05f) khy::bowSpine(m_rig, pose, loco.facing(), bodyToWorld, m_pinBow, m_pinBow * 0.004f);
    }
    // A piece to be carried still low (the pick-up, CarryModule: the hands go to it where it lies): on top of the crouch
    // the back bows down to it, up to carryBowMax degrees, eased; straight again as it comes up.
    {
        float want = 0.0f;
        if (m_carryBox) {
            const float low = (*m_carryBox)[3].y - bodyToWorld[3].y; // its middle over the feet
            want = std::clamp((m_carryBowFrom - low) / std::max(0.1f, m_carryBowFrom), 0.0f, 1.0f) * m_carryBowMax;
        }
        m_carryBow += (want - m_carryBow) * (1.0f - std::exp(-dt / 0.15f));
        if (m_carryBow > 0.05f) khy::bowSpine(m_rig, pose, loco.facing(), bodyToWorld, m_carryBow, m_carryBow * 0.004f);
    }
    carryKneesClear(pose, loco.facing(), bodyToWorld, st == State::Ground, dt); // G409
    g_bodyTiming.mark(7);
    m_soleView.clear();
    m_ik.apply(m_rig, pose, bodyToWorld, ground, velocity, dt);
    g_bodyTiming.mark(8);
    if (clipFeet && contactOn && st == State::Hang && m_weight.hangFit) kneesOffWall(loco, pose, bodyToWorld, dt); // task 122e
    // Task 122b: what the layers and the IK added moves at human speeds (on
    // the ground; hanging and climbing the grip is exact, the limits ease off),
    // then the hands out of what they touch once more (the eased arm may lag into it).
    // Task 122e: before the crawl, and on while it fades (the arms' IK as the body stood
    // up from the crawl jumped 80-90 degrees a frame unlimited); the crawl comes after.
    // D-51 (the motion verifier: both hands 9-13 cm off the sledge's handle while walking with it): with a
    // tool in both hands, the tool's own path (TwoHandSwing, eased) is what the arms follow; the limits only
    // made them lag off the handle.
    const bool bothHands = m_held->model && m_held->support >= 0 && !m_held->stowed && m_held->raise >= 1.0f; // (still on while it comes up: CB TASKS 1.42)
    // G163 (Kees 2026-11-28: "hands should always touch the object"): carrying a piece the hands are on it, like a
    // contact: the limits let them lag off it (0.56-0.65 m walking and turning).
    const bool carrying = m_carryBox && !(m_held->model && !m_held->stowed);
    // A tool pinned in one hand (the claw on a nail, the driver on a screw) is a contact too: the limits let the hand lag
    // off the grip and the tool off the nail.
    const bool pinnedOne = m_pinWeight > 0.0f && m_held->model && m_held->support < 0 && !m_held->stowed;
    m_limiter.setActive(st == State::Ground && !(clipFeet && contactOn) && !m_gestures.state().handOnContact && !bothHands && !carrying &&
                        !pinnedOne && !m_handsPlaced);
    // The still bones again after the hold and the gestures (round 4 PC video: set only before poseHeld, the hold solve and
    // the gestures still bent the elbow about 80 degrees once a stride and the hammer flipped round): last word before the
    // limits, so what the held thing names as still is still.
    // Round 5 PC video: the idle clip's first frame has the arm bent 75 degrees with the hammer up in front, and the hand,
    // posed for the arm the hold made, left the hammer floating off the fist. The pose kept is the body's own standing with
    // the thing in its hand (the hold's arm, hanging): taken while it stands, kept while it walks and runs.
    // Round 6 PC video: kept straight down, the hammer went through the swinging legs (10 cm deep), and stopping popped the
    // hand 16 cm as the kept pose let go at once. It eases in and out over a quarter second, and while moving the arm
    // swings out from the body (up to 14 degrees, sideways) so the thing in the hand clears the thighs.
    if (m_held->model && m_held->arm.active()) {
        // Only on the ground or in a jump, as poseHeld: a climb, a hang, a vault or a ladder needs the hand (the KD climb test on the
        // PC: the claw hammer's still arm stayed hanging at the hip all through a 2.1 m climb, 24-28 cm off the edge).
        static const bool stillEverywhere = std::getenv("KHY_HELD_STILL_CLIMB") && std::getenv("KHY_HELD_STILL_CLIMB")[0] == '1'; // =1: the old way, to compare
        const bool handFree = stillEverywhere || st == State::Ground || st == State::Air;
        // Nor put away (stowed on the back) or with the hands placed by the game this frame (hand(): a barrow's grips): the KD
        // wheelbarrow on the PC kept the claw hammer's still right arm at the hip, its hand 0.43-0.70 m off the grip, the
        // hammer on the back all the while (Round 7b, 2026-12-02).
        const bool allowed = handFree && !m_held->stowed && !m_handsPlaced && !m_held->lowering && !m_strike && !m_twoHand.active() &&
                             m_pinWeight <= 0.0f && m_held->raise >= 1.0f && !m_held->handFrom;
        const bool moving = !(st == State::Ground && loco.groundSpeed() < 0.15f);
        m_held->arm.apply(m_rig, pose, dt, moving, allowed, [this](const khy::Pose& trial) { return heldInBody(trial); });
    }
    const bool carryGuardHere = m_weight.carryClear && m_heldCapsule && m_held->model && m_limiter.settings().on;
    // Kees 2026-11-30 (the PC run: the claw hammer's arm flailed 24 cm on average, 65 cm at most, when running): the limits
    // held back the hold's arm against the run clip's arm swing, so the swing leaked through and the carry guard then
    // snapped it back. A thing held in one hand is a contact like a pinned tool: that arm takes the hold's pose, the limits
    // keep the rest of the body.
    const bool heldOne = m_held->model && m_held->support < 0 && !m_held->stowed && !m_strike && m_limiter.settings().on;
    if (carryGuardHere || heldOne) m_preLimit = pose;
    m_limiter.apply(m_player->pose(), pose, dt);
    if (m_limiter.settings().on && m_limiter.stats().limited > 0 && m_ik.guardHands(m_rig, pose, bodyToWorld) > 0.0f)
        m_limiter.track(m_player->pose(), pose);
    // Task 122e (the 122d PC run: the carried thing 43 mm in the body for 6 frames): the arm
    // solver keeps the carried thing out of the body, then the limits slowed that arm and it
    // lagged back in. A held thing in the body wins over the limit, like a hand on a contact:
    // the carrying arm takes the solver's pose and the limits start again from there.
    auto armOf = [this](int side) -> const std::vector<int>& { // the upper arm and every bone under it, per side
        std::vector<int>& arm = side == 0 ? m_leftArm : m_rightArm;
        if (arm.empty()) {
            const int top = boneNamed(m_rig, side == 0 ? "upperarm_l" : "upperarm_r");
            for (size_t b = 0; top >= 0 && b < m_rig.bones.size(); ++b)
                for (int a = static_cast<int>(b); a >= 0; a = m_rig.bones[static_cast<size_t>(a)].parent)
                    if (a == top) {
                        arm.push_back(static_cast<int>(b));
                        break;
                    }
        }
        return arm;
    };
    if (heldOne && m_limiter.stats().limited > 0) {
        for (const int b : armOf(m_holdSide == 0 ? 0 : 1)) pose[static_cast<size_t>(b)] = m_preLimit[static_cast<size_t>(b)];
        m_limiter.track(m_player->pose(), pose);
    } else if (carryGuardHere && m_limiter.stats().limited > 0 && heldInBody(pose) > 0.003f) {
        for (const int b : armOf(1)) pose[static_cast<size_t>(b)] = m_preLimit[static_cast<size_t>(b)];
        m_limiter.track(m_player->pose(), pose);
        ++m_carryGuardFrames;
    }
    // Task 122d: on hands and knees where it is too low to crouch: the last word on the body.
    {
        auto ray = [&world](const glm::vec3& from, const glm::vec3& dir, float length) {
            const khy::RigidWorld::RayHit h = world.raycast(from, dir, length);
            Crawl::Ray r;
            r.hit = h.hit;
            r.point = h.point;
            r.normal = h.normal;
            r.distance = h.distance;
            return r;
        };
        const float want = st == State::Ground && !(clipFeet && contactOn) ? m_wantCrawl : 0.0f;
        m_crawl.apply(m_rig, pose, bodyToWorld, loco.facing(), loco.groundSpeed(), want, m_ik.bodyShape(), ray, dt);
    }
    // Task 122d: the eyes go to what the body means to do (Gestures::focus:
    // the thing it picks up, the point it reaches for, what Lua look() set).
    // Last, so nothing turns the view off it again.
    if (m_gaze.valid() && m_gazeOn) {
        const std::optional<glm::vec3>& focus = m_gestures.focus();
        if (focus) {
            const glm::vec3 t(glm::inverse(bodyToWorld) * glm::vec4(*focus, 1.0f));
            m_gaze.apply(m_rig, pose, &t, dt);
        } else {
            m_gaze.apply(m_rig, pose, nullptr, dt);
        }
    }
    if (m_pickBox && (m_statsOn || m_popLog)) {
        const float d = m_ik.handDepth(m_rig, pose, bodyToWorld, khy::CharacterIk::Right, *m_pickBox, m_pickHalf);
        m_pickWorst = std::max(m_pickWorst, d);
        ++m_pickFrames;
    }
    // KHY_CARRY_LOG=1 (G155): each half second while carrying, where each hand is against where poseCarry put it.
    static const bool carryLog = [] {
        const char* e = std::getenv("KHY_CARRY_LOG");
        return e && (e[0] == '1' || e[0] == '2');
    }();
    static const float carryLogEvery = std::getenv("KHY_CARRY_LOG") && std::getenv("KHY_CARRY_LOG")[0] == '2' ? 0.0f : 0.5f; // 2: every frame
    if (carryLog && m_carryBox) {
        m_carryLogClock += m_dt;
        if (m_carryLogClock >= carryLogEvery) {
            m_carryLogClock = 0.0f;
            const std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
            std::string line;
            for (int i = 0; i < 2; ++i) {
                const int b = m_handBone[i];
                if (b < 0 || static_cast<size_t>(b) >= model.size()) continue;
                glm::mat4 palm = model[static_cast<size_t>(b)]; // the palm's skin, not the wrist (the target is the palm)
                if (m_held->equip.valid() && m_held->equip.hand(i).valid()) palm = palm * m_held->equip.hand(i).palm;
                const glm::vec3 at(bodyToWorld * palm[3]);
                const glm::vec3 pn = glm::normalize(glm::mat3(bodyToWorld) * glm::mat3(palm) * glm::vec3(0.0f, 0.0f, 1.0f)); // out of the palm
                const glm::vec3 inBox = glm::vec3(glm::inverse(*m_carryBox) * glm::vec4(at, 1.0f));
                const int lo = m_rig.bones[static_cast<size_t>(b)].parent, upr = lo >= 0 ? m_rig.bones[static_cast<size_t>(lo)].parent : -1;
                float armLen = 0.0f, toWrist = 0.0f;
                if (upr >= 0) {
                    const glm::vec3 sh(bodyToWorld * model[static_cast<size_t>(upr)][3]), el(bodyToWorld * model[static_cast<size_t>(lo)][3]), wr(bodyToWorld * model[static_cast<size_t>(b)][3]);
                    armLen = glm::length(el - sh) + glm::length(wr - el);
                    toWrist = glm::length(wr - sh);
                    line += fmt::format(" arm {:.2f} m, shoulder to wrist {:.2f} m, shoulder ({:.2f}, {:.2f}, {:.2f});", armLen, toWrist, sh.x, sh.y, sh.z);
                }
                line += fmt::format(" hand{} at ({:.2f}, {:.2f}, {:.2f}) wants ({:.2f}, {:.2f}, {:.2f}) off {:.0f} mm, in the box ({:.2f}, {:.2f}, {:.2f}), palm faces ({:.2f}, {:.2f}, {:.2f});", i, at.x, at.y, at.z,
                                    m_carryHandAt[i].x, m_carryHandAt[i].y, m_carryHandAt[i].z, glm::length(at - m_carryHandAt[i]) * 1000.0f,
                                    inBox.x, inBox.y, inBox.z, pn.x, pn.y, pn.z);
            }
            const glm::vec3 c((*m_carryBox)[3]);
            const glm::vec3 bu = glm::normalize(glm::vec3((*m_carryBox)[0])), bv = glm::normalize(glm::vec3((*m_carryBox)[1])), bw = glm::normalize(glm::vec3((*m_carryBox)[2]));
            khy::log::get("Player")->info("carry hands: box ({:.2f}, {:.2f}, {:.2f}) half ({:.2f}, {:.2f}, {:.2f}) axes x({:.2f} {:.2f} {:.2f}) y({:.2f} {:.2f} {:.2f}) z({:.2f} {:.2f} {:.2f}){}", c.x, c.y, c.z, m_carryHalf.x,
                                          m_carryHalf.y, m_carryHalf.z, bu.x, bu.y, bu.z, bv.x, bv.y, bv.z, bw.x, bw.y, bw.z, line);
        }
    }
    {
        const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, pose);
        // contactIk looks the limbs up, but only once the feet follow the clips: until then (a swing straight after the
        // spawn, CB's slap) the hands are found by name here, so player.hand() is never nil while the body is drawn.
        for (int i = 0; i < 2; ++i) {
            const int bone = m_limb[i] >= 0 ? m_limb[i] : m_limb[0] == -2 ? boneNamed(m_rig, i == 0 ? "hand_l" : "hand_r") : -1;
            if (bone >= 0) m_gestures.reportHand(i, glm::vec3(bodyToWorld * drawn[static_cast<size_t>(bone)][3]));
        }
    }
    // Task 122c: how deep the carried thing is in the body as drawn (stats).
    if (m_heldCapsule && m_held->model && (m_statsOn || m_popLog) && m_handBone[1] >= 0 && m_ik.bodyShape().valid()) {
        const float worst = heldInBody(pose);
        m_carryInsideWorst = std::max(m_carryInsideWorst, worst * 1000.0f);
        if (worst > 0.005f && m_popLog)
            khy::log::get("Player")->info("carry inside at {:.2f} s: {:.0f} mm (raise {:.2f}, low {:.2f}, picking {})", m_statsClockAll, worst * 1000.0f, m_held->raise,
                                          m_held->lowW, m_gestures.state().picking ? 1 : 0);
        ++m_carryFrames;
        if (worst > 0.005f) ++m_carryInsideFrames;
    }
    if (!m_held->model && m_heldCapsule) {
        m_heldCapsule.reset();
        m_ik.settings().avoid.held.clear();
    }
    placeFingers(pose, clipFeet && contactOn, dt); // task 121c: on the edge a hand holds
    carryFingers(pose); // G155: open hands round a carried piece
    // G163: where the palms are now, as drawn: CarryModule puts the piece's grip slots on them.
    constexpr float kPalmFixMax = 0.2f; // m
    constexpr float kPalmFixReach = 0.97f; // of the arm's length (shoulder to palm): past it, no palm fix
    if (!m_carryBox) {
        m_palmFix[0] = m_palmFix[1] = m_surfaceFix[0] = m_surfaceFix[1] = glm::vec3(0.0f);
        m_faceOutSet[0] = m_faceOutSet[1] = false;
        m_carryHulls.clear();
        m_carryDrawnLocal.reset();
        m_clearOut[0] = m_clearOut[1] = 0.0f;
        m_handDepth[0] = m_handDepth[1] = 0.0f;
        m_palmDrawnSet[0] = m_palmDrawnSet[1] = false;
        m_clearStarted[0] = m_clearStarted[1] = false;
    } else if (!(m_held->model && !m_held->stowed) && m_held->equip.valid()) {
        // G240 (KD carry_hands, 322e12fe7): the palm's target is its skin point on the face, but a hand the arm doesn't
        // turn flat on it (palm up under a plank) can lie on its edge there, the palm's bone
        // line on the face: the palm 30 mm into the plank and the thumb 13 mm, and the two fixes that put the skin
        // point on the face held it there. The palm and the fingers' first bones as drawn are measured against the
        // piece (carryFingers), and the next target moves out of the face by that much (r2: all of it, and poseCarry
        // looks a frame ahead); it eases back in while nothing is in, so the hand settles touching the face.
        // KHY_CARRY_CLEAR=0 = before.
        for (int i = 0; i < 2; ++i) {
            if (carryClearOff()) { m_clearOut[i] = 0.0f; continue; }
            m_clearOut[i] = starter::carryClearStep(m_clearOut[i], m_handDepth[i], m_dt);
        }
        // KHY_CARRY_LOG=1: the clearance each frame it is not 0, beside the "hand in piece" lines (does it run, how far).
        static const bool clearLog = std::getenv("KHY_CARRY_LOG") != nullptr;
        if (clearLog && (m_clearOut[0] > 0.0f || m_clearOut[1] > 0.0f))
            khy::log::get("Player")->info("carry clear: left {:.1f} mm (in {:.1f}), right {:.1f} mm (in {:.1f})", m_clearOut[0] * 1000.0f,
                                          m_handDepth[0] * 1000.0f, m_clearOut[1] * 1000.0f, m_handDepth[1] * 1000.0f);
    }
    for (glm::vec3& f : m_surfaceFix)
        if (glm::length(f) > kPalmFixMax) f *= kPalmFixMax / glm::length(f);
    if (m_carryBox && !(m_held->model && !m_held->stowed) && m_held->equip.valid()) {
        const std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
        bool ok = true;
        for (int i = 0; i < 2 && ok; ++i) {
            const int b = m_handBone[i];
            if (b < 0 || static_cast<size_t>(b) >= model.size() || !m_held->equip.hand(i).valid()) ok = false;
            else {
                const glm::mat4 palmW = bodyToWorld * model[static_cast<size_t>(b)] * m_held->equip.hand(i).palm;
                m_carryPalm[i] = glm::vec3(palmW[3]);
                m_carryPalmOut[i] = glm::normalize(glm::vec3(palmW[2]));
                // G163: the palm short of its slot (the wrist's turn kept in range): the next wrist target that much further.
                // Eased and capped, so an unreachable slot never runs away.
                const glm::vec3 err = m_carryHandAt[i] - m_carryPalm[i];
                // No wind-up past the arm's reach (the pick-up: the slot low by the feet while the body still bends, then
                // rising): a palm short of a slot the arm can't reach is the reach, not the wrist, so the fix eases away
                // there instead of growing to its cap and throwing the hand (and the piece) 17-25 cm in one frame when
                // the slot comes back in reach. And the fix itself moves at most kPalmFixRate.
                if (m_armBones[i][0] == -2) {
                    m_armBones[i][0] = boneNamed(m_rig, i == 0 ? "upperarm_l" : "upperarm_r");
                    m_armBones[i][1] = boneNamed(m_rig, i == 0 ? "lowerarm_l" : "lowerarm_r");
                }
                const int up = m_armBones[i][0];
                bool beyond = false;
                if (up >= 0 && static_cast<size_t>(up) < model.size() && m_armLength[i] > 0.0f) {
                    const glm::vec3 shoulder(bodyToWorld * model[static_cast<size_t>(up)][3]);
                    const float reach = m_armLength[i] + glm::length(glm::vec3(m_held->equip.hand(i).palm[3]));
                    beyond = glm::length(m_carryHandAt[i] - shoulder) > kPalmFixReach * reach;
                }
                constexpr float kPalmFixRate = 0.6f; // m/s
                glm::vec3 step = beyond ? -m_palmFix[i] * std::min(1.0f, 8.0f * m_dt) : err * std::min(1.0f, 12.0f * m_dt);
                const float sl = glm::length(step);
                if (sl > kPalmFixRate * m_dt && sl > 0.0f) step *= kPalmFixRate * m_dt / sl;
                m_palmFix[i] += step;
                const float l = glm::length(m_palmFix[i]);
                if (l > kPalmFixMax) m_palmFix[i] *= kPalmFixMax / l;
            }
        }
        if (ok && carryOneHand()) {
            m_carryPalm[0] = m_carryPalm[1];
            m_carryPalmOut[0] = m_carryPalmOut[1];
            m_palmFix[0] = glm::vec3(0.0f);
        }
        m_carryContact = ok;
    }
    if (m_held->model && !m_held->stowed) {
        // In both hands the tool is drawn as posed (placeHeld), which a pinned pry leaves a few cm off the hands: the
        // fingers close round it there, where the eye sees the bar (BUILD 29i: "the fingers are still loose on the bar").
        std::optional<glm::mat4> drawnAt;
        if (m_held->support >= 0 && m_held->posed) drawnAt = glm::inverse(m_models->transform(m_instance)) * *m_held->posed;
        if (drawnAt) m_held->equip.closeHandOn(m_rig, pose, m_holdSide, std::min(1.0f, m_held->raise * 3.0f), *drawnAt);
        else m_held->equip.closeHand(m_rig, pose, m_holdSide, std::min(1.0f, m_held->raise * 3.0f));
        // D-43: the lower hand round the end of the handle.
        if (m_held->support >= 0 && m_held->raise > 0.6f && m_held->equip.equip(khy::EquipSlot::LeftHand, m_held->item, m_held->support))
        {
            // D-51 (the motion verifier: the lower hand's fingers 40-80 degrees past their joints): the
            // clip's left hand is already a loose fist, its fingertips past the handle, so the wrap never
            // touched it and curled on to its full stop on top of the clip's curl. The hand opens first
            // (the fingers at rest), then wraps round the handle until they touch it.
            openFingers(pose, 0);
            if (drawnAt) m_held->equip.closeHandOn(m_rig, pose, 0, 1.0f, *drawnAt);
            else m_held->equip.closeHand(m_rig, pose, 0, 1.0f);
        }
    }
    // Task 122d (the 122c PC run: the drawn hanging body still 9.9 cm in the
    // wall): the fit above sees the clip; the layers after it (IK, contacts,
    // limits) move the body again. What the drawn pose still lacks is fed
    // back into the next frame's shift, so the body as drawn obeys the fit.
    // Task 122e (the 122d PC run: still 7.2 cm in the wall): the reach's
    // feedback (the arms a few cm short with Mixamo's straight-armed idle)
    // filled the one 25 cm budget, so the wall's part could not get in. Now
    // apart: the wall's part is fed back in full and kept, the reach's at
    // half; both let go slowly (1/s), so each settles at what it takes.
    if (m_weight.hangFit && loco.state() == khy::Locomotion::State::Hang) {
        glm::vec3 wall(0.0f);
        const glm::vec3 more = hangFit(loco, m_models->transform(m_instance), pose, nullptr, nullptr, &wall);
        const float letGo = std::exp(-1.0f * dt);
        m_hangWallResidual = m_hangWallResidual * letGo + wall * 0.6f;
        m_hangResidual = m_hangResidual * letGo + (more - wall) * 0.5f;
        const float wl = glm::length(m_hangWallResidual), rl = glm::length(m_hangResidual);
        if (wl > 0.15f) m_hangWallResidual *= 0.15f / wl;
        if (rl > 0.15f) m_hangResidual *= 0.15f / rl;
    } else {
        m_hangResidual *= std::exp(-8.0f * dt);
        m_hangWallResidual *= std::exp(-8.0f * dt);
    }
    if (afterIk) afterIk(m_rig, pose, bodyToWorld);
    m_toWorld = bodyToWorld;
    // Also for a game placing the hands or setting a stance itself (the duel's guard is measured off last frame's head
    // and hands: without them it never started and the fighters boxed with their arms hanging).
    if (m_armsUsed || beforeIk || afterIk || m_handsPlaced || m_stanceSet.weight > 0.0f) m_bones = khy::poseToModel(m_rig, pose);
    m_handsPlaced = false;
    // B23 (2026-11-25): KHY_JOINT_LOG=1 logs both arms each frame of a two-handed swing, drawn and as the clip has it
    // (model space, metres): what the motion verifier's twitches are checked against.
    static const bool jointLog = std::getenv("KHY_JOINT_LOG") != nullptr;
    if (jointLog && m_twoHand.active()) {
        static const int arm[6] = { boneNamed(m_rig, "upperarm_r"), boneNamed(m_rig, "lowerarm_r"), boneNamed(m_rig, "hand_r"), boneNamed(m_rig, "upperarm_l"), boneNamed(m_rig, "lowerarm_l"), boneNamed(m_rig, "hand_l") };
        const std::vector<glm::mat4> drawnM = khy::poseToModel(m_rig, pose), clipM = khy::poseToModel(m_rig, m_player->pose());
        std::string line = fmt::format("joints t {:.3f}", m_twoHand.t);
        for (const int b : arm) {
            if (b < 0) continue;
            const glm::vec3 d(drawnM[static_cast<size_t>(b)][3]), c(clipM[static_cast<size_t>(b)][3]);
            line += fmt::format(" | {} drawn ({:.3f},{:.3f},{:.3f}) clip ({:.3f},{:.3f},{:.3f})", m_rig.bones[static_cast<size_t>(b)].name, d.x, d.y, d.z, c.x, c.y, c.z);
        }
        khy::log::get("Player")->info("{}", line);
    }
    // Kees 2026-11-26 (R11): the hands are anchors. With the tool in both hands, it is drawn where the drawn hands hold
    // it (khy::itemFromHands): rigid on the top hand, its handle turned toward the lower hand. The swing plans the
    // tool's path and the arms reach for it; where they fall short the tool follows the hands, never the reverse.
    if (m_held->model && m_held->support >= 0 && !m_held->stowed && m_held->posed && m_wanted.hand[0] && m_wanted.hand[1]) {
        const int top = m_handBone[m_holdSide == 0 ? 0 : 1], low = m_handBone[m_holdSide == 0 ? 1 : 0];
        if (top >= 0 && low >= 0) {
            const std::vector<glm::mat4> drawnM = khy::poseToModel(m_rig, pose);
            khy::TwoHandHeld held;
            held.equip = &m_held->equip;
            held.item = &m_held->item;
            held.topSide = m_holdSide;
            held.support = m_held->support;
            held.gripSlide = m_held->gripSlide;
            const khy::TwoHandFit fit = khy::itemFromHands(held, drawnM[static_cast<size_t>(top)], glm::vec3(drawnM[static_cast<size_t>(low)][3]));
            m_held->posed = m_models->transform(m_instance) * fit.itemModel;
            m_gripSlideNow = fit.slide;
            {
                // How far the fit turned the tool off its plan (the top hand's frame): the top palm's turn back onto it.
                const glm::mat4 topRest = m_held->equip.handFor(m_holdSide, m_held->item, 0, glm::mat4(1.0f));
                const glm::mat4 planned = drawnM[static_cast<size_t>(top)] * glm::inverse(topRest);
                const glm::vec3 a = glm::normalize(glm::vec3(planned[1])), b2 = glm::normalize(glm::vec3(fit.itemModel[1]));
                m_fitTurnDeg = glm::degrees(std::acos(std::clamp(glm::dot(a, b2), -1.0f, 1.0f)));
            }
            // Kees 2026-11-28 (grip order): each palm turned onto the handle, the best roll within the wrist's range.
            if (m_set && m_set->restPose().size() == pose.size())
                khy::handsOntoGrips(m_rig, pose, drawnM, held, fit.itemModel, m_handBone, m_set->restPose(), m_poseCheck.settings.arm, m_gripRolls);
        }
    }
    {
        const glm::mat4 bodyToWorldHere = m_models->transform(m_instance);
    if (m_twoHand.active() && m_held->model && !m_held->stowed) { // the tool against the body, every swing frame
            // After the tool is fitted to the drawn hands (itemFromHands): as it will be drawn.
            const glm::mat4 heldNow = m_held->posed ? *m_held->posed : m_held->world;
            const float d = toolInBody(pose, bodyToWorldHere, heldNow) * 1000.0f;
            // Each hand's palm against its grip on the handle (the lower hand's is the support grip): off by how much.
            if (m_held->equip.valid() && !m_held->item.grips.empty()) {
                const std::vector<glm::mat4> drawn = khy::poseToModel(m_rig, pose);
                // The top hand against its grip; the lower hand against the handle between the two grips (it may slide on it).
                const int top = m_holdSide == 0 ? 0 : 1;
                const glm::vec3 g0(heldNow * m_held->item.grips[0].frame[3]);
                const int sup = m_held->support;
                for (int i = 0; i < 2; ++i) {
                    const int b = m_handBone[i];
                    if (b < 0 || !m_held->equip.hand(i).valid()) continue;
                    const glm::vec3 palm(bodyToWorldHere * drawn[static_cast<size_t>(b)] * m_held->equip.hand(i).palm[3]);
                    float off = 0.0f;
                    // Both against the handle's line: the top hand slides along it in a swing (gripSlide, D-55) as the lower may.
                    if (sup >= 0 && sup < static_cast<int>(m_held->item.grips.size())) {
                        const glm::vec3 g1(heldNow * m_held->item.grips[static_cast<size_t>(sup)].frame[3]);
                        const glm::vec3 ab = g0 - g1;
                        const float t = glm::clamp(glm::dot(palm - g1, ab) / std::max(1e-6f, glm::dot(ab, ab)), -0.2f, 1.6f);
                        off = glm::length(palm - (g1 + ab * t));
                    } else continue;
                    static const bool gripLog = std::getenv("KHY_GRIP_LOG") != nullptr;
                    if (gripLog) {
                    const glm::vec3 boneNow(bodyToWorldHere * drawn[static_cast<size_t>(b)][3]);
                    const glm::vec3 boneWant(heldNow * m_held->equip.handFor(i, m_held->item, i == top ? 0 : std::max(0, sup), glm::mat4(1.0f))[3]);
                    const float planMiss = m_wanted.hand[i] ? glm::length(glm::vec3(drawn[static_cast<size_t>(b)][3]) - *m_wanted.hand[i]) * 1000.0f : -1.0f;
                    khy::log::get("Player")->info("grip {} t {:.3f} off {:.0f} mm fit turn {:.0f} deg plan miss {:.0f} mm hold {} bone-to-bone {:.0f} mm fitted {}", i == top ? "top" : "low", m_twoHand.t, off * 1000.0f, m_fitTurnDeg, planMiss,
                                                  m_windHold ? 1 : 0, glm::length(boneNow - boneWant) * 1000.0f, (m_wanted.hand[0] && m_wanted.hand[1]) ? 1 : 0);
                }
                    float& w = i == top ? m_swingClear.topOffMm : m_swingClear.lowOffMm;
                    w = std::max(w, off * 1000.0f);
                    m_swingClear.gripWorstMm = std::max(m_swingClear.gripWorstMm, off * 1000.0f);
                }
            }
            ++m_swingClear.frames;
            if (d > 5.0f) ++m_swingClear.inFrames;
            if (d > m_swingClear.worstMm) {
                m_swingClear.worstMm = d;
                m_swingClear.worstAt = m_twoHand.t;
            }
        }
    
    }
    poseOnHolds(pose, dt); // off the rock: the arms and legs let go of the holds
    if (m_statsOn || m_popLog) m_drawn = pose;
    // The centre of mass as drawn, for next frame's stair gait (it settles its feet round it and stops a step the body has
    // stopped under). G405 (BUILD g39 on 15ad44dee): it was only measured with KHY_ANIM_STATS=1, so the stats switch changed
    // the walk: without it the gait had no centre of mass, both feet stood on the steps for 35 frames while the body walked
    // down, and the hips sank 57 cm. Now every frame on the ground, as the stats run had it.
    if (loco.state() == State::Ground && m_ballBone[0] >= 0 && m_ballBone[1] >= 0 && m_crawl.state().weight <= 0.01f)
        m_ik.setCentreOfMass(bodyCentreOfMass(khy::poseToModel(m_rig, pose), m_models->transform(m_instance)));
    verifyFrame(loco, world, pose, dt);
    writeLocals(pose, *locals);
    placeHeld(pose);
}

khy::Climber::Settings PlayerBody::climberProportions(khy::Climber::Settings base) const {
    return m_set ? m_holdRig.proportions(m_rig, m_set->restPose(), base) : base;
}

void PlayerBody::setModel(khy::ModelModule::ModelId model) {
    if (!m_instance || !m_models) return;
    const khy::ModelModule::ModelId want = model ? model : m_model;
    if (want == (m_drawnModel ? m_drawnModel : m_model)) return;
    const glm::mat4 xf = m_models->transform(m_instance);
    const std::vector<glm::mat4>* had = m_models->boneLocals(m_instance);
    const std::vector<glm::mat4> locals = had ? *had : std::vector<glm::mat4>{};
    m_models->remove(m_instance);
    m_instance = m_models->spawn(want, xf);
    m_models->setVisible(m_instance, m_visible);
    if (std::vector<glm::mat4>* now = m_models->boneLocals(m_instance); now && now->size() == locals.size()) *now = locals;
    m_drawnModel = model;
    m_watch.watch("Player", *m_player, m_instance, m_set.get(), &m_rig);
    mapBodyBones(model);
}

void PlayerBody::mapBodyBones(khy::ModelModule::ModelId model) {
    m_bodyMap.clear();
    if (!model || !m_models || !m_set) return;
    const khy::ModelData* m = m_models->model(model);
    if (!m || !sameBones(*m)) return;
    const khy::Pose& restM = m_set->restPose();
    const khy::Pose restH = khy::AnimationSet(*m).restPose();
    const size_t n = m->bones.size();
    if (restM.size() < n || restH.size() < n) return;
    const glm::quat one(1.0f, 0.0f, 0.0f, 0.0f);
    std::vector<glm::quat> gM(n, one), gH(n, one);
    std::vector<char> done(n, 0);
    // rest turns in the model's space; a parent listed after its child is fine (depth-capped against a bad loop)
    std::function<void(size_t, int)> global = [&](size_t b, int depth) {
        if (done[b]) return;
        done[b] = 1;
        const int p = m->bones[b].parent;
        if (p >= 0 && static_cast<size_t>(p) < n && depth < 256) global(static_cast<size_t>(p), depth + 1);
        const bool hasParent = p >= 0 && static_cast<size_t>(p) < n;
        gM[b] = (hasParent ? gM[static_cast<size_t>(p)] : one) * restM[b].r;
        gH[b] = (hasParent ? gH[static_cast<size_t>(p)] : one) * restH[b].r;
    };
    for (size_t b = 0; b < n; ++b) global(b, 0);
    std::vector<BodyMapBone> map(n);
    bool differs = false;
    for (size_t b = 0; b < n; ++b) {
        const int p = m->bones[b].parent;
        BodyMapBone& f = map[b];
        f.self = glm::normalize(glm::inverse(gM[b]) * gH[b]);
        f.parentInv = p >= 0 && static_cast<size_t>(p) < n ? glm::normalize(glm::inverse(glm::inverse(gM[static_cast<size_t>(p)]) * gH[static_cast<size_t>(p)])) : one;
        f.restM = restM[b].t;
        f.restH = restH[b].t;
        const float lm = glm::length(restM[b].t), lh = glm::length(restH[b].t);
        f.k = lm > 1e-5f && lh > 1e-5f ? lh / lm : 1.0f;
        f.sRatio = restH[b].s / glm::max(restM[b].s, glm::vec3(1e-6f));
        if (std::abs(glm::dot(f.self, one)) < 0.9999f || std::abs(f.k - 1.0f) > 0.2f || glm::length(f.sRatio - glm::vec3(1.0f)) > 0.01f)
            differs = true; // (other proportions alone, the female mannequin's, keep the pose as it was: only axes or units)
    }
    if (differs) m_bodyMap = std::move(map);
    khy::log::get("Player")->info("body model {}: {} (G698)", model,
                                  differs ? "its rest is not the mannequin's: the pose goes through a rest map, bone by bone"
                                          : "the mannequin's rest, drawn as it is");
}

khy::Pose PlayerBody::bodyPose(const khy::Pose& pose) const {
    khy::Pose out = pose;
    for (size_t b = 0; b < out.size() && b < m_bodyMap.size(); ++b) {
        const BodyMapBone& f = m_bodyMap[b];
        out[b].r = glm::normalize(f.parentInv * pose[b].r * f.self);
        out[b].t = f.restH + (f.parentInv * (pose[b].t - f.restM)) * f.k;
        out[b].s = pose[b].s * f.sRatio;
    }
    return out;
}

void PlayerBody::writeLocals(const khy::Pose& pose, std::vector<glm::mat4>& locals) const {
    if (m_bodyMap.empty()) khy::poseToLocals(pose, locals);
    else khy::poseToLocals(bodyPose(pose), locals);
}

namespace {
// Mannequin_F.fbx in a "Universal Animation Library*" folder under any assets/animations (the [Source] pack keeps it in
// Female Mannequin/Unity/). Looked for once.
std::string findFemaleMannequin() {
    static std::string found;
    static bool looked = false;
    if (looked) return found;
    looked = true;
    const char* base = khy::runtimeBasePath();
    std::error_code ec;
    for (const std::string& root : khy::findAssetFolders("assets/animations", { "KHY_ANIMATIONS_DIR" }, base ? base : "")) {
        if (std::filesystem::exists(std::filesystem::path(root) / "Mannequin_F.fbx", ec)) return found = (std::filesystem::path(root) / "Mannequin_F.fbx").string();
        for (const auto& top : std::filesystem::directory_iterator(root, ec)) {
            if (!top.is_directory(ec) || top.path().filename().string().find("Universal Animation Library") == std::string::npos) continue;
            for (auto it = std::filesystem::recursive_directory_iterator(top.path(), ec); it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (it.depth() > 4) { it.disable_recursion_pending(); continue; }
                if (it->path().filename() == "Mannequin_F.fbx") return found = it->path().string();
            }
        }
    }
    return found;
}
} // namespace

bool PlayerBody::setBody(const std::string& kind, std::string* why) {
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        khy::log::get("Player")->warn("body '{}': {}", kind, w);
        return false;
    };
    if (!m_models || !m_instance) return fail("no animated body");
    if (kind.empty() || kind == "male") {
        setModel(0);
        return true;
    }
    if (kind != "female") return fail("bodies are male or female");
    if (!m_femaleModel) {
        const std::string file = findFemaleMannequin();
        if (file.empty()) return fail("Mannequin_F.fbx not found (the Universal Animation Library pack under assets/animations)");
        m_femaleModel = m_models->load(file);
        const khy::ModelData* f = m_femaleModel ? m_models->model(m_femaleModel) : nullptr;
        if (!f) return fail(file + " did not load");
        if (!sameBones(*f)) {
            m_femaleModel = 0;
            return fail(file + ": its bones are not the mannequin's in the same order");
        }
        khy::log::get("Player")->info("body: female from {}", file);
    }
    setModel(m_femaleModel);
    return true;
}

// the pose is written bone by bone in the mannequin's order: the same names in the same order, or it can't be drawn
bool PlayerBody::sameBones(const khy::ModelData& m) const {
    if (m.bones.size() != m_rig.bones.size()) return false;
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (m.bones[i].name != m_rig.bones[i].name) return false;
    return true;
}

bool PlayerBody::setBodyModel(khy::ModelModule::ModelId model, std::string* why) {
    auto fail = [&](const std::string& w) {
        if (why) *why = w;
        khy::log::get("Player")->warn("body model {}: {}", model, w);
        return false;
    };
    if (!m_models || !m_instance) return fail("no animated body");
    if (!model || model == m_model) {
        setModel(0);
        return true;
    }
    const khy::ModelData* m = m_models->model(model);
    if (!m) return fail("no such model");
    if (!sameBones(*m)) return fail("its bones are not the mannequin's in the same order");
    setModel(model);
    return true;
}

// climbHolds(): the clip (hanging, or crouched over the top) and the limbs on the holds; Locomotion is not asked.
void PlayerBody::updateOnHolds(const glm::vec3& feet, float dt) {
    if (!m_holdIn) return;
    const khy::HoldClimbInput& in = *m_holdIn;
    m_holdLast = in;
    m_lastFeet = feet;
    m_haveFeet = true;
    m_haveDrawnY = false; // back on foot the body starts from the capsule
    m_lastState = khy::Locomotion::State::Air;
    const float yaw = m_modelYaw - m_holdYaw;
    m_ik.turnTo(yaw, dt, false);
    m_models->setTransform(m_instance, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(yaw), glm::vec3(0, 1, 0)));
    khy::AnimPlayer& p = *m_player;
    if (!m_holdHang) {
        int c = p.findClip("Hang_Idle");
        if (c < 0) c = p.findClip("Idle_Loop");
        m_holdHang = c >= 0 ? p.clipState(c, "holds_hang") : nullptr;
        if (m_holdHang) m_holdHang->speed = 0.5f; // its breathing slowed
        int t = p.findClip("Crouch_Idle_Loop");
        if (t < 0) t = c;
        m_holdTop = t >= 0 ? p.clipState(t, "holds_top") : nullptr;
    }
    khy::AnimState* want = in.mantle > 0.45f ? m_holdTop : m_holdHang;
    if (want && p.layer(0).current() != want) {
        khy::AnimPlay how;
        how.fade = 0.15f;
        how.inertialize = false;
        p.play(*want, how);
    }
    p.update(dt);
    std::vector<glm::mat4>* locals = m_models->boneLocals(m_instance);
    if (!locals) return;
    khy::Pose pose = p.pose();
    poseOnHolds(pose, dt);
    if (m_statsOn || m_popLog) m_drawn = pose;
    writeLocals(pose, *locals);
}

void PlayerBody::poseOnHolds(khy::Pose& pose, float dt) {
    if (!m_holdRig.valid()) return;
    if (!m_holdIn && m_holdState.armWeight <= 0.01f && m_holdState.legWeight <= 0.01f) return;
    khy::HoldClimbInput in = m_holdIn ? *m_holdIn : m_holdLast;
    if (!m_holdIn) {
        in.climbing = false;
        in.ledgeHang = false;
    }
    khy::applyHoldClimb(m_rig, m_holdRig, m_holdState, pose, m_models->transform(m_instance), in, dt);
}

// A hand holding an edge grabs its corner: the palm on the top, the
// fingers over the edge pointing in, the wrist just outside the face so
// the forearm comes up past the corner, not through it. Its place along
// the edge is the clip's. It holds while hanging (unless the clip moves it
// on, as a shimmy's leading hand does), and in a climb while the mantle's
// track says it holds; a hand pushing on the top with its forearm above it
// may be further in. Otherwise only a hand deep in the block is moved out
// to its face.
void PlayerBody::gripEdge(int l, const glm::vec3& clipWrist, const std::vector<glm::mat4>& model, const glm::mat4& toWorld, const glm::vec3& out,
                          bool haveFace, bool hanging, const khy::WarpTrack* track, float clipTime, const khy::Locomotion& loco, bool behind,
                          bool onTop, float sink, const khy::RigidWorld::RayHit& face, const std::optional<glm::vec3>& elbow) {
    constexpr float kWristUp = 0.035f;  // the wrist above the top with the palm on it
    constexpr float kWristOut = 0.02f;  // outside the face
    constexpr float kLetGo = 0.12f;     // a clip hand this far from the edge is off it (reaching, moving on)
    constexpr float kMovingOn = 0.3f;   // m/s along the edge: the hand is moving to the next hold (m_handSpeed)
    constexpr float kReachUp = 0.25f;   // how high a hand moving on may lift off the top (task 121b)
    const auto side = static_cast<khy::CharacterIk::Side>(l);
    // The clip's wrist, plus what is left of a handoff (task 121c): where
    // the hand is drawn as a clip takes it from a layer.
    const glm::vec3 handoff = handoffOffset(l, model, toWorld);
    const glm::vec3 p = clipWrist + handoff;
    auto place = [&](const glm::vec3& to, const std::optional<glm::quat>& rot) {
        m_ik.hand(side, to, elbow ? std::optional<glm::vec3>(*elbow + (to - clipWrist)) : std::nullopt, rot);
    };
    // How far this hand is moving on to the next hold, 0..1, eased in and
    // out (task 121b; before, a yes/no that dropped the grip for a frame or
    // two on every shimmy step: the arm flicked and the fingers went into
    // the corner).
    const bool fixes = m_weight.fixes;
    {
        const float lead = m_handSpeed[l] - std::max(m_handSpeed[1 - l] + 0.2f, kMovingOn);
        const float want = fixes ? std::clamp(lead / 0.3f + 0.5f, 0.0f, 1.0f) : (lead > 0.0f ? 1.0f : 0.0f);
        m_moveW[l] = fixes ? m_moveW[l] + (want - m_moveW[l]) * (1.0f - std::exp(-12.0f * m_dt)) : want;
    }
    const khy::Locomotion::Obstacle& o = loco.lastObstacle();
    // A mantle's hand that has touched the top stays on it through the push (Kees, the climb film: the hands pushed on thin air
    // once the clip's contact window ended and the clip's wrist rose with the body): until the arm is stretched, below.
    bool mantleHold = false;
    if (!(loco.mantling() && !hanging && !loco.vaultWarping())) m_mantleLatch[l] = false;
    else {
        // (Only a touch on the top itself: a hand on the face under the ledge, early in the pull, is no support on the top.)
        if (track && track->contactAt(static_cast<uint8_t>(l), clipTime) && haveFace && clipWrist.y > o.target.y - 0.08f) m_mantleLatch[l] = true;
        // The other hand too: one the clip brings up to the top without a contact window (it swings by) is a support as well; it goes down
        // onto the top while the body is still under it (Kees: both hands on the surface, never pushing on the air).
        if (!m_mantleLatch[l] && haveFace && m_upperArm[l] >= 0 && m_mantleLatch[1 - l]) {
            const float hy = clipWrist.y - o.target.y;
            const float shoulderY = glm::vec3(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]).y - o.target.y;
            if (hy > -0.08f && hy < 0.13f && shoulderY < 0.5f && glm::dot(clipWrist - o.face, -out) > -0.08f) m_mantleLatch[l] = true;
        }
        // Done with the top once the arm is stretched or the shoulder has gone on over the hand.
        if (m_mantleLatch[l] && m_upperArm[l] >= 0 && m_armLength[l] > 0.0f) {
            const glm::vec3 shoulder(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]);
            if (glm::length(clipWrist - shoulder) > 0.97f * m_armLength[l]) m_mantleLatch[l] = false;
        }
        mantleHold = m_mantleLatch[l];
    }
    float topY = 0.0f;
    glm::vec3 corner(0.0f);
    bool holds = false;
    if (haveFace) {
        const glm::vec3 along(-out.z, 0.0f, out.x);
        if (hanging) {
            corner = loco.hangEdge();
            topY = corner.y;
            holds = true;
        } else if (track && (mantleHold || track->contactAt(static_cast<uint8_t>(loco.vaultWarping() && m_vaultMirror && m_vaultNow == m_vaultMirror ? (l ^ 1) : l), clipTime))) {
            corner = o.face;
            topY = loco.mantling() ? o.target.y : (loco.vaultWarping() && m_obstacleTopOk ? m_obstacleTop : o.face.y);
            holds = true;
        }
        corner = glm::vec3(corner.x, topY, corner.z) + along * glm::dot(p - corner, along);
    }
    // In from the face (+) or out of it (-), and up from the top.
    const glm::vec3 in = -out;
    const float depth = holds ? glm::dot(p - corner, in) : 0.0f;
    // The same for the middle finger's tip (the clip's), which reaches further.
    float tipDepth = depth;
    if (holds && m_fingerTip[l] >= 0 && static_cast<size_t>(m_fingerTip[l]) < model.size())
        tipDepth = glm::dot(glm::vec3(toWorld * model[static_cast<size_t>(m_fingerTip[l])][3]) - corner, in);
    const float height = holds ? p.y - topY : 0.0f;
    // A hand moving along the edge (in the world) is on its way to the
    // next hold, as a shimmy's leading hand is: it goes with the clip.
    // (Faster than the other hand too: when the body slides a little
    // differently from the clip, both drift and both still hold.)
    // With the fixes (task 121b) a hand moving on still keeps out of the
    // block: it slides along the edge with the clip and may lift off the
    // top as the clip lifts it, but never sinks into the corner.
    const bool moving = !fixes && m_moveW[l] > 0.5f;
    const float lift = kLetGo + kWristUp + (fixes ? (kReachUp - kLetGo) * m_moveW[l] : 0.0f);
    const float away = kLetGo + kWristOut + (fixes ? (kReachUp - kLetGo) * m_moveW[l] : 0.0f);
    // Hanging with the fixes, a hand that holds keeps holding for the rest
    // of the hang (moving on as above): letting go for a frame when the clip
    // reaches far out flicked the arm (task 121b).
    // A hold starts once the clip's hand is about at the top (a catch's
    // arm swinging up is left to the clip until then: taken over half way,
    // the elbow turned 40-50 degrees in a frame).
    const float lowest = fixes && hanging && !m_gripHave[l] ? -0.06f : -kLetGo - 0.1f;
    const bool near = height < lift && height > lowest && depth > -away;
    // (a vault's planted hand stays on the fence while its window lasts: the clip lifts it, the body is still going over)
    const bool vaultHold = holds && loco.vaultWarping() && m_obstacleTopOk && height > lowest;
    if (holds && !moving && (near || vaultHold || (mantleHold && height > lowest) || (fixes && hanging && m_gripHave[l]))) {
        // The hand's turn. Hanging (the forearm comes up to the edge) it
        // hooks over the corner halfway between the forearm and flat: the
        // fingers over the top, the palm facing down into the corner, the
        // wrist hardly bent. Pushing on the top (the forearm comes down to
        // it) the palm lies flat, fingers in.
        glm::vec3 fingers = in;
        const int eb = m_elbow[l];
        glm::vec3 e(0.0f);
        const bool haveElbow = eb >= 0 && static_cast<size_t>(eb) < model.size();
        if (haveElbow) {
            e = glm::vec3(toWorld * model[static_cast<size_t>(eb)][3]);
            const glm::vec3 forearm = p - e;
            if (glm::length(forearm) > 1e-4f && forearm.y > 0.0f) fingers = glm::normalize(glm::normalize(forearm) + in);
        }
        const float tilt = std::max(0.0f, fingers.y); // 0 flat, ~0.7 hooked
        // How far in: at the corner (further out and lower the more the
        // hand hooks, so the knuckles are over the edge), unless the
        // forearm is over the top.
        float d = -kWristOut - 0.04f * tilt;
        // (A vault's fence is as deep as it is: the hand stays on its top, not on the air past its back, while the body goes over.)
        const float deepest = loco.vaultWarping() ? std::max(0.0f, std::min(0.3f, o.depth - 0.03f)) : 0.3f;
        if (!hanging && haveElbow && e.y > topY + 0.05f && glm::dot(e - corner, in) > -0.05f) d = std::clamp(depth, -kWristOut, deepest);
        else if (loco.vaultWarping()) d = std::clamp(depth, -kWristOut, deepest);
        // (The fingers' skin lies on the top: hooked, the wrist sits 1 cm
        // higher than it did before task 121, where the fingertips sank 1.2 cm in.)
        // (Task 121b: 0.03, 5 mm higher again: the fingertips of a shimmying
        // hand rested 1.1-1.3 cm in.)
        const float hookDown = fixes ? 0.03f : 0.05f;
        glm::vec3 to = corner + in * d + glm::vec3(0.0f, kWristUp - hookDown * tilt, 0.0f);
        std::optional<glm::quat> turn = handTurn(l, model, toWorld, fingers, glm::vec3(0.0f, -1.0f, 0.0f));
        if (fixes) {
            // Task 121c: hanging, the knuckles go onto the lip (the wrist
            // out and below it as the hand's turn puts it), so the fingers
            // can lie on the top; before, the wrist sat on the top and the
            // turned-up palm held the knuckles 9 cm over it.
            // (With the turn the arm IK drew last frame, once there is one.)
            const std::optional<glm::vec3> knuckle = hanging && turn ? knuckleOffset(l, *turn) : std::nullopt;
            glm::vec3 clipHand = p; // the clip's wrist, moved with the hold (below)
            if (knuckle) {
                const glm::vec3 lip = knuckleOnLip(l, corner, in) - *knuckle;
                clipHand += lip - to;
                to = lip;
            }
            // Moving on: up off the top and out from the face as far as the
            // clip takes the hand, not in.
            const float w = loco.vaultWarping() ? 0.0f : m_moveW[l]; // (a vault's hand stays down on the fence: no moving on)
            // (Task 121c: as far as the clip lifts it from its hold, measured
            // from where the hold is now; from the old wrist place it lifted
            // the hand 7 cm too high and dropped the fingers into the top.)
            to.y += w * std::max(0.0f, clipHand.y - to.y);
            to += in * (w * std::min(0.0f, glm::dot(clipHand - to, in)));
            // (Task 121c: a hand out over the face, moving on or coming back,
            // stays high enough for its fingers to come down onto the top
            // over the lip instead of sweeping into the face: up to a hand
            // and fingers' drop, 7 cm, once its knuckles are 3 cm out.)
            if (knuckle && m_gripHave[l]) {
                const float outBy = glm::dot(m_gripPos[l] + *knuckle - corner, -in) - kKnuckleIn;
                to.y += kFingerClear * std::clamp(outBy / 0.03f, 0.0f, 1.0f);
            }
            // The hold's target eases (a few frames), so a change of turn
            // or place between frames doesn't flick the arm.
            // A new hold starts from the clip's wrist, out of the face if
            // it is in it (a catch's hand coming up to the edge eases onto
            // it instead of jumping there).
            // Slower for the first 0.2 s of a hold: the hand comes onto the edge, it doesn't jump there.
            if (!m_gripHave[l]) m_gripAge[l] = 0.0f;
            m_gripAge[l] += m_dt;
            const float follow = m_gripAge[l] < 0.2f ? glm::mix(kGripCatch, kGripFollow, m_gripAge[l] / 0.2f) : kGripFollow;
            const float k = 1.0f - std::exp(-follow * m_dt);
            if (!m_gripHave[l]) m_gripPos[l] = height < 0.0f && depth > -kWristOut ? p - in * (depth + kWristOut + 0.02f) : p;
            m_gripPos[l] = glm::mix(m_gripPos[l], to, k);
            // Still under the top (coming up to it), the fingers point up
            // the face, not into it; over the top they hook.
            const float under = std::clamp((corner.y - (m_gripPos[l].y + (knuckle ? knuckle->y : 0.0f))) / 0.05f, 0.0f, 1.0f);
            if (turn && under > 0.0f)
                if (const std::optional<glm::quat> wall = handTurn(l, model, toWorld, glm::vec3(0.0f, 1.0f, 0.0f), in)) turn = glm::slerp(*turn, *wall, under);
            if (turn) {
                // A new hold turns from where the clip has the hand.
                if (!m_gripHave[l] || !m_gripRotHave[l]) {
                    glm::mat3 r = glm::mat3(toWorld) * glm::mat3(model[static_cast<size_t>(m_limb[l])]);
                    for (int c = 0; c < 3; ++c) r[c] = glm::normalize(r[c]);
                    m_gripRot[l] = glm::normalize(glm::quat_cast(r));
                }
                m_gripRot[l] = glm::slerp(m_gripRot[l], *turn, k);
            }
            m_gripRotHave[l] = turn.has_value();
            m_gripHave[l] = true;
            // The smoothing never lags it into the block: up onto the top's skin at least.
            to = m_gripPos[l];
            if (glm::dot(to - corner, in) > -kWristOut) to.y = std::max(to.y, corner.y + kWristUp - hookDown * tilt);
            if (turn) turn = m_gripRot[l];
        }
        // A mantle's push after the clip's contact window: the hand goes where the clip has it along the top, but never off the surface
        // (down onto it, the palm's wrist above it) while the arm is not stretched; the hand's place along the edge and in is the clip's.
        if (mantleHold && !(track && track->contactAt(static_cast<uint8_t>(l), clipTime))) {
            glm::vec3 proj = p;
            // (The hand keeps up with the shoulder along the top, no further than 15 cm behind it: planted at the lip the arm was pulled
            // back past the shoulder's range as the body went over, upperarm 65 degrees past 110.)
            float wantIn = glm::dot(p - corner, in);
            if (m_upperArm[l] >= 0) wantIn = std::max(wantIn, glm::dot(glm::vec3(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]) - corner, in) - 0.15f);
            const float dIn = std::clamp(wantIn, -kWristOut, loco.mantling() ? std::max(0.0f, std::min(0.4f, o.depth - 0.03f)) : 0.3f);
            proj += in * (dIn - glm::dot(p - corner, in));
            proj.y = topY + kWristUp;
            // Eased off the surface as the clip's hand goes up (6 -> 31 cm over the top): no snap when it lets go.
            // Let go as the shoulder comes up over the top (60 -> 90% of the arm's length over it): the push is done, the hand returns to the clip.
            float x = 0.0f;
            if (m_upperArm[l] >= 0 && m_armLength[l] > 0.0f) {
                const float over = glm::vec3(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]).y - topY;
                x = std::clamp((over - 0.6f * m_armLength[l]) / (0.3f * m_armLength[l]), 0.0f, 1.0f);
                if (x >= 1.0f) m_mantleLatch[l] = false;
            }
            to = glm::mix(proj, p, x * x * (3.0f - 2.0f * x));
            m_gripPos[l] = to;
        }
        // A vault's planted hand lets go as the body goes over it: the arm cannot stay on the fence once it is stretched, so the target
        // eases back to the clip's own wrist between 80 and 97% of the arm's length (a hand held past that was dragged along the top, task 46b).
        if ((loco.vaultWarping() || mantleHold) && m_upperArm[l] >= 0 && m_armLength[l] > 0.0f) {
            const glm::vec3 shoulder(toWorld * model[static_cast<size_t>(m_upperArm[l])][3]);
            const float frac = glm::length(to - shoulder) / m_armLength[l];
            const float x = std::clamp((frac - 0.80f) / 0.17f, 0.0f, 1.0f);
            to = glm::mix(to, p, x * x * (3.0f - 2.0f * x));
            // A mantle's hand that has pushed up to a stretched arm is done with the top (it does not take hold again as the arm hangs).
            if (mantleHold && glm::length(to - shoulder) > 0.97f * m_armLength[l]) m_mantleLatch[l] = false;
        }
        place(to, turn);
        // Task 121c: the fingers go onto this corner after the arm IK (all
        // of them while it holds, letting go as the hand moves on).
        noteEdge(l, corner, out, fixes ? 1.0f - m_moveW[l] : 1.0f);
        return;
    } else if (m_weight.fixes && holds && hanging && height < 0.0f && std::max(depth, tipDepth) > -kWristOut) {
        // Hanging, a hand under the top with its wrist or fingers in the
        // face (a catch's reaching hand comes up through it): out to the
        // face at once, the palm on it and the fingers up the wall, so the
        // fingers don't stick into it either (task 121).
        // Task 121b: only out, keeping the clip's turn (turning the fingers
        // up the wall at once flicked the hand 60-70 degrees in a frame);
        // the clips are lined up out of the wall now, so it is a few cm.
        if (fixes) place(p - in * (std::max(depth, tipDepth) + kWristOut + 0.01f), std::nullopt);
        else place(p - in * depth - in * (0.04f + std::max(0.0f, tipDepth - depth)), handTurn(l, model, toWorld, glm::vec3(0.0f, 1.0f, 0.0f), in));
        m_ik.handNow(side);
    } else if (behind && (!onTop || sink >= 0.35f)) {
        place(face.point + face.normal * 0.04f, std::nullopt); // deep in the block: out to its face
    } else if (glm::length(handoff) > 0.0f) {
        place(p, std::nullopt); // task 121c: from where a layer had it to the clip's
    }
    m_gripHave[l] = false; // not holding this frame: the next hold starts where it is
}

// The clip's hand turned so its fingers (wrist to middle knuckle) point
// along `fingers` and its palm faces `palm` (square to the fingers);
// nothing when the fingers aren't there.
std::optional<glm::quat> PlayerBody::handTurn(int l, const std::vector<glm::mat4>& model, const glm::mat4& toWorld, const glm::vec3& fingers,
                                              const glm::vec3& palmToward) const {
    const int b = m_limb[l], mid = m_finger[l][0], idx = m_finger[l][1], pky = m_finger[l][2];
    if (b < 0 || mid < 0 || idx < 0 || pky < 0) return std::nullopt;
    auto at = [&](int bone) { return glm::vec3(toWorld * model[static_cast<size_t>(bone)][3]); };
    const glm::vec3 f = at(mid) - at(b), s = at(idx) - at(pky);
    if (glm::length(f) < 1e-4f || glm::length(s) < 1e-4f) return std::nullopt;
    // Palm normal: for a left hand, fingers x index-side points out of the palm.
    const glm::vec3 n = glm::cross(glm::normalize(f), glm::normalize(s)) * (l == 0 ? 1.0f : -1.0f);
    auto basis = [](glm::vec3 x, glm::vec3 y) {
        x = glm::normalize(x);
        y = glm::normalize(y - x * glm::dot(x, y));
        return glm::mat3(x, y, glm::cross(x, y));
    };
    const glm::vec3 palm = palmToward - fingers * glm::dot(palmToward, fingers); // square to the fingers
    if (glm::length(n) < 1e-4f || glm::length(palm) < 1e-4f) return std::nullopt;
    const glm::mat3 now = basis(f, n), want = basis(fingers, palm);
    glm::mat3 r(toWorld * model[static_cast<size_t>(b)]);
    for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
    return glm::normalize(glm::quat_cast(want * glm::transpose(now)) * glm::quat_cast(r));
}

// The clips are made against their own ledge; the world's is wherever it
// is. A foot that ends up in the top (a little below it) goes up onto it,
// one deep in the block out to its face. Hands that hold grab the corner
// (gripEdge). Everything else stays the clip's.
void PlayerBody::contactIk(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose) {
    if (m_limb[0] == -2) {
        const char* names[4] = { "hand_l", "hand_r", "foot_l", "foot_r" };
        float ankle = 1e9f;
        for (int l = 0; l < 4; ++l) {
            m_limb[l] = boneNamed(m_rig, names[l]);
            if (l < 2) {
                m_elbow[l] = boneNamed(m_rig, l == 0 ? "lowerarm_l" : "lowerarm_r");
                m_upperArm[l] = boneNamed(m_rig, l == 0 ? "upperarm_l" : "upperarm_r");
                m_finger[l][0] = boneNamed(m_rig, l == 0 ? "middle_01_l" : "middle_01_r");
                m_finger[l][1] = boneNamed(m_rig, l == 0 ? "index_01_l" : "index_01_r");
                m_finger[l][2] = boneNamed(m_rig, l == 0 ? "pinky_01_l" : "pinky_01_r");
                m_fingerTip[l] = boneNamed(m_rig, l == 0 ? "middle_03_l" : "middle_03_r");
            }
            if (l < 2 || m_limb[l] < 0) continue;
            glm::mat4 m(1.0f);
            std::vector<int> chain;
            for (int i = m_limb[l]; i >= 0; i = m_rig.bones[static_cast<size_t>(i)].parent) chain.push_back(i);
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) m = m * m_rig.bones[static_cast<size_t>(*it)].localRest;
            ankle = std::min(ankle, m[3].y);
        }
        if (ankle > 0.0f && ankle < 0.3f) m_ankleRest = ankle;
    }
    const std::vector<glm::mat4> model = khy::poseToModel(m_rig, pose);
    const glm::mat4 toWorld = m_models->transform(m_instance);
    glm::vec3 out = loco.lastObstacle().normal; // toward the character
    out.y = 0.0f;
    const bool haveFace = glm::length(out) > 0.5f;
    if (haveFace) out = glm::normalize(out);
    const khy::WarpTrack* track = nullptr;
    float clipTime = 0.0f;
    if (loco.state() == khy::Locomotion::State::Climb && loco.mantling() && loco.mantle().warping()) {
        track = &loco.mantle().asset().warp;
        clipTime = loco.mantle().clipTime();
    } else if (loco.vaultWarping() && haveFace) {
        // A vault (task 46b): the planted hand is pinned on the fence top from where it lands to where the body is half way down.
        track = loco.vaultWarp().track();
        clipTime = loco.vaultClipTime();
    }
    // The top of what the move goes over (the vault's fence): a ray down a little inside its face.
    m_obstacleTopOk = false;
    if (haveFace && loco.vaultWarping()) {
        const khy::RigidWorld::RayHit top = world.raycast(loco.lastObstacle().face - out * 0.05f + glm::vec3(0.0f, 4.0f, 0.0f), glm::vec3(0, -1, 0), 5.0f);
        if (top.hit && top.normal.y > 0.5f) {
            m_obstacleTop = top.point.y;
            m_obstacleTopOk = true;
        }
    }
    constexpr float kWrist = 0.03f; // a resting wrist above what the hand is on
    // The clip wrists' speed along the edge (world), for gripEdge.
    for (int h = 0; h < 2; ++h) {
        const int b = m_limb[h];
        m_handSpeed[h] = 0.0f;
        if (b < 0 || static_cast<size_t>(b) >= model.size()) continue;
        const glm::vec3 p(toWorld * model[static_cast<size_t>(b)][3]);
        if (m_prevHandOk[h] && m_dt > 1e-4f && haveFace) m_handSpeed[h] = std::abs(glm::dot(p - m_prevHand[h], glm::vec3(-out.z, 0.0f, out.x))) / m_dt;
        m_prevHand[h] = p;
        m_prevHandOk[h] = true;
    }
    constexpr float kShallow = 0.35f; // deeper than this in: out to the face, not up onto the top
    const bool hanging = loco.state() == khy::Locomotion::State::Hang;
    for (int l = 0; l < 4; ++l) {
        const int b = m_limb[l];
        if (b < 0 || static_cast<size_t>(b) >= model.size()) continue;
        const bool hand = l < 2;
        const auto side = static_cast<khy::CharacterIk::Side>(l % 2);
        const glm::vec3 p(toWorld * model[static_cast<size_t>(b)][3]);
        const float above = hand ? kWrist : m_ankleRest; // the bone above what it rests on
        // A hand moves with its elbow where the clip has it (no hint lets
        // the solver turn the arm out).
        const int elbowBone = hand ? m_elbow[l] : -1;
        const std::optional<glm::vec3> elbow =
            elbowBone >= 0 && static_cast<size_t>(elbowBone) < model.size() ? std::optional<glm::vec3>(glm::vec3(toWorld * model[static_cast<size_t>(elbowBone)][3])) : std::nullopt;
        // What is under it (a ray that starts inside the block sees nothing:
        // then it is deep in).
        const khy::RigidWorld::RayHit down = world.raycast(p + glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0, -1, 0), 0.45f + 0.6f);
        const bool onTop = down.hit && down.normal.y > 0.5f;
        const float sink = onTop ? down.point.y - (p.y - above) : 0.0f; // > 0: in it
        // Behind the face of what it climbs?
        khy::RigidWorld::RayHit face;
        if (haveFace) face = world.raycast(p + out * 0.6f, -out, 0.6f);
        const bool behind = face.hit && face.distance < 0.6f && std::abs(face.normal.y) < 0.5f;
        if (hand) {
            gripEdge(l, p, model, toWorld, out, haveFace, hanging, track, clipTime, loco, behind, onTop, sink, face, elbow);
            continue;
        }
        if (onTop && sink > 0.0f && sink < kShallow) {
            m_ik.foot(side, glm::vec3(p.x, down.point.y, p.z), down.normal);
        } else if (behind && (!onTop || sink >= kShallow)) {
            m_ik.foot(side, face.point, face.normal);
        }
    }
}

} // namespace starter
