#include "khy/DynamicResolution.h"

#include <algorithm>
#include <cmath>

namespace khy {

void DynamicResolution::setSettings(const Settings& s) {
    m_set = s;
    m_set.window = std::clamp(m_set.window, 4, 256);
    m_set.minScale = std::clamp(m_set.minScale, 0.25f, 1.0f);
    m_set.maxScale = std::clamp(m_set.maxScale, m_set.minScale, 1.0f);
    m_scale = std::clamp(m_scale, m_set.minScale, m_set.maxScale);
}

void DynamicResolution::reset() {
    m_scale = m_set.maxScale;
    m_count = 0;
}

float DynamicResolution::frame(double gpuMs) {
    if (!(gpuMs > 0.0) || !(m_budgetMs > 0.0)) return m_scale; // no timing yet
    const int window = std::clamp(m_set.window, 4, 256);
    m_times[m_count++] = gpuMs;
    if (m_count < window) return m_scale;
    m_count = 0;
    double* first = m_times;
    double* last = m_times + window;
    double* nth = first + static_cast<std::ptrdiff_t>(window * 9 / 10);
    std::nth_element(first, nth, last);
    const double slow = *nth; // the 90th percentile of this window
    const double budget = m_budgetMs;
    if (slow > budget * double(m_set.downAbove)) {
        // cost follows the pixel count: the scale that brings the slow end to `aim` of the budget
        const double wanted = static_cast<double>(m_scale) * std::sqrt(budget * double(m_set.aim) / slow);
        const float next = std::max(static_cast<float>(wanted), m_scale - m_set.maxDrop);
        m_scale = std::clamp(next, m_set.minScale, m_set.maxScale);
    } else if (slow < budget * double(m_set.upBelow) && m_scale < m_set.maxScale) {
        const float next = std::min(m_scale + m_set.rise, m_set.maxScale);
        const double guess = slow * (static_cast<double>(next) * double(next)) / (static_cast<double>(m_scale) * double(m_scale));
        if (guess < budget * double(m_set.upSafe)) m_scale = next;
    }
    return m_scale;
}

} // namespace khy
