#pragma once

#include "khy/Animator.h"
#include "khy/Equipment.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <vector>

namespace khy {

// Fingers on an edge (task 121c): a hand that holds a ledge, a wall top or
// a crate's rim puts each finger's pads on the top and over the lip,
// instead of leaving the clip's fingers a little above it or in it.
//
// The solid is a block's corner: under the top (normal `up`) and behind
// the face (normal `out`). Each finger bends at the knuckle, then the
// middle joint, then the tip (as wrapFingers does round a handle), but
// both ways: a finger above the top curls down until its pads touch it,
// pressed in by `squeeze`; a finger in the block opens until it is out.
// A finger that can't reach the block within a person's joint range keeps
// the clip's bend (no fist in the air). Every joint stays in a human range
// and, as drawn (the clip's bend plus the correction), turns at most
// `maxSpeed` (rad/s), with `maxAccel` (rad/s^2) for starts and stops, so a
// hand that lets go or catches the edge doesn't flick its fingers, and a
// clip that curls them into the block fast doesn't dip them in (Kees: no
// twitching, no clipping).
//
// Pure CPU: per hand and frame 5 fingers x 3 joints x ~14 tests of 3
// capsule points against two planes. Unit-tested in
// tests/test_edge_fingers.cpp; docs/EQUIPMENT.md explains it.

// The held corner, in model space.
struct EdgeSolid {
    glm::vec3 corner{0.0f};          // any point on the edge line
    glm::vec3 up{0.0f, 1.0f, 0.0f};  // out of the top
    glm::vec3 out{0.0f, 0.0f, 1.0f}; // out of the face (square to `up`)
    // Signed distance to the block: > 0 outside, < 0 inside.
    float distance(const glm::vec3& p) const;
};

// How the fingers sit on an edge: how far they press in and more.
struct EdgeFingerSettings {
    float squeeze = 0.0015f;   // m the pads press into the top (skin giving a little, not hovering)
    float maxSpeed = 9.0f;     // rad/s a joint's correction may change (about 9 degrees a frame at 60 fps; a pop is 20+)
    float openSpeed = 15.0f;   // rad/s a joint may open out of the block (about 14 degrees a frame)
    float maxAccel = 300.0f;   // rad/s^2 (twice that opening)
    float blendSpeed = 8.0f;   // 1/s: how fast the hold's weight eases in and out
    bool thumb = true;         // place the thumb too (it only opens out of the block or curls onto the top)
};

// Puts the fingers of a hand on an edge.
class EdgeFingers {
// How one hand's fingers sit.
public:
    // How the fingers of one hand sit after apply(): per finger (index,
    // middle, ring, pinky, thumb), the pads' gap to the block (m, > 0 off
    // it) and how deep the deepest point of the finger is in it (m, >= 0).
    struct Contact {
        std::array<float, 5> gap{};
        std::array<float, 5> inside{};
        bool placed = false; // the hand held an edge this frame (weight > 0)
    };

    EdgeFingers() = default;
    explicit EdgeFingers(const EdgeFingerSettings& s) : m_s(s) {} // with these settings
    // The settings, to change.
    EdgeFingerSettings& settings() { return m_s; }
    // The settings.
    const EdgeFingerSettings& settings() const { return m_s; }

    // After the arm IK. `side` 0 left, 1 right. `hold` 0..1: how much the
    // hand holds the edge (0: the clip's fingers come back, at the joints'
    // speed limits). `world` = poseToModel(model, pose), kept up to date.
    void apply(const ModelData& model, Pose& pose, const HandRig& hand, int side, const EdgeSolid& edge, float hold, float dt,
               std::vector<glm::mat4>& world);
    // A jump (teleport): the next apply starts from the clip's fingers.
    void reset();

    // The contact of a side.
    const Contact& contact(int side) const { return m_contact[static_cast<size_t>(side & 1)]; }

    // Where the fingers would go with no speed limit and full hold: the
    // corrections (rad, + curls) per finger and joint. For tests and the
    // editor's inspector.
    static std::array<std::array<float, 3>, 5> solve(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world, const EdgeFingerSettings& s);
    // How the fingers of a posed hand sit on `edge` (placed stays false).
    static Contact measure(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world);

private:
    EdgeFingerSettings m_s;
    float m_weight[2] = { 0.0f, 0.0f };
    std::array<std::array<float, 3>, 5> m_delta[2]{};
    std::array<std::array<float, 3>, 5> m_rate[2]{};
    std::array<std::array<float, 3>, 5> m_drawn[2]{}; // last frame's bends as drawn (rad)
    bool m_haveDrawn[2] = { false, false };
    Contact m_contact[2];
};

} // namespace khy
