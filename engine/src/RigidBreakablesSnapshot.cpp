// Credit: see khy/BreakableBake.h.

// RigidBreakables::snapshot / restore: a breakable as it lies, kept and rebuilt (G331, a baked wreck: khy/BreakableBake.h).
#include "khy/RigidBreakables.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace khy {

bool RigidBreakables::snapshot(ObjectId id, Snapshot& out, bool keepJointIds) const {
    const auto it = m_objects.find(id);
    if (it == m_objects.end()) return false;
    const Object& o = it->second;
    out = Snapshot{};
    out.fracture = o.fracture;
    out.options = o.options;
    out.rotation = o.rotation;
    out.placedAt = o.placedAt;
    out.strengthScale = o.strengthScale;
    out.roots = o.roots;
    out.rootBonds = o.rootBonds;
    out.rootOf = o.rootOf;
    out.fractureSeed = o.fractureSeed;
    out.bodies.reserve(o.bodies.size());
    for (const Piece& p : o.bodies) {
        Snapshot::Body b;
        b.chunks = p.chunks;
        const glm::mat4 t = m_world.transform(p.body); // object space -> world (makeBody places the object's origin)
        b.position = glm::vec3(t[3]);
        b.rotation = glm::normalize(glm::quat_cast(glm::mat3(t)));
        b.fixed = p.fixed;
        b.asBuilt = p.asBuilt;
        out.bodies.push_back(std::move(b));
    }
    for (const Object::Joint& j : o.joints) {
        if (j.dead) continue; // let go: not one still holding
        JointInfo info = j.info;
        if (!keepJointIds) info.id = 0;
        info.object = 0;
        out.joints.push_back(std::move(info));
        out.jointBonds.push_back(j.bonds);
    }
    return true;
}

RigidBreakables::ObjectId RigidBreakables::madeFrom(ObjectId id) const {
    const auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.from;
}

RigidBreakables::ObjectId RigidBreakables::restore(const Snapshot& s, const glm::vec3& offset, ObjectId from, std::string* why, ObjectId as) {
    auto fail = [why](const std::string& reason) -> ObjectId {
        if (why) *why = reason;
        return 0;
    };
    const RigidFracture& f = s.fracture;
    const size_t chunks = f.chunks.size();
    if (chunks == 0) return fail("it has no pieces");
    if (s.roots == 0 || s.roots > chunks || s.rootBonds > f.bonds.size()) return fail("its first pieces and bonds do not match its pieces");
    for (const RigidFracture::Bond& b : f.bonds)
        if (b.a >= chunks || b.b >= chunks) return fail("a bond joins a piece it does not have");
    std::vector<uint8_t> seen(chunks, 0);
    for (const Snapshot::Body& b : s.bodies) {
        if (b.chunks.empty()) return fail("a body has no pieces");
        for (uint32_t c : b.chunks) {
            if (c >= chunks) return fail("a body names piece " + std::to_string(c) + " of " + std::to_string(chunks));
            if (seen[c]++) return fail("piece " + std::to_string(c) + " is in two bodies");
        }
    }
    if (s.joints.size() != s.jointBonds.size()) return fail("its joints and their bonds do not match");
    for (const auto& bonds : s.jointBonds)
        for (uint32_t k : bonds)
            if (k >= s.rootBonds) return fail("a joint names a bond it does not have");

    Object o;
    o.fracture = f;
    o.options = s.options;
    o.rotation = glm::normalize(s.rotation);
    o.placedAt = s.placedAt + offset;
    o.strengthScale = s.strengthScale;
    o.roots = s.roots;
    o.rootBonds = s.rootBonds;
    o.rootOf = s.rootOf;
    if (o.rootOf.size() != chunks) { // an older file: every piece its own root (cut pieces then carry nothing)
        o.rootOf.resize(chunks);
        for (uint32_t c = 0; c < chunks; ++c) o.rootOf[c] = c < s.roots ? c : 0;
    }
    for (uint32_t& r : o.rootOf) r = std::min(r, s.roots - 1);
    o.fractureSeed = s.fractureSeed;
    o.from = from;
    if (o.fracture.bondsOfChunk.size() != chunks) { // rebuilt rather than trusted: every bond listed at both its pieces
        o.fracture.bondsOfChunk.assign(chunks, {});
        for (uint32_t k = 0; k < o.fracture.bonds.size(); ++k) {
            o.fracture.bondsOfChunk[o.fracture.bonds[k].a].push_back(k);
            o.fracture.bondsOfChunk[o.fracture.bonds[k].b].push_back(k);
        }
    }
    // In its own place (as): the old one goes first, its id and its joints' ids are kept.
    if (as) remove(as);
    const ObjectId id = as ? as : m_next++;
    for (size_t i = 0; i < s.joints.size(); ++i) {
        Object::Joint j;
        j.info = s.joints[i];
        const bool keep = as && j.info.id != 0 && j.info.id < m_nextJoint && !m_jointObject.count(j.info.id);
        j.info.id = keep ? j.info.id : m_nextJoint++;
        j.info.object = id;
        j.info.point += offset;
        j.bonds = s.jointBonds[i];
        m_jointObject[j.info.id] = id; // removeJoint and unjoint find it (a restored wreck's joints were not listed)
        o.joints.push_back(std::move(j));
        // Indexed as addJoint does: their strength goes on the bonds they sit on (a restored wreck's nails held nothing).
        indexJoint(o, uint32_t(o.joints.size() - 1));
    }
    if (o.options.structural) buildStress(o, o.rotation); // joints first: they add to the bonds' limits
    float vol = 0.0f;
    for (const RigidFracture::Chunk& c : o.fracture.chunks) vol += c.volume;
    const float piece = std::cbrt(std::max(vol / float(chunks), 1e-6f));
    o.radius = o.options.radius > 0.0f ? o.options.radius : 3.0f * piece;
    for (const Snapshot::Body& b : s.bodies) {
        const BodyId body = makeBody(o, b.chunks, b.position + offset, glm::normalize(b.rotation), glm::vec3(0.0f), glm::vec3(0.0f), b.fixed);
        if (body == RigidWorld::kNoBody) {
            for (const Piece& p : o.bodies) {
                m_owner.erase(p.body);
                m_world.remove(p.body);
            }
            return fail("the physics world is full");
        }
        o.bodies.push_back({ body, b.chunks, m_time, b.fixed });
        o.bodies.back().asBuilt = b.asBuilt;
        if (countsAsDebris(o.bodies.back())) ++m_debris;
        o.bodies.back().rubble = m_world.isDebris(body);
        m_owner[body] = id;
    }
    reindex(o);
    o.boxOf(0);
    // Asleep where it lies, the weight solver holding off until a bond breaks again (sleep()).
    for (const Piece& p : o.bodies) m_world.sleep(p.body);
    o.stressHeldAt = o.fracture.brokenCount();
    o.stressPending = false;
    m_objects.emplace(id, std::move(o));
    return id;
}

} // namespace khy
