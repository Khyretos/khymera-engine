// Credit: built on AMD FEMFX, the finite-element soft body library (MIT, https://gpuopen.com/femfx/), vendored with our
// changes (docs/DEPENDENCIES.md, third_party/FEMFX/KHY_FORK.md). The cage, its held corners and the push are original
// (khy/VehicleCage.h, task 200 step 2); the scene set-up follows FemfxTissue.cpp.

#include "FemfxHandles.h"
#include "khy/Parse.h"
#include "khy/VehicleCage.h"

#if KHY_ENABLE_FEMFX

#include "khy/JigglePhysics.h"
#include "khy/Material.h"
#include "khy/SoftBodyLabScene.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace {

glm::vec3 toG(const AMD::FmVector3& v) { return { v.x, v.y, v.z }; }
AMD::FmVector3 toF(const glm::vec3& v) { return AMD::FmInitVector3(v.x, v.y, v.z); }

// One thread, every task run where it is handed out (as FemfxTissue): a few hundred corners.
int oneThread() { return 1; }
int workerZero() { return 0; }
void runNow(const char*, AMD::FmTaskFuncCallback func, void* data, int32_t begin, int32_t end) { func(data, begin, end); }
AMD::FmSyncEvent* newEvent() { return reinterpret_cast<AMD::FmSyncEvent*>(new int(0)); }
void dropEvent(AMD::FmSyncEvent* e) { delete reinterpret_cast<int*>(e); }
void waitNothing(AMD::FmSyncEvent*) {}
void markEvent(AMD::FmSyncEvent* e) { *reinterpret_cast<int*>(e) = 1; }

// A number from the environment, or `fallback` (tuning runs: KHY_VEHICLE_CAGE_E, KHY_VEHICLE_CAGE_YIELD).
float envNumber(const char* name, float fallback) {
    const char* e = std::getenv(name);
    const float v = e ? khy::toFloat(e) : 0.0f;
    return v > 0.0f ? v : fallback;
}

// How long a push holds the struck corners where it put them. FEMFX checks plasticity after each step's solve: a
// corner only moved there would be pulled most of the way back by the stiff implicit solve within that step, so the
// strain left would sit under yield and the metal would spring back whole (gate 3 on 5f6dd2289: dent -3.6e-07). Held
// for a few steps, the tets round them stay strained and creep turns the excess into plastic shape.
constexpr float kPressSeconds = 0.15f;

// The cage as FEMFX plastic finite elements, in a scene of its own with no gravity, its held corners pinned. A push
// moves the corners there (as the springs do) and holds them a moment (kPressSeconds): FEMFX takes the strain, and
// what is past yield stays.
class FemfxCage final : public CageSolver {
public:
    FemfxCage(const VehicleCage& cage, const VehicleCageOptions& o) : m_cage(cage), m_o(o), m_clock(std::max(o.stepHz, 10.0f), 4) {}
    ~FemfxCage() override { clear(); }
    FemfxCage(const FemfxCage&) = delete;
    FemfxCage& operator=(const FemfxCage&) = delete;
    const char* name() const override { return "femfx"; }

    bool start(std::string* why) {
        const uint32_t verts = static_cast<uint32_t>(m_cage.tets.vertices.size());
        AMD::FmSceneSetupParams sp;
        sp.maxTetMeshBuffers = 2;
        sp.maxTetMeshes = 2;
        sp.maxRigidBodies = 1;
        sp.maxDistanceContacts = 1024;
        sp.maxVolumeContacts = 256;
        sp.maxVolumeContactVerts = 2048;
        sp.maxDeformationConstraints = 16;
        sp.maxGlueConstraints = 1;
        sp.maxPlaneConstraints = 0;
        sp.maxRigidBodyAngleConstraints = 1;
        sp.maxBroadPhasePairs = 256;
        sp.maxRigidBodyBroadPhasePairs = 16;
        sp.maxSceneVerts = std::max<uint32_t>(1024, verts * 2);
        sp.maxTetMeshBufferFeatures = std::max<uint32_t>(4096, static_cast<uint32_t>(m_cage.tets.tets.size()) * 8);
        sp.numWorkerThreads = 1;
        sp.rigidBodiesExternal = false;
        sp.maxConstraintSolverDataSize = AMD::FmEstimateSceneConstraintSolverDataSize(sp);
        m_scene = AMD::FmCreateScene(sp);
        if (!m_scene) {
            if (why) *why = "FEMFX could not make a scene";
            return false;
        }
        AMD::FmTaskSystemCallbacks cb;
        cb.SetCallbacks(oneThread, workerZero, runNow, newEvent, dropEvent, waitNothing, markEvent);
        AMD::FmSetSceneTaskSystemCallbacks(m_scene, cb);
        m_host = std::make_unique<softlab::BareHost>(soft(m_scene));
        AMD::FmSceneControlParams control = AMD::FmGetSceneControlParams(*m_scene);
        control.gravityVector = AMD::FmInitVector3(0.0f);
        control.collisionPlanes.minX = control.collisionPlanes.minY = control.collisionPlanes.minZ = -FLT_MAX;
        control.collisionPlanes.maxX = control.collisionPlanes.maxY = control.collisionPlanes.maxZ = FLT_MAX;
        control.kRayleighMassDamping = std::max(m_o.damping, 0.0f);
        control.kRayleighStiffnessDamping = 0.0f;
        AMD::FmSetSceneControlParams(m_scene, control);
        AMD::FmSetGroupsCanCollide(m_scene, 1, 1, false); // the cage never meets itself: a dent does not fold through
        if (!build()) {
            if (why) *why = "FEMFX would not take the cage: " + m_host->lastError();
            return false;
        }
        return true;
    }

    void push(const std::vector<CagePush>& pushes) override {
        if (!m_handle) return;
        m_host->forEachPiece(m_handle, [&](SoftMesh& piece) {
            AMD::FmTetMesh& m = fm(piece);
            for (const CagePush& p : pushes) {
                if (p.corner >= m_toFemfx.size() || m_toFemfx[p.corner] == UINT32_MAX) continue;
                if (p.corner < m_cage.held.size() && m_cage.held[p.corner]) continue;
                const uint32_t v = m_toFemfx[p.corner];
                if (v >= AMD::FmGetNumVerts(m)) continue;
                const glm::vec3 at = clampToMade(p.corner, toG(AMD::FmGetVertPosition(m, v)) + p.push);
                AMD::FmSetVertPosition(m_scene, &m, v, toF(at));
                AMD::FmSetVertVelocity(m_scene, &m, v, AMD::FmInitVector3(0.0f));
                // Held there (kinematic: the solve leaves it) until the press ends in step().
                AMD::FmAddVertFlags(&m, v, FM_VERT_FLAG_KINEMATIC);
                if (std::find(m_pressed.begin(), m_pressed.end(), v) == m_pressed.end()) m_pressed.push_back(v);
            }
        });
        if (!m_pressed.empty()) m_pressLeft = kPressSeconds;
        m_moving = true;
        m_quiet = 0;
    }

    bool step(float dt, std::vector<glm::vec3>& now) override {
        if (m_moving && m_scene) {
            const int steps = m_clock.advance(dt);
            const float h = m_clock.step();
            for (int k = 0; k < steps; ++k) {
                AMD::FmUpdateScene(m_scene, h);
                if (!m_pressed.empty() && (m_pressLeft -= h) <= 0.0f) release();
            }
            if (steps > 0) {
                const float fastest = read();
                m_quiet = (fastest < 1e-3f && m_pressed.empty()) ? m_quiet + steps : 0;
                if (m_quiet >= 10) m_moving = false;
            }
        } else if (m_now.size() != m_cage.tets.vertices.size()) {
            read();
        }
        now = m_now;
        return m_moving;
    }

    void reset() override {
        if (m_handle) m_host->remove(m_handle);
        m_handle = 0;
        m_pressed.clear(); // the new mesh's corners are as made: none held
        m_pressLeft = 0.0f;
        build();
        m_moving = false;
        m_quiet = 0;
    }

private:
    // The press is over: the struck corners move freely again (the cage's held corners stay pinned).
    void release() {
        if (m_handle) {
            m_host->forEachPiece(m_handle, [&](SoftMesh& piece) {
                AMD::FmTetMesh& m = fm(piece);
                const uint32_t n = AMD::FmGetNumVerts(m);
                for (uint32_t v : m_pressed) {
                    if (v >= n) continue;
                    const uint32_t ours = AMD::FmGetVertIndex0(m, v);
                    if (ours < m_cage.held.size() && m_cage.held[ours]) continue;
                    AMD::FmRemoveVertFlags(&m, v, FM_VERT_FLAG_KINEMATIC);
                }
            });
        }
        m_pressed.clear();
        m_pressLeft = 0.0f;
    }

    glm::vec3 clampToMade(size_t corner, const glm::vec3& p) const {
        const glm::vec3 off = p - m_cage.tets.vertices[corner];
        const float len = glm::length(off);
        return (m_o.maxDepth > 0.0f && len > m_o.maxDepth) ? m_cage.tets.vertices[corner] + off * (m_o.maxDepth / len) : p;
    }

    bool build() {
        Material metal;
        metal.density = std::max(m_o.density, 1.0f);
        metal.stiffness = envNumber("KHY_VEHICLE_CAGE_E", m_o.femfxStiffness);
        metal.poissonsRatio = 0.3f;
        metal.fractureStressThreshold = 1.0e12f; // bends, never breaks (parts come off by khy/VehicleParts.h)
        metal.plasticYieldThreshold = envNumber("KHY_VEHICLE_CAGE_YIELD", m_o.femfxYield);
        metal.plasticCreep = std::clamp(m_o.femfxCreep, 0.0f, 1.0f);
        softlab::Host::SpawnOptions so;
        so.plastic = true;
        so.collisionGroup = 1;
        for (uint32_t v = 0; v < m_cage.held.size(); ++v)
            if (m_cage.held[v]) so.pinned.push_back(v);
        m_handle = m_host->spawn(m_cage.tets, metal, so);
        if (!m_handle) return false;
        // FEMFX may number the corners its own way: FmGetVertIndex0 says which of ours each one is.
        m_toFemfx.assign(m_cage.tets.vertices.size(), UINT32_MAX);
        m_host->forEachPiece(m_handle, [&](SoftMesh& piece) {
            AMD::FmTetMesh& m = fm(piece);
            AMD::FmEnableSleeping(m_scene, &m, false); // it is stepped only while it moves (step())
            const uint32_t n = AMD::FmGetNumVerts(m);
            for (uint32_t v = 0; v < n; ++v) {
                const uint32_t ours = AMD::FmGetVertIndex0(m, v);
                if (ours < m_toFemfx.size()) m_toFemfx[ours] = v;
            }
        });
        m_now = m_cage.tets.vertices;
        return true;
    }

    // The corners now (into m_now, clamped to maxDepth as drawn); returns the fastest one's speed.
    float read() {
        float fastest = 0.0f;
        if (m_now.size() != m_cage.tets.vertices.size()) m_now = m_cage.tets.vertices;
        if (!m_handle) return 0.0f;
        m_host->forEachPiece(m_handle, [&](SoftMesh& piece) {
            const AMD::FmTetMesh& m = fm(piece);
            const uint32_t n = AMD::FmGetNumVerts(m);
            for (size_t c = 0; c < m_toFemfx.size(); ++c) {
                const uint32_t v = m_toFemfx[c];
                if (v >= n) continue;
                m_now[c] = clampToMade(c, toG(AMD::FmGetVertPosition(m, v)));
                fastest = std::max(fastest, glm::length(toG(AMD::FmGetVertVelocity(m, v))));
            }
        });
        return fastest;
    }

    void clear() {
        if (m_host && m_handle) m_host->remove(m_handle);
        m_handle = 0;
        m_host.reset();
        if (m_scene) AMD::FmDestroyScene(m_scene);
        m_scene = nullptr;
    }

    VehicleCage m_cage;
    VehicleCageOptions m_o;
    JiggleClock m_clock;
    AMD::FmScene* m_scene = nullptr;
    std::unique_ptr<softlab::BareHost> m_host;
    softlab::Host::Handle m_handle = 0;
    std::vector<uint32_t> m_toFemfx; // our corner -> FEMFX's vertex
    std::vector<glm::vec3> m_now;
    std::vector<uint32_t> m_pressed; // FEMFX vertices a push holds (kinematic) until the press ends
    float m_pressLeft = 0.0f;        // seconds of the press still to go
    bool m_moving = false;
    int m_quiet = 0;
};

} // namespace

std::unique_ptr<CageSolver> makeFemfxCage(const VehicleCage& cage, const VehicleCageOptions& options, std::string* why) {
    if (cage.empty()) {
        if (why) *why = "no cage";
        return nullptr;
    }
    auto c = std::make_unique<FemfxCage>(cage, options);
    if (!c->start(why)) return nullptr;
    return c;
}

} // namespace khy

#else

namespace khy {

std::unique_ptr<CageSolver> makeFemfxCage(const VehicleCage&, const VehicleCageOptions&, std::string* why) {
    if (why) *why = "this build has no FEMFX (KHY_ENABLE_FEMFX off)";
    return nullptr;
}

} // namespace khy

#endif // KHY_ENABLE_FEMFX
