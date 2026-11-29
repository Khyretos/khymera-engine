// Learned from, written anew (nothing copied): Ericson 2005, "Real-Time Collision Detection" (Morgan Kaufmann), 5.1.9, closest points of two segments.
#include "khy/Zones.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>

namespace khy {

const char* zoneShapeName(ZoneDesc::Shape s) {
    switch (s) {
    case ZoneDesc::Shape::Sphere: return "sphere";
    case ZoneDesc::Shape::Capsule: return "capsule";
    default: return "box";
    }
}

bool zoneShapeFromName(const std::string& name, ZoneDesc::Shape& out) {
    if (name == "box") out = ZoneDesc::Shape::Box;
    else if (name == "sphere") out = ZoneDesc::Shape::Sphere;
    else if (name == "capsule") out = ZoneDesc::Shape::Capsule;
    else return false;
    return true;
}

namespace {

// The point in the box's own frame: moved to the centre, turned back by the yaw.
glm::vec3 toLocal(const ZoneDesc& z, const glm::vec3& p) {
    const glm::vec3 d = p - z.position;
    const float c = std::cos(-z.yaw), s = std::sin(-z.yaw);
    return glm::vec3(d.x * c + d.z * s, d.y, -d.x * s + d.z * c);
}

// The capsule's axis: the centres of its two end spheres.
void capsuleAxis(const ZoneDesc& z, glm::vec3& a, glm::vec3& b) {
    const float half = std::max(z.height * 0.5f - z.radius, 0.0f);
    a = z.position - glm::vec3(0.0f, half, 0.0f);
    b = z.position + glm::vec3(0.0f, half, 0.0f);
}

float pointSegmentDist2(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-12f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    const glm::vec3 d = p - (a + ab * t);
    return glm::dot(d, d);
}

// The least squared distance between the segments p1-q1 and p2-q2 (Ericson, Real-Time Collision Detection 5.1.9).
float segmentSegmentDist2(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2) {
    const glm::vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    float s = 0.0f, t = 0.0f;
    constexpr float eps = 1e-9f;
    if (a <= eps && e <= eps) {
        return glm::dot(r, r);
    }
    if (a <= eps) {
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = glm::dot(d1, r);
        if (e <= eps) {
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = glm::dot(d1, d2), denom = a * e - b * b;
            s = denom > eps ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    const glm::vec3 diff = (p1 + d1 * s) - (p2 + d2 * t);
    return glm::dot(diff, diff);
}

} // namespace

glm::vec3 zoneHalfExtents(const ZoneDesc& z) {
    switch (z.shape) {
    case ZoneDesc::Shape::Sphere: return glm::vec3(z.radius);
    case ZoneDesc::Shape::Capsule: return glm::vec3(z.radius, std::max(z.height * 0.5f, z.radius), z.radius);
    default: return z.size * 0.5f;
    }
}

float zoneReach(const ZoneDesc& z) { return glm::length(zoneHalfExtents(z)); }

bool zoneContains(const ZoneDesc& z, const glm::vec3& p) {
    switch (z.shape) {
    case ZoneDesc::Shape::Sphere: {
        const glm::vec3 d = p - z.position;
        return glm::dot(d, d) <= z.radius * z.radius;
    }
    case ZoneDesc::Shape::Capsule: {
        glm::vec3 a, b;
        capsuleAxis(z, a, b);
        return pointSegmentDist2(p, a, b) <= z.radius * z.radius;
    }
    default: {
        const glm::vec3 l = toLocal(z, p), h = z.size * 0.5f;
        return std::abs(l.x) <= h.x && std::abs(l.y) <= h.y && std::abs(l.z) <= h.z;
    }
    }
}

bool zoneSweeps(const ZoneDesc& z, const glm::vec3& a, const glm::vec3& b) {
    switch (z.shape) {
    case ZoneDesc::Shape::Sphere: return pointSegmentDist2(z.position, a, b) <= z.radius * z.radius;
    case ZoneDesc::Shape::Capsule: {
        glm::vec3 c, d;
        capsuleAxis(z, c, d);
        return segmentSegmentDist2(a, b, c, d) <= z.radius * z.radius;
    }
    default: {
        // The segment against the box's slabs, in the box's own frame.
        const glm::vec3 la = toLocal(z, a), lb = toLocal(z, b), h = z.size * 0.5f, dir = lb - la;
        float t0 = 0.0f, t1 = 1.0f;
        for (int i = 0; i < 3; ++i) {
            if (std::abs(dir[i]) < 1e-9f) {
                if (la[i] < -h[i] || la[i] > h[i]) return false;
            } else {
                float n = (-h[i] - la[i]) / dir[i], f = (h[i] - la[i]) / dir[i];
                if (n > f) std::swap(n, f);
                t0 = std::max(t0, n);
                t1 = std::min(t1, f);
                if (t0 > t1) return false;
            }
        }
        return true;
    }
    }
}

bool zoneAccepts(const ZoneDesc& z, const std::string& kind) {
    if (z.who.empty()) return true;
    std::istringstream in(z.who);
    for (std::string w; in >> w;)
        if (w == kind) return true;
    return false;
}

uint64_t ZoneSet::key(const std::string& kind, uint32_t id) {
    return uint64_t(std::hash<std::string>()(kind)) * 0x9E3779B97F4A7C15ull + id;
}

int ZoneSet::add(ZoneDesc desc) {
    if (int(m_zones.size()) >= kMaxZones) return 0;
    const int id = m_next++;
    Item& it = m_zones[id];
    it.reach = zoneReach(desc);
    it.desc = std::move(desc);
    return id;
}

bool ZoneSet::remove(int zone) {
    const auto it = m_zones.find(zone);
    if (it == m_zones.end()) return false;
    for (uint64_t k : it->second.in)
        if (const auto r = m_recs.find(k); r != m_recs.end()) {
            r->second.in.erase(zone);
            if (r->second.in.empty()) m_recs.erase(r);
        }
    m_zones.erase(it);
    return true;
}

void ZoneSet::clear() {
    m_zones.clear();
    m_recs.clear();
}

bool ZoneSet::set(int zone, ZoneDesc desc) {
    const auto it = m_zones.find(zone);
    if (it == m_zones.end()) return false;
    it->second.reach = zoneReach(desc);
    it->second.desc = std::move(desc);
    return true;
}

const ZoneDesc* ZoneSet::get(int zone) const {
    const auto it = m_zones.find(zone);
    return it == m_zones.end() ? nullptr : &it->second.desc;
}

std::vector<int> ZoneSet::ids() const {
    std::vector<int> out;
    out.reserve(m_zones.size());
    for (const auto& [id, item] : m_zones) out.push_back(id);
    return out;
}

int ZoneSet::find(const std::string& name) const {
    for (const auto& [id, item] : m_zones)
        if (item.desc.name == name) return id;
    return 0;
}

std::vector<ZoneEvent> ZoneSet::update(std::span<const ZoneSubject> subjects) {
    std::vector<ZoneEvent> out;
    std::vector<std::pair<int, ZoneEvent>> enters, stays, leaves; // by zone, so the order is the zones' not the things'
    std::set<uint64_t> seen;
    for (const ZoneSubject& s : subjects) {
        const uint64_t k = key(s.kind, s.id);
        if (!seen.insert(k).second) continue;
        const auto [recIt, fresh] = m_recs.try_emplace(k);
        Rec& rec = recIt->second;
        if (fresh) {
            rec.kind = s.kind;
            rec.id = s.id;
            rec.last = s.position;
        }
        const glm::vec3 moved = s.position - rec.last;
        const float stepLen = std::sqrt(glm::dot(moved, moved));
        for (auto& [zid, zone] : m_zones) {
            // Far from the zone, and not inside it: nothing to test (squared distances: no square roots).
            const glm::vec3 away = s.position - zone.desc.position;
            const float far = zone.reach + stepLen;
            const bool was = !rec.in.empty() && rec.in.count(zid) != 0;
            if (!was && glm::dot(away, away) > far * far) continue;
            if (!zoneAccepts(zone.desc, s.kind)) continue;
            const bool now = zone.desc.enabled && zoneContains(zone.desc, s.position);
            const bool swept = zone.desc.enabled && !was && !now && !fresh && zoneSweeps(zone.desc, rec.last, s.position);
            ZoneEvent e;
            e.zone = zid;
            e.kind = s.kind;
            e.id = s.id;
            if (!was && (now || swept)) {
                e.type = ZoneEvent::Type::Enter;
                enters.emplace_back(zid, e);
                if (swept) { // through and out again inside one step
                    e.type = ZoneEvent::Type::Leave;
                    leaves.emplace_back(zid, e);
                } else {
                    rec.in.insert(zid);
                    zone.in.insert(k);
                }
            } else if (was && !now) {
                e.type = ZoneEvent::Type::Leave;
                leaves.emplace_back(zid, e);
                rec.in.erase(zid);
                zone.in.erase(k);
            } else if (was && now) {
                e.type = ZoneEvent::Type::Stay;
                stays.emplace_back(zid, e);
            }
        }
        rec.last = s.position;
    }
    // Gone: what was inside and wasn't given this time.
    for (auto it = m_recs.begin(); it != m_recs.end();) {
        if (seen.count(it->first)) { // kept even when outside everything: its last place is what a fast step is measured from
            ++it;
            continue;
        }
        for (int zid : it->second.in) {
            ZoneEvent e;
            e.type = ZoneEvent::Type::Leave;
            e.zone = zid;
            e.kind = it->second.kind;
            e.id = it->second.id;
            leaves.emplace_back(zid, e);
            if (const auto z = m_zones.find(zid); z != m_zones.end()) z->second.in.erase(it->first);
        }
        it = m_recs.erase(it);
    }
    // A thing that was inside a zone that no longer holds it (the zone moved): the next frame's test catches it.
    auto stable = [](auto& v) { std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; }); };
    stable(enters);
    stable(stays);
    stable(leaves);
    out.reserve(out.size() + enters.size() + stays.size() + leaves.size());
    for (auto& p : enters) out.push_back(std::move(p.second));
    for (auto& p : stays) out.push_back(std::move(p.second));
    for (auto& p : leaves) out.push_back(std::move(p.second));
    return out;
}

size_t ZoneSet::insideCount(int zone) const {
    const auto it = m_zones.find(zone);
    return it == m_zones.end() ? 0 : it->second.in.size();
}

std::vector<std::pair<std::string, uint32_t>> ZoneSet::inside(int zone) const {
    std::vector<std::pair<std::string, uint32_t>> out;
    const auto it = m_zones.find(zone);
    if (it == m_zones.end()) return out;
    for (uint64_t k : it->second.in)
        if (const auto r = m_recs.find(k); r != m_recs.end()) out.emplace_back(r->second.kind, r->second.id);
    std::sort(out.begin(), out.end());
    return out;
}

bool ZoneSet::isInside(int zone, const std::string& kind, uint32_t id) const {
    const auto it = m_zones.find(zone);
    return it != m_zones.end() && it->second.in.count(key(kind, id)) != 0;
}

std::vector<std::pair<std::string, uint32_t>> ZoneSet::insideKeys() const {
    std::vector<std::pair<std::string, uint32_t>> out;
    for (const auto& [k, rec] : m_recs)
        if (!rec.in.empty()) out.emplace_back(rec.kind, rec.id);
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace khy
