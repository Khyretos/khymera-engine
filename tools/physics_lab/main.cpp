// khy_physics_lab -- headless FEMFX experiments, no window, no GPU.
//
// Why: physics questions ("does this fracture pattern blow up?", "how
// many falling rocks fit in a 16 ms frame on one core?") should be
// answerable with numbers, repeatably, in CI and on the min-spec box,
// without clicking through a demo. Same FEMFX setup sequence as
// PhysicsModule::spawnTetMeshInternal (bounds -> buffer -> vert/tet state
// -> connectivity -> masses -> finish -> flags), same materials.
//
// USAGE
//   khy_physics_lab fracture [pattern] [seeds] [threads]
//       Drops baked bricks/panes (khy::bakeFracture) at 20 m/s, one per
//       seed, and reports pieces, runaways (BUG-043) and step times.
//       pattern: voronoi | splinters | shards | radial | all (default all)
//   khy_physics_lab volcano [seconds] [threads] [rocksPerSecond] [maxRocks]
//       Worst-case "run from the erupting volcano" load: breakable rocks
//       raining onto the ground at a fixed rate, debris kept under a
//       budget (oldest pieces removed), timed per step. See docs/SCALING.md.
//   khy_physics_lab bodies [threads] [counts] [csv]
//       The soft-body lab (task 182, khy/SoftBodyLabScene.h): 1, 2, 4, 8
//       people (counts "1,2,4,8") with FEM muscle cages, shields and swords;
//       each count settles, idles, takes every hit at once (sword on the
//       shield, arrow through the thigh), then sways with nothing asleep.
//       Step times per phase to stdout and to csv (default perf.csv).
//   khy_physics_lab bodyspawn [threads] [parts-per-frame] [counts]
//       Task 182c: the slowest frame while N people are set up, all in one
//       frame against a few parts a frame (default 6, what the demo does).
//   khy_physics_lab bodycase [shield|arm|arrow|all] [threads]
//       One person, one case: what it did (chips, bend, arrow speeds).
//   khy_physics_lab slabs [most] [threads] [steps]
//       G261 (Kees 2026-12-01: "5 slabs get slow"): 1..most glass panes dropped together as the physics demo's Glass
//       scene drops them (12x1x12 cells, 2 x 0.15 x 2 m, radial pattern, 20 m/s, the demo's spread), each count timed
//       per step with FEMFX's own stage times, the pieces, broad-phase pairs and contacts.
#include "AMD_FEMFX.h"
#include "khy/Parse.h"
#include "khy/BreakGraph.h"
#include "FemfxHandles.h"
#include "khy/SoftBodyLabScene.h"
#include "khy/ParticleFluid.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

using namespace AMD;

void* FmAlignedMalloc(size_t size, size_t alignment) {
    size_t rounded = ((size + alignment - 1) / alignment) * alignment;
    #if defined(_WIN32)
    return _aligned_malloc(rounded, alignment); // no std::aligned_alloc in the Windows C runtime
#else
    return std::aligned_alloc(alignment, rounded);
#endif
}
void FmAlignedFree(void* ptr) {
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

namespace {

// ---------------------------------------------------------------- task system
// Same scheme as PhysicsModule: worker index 0 = the calling thread.
class ThreadPool {
public:
    explicit ThreadPool(int n) : m_n(n) {
        tl_index = 0;
        for (int i = 1; i < n; ++i) m_threads.emplace_back([this, i] { tl_index = i; loop(); });
    }
    ~ThreadPool() {
        { std::lock_guard<std::mutex> l(m_mutex); m_stop = true; }
        m_cv.notify_all();
        for (auto& t : m_threads) t.join();
    }
    int size() const { return m_n; }
    void submit(std::function<void()> f) {
        { std::lock_guard<std::mutex> l(m_mutex); m_tasks.push(std::move(f)); }
        m_cv.notify_one();
    }
    static thread_local int tl_index;

private:
    void loop() {
        for (;;) {
            std::function<void()> f;
            {
                std::unique_lock<std::mutex> l(m_mutex);
                m_cv.wait(l, [this] { return m_stop || !m_tasks.empty(); });
                if (m_stop && m_tasks.empty()) return;
                f = std::move(m_tasks.front());
                m_tasks.pop();
            }
            f();
        }
    }
    int m_n;
    std::vector<std::thread> m_threads;
    std::queue<std::function<void()>> m_tasks;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_stop = false;
};
thread_local int ThreadPool::tl_index = -1;
ThreadPool* g_pool = nullptr;

// Points g_pool at a pool for the length of one scope, so no global is left pointing at a pool that is gone.
struct PoolScope {
    explicit PoolScope(ThreadPool* pool) { g_pool = pool; }
    ~PoolScope() { g_pool = nullptr; }
    PoolScope(const PoolScope&) = delete;
    PoolScope& operator=(const PoolScope&) = delete;
};

struct SyncEvent { std::mutex m; std::condition_variable cv; bool on = false; };
int numThreads() { return g_pool->size(); }
int workerIndex() { return ThreadPool::tl_index; }
void submitTask(const char*, FmTaskFuncCallback f, void* d, int32_t b, int32_t e) {
    if (g_pool->size() <= 1) { f(d, b, e); return; }
    g_pool->submit([f, d, b, e] { f(d, b, e); });
}
FmSyncEvent* createEvent() { return reinterpret_cast<FmSyncEvent*>(new SyncEvent()); }
void destroyEvent(FmSyncEvent* e) { delete reinterpret_cast<SyncEvent*>(e); }
void waitEvent(FmSyncEvent* ev) {
    auto* e = reinterpret_cast<SyncEvent*>(ev);
    std::unique_lock<std::mutex> l(e->m);
    e->cv.wait(l, [e] { return e->on; });
}
void triggerEvent(FmSyncEvent* ev) {
    auto* e = reinterpret_cast<SyncEvent*>(ev);
    { std::lock_guard<std::mutex> l(e->m); e->on = true; }
    e->cv.notify_all();
}

double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---------------------------------------------------------------- scene

FmScene* makeScene(int threads, uint maxObjects, uint maxPieces) {
    FmSceneSetupParams p;
    p.maxTetMeshBuffers = maxObjects;
    p.maxTetMeshes = maxPieces;
    p.maxRigidBodies = 4;
    p.maxDistanceContacts = 65536;
    p.maxVolumeContacts = 8192;
    p.maxVolumeContactVerts = 131072;
    p.maxDeformationConstraints = maxObjects * 64;
    p.maxGlueConstraints = 8;
    p.maxPlaneConstraints = 0;
    p.maxRigidBodyAngleConstraints = 4;
    p.maxBroadPhasePairs = 16384;
    p.maxRigidBodyBroadPhasePairs = 4096;
    p.maxSceneVerts = 131072;
    p.maxTetMeshBufferFeatures = 8192;
    p.numWorkerThreads = static_cast<uint>(threads);
    p.rigidBodiesExternal = false;
    p.maxConstraintSolverDataSize = FmEstimateSceneConstraintSolverDataSize(p);
    FmScene* scene = FmCreateScene(p);
    FmTaskSystemCallbacks cb;
    cb.SetCallbacks(numThreads, workerIndex, submitTask, createEvent, destroyEvent, waitEvent, triggerEvent);
    FmSetSceneTaskSystemCallbacks(scene, cb);
    FmSceneControlParams control = FmGetSceneControlParams(*scene);
    control.collisionPlanes.minY = 0.0f; // the ground, as in PhysicsModule
    if (const char* e = std::getenv("LAB_MASSDAMP")) control.kRayleighMassDamping = static_cast<float>(khy::toDouble(e));
    if (const char* e = std::getenv("LAB_STIFFDAMP")) control.kRayleighStiffnessDamping = static_cast<float>(khy::toDouble(e));
    if (const char* e = std::getenv("LAB_CG")) control.defaultMaxCgIterations = static_cast<uint>(khy::toInt(e));
    FmSetSceneControlParams(scene, control);
    if (std::getenv("LAB_NOSELF")) FmSetGroupsCanCollide(scene, 1, 1, false);
    return scene;
}

struct Object {
    FmTetMeshBuffer* buffer = nullptr;
    FmTetMesh* mesh = nullptr;
    std::vector<FmTetVertIds> tetVertIds;
    std::vector<FmArray<uint>> incident;
    std::vector<FmFractureGroupCounts> groupCounts;
    std::vector<uint> groupIds;
    uint sceneId = 0;
    std::vector<uint16_t> flags;
    double bornMs = 0.0;
    std::vector<uint32_t> bakedTet, bakedVert; // breakable parts only
    int grace = 0;                              // ticks left before a fresh part may break
    int pending = -1;                           // >= 0: overloaded, splitting in this many ticks
};

struct Mat { float density, stiffness, poisson, fracture; };
const Mat kStone{ 2500.0f, 3.0e7f, 0.25f, 4000.0f };
const Mat kGlass{ 2500.0f, 7.0e7f, 0.22f, 2000.0f };
const Mat kWood{ 600.0f, 1.0e7f, 0.3f, 1500.0f };

// Mirrors PhysicsModule::spawnTetMeshInternal + tetStrength handling.
Object* spawn(FmScene* scene, const khy::TetMeshData& m, const glm::vec3& pos, const Mat& mat, const std::vector<uint16_t>& flags,
              const std::vector<float>& strength, const glm::vec3& vel) {
    auto* o = new Object();
    const uint nv = static_cast<uint>(m.vertices.size()), nt = static_cast<uint>(m.tets.size());
    std::vector<FmVector3> rest(nv);
    for (uint i = 0; i < nv; ++i) rest[i] = FmInitVector3(pos.x + m.vertices[i].x, pos.y + m.vertices[i].y, pos.z + m.vertices[i].z);
    o->tetVertIds.resize(nt);
    o->incident.resize(nv);
    for (uint t = 0; t < nt; ++t) {
        for (int j = 0; j < 4; ++j) o->tetVertIds[t].ids[j] = m.tets[t][static_cast<size_t>(j)];
        for (int j = 0; j < 4; ++j) o->incident[m.tets[t][static_cast<size_t>(j)]].Add(t);
    }
    o->groupCounts.resize(nt);
    o->groupIds.resize(nt);
    o->flags = flags;
    FmTetMeshBufferBounds bounds;
    FmComputeTetMeshBufferBounds(&bounds, o->groupCounts.data(), o->groupIds.data(), o->incident.data(), o->tetVertIds.data(),
                                 o->flags.empty() ? nullptr : o->flags.data(), nv, nt, true);
    FmTetMeshBufferSetupParams sp;
    sp.numVerts = bounds.numVerts;
    sp.numTets = bounds.numTets;
    sp.numVertIncidentTets = bounds.numVertIncidentTets;
    sp.maxVertAdjacentVerts = bounds.maxVertAdjacentVerts;
    sp.maxVerts = bounds.maxVerts;
    sp.maxExteriorFaces = bounds.maxExteriorFaces;
    sp.maxTetMeshes = bounds.maxTetMeshes;
    sp.collisionGroup = std::getenv("LAB_NOSELF") ? 1 : 0;
    sp.enablePlasticity = false;
    sp.enableFracture = true;
    sp.isKinematic = false;
    o->buffer = FmCreateTetMeshBuffer(sp, o->groupCounts.data(), o->groupIds.data(), &o->mesh);
    FmInitVertState(o->mesh, rest.data(), FmMatrix3::identity(), FmInitVector3(0.0f), 1.0f, FmInitVector3(vel.x, vel.y, vel.z));
    FmTetMaterialParams mp;
    mp.restDensity = mat.density;
    mp.youngsModulus = mat.stiffness;
    mp.poissonsRatio = mat.poisson;
    mp.plasticYieldThreshold = 0.0f;
    mp.fractureStressThreshold = mat.fracture;
    FmInitTetState(o->mesh, o->tetVertIds.data(), mp);
    FmComputeMeshConstantMatrices(o->mesh);
    std::vector<FmArray<uint>> conn(nv);
    for (uint t = 0; t < nt; ++t) for (int j = 0; j < 4; ++j) conn[m.tets[t][static_cast<size_t>(j)]].Add(t);
    if (!FmInitConnectivity(o->mesh, conn.data())) { std::printf("FmInitConnectivity failed\n"); std::exit(1); }
    FmSetMassesFromRestDensities(o->mesh, 0.0f);
    if (FmFinishTetMeshInit(o->mesh) != 0) { std::printf("FmFinishTetMeshInit failed\n"); std::exit(1); }
    for (uint t = 0; t < o->flags.size(); ++t) if (o->flags[t]) FmSetTetFlags(o->mesh, t, o->flags[t]);
    FmEnableSelfCollision(o->mesh, false);
    FmEnableSleeping(scene, o->mesh, true);
    o->sceneId = FmAddTetMeshBufferToScene(scene, o->buffer);
    for (uint t = 0; t < strength.size(); ++t) {
        if (strength[t] == 1.0f) continue;
        FmTetMaterialParams p = mp;
        p.fractureStressThreshold = mat.fracture * strength[t];
        FmUpdateTetMaterialParams(scene, o->mesh, t, p);
    }
    o->bornMs = nowMs();
    return o;
}

void destroy(FmScene* scene, Object* o) {
    FmRemoveTetMeshBufferFromScene(scene, o->sceneId);
    FmDestroyTetMeshBuffer(o->buffer);
    delete o;
}

float extent(const Object& o) {
    float e = 0.0f;
    for (uint m = 0; m < FmGetNumTetMeshes(*o.buffer); ++m) {
        const FmTetMesh* p = FmGetTetMesh(*o.buffer, m);
        if (!p) continue;
        FmVector3 lo = FmGetMinPosition(*p), hi = FmGetMaxPosition(*p);
        for (float v : { lo.x, lo.y, lo.z, hi.x, hi.y, hi.z }) e = std::max(e, std::isfinite(v) ? std::fabs(v) : 1e30f);
    }
    return e;
}

khy::TetMeshData gridBox(glm::ivec3 c, glm::vec3 size) {
    khy::TetMeshData box;
    auto vi = [&](int x, int y, int z) { return static_cast<uint32_t>((z * (c.y + 1) + y) * (c.x + 1) + x); };
    for (int z = 0; z <= c.z; ++z)
        for (int y = 0; y <= c.y; ++y)
            for (int x = 0; x <= c.x; ++x) box.vertices.push_back((glm::vec3(x, y, z) / glm::vec3(c) - 0.5f) * size);
    for (int z = 0; z < c.z; ++z)
        for (int y = 0; y < c.y; ++y)
            for (int x = 0; x < c.x; ++x) {
                uint32_t v0 = vi(x, y, z), v1 = vi(x + 1, y, z), v2 = vi(x + 1, y + 1, z), v3 = vi(x, y + 1, z);
                uint32_t v4 = vi(x, y, z + 1), v5 = vi(x + 1, y, z + 1), v6 = vi(x + 1, y + 1, z + 1), v7 = vi(x, y + 1, z + 1);
                box.tets.push_back({ v0, v1, v2, v6 });
                box.tets.push_back({ v0, v2, v3, v6 });
                box.tets.push_back({ v0, v3, v7, v6 });
                box.tets.push_back({ v0, v7, v4, v6 });
                box.tets.push_back({ v0, v4, v5, v6 });
                box.tets.push_back({ v0, v5, v1, v6 });
            }
    return box;
}

khy::FracturePattern parsePattern(const std::string& s) {
    if (s == "splinters") return khy::FracturePattern::Splinters;
    if (s == "shards") return khy::FracturePattern::Shards;
    if (s == "radial") return khy::FracturePattern::Radial;
    return khy::FracturePattern::Voronoi;
}

// ---------------------------------------------------------------- breakables
// The same scheme as PhysicsModule's Breakable (see PhysicsModule.h):
// plain FEMFX bodies, KHY decides where it breaks (khy::BreakGraph) and
// swaps a body for one body per group that still holds together.
struct LabBreakable {
    khy::TetMeshData mesh;
    khy::BreakGraph graph;
    Mat mat;
    glm::vec3 origin{0.0f};
    std::vector<Object*> parts;
    std::vector<Object*> partOf;
    std::vector<uint32_t> localOf;
    int splits = 0;
};

Object* spawnPart(FmScene* scene, LabBreakable& b, const std::vector<uint32_t>& tets, const Object* from, const glm::vec3& vel) {
    khy::TetMeshData sub;
    std::vector<uint32_t> localOfVert(b.mesh.vertices.size(), UINT32_MAX), bakedVert;
    for (uint32_t t : tets) {
        std::array<uint32_t, 4> ids{};
        for (int k = 0; k < 4; ++k) {
            uint32_t v = b.mesh.tets[t][static_cast<size_t>(k)];
            if (localOfVert[v] == UINT32_MAX) { localOfVert[v] = static_cast<uint32_t>(sub.vertices.size()); sub.vertices.push_back(b.mesh.vertices[v]); bakedVert.push_back(v); }
            ids[static_cast<size_t>(k)] = localOfVert[v];
        }
        sub.tets.push_back(ids);
    }
    Mat m = b.mat;
    m.fracture = 1.0e20f; // FEMFX never fractures; it only measures stress
    Object* o = spawn(scene, sub, b.origin, m, {}, {}, vel);
    o->bakedTet = tets;
    o->bakedVert = bakedVert;
    for (size_t t = 0; t < tets.size(); ++t) { b.partOf[tets[t]] = o; b.localOf[tets[t]] = static_cast<uint32_t>(t); }
    if (from) {
        o->grace = std::getenv("LAB_GRACE") ? khy::toInt(std::getenv("LAB_GRACE")) : 0;
        std::vector<uint32_t> oldLocal(b.mesh.vertices.size(), UINT32_MAX);
        for (uint32_t v = 0; v < from->bakedVert.size(); ++v) oldLocal[from->bakedVert[v]] = v;
        for (uint32_t v = 0; v < bakedVert.size(); ++v) {
            uint32_t ov = oldLocal[bakedVert[v]];
            if (ov == UINT32_MAX) continue;
            FmSetVertPosition(scene, o->mesh, v, FmGetVertPosition(*from->mesh, ov));
            FmSetVertVelocity(scene, o->mesh, v, FmGetVertVelocity(*from->mesh, ov));
        }
    }
    b.parts.push_back(o);
    return o;
}

void updateBreakable(FmScene* scene, LabBreakable& b) {
    std::vector<Object*> overloaded;
    const int window = std::getenv("LAB_WINDOW") ? khy::toInt(std::getenv("LAB_WINDOW")) : 0;
    for (Object* p : b.parts) {
        if (p->grace > 0) { --p->grace; continue; }
        if (FmIsTetMeshSleeping(*p->mesh) && p->pending < 0) continue;
        bool any = false;
        auto same = [&](uint32_t t) { return b.partOf[t] == p; };
        for (uint32_t t = 0; t < p->bakedTet.size(); ++t)
            if (b.graph.isBorderTet(p->bakedTet[t])) any |= b.graph.report(p->bakedTet[t], FmGetTetMaxStress(*p->mesh, t), same);
        if (any && p->pending < 0) p->pending = window;
        if (p->pending == 0) overloaded.push_back(p);
        if (p->pending > 0) --p->pending;
    }
    for (Object* p : overloaded) {
        auto groups = b.graph.groups(p->bakedTet, [&](uint32_t t) { return b.partOf[t] == p; });
        if (groups.size() < 2) continue;
        for (const auto& g : groups) spawnPart(scene, b, g, p, glm::vec3(0.0f));
        b.parts.erase(std::find(b.parts.begin(), b.parts.end(), p));
        destroy(scene, p);
        ++b.splits;
    }
}

float extent(const LabBreakable& b) {
    float e = 0.0f;
    for (const Object* p : b.parts) e = std::max(e, extent(*p));
    return e;
}

// ---------------------------------------------------------------- fracture

int runFracture(const std::string& which, int seeds, int threads) {
    std::vector<khy::FracturePattern> patterns;
    if (which == "all") patterns = { khy::FracturePattern::Voronoi, khy::FracturePattern::Splinters, khy::FracturePattern::Shards, khy::FracturePattern::Radial };
    else patterns = { parsePattern(which) };
    int failures = 0;
    for (khy::FracturePattern pattern : patterns) {
        int exploded = 0;
        double stepTotal = 0.0, stepMax = 0.0;
        size_t piecesTotal = 0, bakedTotal = 0;
        for (int s = 1; s <= seeds; ++s) {
            ThreadPool pool(threads);
            const PoolScope poolScope(&pool);
            FmScene* scene = makeScene(threads, 4, 1024);
            const bool pane = pattern == khy::FracturePattern::Radial;
            khy::TetMeshData box = pane ? gridBox({ 12, 1, 12 }, { 2.0f, 0.15f, 2.0f }) : gridBox({ 8, 4, 4 }, { 1.0f, 0.5f, 0.5f });
            khy::FractureSeedOptions o;
            o.pattern = pattern;
            o.chunkSize = pane ? 0.5f : 0.25f;
            o.seed = khy::fractureSeed(1, static_cast<uint32_t>(s));
            o.cellsPerCluster = pattern == khy::FracturePattern::Voronoi ? 3 : 0;
            o.hasImpactPoint = pane;
            if (std::getenv("LAB_NOCLUSTER")) o.cellsPerCluster = 0;
            khy::BakedFracture b = khy::bakeFracture(box, o);
            if (std::getenv("LAB_NOFLAGS")) b.flags.assign(b.flags.size(), 0);
            if (std::getenv("LAB_ORIG")) b.cut.mesh = box;
            if (std::getenv("LAB_NOSTRENGTH")) b.cut.tetStrength.clear();
            bakedTotal += b.pieces;
            const Mat& mat = pane ? kGlass : (pattern == khy::FracturePattern::Splinters ? kWood : kStone);
            Mat m2 = mat;
            if (std::getenv("LAB_TOUGH")) { const double tough = khy::toDouble(std::getenv("LAB_TOUGH")); m2.fracture = static_cast<float>(static_cast<double>(m2.fracture) * tough); }
            float vy = static_cast<float>(std::getenv("LAB_VY") ? khy::toDouble(std::getenv("LAB_VY")) : -20.0);
            const bool femfxFracture = std::getenv("LAB_FEMFX") != nullptr; // the old way, for comparison
            Object* obj = nullptr;
            LabBreakable lb;
            if (femfxFracture) {
                obj = spawn(scene, b.cut.mesh, { 0.0f, 3.0f, 0.0f }, m2, b.flags, b.cut.tetStrength, { 0.0f, vy, 0.0f });
            } else {
                lb.mesh = b.cut.mesh;
                lb.graph = khy::BreakGraph(b.cut.mesh, b.cut.chunkOfTet, b.cut.tetStrength);
                lb.graph.arm(m2.fracture);
                lb.mat = m2;
                lb.origin = { 0.0f, 3.0f, 0.0f };
                lb.partOf.assign(b.cut.mesh.tets.size(), nullptr);
                lb.localOf.assign(b.cut.mesh.tets.size(), 0);
                std::vector<uint32_t> all(b.cut.mesh.tets.size());
                for (uint32_t t = 0; t < all.size(); ++t) all[t] = t;
                spawnPart(scene, lb, all, nullptr, { 0.0f, vy, 0.0f });
            }
            float worst = 0.0f;
            for (int step = 0; step < 240; ++step) {
                double t0 = nowMs();
                int sub = std::getenv("LAB_SUB") ? khy::toInt(std::getenv("LAB_SUB")) : 1;
                for (int k = 0; k < sub; ++k) FmUpdateScene(scene, 1.0f / (60.0f * static_cast<float>(sub)));
                if (!femfxFracture) updateBreakable(scene, lb);
                double dt = nowMs() - t0;
                stepTotal += dt;
                stepMax = std::max(stepMax, dt);
                worst = std::max(worst, femfxFracture ? extent(*obj) : extent(lb));
                if (std::getenv("LAB_TRACE") && s == 1 && step % 5 == 0)
                    std::printf("    step %d pieces %zu extent %.2f\n", step, femfxFracture ? size_t(FmGetNumTetMeshes(*obj->buffer)) : lb.parts.size(), static_cast<double>(femfxFracture ? extent(*obj) : extent(lb)));
            }
            uint pieces = femfxFracture ? FmGetNumTetMeshes(*obj->buffer) : static_cast<uint>(lb.parts.size());
            piecesTotal += pieces;
            if (worst > 100.0f) {
                ++exploded;
                std::printf("  %s seed %d: EXPLODED (extent %.3g m), %u pieces of %zu baked\n", khy::fracturePatternName(pattern), s, static_cast<double>(worst), pieces, b.pieces);
            }
            if (obj) destroy(scene, obj);
            for (Object* p : lb.parts) destroy(scene, p);
            FmDestroyScene(scene);
        }
        std::printf("%-16s %d drops: %d exploded, avg %.1f pieces (of %.1f baked), step avg %.2f ms max %.2f ms\n", khy::fracturePatternName(pattern), seeds,
                    exploded, double(piecesTotal) / seeds, double(bakedTotal) / seeds, stepTotal / (seeds * 240.0), stepMax);
        failures += exploded;
    }
    return failures ? 1 : 0;
}

// Resting stress: the same brick, unsnapped vs snapped, lowered onto
// the ground unbreakable. Peak tet stress while it settles.
int runRest(int seeds) {
    for (int s = 1; s <= seeds; ++s) {
        for (int snapped = 0; snapped < 2; ++snapped) {
            ThreadPool pool(1);
            const PoolScope poolScope(&pool);
            FmScene* scene = makeScene(1, 4, 256);
            khy::TetMeshData box = gridBox({ 8, 4, 4 }, { 1.0f, 0.5f, 0.5f });
            khy::FractureSeedOptions o;
            o.chunkSize = 0.25f;
            o.seed = khy::fractureSeed(1, static_cast<uint32_t>(s));
            khy::BakedFracture b = khy::bakeFracture(box, o);
            Mat m = kStone;
            m.fracture = 1e12f;
            Object* obj = spawn(scene, snapped ? b.cut.mesh : box, { 0.0f, 0.26f, 0.0f }, m, b.flags, {}, { 0.0f, 0.0f, 0.0f });
            float peak = 0.0f;
            uint peakTet = 0;
            for (int step = 0; step < 120; ++step) {
                FmUpdateScene(scene, 1.0f / 60.0f);
                for (uint t = 0; t < FmGetNumTets(*obj->mesh); ++t) {
                    float st = FmGetTetMaxStress(*obj->mesh, t);
                    if (st > peak) { peak = st; peakTet = t; }
                }
            }
            std::printf("seed %d %s: peak resting stress %.0f (tet %u)\n", s, snapped ? "snapped" : "grid   ", static_cast<double>(peak), peakTet);
            destroy(scene, obj);
            FmDestroyScene(scene);
        }
    }
    return 0;
}


khy::TetMeshData sphere(int cells, float radius) {
    khy::TetMeshData m = gridBox({ cells, cells, cells }, glm::vec3(2.0f));
    for (glm::vec3& v : m.vertices) {
        glm::vec3 q = v * v;
        v = glm::vec3(v.x * std::sqrt(std::max(0.0f, 1.0f - q.y / 2 - q.z / 2 + q.y * q.z / 3)),
                      v.y * std::sqrt(std::max(0.0f, 1.0f - q.z / 2 - q.x / 2 + q.z * q.x / 3)),
                      v.z * std::sqrt(std::max(0.0f, 1.0f - q.x / 2 - q.y / 2 + q.x * q.y / 3))) * radius;
    }
    return m;
}

// The sandbox's test: a 0.8 m breakable crate at rest, armed after it
// settles (threshold = base + 1.25x its resting stress), then the
// sandbox's ball (0.22 m, 3000 kg/m3, soft) at `speed`. For a range of
// base thresholds: how many pieces, and the peak border stress seen.
int runShoot(const std::string& which, float speed) {
    std::vector<float> bases = { 1e4f, 3e4f, 1e5f, 3e5f, 1e6f, 3e6f };
    if (const char* e = std::getenv("LAB_BASES")) { bases.clear(); for (const char* c = e; *c;) { bases.push_back(std::strtof(c, const_cast<char**>(&c))); if (*c == ',') ++c; } }
    khy::FracturePattern pattern = parsePattern(which);
    std::printf("%s crate, ball at %.0f m/s:\n", khy::fracturePatternName(pattern), static_cast<double>(speed));
    for (float base : bases) {
        ThreadPool pool(1);
        const PoolScope poolScope(&pool);
        FmScene* scene = makeScene(1, 256, 1024);
        const bool pane = pattern == khy::FracturePattern::Radial;
        khy::TetMeshData box = pane ? gridBox({ 10, 1, 10 }, { 1.4f, 0.06f, 1.4f }) : gridBox({ 5, 5, 5 }, { 0.8f, 0.8f, 0.8f });
        khy::FractureSeedOptions o;
        o.pattern = pattern;
        o.chunkSize = pane ? 0.45f : 0.3f;
        o.seed = 7;
        o.hasImpactPoint = true;
        khy::BakedFracture b = khy::bakeFracture(box, o);
        LabBreakable lb;
        lb.mesh = b.cut.mesh;
        lb.graph = khy::BreakGraph(b.cut.mesh, b.cut.chunkOfTet, b.cut.tetStrength);
        lb.graph.arm(1e20f); // unbreakable while it settles
        lb.mat = kStone;
        lb.origin = { 0.0f, pane ? 0.031f : 0.401f, 0.0f };
        lb.partOf.assign(b.cut.mesh.tets.size(), nullptr);
        lb.localOf.assign(b.cut.mesh.tets.size(), 0);
        std::vector<uint32_t> all(b.cut.mesh.tets.size());
        for (uint32_t t = 0; t < all.size(); ++t) all[t] = t;
        spawnPart(scene, lb, all, nullptr, glm::vec3(0.0f));
        std::vector<float> rest(all.size(), 0.0f);
        const int settleSteps = std::getenv("LAB_SETTLE") ? khy::toInt(std::getenv("LAB_SETTLE")) : 90;
        for (int step = 0; step < settleSteps; ++step) {
            FmUpdateScene(scene, 1.0f / 60.0f);
            Object* p = lb.parts[0];
            for (uint32_t t = 0; t < p->bakedTet.size(); ++t) rest[p->bakedTet[t]] = std::max(rest[p->bakedTet[t]], FmGetTetMaxStress(*p->mesh, t));
        }
        lb.graph.arm(base, rest);
        float restMax = *std::max_element(rest.begin(), rest.end());
        Mat ballMat{ 3000.0f, 2.0e6f, 0.3f, 1e20f };
        Object* ball = speed > 0.0f ? spawn(scene, sphere(3, 0.22f), { -1.5f, 0.45f, 0.05f }, ballMat, {}, {}, { speed, 0.0f, 0.0f }) : nullptr;
        float peak = 0.0f;
        for (int step = 0; step < 300; ++step) {
            FmUpdateScene(scene, 1.0f / 60.0f);
            for (Object* p : lb.parts)
                for (uint32_t t = 0; t < p->bakedTet.size(); ++t)
                    if (lb.graph.isBorderTet(p->bakedTet[t])) peak = std::max(peak, FmGetTetMaxStress(*p->mesh, t));
            updateBreakable(scene, lb);
        }
        std::printf("  base %8.0f: %2zu pieces of %zu (rest max %.0f, peak border stress %.0f)\n", static_cast<double>(base), lb.parts.size(), b.pieces, static_cast<double>(restMax), static_cast<double>(peak));
        if (ball) destroy(scene, ball);
        for (Object* p : lb.parts) destroy(scene, p);
        FmDestroyScene(scene);
    }
    return 0;
}

// "Run from the erupting volcano": breakable boulders (0.5-1.4 m, 8-14
// Voronoi pieces each) thrown from a crater at `rate` per second onto a
// 40 x 40 m play area, plus a lava flow of `lavaCount` particles, for
// `seconds`. Debris budget (docs/OPTIMIZATION.md rule 5): at most `maxBodies`
// FEMFX bodies; past that, the oldest sleeping piece goes, then the
// oldest piece. Reports step time per second of simulated time.
int runVolcano(float seconds, int threads, float rate, int maxBodies, int lavaCount) {
    ThreadPool pool(threads);
    const PoolScope poolScope(&pool);
    FmScene* scene = makeScene(threads, 1024, 8192);
    const Mat rock{ 2600.0f, 3.0e7f, 0.25f, 1.2e5f };
    std::deque<LabBreakable> boulders;
    khy::ParticleFluid::Params fp;
    fp.radius = 0.08f;
    fp.substeps = 1;
    khy::ParticleFluid lava(fp, static_cast<size_t>(std::max(1, lavaCount)));
    uint32_t rng = 12345;
    auto rnd = [&] { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return static_cast<float>(rng >> 8) * (1.0f / 16777216.0f); };
    float spawnAccum = 0.0f;
    const int steps = static_cast<int>(seconds * 60.0f);
    std::vector<double> window;
    double fluidMs = 0.0, physMs = 0.0, worstStep = 0.0;
    size_t thrown = 0, removed = 0;
    std::printf("volcano: %.0f s, %d thread(s), %.1f boulders/s, body budget %d, lava %d particles\n", static_cast<double>(seconds), threads, static_cast<double>(rate), maxBodies, lavaCount);
    std::printf("   t  bodies  awake  step avg  step max  lava ms\n");
    for (int step = 0; step < steps; ++step) {
        spawnAccum += rate / 60.0f;
        while (spawnAccum >= 1.0f) {
            spawnAccum -= 1.0f;
            ++thrown;
            boulders.emplace_back();
            LabBreakable& b = boulders.back();
            float r = 0.25f + 0.45f * rnd();
            khy::TetMeshData m = sphere(3, r);
            khy::FractureSeedOptions o;
            o.pattern = khy::FracturePattern::Voronoi;
            o.chunkSize = r * 0.8f;
            o.seed = khy::fractureSeed(1, static_cast<uint32_t>(thrown));
            o.maxPieces = 14;
            khy::BakedFracture baked = khy::bakeFracture(m, o);
            b.mesh = baked.cut.mesh;
            b.graph = khy::BreakGraph(baked.cut.mesh, baked.cut.chunkOfTet, baked.cut.tetStrength);
            b.graph.arm(rock.fracture);
            b.mat = rock;
            b.origin = glm::vec3(-6.0f + 12.0f * rnd(), 18.0f + 4.0f * rnd(), -30.0f);
            b.partOf.assign(b.mesh.tets.size(), nullptr);
            b.localOf.assign(b.mesh.tets.size(), 0);
            std::vector<uint32_t> all(b.mesh.tets.size());
            for (uint32_t t = 0; t < all.size(); ++t) all[t] = t;
            spawnPart(scene, b, all, nullptr, glm::vec3(-4.0f + 8.0f * rnd(), 4.0f + 6.0f * rnd(), 12.0f + 10.0f * rnd()));
        }
        for (int k = 0; k < 6 && lavaCount > 0 && lava.size() < static_cast<size_t>(lavaCount); ++k)
            lava.add(glm::vec3(-1.0f + 2.0f * rnd(), 1.0f, -20.0f + rnd()), glm::vec3(0.0f, 0.0f, 3.0f), 1100.0f, 0);

        // Budget: count bodies, drop the oldest (sleeping first).
        size_t bodies = 0;
        for (auto& b : boulders) bodies += b.parts.size();
        while (bodies > static_cast<size_t>(maxBodies)) {
            Object* victim = nullptr;
            LabBreakable* owner = nullptr;
            for (auto& b : boulders) {
                for (Object* p : b.parts)
                    if (FmIsTetMeshSleeping(*p->mesh) && (!victim || p->bornMs < victim->bornMs)) { victim = p; owner = &b; }
            }
            if (!victim) {
                for (auto& b : boulders)
                    for (Object* p : b.parts)
                        if (!victim || p->bornMs < victim->bornMs) { victim = p; owner = &b; }
            }
            if (!victim) break;
            owner->parts.erase(std::find(owner->parts.begin(), owner->parts.end(), victim));
            for (auto& po : owner->partOf) if (po == victim) po = nullptr;
            destroy(scene, victim);
            --bodies;
            ++removed;
        }
        while (!boulders.empty() && boulders.front().parts.empty()) boulders.pop_front();

        double t0 = nowMs();
        FmUpdateScene(scene, 1.0f / 60.0f);
        for (auto& b : boulders) updateBreakable(scene, b);
        double t1 = nowMs();
        if (lavaCount > 0) lava.step(1.0f / 60.0f);
        double t2 = nowMs();
        physMs = t1 - t0;
        fluidMs += t2 - t1;
        window.push_back(physMs + (t2 - t1));
        worstStep = std::max(worstStep, physMs + (t2 - t1));
        if ((step + 1) % 60 == 0) {
            size_t awake = 0;
            bodies = 0;
            for (auto& b : boulders)
                for (Object* p : b.parts) { ++bodies; awake += !FmIsTetMeshSleeping(*p->mesh); }
            double sum = 0.0, mx = 0.0;
            for (double w : window) { sum += w; mx = std::max(mx, w); }
            std::printf("%4d  %6zu  %5zu  %6.2f ms  %6.2f ms  %5.2f\n", (step + 1) / 60, bodies, awake, sum / static_cast<double>(window.size()), mx, fluidMs / 60.0);
            window.clear();
            fluidMs = 0.0;
        }
    }
    std::printf("thrown %zu boulders, %zu pieces removed by the budget, worst step %.2f ms (16.7 ms = one 60 Hz frame)\n", thrown, removed, worstStep);
    for (auto& b : boulders) for (Object* p : b.parts) destroy(scene, p);
    FmDestroyScene(scene);
    return 0;
}


// ---------------------------------------------------------------- soft-body lab (task 182)

struct PhaseResult {
    std::string phase;
    int steps = 0;
    double avg = 0.0, max = 0.0, p95 = 0.0, labMs = 0.0;
    double awakeTetsAvg = 0.0;
    uint32_t awakeTetsPeak = 0;
};

PhaseResult runPhase(khy::softlab::Lab& lab, FmScene* scene, const char* name, int steps) {
    const float dt = 1.0f / 60.0f;
    std::vector<double> ms;
    PhaseResult r;
    r.phase = name;
    double labTotal = 0.0, awakeSum = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double t0 = nowMs();
        lab.step(dt);
        const double t1 = nowMs();
        FmUpdateScene(scene, dt);
        const double t2 = nowMs();
        ms.push_back(t2 - t1 + (t1 - t0));
        labTotal += t1 - t0;
        const khy::softlab::Lab::Stats st = lab.stats();
        awakeSum += st.awakeTets;
        r.awakeTetsPeak = std::max(r.awakeTetsPeak, st.awakeTets);
    }
    r.steps = steps;
    double sum = 0.0;
    for (double v : ms) { sum += v; r.max = std::max(r.max, v); }
    r.avg = sum / std::max(1, steps);
    std::vector<double> sorted = ms;
    std::sort(sorted.begin(), sorted.end());
    r.p95 = sorted.empty() ? 0.0 : sorted[static_cast<size_t>(0.95 * static_cast<double>(sorted.size() - 1))];
    r.labMs = labTotal / std::max(1, steps);
    r.awakeTetsAvg = awakeSum / std::max(1, steps);
    return r;
}

FmScene* makeLabScene(int threads, int bodies) {
    const uint objects = static_cast<uint>(bodies * 16 + 8);
    return makeScene(threads, objects, objects + static_cast<uint>(bodies) * 600u);
}

void printStats(const khy::softlab::Lab::Stats& s) {
    if (s.spawnFailures) std::printf("  %u parts failed to spawn\n", s.spawnFailures);
    std::printf("  tets %u (flesh %u), awake %u, parts awake %u/%u, shield chips %u, sword bend now %.3f m max %.3f m\n", s.tets, s.fleshTets,
                s.awakeTets, s.partsAwake, s.parts, s.shieldChips, static_cast<double>(s.swordBend), static_cast<double>(s.swordBendMax));
    std::printf("  arrow: entry %.1f m/s exit %.1f m/s now %.1f m/s, %s%s\n", static_cast<double>(s.arrowEntry), static_cast<double>(s.arrowExit),
                static_cast<double>(s.arrowSpeed), s.arrowStuck ? "stuck in " : "flying", s.arrowStuckIn.c_str());
}

int runBodyCase(const std::string& which, int threads) {
    ThreadPool pool(std::max(1, threads));
    const PoolScope poolScope(&pool);
    khy::softlab::Case c = khy::softlab::Case::All;
    if (!khy::softlab::parseCase(which, c)) { std::printf("unknown case %s (shield, arm, arrow, all)\n", which.c_str()); return 2; }
    FmScene* scene = makeLabScene(threads, 1);
    {
        khy::softlab::BareHost host(khy::soft(scene));
        khy::softlab::LabOptions o;
        if (const char* e = std::getenv("LAB_BENT")) o.swordStaysBent = khy::toInt(e) != 0;
        if (const char* e = std::getenv("LAB_WOOD")) o.wood.fractureStressThreshold = static_cast<float>(khy::toDouble(e));
        if (const char* e = std::getenv("LAB_STEEL")) o.steel.stiffness = static_cast<float>(khy::toDouble(e));
        if (const char* e = std::getenv("LAB_FLESH")) o.flesh.stiffness = static_cast<float>(khy::toDouble(e));
        if (const char* e = std::getenv("LAB_CELL")) o.cage.cellSize = static_cast<float>(khy::toDouble(e));
        if (const char* e = std::getenv("LAB_PRESS")) o.swordPress = static_cast<float>(khy::toDouble(e));
        if (std::getenv("LAB_NOSLEEP")) o.sleep.seconds = 1e9f;
        khy::softlab::Lab lab(host, o);
        lab.build();
        PhaseResult settle = runPhase(lab, scene, "settle", 90);
        std::printf("settle: %.2f ms avg\n", settle.avg);
        printStats(lab.stats());
        lab.start(c);
        for (int i = 0; i < 10; ++i) {
            PhaseResult r = runPhase(lab, scene, "case", 12);
            std::printf("t=%.1f s: %.2f ms avg %.2f max\n", 0.2 * (i + 1), r.avg, r.max);
            printStats(lab.stats());
        }
        PhaseResult after = runPhase(lab, scene, "after", 120);
        std::printf("2 s later: %.2f ms avg\n", after.avg);
        printStats(lab.stats());
    }
    FmDestroyScene(scene);
    return 0;
}

// Task 182c: setting up N people all in one frame (build() and the first
// step) against a few parts a frame (beginBuild + buildSome, what the demo
// does). Prints the slowest frame of each; the frames run until everyone is
// there and then 30 steps more (each part's first steps are awake).
int runBodySpawn(int threads, int partsPerFrame, const std::string& counts) {
    ThreadPool pool(std::max(1, threads));
    const PoolScope poolScope(&pool);
    const float dt = 1.0f / 60.0f;
    std::printf("%-6s %-7s %10s %10s %7s\n", "bodies", "spawn", "max ms", "frames", "parts/f");
    for (size_t i = 0; i < counts.size();) {
        size_t j = counts.find(',', i);
        if (j == std::string::npos) j = counts.size();
        const int n = khy::toInt(counts.substr(i, j - i).c_str());
        i = j + 1;
        if (n <= 0) continue;
        for (int spread = 0; spread < 2; ++spread) {
            FmScene* scene = makeLabScene(threads, n);
            {
                khy::softlab::BareHost host(khy::soft(scene));
                khy::softlab::LabOptions o;
                o.bodies = n;
                khy::softlab::Lab lab(host, o);
                double worst = 0.0;
                int frames = 0, after = 0;
                lab.beginBuild();
                while (after < 30) {
                    const double t0 = nowMs();
                    if (lab.building()) (void)lab.buildSome(spread ? partsPerFrame : 1 << 20); // building() is asked again next frame
                    else ++after;
                    const double t1 = nowMs();
                    lab.step(dt);
                    FmUpdateScene(scene, dt);
                    const double t2 = nowMs();
                    worst = std::max(worst, t2 - t0);
                    if (std::getenv("LAB_SPAWN_FRAMES"))
                        std::printf("  frame %d: spawn %.2f ms, step %.2f ms, awake tets %u\n", frames, t1 - t0, t2 - t1, lab.stats().awakeTets);
                    ++frames;
                }
                std::printf("%-6d %-7s %10.2f %10d %7d\n", n, spread ? "spread" : "at once", worst, frames - 30, spread ? partsPerFrame : 0);
            }
            FmDestroyScene(scene);
        }
    }
    return 0;
}

int runBodies(int threads, const std::string& counts, const std::string& csvPath) {
    ThreadPool pool(std::max(1, threads));
    const PoolScope poolScope(&pool);
    std::vector<int> ns;
    for (size_t i = 0; i < counts.size();) {
        size_t j = counts.find(',', i);
        if (j == std::string::npos) j = counts.size();
        const int n = khy::toInt(counts.substr(i, j - i).c_str());
        if (n > 0) ns.push_back(n);
        i = j + 1;
    }
    std::ofstream csv(csvPath);
    csv << "bodies,phase,steps,avg_ms,p95_ms,max_ms,lab_ms,tets,flesh_tets,awake_tets_avg,awake_tets_peak,threads,shield_chips,sword_bend_max_m,arrow_entry_ms,arrow_exit_ms,arrow_stuck_in\n";
    std::printf("%-6s %-7s %8s %8s %8s %8s %7s %11s %11s\n", "bodies", "phase", "avg ms", "p95 ms", "max ms", "lab ms", "tets", "awake avg", "awake peak");
    for (int n : ns) {
        FmScene* scene = makeLabScene(threads, n);
        {
            khy::softlab::BareHost host(khy::soft(scene));
            khy::softlab::LabOptions o;
            o.bodies = n;
            khy::softlab::Lab lab(host, o);
            lab.build();
            std::vector<PhaseResult> results;
            results.push_back(runPhase(lab, scene, "settle", 90));
            results.push_back(runPhase(lab, scene, "idle", 60));
            lab.start(khy::softlab::Case::All);
            results.push_back(runPhase(lab, scene, "hit", 180));
            const khy::softlab::Lab::Stats hitStats = lab.stats();
            lab.options().allAwake = true;
            results.push_back(runPhase(lab, scene, "awake", 120));
            const khy::softlab::Lab::Stats s = lab.stats();
            for (const PhaseResult& r : results) {
                std::printf("%-6d %-7s %8.2f %8.2f %8.2f %8.3f %7u %11.0f %11u\n", n, r.phase.c_str(), r.avg, r.p95, r.max, r.labMs, s.tets,
                            r.awakeTetsAvg, r.awakeTetsPeak);
                csv << n << ',' << r.phase << ',' << r.steps << ',' << r.avg << ',' << r.p95 << ',' << r.max << ',' << r.labMs << ',' << s.tets << ','
                    << s.fleshTets << ',' << r.awakeTetsAvg << ',' << r.awakeTetsPeak << ',' << threads << ',' << hitStats.shieldChips << ','
                    << hitStats.swordBendMax << ',' << hitStats.arrowEntry << ',' << hitStats.arrowExit << ',' << hitStats.arrowStuckIn << '\n';
            }
            printStats(hitStats);
        }
        FmDestroyScene(scene);
    }
    std::printf("wrote %s\n", csvPath.c_str());
    return 0;
}


} // namespace

// G261: N panes at once, timed per FEMFX stage.
int runSlabs(int most, int threads, int steps) {
    std::printf("slabs  steps avg ms  max ms   | handoff comps implicit contacts wake islands solve return (avg ms) | pieces  pairs  contacts  worst step at\n");
    for (int n = 1; n <= most; ++n) {
        ThreadPool pool(threads);
        const PoolScope poolScope(&pool);
        FmScene* scene = makeScene(threads, static_cast<uint>(4 * n), static_cast<uint>(1024 * n));
        std::vector<LabBreakable> panes(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            // The demo's spread: handles 7, 9, 11, ... (PhysicsModule::spawnScene GlassSheet jitter), 3 m over the spawn height.
            const int h = 7 + 2 * i;
            const float jx = static_cast<float>((h * 43) % 200) / 100.0f - 1.0f, jz = static_cast<float>((h * 71) % 200) / 100.0f - 1.0f;
            khy::TetMeshData box = gridBox({ 12, 1, 12 }, { 2.0f, 0.15f, 2.0f });
            khy::FractureSeedOptions o;
            o.pattern = khy::FracturePattern::Radial;
            o.chunkSize = 0.5f;
            o.seed = khy::fractureSeed(1, static_cast<uint32_t>(h));
            o.hasImpactPoint = true;
            khy::BakedFracture b = khy::bakeFracture(box, o);
            LabBreakable& lb = panes[static_cast<size_t>(i)];
            lb.mesh = b.cut.mesh;
            lb.graph = khy::BreakGraph(b.cut.mesh, b.cut.chunkOfTet, b.cut.tetStrength);
            Mat m = kGlass;
            m.fracture = 1.5e5f; // the demo's glass
            lb.graph.arm(m.fracture);
            lb.mat = m;
            lb.origin = { jx * 2.0f, 8.0f, jz * 2.0f };
            lb.partOf.assign(b.cut.mesh.tets.size(), nullptr);
            lb.localOf.assign(b.cut.mesh.tets.size(), 0);
            std::vector<uint32_t> all(b.cut.mesh.tets.size());
            for (uint32_t t = 0; t < all.size(); ++t) all[t] = t;
            spawnPart(scene, lb, all, nullptr, { 0.0f, -20.0f, 0.0f });
        }
        double total = 0.0, worst = 0.0;
        int worstAt = 0;
        double stage[FM_STEP_STAGE_COUNT] = {};
        double pairs = 0.0, contacts = 0.0;
        for (int step = 0; step < steps; ++step) {
            const double t0 = nowMs();
            FmUpdateScene(scene, 1.0f / 60.0f);
            for (LabBreakable& lb : panes) updateBreakable(scene, lb);
            const double dt = nowMs() - t0;
            total += dt;
            if (dt > worst) { worst = dt; worstAt = step; }
            const FmStepStageTimes& st = FmGetSceneStepStageTimes(*scene);
            double prev = 0.0;
            for (int k = 0; k < FM_STEP_STAGE_COUNT; ++k) {
                stage[k] += std::max(0.0, st.endUs[k] - prev) / 1000.0;
                prev = std::max(prev, st.endUs[k]);
            }
            pairs += st.numBroadPhasePairs;
            contacts += st.numDistanceContacts;
        }
        size_t pieces = 0;
        for (const LabBreakable& lb : panes) pieces += lb.parts.size();
        std::printf("%5d %6d %8.2f %8.2f   |", n, steps, total / steps, worst);
        for (double v : stage) std::printf(" %6.2f", v / steps);
        std::printf("  | %6zu %6.0f %9.0f  %d\n", pieces, pairs / steps, contacts / steps, worstAt);
        for (LabBreakable& lb : panes)
            for (Object* p : lb.parts) destroy(scene, p);
        FmDestroyScene(scene);
    }
    return 0;
}

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "fracture";
    if (mode == "fracture") {
        std::string pattern = argc > 2 ? argv[2] : "all";
        int seeds = argc > 3 ? khy::toInt(argv[3]) : 20;
        int threads = argc > 4 ? khy::toInt(argv[4]) : 1;
        return runFracture(pattern, seeds, threads);
    }
    if (mode == "volcano")
        return runVolcano(static_cast<float>(argc > 2 ? khy::toDouble(argv[2]) : 30.0), argc > 3 ? khy::toInt(argv[3]) : 1, static_cast<float>(argc > 4 ? khy::toDouble(argv[4]) : 2.0),
                          argc > 5 ? khy::toInt(argv[5]) : 150, argc > 6 ? khy::toInt(argv[6]) : 0);
    if (mode == "shoot") return runShoot(argc > 2 ? argv[2] : "voronoi", static_cast<float>(argc > 3 ? khy::toDouble(argv[3]) : 18.0));
    if (mode == "freefall") {
        ThreadPool pool(1);
        const PoolScope poolScope(&pool);
        FmScene* scene = makeScene(1, 4, 256);
        khy::TetMeshData box = gridBox({ 8, 4, 4 }, { 1.0f, 0.5f, 0.5f });
        Mat m = kStone;
        m.fracture = 1e20f;
        Object* o = spawn(scene, box, { 0.0f, 8.0f, 0.0f }, m, {}, {}, { 0.0f, -20.0f, 0.0f });
        for (int step = 0; step < 30; ++step) {
            float mx = 0.0f;
            for (uint t = 0; t < FmGetNumTets(*o->mesh); ++t) mx = std::max(mx, FmGetTetMaxStress(*o->mesh, t));
            std::printf("step %d y %.2f max stress %.1f\n", step, static_cast<double>(FmGetVertPosition(*o->mesh, 0).y), static_cast<double>(mx));
            FmUpdateScene(scene, 1.0f / 60.0f);
        }
        return 0;
    }
    if (mode == "rest") return runRest(argc > 2 ? khy::toInt(argv[2]) : 3);
    if (mode == "bodyspawn") return runBodySpawn(argc > 2 ? khy::toInt(argv[2]) : 1, argc > 3 ? khy::toInt(argv[3]) : 6, argc > 4 ? argv[4] : "1,2,4,8");
    if (mode == "bodies") return runBodies(argc > 2 ? khy::toInt(argv[2]) : 1, argc > 3 ? argv[3] : "1,2,4,8", argc > 4 ? argv[4] : "perf.csv");
    if (mode == "slabs") return runSlabs(argc > 2 ? khy::toInt(argv[2]) : 5, argc > 3 ? khy::toInt(argv[3]) : 1, argc > 4 ? khy::toInt(argv[4]) : 600);
    if (mode == "bodycase") return runBodyCase(argc > 2 ? argv[2] : "all", argc > 3 ? khy::toInt(argv[3]) : 1);
    std::printf("usage: khy_physics_lab fracture [voronoi|splinters|shards|radial|all] [seeds] [threads]\n");
    return 2;
}
