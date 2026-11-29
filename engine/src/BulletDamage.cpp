#include "khy/BulletDamage.h"

#include "khy/RigidFracture.h"
#include "khy/ScriptBreakables.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace khy {

float pieceToughness(const std::string& m) {
    if (m == "brick") return 5.5e5f;
    if (m == "concrete" || m == "asphalt") return 8.0e5f;
    if (m == "stone") return 9.0e5f;
    if (m == "wood") return 3.0e5f;
    if (m == "glass") return 1.5e5f;
    if (m == "ice") return 1.2e5f;
    if (m == "gravel") return 3.0e5f;
    // Packed soil under a road: the chisel stops on it (it is the street's
    // anchor, one piece held by the ground; crumbled, everything bonded to
    // it would come loose at once).
    if (m == "soil") return 0.0f;
    return 0.0f; // steel, iron, the ground
}

bool breakablePieceAt(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk) {
    object = chunk = 0;
    const uint32_t id = rb.ownerOf(body);
    const RigidFracture* f = id ? rb.fracture(id) : nullptr;
    if (!f) return false;
    // The piece of that body nearest the point.
    uint32_t best = 0;
    float bd = std::numeric_limits<float>::max();
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (rb.bodyOf(id, c) != body) continue;
        const glm::vec3 at = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::dot(at - point, at - point);
        if (d < bd) {
            bd = d;
            best = c;
        }
    }
    object = id;
    chunk = best;
    return true;
}

namespace {

// The widest side of a piece (object space).
float pieceSize(const RigidFracture::Chunk& c) {
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const glm::vec3& p : c.hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
}

uint64_t key(uint32_t object, uint32_t chunk) { return (uint64_t(object) << 32) | chunk; }

} // namespace

std::string PieceWear::materialOf(uint32_t object, uint32_t chunk) const {
    const RigidFracture* f = m_b.rigid().fracture(object);
    if (f && !f->materials.empty() && chunk < f->chunks.size()) return f->materials[std::min<size_t>(f->chunks[chunk].material, f->materials.size() - 1)].name;
    auto it = objectStuff.find(object);
    if (it != objectStuff.end()) return it->second;
    // A Lua breakable.box (or its crumbs): its material.
    std::string m = m_b.materialOf(object);
    return m.empty() ? std::string("stone") : m;
}

float PieceWear::worn(uint32_t object, uint32_t chunk) const {
    auto it = m_worn.find(key(object, chunk));
    return it == m_worn.end() ? 0.0f : it->second;
}

uint32_t PieceWear::crumble(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push) {
    RigidBreakables& rb = m_b.rigid();
    const RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return 0;
    const float size = pieceSize(f->chunks[chunk]);
    const uint32_t made = m_b.crumble(object, chunk, std::max(0.035f, size / 3.0f), spread, push);
    if (made) {
        auto it = objectStuff.find(object);
        if (it != objectStuff.end()) objectStuff[made] = it->second; // a pane's or a plank's crumbs are glass, wood
    }
    return made;
}

void PieceWear::add(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal,
                    std::vector<Broke>* broke) {
    RigidBreakables& rb = m_b.rigid();
    const RigidFracture* f = rb.fracture(object);
    if (!f || chunk >= f->chunks.size() || !rb.chunkPresent(object, chunk)) return;
    const std::string material = materialOf(object, chunk);
    const float tough = pieceToughness(material);
    if (tough <= 0.0f) return;
    // Brittle stuff gives way where it is hit, whatever the size of the piece:
    // a pane's piece is a big sheet, but a bullet through it cracks it there
    // (task 218-2: shots passed through a shop window and left it whole).
    const bool brittle = material == "glass" || material == "ice";
    const float vol = std::max(f->chunks[chunk].volume, 1e-6f);
    const float need = tough * scale * (brittle ? std::min(vol, 4.0e-4f) : vol);
    float& w = m_worn[key(object, chunk)];
    w += energy;
    if (w < need) return;
    const float left = w - need;
    m_worn.erase(key(object, chunk));
    // The bits spall off the face it was hit on, back the way the shot came,
    // and on through for what went through.
    Broke b;
    b.object = object;
    b.centre = glm::vec3(rb.chunkTransform(object, chunk) * glm::vec4(f->chunks[chunk].centre, 1.0f));
    b.left = left;
    b.material = material;
    const glm::vec3 push = normal * 1.5f + dir * std::min(4.0f, 0.5f + left * 0.0005f);
    if (!crumble(object, chunk, 1.2f, push)) {
        rb.takeChunk(object, chunk); // too small to cut again: it goes to dust
        b.dust = true;
    }
    if (broke) broke->push_back(b);
    // What was left over wears the pieces round it (a .50, a hammer driven on).
    if (left > 400.0f) {
        f = rb.fracture(object); // crumble may have moved things round
        if (!f) return;
        const float reach = std::clamp(0.12f + std::sqrt(left) * 0.0015f, 0.12f, 0.4f);
        std::vector<std::pair<uint32_t, float>> near;
        for (uint32_t k = 0; k < f->chunks.size(); ++k) {
            if (k == chunk || !rb.chunkPresent(object, k)) continue;
            const glm::vec3 at = glm::vec3(rb.chunkTransform(object, k) * glm::vec4(f->chunks[k].centre, 1.0f));
            const float d = glm::length(at - point);
            if (d < reach) near.emplace_back(k, d);
        }
        std::sort(near.begin(), near.end(), [](const auto& x, const auto& y) { return x.second < y.second; });
        if (near.size() > 6) near.resize(6);
        for (const auto& [k, d] : near) add(object, k, left * 0.5f * (1.0f - d / reach), point, dir, normal, broke);
    }
}

BulletHit bulletIntoBreakable(ScriptBreakables& breakables, PieceWear& wear, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& dir,
                              const glm::vec3& normal, float mass, float speed, const BulletDamage& tuning, bool strike) {
    BulletHit out;
    if (!breakablePieceAt(breakables.rigid(), body, point, out.object, out.chunk)) return out;
    out.piece = true;
    out.material = wear.materialOf(out.object, out.chunk);
    const float momentum = mass * speed;
    if (strike) out.jointsCut = breakables.rigid().strike(out.object, point, dir * (momentum * tuning.jointShare * tuning.damage), tuning.strikeRadius, speed);
    wear.add(out.object, out.chunk, 0.5f * mass * speed * speed * tuning.damage, point, dir, normal, &out.broke);
    return out;
}

} // namespace khy
