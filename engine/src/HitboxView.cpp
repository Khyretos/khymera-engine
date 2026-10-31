#include "kke/HitboxView.h"

#include "kke/modules/DebugDrawModule.h"

#include <algorithm>

namespace kke {

namespace {

glm::vec3 zoneColor(BodyZone z) {
    switch (z) {
    case BodyZone::Head: return { 0.95f, 0.35f, 0.85f };
    case BodyZone::Arm: return { 0.35f, 0.75f, 1.0f };
    case BodyZone::Leg: return { 0.3f, 0.55f, 1.0f };
    case BodyZone::Tail: return { 0.95f, 0.85f, 0.3f };
    case BodyZone::Weak: return { 1.0f, 0.2f, 0.2f };
    case BodyZone::Body: break;
    }
    return { 0.35f, 0.9f, 0.45f };
}

} // namespace

void HitboxView::update(float dt, const std::vector<HitEvent>& hits) {
    for (Shown& s : m_hits) s.age += dt;
    m_hits.erase(std::remove_if(m_hits.begin(), m_hits.end(), [&](const Shown& s) { return s.age >= hitLinger; }), m_hits.end());
    m_pending.insert(m_pending.end(), hits.begin(), hits.end());
}

void HitboxView::draw(DebugDrawModule& draw, const CombatWorld& combat) {
    // The pending hits become shown ones, with the box they hit as it is now.
    for (const HitEvent& e : m_pending) {
        Shown s;
        s.hit = e;
        if (const Combatant* t = combat.find(e.target)) {
            for (const HurtBox& h : t->hurtBoxes())
                if (h.part == e.part && e.part >= 0) {
                    s.box = h.shape;
                    s.hasBox = true;
                }
        }
        m_hits.push_back(s);
    }
    m_pending.clear();

    using State = Combatant::State;
    combat.forEach([&](const Combatant& c) {
        if (!c.alive()) return;
        // On top: the boxes sit inside the body, the mesh would hide them.
        for (const HurtBox& h : c.hurtBoxes()) draw.capsule(h.shape.a, h.shape.b, h.shape.radius, zoneColor(h.zone), 0.006f, true);
        if (c.hurtBoxes().empty()) {
            const CombatStats& st = c.stats();
            draw.capsule(c.feet() + glm::vec3(0.0f, st.radius, 0.0f), c.feet() + glm::vec3(0.0f, std::max(st.radius, st.height - st.radius), 0.0f),
                         st.radius, zoneColor(BodyZone::Body), 0.006f, true);
        }
        const bool active = c.state() == State::Active;
        const std::vector<Capsule>& now = c.strikeVolumes();
        const std::vector<Capsule>& before = c.strikeVolumesBefore();
        for (size_t i = 0; i < now.size(); ++i) {
            const Capsule& v = now[i];
            draw.capsule(v.a, v.b, v.radius, active ? glm::vec3(1.0f, 0.55f, 0.1f) : glm::vec3(0.6f), active ? 0.01f : 0.005f, true);
            if (active && i < before.size()) {
                // The sweep: both ends' paths and where it started.
                const glm::vec3 path(1.0f, 0.9f, 0.2f);
                draw.line(before[i].a, v.a, path, 0.008f, true);
                draw.line(before[i].b, v.b, path, 0.008f, true);
                draw.line(before[i].a, before[i].b, path * 0.6f, 0.006f, true);
            }
        }
        if (active && now.empty()) {
            // The strike sphere in front, as a capsule of no length.
            const glm::vec3 s = c.strikeCenter();
            draw.capsule(s, s, c.currentAttack().radius, glm::vec3(1.0f, 0.55f, 0.1f), 0.01f, true);
        }
    });
    for (const Shown& s : m_hits) {
        const float fade = 1.0f - s.age / std::max(0.01f, hitLinger);
        const glm::vec3 red = glm::vec3(1.0f, 0.15f, 0.1f) * (0.4f + 0.6f * fade);
        draw.cross(s.hit.point, 0.08f, red, true);
        if (s.hasBox) draw.capsule(s.box.a, s.box.b, s.box.radius * 1.05f, red, 0.012f, true);
    }
}

} // namespace kke
