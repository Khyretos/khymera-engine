#include "kke/LoadProgress.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace kke {

void LoadProgress::begin(const std::vector<std::string>& steps, const std::map<std::string, double>& lastMs) {
    m_names = steps;
    m_start.assign(steps.size(), 0.0);
    m_share.assign(steps.size(), 0.0);
    m_measured.clear();
    double total = 0.0;
    for (size_t i = 0; i < steps.size(); ++i) {
        const auto it = lastMs.find(steps[i]);
        m_share[i] = std::max(kMinMs, it != lastMs.end() && it->second > 0.0 ? it->second : kGuessMs);
        total += m_share[i];
    }
    double at = 0.0;
    for (size_t i = 0; i < steps.size(); ++i) {
        m_share[i] = total > 0.0 ? m_share[i] / total : 0.0;
        m_start[i] = at;
        at += m_share[i];
    }
    m_current = 0;
    m_sub = m_shown = m_creep = 0.0f;
    m_label = steps.empty() ? std::string() : steps.front();
}

void LoadProgress::step(size_t index) {
    if (index >= m_names.size()) return;
    m_current = index;
    m_sub = m_creep = 0.0f;
    m_label = m_names[index];
}

void LoadProgress::sub(float fraction, const std::string& what) {
    if (std::isfinite(fraction)) m_sub = std::clamp(fraction, 0.0f, 1.0f); // the bar shown never goes back (shown())
    m_creep = 0.0f;
    if (!what.empty()) m_label = what;
}

void LoadProgress::finished(size_t index, double ms) {
    if (index < m_names.size()) m_measured[m_names[index]] = std::max(0.0, ms);
}

float LoadProgress::fraction() const {
    if (m_names.empty()) return 1.0f;
    return static_cast<float>(m_start[m_current] + m_share[m_current] * static_cast<double>(m_sub));
}

float LoadProgress::shown(float dt) {
    if (!(dt > 0.0f)) dt = 0.0f;
    dt = std::min(dt, 0.25f);
    // Nothing new: creep a sliver of the step's rest each second (never all of it).
    m_creep = std::min(0.9f, m_creep + (1.0f - m_creep) * (1.0f - std::exp(-dt * 0.35f)));
    float want = fraction();
    if (!m_names.empty()) {
        const float rest = static_cast<float>(m_start[m_current] + m_share[m_current]) - want;
        want += std::max(0.0f, rest) * m_creep * 0.6f;
    }
    // Ease towards it (a quarter second), never back.
    const float next = m_shown + (want - m_shown) * (1.0f - std::exp(-dt / 0.25f));
    m_shown = std::clamp(std::max(m_shown, next), 0.0f, 1.0f);
    return m_shown;
}

std::string LoadProgress::save(const std::map<std::string, double>& ms) {
    std::string out = "kke-load-times 1\n";
    char line[64];
    for (const auto& [name, t] : ms) {
        std::snprintf(line, sizeof line, "%.1f ", t);
        out += line + name + "\n";
    }
    return out;
}

std::map<std::string, double> LoadProgress::load(const std::string& text) {
    std::map<std::string, double> out;
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("kke-load-times", 0) != 0) return out;
    while (std::getline(in, line)) {
        const size_t space = line.find(' ');
        if (space == std::string::npos || space + 1 >= line.size()) continue;
        char* end = nullptr;
        const double t = std::strtod(line.c_str(), &end);
        if (end != line.c_str() + space || !std::isfinite(t) || t < 0.0) continue;
        out[line.substr(space + 1)] = t;
    }
    return out;
}

} // namespace kke
