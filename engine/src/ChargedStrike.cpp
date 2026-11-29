// A charged strike: see khy/ChargedStrike.h.
#include "khy/ChargedStrike.h"

#include <algorithm>
#include <cmath>

namespace khy {

bool ChargedStrike::sweetAt(const ChargeSettings& s, float charge, float heldS) {
    return charge >= s.sweetFrom && charge <= s.sweetTo && heldS <= std::max(0.01f, s.maxS) + std::max(0.0f, s.sweetOverS);
}

float ChargedStrike::forceAt(const ChargeSettings& s, float charge) {
    const float k = std::pow(std::clamp(charge, 0.0f, 1.0f), std::max(0.05f, s.forceCurve));
    return s.forceMin + (s.forceMax - s.forceMin) * k;
}

float ChargedStrike::radiusAt(const ChargeSettings& s, float charge) {
    return s.radiusMin + (s.radiusMax - s.radiusMin) * std::clamp(charge, 0.0f, 1.0f);
}

void ChargedStrike::update(float dt, bool held) {
    ChargeState& st = m_state;
    st.released = false;
    dt = std::max(0.0f, dt);
    if (held) {
        if (!st.charging) {
            st = ChargeState{};
            st.charging = true;
        }
        st.heldS += dt;
        st.charge = std::min(1.0f, st.heldS / std::max(0.01f, m_settings.maxS));
        st.sweet = sweetAt(m_settings, st.charge, st.heldS);
        st.windBack = st.heldS < m_settings.tapS ? 0.0f : st.charge * std::clamp(m_settings.windBack, 0.0f, 1.0f);
        return;
    }
    if (!st.charging) return;
    // let go: the strike, with what the charge was at this moment
    st.charging = false;
    st.released = true;
    st.tap = st.heldS < m_settings.tapS;
    st.sweet = !st.tap && sweetAt(m_settings, st.charge, st.heldS);
    st.force = forceAt(m_settings, st.charge);
    st.radius = radiusAt(m_settings, st.charge);
    st.damage = st.force * (st.sweet ? m_settings.sweetBonus : 1.0f);
}

void ChargedStrike::cancel() { m_state = ChargeState{}; }

} // namespace khy
