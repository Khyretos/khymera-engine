#include "khy/FpsCounter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace khy {

void FpsCounter::frame(float seconds, float savingSeconds) {
    if (!(seconds > 0.0f) || !std::isfinite(seconds)) return;
    // Frame saving is taken out before anything else. A frame can't cost nothing: if the
    // measured saving swallows it (two clocks, read at different moments), 2% of it stays.
    float saved = std::isfinite(savingSeconds) && savingSeconds > 0.0f ? savingSeconds : 0.0f;
    saved = std::min(saved, seconds * 0.98f);
    seconds -= saved;
    seconds = std::min(seconds, 5.0f); // a debugger stop or a dragged window is not a frame rate
    m_frames.push_back(seconds);
    m_saved.push_back(saved);
    m_sum += seconds;
    while (m_frames.size() > 1 && m_sum - m_frames.front() >= kLowWindow) {
        m_sum -= m_frames.front();
        m_frames.pop_front();
        m_saved.pop_front();
    }
    m_sinceRefresh += seconds;
    if (m_sinceRefresh < kWindow && m_fps > 0.0f) return;
    if (m_fps == 0.0f && m_sum < kWindow) return; // not half a second of frames yet
    m_sinceRefresh = 0.0f;
    // The newest half second.
    float t = 0.0f, savedSum = 0.0f;
    int n = 0;
    auto s = m_saved.rbegin();
    for (auto it = m_frames.rbegin(); it != m_frames.rend() && t < kWindow; ++it, ++s, ++n) {
        t += *it;
        savedSum += *s;
    }
    m_ms = t / static_cast<float>(n) * 1000.0f;
    m_fps = static_cast<float>(n) / t;
    m_withSavingFps = static_cast<float>(n) / (t + savedSum);
    m_saving = savedSum > 0.0f;
    const float slowest = *std::max_element(m_frames.begin(), m_frames.end());
    m_lowFps = 1.0f / slowest;
}

FpsCounter::Band FpsCounter::band(float fps) {
    if (fps >= 59.5f) return Band::Good;
    if (fps >= 29.5f) return Band::Fair;
    return Band::Poor;
}

std::string FpsCounter::fpsText() const {
    char b[32];
    std::snprintf(b, sizeof b, "%d", static_cast<int>(std::lround(m_fps)));
    return b;
}

std::string FpsCounter::detailText() const {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f ms  low %d", static_cast<double>(m_ms), static_cast<int>(std::lround(m_lowFps)));
    return b;
}

std::string FpsCounter::noteText() const {
    if (!m_saving) return {};
    char b[64];
    std::snprintf(b, sizeof b, "%d with frame saving", static_cast<int>(std::lround(m_withSavingFps)));
    return b;
}

FpsCounter::Mode FpsCounter::modeFrom(int value) {
    return static_cast<Mode>(std::clamp(value, 0, 2));
}

FpsSpot fpsOverlaySpot(float width, float height, float safeX, float safeY, float safeW, float safeH, float textW, float textH,
                       float smallest) {
    FpsSpot s;
    if (width <= 0.0f || height <= 0.0f || textW <= 0.0f || textH <= 0.0f) return s;
    if (safeW <= 0.0f || safeH <= 0.0f) { // no safe area given: the whole screen
        safeX = safeY = 0.0f;
        safeW = width;
    }
    const float top = std::max(0.0f, safeY);
    const float left = std::max(0.0f, safeX), right = std::max(0.0f, width - (safeX + safeW));
    s.scale = std::min(1.0f, std::max(top * 0.8f, std::min(smallest, textH)) / textH);
    const float w = textW * s.scale, h = textH * s.scale;
    s.y = std::max(0.0f, std::round((top - h) * 0.5f));
    if (std::max(left, right) > top) // on its side: the cutout is in a side's band; start at the safe edge on that side
        s.x = left >= right ? safeX : safeX + safeW - w;
    else // upright (or no cutout): a quarter of the way across, beside a cutout in the middle
        s.x = std::max(safeX, width * 0.25f - w * 0.5f);
    s.x = std::round(std::clamp(s.x, 0.0f, std::max(0.0f, width - w)));
    return s;
}

} // namespace khy
