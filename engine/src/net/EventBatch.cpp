#include "khy/net/EventBatch.h"

#include "khy/net/BitStream.h"

#include <algorithm>
#include <cstddef>

namespace khy::net {

void EventBatcher::setRate(uint16_t hz) { m_hz = std::clamp<uint16_t>(hz, 1, 120); }

bool EventBatcher::takeMsg(uint32_t tick, double now, EventBatchMsg& m) {
    const double period = 1.0 / double(m_hz);
    // On the rate without drifting; after a long pause, from now.
    m_next = now - m_next < period ? m_next + period : now + period;
    m = EventBatchMsg{};
    if (pending() == 0) return false;
    m.tick = tick;
    // Up to each limit; the rest wait for the next tick, in the order they came.
    const size_t h = std::min(m_hits.size(), kMaxBatchHits), d = std::min(m_dents.size(), kMaxBatchDents), b = std::min(m_breaks.size(), kMaxBatchBreaks);
    m.hits.assign(m_hits.begin(), m_hits.begin() + std::ptrdiff_t(h));
    m.dents.assign(m_dents.begin(), m_dents.begin() + std::ptrdiff_t(d));
    m.breaks.assign(m_breaks.begin(), m_breaks.begin() + std::ptrdiff_t(b));
    m_hits.erase(m_hits.begin(), m_hits.begin() + std::ptrdiff_t(h));
    m_dents.erase(m_dents.begin(), m_dents.begin() + std::ptrdiff_t(d));
    m_breaks.erase(m_breaks.begin(), m_breaks.begin() + std::ptrdiff_t(b));
    return true;
}

std::vector<uint8_t> EventBatcher::take(uint32_t tick, double now) {
    std::vector<uint8_t> out;
    EventBatchMsg m;
    if (!takeMsg(tick, now, m)) return out;
    {
        WriteStream w(out);
        serialize(w, m);
    }
    return out;
}

bool EventBatcher::read(const uint8_t* data, size_t size, EventBatchMsg& out) {
    if (!data || size == 0) return false;
    ReadStream r(data, size);
    out = EventBatchMsg{};
    serialize(r, out);
    // Whatever is left must be the last byte's padding.
    return r.ok() && r.bitsLeft() < 8;
}

} // namespace khy::net
