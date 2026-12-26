#pragma once
// Credit: original (no outside source): the checks are written from Kees's request (D-51, 2026-11-18, quoted below); the numbers they
// test are the engine's own khy::ArmLimits.

#include "khy/AnimRig.h"
#include "khy/BodyShape.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// A pose check for procedural animation (D-51). Kees 18:46/18:49: "make like a verification system where
// you test the procedural animation ... if any impossible reached locations, or like the arm going
// through the body is happening ... what body parts moved beyond their limits that caused this, and how
// can we tweak that against the numbers that we set".
//
// Every frame it is fed the pose as drawn (after IK, model space) and what the animation wanted (where
// each hand should be, the held tool as a capsule) and it writes down each rule broken, which part and by
// how much:
//   hand    a hand further than handTolerance from its grip (the IK could not get it there);
//   reach   a grip further from its shoulder than the arm is long (the target can't be reached at all);
//   elbow   an elbow bent past ArmLimits::elbowMaxFlex;
//   across  an upper arm swung across the chest past ArmLimits::acrossChest (more allowed with the elbow
//           bent, less with the arm raised overhead), and `behind` past ArmLimits::behind, both measured
//           from where the chest (spine_03) faces now, not the feet: a turned chest takes the arms with it;
//   wrist   a hand bent from its forearm (as at rest) more than wristBend, or twisted about the forearm more
//           than pronation + wristTwist (a rig without forearm twist bones turns the hand for both);
//   through a forearm or upper arm inside the trunk, or the tool inside the body, deeper than
//           overlapTolerance (the body's capsules, khy::BodyShape, the IK's own body).
// The numbers are khy::ArmLimits' (human ranges, khy/AnimRig.h), so a fault says which number to tune.
// The engine thread is making the shared version of this (a procedural animation verifier); this one
// moves there when it lands. Pure CPU: a few capsule tests per frame, only while it is on.
struct PoseCheck {
    // How much slack each check allows.
    struct Settings {
        float handTolerance = 0.03f;    // m
        float overlapTolerance = 0.02f; // m
        float wristSlack = 0.5f;        // degrees: the IK holds a wrist at its stop, a hair past it in float
        khy::ArmLimits arm;
    };
    // One thing the check found wrong in a pose: what, which bone, how far.
    struct Fault {
        std::string rule;   // hand, reach, elbow, across, behind, wrist, through
        std::string part;   // hand_r, forearm_l, tool ...
        float amount = 0.0f; // how far past the limit: m, or degrees
        float at = 0.0f;     // seconds into what was being checked (the swing)
        std::string note;    // more about it (a hand: how far its grip was from the shoulder)
    };
    // One arm's bones (indices into the pose), -1 when missing.
    struct Arm {
        int upper = -1, lower = -1, hand = -1;
    };
    // What the animation wanted this frame (model space).
    struct Wanted {
        std::optional<glm::vec3> hand[2];   // where each hand should be (0 left, 1 right)
        std::optional<khy::Capsule> tool;   // the held tool
        bool reached = true;                // the target was in reach (TwoHandSwing::reached)
        glm::vec3 forward{ 0.0f, 0.0f, 1.0f }; // the body's forward and up (model space)
        glm::vec3 up{ 0.0f, 1.0f, 0.0f };
        float at = 0.0f;
    };

    Settings settings;
    bool on = false;
    Arm arms[2];
    std::array<glm::quat, 2> restWrist{ glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0) }; // forearm -> hand at rest
    std::array<glm::vec3, 2> forearmAxis{ glm::vec3(1, 0, 0), glm::vec3(1, 0, 0) };    // along the forearm, its own space
    int chest = -1;                    // the chest bone (spine_03), -1: the body's forward is used
    glm::quat restChest{ 1, 0, 0, 0 }; // its rest turn (model space)
    float armLength[2] = { 0.6f, 0.6f };

    // Totals since start(): frames checked, frames with a fault, each rule's worst.
    int frames = 0, badFrames = 0;
    std::vector<Fault> worst; // one per rule and part, the worst seen
    std::vector<Fault> last;  // this frame's

    // Starts a new run of checks (clears the faults so far).
    void start() {
        on = true;
        frames = badFrames = 0;
        worst.clear();
        last.clear();
    }

    // Once per rig: the arm bones and their rest lengths and wrists (`rest`: the rest pose, model space).
    void fit(const Arm& left, const Arm& right, int chestBone, const std::vector<glm::mat4>& rest) {
        arms[0] = left;
        arms[1] = right;
        chest = chestBone >= 0 && size_t(chestBone) < rest.size() ? chestBone : -1;
        if (chest >= 0) restChest = turn(rest[size_t(chest)]);
        for (int s = 0; s < 2; ++s) {
            const Arm& a = arms[s];
            if (!valid(a, rest.size())) continue;
            const glm::vec3 sh(rest[size_t(a.upper)][3]), el(rest[size_t(a.lower)][3]), ha(rest[size_t(a.hand)][3]); // pose check helper
            armLength[s] = glm::length(el - sh) + glm::length(ha - el);
            restWrist[size_t(s)] = local(rest, a.lower, a.hand);
            if (glm::length(ha - el) > 1e-4f) forearmAxis[size_t(s)] = glm::normalize(glm::inverse(turn(rest[size_t(a.lower)])) * (ha - el));
        }
    }

    // One frame: `pose` the drawn bones (model space), `body` the IK's body capsules.
    void feed(const std::vector<glm::mat4>& pose, const khy::BodyShape& body, const Wanted& w) {
        if (!on) return;
        last.clear();
        ++frames;
        const glm::vec3 up = glm::normalize(w.up);
        // The chest's facing now, from the line between the shoulders (any rig): square to it, on the side the
        // body faces.
        glm::vec3 fwd = w.forward - up * glm::dot(w.forward, up);
        fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
        if (valid(arms[0], pose.size()) && valid(arms[1], pose.size())) {
            glm::vec3 across = glm::vec3(pose[size_t(arms[1].upper)][3]) - glm::vec3(pose[size_t(arms[0].upper)][3]);
            across -= up * glm::dot(across, up);
            if (glm::dot(across, across) > 1e-6f) {
                glm::vec3 f = glm::normalize(glm::cross(glm::normalize(across), up)); // right x up = forward (x right, y up, z forward)
                if (glm::dot(f, fwd) < 0.0f) f = -f;
                fwd = f;
            }
        }
        const glm::vec3 right = glm::cross(fwd, up);
        static const char* side[2] = { "_l", "_r" };
        for (int s = 0; s < 2; ++s) {
            const Arm& a = arms[s];
            if (!valid(a, pose.size())) continue;
            const glm::vec3 sh(pose[size_t(a.upper)][3]), el(pose[size_t(a.lower)][3]), ha(pose[size_t(a.hand)][3]); // pose check helper
            if (const std::optional<glm::vec3>& want = w.hand[s]) {
                const float off = glm::length(ha - *want);
                if (off > settings.handTolerance) {
                    char why[96];
                    std::snprintf(why, sizeof why, "its grip %.2f m from the shoulder, the arm %.2f long",
                                  double(glm::length(*want - sh)), double(armLength[s]));
                    add("hand", std::string("hand") + side[s], off, w.at, why);
                }
                const float far = glm::length(*want - sh) - armLength[s];
                if (far > 0.01f) add("reach", std::string("arm") + side[s], far, w.at);
            }
            const glm::vec3 u = el - sh, f = ha - el;
            if (glm::length(u) < 1e-4f || glm::length(f) < 1e-4f) continue;
            const float flex = degreesBetween(u, f);
            if (flex > settings.arm.elbowMaxFlex + 2.0f) add("elbow", std::string("elbow") + side[s], flex - settings.arm.elbowMaxFlex, w.at);
            // The upper arm's way round the body: 0 ahead, + toward its own side and back, - across the chest.
            const glm::vec3 ud = glm::normalize(u);
            const float own = glm::dot(ud, right) * (s == 1 ? 1.0f : -1.0f);
            const float ahead = glm::dot(ud, fwd);
            const float horizontal = std::sqrt(own * own + ahead * ahead);
            if (horizontal > 0.25f) { // pointing down or up the side, the way round means nothing
                const float yaw = glm::degrees(std::atan2(own, ahead));
                const float raised = std::clamp(glm::dot(ud, up), 0.0f, 1.0f); // 1 overhead
                const float bent = std::clamp(flex / settings.arm.elbowMaxFlex, 0.0f, 1.0f);
                const float acrossLim = glm::mix(glm::mix(settings.arm.acrossChest, settings.arm.acrossChestBent, bent), settings.arm.acrossOverhead, raised);
                const float behindLim = glm::mix(settings.arm.behind, settings.arm.behindOverhead, raised);
                if (-yaw > acrossLim) add("across", std::string("upperarm") + side[s], -yaw - acrossLim, w.at);
                if (yaw > behindLim) add("behind", std::string("upperarm") + side[s], yaw - behindLim, w.at);
            }
            // The hand's turn from rest in the forearm's space, split into the twist about the forearm and the bend.
            glm::quat d = local(pose, a.lower, a.hand) * glm::inverse(restWrist[size_t(s)]);
            if (d.w < 0.0f) d = -d;
            const glm::vec3 ax = forearmAxis[size_t(s)];
            const glm::vec3 v(d.x, d.y, d.z); // pose check helper
            glm::quat tw(d.w, ax * glm::dot(v, ax)); // pose check helper
            tw = glm::dot(tw, tw) > 1e-12f ? glm::normalize(tw) : glm::quat(1, 0, 0, 0);
            const glm::quat bend = d * glm::inverse(tw);
            const float twistDeg = angleOf(tw), bendDeg = angleOf(bend);
            if (bendDeg > settings.arm.wristBend + settings.wristSlack) add("wrist", std::string("wrist") + side[s] + " bend", bendDeg - settings.arm.wristBend, w.at);
            const float twistLim = settings.arm.pronation + settings.arm.wristTwist;
            if (twistDeg > twistLim + settings.wristSlack) add("wrist", std::string("wrist") + side[s] + " twist", twistDeg - twistLim, w.at);
        }
        if (!w.reached) add("reach", "target", 0.0f, w.at);
        if (body.valid()) {
            // The trunk: pelvis to upper chest (the arms may lie on the shoulders and neck).
            std::vector<khy::Capsule> trunk;
            std::vector<std::pair<khy::BodyPart, khy::Capsule>> limbs;
            for (const khy::BodyShape::Part& p : body.parts()) {
                const khy::Capsule c = body.posed(p, pose);
                switch (p.part) {
                case khy::BodyPart::Pelvis:
                case khy::BodyPart::Belly:
                case khy::BodyPart::Chest:
                case khy::BodyPart::UpperChest: trunk.push_back(c); break;
                case khy::BodyPart::UpperArmL:
                case khy::BodyPart::UpperArmR:
                case khy::BodyPart::ForearmL:
                case khy::BodyPart::ForearmR: limbs.emplace_back(p.part, c); break;
                default: break;
                }
            }
            glm::vec3 push;
            for (const auto& [part, c] : limbs) {
                float deep = 0.0f;
                const bool upperArm = part == khy::BodyPart::UpperArmL || part == khy::BodyPart::UpperArmR;
                for (const khy::Capsule& t : trunk) {
                    // An upper arm starts at the shoulder, on the trunk: only its elbow half counts.
                    khy::Capsule probe = c;
                    if (upperArm) probe.a = glm::mix(c.a, c.b, 0.5f);
                    deep = std::max(deep, khy::capsuleOverlap(probe, t, push));
                }
                if (deep > settings.overlapTolerance) add("through", khy::bodyPartName(part), deep, w.at);
            }
            if (w.tool) {
                float deep = 0.0f;
                std::string into;
                for (const khy::BodyShape::Part& p : body.parts()) {
                    if (khy::isArmPart(p.part, true) || khy::isArmPart(p.part, false)) continue; // the hands hold it
                    const float d = khy::capsuleOverlap(*w.tool, body.posed(p, pose), push);
                    if (d > deep) {
                        deep = d;
                        into = khy::bodyPartName(p.part);
                    }
                }
                if (deep > settings.overlapTolerance) add("through", "tool in " + into, deep, w.at);
            }
        }
        if (!last.empty()) ++badFrames;
    }

    // One line per rule and part, worst first: "through forearm_r 0.041 at 0.52 s". now: this frame's only.
    std::string report(bool now = false) const {
        std::vector<Fault> w = now ? last : worst;
        std::sort(w.begin(), w.end(), [](const Fault& a, const Fault& b) { return a.amount > b.amount; });
        std::string out;
        char line[128];
        for (const Fault& f : w) {
            std::snprintf(line, sizeof line, "%s %s %.3f at %.2f s", f.rule.c_str(), f.part.c_str(), double(f.amount), double(f.at));
            out += line;
            if (!f.note.empty()) out += " (" + f.note + ")";
            out += '\n';
        }
        return out;
    }

private:
    static bool valid(const Arm& a, size_t n) { // pose check helper
        return a.upper >= 0 && a.lower >= 0 && a.hand >= 0 && size_t(a.upper) < n && size_t(a.lower) < n && size_t(a.hand) < n;
    }
    static glm::quat local(const std::vector<glm::mat4>& m, int parent, int child) { // pose check helper
        glm::mat3 a(m[size_t(parent)]), b(m[size_t(child)]); // pose check helper
        for (int k = 0; k < 3; ++k) {
            a[k] = glm::normalize(a[k]);
            b[k] = glm::normalize(b[k]);
        }
        return glm::normalize(glm::quat_cast(glm::transpose(a) * b));
    }
    static glm::quat turn(const glm::mat4& m) { // pose check helper
        glm::mat3 r(m); // pose check helper
        for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
        return glm::normalize(glm::quat_cast(r));
    }
    static float angleOf(const glm::quat& q) { return glm::degrees(2.0f * std::acos(std::clamp(std::fabs(q.w), 0.0f, 1.0f))); } // pose check helper
    static float degreesBetween(const glm::vec3& a, const glm::vec3& b) { // pose check helper
        return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.0f, 1.0f)));
    }
    void add(const char* rule, const std::string& part, float amount, float at, const std::string& note = {}) {
        last.push_back({ rule, part, amount, at, note });
        for (Fault& f : worst)
            if (f.rule == rule && f.part == part) {
                if (amount > f.amount) f = last.back();
                return;
            }
        worst.push_back(last.back());
    }
};

} // namespace khy
