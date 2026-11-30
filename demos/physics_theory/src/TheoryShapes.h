#pragma once

// The things the physics theory demo drops: each one a closed mesh made in code (corners shared between faces, faces
// counter-clockwise seen from outside), so the same mesh can be drawn, wrapped in a hull, cut into convex pieces and
// baked into a distance map.

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy_theory {

struct TheoryShape {
    std::string name;
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    glm::vec3 colour{0.8f};
    float ballRadius = 0.0f; // > 0: a ball, which every pane gives the physics as a true ball
    // Filled in by measure(): how much of its wrap (convex hull) the thing fills. A crate fills all of it; a ring a
    // third. Below 0.9 it has dents or holes the wrap closes.
    float volume = 0.0f, wrapVolume = 0.0f;
    bool dented = false;
    std::vector<glm::vec3> wrap; // the wrap as triangles (every 3 corners)
};

// A ring lying flat: `middle` from its centre to the middle of its tube, `tube` the tube's radius.
TheoryShape makeRing(float middle, float tube);
// A pipe standing up, open at both ends.
TheoryShape makeTube(float outer, float inner, float height);
// A cup standing up: a wall and a floor.
TheoryShape makeCup(float outer, float inner, float height, float floor);
// Two weights on a bar, lying along y.
TheoryShape makeDumbbell(float weight, float bar, float length);
TheoryShape makeBall(float radius);
TheoryShape makeCrate(const glm::vec3& half);

// Fills in volume, wrapVolume, dented and wrap. Needs a RigidWorld to exist (the hull is the physics backend's).
void measure(TheoryShape& shape);

} // namespace khy_theory
