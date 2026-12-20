// Steering a whole FEMFX object from game code (PhysicsModule.h, "Steering
// a whole object"): where it is, kicks and spin through its vertices'
// velocities, moving it and putting it back to its rest shape. Written for
// the tennis ball (games/tennis), general for any ball or prop a game
// throws around itself.

#include "FemfxTypes.h"

#include <algorithm>

#include <vector>

#if KHY_ENABLE_FEMFX

namespace khy {

namespace {
glm::vec3 toG(const AMD::FmVector3& v) { return glm::vec3(v.x, v.y, v.z); }
AMD::FmVector3 toF(const glm::vec3& v) { return AMD::FmInitVector3(v.x, v.y, v.z); }
} // namespace

// Every piece of an object: its own pieces, or a breakable's parts.
template <typename Fn>
void PhysicsModule::forEachPiece(ObjectHandle handle, Fn&& fn) const {
    auto bit = m_breakables.find(handle);
    if (bit != m_breakables.end()) {
        for (ObjectHandle p : bit->second.parts) forEachPiece(p, fn);
        return;
    }
    auto it = m_objects.find(handle);
    if (it == m_objects.end()) return;
    const uint32_t numPieces = AMD::FmGetNumTetMeshes(*it->second->tetMeshBuffer);
    for (uint32_t m = 0; m < numPieces; ++m)
        if (AMD::FmTetMesh* piece = AMD::FmGetTetMesh(*it->second->tetMeshBuffer, m)) fn(*piece);
}

void PhysicsModule::forEachTetMesh(ObjectHandle handle, const std::function<void(SoftMesh&)>& fn) const {
    if (fn) forEachPiece(handle, [&fn](AMD::FmTetMesh& piece) { fn(soft(piece)); });
}

void PhysicsModule::setGroupsCanCollide(uint32_t a, uint32_t b, bool collide) {
    if (fm(m_scene) && a < 32 && b < 32) AMD::FmSetGroupsCanCollide(fm(m_scene), a, b, collide);
}

std::vector<PhysicsModule::ObjectView> PhysicsModule::objectsView() const {
    std::vector<ObjectView> out;
    out.reserve(m_objects.size());
    for (const auto& [handle, obj] : m_objects) {
        if (!obj) continue;
        ObjectView v;
        v.handle = handle;
        v.material = obj->material;
        v.color = obj->color;
        v.asleep = obj->asleep;
        v.faces = static_cast<uint32_t>(obj->cpuVerts.size() / 3);
        v.pieces = pieceCount(handle);
        if (obj->viewVersion != obj->cpuVersion) {
            obj->viewVersion = obj->cpuVersion;
            obj->viewLo = obj->viewHi = glm::vec3(0.0f);
            if (!obj->cpuVerts.empty()) {
                obj->viewLo = glm::vec3(1e30f);
                obj->viewHi = glm::vec3(-1e30f);
                for (const Vertex& p : obj->cpuVerts) {
                    obj->viewLo = glm::min(obj->viewLo, p.position);
                    obj->viewHi = glm::max(obj->viewHi, p.position);
                }
            }
        }
        v.lo = obj->viewLo;
        v.hi = obj->viewHi;
        out.push_back(v);
    }
    std::sort(out.begin(), out.end(), [](const ObjectView& a, const ObjectView& b) { return a.handle < b.handle; });
    return out;
}

bool PhysicsModule::objectMotion(ObjectHandle handle, glm::vec3& center, glm::vec3& velocity) const {
    glm::vec3 c(0.0f), v(0.0f);
    float total = 0.0f;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        if (n == 0) return;
        // Pieces weighted by their vertex count (close enough to their mass
        // for a centre; a ball is one piece anyway).
        const float w = static_cast<float>(n);
        c += toG(AMD::FmGetCenterOfMass(piece)) * w;
        glm::vec3 sum(0.0f);
        for (uint32_t i = 0; i < n; ++i) sum += toG(AMD::FmGetVertVelocity(piece, i));
        v += sum;
        total += w;
    });
    if (total <= 0.0f) return false;
    center = c / total;
    velocity = v / total;
    return true;
}

int PhysicsModule::offBalanceSleepers(float* worstMetres, int* sleeping) const {
    int off = 0, asleep = 0;
    float worst = 0.0f;
    std::vector<glm::vec2> foot, hull;
    for (const auto& [handle, obj] : m_objects) {
        if (!obj || obj->breakable == kInvalidHandle || !obj->tetMesh || !AMD::FmIsTetMeshSleeping(*obj->tetMesh)) continue;
        // G909 round 3 (Windows c3abab003: "4 of 6 ... worst 104.1 cm" while the glass stood upright and whole): a breakable
        // that never broke is no broken piece; it may stand in a frame or on a part of its own, not on its lowest points.
        if (const auto b = m_breakables.find(obj->breakable); b != m_breakables.end() && b->second.breaks == 0) continue;
        const AMD::FmTetMesh& mesh = *obj->tetMesh;
        const uint32_t n = AMD::FmGetNumVerts(mesh);
        if (n < 4) continue;
        ++asleep;
        // What it stands on: its vertices within 2 cm of its lowest point, seen from above.
        float low = 1e30f;
        for (uint32_t i = 0; i < n; ++i) low = std::min(low, toG(AMD::FmGetVertPosition(mesh, i)).y);
        foot.clear();
        for (uint32_t i = 0; i < n; ++i)
            if (const glm::vec3 v = toG(AMD::FmGetVertPosition(mesh, i)); v.y < low + 0.02f) foot.push_back({ v.x, v.z });
        // Its convex outline (Andrew's monotone chain), then how far the centre of mass is outside it.
        std::sort(foot.begin(), foot.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        hull.assign(2 * foot.size(), glm::vec2(0.0f));
        size_t k = 0;
        auto cross = [](const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
        for (size_t i = 0; i < foot.size(); ++i) {
            while (k >= 2 && cross(hull[k - 2], hull[k - 1], foot[i]) <= 0.0f) --k;
            hull[k++] = foot[i];
        }
        for (size_t i = foot.size() - 1, t = k + 1; i-- > 0;) {
            while (k >= t && cross(hull[k - 2], hull[k - 1], foot[i]) <= 0.0f) --k;
            hull[k++] = foot[i];
        }
        hull.resize(k > 1 ? k - 1 : k);
        const glm::vec3 c3 = toG(AMD::FmGetCenterOfMass(mesh));
        const glm::vec2 c(c3.x, c3.z);
        bool inside = hull.size() >= 3;
        float dist = 1e30f;
        for (size_t i = 0; i < hull.size(); ++i) {
            const glm::vec2 a = hull[i], b = hull[(i + 1) % hull.size()];
            if (hull.size() >= 3 && cross(a, b, c) < 0.0f) inside = false;
            const glm::vec2 ab = b - a;
            const float l2 = glm::dot(ab, ab);
            const float t = l2 > 0.0f ? std::clamp(glm::dot(c - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
            dist = std::min(dist, glm::length(c - (a + t * ab)));
        }
        if (hull.size() == 1) dist = glm::length(c - hull[0]);
        // Standing on a point or an edge with its centre beside it, by more than 2 cm: it can't rest like that on its own.
        if (!inside && dist > 0.02f) {
            ++off;
            worst = std::max(worst, dist);
        }
    }
    if (worstMetres) *worstMetres = worst;
    if (sleeping) *sleeping = asleep;
    return off;
}

std::vector<PhysicsModule::PieceState> PhysicsModule::pieceStates(ObjectHandle handle) const {
    std::vector<PieceState> out;
    const bool asleep = isObjectAsleep(handle);
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        if (n == 0) return;
        PieceState st;
        glm::vec3 sum(0.0f);
        for (uint32_t i = 0; i < n; ++i) {
            sum += toG(AMD::FmGetVertVelocity(piece, i));
            st.mass += AMD::FmGetVertMass(piece, i);
        }
        st.center = toG(AMD::FmGetCenterOfMass(piece));
        st.velocity = sum / static_cast<float>(n);
        st.radius = 0.5f * glm::length(toG(AMD::FmGetMaxPosition(piece)) - toG(AMD::FmGetMinPosition(piece)));
        st.asleep = asleep;
        out.push_back(st);
    });
    // Pieces handed over to the rigid-body world as rubble: where it last put them (setRubbleTransform), their mass
    // at handoff. Their speed is the rigid world's to know: 0 here, and never asleep (resting lists them).
    if (auto bit = m_breakables.find(handle); bit != m_breakables.end())
        for (ObjectHandle piece : bit->second.rubble)
            if (auto rit = m_rubble.find(piece); rit != m_rubble.end()) {
                PieceState st;
                st.center = rit->second.position;
                st.mass = rit->second.mass;
                st.radius = 0.5f * rit->second.size;
                out.push_back(st);
            }
    // Still whole (a breakable's baked parts all glued together): one piece, as on Jolt, not one entry per part.
    if (out.size() > 1 && pieceCount(handle) <= 1) {
        PieceState whole;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const PieceState& p : out) {
            whole.mass += p.mass;
            whole.center += p.center * p.mass;
            whole.velocity += p.velocity * p.mass;
            lo = glm::min(lo, p.center - glm::vec3(p.radius));
            hi = glm::max(hi, p.center + glm::vec3(p.radius));
        }
        if (whole.mass > 0.0f) {
            whole.center /= whole.mass;
            whole.velocity /= whole.mass;
        }
        whole.radius = 0.5f * glm::length(hi - lo) / 1.7320508f; // the bounds' half size, not its corner
        whole.asleep = asleep;
        out.assign(1, whole);
    }
    return out;
}

void PhysicsModule::changeVertexVelocities(ObjectHandle handle,
                                           const std::function<glm::vec3(const glm::vec3& position, const glm::vec3& velocity)>& change) {
    if (!fm(m_scene) || !change) return;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        for (uint32_t i = 0; i < n; ++i) {
            if (AMD::FmGetVertFlags(piece, i) & FM_VERT_FLAG_KINEMATIC) continue; // pinned
            AMD::FmSetVertVelocity(fm(m_scene), &piece, i, toF(change(toG(AMD::FmGetVertPosition(piece, i)), toG(AMD::FmGetVertVelocity(piece, i)))));
        }
    });
}

void PhysicsModule::moveVertices(ObjectHandle handle, const std::function<glm::vec3(const glm::vec3& position)>& move) {
    if (!fm(m_scene) || !move) return;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        for (uint32_t i = 0; i < n; ++i) AMD::FmSetVertPosition(fm(m_scene), &piece, i, toF(move(toG(AMD::FmGetVertPosition(piece, i)))));
    });
}

void PhysicsModule::sleepObject(ObjectHandle handle) {
    if (!fm(m_scene)) return;
    std::vector<uint32_t> ids;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        if (!AMD::FmIsTetMeshSleeping(piece)) ids.push_back(AMD::FmGetObjectId(piece));
    });
    if (!ids.empty()) AMD::FmCreateSleepingIsland(fm(m_scene), ids.data(), static_cast<uint32_t>(ids.size()), nullptr, 0);
}

void PhysicsModule::translateObject(ObjectHandle handle, const glm::vec3& delta) {
    if (!fm(m_scene)) return;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        for (uint32_t i = 0; i < n; ++i) AMD::FmSetVertPosition(fm(m_scene), &piece, i, toF(toG(AMD::FmGetVertPosition(piece, i)) + delta));
    });
}

void PhysicsModule::resetObject(ObjectHandle handle, const glm::vec3& center, const glm::vec3& velocity) {
    if (!fm(m_scene)) return;
    forEachPiece(handle, [&](AMD::FmTetMesh& piece) {
        const uint32_t n = AMD::FmGetNumVerts(piece);
        if (n == 0) return;
        glm::vec3 rest(0.0f);
        for (uint32_t i = 0; i < n; ++i) rest += toG(AMD::FmGetVertRestPosition(piece, i));
        rest /= static_cast<float>(n);
        AMD::FmResetFromRestPositions(fm(m_scene), &piece, AMD::FmMatrix3::identity(), toF(center - rest), toF(velocity));
    });
}

} // namespace khy

#endif // KHY_ENABLE_FEMFX
