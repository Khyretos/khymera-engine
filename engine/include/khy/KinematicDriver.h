#pragma once
// Moves kinematic bodies by the PHYSICS step, not by the caller's frame (task 218-15). Header-only and backend-neutral: the
// Jolt backend uses it, and so should any other backend (docs/BACKEND-MODULE-GUIDE.md section 6).
//
// The trap: a game calls RigidWorld::moveKinematic(body, target, rot, dt) from update(), once per FRAME with the frame's dt,
// while the physics steps on a fixed tick. A backend that turns that into "velocity = distance / dt" at once is wrong whenever
// frames and steps do not line up: above 60 fps the body has not moved between two calls (no step ran), the next call asks it to
// cover the sum of both frames' distance in one short frame, so it runs 2 to 5 times too fast and then snaps back (the demo
// crane shook and threw its ball out of the world at 144 to 240 fps); below 60 fps it covers one frame's distance in one step.
//
// So moveKinematic only remembers the latest target and how long the caller wants to take (its dt). Just before every step the
// backend asks the driver for the velocity each body needs: (target - where it is now) / (the time left, but at least this
// step), so it arrives on time, whatever the frame rate; a target that has been reached stops the body.
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstdint>
#include <unordered_map>

namespace khy {

// Remembers each kinematic body's latest target and hands the backend a velocity before every physics step.
class KinematicDriver {
public:
    // The newest target wins (calls between two steps replace each other); `dt` is how long the caller wants to take to get there.
    void set(uint32_t body, const glm::vec3& position, const glm::quat& rotation, float dt) {
        Entry& e = m_targets[body];
        e.position = position;
        e.rotation = rotation;
        e.remaining = std::max(dt, 0.0f);
        e.fresh = true;
    }
    // Drops the body's target (it was removed or made dynamic).
    void forget(uint32_t body) { m_targets.erase(body); }
    // Drops every target (the world was cleared).
    void clear() { m_targets.clear(); }
    // True when no body has a target to reach.
    bool empty() const { return m_targets.empty(); }

    // Called by the backend before a step of `stepDt`: for each body with a target, `move(body, position, rotation, time)` gets the
    // target and the time to take (the step, or the part of the caller's dt that is left, never less than the step); a body whose
    // target was reached earlier gets `stop(body)` once and is dropped.
    template <typename Move, typename Stop>
    void beforeStep(float stepDt, Move&& move, Stop&& stop) {
        for (auto it = m_targets.begin(); it != m_targets.end();) {
            Entry& e = it->second;
            if (!e.fresh && e.remaining <= 1e-6f) {
                stop(it->first);
                it = m_targets.erase(it);
                continue;
            }
            // `remaining` is the caller's own dt for the first step after the call, less each step taken since; with less than
            // a step left, the body gets there in this step (a caller at 144 fps asks for 7 ms: the 16.7 ms step covers it).
            const float time = std::max(e.remaining, stepDt);
            move(it->first, e.position, e.rotation, time);
            e.remaining = std::max(0.0f, e.remaining - stepDt);
            e.fresh = false;
            ++it;
        }
    }

private:
    struct Entry {
        glm::vec3 position{ 0.0f };
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        float remaining = 0.0f;
        bool fresh = false;
    };
    std::unordered_map<uint32_t, Entry> m_targets;
};

} // namespace khy
