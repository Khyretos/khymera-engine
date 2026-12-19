#pragma once
// Bullets that stay where they stopped (task 188, Kees 2026-11-15: "having
// a bullet in a wall stuck or something like that ... if our physics allow
// for it ... and it does not cost so much performance"). A round that
// stopped in something (khy::Projectiles::Hit::stopped) is kept as a few
// numbers: the body, where it sits in that body's frame, and which way it
// went in. Each frame its world place follows the body (a crate that was
// shot and then knocked over carries its bullets along), and all of them
// are one small mesh: a six-sided stub of copper, its back end out of the
// surface. No physics body each (that would cost a body per bullet), no
// draw call each. The oldest goes past `max`; one whose body is gone (a
// piece broke away and was removed) goes with it.
//
//   khy::StuckRounds rounds;
//   shots.onHit = [&](const khy::Projectiles::Hit& h) { if (h.stopped && !h.other) rounds.add(world, h.body, h.point, h.velocity); };
//   // each frame:
//   rounds.update(world);
//   verts.clear(); idx.clear(); rounds.build(world, verts, idx); mesh.upload(verts, idx);

#include "khy/Mesh.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <vector>

namespace khy {

// Bullets that stay where they stopped.
class StuckRounds {
// How many are kept and how they look.
public:
    struct Settings {
        size_t max = 128;                       // rounds kept (the oldest goes)
        float length = 0.026f;                  // m, a 9 mm round is ~16 mm, a rifle's ~28 mm
        float radius = 0.0045f;                 // m
        float out = 0.45f;                      // share of its length left out of the surface
        glm::vec3 color{ 0.72f, 0.45f, 0.24f }; // copper jacket (sRGB)
    };
    Settings settings;

    // A round stopped in `body` at `point`, flying along `velocity`. A
    // static body keeps it in world space; a moving one in its own frame.
    // `scale` sizes it (1: settings.length, a rifle round 1.1, a pistol 0.7).
    void add(const RigidWorld& world, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& velocity, float scale = 1.0f);
    // Drops the rounds whose body left the world.
    void update(const RigidWorld& world);
    void removeBody(RigidWorld::BodyId body); // drops the rounds stuck in that body
    void clear() { m_rounds.clear(); } // drops them all
    size_t count() const { return m_rounds.size(); } // rounds stuck now

    // A stuck round: where it went in, and its direction.
    struct Placed {
        glm::vec3 point{ 0.0f }; // where it went in (world)
        glm::vec3 dir{ 0.0f };   // the way it went in (world, unit)
    };
    // Where round i is now.
    Placed placed(const RigidWorld& world, size_t i) const;

    // All of them as one mesh, appended.
    void build(const RigidWorld& world, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const;

private:
    // One stuck round: the body it is in (kNoBody = the static world) and where.
    struct Round {
        RigidWorld::BodyId body = RigidWorld::kNoBody;
        bool follows = false;    // a moving body: local is in its frame
        glm::vec3 local{ 0.0f }; // the entry point (world, or the body's frame)
        glm::vec3 dir{ 0.0f };   // the way in (likewise)
        float scale = 1.0f;
    };
    std::vector<Round> m_rounds;
};

} // namespace khy
