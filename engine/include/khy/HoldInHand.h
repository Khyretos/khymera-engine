#pragma once
// HoldInHand: how a body holds a thing in one hand as the editor set it for that thing (khy/Interactions.h Entry
// "still" and "hold_pose", Animation Studio > Hold in hand), the same in every game (Kees 2026-11-30: "can I edit or
// adjust any animation with this tool in any game we make?").
//
// After the game's own hold (the hand on the grip, the fingers closed) it:
//  - keeps the "still" bones in the body's standing pose while it walks and runs (taken while it stands, eased in and
//    out over a quarter second), so a hammer's arm does not fling with the run clip's arm swing;
//  - turns the "hold_pose" bones by their degrees (the arm as posed for that thing);
//  - while moving with still bones, swings the arm out from the body only as far as keeps the held thing out of the
//    legs (`inBody`, the game's own test of how deep the thing is in the body), eased by a critically damped spring.
// Pure pose math, no engine modules: tests/test_anim_rig.cpp.
#include "khy/Animator.h"

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace khy {

struct ModelData;
namespace interact { struct Entry; }

// One body's hold of one thing: its still bones, its arm pose and the eased state between frames.
class HoldInHand {
public:
    // What the thing asks for (an entry without "still" and "hold_pose", or null: nothing). `side`: 0 left, 1 right
    // hand. Keeps the eased state when the same thing is set again.
    void set(const ModelData& rig, const interact::Entry* entry, int side);
    // Nothing held any more: the next set() starts afresh.
    void clear();
    // Where to read the thing's entry again while it is held (the game's interactions table, by its model): the editor
    // saving "still" or "hold_pose" then shows in the running game at once, not after taking the thing again. Read a
    // few times a second in apply(); empty: never (only what set() gave).
    void follow(std::function<const interact::Entry*()> source) { m_source = std::move(source); m_recheck = 0.0f; }
    // Something to do: still bones or a hold pose.
    bool active() const { return !m_still.empty() || !m_pose.empty(); }
    // The bones kept in the standing pose while the holder moves.
    const std::vector<std::string>& still() const { return m_still; }
    // The arm pose for the held thing, by bone name.
    const std::map<std::string, glm::vec3>& pose() const { return m_pose; }

    // Laid over `pose` (local, after the game's hold). `moving`: walking or running (the still bones then keep the
    // standing pose). `allowed`: false while the game moves the arm itself (a strike, a lowering, a pinned tool): the
    // still bones let go. `inBody(trial)`: how deep the held thing is in the body for a trial pose (m); null skips the
    // swing out. Returns the still bones' weight now (0..1).
    float apply(const ModelData& rig, Pose& pose, float dt, bool moving, bool allowed,
                const std::function<float(const Pose&)>& inBody = {});

    float swing() const { return m_swing; } // degrees the arm is swung out now

private:
    std::vector<std::string> m_still;
    std::map<std::string, glm::vec3> m_pose;
    int m_side = 1;
    std::function<const interact::Entry*()> m_source;
    float m_recheck = 0.0f;
    int m_upperArm = -1, m_hand = -1, m_pelvis = -1;
    Pose m_standing;   // the standing pose, taken while standing
    float m_stillW = 0.0f;
    float m_swingTo = 0.0f, m_swing = 0.0f, m_swingVel = 0.0f;
};

} // namespace khy
