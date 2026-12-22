// Credit: built on AMD FEMFX, the finite-element soft body library (MIT, https://gpuopen.com/femfx/), vendored with our
// changes (docs/DEPENDENCIES.md, third_party/FEMFX/KHY_FORK.md). The dome, its drive and the parameter mapping are
// original (khy/JiggleTissue.h, G262 r2).

#include "FemfxHandles.h"
#include "khy/Parse.h"
#include "khy/JiggleTissue.h"

#if KHY_ENABLE_FEMFX

#include "khy/JigglePhysics.h"
#include "khy/Material.h"
#include "khy/Profiler.h"
#include "khy/SoftBodyLabScene.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr float kTeleport = 1.5f;    // m a part's middle may move in one frame before the scene is built again
constexpr int kCellsAcross = 4;      // the dome's grid: cells across, up and out (aspect within FEMFX's tet check)
constexpr int kCellsOut = 3;

glm::vec3 toG(const AMD::FmVector3& v) { return { v.x, v.y, v.z }; }
AMD::FmVector3 toF(const glm::vec3& v) { return AMD::FmInitVector3(v.x, v.y, v.z); }

float eased(float x, float travel) { return travel > 0.0f ? travel * std::tanh(x / travel) : 0.0f; }

// G262 r3c: the share of the ball formula's Young's modulus the tet dome gets (see build()). Gate 31 sweep on a96545f02
// (JiggleTissue.SoftBodiesLagAndComeBack, throw mm after a dead stop from 3 m/s): 0.03/0.1/0.3 -> 0.0, 0.5 -> 0.7,
// 0.7 -> 1.6, 1 -> 19.3 (Jolt 21.8) [proven]. So Poisson 0.4 -> 0.3 alone took the throw from 1.2 to 19.3 mm (the tets were
// locking), and the full modulus is right. Softer collapsed because the damping stayed set for the stiffer body:
// Rayleigh mass damping 2 zeta omega with omega from hz, while the body's own omega goes with sqrt(share): at 0.1 it ran
// ~3x over critical and crept back without a throw (25 mm still out after 3 s at 0.03) [theory, fits every point].
// build() now scales the damping by sqrt(share), so a sweep below 1 keeps zeta.
constexpr float kFemfxSoft = 1.0f;

// kFemfxSoft, or KHY_TISSUE_FEMFX_SOFT (0.01-1) for a sweep.
float femfxSoftness() {
    static const float s = [] {
        const char* e = std::getenv("KHY_TISSUE_FEMFX_SOFT");
        const float v = e ? khy::toFloat(e) : 0.0f;
        return v > 0.0f ? std::clamp(v, 0.01f, 1.0f) : kFemfxSoft;
    }();
    return s;
}

// One thread, every task run where it is handed out (as the soft-body lab's test does): a few hundred tets per body.
int oneThread() { return 1; }
int workerZero() { return 0; }
void runNow(const char*, AMD::FmTaskFuncCallback func, void* data, int32_t begin, int32_t end) { func(data, begin, end); }
AMD::FmSyncEvent* newEvent() { return reinterpret_cast<AMD::FmSyncEvent*>(new int(0)); }
void dropEvent(AMD::FmSyncEvent* e) { delete reinterpret_cast<int*>(e); }
void waitNothing(AMD::FmSyncEvent*) {} // everything already ran inline
void markEvent(AMD::FmSyncEvent* e) { *reinterpret_cast<int*>(e) = 1; }

// The dome: a grid of cells across x, up y and out z over the part's box, cells whose middle lies in the half
// ellipsoid standing on the box's back face kept, six tets a cell (PhysicsModule::buildGridBox's split, which FEMFX
// takes). `held`: the vertices of the back face.
TetMeshData buildDome(const glm::vec3& half, std::vector<uint32_t>& held) {
    TetMeshData grid;
    const glm::ivec3 cells(kCellsAcross, kCellsAcross, kCellsOut);
    auto index = [&](int x, int y, int z) { return static_cast<uint32_t>((z * (cells.y + 1) + y) * (cells.x + 1) + x); };
    for (int z = 0; z <= cells.z; ++z)
        for (int y = 0; y <= cells.y; ++y)
            for (int x = 0; x <= cells.x; ++x)
                grid.vertices.push_back(glm::vec3((static_cast<float>(x) / static_cast<float>(cells.x) - 0.5f) * 2.0f * half.x,
                                                  (static_cast<float>(y) / static_cast<float>(cells.y) - 0.5f) * 2.0f * half.y,
                                                  (static_cast<float>(z) / static_cast<float>(cells.z) - 0.5f) * 2.0f * half.z));
    for (int cz = 0; cz < cells.z; ++cz)
        for (int cy = 0; cy < cells.y; ++cy)
            for (int cx = 0; cx < cells.x; ++cx) {
                const glm::vec3 mid = 0.5f * (grid.vertices[index(cx, cy, cz)] + grid.vertices[index(cx + 1, cy + 1, cz + 1)]);
                const glm::vec3 e(mid.x / half.x, mid.y / half.y, (mid.z + half.z) / (2.0f * half.z));
                if (glm::dot(e, e) > 1.15f) continue;
                const uint32_t v0 = index(cx, cy, cz), v1 = index(cx + 1, cy, cz), v2 = index(cx + 1, cy + 1, cz), v3 = index(cx, cy + 1, cz);
                const uint32_t v4 = index(cx, cy, cz + 1), v5 = index(cx + 1, cy, cz + 1), v6 = index(cx + 1, cy + 1, cz + 1),
                               v7 = index(cx, cy + 1, cz + 1);
                grid.tets.push_back({ v0, v1, v2, v6 });
                grid.tets.push_back({ v0, v2, v3, v6 });
                grid.tets.push_back({ v0, v3, v7, v6 });
                grid.tets.push_back({ v0, v7, v4, v6 });
                grid.tets.push_back({ v0, v4, v5, v6 });
                grid.tets.push_back({ v0, v5, v1, v6 });
            }
    // Only the vertices the kept tets use, numbered again.
    std::vector<uint32_t> remap(grid.vertices.size(), UINT32_MAX);
    TetMeshData out;
    for (const std::array<uint32_t, 4>& t : grid.tets) {
        std::array<uint32_t, 4> nt{};
        for (size_t j = 0; j < 4; ++j) {
            const uint32_t o = t[j];
            if (remap[o] == UINT32_MAX) {
                remap[o] = static_cast<uint32_t>(out.vertices.size());
                out.vertices.push_back(grid.vertices[o]);
                if (grid.vertices[o].z <= -half.z + 1e-5f) held.push_back(remap[o]);
            }
            nt[j] = remap[o];
        }
        out.tets.push_back(nt);
    }
    return out;
}

// Each part a dome of tetrahedra (FEMFX's corotational finite elements) with its back held on the body (kinematic
// vertices following the frame), in a scene of its own with no gravity (the body's shape already hangs as it does at
// rest; what moves it is the body speeding up and slowing down). Bounce from the parameters [theory, measured by the
// bench and the film]: Young's modulus from hz (a ball of radius r: omega^2 ~ 3 E / (4 r^2 rho)), Rayleigh mass damping
// 2 zeta omega (scene wide: the parts' mean). Colliders push the free vertices out of themselves.
class FemfxTissue final : public TissueSolver {
public:
    explicit FemfxTissue(const std::vector<TissueZone>& zones) : m_zones(zones), m_clock(90.0f, 4) {}
    ~FemfxTissue() override { clear(); }
    FemfxTissue(const FemfxTissue&) = delete;
    FemfxTissue& operator=(const FemfxTissue&) = delete;
    TissueKind kind() const override { return TissueKind::Femfx; }
    size_t points() const override {
        size_t n = 0;
        for (const Part& p : m_parts) n += p.local.size();
        return n;
    }
    void reset() override { m_built = false; }
    void retune(const std::vector<TissueZone>& zones) override {
        m_zones = zones;
        m_built = false;
    }
    // False when FEMFX would not make the scene (`why` says so).
    bool start(std::string* why) {
        AMD::FmSceneSetupParams sp;
        sp.maxTetMeshBuffers = 16;
        sp.maxTetMeshes = 16;
        sp.maxRigidBodies = 1;
        sp.maxDistanceContacts = 4096;
        sp.maxVolumeContacts = 1024;
        sp.maxVolumeContactVerts = 8192;
        sp.maxDeformationConstraints = 64;
        sp.maxGlueConstraints = 1;
        sp.maxPlaneConstraints = 0;
        sp.maxRigidBodyAngleConstraints = 1;
        sp.maxBroadPhasePairs = 1024;
        sp.maxRigidBodyBroadPhasePairs = 64;
        sp.maxSceneVerts = 8192;
        sp.maxTetMeshBufferFeatures = 2048;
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
        return true;
    }

    void update(const std::vector<glm::mat4>& frames, const std::vector<JiggleCollider>& colliders, float dt,
                std::vector<glm::vec3>& offsets) override {
        const Stopwatch sw;
        const size_t n = std::min(frames.size(), m_zones.size());
        offsets.assign(n, glm::vec3(0.0f));
        if (!m_scene) return;
        bool jumped = m_parts.size() != n;
        for (size_t i = 0; i < n && !jumped; ++i)
            if (glm::length(glm::vec3(frames[i][3]) - m_parts[i].from) > kTeleport) jumped = true;
        if (!m_built || jumped) build(frames, n);
        const int steps = m_clock.advance(dt);
        const float h = m_clock.step();
        for (int k = 0; k < steps; ++k) {
            const float t1 = static_cast<float>(k + 1) / static_cast<float>(steps);
            for (size_t i = 0; i < n; ++i) drive(m_parts[i], frames[i], t1, colliders, h);
            AMD::FmUpdateScene(m_scene, h);
        }
        for (size_t i = 0; i < n; ++i) {
            Part& p = m_parts[i];
            if (steps > 0) p.from = glm::vec3(frames[i][3]);
            glm::vec3 mid(0.0f);
            size_t count = 0;
            m_host->forEachPiece(p.handle, [&](SoftMesh& piece) {
                const AMD::FmTetMesh& m = fm(piece);
                const uint32_t nv = std::min<uint32_t>(AMD::FmGetNumVerts(m), static_cast<uint32_t>(p.local.size()));
                for (uint32_t v = 0; v < nv; ++v) {
                    if (p.held[v]) continue;
                    mid += toG(AMD::FmGetVertPosition(m, v));
                    ++count;
                }
            });
            if (count == 0) continue;
            mid /= static_cast<float>(count);
            const glm::mat3 axes(frames[i]);
            const glm::vec3 local = glm::transpose(axes) * (mid - glm::vec3(frames[i] * glm::vec4(p.restMid, 1.0f)));
            const TissueSpring& sp = m_zones[i].spring;
            const glm::vec3 drawn(eased(local.x, sp.travel.x), eased(local.y, sp.travel.y), eased(local.z, sp.travel.z));
            offsets[i] = axes * drawn * std::clamp(sp.blend, 0.0f, 1.0f);
        }
        m_lastMs = sw.ms();
    }

private:
    struct Part {
        softlab::Host::Handle handle = 0;
        std::vector<glm::vec3> local; // every vertex at rest, in the frame
        std::vector<bool> held;
        glm::vec3 restMid{ 0.0f };    // the free vertices' mean at rest, in the frame
        glm::vec3 from{ 0.0f };       // the frame's origin at the last step run
    };

    void clear() {
        if (m_host)
            for (const Part& p : m_parts)
                if (p.handle) m_host->remove(p.handle);
        m_parts.clear();
        m_host.reset();
        if (m_scene) AMD::FmDestroyScene(m_scene);
        m_scene = nullptr;
    }

    void build(const std::vector<glm::mat4>& frames, size_t n) {
        for (const Part& p : m_parts)
            if (p.handle) m_host->remove(p.handle);
        m_parts.assign(n, Part{});
        // Damping for the whole scene: the parts' mean bounce and damping up and down.
        float a = 0.0f;
        for (size_t i = 0; i < n; ++i) a += 2.0f * std::clamp(m_zones[i].spring.damping.y, 0.0f, 2.0f) * kTwoPi * m_zones[i].spring.hz.y;
        a *= std::sqrt(femfxSoftness()); // (r3c: a softer body's omega, so the same zeta)
        AMD::FmSceneControlParams control = AMD::FmGetSceneControlParams(*m_scene);
        control.gravityVector = AMD::FmInitVector3(0.0f);
        control.collisionPlanes.minX = control.collisionPlanes.minY = control.collisionPlanes.minZ = -FLT_MAX;
        control.collisionPlanes.maxX = control.collisionPlanes.maxY = control.collisionPlanes.maxZ = FLT_MAX;
        control.kRayleighMassDamping = n > 0 ? a / static_cast<float>(n) : 0.15f;
        control.kRayleighStiffnessDamping = 0.0f;
        AMD::FmSetSceneControlParams(m_scene, control);
        AMD::FmSetGroupsCanCollide(m_scene, 1, 1, false); // the two breasts may touch: they pass, as skin zones do
        for (size_t i = 0; i < n; ++i) {
            const TissueZone& z = m_zones[i];
            const glm::vec3 half = glm::max(z.half, glm::vec3(0.01f));
            std::vector<uint32_t> held;
            TetMeshData mesh = buildDome(half, held);
            Part& p = m_parts[i];
            p.local = mesh.vertices;
            p.held.assign(mesh.vertices.size(), false);
            for (const uint32_t v : held) p.held[v] = true;
            size_t loose = 0;
            for (size_t v = 0; v < p.local.size(); ++v)
                if (!p.held[v]) {
                    p.restMid += p.local[v];
                    ++loose;
                }
            if (loose > 0) p.restMid /= static_cast<float>(loose);
            for (glm::vec3& v : mesh.vertices) v = glm::vec3(frames[i] * glm::vec4(v, 1.0f));
            const float r = (half.x + half.y + half.z) / 3.0f;
            const float w = kTwoPi * std::max(z.spring.hz.y, 0.1f);
            Material m;
            m.density = z.density;
            // G262 r3b (gate 29, a96545f02): with the ball formula alone the dome threw 1.2 mm on a dead stop from 3 m/s where
            // the springs of the same hz throw their whole travel (2.5-4 cm): ~20x too stiff [proven by the test line]. Cause
            // [theory]: 72-point linear tets lock, more so nearly incompressible (Poisson 0.4). Poisson 0.3 and a softness
            // factor (femfxSoftness(): KHY_TISSUE_FEMFX_SOFT, default kFemfxSoft = 1 from the gate 31 sweep, r3c).
            m.stiffness = (4.0f / 3.0f) * w * w * r * r * z.density * femfxSoftness();
            m.poissonsRatio = 0.3f;
            m.fractureStressThreshold = 1.0e12f;
            m.plasticYieldThreshold = 1.0e12f;
            softlab::Host::SpawnOptions so;
            so.pinned = held;
            so.collisionGroup = 1;
            p.handle = m_host->spawn(mesh, m, so);
            p.from = glm::vec3(frames[i][3]);
            if (p.handle)
                m_host->forEachPiece(p.handle, [&](SoftMesh& piece) { AMD::FmEnableSleeping(m_scene, &fm(piece), false); });
        }
        m_built = true;
    }

    // Held vertices aimed at where the frame puts them after this step; free ones pushed out of the colliders.
    void drive(Part& p, const glm::mat4& to, float t, const std::vector<JiggleCollider>& colliders, float h) {
        glm::mat4 frame = to;
        frame[3] = glm::vec4(glm::mix(p.from, glm::vec3(to[3]), t), 1.0f);
        const float inv = 1.0f / h;
        m_host->forEachPiece(p.handle, [&](SoftMesh& piece) {
            AMD::FmTetMesh& m = fm(piece);
            const uint32_t nv = std::min<uint32_t>(AMD::FmGetNumVerts(m), static_cast<uint32_t>(p.local.size()));
            for (uint32_t v = 0; v < nv; ++v) {
                const glm::vec3 pos = toG(AMD::FmGetVertPosition(m, v));
                if (p.held[v]) {
                    const glm::vec3 target = glm::vec3(frame * glm::vec4(p.local[v], 1.0f));
                    AMD::FmSetVertVelocity(m_scene, &m, v, toF((target - pos) * inv));
                    continue;
                }
                for (const JiggleCollider& c : colliders) {
                    const glm::vec3 ab = c.b - c.a;
                    const float len2 = glm::dot(ab, ab);
                    const float s = len2 > 1e-12f ? std::clamp(glm::dot(pos - c.a, ab) / len2, 0.0f, 1.0f) : 0.0f;
                    const glm::vec3 away = pos - (c.a + ab * s);
                    const float d = glm::length(away);
                    if (d >= c.radius || d < 1e-6f) continue;
                    const glm::vec3 nrm = away / d;
                    glm::vec3 vel = toG(AMD::FmGetVertVelocity(m, v));
                    const float into = glm::dot(vel, nrm);
                    if (into < 0.0f) vel -= nrm * into;
                    vel += nrm * ((c.radius - d) * inv);
                    AMD::FmSetVertVelocity(m_scene, &m, v, toF(vel));
                }
            }
        });
    }

    std::vector<TissueZone> m_zones;
    AMD::FmScene* m_scene = nullptr;
    std::unique_ptr<softlab::BareHost> m_host;
    std::vector<Part> m_parts;
    JiggleClock m_clock;
    bool m_built = false;
};

} // namespace

std::unique_ptr<TissueSolver> makeFemfxTissue(const std::vector<TissueZone>& zones, std::string* why) {
    auto t = std::make_unique<FemfxTissue>(zones);
    if (!t->start(why)) return nullptr;
    return t;
}

} // namespace khy

#else

namespace khy {

std::unique_ptr<TissueSolver> makeFemfxTissue(const std::vector<TissueZone>&, std::string* why) {
    if (why) *why = "this build has no FEMFX (KHY_ENABLE_FEMFX off)";
    return nullptr;
}

} // namespace khy

#endif // KHY_ENABLE_FEMFX
