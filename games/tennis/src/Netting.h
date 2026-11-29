#pragma once

// The net as a thing that gives (task 199, Kees: "a real net"): pure maths,
// no engine, unit-tested in tests/test_tennis.cpp.
//
// A ball that hits the mesh doesn't bounce off a wall: the mesh takes it,
// stretches back like a pocket (deeper the harder it came), slows it to a
// stop and lets it drop on the hitter's side. Ball.cpp holds the ball in
// the pocket; Scene.cpp draws the net dented round it and wobbling back.
//
// The pocket is a damped spring on the depth the ball pushed the mesh in:
// a stiff, lossy net (0.25 m deep for a 30 m/s drive, ~9 cm for 10 m/s),
// the way a real net catches a ball in about a fiftieth of a second. Sides
// and up-down: the mesh's friction takes most of the ball's speed along it.
// Court space (Court.h): the net is the plane z = 0, post to post.

#include "Court.h"
#include "khy/Index.h"

#include <glm/glm.hpp>

#include <vector>

namespace tennis {

// The net's look and give, in one place (tunable: README "The net").
struct NetLook {
    float mesh = 0.09f;          // m between the cords (a real net: 4.5 cm; drawn a bit coarser so it reads, not shimmers)
    float cord = 0.004f;         // m across a cord
    float stiffness = 55.0f;     // rad/s of the pocket's spring
    float damping = 0.6f;        // of critical
    float slide = 10.0f;         // 1/s the mesh takes the ball's speed along it
    float giveBack = 1.2f;       // m/s at most the ball comes back out with
    float wobble = 26.0f;        // rad/s the net swings back and forth once let go...
    float wobbleDamping = 0.18f; // ... dying away this fast (of critical)
};
// The one everyone uses (the panel's Court rows change it).
NetLook& netLook();

struct NetPocket {
    bool holding = false;   // a ball is in it now
    float side = 1.0f;      // the half the ball came from (+1 z > 0, -1 z < 0): the net gives toward -side
    float x = 0.0f, y = 0.5f; // where the ball pushes (court space)
    float depth = 0.0f;     // m the mesh is pushed in there, toward -side (< 0: swung back past the plane)
    float speed = 0.0f;     // m/s of depth
    float strength = 0.0f;  // 0..1, how far the dent spreads (harder hits pull more of the net along)

    // A ball hits the mesh at `at` (its centre where it crossed z = 0)
    // moving at `vel`. The ball goes to the front of the mesh.
    void take(const glm::vec3& at, const glm::vec3& vel, glm::vec3& pos);
    // One step of the ball in the pocket (pos, vel: court space, gravity m/s^2
    // down). True on the step the net lets it go: it falls on its own then,
    // just in front of the net on the hitter's side.
    bool hold(glm::vec3& pos, glm::vec3& vel, float gravity, float h);
    // Once let go, the dent swings back and settles (look only).
    void relax(float dt);
    // How far the mesh is pushed in at (x, y), toward -side (m). Pinned at
    // the posts and the ground; the tape gives less than the mesh.
    float dent(float x, float y) const;
    bool still() const { return !holding && depth == 0.0f && speed == 0.0f; }
};

// The net's cords as points, court space: `columns` vertical cords of
// `rows` points each (bottom to the tape), dented by the pocket. The
// mesh's lines are between neighbouring points across and up.
struct NetGrid {
    int columns = 0, rows = 0;
    std::vector<glm::vec3> points; // column-major: points[c * rows + r]
    glm::vec3 at(int c, int r) const { return points[khy::toIndex(c * rows + r)]; }
};
NetGrid netGrid(const NetPocket& pocket, const NetLook& look);
inline NetGrid netGrid(const NetPocket& pocket) { return netGrid(pocket, netLook()); }
// The net's bottom (the mesh stops a hand above the court).
constexpr float kNetBottom = 0.03f;

} // namespace tennis
