#pragma once
// StuckWatch (G543): tells when something that walks is stuck. It is trying to move, but over the last `seconds` it
// got less than `metres` from where it stood when the watch began (a door leaf, a slab of rubble the navmesh doesn't
// know, a corner it scrapes along). A game then asks for a new path, adds an obstacle, hops or gives up. One watch per
// walker; nav.stuck in Lua keeps one per key.
#include <glm/vec3.hpp>

namespace khy::ai {

// One walker's stuck test: trying to move, and under `metres` in `seconds`.
class StuckWatch {
public:
    // The window: how far in how long.
    struct Settings {
        float metres = 1.0f;  // less than this far (flat, x/z) ...
        float seconds = 1.0f; // ... in this long while trying = stuck
    };

    // Each frame: where it is, whether it is trying to move (it has a path or a goal), the game time. True on the
    // frame it counts as stuck; the watch then starts over from there, so a walker that stays stuck is told again
    // `seconds` later, not every frame. A watch left alone for half a window starts over.
    bool update(const glm::vec3& pos, bool trying, double now, const Settings& s) {
        // not watched for half a window (it was stunned, knocked, had no path): a new window, not a stale one
        const bool gap = m_started && now - m_last > 0.5 * double(s.seconds);
        m_last = now;
        if (!m_started || !trying || gap) {
            restart(pos, now);
            return false;
        }
        const float dx = pos.x - m_from.x, dz = pos.z - m_from.z;
        if (dx * dx + dz * dz >= s.metres * s.metres) {
            restart(pos, now); // got somewhere: a new window from here
            return false;
        }
        if (now - m_since < double(s.seconds)) return false;
        ++m_times;
        restart(pos, now);
        return true;
    }
    // How many times it was stuck since it was made (or reset).
    int times() const { return m_times; }
    // Forgets everything, as new.
    void reset() { m_started = false; m_times = 0; }

private:
    // A new window from here and now.
    void restart(const glm::vec3& pos, double now) {
        m_started = true;
        m_from = pos;
        m_since = now;
    }
    glm::vec3 m_from{0.0f};
    double m_since = 0.0;
    double m_last = 0.0; // the last update's time
    bool m_started = false;
    int m_times = 0;
};

} // namespace khy::ai
