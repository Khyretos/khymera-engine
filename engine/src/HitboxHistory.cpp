#include "khy/HitboxHistory.h"

#include "khy/LimbHits.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {
const HitboxHistory::Pose* findPose(const std::vector<HitboxHistory::Pose>& poses, CombatantId id) {
    auto it = std::lower_bound(poses.begin(), poses.end(), id, [](const HitboxHistory::Pose& p, CombatantId i) { return p.id < i; });
    return it != poses.end() && it->id == id ? &*it : nullptr;
}

Capsule blend(const Capsule& x, const Capsule& y, float t) {
    return { glm::mix(x.a, y.a, t), glm::mix(x.b, y.b, t), x.radius + (y.radius - x.radius) * t };
}

HitboxHistory::Pose poseOf(const Combatant& c) {
    HitboxHistory::Pose p;
    p.id = c.id();
    p.feet = c.feet();
    p.facing = c.facing();
    p.boxes = c.hurtBoxes();
    if (c.hasSkin()) {
        p.skinPieces = c.skinPieces();
        p.skinModel = c.skinModel();
        p.skinMatrices = c.skinMatrices();
    }
    return p;
}

void put(Combatant& c, const HitboxHistory::Pose& p) {
    c.place(p.feet, p.facing);
    if (p.boxes.empty()) c.clearHurtBoxes();
    else c.setHurtBoxes(p.boxes);
    if (p.skinPieces) c.setSkin(p.skinPieces, p.skinModel, p.skinMatrices);
    else c.clearSkin();
}
} // namespace

HitboxHistory::HitboxHistory(size_t ticks) : m_frames(std::max<size_t>(ticks, 2)) {}

void HitboxHistory::record(uint32_t tick, const CombatWorld& world) {
    if (m_any && tick < oldest()) return;
    Frame& f = m_frames[tick % m_frames.size()];
    f.tick = tick;
    f.used = true;
    f.poses.clear();
    world.forEach([&](const Combatant& c) {
        if (!c.alive()) return;
        f.poses.push_back(poseOf(c));
    });
    std::sort(f.poses.begin(), f.poses.end(), [](const Pose& a, const Pose& b) { return a.id < b.id; });
    if (!m_any || tick > m_newest) m_newest = tick;
    m_any = true;
}

uint32_t HitboxHistory::oldest() const {
    const uint32_t span = static_cast<uint32_t>(m_frames.size()) - 1;
    return m_newest > span ? m_newest - span : 0;
}

const HitboxHistory::Frame* HitboxHistory::frame(uint32_t tick) const {
    if (!m_any || tick > m_newest || tick < oldest()) return nullptr;
    const Frame& f = m_frames[tick % m_frames.size()];
    return f.used && f.tick == tick ? &f : nullptr;
}

bool HitboxHistory::has(float tick) const {
    if (!(tick >= 0.0f)) return false;
    const uint32_t lo = static_cast<uint32_t>(std::floor(tick));
    const float t = tick - static_cast<float>(lo);
    return frame(lo) && (t <= 0.0f || frame(lo + 1));
}

bool HitboxHistory::rewind(float tick, CombatWorld& world, CombatantId except) {
    if (!has(tick)) return false;
    if (!m_saved.empty()) restore(world); // one rewind at a time
    const uint32_t lo = static_cast<uint32_t>(std::floor(tick));
    const float t = tick - static_cast<float>(lo);
    const Frame* a = frame(lo);
    const Frame* b = t > 0.0f ? frame(lo + 1) : nullptr;
    for (const Pose& p : a->poses) {
        if (p.id == except) continue;
        Combatant* c = world.find(p.id);
        if (!c) continue;
        m_saved.push_back(poseOf(*c));
        const Pose* q = b ? findPose(b->poses, p.id) : nullptr;
        if (!q || q->boxes.size() != p.boxes.size()) {
            put(*c, p);
            continue;
        }
        Pose mixed = p;
        mixed.feet = glm::mix(p.feet, q->feet, t);
        mixed.facing = glm::mix(p.facing, q->facing, t);
        if (glm::dot(mixed.facing, mixed.facing) < 1e-8f) mixed.facing = q->facing;
        for (size_t i = 0; i < mixed.boxes.size(); ++i) mixed.boxes[i].shape = blend(p.boxes[i].shape, q->boxes[i].shape, t);
        if (p.skinPieces && q->skinPieces == p.skinPieces && q->skinMatrices.size() == p.skinMatrices.size()) {
            mixed.skinModel = blendPoseMatrix(p.skinModel, q->skinModel, t);
            for (size_t i = 0; i < mixed.skinMatrices.size(); ++i) mixed.skinMatrices[i] = blendPoseMatrix(p.skinMatrices[i], q->skinMatrices[i], t);
        }
        put(*c, mixed);
    }
    return true;
}

void HitboxHistory::restore(CombatWorld& world) {
    for (const Pose& p : m_saved)
        if (Combatant* c = world.find(p.id)) put(*c, p);
    m_saved.clear();
}

} // namespace khy
