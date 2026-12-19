#include "khy/FootLockTrace.h"

#include "khy/Log.h" // fmt::format (spdlog's)

#include <algorithm>

namespace khy {

void FootLockTrace::step(int foot, bool planted, const glm::vec2& ground, Phase phase, double now) {
    if (foot < 0 || foot > 1) return;
    const size_t f = static_cast<size_t>(foot);
    Plant& p = m_now[f];
    if (!planted) {
        if (!m_down[f]) return;
        m_down[f] = false;
        ++m_plants;
        for (int k = 0; k < kPhases; ++k) m_phaseCm[k] += p.phaseCm[k];
        keepIfWorst(p);
        return;
    }
    const int part = std::clamp(static_cast<int>(phase), 0, kPhases - 1);
    if (!m_down[f]) {
        m_down[f] = true;
        p = Plant{};
        p.foot = foot;
        p.startSeconds = now;
        p.frames = 1;
        m_last[f] = ground;
        return;
    }
    const double cm = double(glm::length(ground - m_last[f])) * 100.0;
    m_last[f] = ground;
    ++p.frames;
    p.seconds = now - p.startSeconds;
    p.cm += cm;
    p.phaseCm[part] += cm;
    if (cm > p.jumpCm) {
        p.jumpCm = cm;
        p.jumpPhase = part;
        p.jumpSeconds = now;
    }
    m_jumpWorst = std::max(m_jumpWorst, cm);
}

void FootLockTrace::keepIfWorst(const Plant& plant) {
    if (m_keep <= 0) return;
    const auto further = [](const Plant& a, const Plant& b) { return a.cm > b.cm; };
    if (static_cast<int>(m_worst.size()) >= m_keep && !further(plant, m_worst.back())) return;
    m_worst.insert(std::upper_bound(m_worst.begin(), m_worst.end(), plant, further), plant);
    if (static_cast<int>(m_worst.size()) > m_keep) m_worst.pop_back();
}

FootLockTrace::Phase FootLockTrace::worstPhase() const {
    int best = NoHold;
    for (int k = 0; k < kPhases; ++k)
        if (m_phaseCm[k] > m_phaseCm[best]) best = k;
    return static_cast<Phase>(best);
}

const char* FootLockTrace::phaseName(Phase phase) {
    switch (phase) {
    case TakingHold: return "taking hold";
    case Held: return "held";
    case LettingGo: return "letting go";
    case NoHold:
    case kPhases: break;
    }
    return "no hold";
}

std::string FootLockTrace::report() const {
    std::string out = fmt::format("{} plants; cm a plant: taking hold {:.2f}, held {:.2f}, letting go {:.2f}, no hold {:.2f} (most: {}); "
                                  "biggest one-frame jump {:.2f} cm; worst plants:",
                                  m_plants, phaseCmPerPlant(TakingHold), phaseCmPerPlant(Held), phaseCmPerPlant(LettingGo), phaseCmPerPlant(NoHold),
                                  m_plants ? phaseName(worstPhase()) : "-", m_jumpWorst);
    if (m_worst.empty()) return out + " -";
    for (size_t i = 0; i < m_worst.size(); ++i) {
        const Plant& p = m_worst[i];
        out += fmt::format("{} {} at {:.2f} s ({:.2f} s, {} frames) {:.1f} cm = taking hold {:.1f}, held {:.1f}, letting go {:.1f}, no hold {:.1f}, "
                           "jump {:.1f} cm at {:.2f} s ({})",
                           i ? ";" : "", p.foot == 0 ? "left" : "right", p.startSeconds, p.seconds, p.frames, p.cm, p.phaseCm[TakingHold],
                           p.phaseCm[Held], p.phaseCm[LettingGo], p.phaseCm[NoHold], p.jumpCm, p.jumpSeconds,
                           phaseName(static_cast<Phase>(p.jumpPhase)));
    }
    return out;
}

void FootLockTrace::clear() {
    m_plants = 0;
    for (double& c : m_phaseCm) c = 0.0;
    m_jumpWorst = 0.0;
    m_worst.clear();
    m_down[0] = m_down[1] = false;
}

} // namespace khy
