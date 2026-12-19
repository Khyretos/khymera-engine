// Walls off by themselves while the camera follows someone inside (khy/AutoSeeInside.h, row 31).
#include "khy/AutoSeeInside.h"

namespace khy {

void AutoSeeInside::reset() {
    m_active = m_held = false;
    m_in = m_out = 0.0f;
}

AutoSeeInside::Change AutoSeeInside::update(bool following, bool inside, bool now, float dt) {
    Change c;
    if (!enabled) {
        m_active = m_held = false;
        m_in = m_out = 0.0f;
        return c;
    }
    const bool in = following && inside;
    if (in) {
        m_in += dt;
        m_out = 0.0f;
    } else {
        m_out += dt;
        m_in = 0.0f;
        m_held = false; // out: the next time in, it may turn them off again
    }
    if (m_active && !now) {
        // The player put the walls back by hand while we had them off: theirs until this one is out again.
        m_active = false;
        m_held = true;
        return c;
    }
    if (!m_active && !m_held && in && m_in >= enterSeconds && !now) {
        m_active = true;
        c.changed = true;
        c.on = true;
        return c;
    }
    if (m_active && !in && m_out >= leaveSeconds) {
        m_active = false;
        c.changed = true;
        c.on = false; // back as before: we only ever turn them off when they were on
    }
    return c;
}

} // namespace khy
