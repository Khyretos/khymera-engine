#include "kke/PosePops.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

void PosePopDetector::clear() {
    m_last.clear();
    m_have = false;
    m_frame = m_count = m_added = 0;
    m_lastClip.clear();
    m_seconds = 0.0;
    m_pops.clear();
}

int PosePopDetector::feed(const Pose& pose, float dt, const Pose* clip) {
    ++m_frame;
    int popped = 0;
    if (m_have && m_last.size() == pose.size() && dt > 0.0f) {
        m_seconds += double(dt);
        const float limit = std::max(m_s.minDegrees, m_s.maxDegreesPerSecond * dt);
        // cos(half the angle) below this: turned further than `limit`.
        const float cosHalf = std::cos(glm::radians(limit) * 0.5f);
        for (size_t b = 0; b < pose.size(); ++b) {
            const float d = std::abs(glm::dot(glm::normalize(pose[b].r), glm::normalize(m_last[b].r)));
            if (d >= cosHalf) continue;
            ++popped;
            ++m_count;
            bool inClip = false;
            if (clip && clip->size() == pose.size() && m_lastClip.size() == pose.size())
                inClip = std::abs(glm::dot(glm::normalize((*clip)[b].r), glm::normalize(m_lastClip[b].r))) < cosHalf;
            if (!inClip) ++m_added;
            if (m_pops.size() >= 256) m_pops.erase(m_pops.begin());
            m_pops.push_back({ m_frame, static_cast<int>(b), glm::degrees(2.0f * std::acos(std::min(d, 1.0f))), m_context, inClip });
        }
    }
    if (clip) m_lastClip = *clip;
    else m_lastClip.clear();
    m_last = pose;
    m_have = true;
    return popped;
}

} // namespace kke
