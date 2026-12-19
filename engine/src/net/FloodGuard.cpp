#include "khy/net/FloodGuard.h"

#include <algorithm>

namespace khy::net {

bool FloodGuard::admit(double now, size_t bytes, const FloodLimits& limits) {
    const double burst = std::max(limits.burstSeconds, 0.05);
    const double packetCap = std::max(1.0, limits.packetsPerSecond * burst);
    const double byteCap = std::max(1.0, limits.bytesPerSecond * burst);
    if (m_packets < 0.0) {
        m_packets = packetCap;
        m_bytes = byteCap;
        m_last = now;
    }
    const double dt = std::max(0.0, now - m_last);
    m_last = std::max(m_last, now);
    m_packets = std::min(packetCap, m_packets + dt * limits.packetsPerSecond);
    m_bytes = std::min(byteCap, m_bytes + dt * limits.bytesPerSecond);
    // A calm second since the last drop ends a flood.
    if (m_floodSince >= 0.0 && now - m_lastDrop > 1.0) m_floodSince = -1.0;
    const double size = static_cast<double>(bytes);
    if (m_packets >= 1.0 && m_bytes >= size) {
        m_packets -= 1.0;
        m_bytes -= size;
        return true;
    }
    ++m_dropped;
    if (m_floodSince < 0.0) m_floodSince = now;
    m_lastDrop = now;
    return false;
}

bool FloodGuard::persistent(const FloodLimits& limits) const {
    return limits.kickAfterSeconds > 0.0 && m_floodSince >= 0.0 && m_lastDrop - m_floodSince >= limits.kickAfterSeconds;
}

} // namespace khy::net
