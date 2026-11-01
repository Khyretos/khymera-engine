#include "kke/GpuCulling.h"

namespace kke {

uint32_t GpuCullSlots::allocate() {
    uint32_t slot;
    if (!m_free.empty()) {
        slot = m_free.back();
        m_free.pop_back();
    } else {
        slot = static_cast<uint32_t>(m_slots.size());
        m_slots.emplace_back();
        m_isDirty.push_back(0);
    }
    // The shader keeps serial << 4 | level in 32 bits: 28 bits of serial,
    // never 0 (a GPU buffer starts zeroed).
    m_serial = (m_serial + 1) & 0x0FFFFFFFu;
    if (m_serial == 0) m_serial = 1;
    m_slots[slot] = GpuCullSlot{};
    m_slots[slot].info.z = m_serial;
    markDirty(slot);
    return slot;
}

void GpuCullSlots::release(uint32_t slot) {
    if (slot >= m_slots.size()) return;
    m_slots[slot].info.y = 0; // no longer drawn
    markDirty(slot);
    m_free.push_back(slot);
}

void GpuCullSlots::markDirty(uint32_t slot) {
    if (slot >= m_slots.size() || m_isDirty[slot]) return;
    m_isDirty[slot] = 1;
    m_dirty.push_back(slot);
}

void GpuCullSlots::markAllDirty() {
    for (uint32_t s = 0; s < m_slots.size(); ++s) markDirty(s);
}

void GpuCullSlots::clearDirty() {
    for (uint32_t s : m_dirty) m_isDirty[s] = 0;
    m_dirty.clear();
}

} // namespace kke
