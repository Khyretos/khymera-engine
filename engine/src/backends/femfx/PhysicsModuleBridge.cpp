// PhysicsModule's side of the FEMFX <-> Jolt bridge (khy/PhysicsBridge.h,
// docs/PHYSICS_BRIDGE.md): external boxes as kinematic FEMFX rigid
// bodies, and the momentum FEMFX's contacts gave them, measured from the
// velocity change of the vertices touching them.

#include "FemfxTypes.h"

#if KHY_ENABLE_FEMFX

#include "khy/Log.h"

#include <algorithm>

namespace khy {

namespace {
glm::vec3 toG(const AMD::FmVector3& v) { return glm::vec3(v.x, v.y, v.z); }
AMD::FmVector3 toF(const glm::vec3& v) { return AMD::FmInitVector3(v.x, v.y, v.z); }
// Vertices this close to a box's surface (or inside it) count as touching.
constexpr float kContactSkin = 0.03f;
} // namespace

void PhysicsModule::setExternalBoxes(const std::vector<BridgeBox>& boxes) {
    if (!fm(m_scene)) return;
    // Gone: out of the scene.
    for (auto it = m_external.begin(); it != m_external.end();) {
        const bool listed = std::any_of(boxes.begin(), boxes.end(), [&](const BridgeBox& b) { return b.key == it->first; });
        if (listed) { ++it; continue; }
        AMD::FmRemoveRigidBodyFromScene(fm(m_scene), it->second.id);
        AMD::FmDestroyRigidBody(fm(it->second.body));
        it = m_external.erase(it);
    }
    for (const BridgeBox& b : boxes) {
        AMD::FmRigidBodyState st;
        st.pos = toF(b.center);
        st.quat = AMD::FmInitQuat(b.rotation.x, b.rotation.y, b.rotation.z, b.rotation.w);
        st.vel = toF(b.velocity);
        st.angVel = toF(b.angularVelocity);
        auto it = m_external.find(b.key);
        if (it != m_external.end()) {
            // A box that changed size (a character crouching) is rebuilt.
            if (glm::any(glm::greaterThan(glm::abs(it->second.box.halfExtents - b.halfExtents), glm::vec3(1e-4f)))) {
                AMD::FmRemoveRigidBodyFromScene(fm(m_scene), it->second.id);
                AMD::FmDestroyRigidBody(fm(it->second.body));
                m_external.erase(it);
            } else {
                // FmSetState wakes the island it touches, so a proxy that hasn't moved isn't set again: pieces resting
                // on a still Jolt floor or wall can fall asleep. Set every step, a stone box on the yard floor stayed
                // awake, its resting stress crept past the armed threshold and it fell apart by itself (G391).
                const BridgeBox& was = it->second.box;
                constexpr float kStill = 1e-5f;
                const bool still = glm::all(glm::lessThan(glm::abs(was.center - b.center), glm::vec3(kStill))) &&
                                   glm::all(glm::lessThan(glm::abs(glm::vec4(was.rotation.x - b.rotation.x, was.rotation.y - b.rotation.y,
                                                                                 was.rotation.z - b.rotation.z, was.rotation.w - b.rotation.w)),
                                                          glm::vec4(kStill))) &&
                                   glm::length(b.velocity) < kStill && glm::length(b.angularVelocity) < kStill &&
                                   glm::length(was.velocity) < kStill && glm::length(was.angularVelocity) < kStill;
                it->second.box = b;
                if (still) continue;
                AMD::FmSetState(fm(m_scene), fm(it->second.body), st);
                continue;
            }
        }
        if (m_external.size() >= kMaxExternalBoxes) {
            if (!m_warnedExternalCap) {
                m_warnedExternalCap = true;
                log::get(name())->warn("external boxes: more than {}; the rest are left out of FEMFX", kMaxExternalBoxes);
            }
            continue;
        }
        AMD::FmRigidBodySetupParams params;
        params.state = st;
        params.halfDimX = b.halfExtents.x;
        params.halfDimY = b.halfExtents.y;
        params.halfDimZ = b.halfExtents.z;
        params.isKinematic = true;
        params.collisionGroup = static_cast<uint8_t>(kExternalCollisionGroup);
        AMD::FmRigidBody* body = AMD::FmCreateRigidBody(params);
        if (!body) continue;
        ExternalProxy proxy;
        proxy.body = soft(body);
        proxy.id = AMD::FmAddRigidBodyToScene(fm(m_scene), body);
        AMD::FmEnableSleeping(fm(m_scene), body, true); // let pieces resting on it sleep
        proxy.box = b;
        m_external.emplace(b.key, proxy);
    }
}

void PhysicsModule::destroyExternalProxies() {
    for (auto& [key, proxy] : m_external) {
        if (fm(m_scene)) AMD::FmRemoveRigidBodyFromScene(fm(m_scene), proxy.id);
        AMD::FmDestroyRigidBody(fm(proxy.body));
    }
    m_external.clear();
    m_externalSamples.clear();
    m_externalOrder.clear();
}

void PhysicsModule::pieceBounds(std::vector<std::pair<glm::vec3, glm::vec3>>& out, bool awakeOnly) const {
    for (const auto& [handle, obj] : m_objects) {
        const uint32_t n = AMD::FmGetNumTetMeshes(*obj->tetMeshBuffer);
        for (uint32_t m = 0; m < n; ++m) {
            const AMD::FmTetMesh* piece = AMD::FmGetTetMesh(*obj->tetMeshBuffer, m);
            if (!piece || (awakeOnly && AMD::FmIsTetMeshSleeping(*piece))) continue;
            out.emplace_back(toG(AMD::FmGetMinPosition(*piece)), toG(AMD::FmGetMaxPosition(*piece)));
        }
    }
}

// Before the step: the velocities of the awake vertices near each
// movable proxy (the step's velocity change is what measures the push).
void PhysicsModule::sampleExternalContacts() {
    m_externalOrder.clear();
    m_externalSamples.clear();
    for (const auto& [key, proxy] : m_external) {
        if (!proxy.box.movable) continue;
        glm::vec3 lo, hi;
        boxBounds(proxy.box, lo, hi);
        lo -= glm::vec3(kContactSkin * 4.0f);
        hi += glm::vec3(kContactSkin * 4.0f);
        std::vector<ExternalSample> samples;
        for (const auto& [handle, obj] : m_objects) {
            const uint32_t n = AMD::FmGetNumTetMeshes(*obj->tetMeshBuffer);
            for (uint32_t m = 0; m < n; ++m) {
                const AMD::FmTetMesh* piece = AMD::FmGetTetMesh(*obj->tetMeshBuffer, m);
                if (!piece || AMD::FmIsTetMeshSleeping(*piece)) continue;
                if (!boundsOverlap(lo, hi, toG(AMD::FmGetMinPosition(*piece)), toG(AMD::FmGetMaxPosition(*piece)))) continue;
                const uint32_t verts = AMD::FmGetNumVerts(*piece);
                for (uint32_t v = 0; v < verts; ++v) {
                    const glm::vec3 p = toG(AMD::FmGetVertPosition(*piece, v));
                    if (!boundsOverlap(lo, hi, p, p)) continue;
                    samples.push_back({ soft(piece), v, toG(AMD::FmGetVertVelocity(*piece, v)) });
                }
            }
        }
        if (samples.empty()) continue;
        m_externalOrder.push_back(key);
        m_externalSamples.push_back(std::move(samples));
    }
}

// After the step: which of those vertices were pushed out by the box.
void PhysicsModule::measureExternalContacts(float dt) {
    m_externalImpulses.clear();
    if (m_externalOrder.empty()) return;
    const glm::vec3 gravity = toG(AMD::FmGetSceneControlParams(*fm(m_scene)).gravityVector);
    std::vector<BridgeVertex> verts;
    for (size_t i = 0; i < m_externalOrder.size(); ++i) {
        auto it = m_external.find(m_externalOrder[i]);
        if (it == m_external.end()) continue;
        verts.clear();
        for (const ExternalSample& s : m_externalSamples[i]) {
            // A piece that split during the step renumbers its vertices:
            // skip what no longer exists (one noisy step at worst).
            if (s.vert >= AMD::FmGetNumVerts(*fm(s.mesh))) continue;
            BridgeVertex v;
            v.position = toG(AMD::FmGetVertPosition(*fm(s.mesh), s.vert));
            v.deltaVelocity = toG(AMD::FmGetVertVelocity(*fm(s.mesh), s.vert)) - s.velocity;
            v.mass = AMD::FmGetVertMass(*fm(s.mesh), s.vert);
            verts.push_back(v);
        }
        ExternalImpulse e;
        e.key = it->first;
        e.impulse = boxContactImpulse(it->second.box, verts, gravity, dt, kContactSkin, &e.point);
        if (glm::dot(e.impulse, e.impulse) > 1e-12f) m_externalImpulses.push_back(e);
    }
    m_externalOrder.clear();
    m_externalSamples.clear();
}

} // namespace khy

#endif // KHY_ENABLE_FEMFX
