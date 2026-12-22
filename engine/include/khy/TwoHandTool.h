#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

// A long tool held in two hands (a sledgehammer), carried and swung (games/kreative_destruction/docs/DECISIONS.md D-43, D-46; shared with every game since 2026-11-25).
//
// Kees 2026-11-23: hold it with both hands, "at the base and a little bit higher"; "you swing from
// the hips, the first thing that moves when you hit with force is your hips"; "you always swing toward
// where you're looking": the blunt face meets the point the crosshair is on, facing it.
//
// So the tool is posed and the arms follow with IK. A pose (Key) is in the body's own space (x right,
// y up, z forward, metres from the feet): where the upper hand's grip is, which way the handle points
// (grip toward the head) and which way the striking face looks.
//
// The swing is aimed: start() gets the target point and the way the face must look there (into the
// surface). The contact pose follows from that: the head on the target, the face into it, the handle
// across it pointing to the top hand's side and up (D-51, Kees 18:46/18:49: you swing from the side of the
// hand that is on top, the most comfortable one, with the hips wound up as far as they go; the right hand
// on top: the head comes round from behind the right shoulder, the right side of the body, to the target
// in front, the hands to its left), the hands on the handle's other end. Wind-up and follow-through are
// that same pose turned about one axis (the handle x the face) through the chest: back 105 degrees (the
// head behind the top hand's shoulder, raised) and on 65 degrees past. Turning it rigidly keeps the face leading the head the whole way round (the face is
// always the way the head moves), and the head's path is one smooth arc, never a straight cut through
// the body. The hands go round only as far as the shoulders turn (D-51): the wrists and the handle do the rest.
//
// The body turns with it, hips first: twist(lead) is how far the shoulders are turned at t + lead,
// so the pelvis can be posed a few hundredths of a second ahead of the chest (the proximal-to-distal
// sequence: pelvis peaks before the trunk, about 33 ms in elite pitching, Leenen et al. 2022).
struct TwoHandSwing {
    // One key pose of a swing: where the hands, chest and hips are at that moment.
    struct Key {
        glm::vec3 grip;   // the upper hand's grip, body space
        glm::vec3 handle; // grip -> head, unit
        glm::vec3 face;   // the way the striking face looks, unit, across the handle
        float twist;      // degrees the shoulders turn, + right
    };
    // D-51 (the first-person frames, Kees 2026-11-24: the handle held upright in front of the chest filled
    // the view): carried on the top hand's shoulder, the hands in front of the chest and the head up behind
    // the shoulder at about shoulder height, the handle resting over it, clear of the face and out of a first-person view; also a short way
    // into the wind-up, which is over that shoulder too.
    Key carry{ { 0.14f, 1.3f, 0.33f }, glm::normalize(glm::vec3(0.36f, 0.5f, -0.79f)), glm::normalize(glm::vec3(0.0f, 0.9f, 0.45f)), 0.0f };
    // Where the top hand goes, in the chest's own frame (x right, about the spine; turned with the shoulders):
    // wound up close in front of the top hand's shoulder (a batter's hands at the back shoulder), followed
    // through low in front of the other side. Mirrored for a left hand on top.
    glm::vec3 windupGrip{ 0.1f, 1.4f, 0.28f };
    glm::vec3 followGrip{ -0.1f, 1.18f, 0.33f };
    float stanceReach = 0.46f;  // m the hands are in front of the feet at the hit (the stance steps so); arms reaching out, not folded, short of full reach (B11)
    // Which hand is on top (nearer the head): +1 right, -1 left (D-51). The whole swing mirrors.
    float side = 1.0f;
    // B9: the carry as designed; `carry` is it lifted toward upright by carryLift (a wall in the head's way).
    Key carryRest = carry;
    float carryLift = 0.0f;
    // 0 = the shoulder carry, 1 = the handle upright over the hands (the head above them, clear of a wall
    // behind or beside you).
    // `away`: body space, flat, the way out of the wall (its normal): the upright handle also leans that way.
    glm::vec3 carryAway{0.0f};
    // How high the tool is carried while walking (0 low, 1 high), and which way is away.
    void setCarryLift(float k, glm::vec3 away = glm::vec3(NAN)) {
        carryLift = glm::clamp(k, 0.0f, 1.0f);
        if (std::isfinite(away.x)) carryAway = away;
        carry = carryRest;
        if (carryLift <= 0.0f) return;
        const glm::vec3 lifted = glm::normalize(glm::vec3(0.0f, 1.0f, 0.05f) + carryAway * 0.55f);
        carry.handle = glm::normalize(glm::mix(carryRest.handle, lifted, carryLift));
        // Upright, the lower hand sits further down the handle: the hands come up and in a little so it stays in reach.
        carry.grip = carryRest.grip + glm::vec3(0.0f, 0.07f, -0.05f) * carryLift;
        const glm::vec3 f = carryRest.face - carry.handle * glm::dot(carryRest.face, carry.handle);
        carry.face = glm::dot(f, f) > 1e-6f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, 1.0f);
    }
    // Kees 2026-11-25 (reference pictures): how it is held depends on what the body does. Standing: upright
    // by the shoulder (holdLow: low across the hips); walking: diagonal across the body, the lower
    // hand at the other hip and the head up by the top hand's shoulder; running: diagonal and high, the head
    // up in front of the shoulder; holdShoulder (the D-51 shoulder rest) is for first person, where the
    // others fill the view. Top hand on the right; setSide mirrors them.
    static Key held(glm::vec3 grip, glm::vec3 handle) {
        handle = glm::normalize(handle);
        glm::vec3 f = glm::vec3(0.0f, 0.0f, 1.0f) - handle * handle.z;
        if (glm::dot(f, f) < 1e-4f) f = glm::vec3(0.0f, 1.0f, 0.0f) - handle * handle.y;
        return { grip, handle, glm::normalize(f), 0.0f };
    }
    // Standing: upright by the top hand's shoulder, the same as walking (Kees 2026-11-25 19:44, choosing from
    // pictures: "the shoulder alternative is an actual realistic hold"; a cross-body diagonal with the head low
    // "looks terrible ... you are breaking the character's wrist"). holdLow is the earlier standing hold (low
    // across the hips, the head out to the side), which he also called fine: a game may set holdIdle = holdLow.
    Key holdLow = held({ 0.16f, 1.0f, 0.34f }, { 0.95f, -0.1f, 0.2f });
    Key holdIdle = held({ 0.10f, 1.16f, 0.32f }, { 0.45f, 0.82f, 0.10f }); // 6 cm in from the walk's: at 0.16 the left hand needed the arm straight (11 swing scenarios: 123 bad pose frames at 0.16, 144 at 0.13, 87 at 0.10)
    Key holdWalk = held({ 0.10f, 1.20f, 0.32f }, { 0.45f, 0.82f, 0.10f }); // B26: as holdIdle, 4 cm higher (B23: at 1.16 the left arm walked at full reach, so each step's shoulder bob pulled the hand: 234 m/s^2 walking up to a swing; holdIdle stays at 1.16, as 1.20 there put the left elbow behind the body in the overhead at waist height)
    Key holdRun = held({ 0.05f, 1.24f, 0.48f }, { 0.42f, 0.80f, 0.30f });
    Key holdShoulder = carry;
    float holdNow = 0.0f; // 0 standing, 1 walking, 2 running (eased by the body)
    bool holdFirstPerson = false;
    // Sets the carry from how fast the body moves (0 standing .. 1 walking .. 2 running) and the view.
    void setHold(float pace, bool firstPerson) {
        holdNow = glm::clamp(pace, 0.0f, 2.0f);
        holdFirstPerson = firstPerson;
        Key k = holdShoulder;
        if (!firstPerson) k = holdNow <= 1.0f ? mix(holdIdle, holdWalk, smooth(holdNow)) : mix(holdWalk, holdRun, smooth(holdNow - 1.0f));
        if (side < 0.0f) { k.grip.x = -k.grip.x; k.handle.x = -k.handle.x; k.face.x = -k.face.x; }
        carryRest = k;
        setCarryLift(carryLift);
    }
    // Which side the swing comes from (-1 left, +1 right).
    void setSide(float s) {
        s = s < 0.0f ? -1.0f : 1.0f;
        if (s == side) return;
        side = s;
        carryRest.grip.x = -carryRest.grip.x;
        carryRest.handle.x = -carryRest.handle.x;
        setCarryLift(carryLift);
        windupGrip.x = -windupGrip.x;
        followGrip.x = -followGrip.x;
    }

    // Kees 2026-11-25 (reference pictures): the main swing is HORIZONTAL: upright, a wide stance, the back
    // only a little forward, the hands wound up at the top hand's shoulder and the head coming round level;
    // a low target is reached by bending the knees more than the back. The OVERHEAD swing (alt fire) takes
    // the head up over the head and down onto the target, the back bowing forward at the hit.
    enum class Style { Side, Overhead };
    // The key poses of one swing style (side or overhead).
    struct StyleKeys {
        float windupDegrees, followDegrees, windupTilt, windupTwist, followTwist;
        glm::vec3 windupGrip, followGrip; // top hand on the right; mirrored for the left
        float lowBowMin, lowBowMax, lowDropMax; // degrees bowed at the hit at least / for a low target, m the knees drop
        float handleLean; // Overhead: radians the handle points up from level at the hit (toward the target)
        float stanceReach; // m the hands are in front of the feet at the hit
        float bowFrom;     // the bow comes in from this share of the way to the hit (0: over the whole wind-up)
    };
    StyleKeys sideKeys{ 105.0f, 65.0f, 0.5f, 55.0f, -45.0f, { 0.12f, 1.38f, 0.27f }, { -0.1f, 1.18f, 0.38f }, 0.0f, 45.0f, 0.28f, 0.0f, 0.46f, 0.0f }; // upright at chest height (no bow above lowFrom); a low wall still bows the body (M3k: 15 degrees left waist and knee hits out of reach)
    StyleKeys overheadKeys{ 110.0f, 30.0f, 0.0f, 5.0f, 0.0f, { 0.05f, 1.80f, 0.30f }, { 0.0f, 0.75f, 0.42f }, 18.0f, 70.0f, 0.14f, 0.35f, 0.62f, 0.82f }; // wind-up hands at 1.80 m and 0.30 ahead (at 0.24 the elbow swung out past its limit when the swing followed another one; at 1.92 the right upper arm went 12 degrees past its 110 and the forearm jumped ~200 m/s^2 at the top); knees drop 0.14 m at most (b67 film, R11 wall check: at 0.40 the hips went so low the left knee could bend no further and the ankle went 9-23 cm under the floor; 0.14 keeps both feet on it and still reaches the ground)
    Style style = Style::Side;
    float lowBowMin = 0.0f, handleLean = 0.0f;
    // Overhead onto the ground: radians the handle points down at the hit. Kees's pictures had about 40 degrees with the top
    // hand slid down the handle; with the hands fixed on their grips (R11, 2026-11-26) the lower hand then ended at the
    // shoulder (cloud scenario 11: 5 cm off its grip, in the head), so the handle comes in flatter and the back bows more.
    float groundDip = 0.5f;
    // Side or overhead swing.
    void setStyle(Style st) {
        style = st;
        const StyleKeys& k = st == Style::Overhead ? overheadKeys : sideKeys;
        windupDegrees = k.windupDegrees;
        followDegrees = k.followDegrees;
        windupTilt = k.windupTilt;
        windupTwist = k.windupTwist;
        followTwist = k.followTwist;
        windupGrip = k.windupGrip;
        followGrip = k.followGrip;
        windupGrip.x *= side;
        followGrip.x *= side;
        lowBowMin = k.lowBowMin;
        lowBowMax = k.lowBowMax;
        lowDropMax = k.lowDropMax;
        handleLean = k.handleLean;
        stanceReach = k.stanceReach;
        bowFrom = k.bowFrom;
    }
    float bowFrom = 0.0f;
    float windupDegrees = 105.0f;  // contact -> wound up, about the swing axis
    float followDegrees = 65.0f;   // contact -> followed through (a swing through the air)
    // D-51: an aimed swing at something solid stops there: the head does not go on through the wall (the pose check
    // and the PC frames had it 65 degrees past the surface), it bounces back this far and returns to the carry.
    bool solid = false;
    float recoilDegrees = 12.0f;
    float windupTilt = 1.2f;       // the handle tilts up this much (of up) in the wind-up
    float windupTwist = 55.0f;     // shoulders turned to the top hand's side when wound up (the hips lead: as far as they go)
    float followTwist = -45.0f;    // and to the other side after
    float throughSeconds = 0.16f;  // contact -> followed through
    float maxHandReach = 0.55f;    // m from the chest the hands can be (arms out)
    glm::vec3 chest{ 0.05f, 1.3f, 0.05f };

    float t = -1.0f;      // seconds into the swing, -1 = none
    float seconds = 1.2f; // the whole swing, back to carried
    float hitAt = 0.6f;   // when the head meets the target
    Key contact = carry;
    glm::vec3 axis{ 0.0f, 1.0f, 0.0f };
    bool reached = true;  // false: the target was further than the arms and handle reach (the head stops short)

    // True while a swing is running.
    bool active() const { return t >= 0.0f; }

    // The contact pose for a target (body space) hit with the face looking `face`; `length` is grip -> head centre.
    float contactTilt = 0.05f;     // the handle at the hit: left and this much up (a diagonal chop, the head above the hands)
    // The handle's way at the hit for a face looking `face` (body space): across it, to the left, tilted up by contactTilt.
    glm::vec3 handleFor(glm::vec3 face) const {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        glm::vec3 flat(face.x, 0.0f, face.z); // two-hand swing helper
        if (glm::dot(flat, flat) < 0.04f) flat = { 0.0f, 0.0f, 1.0f }; // hitting the floor: the swing still goes right to left
        flat = glm::normalize(flat);
        if (style == Style::Overhead) { // the handle pointing at the target: handleLean (radians) up at a wall, groundDip down at the ground
            const float a = face.y < -0.5f ? -groundDip : handleLean;
            return glm::normalize(flat * std::cos(a) + glm::vec3(0.0f, std::sin(a), 0.0f));
        }
        // To the top hand's side of the face (x is right), and up.
        glm::vec3 h = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flat) * side + glm::vec3(0.0f, contactTilt, 0.0f));
        h = h - face * glm::dot(h, face);
        return glm::dot(h, h) > 1e-6f ? glm::normalize(h) : glm::vec3(side, 0.0f, 0.0f);
    }
    // `faceOffset`: how far the striking face is ahead of the handle's axis (half the head), so the face, not
    // the handle's line, meets the target.
    void aim(const glm::vec3& target, glm::vec3 face, float length, float faceOffset = 0.0f) {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        const bool ground = face.y < -0.5f; // onto the ground (the surface faces up)
        const glm::vec3 h = handleFor(face);
        // Overhead onto the ground (the handle groundDip below level at the hit): the wind-up goes that much
        // further round, so the head still starts up behind the head (the frames: 110 degrees from a handle
        // 40 degrees down left it up in front of the face, and the downswing pushed the hands back into it).
        if (style == Style::Overhead) windupDegrees = overheadKeys.windupDegrees + (face.y < -0.5f ? glm::degrees(groundDip) : 0.0f);
        if (style == Style::Overhead) { // the face looks down (and a little ahead) whatever it hits: a wall is struck from above
            glm::vec3 flat(face.x, 0.0f, face.z);
            flat = glm::dot(flat, flat) < 0.04f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::normalize(flat);
            const float a = face.y < -0.5f ? -groundDip : handleLean; // the face across the handle, looking down
            face = glm::normalize(glm::vec3(0.0f, -std::cos(a), 0.0f) + flat * std::sin(a));
        }
        glm::vec3 grip = target - h * length - face * faceOffset;
        reached = true;
        // M3k: a low target (the hands below lowFrom at the hit): the body bows at the hips and drops at the
        // knees, up to lowBowMax degrees and lowDropMax m at lowFull below lowFrom; the chest comes down and
        // forward with it, so the arms reach.
        const float need = glm::clamp((lowFrom - grip.y) / lowFull, 0.0f, 1.0f);
        lowDrop = need * lowDropMax;
        // The knees first, then only as much bow as the arms need to reach (with bowSlack of their reach to spare), at
        // most need * lowBowMax. (Kees 2026-11-26, overhead at waist height: the full bow folded the body over, the head
        // down at the hips, a bow meant for the ground.)
        const float bowMax = std::max(lowBowMin, need * lowBowMax);
        // Onto the ground the full bow stays (the head reaches the ground; cloud scenario 11 at 60 degrees put the
        // head down between the hands).
        for (lowBow = ground ? bowMax : lowBowMin; lowBow < bowMax; lowBow = std::min(bowMax, lowBow + 2.0f))
            if (glm::length(grip - lowChest()) <= maxHandReach * bowSlack) break;
        const glm::vec3 out = grip - lowChest();
        if (const float d = glm::length(out); d > maxHandReach) { // the arms can't reach: the whole tool comes in, short of the target
            grip = lowChest() + out * (maxHandReach / d);
            reached = false;
        }
        const float twist = glm::degrees(std::atan2(grip.x, std::max(0.1f, grip.z))) * 0.6f;
        contact = { grip, h, face, twist };
        axis = glm::normalize(glm::cross(h, face)); // turning +angle about it takes the handle toward the face
    }
    // M3k: how low the body goes for this swing (aim() sets them) and where the chest is then (body space).
    float lowFrom = 1.05f, lowFull = 0.45f, lowBowMax = 45.0f, lowDropMax = 0.28f;
    float lowBow = 0.0f, lowDrop = 0.0f;
    float bowSlack = 0.75f; // share of maxHandReach the arms may use at the hit before the body bows further
    float spineLength = 0.4f; // m from the hips' bend to the chest point
    // Where the chest goes for a low (knee-height) blow.
    glm::vec3 lowChest() const {
        const float b = glm::radians(lowBow);
        return chest + glm::vec3(0.0f, -lowDrop - spineLength * (1.0f - std::cos(b)), spineLength * std::sin(b) - lowDrop * 0.35f);
    }
    // 0..1: how far into the low pose the body is now: in over the wind-up to the hit, out as the tool returns.
    float lowNow() const { return lowAt(t); }
    float lowAt(float when) const { // two-hand swing helper
        if (t < 0.0f || when < 0.0f || (lowBow <= 0.0f && lowDrop <= 0.0f)) return 0.0f;
        auto sm = [](float x) { x = glm::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        const float back = hitAt + throughSeconds;
        const float from = hitAt * bowFrom; // overhead: the body bows on the way down, not with the hands up
        return sm((when - from) / std::max(0.05f, hitAt - from)) * (1.0f - sm((when - back) / std::max(0.05f, seconds - back)));
    }
    // Kees 2026-11-26: a hand socketed to an equipped item never moves on it, in any swing (no grip sliding down
    // the handle; MotionVerifier's Socket check fails it). Both hands stay on their grips; the item follows them.
    // How far the chest is moved down at a time for a low blow.
    glm::vec3 lowShift(float when) const { return when < 0.0f ? glm::vec3(0.0f) : (lowChest() - chest) * lowAt(when); }
    // The downswing's speed at the hit, degrees a second (it speeds up as 1 - x^2 over hitAt * 0.45 s).
    float hitSpeed() const { return 2.0f * windupDegrees / std::max(0.05f, hitAt * 0.45f); }
    // How long the follow-through takes in the air: it starts at hitSpeed() and slows evenly to a stop at
    // followDegrees, so the head's speed doesn't jump at the hit (D-51).
    float followThrough() const { return std::clamp(2.0f * followDegrees / hitSpeed(), 0.1f, 0.6f); }
    void start(float swingSeconds, float hitSeconds) { // two-hand swing helper
        hitAt = std::max(0.15f, hitSeconds);
        seconds = std::max(swingSeconds, hitAt + std::max(throughSeconds, solid ? 0.0f : followThrough()) + 0.25f);
        t = 0.0f;
    }
    // Moves the swing on by dt seconds.
    void advance(float dt) {
        if (t < 0.0f) return;
        t += dt;
        if (t >= seconds) t = -1.0f;
    }

    // The contact pose turned `deg` about the swing axis (- = back into the wind-up).
    Key around(float deg, float when = -1.0f) const {
        const glm::quat q = glm::angleAxis(glm::radians(deg), axis);
        Key k;
        k.handle = glm::normalize(q * contact.handle);
        k.face = glm::normalize(q * contact.face);
        // D-51: the hands in the chest's frame (turned with the shoulders), from where they are at the hit
        // to the wind-up's or the follow-through's place: the arms never go round further than the chest
        // turns (the pose check found them reaching across it past their range), and they come in close
        // to the shoulder in the wind-up. The tool's own turn (the head's arc) is the wrists' and the handle's.
        auto inChest = [](const glm::vec3& p, float twist) { return glm::angleAxis(glm::radians(-twist), glm::vec3(0.0f, 1.0f, 0.0f)) * p; };
        const glm::vec3 atHit = inChest(contact.grip, contact.twist);
        glm::vec3 g = atHit;
        if (deg < 0.0f) { // the wind-up: the handle tilted up, the face still leading
            const float s = std::min(1.0f, -deg / windupDegrees);
            // M3k: the wind-up's and follow-through's places are for an upright chest: they come down and
            // forward with it when the body bows (the pose check saw the hand folded onto the shoulder).
            // Overhead: the hands lead and the head lags (it whips over late): the hands come down ahead of the
            // tool's turn (the frames: turned in step, the handle lay level at chest height half way down and
            // the lower hand was pushed back into the face, 0.18 m off its grip).
            const float sg = style == Style::Overhead ? s * s : s;
            g = glm::mix(atHit, windupGrip + lowShift(when), sg);
            k.handle = glm::normalize(k.handle + glm::vec3(0.0f, windupTilt * s, 0.0f));
            k.face = glm::normalize(k.face - k.handle * glm::dot(k.face, k.handle));
            k.twist = contact.twist + (windupTwist * side - contact.twist) * s;
        } else {
            const float s = std::min(1.0f, deg / followDegrees);
            g = glm::mix(atHit, followGrip + lowShift(when), s);
            k.twist = contact.twist + (followTwist * side - contact.twist) * s;
        }
        k.grip = glm::angleAxis(glm::radians(k.twist), glm::vec3(0.0f, 1.0f, 0.0f)) * g; // + twist = right (z toward +x)
        return k;
    }

    // Smoothstep: eases 0..1 in and out.
    static float smooth(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    // Between two poses: the tool's turn slerped (never through a flip), the grip and twist lerped.
    static Key mix(const Key& a, const Key& b, float s) {
        auto rot = [](const Key& k) {
            const glm::vec3 f = glm::normalize(k.face - k.handle * glm::dot(k.face, k.handle));
            return glm::quat_cast(glm::mat3(k.handle, f, glm::cross(k.handle, f)));
        };
        const glm::mat3 m = glm::mat3_cast(glm::slerp(rot(a), rot(b), s));
        return { a.grip + (b.grip - a.grip) * s, m[0], m[1], a.twist + (b.twist - a.twist) * s };
    }

    // Back to the carry: the hands go to the carry's place for the chest where it is then, so while the
    // body is still coming up from a low blow they come back with it (the pose check: the right upper
    // arm 2.7 cm into the trunk at swing 1.02 s, waist hit: the hands were pulled toward the upright
    // chest's shoulder while the chest was still bowed).
    Key backToCarry(const Key& from, float x, float when, bool roundFront = false) const {
        Key k = mix(from, carry, smooth(x));
        k.grip += lowShift(when) * smooth(x);
        // Round the front, not straight across: coming back from a follow-through on the other side the hands
        // cross the chest, and on a straight line the top arm went into the trunk and the other upper arm
        // behind it (the pose check, a swing through the air, swing 1.23-1.53 s). Out by a third of the way across.
        // Not after a hit: the arms are out at the wall then, and further out was past their reach.
        if (roundFront) k.grip.z += 0.35f * std::abs(carry.grip.x - from.grip.x) * std::sin(3.14159265f * std::clamp(x, 0.0f, 1.0f));
        return k;
    }
    // The pose at time `at` (seconds into the swing; < 0 or past the end = carried).
    Key at(float at) const {
        if (t < 0.0f || at < 0.0f || at >= seconds) return carry;
        const float wind = hitAt * 0.55f;
        const float through = hitAt + throughSeconds;
        if (at < wind) return mix(carry, around(-windupDegrees, at), smooth(at / wind));
        if (at < hitAt) { // speeding up into the hit
            const float x = (at - wind) / (hitAt - wind);
            return around(-windupDegrees * (1.0f - x * x), at);
        }
        if (solid) { // D-51: a wall stops the head: it bounces back off it a little, then the tool comes back to the carry
            if (at < through) {
                const float x = (at - hitAt) / (through - hitAt);
                return around(-recoilDegrees * std::sin(x * 1.5707963f), at);
            }
            return backToCarry(around(-recoilDegrees, at), (at - through) / std::max(0.05f, seconds - through), at);
        }
        const float follow = followThrough();
        const float out = hitAt + follow;
        if (at < out) { // slowing down after it, from the speed it hit with (D-51: the motion verifier saw a jump in speed at the hit)
            const float x = (at - hitAt) / follow;
            return around(followDegrees * (2.0f * x - x * x), at);
        }
        return backToCarry(around(followDegrees, at), (at - out) / std::max(0.05f, seconds - out), at, true);
    }
    // The swing's key pose now.
    Key now() const { return at(t); }
    // D-51: the fastest the hands are meant to move round time `when` (within `window` s either side): metres a
    // second and metres a second squared, body axes, the top hand at the grip and the lower hand `gap` m down
    // the handle. What the motion verifier may call a twitch is motion faster than this plan (see verifyFrame).
    void plannedMotion(float when, float window, float gap, float& speed, float& accel) const {
        speed = accel = 0.0f;
        if (t < 0.0f) return;
        constexpr float h = 1.0f / 60.0f;
        auto hands = [&](float x, glm::vec3* p) {
            const Key k = at(std::clamp(x, 0.0f, seconds - 1e-3f));
            p[0] = k.grip;
            p[1] = k.grip - k.handle * gap;
        };
        for (int xStep = 0; when - window + float(xStep) * h <= when + window + 1e-4f; ++xStep) {
            const float x = when - window + float(xStep) * h;
            glm::vec3 a[2], b[2], c[2];
            hands(x - h, a);
            hands(x, b);
            hands(x + h, c);
            for (int i = 0; i < 2; ++i) {
                speed = std::max(speed, glm::length(c[i] - a[i]) / (2.0f * h));
                accel = std::max(accel, glm::length(c[i] - 2.0f * b[i] + a[i]) / (h * h));
            }
        }
    }
    // The shoulders' turn `lead` seconds ahead (the hips lead the chest, the chest the arms).
    float twistAhead(float lead) const { return t < 0.0f ? carry.twist : at(std::min(t + lead, seconds - 1e-3f)).twist; }
};

} // namespace khy
