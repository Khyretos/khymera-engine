#include "JoltCloth.h"
#include "khy/Parse.h"

#include "khy/ClothGpu.h"
#include "khy/Log.h"
#include "khy/Profiler.h"

#include <Jolt/Core/JobSystem.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CollideSoftBodyVertexIterator.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/SoftBody/SoftBodyCreationSettings.h>
#include <Jolt/Physics/SoftBody/SoftBodyManifold.h>
#include <Jolt/Physics/SoftBody/SoftBodyMotionProperties.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <condition_variable>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace khy::detail {

namespace {

constexpr float kAirDensity = 1.225f; // kg/m^3
constexpr float kAssumedStep = 1.0f / 60.0f; // RigidWorld's collision step length
constexpr uint8_t kTangledSteps = 16;         // Cloth::undoneStreak at which a vertex is let go (no sub-steps only)
constexpr int kMaxPasses = 4;                 // protection narrow-phase passes per step, at most
constexpr size_t kHairPart = 64;              // guide strands per hair soft body
constexpr float kBusyMotion = 0.5f;           // thicknesses moved since the last pass that make a patch busy (focus)
constexpr uint32_t kPatchTriangles = 32;      // triangles per patch (ClothSystem::markPatches)
constexpr int64_t kMaxBoxCells = 4096;       // cells one box may cover in the protection's grids
constexpr uint32_t kMaxPatchBits = 8192;      // patches in all at most for the pair bit matrix (8 MB)
// A connected piece of surface whose normals all stay within this of one
// direction for the whole step can't pass through itself (Volino and
// Magnenat-Thalmann 1994; Provot 1997): just under 90 degrees.
constexpr float kFlatEnough = 1.5f;
// While the pass is undoing crossings, each collision step is cut in
// RigidWorld::Settings::clothSubsteps and the pass runs between them, not
// only after the solver's last sub-step. Layers a solid presses together
// (sheets over a ball) are then kept apart as they are pressed, a little
// at a time: fixed all at once afterwards, the solver springs back from
// the fix and the layers work their way through each other.
constexpr uint32_t kCalmUpdates = 30; // updates with no crossing undone before sub-steps stop
constexpr uint32_t kRecrossWithin = 8; // updates after the sub-steps stop in which a crossing again keeps them on longer
constexpr uint32_t kCalmMost = 1920;   // updates: the longest that can be (32 s)
// Fewer sub-steps while layers only rest (Settings::clothRestSubsteps,
// beginStep). "Rest" is kRestAfter updates in a row in which nothing was
// undone and no awake vertex moved more than kRestMotion of the thinnest
// cloth's thickness between two passes at the rest count. Half a thickness
// is where a patch counts as moving for the focus too (kBusyMotion). The
// thinnest cloth, not the mover's own: a wool throw (16 mm) falling at two
// of its thicknesses an update is eight of the silk sheet's (4 mm) under
// it, and landing at 3 sub-steps it went through the layers for good
// (1,480 edges in one update, none at 6). The wait: taking over at once, a shirt's
// armpit crossed again right after it was put back.
constexpr float kRestMotion = 0.5f;
constexpr uint32_t kRestAfter = 15;
// A cloth under Full protection is put to sleep once it has stayed put
// for a second: over each half second, on average it moved less than
// kSettledMean and no vertex more than kSettledMost (net, so a vertex
// trembling in place counts as still). Jolt's own test (every vertex under
// 0.17 m/s at every step) never passes for layers resting on each other,
// which the pass keeps nudging apart by a fraction of a millimetre, so a
// settled bed cost as much as a falling one. (A sheet held apart from
// the layers over and under it creeps a centimetre a second as they are
// nudged apart: that too is settled.)
constexpr float kSettledMean = 0.012f;     // m/s
constexpr float kSettledMost = 0.06f;      // m/s
constexpr uint32_t kSettleWindow = 30;     // updates
constexpr uint32_t kSettledWindows = 2;
constexpr float kRestBand = 0.8f;         // share of the cloth's thickness: closer than this, layers are pushed apart; from it up, only kept from coming closer
constexpr float kCalmFrom = 0.08f;         // m/s: mean speed below which a cloth is helped to rest (settle())
constexpr float kCalmWind = 0.6f;          // m/s: wind (times ClothDesc::wind) on it above which it isn't
constexpr uint8_t kUnderWornUpdates = 20; // updates a world cloth's vertex counts as between a worn cloth and its body after it last was
constexpr float kWindWake = 0.25f;         // m/s: change in the wind on a cloth asleep (times ClothDesc::wind) that wakes it
constexpr float kCalmDamping = 0.06f;      // share of its speed it loses an update when fully calmed
constexpr uint64_t kSearchProbe = 64;      // searches: the slower of GPU and CPU pair search is timed again this often (at first)
constexpr uint64_t kSearchProbeMost = 4096; // ... and at most this seldom, while it stays kProbeSlower times slower
constexpr double kProbeSlower = 1.5;
constexpr uint32_t kSafeRounds = 32;        // failSafe(): rounds of putting back at most (each only adds vertices)
constexpr uint8_t kSafeSteps = 4;            // failSafe(): put back in this many steps (a round each) at most
constexpr float kSafeWornWeight = 50.0f;     // failSafe(): a worn cloth's vertex counts this many times its mass in its group's velocity

// A joint's pose a share t of the way from a to b: rotation slerped,
// translation and scale blended (skinBetween(), failSafe()).
glm::mat4 blendPose(const glm::mat4& a, const glm::mat4& b, float t) {
    const glm::vec3 sa(glm::length(glm::vec3(a[0])), glm::length(glm::vec3(a[1])), glm::length(glm::vec3(a[2])));
    const glm::vec3 sb(glm::length(glm::vec3(b[0])), glm::length(glm::vec3(b[1])), glm::length(glm::vec3(b[2])));
    const glm::mat3 ra(glm::vec3(a[0]) / sa.x, glm::vec3(a[1]) / sa.y, glm::vec3(a[2]) / sa.z);
    const glm::mat3 rb(glm::vec3(b[0]) / sb.x, glm::vec3(b[1]) / sb.y, glm::vec3(b[2]) / sb.z);
    const glm::mat3 r = glm::mat3_cast(glm::slerp(glm::quat_cast(ra), glm::quat_cast(rb), t));
    const glm::vec3 s = glm::mix(sa, sb, t);
    glm::mat4 m(1.0f);
    for (int i = 0; i < 3; ++i) m[i] = glm::vec4(r[i] * s[i], 0.0f);
    m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t), 1.0f);
    return m;
}

constexpr uint32_t kLookPairs = 2048;       // narrow-phase pairs in a step from which the threads look first (protect())
constexpr float kCornerSlop = 0.25f;       // thicknesses: a solid's corner this far into a triangle is left be
constexpr float kFlatContact = 0.9f;       // cos: vertices of a triangle resting on faces further apart than this straddle an edge
constexpr float kDrawLiftMost = 0.016f;   // m: the most a triangle is lifted as drawn (awake), or kCornerLift thicknesses if more
constexpr float kDrawLiftKeep = 0.95f;    // as drawn, a lift no longer needed sinks back to this share an update
constexpr uint8_t kDrawLiftHold = 90;     // updates a lift is kept as it was, after it was last needed, before it sinks back
constexpr float kCornerLift = 2.0f;        // thicknesses: the most a triangle is lifted off a solid's corner
// As drawn, a cloth is laid onto what it rests on (restAsDrawn()).
constexpr float kRestShown = 0.0015f;     // m: the gap left between a drawn layer and what it lies on
constexpr float kRestReach = 1.5f;        // thicknesses: further off than this, it doesn't rest on it
constexpr float kRestUp = 0.3f;           // cos: rests on what's under it, from about 70 degrees off level up
constexpr float kRestFade = 0.5f;         // per edge, how much of its neighbours' a vertex resting on nothing is laid down
constexpr float kRestFollow = 0.2f;       // share of the way to a deeper lay an update (smooth); shallower at once
constexpr std::chrono::microseconds kCrewSpin{50}; // how long the crew's threads wait for the next phase before they sleep
// A patch the pass moved a vertex of stays busy this many passes (about
// two updates with sub-steps): between sub-steps, only pairs with a busy
// patch are looked at (Settings::clothSubstepFocus).
constexpr uint8_t kBusyPasses = 16;
constexpr uint32_t kUntangleEvery = 4; // updates between looks for cloth already through cloth (untangle())
constexpr size_t kUntangleDirtyMost = 64; // untangle(): past this many edges put back in one call, every later edge gets the real test
constexpr float kUntangleThin = 0.05f; // sine of a triangle's first corner under which untangle()'s look on threads trusts no arithmetic
constexpr float kUntangleSlack = 0.001f; // m: untangle()'s look on threads keeps its bounds this clear of rounding (planes a tenth of it)
constexpr float kMostPerPass = 3.0f;  // the pass moves a vertex at most this x (thickness + a tenth of an edge)

// Adds its scope's time to one of ClothStepParts' stages (PF3), and is
// the profiler zone of the same name (KHY_CLOTH_PART). Unlike
// Profiler::Scope it can end before its block does (stop()); zones still
// have to end in the order they nest.
class PartTimer {
public:
    PartTimer(double& into, uint32_t zone) : m_into(&into), m_zone(zone) {
        Profiler& p = Profiler::get();
        m_zoneStart = p.capturing() ? p.nowUs() : -1.0;
        if constexpr (Profiler::kTracy) m_tracy = p.tracyBegin(zone);
    }
    ~PartTimer() { stop(); }
    PartTimer(const PartTimer&) = delete;
    PartTimer& operator=(const PartTimer&) = delete;
    // Ends it early (once; the destructor then adds nothing).
    void stop() {
        if (!m_into) return;
        *m_into += m_watch.ms();
        m_into = nullptr;
        Profiler& p = Profiler::get();
        if constexpr (Profiler::kTracy) p.tracyEnd(m_tracy);
        if (m_zoneStart >= 0.0) p.zone(m_zone, m_zoneStart, p.nowUs() - m_zoneStart);
    }

private:
    double* m_into;
    uint32_t m_zone;
    Stopwatch m_watch;
    double m_zoneStart = -1.0;
    Profiler::TracyZone m_tracy{};
};
#define KHY_CLOTH_PART_AS(name, stage)                                                              \
    static const uint32_t clothPartZone_##stage = ::khy::Profiler::get().intern("Cloth." #stage); \
    PartTimer name(m_parts.stage, clothPartZone_##stage)
#define KHY_CLOTH_PART(stage) KHY_CLOTH_PART_AS(clothPartTimer_##stage, stage)

// Sets a flag other worker threads may set too. The Android NDK's libc++
// has no std::atomic_ref yet; the builtin is the same relaxed store.
void setFlag(uint8_t& flag) {
#if defined(__cpp_lib_atomic_ref)
    std::atomic_ref<uint8_t>(flag).store(1, std::memory_order_relaxed);
#else
    __atomic_store_n(&flag, uint8_t(1), __ATOMIC_RELAXED);
#endif
}

// Counts one more where other worker threads may count too (the
// coloured first pass, task 134c).
void countUp(uint32_t& n) {
#if defined(__cpp_lib_atomic_ref)
    std::atomic_ref<uint32_t>(n).fetch_add(1, std::memory_order_relaxed);
#else
    __atomic_fetch_add(&n, uint32_t(1), __ATOMIC_RELAXED);
#endif
}

JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
glm::vec3 toG(JPH::Vec3Arg v) { return glm::vec3(v.GetX(), v.GetY(), v.GetZ()); }
JPH::Mat44 toJ(const glm::mat4& m) {
    return JPH::Mat44(JPH::Vec4(m[0][0], m[0][1], m[0][2], m[0][3]), JPH::Vec4(m[1][0], m[1][1], m[1][2], m[1][3]),
                      JPH::Vec4(m[2][0], m[2][1], m[2][2], m[2][3]), JPH::Vec4(m[3][0], m[3][1], m[3][2], m[3][3]));
}
glm::mat4 toG(const JPH::RMat44& m) {
    glm::mat4 out(1.0f);
    for (int c = 0; c < 3; ++c) out[c] = glm::vec4(toG(m.GetColumn3(static_cast<JPH::uint>(c))), 0.0f);
    const JPH::RVec3 t = m.GetTranslation();
    out[3] = glm::vec4(float(t.GetX()), float(t.GetY()), float(t.GetZ()), 1.0f);
    return out;
}

JPH::SoftBodyMotionProperties* softOf(JPH::Body& b) { return static_cast<JPH::SoftBodyMotionProperties*>(b.GetMotionProperties()); }

// Barycentric coordinates of p's projection onto triangle abc.
glm::vec3 barycentric(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 v0 = b - a, v1 = c - a, v2 = p - a;
    const float d00 = glm::dot(v0, v0), d01 = glm::dot(v0, v1), d11 = glm::dot(v1, v1);
    const float d20 = glm::dot(v2, v0), d21 = glm::dot(v2, v1);
    const float den = d00 * d11 - d01 * d01;
    if (std::fabs(den) < 1e-20f) return glm::vec3(-1.0f);
    const float v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den;
    return glm::vec3(1.0f - v - w, v, w);
}

bool inside(const glm::vec3& bc, float margin) { return bc.x >= -margin && bc.y >= -margin && bc.z >= -margin; }

// Closest points of segments p0p1 and q0q1: p0 + s (p1 - p0) and q0 + t (q1 - q0)
// (Ericson, Real-Time Collision Detection 5.1.9).
void closestSegments(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& q0, const glm::vec3& q1, float& s, float& t) {
    const glm::vec3 d1 = p1 - p0, d2 = q1 - q0, r = p0 - q0;
    const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    s = t = 0.0f;
    if (a <= 1e-12f && e <= 1e-12f) return;
    if (a <= 1e-12f) {
        t = std::clamp(f / e, 0.0f, 1.0f);
        return;
    }
    const float c = glm::dot(d1, r);
    if (e <= 1e-12f) {
        s = std::clamp(-c / a, 0.0f, 1.0f);
        return;
    }
    const float b = glm::dot(d1, d2), den = a * e - b * b;
    s = den > 1e-12f ? std::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.0f;
    t = (b * s + f) / e;
    if (t < 0.0f) {
        t = 0.0f;
        s = std::clamp(-c / a, 0.0f, 1.0f);
    } else if (t > 1.0f) {
        t = 1.0f;
        s = std::clamp((b - c) / a, 0.0f, 1.0f);
    }
}

// Cells of the protection pass's hash covering box lo..hi, or false when
// the box is not finite or spans more than maxCells (flung across the
// room in one step: nothing sane to test).
// The cells a box covers. Only a box that isn't finite, or covers more
// than kMaxBoxCells (a cloth teleported by reset), is left out: anything
// moving fast gets a bigger box, never a skipped one.
bool cellBox(const glm::vec3& lo, const glm::vec3& hi, float inv, glm::ivec3& a, glm::ivec3& b) {
    if (!std::isfinite(lo.x + lo.y + lo.z + hi.x + hi.y + hi.z)) return false;
    auto cellOf = [inv](float v) { return int(std::clamp(std::floor(v * inv), -1.0e6f, 1.0e6f)); };
    a = glm::ivec3(cellOf(lo.x), cellOf(lo.y), cellOf(lo.z));
    b = glm::ivec3(cellOf(hi.x), cellOf(hi.y), cellOf(hi.z));
    const glm::ivec3 span = b - a + 1;
    return int64_t(span.x) * span.y * span.z <= kMaxBoxCells;
}

uint32_t hashCell(int x, int y, int z) { return uint32_t(x) * 92837111u ^ uint32_t(y) * 689287499u ^ uint32_t(z) * 283923481u; }

} // namespace

// The protection pass's own threads (parallel()). The pass runs about ten
// short parallel phases one after another; through Jolt's job system
// (a job each, a barrier, its threads woken each time) the whole pass took
// 8% longer, measured. These threads wait a moment for the next phase
// (kCrewSpin), then sleep until the next pass.
struct ClothSystem::Crew {
    struct Task {
        const std::function<void(uint32_t)>* job = nullptr;
        uint32_t count = 0;
        std::atomic<uint32_t> next{0}, done{0};
    };
    explicit Crew(int helpers) {
        for (int i = 0; i < helpers; ++i) threads.emplace_back([this] { loop(); });
    }
    ~Crew() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quit = true;
        }
        wake.notify_all();
        for (std::thread& t : threads) t.join();
    }
    // job(i) for every i in [0, count), on these threads and this one.
    void run(uint32_t count, const std::function<void(uint32_t)>& job) {
        auto task = std::make_shared<Task>();
        task->job = &job;
        task->count = count;
        {
            std::lock_guard<std::mutex> lock(mutex);
            current = task;
            generation.fetch_add(1, std::memory_order_release);
        }
        if (sleeping.load(std::memory_order_acquire) > 0) wake.notify_all();
        work(*task);
        while (task->done.load(std::memory_order_acquire) < count) std::this_thread::yield();
    }

private:
    // (A thread late to a task finds every index taken and never calls
    // job: the caller has returned by then, and job with it.)
    static void work(Task& t) {
        for (uint32_t i; (i = t.next.fetch_add(1, std::memory_order_relaxed)) < t.count;) {
            (*t.job)(i);
            t.done.fetch_add(1, std::memory_order_release);
        }
    }
    void loop() {
        uint64_t seen = 0;
        for (;;) {
            // determinism: ok (how long a worker spins before sleeping; no result depends on it)
            const auto until = std::chrono::steady_clock::now() + kCrewSpin;
            while (generation.load(std::memory_order_acquire) == seen && std::chrono::steady_clock::now() < until) std::this_thread::yield(); // determinism: ok
            std::shared_ptr<Task> task;
            {
                std::unique_lock<std::mutex> lock(mutex);
                if (generation.load(std::memory_order_relaxed) == seen && !quit) {
                    sleeping.fetch_add(1, std::memory_order_acq_rel);
                    wake.wait(lock, [&] { return quit || generation.load(std::memory_order_relaxed) != seen; });
                    sleeping.fetch_sub(1, std::memory_order_acq_rel);
                }
                if (quit) return;
                seen = generation.load(std::memory_order_relaxed);
                task = current;
            }
            work(*task);
        }
    }
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable wake;
    std::shared_ptr<Task> current;
    std::atomic<uint64_t> generation{0};
    std::atomic<int> sleeping{0};
    bool quit = false;
};

ClothSystem::ClothSystem(JPH::PhysicsSystem& system, JPH::ObjectLayer layer, JPH::TempAllocator& temp, JPH::JobSystem* jobs, int substeps,
                         bool focus)
    : m_system(system), m_layer(layer), m_temp(temp), m_jobs(jobs) {
    m_substeps = std::clamp(substeps, 1, 16);
    m_focus = focus;
    if (const char* e = std::getenv("KHY_CLOTH_FOCUS")) m_focus = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_LIFT_HOLD")) m_liftHold = *e == '1' ? 1 : *e == '0' ? 0 : -1;
    if (const char* e = std::getenv("KHY_CLOTH_REST_DRAWN")) {
        m_restDrawn = *e != '0';
        m_restDrawnFixed = true;
    }
    if (const char* e = std::getenv("KHY_CLOTH_UNTANGLE")) m_untangle = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_UNTANGLE_CREASES")) m_skipCreases = *e == '0';
    if (const char* e = std::getenv("KHY_CLOTH_UNTANGLE_LOOK")) m_untangleLook = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_NARROW_LOOK")) m_narrowLook = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_TILES")) m_tiles = *e == '1';
    if (const char* e = std::getenv("KHY_CLOTH_FAIL_SAFE")) m_failSafe = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_FAIL_SAFE_WORN")) m_failSafeWorn = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_FAIL_SAFE_HALF")) m_safeHalf = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_EDGE_ENDS")) m_eeEnds = *e != '0';
    if (const char* e = std::getenv("KHY_CLOTH_REST_SUBSTEPS")) {
        m_restSubsteps = std::clamp(khy::toInt(e), 0, 16);
        m_restFixed = true;
    }
    if (const char* e = std::getenv("KHY_CLOTH_GPU_CHECK")) m_gpuCheck = *e == '1';
    if (const char* e = std::getenv("KHY_CLOTH_TIMING")) m_timingEvery = uint32_t(std::max(0, khy::toInt(e) == 1 ? 60 : khy::toInt(e)));
    m_system.AddStepListener(this);
    m_system.SetSoftBodyContactListener(this);
}

ClothSystem::~ClothSystem() {
    m_system.RemoveStepListener(this);
    m_system.SetSoftBodyContactListener(nullptr);
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    for (auto& [id, c] : m_cloths) {
        if (bi.IsAdded(c.body)) bi.RemoveBody(c.body);
        bi.DestroyBody(c.body);
    }
}

uint32_t ClothSystem::add(const ClothDesc& d, uint32_t reuse) {
    const ClothMesh& mesh = d.mesh;
    const size_t n = mesh.positions.size();
    if (n < 2) return 0;
    Cloth c;
    c.desc = std::make_shared<const ClothDesc>(d);
    c.level = d.protection;
    c.fabric = d.fabric;
    c.wind = std::max(0.0f, d.wind);
    c.rest = mesh.positions;
    c.tris = mesh.indices;
    c.bindPose = d.bindPose.empty() ? std::vector<glm::mat4>{ glm::mat4(1.0f) } : d.bindPose;

    glm::vec3 centroid(0.0f);
    for (const glm::vec3& p : mesh.positions) centroid += p;
    centroid /= float(n);

    // Lumped masses: a third of each adjacent triangle's area (threads of
    // a net: half of each thread's length times a nominal width).
    std::vector<float> mass(n, 0.0f);
    c.restArea.resize(c.tris.size() / 3);
    double edgeSum = 0.0;
    size_t edgeCount = 0;
    for (size_t t = 0; t + 2 < c.tris.size(); t += 3) {
        const glm::vec3 &a = c.rest[c.tris[t]], &b = c.rest[c.tris[t + 1]], &e = c.rest[c.tris[t + 2]];
        const float area = 0.5f * glm::length(glm::cross(b - a, e - a));
        c.restArea[t / 3] = area;
        for (int k = 0; k < 3; ++k) mass[c.tris[t + size_t(k)]] += area * d.fabric.density / 3.0f;
        edgeSum += double(glm::length(b - a) + glm::length(e - b) + glm::length(a - e));
        edgeCount += 3;
    }
    for (size_t i = 0; i + 1 < mesh.lines.size(); i += 2) {
        const float len = glm::length(c.rest[mesh.lines[i]] - c.rest[mesh.lines[i + 1]]);
        edgeSum += double(len);
        ++edgeCount;
        if (c.tris.empty())
            for (int k = 0; k < 2; ++k) mass[mesh.lines[i + size_t(k)]] += 0.5f * len * 0.01f * d.fabric.density;
    }
    c.meanEdge = edgeCount ? float(edgeSum / double(edgeCount)) : 0.05f;
    float meanMass = 0.0f;
    for (float& m : mass) {
        m = std::max(m, 1e-6f);
        meanMass += m;
    }
    meanMass /= float(n);
    if (d.contactMass > 0.0f) c.contactInvMassScale = std::min(1.0f, meanMass / d.contactMass);
    // Thicker than half an edge and neighbouring vertices would be pushed
    // apart by the self-collision pass even when the cloth lies flat.
    c.thickness = std::min(d.fabric.thickness, 0.45f * c.meanEdge);

    std::vector<bool> pinned(n, false);
    for (uint32_t p : d.pinned)
        if (p < n) pinned[p] = true;

    JPH::Ref<JPH::SoftBodySharedSettings> s = new JPH::SoftBodySharedSettings;
    s->mVertices.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 local = mesh.positions[i] - centroid;
        s->mVertices[i] = JPH::SoftBodySharedSettings::Vertex(JPH::Float3(local.x, local.y, local.z), JPH::Float3(0, 0, 0),
                                                               pinned[i] ? 0.0f : 1.0f / mass[i]);
    }
    for (size_t t = 0; t + 2 < c.tris.size(); t += 3) {
        JPH::SoftBodySharedSettings::Face f(c.tris[t], c.tris[t + 1], c.tris[t + 2]);
        if (!f.IsDegenerate()) s->AddFace(f);
    }
    // Softness -> XPBD compliance: alpha = softness * w * dt^2, so one
    // sub-step fixes 2 / (2 + softness) of the error (see Fabric).
    const float sub = kAssumedStep / float(std::max(1, d.fabric.iterations));
    const float scale = sub * sub / meanMass;
    const bool tethers = d.protection != ClothProtection::Off && !d.pinned.empty();
    JPH::SoftBodySharedSettings::VertexAttributes attr(d.fabric.stretch * scale, d.fabric.shear * scale, d.fabric.bend * scale,
                                                       tethers ? JPH::SoftBodySharedSettings::ELRAType::GeodesicDistance
                                                               : JPH::SoftBodySharedSettings::ELRAType::None,
                                                       std::max(1.0f, d.fabric.maxStretch));
    s->CreateConstraints(&attr, 1, JPH::SoftBodySharedSettings::EBendType::Distance);
    // Seams: threads between the vertices sewn together, as long as they
    // start apart (setClothSewing() draws them in).
    std::vector<uint32_t> seamAt;
    for (size_t i = 0; i + 1 < mesh.seams.size(); i += 2) {
        const uint32_t a = mesh.seams[i], b = mesh.seams[i + 1];
        if (a >= n || b >= n || a == b) continue;
        seamAt.push_back(uint32_t(s->mEdgeConstraints.size()));
        c.seamPair.push_back(uint32_t(i / 2));
        JPH::SoftBodySharedSettings::Edge e(a, b, 0.0f); // (as stiff as the solver makes it: a seam doesn't give)
        e.mRestLength = glm::length(c.rest[a] - c.rest[b]);
        c.seamStart.push_back(e.mRestLength);
        s->mEdgeConstraints.push_back(e);
    }
    // Threads with no triangle (a net's loose ends): plain edges.
    if (c.tris.empty()) {
        for (size_t i = 0; i + 1 < mesh.lines.size(); i += 2)
            s->mEdgeConstraints.emplace_back(mesh.lines[i], mesh.lines[i + 1], d.fabric.stretch * scale);
        s->CalculateEdgeLengths();
    }

    // Skinning: pins follow joint pinJoint; skinned vertices their weights.
    const bool anySkin = std::any_of(d.skin.begin(), d.skin.end(), [](const ClothDesc::SkinVertex& v) { return v.maxDistance >= 0.0f; });
    if (!d.pinned.empty() || anySkin) {
        const glm::mat4 toLocal = glm::translate(glm::mat4(1.0f), -centroid);
        for (size_t j = 0; j < c.bindPose.size(); ++j)
            s->mInvBindMatrices.emplace_back(uint32_t(j), toJ(glm::inverse(toLocal * c.bindPose[j])));
        const float backStop = d.protection == ClothProtection::Off ? FLT_MAX : d.backStop;
        for (uint32_t i = 0; i < n; ++i) {
            JPH::SoftBodySharedSettings::Skinned sk;
            sk.mVertex = i;
            if (pinned[i]) {
                sk.mMaxDistance = 0.0f;
                sk.mWeights[0] = JPH::SoftBodySharedSettings::SkinWeight(std::min<uint32_t>(d.pinJoint, uint32_t(c.bindPose.size() - 1)), 1.0f);
            } else if (i < d.skin.size() && d.skin[i].maxDistance >= 0.0f) {
                const ClothDesc::SkinVertex& v = d.skin[i];
                sk.mMaxDistance = v.maxDistance;
                sk.mBackStopDistance = backStop;
                sk.mBackStopRadius = 0.5f;
                // Packed to the front: Jolt stops at the first zero weight, so
                // (0, 1) (all of a sleeve's vertex on its arm, none on the
                // torso) was skinned to nothing, the origin.
                int used = 0;
                for (int k = 0; k < 4; ++k)
                    if (v.weights[k] > 0.0f && v.joints[k] < c.bindPose.size())
                        sk.mWeights[used++] = JPH::SoftBodySharedSettings::SkinWeight(v.joints[k], v.weights[k]);
                if (used == 0) sk.mWeights[used++] = JPH::SoftBodySharedSettings::SkinWeight(0, 1.0f);
                sk.NormalizeWeights();
            } else {
                continue;
            }
            s->mSkinnedConstraints.push_back(sk);
        }
        s->CalculateSkinnedConstraintNormals();
        c.skinned = !s->mSkinnedConstraints.empty();
        c.worn = backStop < FLT_MAX && std::any_of(s->mSkinnedConstraints.begin(), s->mSkinnedConstraints.end(),
                                                   [](const JPH::SoftBodySharedSettings::Skinned& k) { return k.mMaxDistance > 0.0f; });
    }
    {
        JPH::SoftBodySharedSettings::OptimizationResults moved;
        s->Optimize(moved);
        for (uint32_t e : seamAt) c.seamEdges.push_back(e < moved.mEdgeRemap.size() ? moved.mEdgeRemap[e] : e);
        if (!c.seamEdges.empty()) c.shared = s;
    }

    JPH::SoftBodyCreationSettings cs(s, JPH::RVec3(centroid.x, centroid.y, centroid.z), JPH::Quat::sIdentity(), m_layer);
    c.iterations = std::max(1, d.fabric.iterations);
    cs.mNumIterations = uint32_t((c.iterations + m_sub - 1) / m_sub);
    cs.mLinearDamping = d.fabric.damping;
    cs.mFriction = d.fabric.friction;
    cs.mGravityFactor = d.gravity;
    cs.mVertexRadius = d.protection == ClothProtection::Off ? 0.0f : c.thickness;
    if (d.fill > 0.0f && !d.mesh.indices.empty()) {
        // Jolt pushes each face out by nRT / volume; nRT so that at the
        // shape it was made in, that's `fill`.
        double volume = 0.0;
        const auto& p = d.mesh.positions;
        for (size_t t = 0; t + 2 < d.mesh.indices.size(); t += 3)
            volume += double(glm::dot(p[d.mesh.indices[t]], glm::cross(p[d.mesh.indices[t + 1]], p[d.mesh.indices[t + 2]]))) / 6.0;
        if (volume > 0.0) cs.mPressure = float(double(d.fill) * volume);
    }
    cs.mFacesDoubleSided = true;
    const uint32_t id = reuse != 0 ? reuse : m_next++;
    cs.mUserData = id; // OnSoftBodyContactValidate finds the cloth by it
    // Full protection puts it to sleep itself (settle()), lifted off the
    // solids' corners first; Jolt would put it to sleep as it is.
    cs.mAllowSleeping = d.protection != ClothProtection::Full;
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    c.body = bi.CreateAndAddSoftBody(cs, JPH::EActivation::Activate);
    if (c.body.IsInvalid()) return 0;

    // Neighbour rings: a vertex never collides with triangles touching it
    // or its neighbours (they're its own fabric, not something to avoid).
    std::vector<std::vector<uint32_t>> rings(n);
    auto link = [&](uint32_t a, uint32_t b) { rings[a].push_back(b); rings[b].push_back(a); };
    for (size_t t = 0; t + 2 < c.tris.size(); t += 3) {
        link(c.tris[t], c.tris[t + 1]);
        link(c.tris[t + 1], c.tris[t + 2]);
        link(c.tris[t + 2], c.tris[t]);
    }
    c.ringStart.assign(n + 1, 0);
    for (size_t i = 0; i < n; ++i) {
        std::sort(rings[i].begin(), rings[i].end());
        rings[i].erase(std::unique(rings[i].begin(), rings[i].end()), rings[i].end());
        c.ringStart[i + 1] = c.ringStart[i] + uint32_t(rings[i].size());
    }
    for (auto& r : rings) c.ring.insert(c.ring.end(), r.begin(), r.end());
    // Every edge once (for the edge-against-edge half of the pass).
    for (uint32_t i = 0; i < n; ++i)
        for (uint32_t j : rings[i])
            if (j > i) {
                c.edges.push_back(i);
                c.edges.push_back(j);
            }
    buildPatches(c);
    c.stats.vertices = uint32_t(n);
    c.stats.triangles = uint32_t(c.tris.size() / 3);

    auto& stored = m_cloths.emplace(id, std::move(c)).first->second;
    m_still = 0; // a new cloth: nothing is known to be at rest (beginStep)
    // Jolt needs a skinned pose before the first step, and a hard one:
    // its previous skinned positions start out as NaN.
    if (stored.skinned) setJoints(id, stored.bindPose, true);
    return id;
}

// Hair: every guide strand a chain of vertices held by distance
// constraints (stretch along it, bend across two and three segments). The
// root and the follicle vertex are skinned hard to the head, so the strand
// leaves the scalp the way it grows; the rest may swing as far as `hold`
// lets them from their styled place.
uint32_t ClothSystem::addHair(const HairDesc& d, uint32_t reuse) {
    const size_t per = size_t(hairStrandVertices(d.style));
    const std::vector<glm::vec3> rest = hairRestPose(d);
    const size_t guides = rest.size() / per;
    if (d.roots.empty() || guides == 0) return 0;
    // Parts of neighbouring guides (hairScalp lists them crown to nape):
    // each part is its own soft body, so Jolt steps them on separate
    // threads, and their bounds stay tight.
    std::vector<uint32_t> parts;
    const size_t count = (guides + kHairPart - 1) / kHairPart;
    for (size_t k = 0; k < count; ++k) {
        const size_t first = k * guides / count, last = (k + 1) * guides / count;
        const uint32_t part = addHairPart(d, rest, first, last - first);
        if (part) parts.push_back(part);
    }
    if (parts.empty()) return 0;
    const uint32_t id = reuse != 0 ? reuse : m_next++;
    m_hairs.emplace(id, std::move(parts));
    m_hairDescs[id] = std::make_shared<const HairDesc>(d);
    return id;
}

uint32_t ClothSystem::addHairPart(const HairDesc& d, const std::vector<glm::vec3>& all, size_t firstGuide, size_t guideCount) {
    const HairStyle& st = d.style;
    const uint32_t per = uint32_t(hairStrandVertices(st));
    const std::vector<glm::vec3> rest(all.begin() + long(firstGuide * per), all.begin() + long((firstGuide + guideCount) * per));
    const size_t n = rest.size();
    const uint32_t guides = uint32_t(guideCount);
    Cloth c;
    c.hair = true;
    c.strandVerts = per;
    c.level = ClothProtection::Basic; // strands don't collide with each other (khy/Hair.h)
    c.fabric.name = "hair";
    c.fabric.airDrag = st.airDrag;
    c.hairWidth = st.width;
    c.hairVolume = std::clamp(st.volume, 0.0f, 1.0f);
    c.hairCohesion = std::clamp(st.cohesion, 0.0f, 1.0f);
    c.wind = std::max(0.0f, d.wind);
    c.thickness = st.thickness;
    c.rest = rest;
    // Hair has no triangles, so no vertex has neighbours through one: an empty table, not a missing one. The GPU
    // pair search packs every active cloth's table, and hair lying on a Full cloth is active (it crashed there on
    // the first step of a scene with both: a read through an empty vector).
    c.ringStart.assign(n + 1, 0);
    c.bindPose = { d.bindPose };
    c.hairOnCloth = d.onCloth;

    glm::vec3 centroid(0.0f);
    for (const glm::vec3& p : rest) centroid += p;
    centroid /= float(n);

    // Lumped masses: half of each neighbouring segment's length.
    std::vector<float> mass(n, 0.0f);
    std::vector<float> arc(n, 0.0f); // along the strand from the follicle
    for (uint32_t g = 0; g < guides; ++g) {
        const uint32_t b = g * per;
        for (uint32_t k = 0; k + 1 < per; ++k) {
            const float len = glm::length(rest[b + k + 1] - rest[b + k]);
            mass[b + k] += 0.5f * len * st.density;
            mass[b + k + 1] += 0.5f * len * st.density;
            if (k >= 1) arc[b + k + 1] = arc[b + k] + len;
        }
    }
    float meanMass = 0.0f;
    for (float& m : mass) {
        m = std::max(m, 1e-7f);
        meanMass += m;
    }
    meanMass /= float(n);

    JPH::Ref<JPH::SoftBodySharedSettings> s = new JPH::SoftBodySharedSettings;
    s->mVertices.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 local = rest[i] - centroid;
        const bool pinned = i % per < 2;
        s->mVertices[i] = JPH::SoftBodySharedSettings::Vertex(JPH::Float3(local.x, local.y, local.z), JPH::Float3(0, 0, 0), pinned ? 0.0f : 1.0f / mass[i]);
    }
    // Softness -> XPBD compliance as for Fabric: one sub-step fixes
    // 2 / (2 + softness) of the error. Roots are stiffer than tips.
    // Stretch: each segment. Bend: across two segments (and three in a
    // curl, which holds a spiral's turn). Distances only, no orientation:
    // Jolt's Cosserat rods were tried first, but nothing turns the first
    // rod's twist with the head (Jolt has no way to set a rod's
    // orientation), so a quick head turn could flip a strand's rest curve
    // from down to up.
    const float sub = kAssumedStep / float(std::max(1, st.iterations));
    const float scale = sub * sub / meanMass;
    const float stiffRoot = std::clamp(st.stiffRoot, 0.0f, 1.0f);
    const float pulledOut = 1.0f / (1.0f - std::clamp(st.shrinkage, 0.0f, 0.9f));
    for (uint32_t g = 0; g < guides; ++g) {
        const uint32_t b = g * per;
        for (uint32_t k = 0; k + 1 < per; ++k) {
            const float along = per > 3 ? float(k) / float(per - 3) : 1.0f;
            const float bend = st.bend * glm::mix(stiffRoot, 1.0f, std::min(along, 1.0f)) * scale;
            if (k >= 1) s->mEdgeConstraints.emplace_back(b + k, b + k + 1, st.stretch * scale); // root to follicle: both on the head
            if (k + 2 < per) s->mEdgeConstraints.emplace_back(b + k, b + k + 2, bend);
            if (st.curl > 0.0f && k + 3 < per) s->mEdgeConstraints.emplace_back(b + k, b + k + 3, bend);
        }
        // Tethers from the follicle: never longer than maxStretch x the
        // length along the strand (a curl may be pulled out, not through),
        // or, for shrinking coils, than the hair pulled straight.
        for (uint32_t k = 2; k < per; ++k)
            s->mLRAConstraints.emplace_back(b + 1, b + k, std::max(1.0f, st.maxStretch) * pulledOut * arc[b + k]);
    }
    s->CalculateEdgeLengths();

    const glm::mat4 toLocal = glm::translate(glm::mat4(1.0f), -centroid);
    s->mInvBindMatrices.emplace_back(0u, toJ(glm::inverse(toLocal * d.bindPose)));
    // Every vertex is skinned: as far from its styled place as `hold` lets
    // it (hanging free, hold 0: its length, which setHairMotion lifts at
    // natural), setHairMotion scaling it down to none (solid).
    // HairDesc::holds: per root, over the style's (hair framing the face).
    auto holdOf = [&](size_t g) { return std::clamp(firstGuide + g < d.holds.size() ? d.holds[firstGuide + g] : st.hold, 0.0f, 1.0f); };
    c.hairFree = true;
    for (uint32_t g = 0; g < guides; ++g) c.hairFree = c.hairFree && holdOf(g) <= 0.0f;
    for (uint32_t i = 0; i < n; ++i) {
        JPH::SoftBodySharedSettings::Skinned sk;
        sk.mVertex = i;
        sk.mMaxDistance = i % per < 2 ? 0.0f : std::max(arc[i] * (1.0f - holdOf(i / per)), st.thickness);
        sk.mWeights[0] = JPH::SoftBodySharedSettings::SkinWeight(0, 1.0f);
        s->mSkinnedConstraints.push_back(sk);
    }
    c.skinned = true;
    s->Optimize();

    JPH::SoftBodyCreationSettings cs(s, JPH::RVec3(centroid.x, centroid.y, centroid.z), JPH::Quat::sIdentity(), m_layer);
    c.iterations = c.baseIterations = std::max(1, st.iterations);
    cs.mNumIterations = uint32_t((c.iterations + m_sub - 1) / m_sub);
    cs.mLinearDamping = st.damping;
    cs.mFriction = st.friction;
    cs.mGravityFactor = st.gravity;
    cs.mVertexRadius = st.thickness;
    const uint32_t id = m_next++;
    cs.mUserData = id;
    cs.mAllowSleeping = true;
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    c.body = bi.CreateAndAddSoftBody(cs, JPH::EActivation::Activate);
    if (c.body.IsInvalid()) return 0;
    c.stats.vertices = uint32_t(n);
    {
        double seg = 0.0;
        size_t segs = 0;
        for (size_t i = 0; i + 1 < n; ++i)
            if ((i + 1) % per != 0 && i % per >= 1) {
                seg += static_cast<double>(glm::length(rest[i + 1] - rest[i]));
                ++segs;
            }
        c.meanEdge = segs ? float(seg / double(segs)) : 0.02f;
    }
    m_cloths.emplace(id, std::move(c));
    setHairMotionOf(m_cloths.at(id), 1.0f);
    setJoints(id, { d.bindPose }, true);
    return id;
}

size_t ClothSystem::clothCount() const {
    return size_t(std::count_if(m_cloths.begin(), m_cloths.end(), [](const auto& e) { return !e.second.hair; }));
}

std::vector<uint32_t> ClothSystem::hairIds() const {
    std::vector<uint32_t> ids;
    ids.reserve(m_hairs.size());
    for (const auto& [id, parts] : m_hairs) ids.push_back(id);
    std::sort(ids.begin(), ids.end()); // the order they were added in
    return ids;
}

const HairDesc* ClothSystem::hairDesc(uint32_t id) const {
    auto it = m_hairDescs.find(id);
    return it == m_hairDescs.end() ? nullptr : it->second.get();
}

// The strands' stiffness is built into Jolt's shared settings (each
// segment's compliance, the tethers), so a change makes the soft bodies
// anew from the new description, under the same id, and carries over where
// every vertex is and how fast it moves, the head it follows and how much
// it moves: the hair goes on from where it was instead of falling back to
// its rest pose. Not for a different number of strands or segments.
bool ClothSystem::retuneHair(uint32_t id, const HairDesc& d) {
    auto it = m_hairs.find(id);
    auto old = m_hairDescs.find(id);
    if (it == m_hairs.end() || old == m_hairDescs.end()) return false;
    if (d.roots.size() != old->second->roots.size() || hairStrandVertices(d.style) != hairStrandVertices(old->second->style)) return false;
    const std::vector<uint32_t> parts = it->second;
    std::vector<glm::vec3> pos, vel;
    glm::mat4 head = d.bindPose;
    bool followsHead = false;
    const float motion = hairMotion(id);
    for (uint32_t p : parts) {
        auto c = m_cloths.find(p);
        if (c == m_cloths.end()) return false;
        if (!followsHead && !c->second.jointsNow.empty()) {
            head = c->second.jointsNow.front();
            followsHead = true;
        }
        JPH::BodyLockRead lock(m_system.GetBodyLockInterface(), c->second.body);
        if (!lock.Succeeded()) return false;
        const JPH::Body& b = lock.GetBody();
        const JPH::RMat44 com = b.GetCenterOfMassTransform();
        for (const auto& v : static_cast<const JPH::SoftBodyMotionProperties*>(b.GetMotionProperties())->GetVertices()) {
            const JPH::RVec3 w = com * v.mPosition;
            pos.emplace_back(float(w.GetX()), float(w.GetY()), float(w.GetZ()));
            vel.push_back(toG(v.mVelocity));
        }
    }
    for (uint32_t p : parts) remove(p);
    m_hairs.erase(it);
    m_hairDescs.erase(old);
    if (addHair(d, id) != id) return false;
    if (motion != 1.0f) setHairMotion(id, motion);
    if (followsHead) setHairJoint(id, head);
    if (motion <= 0.0f) return true; // solid: put where the style has it by setHairJoint
    size_t at = 0;
    for (uint32_t p : m_hairs.at(id)) {
        Cloth& c = m_cloths.at(p);
        JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
        if (!lock.Succeeded()) return false;
        JPH::Body& b = lock.GetBody();
        const JPH::RMat44 inv = b.GetCenterOfMassTransform().InversedRotationTranslation();
        auto& verts = softOf(b)->GetVertices();
        for (size_t i = 0; i < verts.size() && at + i < pos.size(); ++i) {
            verts[i].mPosition = JPH::Vec3(inv * JPH::RVec3(pos[at + i].x, pos[at + i].y, pos[at + i].z));
            verts[i].mPreviousPosition = verts[i].mPosition;
            if (verts[i].mInvMass > 0.0f) verts[i].mVelocity = toJ(vel[at + i]);
        }
        at += verts.size();
    }
    for (uint32_t p : m_hairs.at(id)) m_system.GetBodyInterface().ActivateBody(m_cloths.at(p).body);
    return true;
}

bool ClothSystem::hairPositions(uint32_t id, std::vector<glm::vec3>& out) const {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return false;
    out.clear();
    std::vector<glm::vec3> part;
    for (uint32_t p : it->second) {
        if (!positions(p, part)) return false;
        out.insert(out.end(), part.begin(), part.end());
    }
    return true;
}

void ClothSystem::setHairJoint(uint32_t id, const glm::mat4& head) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    if (m_hairLod.enabled) {
        // Where the hair is now: its head's bind-pose centre (or its roots' middle) moved by `head` from the bind pose. Not
        // head[3]: a game that builds its hair in world space (bindPose = identity) passes a matrix whose origin stays near 0.
        glm::vec3 at = glm::vec3(head[3]);
        if (auto dd = m_hairDescs.find(id); dd != m_hairDescs.end() && dd->second) {
            const HairDesc& d = *dd->second;
            glm::vec3 centre = d.headCenter;
            if (d.headRadius <= 0.0f && !d.roots.empty()) {
                centre = glm::vec3(0.0f);
                for (const glm::vec3& r : d.roots) centre += r;
                centre /= float(d.roots.size());
            }
            at = glm::vec3(head * glm::inverse(d.bindPose) * glm::vec4(centre, 1.0f));
        }
        const float far = std::round(hairLodMotion(m_hairLod, glm::distance(at, m_hairViewer)) * 10.0f) / 10.0f;
        if (auto f = m_hairFar.find(id); f == m_hairFar.end() || f->second != far) {
            m_hairFar[id] = far;
            applyHairMotion(id);
        }
    }
    for (uint32_t p : it->second) {
        auto c = m_cloths.find(p);
        // Solid: not simulated, every vertex put where the style has it.
        const bool solid = c != m_cloths.end() && c->second.hairMotion <= 0.0f;
        setJoints(p, { head }, solid);
    }
}

void ClothSystem::setHairMotion(uint32_t id, float motion) {
    if (!m_hairs.contains(id)) return;
    m_hairWanted[id] = std::clamp(motion, 0.0f, 1.0f);
    applyHairMotion(id);
}

// The motion a hair has now: what the game asked for, less what its distance takes.
void ClothSystem::applyHairMotion(uint32_t id) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    const auto w = m_hairWanted.find(id);
    const auto f = m_hairFar.find(id);
    const float motion = (w == m_hairWanted.end() ? 1.0f : w->second) * (m_hairLod.enabled && f != m_hairFar.end() ? f->second : 1.0f);
    for (uint32_t p : it->second) {
        auto ci = m_cloths.find(p);
        if (ci != m_cloths.end() && ci->second.hairMotion != std::clamp(motion, 0.0f, 1.0f)) setHairMotionOf(ci->second, motion);
    }
}

void ClothSystem::setHairLod(const HairLod& lod) {
    m_hairLod = lod;
    if (!lod.enabled) m_hairFar.clear();
    for (const auto& [id, parts] : m_hairs) applyHairMotion(id); // off: back to what the game asked for; on: the next setHairJoint finds the distance
}

void ClothSystem::setHairMotionOf(Cloth& c, float motion) {
    motion = std::clamp(motion, 0.0f, 1.0f);
    c.hairMotion = motion;
    // Less motion: held closer to the style (the square: gently at first),
    // and fewer solver iterations (a third of them near solid).
    c.iterations = std::max(1, int(std::lround(float(c.baseIterations) * (0.34f + 0.66f * motion))));
    const float reach = motion >= 1.0f ? (c.hairFree ? 1000.0f : 1.0f) : motion * motion;
    {
        JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
        if (!lock.Succeeded()) return;
        JPH::SoftBodyMotionProperties* mp = softOf(lock.GetBody());
        mp->SetSkinnedMaxDistanceMultiplier(reach);
        mp->SetNumIterations(uint32_t((c.iterations + m_sub - 1) / m_sub));
    }
    // Solid: out of the world (nothing wakes it, nothing is solved), its
    // vertices put where the style has them every setHairJoint.
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    if (motion <= 0.0f && bi.IsAdded(c.body)) bi.RemoveBody(c.body);
    else if (motion > 0.0f && !bi.IsAdded(c.body)) bi.AddBody(c.body, JPH::EActivation::Activate);
}

void ClothSystem::setHairOnCloth(uint32_t id, bool on) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    for (uint32_t part : it->second)
        if (auto c = m_cloths.find(part); c != m_cloths.end()) c->second.hairOnCloth = on;
}

void ClothSystem::setHairVolume(uint32_t id, float volume, float cohesion) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    for (uint32_t part : it->second)
        if (auto c = m_cloths.find(part); c != m_cloths.end()) {
            c->second.hairVolume = std::clamp(volume, 0.0f, 1.0f);
            c->second.hairCohesion = std::clamp(cohesion, 0.0f, 1.0f);
        }
}

float ClothSystem::hairMotion(uint32_t id) const {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end() || it->second.empty()) return 1.0f;
    auto c = m_cloths.find(it->second.front());
    return c == m_cloths.end() ? 1.0f : c->second.hairMotion;
}

void ClothSystem::resetHair(uint32_t id) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    for (uint32_t p : it->second) reset(p);
}

void ClothSystem::removeHair(uint32_t id) {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return;
    for (uint32_t p : it->second) remove(p);
    m_hairs.erase(it);
    m_hairDescs.erase(id);
    m_hairWanted.erase(id);
    m_hairFar.erase(id);
}

HairStats ClothSystem::hairStats(uint32_t id) const {
    auto it = m_hairs.find(id);
    if (it == m_hairs.end()) return {};
    HairStats h;
    h.sleeping = true;
    for (uint32_t p : it->second) {
        auto c = m_cloths.find(p);
        if (c == m_cloths.end()) continue;
        h.vertices += c->second.stats.vertices;
        h.guides += c->second.strandVerts ? c->second.stats.vertices / c->second.strandVerts : 0;
        h.sleeping = h.sleeping && !m_system.GetBodyInterface().IsActive(c->second.body);
        if (c->second.hairMotion > 0.0f) h.iterations += uint32_t(c->second.iterations);
    }
    return h;
}

std::vector<uint32_t> ClothSystem::clothIds() const {
    std::vector<uint32_t> ids;
    for (const auto& [id, c] : m_cloths)
        if (!c.hair) ids.push_back(id);
    std::sort(ids.begin(), ids.end()); // the order they were added in
    return ids;
}

const ClothDesc* ClothSystem::desc(uint32_t id) const {
    auto it = m_cloths.find(id);
    return it == m_cloths.end() || it->second.hair ? nullptr : it->second.desc.get();
}

// A fabric's stiffness is built into Jolt's shared settings (each edge's
// compliance, the tethers), so a change makes the soft body anew from the
// new description, under the same id, and carries over where every vertex
// is and how fast it moves: the cloth goes on from where it was instead of
// jumping back to its rest pose. Seams keep how far they are sewn.
bool ClothSystem::retune(uint32_t id, const ClothDesc& d) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end() || it->second.hair || d.mesh.positions.size() != it->second.rest.size()) return false;
    std::vector<glm::vec3> pos, vel;
    {
        JPH::BodyLockRead lock(m_system.GetBodyLockInterface(), it->second.body);
        if (!lock.Succeeded()) return false;
        const JPH::Body& b = lock.GetBody();
        const JPH::RMat44 com = b.GetCenterOfMassTransform();
        const auto& verts = static_cast<const JPH::SoftBodyMotionProperties*>(b.GetMotionProperties())->GetVertices();
        pos.resize(verts.size());
        vel.resize(verts.size());
        for (size_t i = 0; i < verts.size(); ++i) {
            const JPH::RVec3 w = com * verts[i].mPosition;
            pos[i] = glm::vec3(float(w.GetX()), float(w.GetY()), float(w.GetZ()));
            vel[i] = toG(verts[i].mVelocity);
        }
    }
    const Cloth& old = it->second;
    std::vector<float> sewn; // per ClothMesh::seams pair: the share of its start length it is at
    if (old.shared) {
        sewn.assign(old.desc ? old.desc->mesh.seams.size() / 2 : 0, 1.0f);
        for (size_t i = 0; i < old.seamEdges.size(); ++i)
            if (old.seamPair[i] < sewn.size() && old.seamEdges[i] < old.shared->mEdgeConstraints.size() && old.seamStart[i] > 0.0f)
                sewn[old.seamPair[i]] = old.shared->mEdgeConstraints[old.seamEdges[i]].mRestLength / old.seamStart[i];
    }
    ClothDesc next = d;
    next.protection = old.level; // setProtection() since it was added
    remove(id);
    if (add(next, id) != id) return false;
    Cloth& c = m_cloths.at(id);
    {
        JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
        if (!lock.Succeeded()) return false;
        JPH::Body& b = lock.GetBody();
        const JPH::RMat44 inv = b.GetCenterOfMassTransform().InversedRotationTranslation();
        auto& verts = softOf(b)->GetVertices();
        for (size_t i = 0; i < verts.size() && i < pos.size(); ++i) {
            verts[i].mPosition = JPH::Vec3(inv * JPH::RVec3(pos[i].x, pos[i].y, pos[i].z));
            verts[i].mPreviousPosition = verts[i].mPosition;
            if (verts[i].mInvMass > 0.0f) verts[i].mVelocity = toJ(vel[i]);
        }
    }
    if (!sewn.empty()) setSewing(id, sewn);
    m_system.GetBodyInterface().ActivateBody(c.body);
    return true;
}

// Every vertex that is inside a solid (not cloth, not a sensor): through
// the mattress, the table or a body's collider, which the solver and the
// protection pass are there to stop. The editor's Cloth panel marks them.
size_t ClothSystem::insideSolids(uint32_t id, std::vector<uint32_t>* vertices) const {
    if (vertices) vertices->clear();
    std::vector<glm::vec3> pos;
    if (!desc(id) || !positions(id, pos)) return 0;
    class Solids final : public JPH::BodyFilter {
    public:
        bool ShouldCollideLocked(const JPH::Body& b) const override { return !b.IsSoftBody() && !b.IsSensor(); }
    } solids;
    const JPH::NarrowPhaseQuery& q = m_system.GetNarrowPhaseQueryNoLock();
    size_t inside = 0;
    for (size_t i = 0; i < pos.size(); ++i) {
        JPH::AnyHitCollisionCollector<JPH::CollidePointCollector> hit;
        q.CollidePoint(JPH::RVec3(pos[i].x, pos[i].y, pos[i].z), hit, {}, {}, solids);
        if (!hit.HadHit()) continue;
        ++inside;
        if (vertices) vertices->push_back(uint32_t(i));
    }
    return inside;
}

void ClothSystem::remove(uint32_t id) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end()) return;
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    if (bi.IsAdded(it->second.body)) bi.RemoveBody(it->second.body); // (solid hair is out of the world)
    bi.DestroyBody(it->second.body);
    m_cloths.erase(it);
}

bool ClothSystem::positions(uint32_t id, std::vector<glm::vec3>& out) const {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end()) return false;
    JPH::BodyLockRead lock(m_system.GetBodyLockInterface(), it->second.body);
    if (!lock.Succeeded()) return false;
    const JPH::Body& b = lock.GetBody();
    const JPH::RMat44 com = b.GetCenterOfMassTransform();
    const auto& verts = static_cast<const JPH::SoftBodyMotionProperties*>(b.GetMotionProperties())->GetVertices();
    out.resize(verts.size());
    for (size_t i = 0; i < verts.size(); ++i) {
        const JPH::RVec3 w = com * verts[i].mPosition;
        out[i] = glm::vec3(float(w.GetX()), float(w.GetY()), float(w.GetZ()));
    }
    // Lifted off a solid's corner as drawn (solidCorners()).
    const Cloth& c = it->second;
    for (const uint32_t v : c.drawLifted)
        if (v < out.size()) out[v] += toG(com.Multiply3x3(c.drawLift[v]));
    // Laid onto what it rests on (restAsDrawn()).
    if (c.drawRest.size() == out.size())
        for (size_t i = 0; i < out.size(); ++i) out[i] += c.drawRest[i];
    return true;
}

void ClothSystem::setJoints(uint32_t id, const std::vector<glm::mat4>& joints, bool hard) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end() || !it->second.skinned || joints.empty()) return;
    Cloth& c = it->second;
    JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
    if (!lock.Succeeded()) return;
    JPH::Body& b = lock.GetBody();
    const JPH::RMat44 com = b.GetCenterOfMassTransform();
    const glm::mat4 toCom = glm::inverse(toG(com));
    std::vector<JPH::Mat44> rel(c.bindPose.size(), JPH::Mat44::sIdentity());
    for (size_t j = 0; j < rel.size(); ++j) rel[j] = toJ(toCom * joints[std::min(j, joints.size() - 1)]);
    softOf(b)->SkinVertices(com, rel.data(), uint32_t(rel.size()), hard, m_temp);
    // (For skinBetween(): from where they were to where they are now.)
    c.jointsWere = c.jointsNow.size() == joints.size() && !hard ? c.jointsNow : joints;
    c.jointsNow = joints;
    c.jointsMoved = true;
    if (c.hair && c.hairMotion <= 0.0f) return; // solid hair stays asleep: nothing to simulate
    if (!b.IsActive()) {
        lock.ReleaseLock();
        m_system.GetBodyInterface().ActivateBody(c.body);
    }
}

void ClothSystem::setProtection(uint32_t id, ClothProtection level) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end()) return;
    Cloth& c = it->second;
    if (c.hair) return; // hair has one level (khy/Hair.h)
    c.level = level;
    c.prevValid = false;
    m_still = 0;
    // The vertex radius is live; the tethers and back-stops are built in
    // (Jolt keeps constraints in shared settings): Off turns off what it can.
    JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
    if (!lock.Succeeded()) return;
    JPH::SoftBodyMotionProperties* mp = softOf(lock.GetBody());
    mp->SetVertexRadius(level == ClothProtection::Off ? 0.0f : c.thickness);
    lock.GetBody().SetAllowSleeping(level != ClothProtection::Full);
    if (level != ClothProtection::Full) c.drawRest.clear(); // laid down by the pass, only under Full
}

ClothProtection ClothSystem::protection(uint32_t id) const {
    auto it = m_cloths.find(id);
    return it == m_cloths.end() ? ClothProtection::Off : it->second.level;
}

void ClothSystem::reset(uint32_t id) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end()) return;
    Cloth& c = it->second;
    c.drawRest.clear(); // back in the air: nothing to lie on
    {
        JPH::BodyLockWrite lock(m_system.GetBodyLockInterface(), c.body);
        if (!lock.Succeeded()) return;
        JPH::Body& b = lock.GetBody();
        const JPH::RMat44 inv = b.GetCenterOfMassTransform().InversedRotationTranslation();
        auto& verts = softOf(b)->GetVertices();
        for (size_t i = 0; i < verts.size() && i < c.rest.size(); ++i) {
            verts[i].mPosition = JPH::Vec3(inv * JPH::RVec3(c.rest[i].x, c.rest[i].y, c.rest[i].z));
            verts[i].mPreviousPosition = verts[i].mPosition;
            verts[i].mVelocity = JPH::Vec3::sZero();
        }
    }
    c.prevValid = false;
    if (c.skinned) setJoints(id, c.bindPose, true);
    if (!c.hair || c.hairMotion > 0.0f) m_system.GetBodyInterface().ActivateBody(c.body);
}

ClothStats ClothSystem::stats(uint32_t id) const {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end()) return {};
    ClothStats s = it->second.stats;
    s.sleeping = !m_system.GetBodyInterface().IsActive(it->second.body);
    return s;
}

void ClothSystem::setSewing(uint32_t id, float share) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end() || !it->second.shared) return;
    Cloth& c = it->second;
    const float k = std::clamp(share, 0.0f, 1.0f);
    for (size_t i = 0; i < c.seamEdges.size(); ++i)
        if (c.seamEdges[i] < c.shared->mEdgeConstraints.size()) c.shared->mEdgeConstraints[c.seamEdges[i]].mRestLength = k * c.seamStart[i];
    m_system.GetBodyInterface().ActivateBody(c.body);
}

void ClothSystem::setSewing(uint32_t id, const std::vector<float>& shares) {
    auto it = m_cloths.find(id);
    if (it == m_cloths.end() || !it->second.shared) return;
    Cloth& c = it->second;
    for (size_t i = 0; i < c.seamEdges.size(); ++i) {
        const float k = c.seamPair[i] < shares.size() ? std::clamp(shares[c.seamPair[i]], 0.0f, 1.0f) : 1.0f;
        if (c.seamEdges[i] < c.shared->mEdgeConstraints.size()) c.shared->mEdgeConstraints[c.seamEdges[i]].mRestLength = k * c.seamStart[i];
    }
    m_system.GetBodyInterface().ActivateBody(c.body);
}

void ClothSystem::setWind(const glm::vec3& v) {
    if (v == m_wind) return;
    m_wind = v;
    JPH::BodyInterface& bi = m_system.GetBodyInterface();
    // (Not solid hair: it is out of the world, and Jolt would step a body
    // woken there without it being in the broad phase.)
    // A cloth asleep wakes only when the wind on it is more than settle()
    // would calm, or has changed by kWindWake since it fell asleep. Gusting
    // wind changes every update: a sheltered drape was woken every frame,
    // and none of the Fabrics scene's drapes ever slept.
    for (auto& [id, c] : m_cloths) {
        if (c.wind <= 0.0f || !bi.IsAdded(c.body) || bi.IsActive(c.body)) continue;
        if (c.hair || glm::length(v) * c.wind > kCalmWind || glm::length(v - c.windAsleep) * c.wind > kWindWake) bi.ActivateBody(c.body);
    }
}

// The fail-safe (task 134b). The passes undo what crossed since the last
// pass, pair after pair, at most kMaxPasses times; in a stack being hit
// (a second throw landing on layers still settling) a pair put back can
// push the next layer through, the passes run out with crossings left,
// and from then on those layers stay through each other: the next pass
// sees them on their new side and keeps them there.
//
// So after the passes, a last look on the threads: is any pair crossed
// now (it went through between the last pass's positions and now)? The
// vertices of each such pair go back where they were at the last pass,
// which had nothing crossed, and the look runs again, as long as it finds
// any: each round only adds vertices put back, and a pair whose vertices
// are all back cannot be crossed, so it ends. Each group of vertices put
// back together (joined through crossed pairs) then moves on as one, with
// their mass-weighted mean velocity: an inelastic collision, so it does
// not come straight back.
//
// The idea is the "rigid impact zones" fail-safe of Provot (1997) and
// Bridson, Fedkiw and Anderson (2002), made simpler (back to the last
// safe positions instead of a rigid motion), and the guarantee that a
// state with nothing crossed stays so is that of Offset Geometric Contact
// (Chen et al. 2025) and Wu et al. (2020): only move each vertex as far as
// is safe. KHY_CLOTH_FAIL_SAFE=0: off.
void ClothSystem::failSafe() {
    const uint32_t pairCount = uint32_t(m_vtPairs.size() + m_eePairs.size());
    if (pairCount == 0) return;
    const uint16_t pass = m_pass;
    const bool only = m_onlyCrossings;
    m_pass = 1; // (every pair, not only those moved in the last pass)
    m_onlyCrossings = true;
    m_checkCrossed = true;
    m_look.resize(pairCount);
    bool any = false;
    const uint32_t verts = m_vertBase.back();
    auto find = [&](uint32_t v) {
        while (m_safeGroup[v] != v) v = m_safeGroup[v] = m_safeGroup[m_safeGroup[v]];
        return v;
    };
    // A worn cloth (skinned with a back stop: the body drives it) is put
    // back where it was on the body: where it was, moved as its first joint
    // moved over this collision step. Only where that is still crossed is it
    // put back where it was. Put back where it was in the world, it was left
    // behind by the body a whole step's move at once: the cape twitched
    // (task 134b on soucouyant, worst 184 mm against 96 without the
    // fail-safe). Cloth of the world it went through goes back with it, moved
    // with the body too: pushed aside.
    // (Worked out at the first crossing.)
    auto carryAll = [&] {
        m_safeCarry.assign(m_active.size(), glm::mat4(1.0f));
        m_safeCarried.assign(m_active.size(), 0);
        if (!m_failSafeWorn) return;
        // This collision step's share of the update: the pass at the end of
        // an update follows the last step, one between steps the step before
        // the one about to run.
        const float sub = float(std::max(1, m_sub));
        const float t1 = m_sub <= 1 ? 1.0f : m_between ? 1.0f : float(m_collisionStep - 1) / sub;
        const float t0 = m_sub <= 1 ? 0.0f : t1 - 1.0f / sub;
        for (size_t ci = 0; ci < m_active.size(); ++ci) {
            const Cloth& c = *m_active[ci];
            if (!c.worn || !c.jointsMoved || c.jointsNow.empty() || c.jointsWere.size() != c.jointsNow.size()) continue;
            const glm::mat4 from = blendPose(c.jointsWere[0], c.jointsNow[0], std::max(t0, 0.0f));
            const glm::mat4 to = blendPose(c.jointsWere[0], c.jointsNow[0], t1);
            m_safeCarry[ci] = to * glm::inverse(from);
            m_safeCarried[ci] = 1;
        }
    };
    // Did this round put any vertex back, or further back? When it did not, the next round would find the same
    // pairs crossed and do the same nothing: pairs whose vertices are all held (pinned, hair roots) or all the way
    // back already. Hair lying on a worn shirt on a twisting body ran all 32 rounds every sub-step for that.
    bool moved = false;
    auto join = [&](uint32_t ci, uint32_t v, int carrier, uint32_t round, uint32_t& group) {
        Cloth& c = *m_active[ci];
        if (c.invMass[v] <= 0.0f) return;
        const uint32_t g = m_vertBase[ci] + v;
        if (m_safeGroup[g] == UINT32_MAX) {
            moved = true;
            m_safeGroup[g] = g;
            ++c.stats.failSafe;
            ++m_safeVerts;
        }
        // Stages, one a round at most: back a quarter of the way at a time
        // (to where it was on the body, if carried), then where it was. The
        // least that undoes the crossing, as a time of impact would: a hem
        // folding over itself fast, put all the way back at once, stops dead
        // for a frame, a jerk. (KHY_CLOTH_FAIL_SAFE_HALF=0: all the way at
        // once.)
        if (m_safeBack[g] == 0) {
            m_safeFrom[g] = c.pos[v];
            m_safeBy[g] = carrier;
        }
        const bool carried = m_safeBy[g] >= 0;
        const uint8_t last = uint8_t(carried ? kSafeSteps + 1 : kSafeSteps);
        if (m_safeBack[g] < last && (m_safeBack[g] == 0 || m_safeWhen[g] < round)) {
            const uint8_t stage = m_safeHalf ? uint8_t(m_safeBack[g] + 1) : std::max<uint8_t>(uint8_t(m_safeBack[g] + 1), kSafeSteps);
            m_safeBack[g] = stage;
            m_safeWhen[g] = uint8_t(round);
            const glm::vec3 back = carried && stage <= kSafeSteps ? glm::vec3(m_safeCarry[size_t(m_safeBy[g])] * glm::vec4(c.prev[v], 1.0f)) : c.prev[v];
            c.pos[v] = stage < kSafeSteps ? glm::mix(m_safeFrom[g], back, float(stage) / float(kSafeSteps)) : back;
            c.movedIn[v] = pass;
            moved = true;
        }
        const uint32_t r = find(g);
        if (group == UINT32_MAX) group = r;
        else if (r != group) m_safeGroup[r] = group;
    };
    // Up to 7 vertices of a pair: cloth, vertex.
    uint32_t pc[7], pv[7];
    for (uint32_t round = 0; round < kSafeRounds; ++round) {
        moved = false;
        shapeTriangles();
        parallel(pairCount, [&](uint32_t begin, uint32_t end, Worker&) {
            for (uint32_t i = begin; i < end; ++i) m_look[i] = narrowPair<true>(i) ? 1 : 0;
        }, 1024);
        uint32_t crossed = 0;
        for (uint32_t i = 0; i < pairCount; ++i) {
            if (!m_look[i]) continue;
            // (A vertex untangle() just put back to its neighbours' side
            // went through its own cloth on purpose: it was through before.
            // Through another cloth it is put back: untangle() looks at one
            // cloth at a time, and in a heap of throws left 14 edges through
            // the next one for good.)
            if (m_untangledNow && pairSelf(i) && pairMovedIn(i, 0, true)) continue;
            ++crossed;
            if (!any) {
                any = true;
                m_safeGroup.assign(verts, UINT32_MAX);
                m_safeBack.assign(verts, 0);
                m_safeWhen.assign(verts, 0);
                m_safeFrom.resize(verts);
                m_safeBy.resize(verts);
                carryAll();
            }
            uint32_t n = 0;
            if (i < m_vtPairs.size()) {
                const VtPair& pr = m_vtPairs[i];
                const uint32_t oi = m_triCloth[pr.tri];
                const Cloth& o = *m_active[oi];
                const uint32_t* t = &o.tris[size_t(pr.tri - o.triBase) * 3];
                pc[n] = pr.cloth; pv[n++] = pr.vertex;
                for (int k = 0; k < 3; ++k) { pc[n] = oi; pv[n++] = t[k]; }
            } else {
                const EePair& pr = m_eePairs[i - m_vtPairs.size()];
                const uint32_t ci = m_edgeCloth[pr.a], oi = m_edgeCloth[pr.b];
                const Cloth& c = *m_active[ci];
                const Cloth& o = *m_active[oi];
                const uint32_t* ea = &c.edges[size_t(pr.a - c.edgeBase) * 2];
                const uint32_t* eb = &o.edges[size_t(pr.b - o.edgeBase) * 2];
                pc[n] = ci; pv[n++] = ea[0];
                pc[n] = ci; pv[n++] = ea[1];
                pc[n] = oi; pv[n++] = eb[0];
                pc[n] = oi; pv[n++] = eb[1];
            }
            uint32_t group = UINT32_MAX;
            // (Cloth of the world a worn one went through goes back with it,
            // carried by the body too: pushed aside.)
            int carrier = -1;
            for (uint32_t k = 0; k < n && carrier < 0; ++k)
                if (m_safeCarried[pc[k]]) carrier = int(pc[k]);
            for (uint32_t k = 0; k < n; ++k) join(pc[k], pv[k], carrier, round, group);
        }
        ++m_safeRounds;
        if (crossed == 0) break;
        if (round + 1 == kSafeRounds || !moved) {
            m_safeLeft += crossed;
            break;
        }
    }
    if (any) {
        // Each group on with its mass-weighted mean velocity.
        m_safeSum.assign(verts, glm::vec4(0.0f));
        for (size_t ci = 0; ci < m_active.size(); ++ci) {
            const Cloth& c = *m_active[ci];
            for (uint32_t v = 0; v < c.pos.size(); ++v) {
                const uint32_t g = m_vertBase[ci] + v;
                if (m_safeGroup[g] == UINT32_MAX) continue;
                // (A worn cloth weighs as the body that drives it: the world's
                // cloth it met goes on with it, not it with the curtain.)
                const float m = (c.worn && m_failSafeWorn ? kSafeWornWeight : 1.0f) / c.invMass[v];
                m_safeSum[find(g)] += glm::vec4(c.vel[v] * m, m);
            }
        }
        for (size_t ci = 0; ci < m_active.size(); ++ci) {
            Cloth& c = *m_active[ci];
            for (uint32_t v = 0; v < c.pos.size(); ++v) {
                const uint32_t g = m_vertBase[ci] + v;
                if (m_safeGroup[g] == UINT32_MAX) continue;
                const glm::vec4& sum = m_safeSum[find(g)];
                c.vel[v] = glm::vec3(sum) / sum.w;
            }
        }
    }
    m_checkCrossed = false;
    m_onlyCrossings = only;
    m_pass = pass;
}

void ClothSystem::load(Cloth& c, JPH::Body& body) {
    const JPH::RMat44 com = body.GetCenterOfMassTransform();
    const auto& verts = softOf(body)->GetVertices();
    const size_t n = verts.size();
    c.pos.resize(n);
    c.vel.resize(n);
    c.invMass.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const JPH::RVec3 w = com * verts[i].mPosition;
        c.pos[i] = glm::vec3(float(w.GetX()), float(w.GetY()), float(w.GetZ()));
        c.vel[i] = toG(com.Multiply3x3(verts[i].mVelocity));
        c.invMass[i] = verts[i].mInvMass;
    }
}

void ClothSystem::store(Cloth& c, JPH::Body& body) {
    const JPH::RMat44 inv = body.GetCenterOfMassTransform().InversedRotationTranslation();
    auto& verts = softOf(body)->GetVertices();
    for (size_t i = 0; i < verts.size() && i < c.pos.size(); ++i) {
        if (verts[i].mInvMass <= 0.0f) continue;
        verts[i].mPosition = JPH::Vec3(inv * JPH::RVec3(c.pos[i].x, c.pos[i].y, c.pos[i].z));
        verts[i].mVelocity = inv.Multiply3x3(toJ(c.vel[i]));
    }
}

// Air resistance on every triangle: drag along its normal from the air's
// velocity relative to the cloth (wind minus motion). It's what makes silk
// float down slowly and a flag stand out in the wind. Applied implicitly
// (never more than the relative normal speed), so a feather-light fabric
// can't be flung by it.
void ClothSystem::air(Cloth& c, float dt) {
    if (c.fabric.airDrag <= 0.0f || c.tris.empty()) return;
    for (size_t t = 0; t + 2 < c.tris.size(); t += 3) {
        const uint32_t i0 = c.tris[t], i1 = c.tris[t + 1], i2 = c.tris[t + 2];
        const glm::vec3 cr = glm::cross(c.pos[i1] - c.pos[i0], c.pos[i2] - c.pos[i0]);
        const float len = glm::length(cr);
        if (len < 1e-12f) continue;
        const glm::vec3 nrm = cr / len;
        const float area = 0.5f * len;
        const glm::vec3 rel = (c.vel[i0] + c.vel[i1] + c.vel[i2]) / 3.0f - m_wind * c.wind;
        const float vn = glm::dot(rel, nrm);
        // Force = 0.5 rho Cd A |vn| vn, shared by the three vertices.
        const float k = 0.5f * kAirDensity * c.fabric.airDrag * area * std::fabs(vn) * dt / 3.0f;
        for (uint32_t i : { i0, i1, i2 }) {
            const float f = std::min(1.0f, k * c.invMass[i]);
            c.vel[i] -= nrm * (vn * f);
        }
    }
}

bool ClothSystem::nearInTopology(const Cloth& c, uint32_t v, uint32_t tri) const {
    const uint32_t* t = &c.tris[size_t(tri) * 3];
    const uint32_t* r0 = c.ring.data() + c.ringStart[v];
    const uint32_t* r1 = c.ring.data() + c.ringStart[v + 1];
    for (int k = 0; k < 3; ++k) {
        if (t[k] == v || std::binary_search(r0, r1, t[k])) return true;
    }
    return false;
}

// Self and cloth-vs-cloth collision for Full cloths: vertices against
// triangles. Keeps every vertex `thickness` from every other part of the
// fabric, and puts a vertex that crossed a triangle since the last pass
// back on the side it came from (with the relative approach speed
// removed, so it doesn't cross again next step).
//
// Broad phase: a dense spatial hash (Teschner et al. 2003, as in Mueller's
// "Ten Minute Physics" cloth), filled by counting sort: triangles go in
// by their swept, inflated bounds, each vertex looks in the cells its own
// swept bounds cover. Triangle normals (now and at the last pass) are
// computed once per pass, not once per test.
void ClothSystem::Grid::build(const std::vector<CellBox>& boxes) {
    size_t entries = 0;
    for (const CellBox& b : boxes)
        if (b.valid()) entries += size_t(b.hi.x - b.lo.x + 1) * size_t(b.hi.y - b.lo.y + 1) * size_t(b.hi.z - b.lo.z + 1);
    // Counting sort into a table of 2 x entries buckets.
    uint32_t size = 1024;
    while (size < entries * 2 && size < (1u << 24)) size <<= 1;
    mask = size - 1;
    start.assign(size + 1, 0);
    for (const CellBox& b : boxes)
        for (int x = b.lo.x; x <= b.hi.x; ++x)
            for (int y = b.lo.y; y <= b.hi.y; ++y)
                for (int z = b.lo.z; z <= b.hi.z; ++z) ++start[(hashCell(x, y, z) & mask) + 1];
    for (uint32_t i = 0; i < size; ++i) start[i + 1] += start[i];
    items.resize(entries);
    fill.assign(start.begin(), start.end() - 1);
    for (uint32_t i = 0; i < boxes.size(); ++i) {
        const CellBox& b = boxes[i];
        for (int x = b.lo.x; x <= b.hi.x; ++x)
            for (int y = b.lo.y; y <= b.hi.y; ++y)
                for (int z = b.lo.z; z <= b.hi.z; ++z) items[fill[hashCell(x, y, z) & mask]++] = i;
    }
}

// Patches: triangles grown breadth first from a seed across shared edges
// until there are kPatchTriangles, so each is a small, compact piece of
// the surface (a disc a few edges across).
void ClothSystem::buildPatches(Cloth& c) {
    const uint32_t nt = uint32_t(c.tris.size() / 3);
    c.triPatch.assign(nt, UINT32_MAX);
    c.patches = 0;
    if (nt == 0) return;
    // Triangles across each edge (edge key: lower vertex, higher vertex).
    std::vector<std::pair<uint64_t, uint32_t>> byEdge;
    byEdge.reserve(size_t(nt) * 3);
    for (uint32_t t = 0; t < nt; ++t)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = c.tris[size_t(t) * 3 + size_t(k)], b = c.tris[size_t(t) * 3 + size_t((k + 1) % 3)];
            byEdge.push_back({ uint64_t(std::min(a, b)) << 32 | std::max(a, b), t });
        }
    std::sort(byEdge.begin(), byEdge.end());
    std::vector<uint32_t> nearStart(nt + 1, 0), near;
    {
        std::vector<std::vector<uint32_t>> lists(nt);
        for (size_t i = 0; i < byEdge.size();) {
            size_t j = i;
            while (j < byEdge.size() && byEdge[j].first == byEdge[i].first) ++j;
            for (size_t a = i; a < j; ++a)
                for (size_t b = i; b < j; ++b)
                    if (a != b) lists[byEdge[a].second].push_back(byEdge[b].second);
            i = j;
        }
        for (uint32_t t = 0; t < nt; ++t) {
            nearStart[t + 1] = nearStart[t] + uint32_t(lists[t].size());
            near.insert(near.end(), lists[t].begin(), lists[t].end());
        }
    }
    std::vector<uint32_t> queue;
    for (uint32_t seed = 0; seed < nt; ++seed) {
        if (c.triPatch[seed] != UINT32_MAX) continue;
        const uint32_t patch = c.patches++;
        queue.assign(1, seed);
        c.triPatch[seed] = patch;
        uint32_t size = 1;
        for (size_t q = 0; q < queue.size() && size < kPatchTriangles; ++q)
            for (uint32_t k = nearStart[queue[q]]; k < nearStart[queue[q] + 1] && size < kPatchTriangles; ++k) {
                const uint32_t o = near[k];
                if (c.triPatch[o] != UINT32_MAX) continue;
                c.triPatch[o] = patch;
                queue.push_back(o);
                ++size;
            }
    }
    // Neighbouring patches: sharing an edge.
    std::vector<std::vector<uint32_t>> patchNear(c.patches);
    for (uint32_t t = 0; t < nt; ++t)
        for (uint32_t k = nearStart[t]; k < nearStart[t + 1]; ++k)
            if (c.triPatch[near[k]] != c.triPatch[t]) patchNear[c.triPatch[t]].push_back(c.triPatch[near[k]]);
    c.patchNearStart.assign(c.patches + 1, 0);
    c.patchNear.clear();
    for (uint32_t p = 0; p < c.patches; ++p) {
        auto& l = patchNear[p];
        std::sort(l.begin(), l.end());
        l.erase(std::unique(l.begin(), l.end()), l.end());
        c.patchNearStart[p + 1] = c.patchNearStart[p] + uint32_t(l.size());
        c.patchNear.insert(c.patchNear.end(), l.begin(), l.end());
    }
    // Each vertex and edge goes with the patch of one triangle it is part of:
    // it lies in that patch's surface, so what holds for the patch holds for it.
    c.vertPatch.assign(c.rest.size(), UINT32_MAX); // UINT32_MAX: in no triangle (a net's threads)
    for (uint32_t t = 0; t < nt; ++t)
        for (int k = 0; k < 3; ++k) c.vertPatch[c.tris[size_t(t) * 3 + size_t(k)]] = c.triPatch[t];
    c.edgePatch.assign(c.edges.size() / 2, 0);
    for (size_t e = 0; e * 2 + 1 < c.edges.size(); ++e) {
        const uint64_t key = uint64_t(std::min(c.edges[e * 2], c.edges[e * 2 + 1])) << 32 | std::max(c.edges[e * 2], c.edges[e * 2 + 1]);
        const auto it = std::lower_bound(byEdge.begin(), byEdge.end(), std::make_pair(key, uint32_t(0)));
        if (it != byEdge.end() && it->first == key) c.edgePatch[e] = c.triPatch[it->second];
    }
}

namespace {

// The narrowest cone (axis, half-angle) holding both cones.
glm::vec4 mergeCones(const glm::vec4& a, const glm::vec4& b) {
    if (a.w >= glm::pi<float>() || b.w >= glm::pi<float>()) return glm::vec4(0, 0, 1, glm::pi<float>());
    const glm::vec3 aa(a), ba(b);
    const float between = std::acos(std::clamp(glm::dot(aa, ba), -1.0f, 1.0f));
    if (between + b.w <= a.w) return a;
    if (between + a.w <= b.w) return b;
    const float half = 0.5f * (a.w + b.w + between);
    if (half >= glm::pi<float>() || between < 1e-6f) return glm::vec4(aa, std::min(half, glm::pi<float>()));
    const float t = half - a.w; // turn a's axis this far towards b's
    const glm::vec3 axis = (std::sin(between - t) * aa + std::sin(t) * ba) / std::sin(between);
    return glm::vec4(glm::normalize(axis), half);
}

} // namespace

// Which pairs of patches could touch this step (the rest of the pass
// looks only at those). Pairs whose swept bounds don't meet can't. And a
// patch, or two neighbouring patches, or two with a patch between them,
// whose triangle normals all stay within kFlatEnough of one direction
// for the whole step (at its start, its end, and the cross term between,
// which bounds every normal in between) is a connected, gently curved
// piece of cloth: it can't pass through itself (Volino and
// Magnenat-Thalmann 1994, Provot 1997). Only small pieces are skipped this
// way: a whole scarf lying in a flat loop, end over start, has all its
// normals pointing up and can still pass through itself, so patches far
// apart on the same cloth are always looked at when their bounds meet.
void ClothSystem::markPatches() {
    m_patchBase.resize(m_active.size() + 1);
    m_patchBase[0] = 0;
    for (size_t ci = 0; ci < m_active.size(); ++ci) m_patchBase[ci + 1] = m_patchBase[ci] + m_active[ci]->patches;
    const uint32_t total = m_patchBase.back();
    m_patchTotal = total;
    m_patchLo.assign(total, glm::vec3(FLT_MAX));
    m_patchHi.assign(total, glm::vec3(-FLT_MAX));
    m_patchCone.assign(total, glm::vec4(0.0f));
    m_patchLooked.assign(total, 0);
    m_allPairs = total > kMaxPatchBits;
    if (!m_allPairs) m_patchPairs.assign((size_t(total) * total + 63) / 64, 0);
    std::vector<glm::vec3>& sum = m_patchSum;
    sum.assign(total, glm::vec3(0.0f));
    std::vector<float>& lowest = m_patchLowest;
    lowest.assign(total, 1.0f);
    // Bounds, and the sum of every normal the step's triangles have: at its
    // start, its end, and the cross term of the two (the normal in between
    // is a positive mix of the three, so a cone holding them holds it).
    // (Each cloth's patches its own: a cloth per job.)
    parallel(uint32_t(m_active.size()), [&](uint32_t begin, uint32_t end, Worker&) {
        for (size_t ci = begin; ci < end; ++ci) {
            Cloth& c = *m_active[ci];
            const size_t nt = c.tris.size() / 3;
            c.triMixed.resize(nt);
            for (size_t t = 0; t < nt; ++t) {
                const uint32_t gp = m_patchBase[ci] + c.triPatch[t];
                const uint32_t i0 = c.tris[t * 3], i1 = c.tris[t * 3 + 1], i2 = c.tris[t * 3 + 2];
                glm::vec3 lo = glm::min(glm::min(c.pos[i0], c.prev[i0]), glm::min(glm::min(c.pos[i1], c.prev[i1]), glm::min(c.pos[i2], c.prev[i2])));
                glm::vec3 hi = glm::max(glm::max(c.pos[i0], c.prev[i0]), glm::max(glm::max(c.pos[i1], c.prev[i1]), glm::max(c.pos[i2], c.prev[i2])));
                m_patchLo[gp] = glm::min(m_patchLo[gp], lo);
                m_patchHi[gp] = glm::max(m_patchHi[gp], hi);
                const glm::vec3 mixed = glm::cross(c.prev[i1] - c.prev[i0], c.pos[i2] - c.pos[i0]) + glm::cross(c.pos[i1] - c.pos[i0], c.prev[i2] - c.prev[i0]);
                const float ml = glm::length(mixed);
                if (c.triN[t] == glm::vec3(0.0f) || ml < 1e-12f) {
                    lowest[gp] = -2.0f; // degenerate: no cone
                    c.triMixed[t] = glm::vec3(0.0f);
                    continue;
                }
                c.triMixed[t] = mixed / ml;
                sum[gp] += c.triN[t] + c.triNPrev[t] + c.triMixed[t];
            }
            for (uint32_t p = 0; p < c.patches; ++p) {
                const uint32_t gp = m_patchBase[ci] + p;
                m_patchLo[gp] -= c.thickness;
                m_patchHi[gp] += c.thickness;
                const float l = glm::length(sum[gp]);
                sum[gp] = l > 1e-6f ? sum[gp] / l : glm::vec3(0.0f);
                if (l <= 1e-6f) lowest[gp] = -2.0f;
            }
            // Cones: the axis the mean normal, the half-angle the widest normal from it.
            for (size_t t = 0; t < nt; ++t) {
                const uint32_t gp = m_patchBase[ci] + c.triPatch[t];
                const glm::vec3 axis = sum[gp];
                lowest[gp] = std::min(lowest[gp], std::min(std::min(glm::dot(c.triN[t], axis), glm::dot(c.triNPrev[t], axis)), glm::dot(c.triMixed[t], axis)));
            }
        }
    }, 1);
    for (uint32_t gp = 0; gp < total; ++gp)
        m_patchCone[gp] = lowest[gp] < -1.5f ? glm::vec4(0, 0, 1, glm::pi<float>()) : glm::vec4(sum[gp], std::acos(std::clamp(lowest[gp], -1.0f, 1.0f)));
    // Between sub-steps (focus): only where the pass has been busy lately.
    // Everything else is searched after the step, as always.
    m_patchBusy.assign(total, 1);
    if (m_focusNow)
        for (size_t ci = 0; ci < m_active.size(); ++ci) {
            const Cloth& c = *m_active[ci];
            for (uint32_t p = 0; p < c.patches; ++p) m_patchBusy[m_patchBase[ci] + p] = p < c.patchHeat.size() && c.patchHeat[p] > 0 ? 1 : 0;
            // And wherever it moves fast since the last pass: a throw falling
            // onto sheets at rest touches nothing the pass has been busy with,
            // and between the sub-steps nobody looked: it fell right through
            // them (Kees, the bed).
            const float fast = kBusyMotion * c.thickness;
            for (size_t v = 0; v < c.pos.size() && v < c.motion.size(); ++v)
                if (c.motion[v] > fast && c.vertPatch[v] != UINT32_MAX) m_patchBusy[m_patchBase[ci] + c.vertPatch[v]] = 1;
        }
    auto look = [&](uint32_t a, uint32_t b) {
        if (!m_patchBusy[a] && !m_patchBusy[b]) return;
        m_patchLooked[a] = m_patchLooked[b] = 1;
        if (m_allPairs) return;
        for (const uint64_t bit : { uint64_t(a) * total + b, uint64_t(b) * total + a }) m_patchPairs[bit >> 6] |= uint64_t(1) << (bit & 63);
    };
    // Sweep along x over every patch's bounds; pairs whose bounds meet.
    thread_local std::vector<uint32_t> order;
    order.resize(total);
    for (uint32_t i = 0; i < total; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return m_patchLo[a].x < m_patchLo[b].x; });
    std::vector<uint32_t> clothOf(total);
    for (size_t ci = 0; ci < m_active.size(); ++ci)
        for (uint32_t gp = m_patchBase[ci]; gp < m_patchBase[ci + 1]; ++gp) clothOf[gp] = uint32_t(ci);
    for (size_t i = 0; i < total; ++i) {
        const uint32_t a = order[i];
        // A patch on its own.
        if (m_patchCone[a].w >= kFlatEnough) look(a, a);
        for (size_t j = i + 1; j < total && m_patchLo[order[j]].x <= m_patchHi[a].x; ++j) {
            const uint32_t b = order[j];
            if (glm::any(glm::lessThan(m_patchHi[a], m_patchLo[b])) || glm::any(glm::lessThan(m_patchHi[b], m_patchLo[a]))) continue;
            if (clothOf[a] == clothOf[b]) {
                const Cloth& c = *m_active[clothOf[a]];
                const uint32_t base = m_patchBase[clothOf[a]], la = a - base, lb = b - base;
                const uint32_t* na0 = c.patchNear.data() + c.patchNearStart[la];
                const uint32_t* na1 = c.patchNear.data() + c.patchNearStart[la + 1];
                const glm::vec4 both = mergeCones(m_patchCone[a], m_patchCone[b]);
                if (both.w < kFlatEnough) {
                    // Neighbours, flat enough together.
                    if (std::binary_search(na0, na1, lb)) continue;
                    // A patch between them, the three flat enough together.
                    bool flat = false;
                    const uint32_t* nb0 = c.patchNear.data() + c.patchNearStart[lb];
                    const uint32_t* nb1 = c.patchNear.data() + c.patchNearStart[lb + 1];
                    for (const uint32_t* q = na0; q < na1 && !flat; ++q)
                        if (std::binary_search(nb0, nb1, *q) && mergeCones(both, m_patchCone[base + *q]).w < kFlatEnough) flat = true;
                    if (flat) continue;
                }
            }
            look(a, b);
        }
    }
    // Vertices in no triangle (a net's threads) are always looked at, and
    // so is every patch within their reach.
    for (size_t ci = 0; ci < m_active.size(); ++ci) {
        const Cloth& c = *m_active[ci];
        glm::vec3 lo(FLT_MAX), hi(-FLT_MAX);
        for (size_t v = 0; v < c.pos.size(); ++v)
            if (c.vertPatch[v] == UINT32_MAX) {
                lo = glm::min(lo, glm::min(c.pos[v], c.prev[v]) - c.meanEdge - 3.0f * c.thickness);
                hi = glm::max(hi, glm::max(c.pos[v], c.prev[v]) + c.meanEdge + 3.0f * c.thickness);
            }
        if (lo.x > hi.x) continue;
        for (uint32_t gp = 0; gp < total; ++gp)
            if (!glm::any(glm::lessThan(m_patchHi[gp], lo)) && !glm::any(glm::lessThan(hi, m_patchLo[gp]))) m_patchLooked[gp] = 1;
    }
    // Vertices of any patch looked at.
    for (size_t ci = 0; ci < m_active.size(); ++ci) {
        Cloth& c = *m_active[ci];
        c.vertLooked.assign(c.pos.size(), 0);
        for (size_t v = 0; v < c.pos.size(); ++v)
            if (c.vertPatch[v] == UINT32_MAX) c.vertLooked[v] = 1;
        for (size_t t = 0; t < c.tris.size() / 3; ++t)
            if (m_patchLooked[m_patchBase[ci] + c.triPatch[t]])
                for (int k = 0; k < 3; ++k) c.vertLooked[c.tris[t * 3 + size_t(k)]] = 1;
    }
}

void ClothSystem::shapeTriangles() {
    for (Cloth* cp : m_active) {
        const size_t nt = cp->tris.size() / 3;
        cp->triN.resize(nt);
        cp->triNPrev.resize(nt);
        cp->triSphere.resize(nt);
        cp->triMove.resize(nt);
    }
    parallel(uint32_t(m_triCloth.size()), [&](uint32_t begin, uint32_t end, Worker&) {
        for (uint32_t g = begin; g < end; ++g) {
            Cloth& c = *m_active[m_triCloth[g]];
            const size_t t = g - c.triBase;
            const uint32_t i0 = c.tris[t * 3], i1 = c.tris[t * 3 + 1], i2 = c.tris[t * 3 + 2];
            const glm::vec3 n = glm::cross(c.pos[i1] - c.pos[i0], c.pos[i2] - c.pos[i0]);
            const glm::vec3 np = glm::cross(c.prev[i1] - c.prev[i0], c.prev[i2] - c.prev[i0]);
            const float nl = glm::length(n), npl = glm::length(np);
            c.triN[t] = nl > 1e-12f ? n / nl : glm::vec3(0.0f);
            c.triNPrev[t] = npl > 1e-12f ? np / npl : c.triN[t];
            // Bounding sphere for a cheap reject: about the centroid, holding
            // the triangle now and at the last pass (and so all the way
            // between, seen from its moving centroid), and how far the
            // centroid moved: only moving relative to it brings a vertex closer.
            const glm::vec3 centre = (c.pos[i0] + c.pos[i1] + c.pos[i2]) / 3.0f;
            const glm::vec3 centrePrev = (c.prev[i0] + c.prev[i1] + c.prev[i2]) / 3.0f;
            float r2 = 0.0f;
            for (const uint32_t i : { i0, i1, i2 })
                r2 = std::max(r2, std::max(glm::dot(c.pos[i] - centre, c.pos[i] - centre), glm::dot(c.prev[i] - centrePrev, c.prev[i] - centrePrev)));
            c.triSphere[t] = glm::vec4(centre, std::sqrt(r2));
            c.triMove[t] = centre - centrePrev;
        }
    }, 1024);
}

// Runs fn over [0, count) in chunks: on the crew (as many threads as
// Jolt's job system has) when there's a job system, else right here.
void ClothSystem::parallel(uint32_t count, const std::function<void(uint32_t, uint32_t, Worker&)>& fn, uint32_t grain) {
    const int most = m_jobs ? std::max(1, m_jobs->GetMaxConcurrency()) : 1;
    const int threads = int(std::min<uint32_t>(uint32_t(most), std::max<uint32_t>(1, count / std::max(1u, grain))));
    if (m_workers.size() < size_t(most)) m_workers.resize(size_t(most));
    for (Worker& w : m_workers) {
        w.vt.clear();
        w.ee.clear();
        w.sized = 0.0;
        w.boxes = 0;
        w.misses = 0;
    }
    if (threads == 1) {
        fn(0, count, m_workers[0]);
        return;
    }
    if (!m_crew) m_crew = std::make_unique<Crew>(most - 1);
    const uint32_t chunk = (count + uint32_t(threads) - 1) / uint32_t(threads);
    const std::function<void(uint32_t)> job = [&](uint32_t t) {
        const uint32_t begin = t * chunk, end = std::min(count, begin + chunk);
        if (begin < end) fn(begin, end, m_workers[t]);
    };
    m_crew->run(uint32_t(threads), job);
}

void ClothSystem::protect() {
    float cell = 0.0f;
    size_t triTotal = 0, edgeTotal = 0;
    for (Cloth* c : m_active) {
        cell = std::max(cell, std::max(c->meanEdge, 3.0f * c->thickness));
        triTotal += c->tris.size() / 3;
        edgeTotal += c->edges.size() / 2;
    }
    m_protected = false;
    if (cell <= 0.0f || triTotal == 0) return;
    KHY_PROFILE_SCOPE("Cloth.protect");
    m_protected = true;
    KHY_CLOTH_PART_AS(broadTimer, broad);

    // --- Broad phase, once per step: who could touch whom ------------------
    // Everything's bounds swept from the last pass to now (+ thickness), in
    // a spatial hash; the pairs whose bounds meet are kept for the passes.
    // Every triangle and edge numbered through, and each one's cloth.
    m_triCloth.resize(triTotal);
    m_edgeCloth.resize(edgeTotal);
    m_vertBase.resize(m_active.size() + 1);
    m_vertBase[0] = 0;
    {
        uint32_t tris = 0, edges = 0;
        for (size_t ci = 0; ci < m_active.size(); ++ci) {
            Cloth& c = *m_active[ci];
            c.triBase = tris;
            c.edgeBase = edges;
            tris += uint32_t(c.tris.size() / 3);
            edges += uint32_t(c.edges.size() / 2);
            std::fill(m_triCloth.begin() + c.triBase, m_triCloth.begin() + tris, uint32_t(ci));
            std::fill(m_edgeCloth.begin() + c.edgeBase, m_edgeCloth.begin() + edges, uint32_t(ci));
            m_vertBase[ci + 1] = m_vertBase[ci] + uint32_t(c.pos.size());
        }
    }
    shapeTriangles();
    markPatches();
    m_triBox.resize(triTotal);
    m_triLo.resize(triTotal);
    m_triHi.resize(triTotal);
    parallel(uint32_t(triTotal), [&](uint32_t begin, uint32_t end, Worker& w) {
        for (uint32_t g = begin; g < end; ++g) {
            const uint32_t ci = m_triCloth[g];
            const Cloth& c = *m_active[ci];
            const size_t t = g - c.triBase;
            CellBox& box = m_triBox[g];
            if (!m_patchLooked[m_patchBase[ci] + c.triPatch[t]]) {
                box = CellBox{};
                continue;
            }
            const uint32_t i0 = c.tris[t * 3], i1 = c.tris[t * 3 + 1], i2 = c.tris[t * 3 + 2];
            if (c.triN[t] == glm::vec3(0.0f)) {
                box = CellBox{};
                continue;
            }
            m_triLo[g] = glm::min(glm::min(glm::min(c.pos[i0], c.prev[i0]), glm::min(c.pos[i1], c.prev[i1])), glm::min(c.pos[i2], c.prev[i2])) - c.thickness;
            m_triHi[g] = glm::max(glm::max(glm::max(c.pos[i0], c.prev[i0]), glm::max(c.pos[i1], c.prev[i1])), glm::max(c.pos[i2], c.prev[i2])) + c.thickness;
            box.lo = glm::ivec3(0);
            box.hi = glm::ivec3(0); // valid for now: placed below
            {
                const glm::vec3 ext = m_triHi[g] - m_triLo[g];
                w.sized += static_cast<double>(std::max(ext.x, std::max(ext.y, ext.z)));
            }
            ++w.boxes;
        }
    }, 1024);
    double sized = 0.0;
    size_t boxes = 0;
    for (const Worker& w : m_workers) {
        sized += w.sized;
        boxes += w.boxes;
    }
    // Cells about as big as the boxes (a box then covers a few cells, and a
    // cell holds a few boxes); cloth moving fast gets bigger cells.
    const float triCell = std::max(cell, boxes ? float(sized / double(boxes)) : cell);
    const float inv = 1.0f / triCell;
    parallel(uint32_t(triTotal), [&](uint32_t begin, uint32_t end, Worker&) {
        for (uint32_t gt = begin; gt < end; ++gt)
            if (m_triBox[gt].valid() && !cellBox(m_triLo[gt], m_triHi[gt], inv, m_triBox[gt].lo, m_triBox[gt].hi)) m_triBox[gt] = CellBox{};
    }, 2048);
    m_triGrid.build(m_triBox);
    // The cells each vertex looks in: its bounds swept from the last pass
    // to now (+ thickness). Pinned and asleep vertices don't look (others
    // are pushed off them, from their side).
    m_vertBox.resize(m_vertBase.back());
    parallel(m_vertBase.back(), [&](uint32_t begin, uint32_t end, Worker&) {
        size_t ci = size_t(std::upper_bound(m_vertBase.begin(), m_vertBase.end(), begin) - m_vertBase.begin()) - 1;
        for (uint32_t gv = begin; gv < end; ++gv) {
            while (gv >= m_vertBase[ci + 1]) ++ci;
            const Cloth& c = *m_active[ci];
            const uint32_t v = gv - m_vertBase[ci];
            CellBox& box = m_vertBox[gv];
            box = CellBox{};
            if (c.invMass[v] <= 0.0f || !c.vertLooked[v]) continue;
            if (!cellBox(glm::min(c.pos[v], c.prev[v]) - c.thickness, glm::max(c.pos[v], c.prev[v]) + c.thickness, inv, box.lo, box.hi)) box = CellBox{};
        }
    }, 2048);
    // Edges: two sheets sliding over each other can pass edge through edge
    // with no vertex ever going through a triangle. Their bounds, for both
    // searches.
    m_edgeBox.resize(edgeTotal);
    m_edgeLo.resize(edgeTotal);
    m_edgeHi.resize(edgeTotal);
    m_edgeMoves.resize(edgeTotal);
    m_edgePatch.resize(edgeTotal);
    m_edgeLooked.resize(edgeTotal);
    parallel(uint32_t(edgeTotal), [&](uint32_t begin, uint32_t end, Worker&) {
        for (uint32_t g = begin; g < end; ++g) {
            const uint32_t ci = m_edgeCloth[g];
            const Cloth& c = *m_active[ci];
            const size_t k = size_t(g - c.edgeBase) * 2;
            const uint32_t i0 = c.edges[k], i1 = c.edges[k + 1];
            m_edgePatch[g] = m_patchBase[ci] + c.edgePatch[k / 2];
            m_edgeMoves[g] = 0;
            m_edgeLooked[g] = 0;
            if (!m_patchLooked[m_edgePatch[g]]) continue;
            m_edgeLo[g] = glm::min(glm::min(c.pos[i0], c.prev[i0]), glm::min(c.pos[i1], c.prev[i1])) - c.thickness;
            m_edgeHi[g] = glm::max(glm::max(c.pos[i0], c.prev[i0]), glm::max(c.pos[i1], c.prev[i1])) + c.thickness;
            m_edgeMoves[g] = uint8_t(c.invMass[i0] > 0.0f || c.invMass[i1] > 0.0f ? 1 : 0);
            m_edgeLooked[g] = 1;
        }
    }, 2048);
    // The GPU if there is one and it is the faster here (the CPU if it
    // can't answer, or to check it). Each is timed; the slower one is tried
    // again every kSearchProbe searches, as the scene changes.
    broadTimer.stop();
    KHY_CLOTH_PART_AS(searchTimer, search);
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto average = [](double& avg, double ms) { avg = avg > 0.0 ? avg + 0.2 * (ms - avg) : ms; };
    ++m_searches;
    ++m_parts.searches;
    // Time the slower one again from time to time: more seldom while it
    // stays far slower, at once again when the scene's size doubles or halves.
    if (m_gpu) {
        const size_t size = triTotal + edgeTotal;
        if (m_probeSize == 0 || size >= 2 * m_probeSize || 2 * size <= m_probeSize) {
            if (m_probeSize != 0) m_nextProbe = m_searches;
            m_probeSize = size;
            m_probeGap = kSearchProbe;
        }
    }
    const bool probe = m_searches == m_nextProbe;
    if (probe) m_nextProbe += m_probeGap;
    bool gpu = false;
    if (m_gpu && (m_cpuFaster ? probe : !probe || m_gpuCheck)) {
        const auto t0 = clock();
        gpu = searchOnGpu(triTotal, edgeTotal, cell);
        if (gpu) average(m_gpuSearchMs, std::chrono::duration<double, std::milli>(clock() - t0).count());
    }
    if (!gpu || m_gpuCheck) {
        std::vector<VtPair> gpuVt;
        std::vector<EePair> gpuEe;
        if (gpu) {
            gpuVt.swap(m_vtPairs);
            gpuEe.swap(m_eePairs);
        }
        const auto t0 = clock();
        searchOnCpu(triTotal, edgeTotal, cell);
        if (m_gpu && !gpu) average(m_cpuSearchMs, std::chrono::duration<double, std::milli>(clock() - t0).count());
        if (gpu) {
            auto vtKey = [](const VtPair& a) { return (uint64_t(a.cloth) << 58) ^ (uint64_t(a.vertex) << 29) ^ a.tri; };
            size_t vtMissing = 0, vtExtra = 0, eeMissing = 0, eeExtra = 0;
            {
                std::vector<uint64_t> a, b, d;
                for (const VtPair& x : m_vtPairs) a.push_back(vtKey(x));
                for (const VtPair& x : gpuVt) b.push_back(vtKey(x));
                std::sort(a.begin(), a.end());
                std::sort(b.begin(), b.end());
                std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(d));
                vtMissing = d.size();
                d.clear();
                std::set_difference(b.begin(), b.end(), a.begin(), a.end(), std::back_inserter(d));
                vtExtra = d.size();
                a.clear();
                b.clear();
                d.clear();
                for (const EePair& x : m_eePairs) a.push_back((uint64_t(x.a) << 32) | x.b);
                for (const EePair& x : gpuEe) b.push_back((uint64_t(x.a) << 32) | x.b);
                std::sort(a.begin(), a.end());
                std::sort(b.begin(), b.end());
                std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(d));
                eeMissing = d.size();
                d.clear();
                std::set_difference(b.begin(), b.end(), a.begin(), a.end(), std::back_inserter(d));
                eeExtra = d.size();
            }
            ++m_gpuChecks;
            if (vtMissing + vtExtra + eeMissing + eeExtra > 0) ++m_gpuDiffered;
            if (m_gpuChecks % 60 == 1 || vtMissing + vtExtra + eeMissing + eeExtra > 0)
                log::get("ClothGpu")->info("check {}: GPU {} vertex-triangle and {} edge pairs, CPU {} and {}; the GPU missed {} and {}, found {} and {} more "
                                           "({} of {} searches differed)",
                                           m_gpuChecks, gpuVt.size(), gpuEe.size(), m_vtPairs.size(), m_eePairs.size(), vtMissing, eeMissing, vtExtra,
                                           eeExtra, m_gpuDiffered, m_gpuChecks);
            // Go on with the GPU's answer: that is the one being checked.
            m_vtPairs.swap(gpuVt);
            m_eePairs.swap(gpuEe);
        }
    }

    if (m_gpu) {
        if (probe && m_gpuSearchMs > 0.0 && m_cpuSearchMs > 0.0) {
            const double slow = std::max(m_gpuSearchMs, m_cpuSearchMs), fast = std::min(m_gpuSearchMs, m_cpuSearchMs);
            m_probeGap = slow >= kProbeSlower * fast ? std::min(m_probeGap * 2, kSearchProbeMost) : kSearchProbe;
        }
        if (m_gpuSearchMs > 0.0 && m_cpuSearchMs > 0.0) m_cpuFaster = m_cpuSearchMs < m_gpuSearchMs;
        m_gpu->setTimes(m_gpuSearchMs, m_cpuSearchMs, m_cpuFaster);
    }
    m_parts.gpuSearches += gpu ? 1u : 0u;
    m_parts.vtPairs += uint32_t(m_vtPairs.size());
    m_parts.eePairs += uint32_t(m_eePairs.size());
    {
        const double before = m_parts.search;
        searchTimer.stop();
        m_parts.slowestSearch = std::max(m_parts.slowestSearch, m_parts.search - before);
    }
    KHY_CLOTH_PART(narrow);

    // --- Narrow phase, repeated while it undoes crossings -------------------
    // One pass fixes pairs one after another; in a stack (a throw landing
    // on a sheet on a blanket) fixing one pair can push another through,
    // so it runs again, up to kMaxPasses, until a pass undoes nothing.
    // Pushing touching pairs apart can push an edge through another too,
    // with nothing looking again: after a pass that undid nothing, one more
    // looks only for crossings among what it moved.
    //
    // Each pass after the first, the threads first look at every pair at
    // once, writing nothing: "would the real test change anything now?"
    // (in a settling bed: 1 in 2,500). (Not the first pass: there 78% of
    // the pairs see a vertex moved by an earlier pair and must be tested
    // again anyway, and the look only added to it. Letting those wait for
    // the next pass instead was measured too: wind and pinch scenes clip.)
    // Then one thread goes through the pairs in the old order and runs the
    // real test only where the look said yes, or where an earlier pair of
    // this pass moved one of its vertices. Any other pair would see just
    // what its look saw (an answer depends only on its own vertices, and
    // underWorn, set during a pass, only ever turns a change into none), so
    // skipping it changes nothing: the same cloth, bit for bit, as testing
    // every pair on one thread (KHY_CLOTH_NARROW_LOOK=0 does that).
    for (Cloth* c : m_active) c->movedIn.assign(c->pos.size(), 0);
    m_onlyCrossings = false;
    m_verified = false;
    const uint32_t pairCount = uint32_t(m_vtPairs.size() + m_eePairs.size());
    const bool look = m_narrowLook && pairCount >= kLookPairs && m_jobs && m_jobs->GetMaxConcurrency() > 1;
    if (look) m_look.resize(pairCount);
    for (int pass = 0; pass < kMaxPasses; ++pass) {
        m_pass = uint16_t(pass + 1);
        ++m_parts.narrowPasses;
        if (pass > 0) shapeTriangles();
        uint32_t undone = 0;
        // (Whatever the threads: the same cloth with one as with many.)
        const uint32_t tiled = pass == 0 && m_tiles && pairCount >= kLookPairs ? tiledPass(pairCount) : UINT32_MAX;
        if (tiled != UINT32_MAX) {
            undone = tiled;
        } else if (look && pass > 0) {
            parallel(pairCount, [&](uint32_t begin, uint32_t end, Worker&) {
                for (uint32_t i = begin; i < end; ++i) m_look[i] = narrowPair<true>(i) ? 1 : 0;
            }, 1024);
            for (uint32_t i = 0; i < pairCount; ++i)
                if (m_look[i] || pairMovedIn(i, m_pass)) undone += narrowPair<false>(i) ? 1u : 0u;
        } else {
            for (uint32_t i = 0; i < pairCount; ++i) undone += narrowPair<false>(i) ? 1u : 0u;
        }
        if (undone > 0) {
            m_onlyCrossings = false;
        } else if (m_onlyCrossings) {
            m_verified = true;
            break;
        } else {
            m_onlyCrossings = true;
        }
    }
}

// The first narrow pass on threads (task 134c). Space is cut in cubes
// (tiles) about an edge and a half wide, coloured 3 x 3 x 3 (27 colours).
// A pair goes to the tile its first vertex is in, if each of its other
// vertices is in that tile or one next to it; else it is left for the end
// (a pair stretched further: hardly ever). Two tiles of one colour are
// three apart, so pairs of theirs share no vertex: a colour's tiles run at
// once, each tile's pairs in their old order. So the pass is the pairs one
// after another in a set order (by colour, tile, old order; the left-over
// pairs last), whatever the threads: the same cloth on any machine, with
// any number of threads, but not the old order, so not the old cloth bit
// for bit. (Gauss-Seidel in colours, as for constraints in "Vivace",
// Fratarcangeli, Tibaldo and Pellacini 2016, with space tiles instead of a
// graph of the pairs: a vertex is in 30 to 130 of them here, as many
// colours, each too small to share out; tried, task 134c.)
// Off by default (KHY_CLOTH_TILES=1 turns it on): in the PF3 review scenes
// one second throw (denim from 1 m) kept 4 edges through for good with
// it, none in the old order; the rest the same or fewer. Its speed shows
// only on a desktop's cores (the cloud's 4 barely share work out).
uint32_t ClothSystem::tiledPass(uint32_t pairCount) {
    float edge = 0.0f;
    glm::vec3 lo(FLT_MAX), hi(-FLT_MAX);
    for (const Cloth* c : m_active) edge = std::max(edge, std::max(c->meanEdge, 3.0f * c->thickness));
    // (The patches' bounds hold every vertex of a triangle; loose vertices, a net's threads, are added.)
    for (uint32_t gp = 0; gp < m_patchTotal; ++gp) {
        lo = glm::min(lo, m_patchLo[gp]);
        hi = glm::max(hi, m_patchHi[gp]);
    }
    for (const Cloth* c : m_active)
        for (size_t v = 0; v < c->pos.size(); ++v)
            if (c->vertPatch[v] == UINT32_MAX) {
                lo = glm::min(lo, c->pos[v]);
                hi = glm::max(hi, c->pos[v]);
            }
    const float size = kTileEdges * edge;
    if (!(size > 0.0f) || !std::isfinite(lo.x + lo.y + lo.z + hi.x + hi.y + hi.z)) return UINT32_MAX;
    const glm::ivec3 dims = glm::ivec3(glm::floor((hi - lo) / size)) + 1;
    if (glm::any(glm::greaterThan(dims, glm::ivec3(kTileAxis))) || int64_t(dims.x) * dims.y * dims.z > int64_t(kMostTiles)) return UINT32_MAX;
    const uint32_t tiles = uint32_t(dims.x * dims.y * dims.z);
    const float inv = 1.0f / size;
    // Each vertex's tile, x y z in 10 bits each (UINT32_MAX: none, not finite).
    const uint32_t verts = m_vertBase.back();
    m_vertTile.resize(verts);
    parallel(verts, [&](uint32_t begin, uint32_t end, Worker&) {
        size_t ci = size_t(std::upper_bound(m_vertBase.begin(), m_vertBase.end(), begin) - m_vertBase.begin()) - 1;
        for (uint32_t gv = begin; gv < end; ++gv) {
            while (gv >= m_vertBase[ci + 1]) ++ci;
            const glm::vec3 u = (m_active[ci]->pos[gv - m_vertBase[ci]] - lo) * inv;
            if (!(u.x >= 0.0f && u.y >= 0.0f && u.z >= 0.0f && u.x < float(dims.x) && u.y < float(dims.y) && u.z < float(dims.z))) {
                m_vertTile[gv] = UINT32_MAX;
                continue;
            }
            const glm::uvec3 cell(u);
            m_vertTile[gv] = cell.x | cell.y << 10 | cell.z << 20;
        }
    }, 4096);
    // Each pair's tile (or `tiles`: left over), on the threads.
    m_pairTile.resize(pairCount);
    parallel(pairCount, [&](uint32_t begin, uint32_t end, Worker&) {
        for (uint32_t i = begin; i < end; ++i) {
            uint32_t g[4];
            if (i < m_vtPairs.size()) {
                const VtPair& pr = m_vtPairs[i];
                const uint32_t oi = m_triCloth[pr.tri];
                const Cloth& o = *m_active[oi];
                const uint32_t* t = &o.tris[size_t(pr.tri - o.triBase) * 3];
                g[0] = m_vertTile[m_vertBase[pr.cloth] + pr.vertex];
                g[1] = m_vertTile[m_vertBase[oi] + t[0]];
                g[2] = m_vertTile[m_vertBase[oi] + t[1]];
                g[3] = m_vertTile[m_vertBase[oi] + t[2]];
            } else {
                const EePair& pr = m_eePairs[i - m_vtPairs.size()];
                const uint32_t ci = m_edgeCloth[pr.a], oi = m_edgeCloth[pr.b];
                const uint32_t* ea = &m_active[ci]->edges[size_t(pr.a - m_active[ci]->edgeBase) * 2];
                const uint32_t* eb = &m_active[oi]->edges[size_t(pr.b - m_active[oi]->edgeBase) * 2];
                g[0] = m_vertTile[m_vertBase[ci] + ea[0]];
                g[1] = m_vertTile[m_vertBase[ci] + ea[1]];
                g[2] = m_vertTile[m_vertBase[oi] + eb[0]];
                g[3] = m_vertTile[m_vertBase[oi] + eb[1]];
            }
            bool near = g[0] != UINT32_MAX;
            for (int k = 1; k < 4 && near; ++k) {
                if (g[k] == UINT32_MAX) {
                    near = false;
                    break;
                }
                for (uint32_t shift : { 0u, 10u, 20u }) {
                    const int d = int(g[k] >> shift & 1023u) - int(g[0] >> shift & 1023u);
                    if (d < -1 || d > 1) near = false;
                }
            }
            m_pairTile[i] = near ? (g[0] & 1023u) + uint32_t(dims.x) * ((g[0] >> 10 & 1023u) + uint32_t(dims.y) * (g[0] >> 20)) : tiles;
        }
    }, 2048);
    // The tiles in colour order, then the pairs by tile (counting sort:
    // each tile's pairs keep their old order).
    m_tileRank.resize(tiles + 1);
    m_colourFirst.assign(kTileColours + 1, 0);
    {
        uint32_t r = 0;
        for (uint32_t colour = 0; colour < kTileColours; ++colour) {
            m_colourFirst[colour] = r;
            for (int z = int(colour / 9); z < dims.z; z += 3)
                for (int y = int(colour / 3 % 3); y < dims.y; y += 3)
                    for (int x = int(colour % 3); x < dims.x; x += 3) m_tileRank[uint32_t(x + dims.x * (y + dims.y * z))] = r++;
        }
        m_colourFirst[kTileColours] = r;
        m_tileRank[tiles] = r; // left over: last
    }
    m_tileStart.assign(tiles + 2, 0);
    for (uint32_t i = 0; i < pairCount; ++i) ++m_tileStart[m_tileRank[m_pairTile[i]] + 1];
    for (uint32_t k = 0; k <= tiles; ++k) m_tileStart[k + 1] += m_tileStart[k];
    m_tileFill.assign(m_tileStart.begin(), m_tileStart.end() - 1);
    m_tileOrder.resize(pairCount);
    for (uint32_t i = 0; i < pairCount; ++i) m_tileOrder[m_tileFill[m_tileRank[m_pairTile[i]]]++] = i;
    uint32_t undone = 0;
    for (uint32_t colour = 0; colour < kTileColours; ++colour) {
        const uint32_t first = m_colourFirst[colour], count = m_colourFirst[colour + 1] - first;
        const uint32_t pairs = m_tileStart[first + count] - m_tileStart[first];
        if (pairs == 0) continue;
        if (pairs < kTileParallel) {
            for (uint32_t j = m_tileStart[first]; j < m_tileStart[first + count]; ++j) undone += narrowPair<false>(m_tileOrder[j]) ? 1u : 0u;
            continue;
        }
        // Shared out by pairs, not by tiles (some tiles hold none): part p
        // starts at the first tile at or past p / parts of the pairs.
        const uint32_t parts = std::min(count, uint32_t(m_jobs ? std::max(1, m_jobs->GetMaxConcurrency()) : 1));
        m_tileCut.resize(parts + 1);
        for (uint32_t q = 0, k = first; q <= parts; ++q) {
            const uint32_t want = m_tileStart[first] + uint32_t(uint64_t(pairs) * q / parts);
            while (k < first + count && m_tileStart[k] < want) ++k;
            m_tileCut[q] = q == parts ? first + count : k;
        }
        parallel(parts, [&](uint32_t begin, uint32_t end, Worker& w) {
            size_t n = 0;
            for (uint32_t j = m_tileStart[m_tileCut[begin]]; j < m_tileStart[m_tileCut[end]]; ++j) n += narrowPair<false>(m_tileOrder[j]) ? 1u : 0u;
            w.misses = n;
        }, 1);
        for (const Worker& w : m_workers) undone += uint32_t(w.misses);
    }
    for (uint32_t j = m_tileStart[tiles]; j < pairCount; ++j) undone += narrowPair<false>(m_tileOrder[j]) ? 1u : 0u;
    m_parts.leftOver += pairCount - m_tileStart[tiles];
    return undone;
}

bool ClothSystem::pairSelf(uint32_t i) const {
    if (i < m_vtPairs.size()) return m_vtPairs[i].cloth == m_triCloth[m_vtPairs[i].tri];
    const EePair& pr = m_eePairs[i - m_vtPairs.size()];
    return m_edgeCloth[pr.a] == m_edgeCloth[pr.b];
}

// Pair i of the narrow phase (the vertex-triangle pairs, then the
// edge-edge ones): skipped (pass after the first: nothing of it moved in
// the last; too far apart), else tested. True: it undid a crossing.
bool ClothSystem::pairMovedIn(uint32_t i, uint16_t pass, bool untangled) const {
    // (untangled: instead, did the last untangle() move one of its vertices?)
    auto moved = [&](const Cloth& c, uint32_t v) { return untangled ? c.untangleStamp.size() > v && c.untangleStamp[v] == m_untangleStampNow : c.movedIn[v] == pass; };
    if (i < m_vtPairs.size()) {
        const VtPair& pr = m_vtPairs[i];
        const Cloth& c = *m_active[pr.cloth];
        const Cloth& o = *m_active[m_triCloth[pr.tri]];
        const uint32_t* t = &o.tris[size_t(pr.tri - o.triBase) * 3];
        return moved(c, pr.vertex) || moved(o, t[0]) || moved(o, t[1]) || moved(o, t[2]);
    }
    const EePair& pr = m_eePairs[i - m_vtPairs.size()];
    const Cloth& c = *m_active[m_edgeCloth[pr.a]];
    const Cloth& o = *m_active[m_edgeCloth[pr.b]];
    const uint32_t* ea = &c.edges[size_t(pr.a - c.edgeBase) * 2];
    const uint32_t* eb = &o.edges[size_t(pr.b - o.edgeBase) * 2];
    return moved(c, ea[0]) || moved(c, ea[1]) || moved(o, eb[0]) || moved(o, eb[1]);
}

template <bool Look>
bool ClothSystem::narrowPair(uint32_t i) {
    const uint16_t last = uint16_t(m_pass - 1); // after the first pass, only what the last pass moved can have changed
    if (i < m_vtPairs.size()) {
        const VtPair& pr = m_vtPairs[i];
        Cloth& c = *m_active[pr.cloth];
        Cloth& o = *m_active[m_triCloth[pr.tri]];
        const uint32_t tri = pr.tri - o.triBase;
        if (last > 0) {
            const uint32_t* t = &o.tris[size_t(tri) * 3];
            if (c.movedIn[pr.vertex] != last && o.movedIn[t[0]] != last && o.movedIn[t[1]] != last && o.movedIn[t[2]] != last) return false;
        }
        // Too far from the triangle, for how far it moved relative to it:
        // can't touch or have crossed it.
        const glm::vec4& sph = o.triSphere[tri];
        const float reach = sph.w + std::max(c.thickness, o.thickness) + glm::length(c.pos[pr.vertex] - c.prev[pr.vertex] - o.triMove[tri]);
        const glm::vec3 dc = c.pos[pr.vertex] - glm::vec3(sph);
        if (glm::dot(dc, dc) > reach * reach) return false;
        return testVertexTriangle<Look>(c, pr.vertex, o, tri);
    }
    const EePair& pr = m_eePairs[i - m_vtPairs.size()];
    Cloth& c = *m_active[m_edgeCloth[pr.a]];
    Cloth& o = *m_active[m_edgeCloth[pr.b]];
    if (last > 0) {
        const uint32_t* ea = &c.edges[size_t(pr.a - c.edgeBase) * 2];
        const uint32_t* eb = &o.edges[size_t(pr.b - o.edgeBase) * 2];
        if (c.movedIn[ea[0]] != last && c.movedIn[ea[1]] != last && o.movedIn[eb[0]] != last && o.movedIn[eb[1]] != last) return false;
    }
    return testEdgeEdge<Look>(c, pr.a - c.edgeBase, o, pr.b - o.edgeBase);
}

// The broad phase's queries on the CPU (on Jolt's job system): vertices
// against the triangles' hash, then the edges the vertices found near
// another surface against each other.
void ClothSystem::searchOnCpu(size_t triTotal, size_t edgeTotal, float cell) {
    // Only the vertices that look, listed first so each thread gets an even
    // share of them (they bunch up where cloth is folded or touching).
    m_queries.clear();
    for (size_t ci = 0; ci < m_active.size(); ++ci)
        for (uint32_t gv = m_vertBase[ci]; gv < m_vertBase[ci + 1]; ++gv)
            if (m_vertBox[gv].valid()) m_queries.push_back(gv);
    parallel(uint32_t(m_queries.size()), [&](uint32_t begin, uint32_t end, Worker& w) {
        w.stamp.assign(triTotal, UINT32_MAX);
        w.vt.clear();
        size_t ci = begin < end ? size_t(std::upper_bound(m_vertBase.begin(), m_vertBase.end(), m_queries[begin]) - m_vertBase.begin()) - 1 : 0;
        for (uint32_t q = begin; q < end; ++q) {
            const uint32_t gv = m_queries[q];
            while (gv >= m_vertBase[ci + 1]) ++ci;
            Cloth& c = *m_active[ci];
            const uint32_t v = gv - m_vertBase[ci];
            if (c.invMass[v] <= 0.0f) continue; // pinned or asleep: others are pushed off it, from their side
            if (!c.vertLooked[v]) continue;
            const bool loose = c.vertPatch[v] == UINT32_MAX;
            const uint32_t vp = loose ? 0u : m_patchBase[ci] + c.vertPatch[v];
            if (!m_vertBox[gv].valid()) continue;
            const glm::ivec3 a = m_vertBox[gv].lo, b = m_vertBox[gv].hi;
            const size_t found = w.vt.size();
            for (int x = a.x; x <= b.x; ++x)
                for (int y = a.y; y <= b.y; ++y)
                    for (int z = a.z; z <= b.z; ++z) {
                        const uint32_t h = hashCell(x, y, z) & m_triGrid.mask;
                        for (uint32_t e = m_triGrid.start[h]; e < m_triGrid.start[h + 1]; ++e) {
                            const uint32_t gt = m_triGrid.items[e];
                            // Seen from the first cell both boxes cover (and only
                            // for its box, not for another cell sharing the hash).
                            if (!firstShared(glm::ivec3(x, y, z), a, m_triBox[gt])) continue;
                            if (w.stamp[gt] == gv) continue; // in the bucket twice
                            w.stamp[gt] = gv;
                            Cloth& o = *m_active[m_triCloth[gt]];
                            const uint32_t tri = gt - o.triBase;
                            // Far from the triangle for how far it moved relative to it
                            // (with room for the passes to move things): skip.
                            const glm::vec4& sph = o.triSphere[tri];
                            const float reach = sph.w + 3.0f * std::max(c.thickness, o.thickness) + glm::length(c.pos[v] - c.prev[v] - o.triMove[tri]);
                            const glm::vec3 dc = c.pos[v] - glm::vec3(sph);
                            const float d2 = glm::dot(dc, dc);
                            // Within an edge of it: its edges may meet the triangle's (edge pass below).
                            const float edgeReach = reach + c.meanEdge;
                            if (d2 > edgeReach * edgeReach) continue;
                            // (Its own fabric a few threads away doesn't count: that's always this near.)
                            const uint32_t* t = &o.tris[size_t(tri) * 3];
                            const glm::vec3 apart = c.rest[v] - o.rest[t[0]];
                            if (&o != &c || glm::dot(apart, apart) > 9.0f * c.meanEdge * c.meanEdge) {
                                for (uint8_t* flag : { &c.nearOther[v], &o.nearOther[t[0]], &o.nearOther[t[1]], &o.nearOther[t[2]] })
                                    setFlag(*flag);
                            }
                            if (d2 > reach * reach) continue;
                            // (The flags above are set whatever the patches: an edge of a
                            // patch looked at may end at a vertex of one that isn't.)
                            if (!loose && !patchPair(vp, m_patchBase[m_triCloth[gt]] + o.triPatch[tri])) continue;
                            // Its own triangles and its neighbours' (last: the dearest test;
                            // they are too near in the fabric to have set the flags above).
                            if (&o == &c && nearInTopology(c, v, tri)) continue;
                            w.vt.push_back({ uint32_t(ci), v, gt });
                        }
                    }
            // In triangle order (as the GPU's answer is sorted): the order the
            // narrow phase fixes them in.
            std::sort(w.vt.begin() + long(found), w.vt.end(), [](const VtPair& lhsPair, const VtPair& rhsPair) { return lhsPair.tri < rhsPair.tri; });
        }
    });
    m_vtPairs.clear();
    for (const Worker& w : m_workers) m_vtPairs.insert(m_vtPairs.end(), w.vt.begin(), w.vt.end());

    // Only edges near another surface can meet another edge (the vertex
    // queries flagged them): the rest stay out of the hash.
    double edgeSized = 0.0;
    size_t edgeBoxes = 0;
    for (size_t ge = 0; ge < edgeTotal; ++ge) {
        m_edgeBox[ge] = CellBox{};
        if (!m_edgeLooked[ge]) continue;
        const Cloth& c = *m_active[m_edgeCloth[ge]];
        const uint32_t* ends = &c.edges[size_t(ge - c.edgeBase) * 2];
        if (c.nearOther[ends[0]] || c.nearOther[ends[1]]) m_edgeMoves[ge] |= 2;
        if (m_edgeMoves[ge] & 2) {
            m_edgeBox[ge].lo = m_edgeBox[ge].hi = glm::ivec3(0); // placed below
            const glm::vec3 ext = m_edgeHi[ge] - m_edgeLo[ge];
            edgeSized += static_cast<double>(std::max(ext.x, std::max(ext.y, ext.z)));
            ++edgeBoxes;
        }
    }
    // (Half as big again as the boxes: fewer cells per edge, measured fastest.)
    const float edgeInv = 1.0f / (1.5f * std::max(cell, edgeBoxes ? float(edgeSized / double(edgeBoxes)) : cell));
    for (size_t ge = 0; ge < edgeTotal; ++ge)
        if (m_edgeBox[ge].valid() && !cellBox(m_edgeLo[ge], m_edgeHi[ge], edgeInv, m_edgeBox[ge].lo, m_edgeBox[ge].hi)) m_edgeBox[ge] = CellBox{};
    m_edgeGrid.build(m_edgeBox);
    m_edgeGrid.packed.resize(m_edgeGrid.items.size());
    for (size_t k = 0; k < m_edgeGrid.items.size(); ++k) {
        const uint32_t ge = m_edgeGrid.items[k];
        m_edgeGrid.packed[k] = Grid::Packed{ m_edgeLo[ge], ge, m_edgeHi[ge], m_edgeMoves[ge], m_edgeBox[ge].lo, 0u };
    }
    // Only edges that can move, near another surface (found by the vertex
    // pass): nothing else can meet another edge this step.
    m_queries.clear();
    for (uint32_t ge = 0; ge < edgeTotal; ++ge)
        if (m_edgeMoves[ge] == 3) m_queries.push_back(ge);
    parallel(uint32_t(m_queries.size()), [&](uint32_t begin, uint32_t end, Worker& w) {
        w.stamp.assign(edgeTotal, UINT32_MAX);
        w.ee.clear();
        for (uint32_t q = begin; q < end; ++q) {
            const uint32_t ge = m_queries[q];
            const CellBox& b = m_edgeBox[ge];
            Cloth& c = *m_active[m_edgeCloth[ge]];
            const uint32_t e = ge - c.edgeBase;
            const glm::vec3 lo = m_edgeLo[ge], hi = m_edgeHi[ge];
            const size_t found = w.ee.size();
            for (int x = b.lo.x; x <= b.hi.x; ++x)
                for (int y = b.lo.y; y <= b.hi.y; ++y)
                    for (int z = b.lo.z; z <= b.hi.z; ++z) {
                        const uint32_t h = hashCell(x, y, z) & m_edgeGrid.mask;
                        const Grid::Packed* p = m_edgeGrid.packed.data() + m_edgeGrid.start[h];
                        const Grid::Packed* pe = m_edgeGrid.packed.data() + m_edgeGrid.start[h + 1];
                        const glm::ivec3 here(x, y, z);
                        for (; p != pe; ++p) {
                            // Each pair once: from the lower edge when both move.
                            if (p->moves == 3 && p->index <= ge) continue;
                            // Bounds apart (most of a bucket), read in a row.
                            if (p->hi.x < lo.x || p->hi.y < lo.y || p->hi.z < lo.z || p->lo.x > hi.x || p->lo.y > hi.y || p->lo.z > hi.z) continue;
                            // Seen from the first cell both cover only (firstShared: the
                            // bounds overlapping, it is in both boxes).
                            if (here != glm::max(b.lo, p->cell)) continue;
                            const uint32_t gf = p->index;
                            if (w.stamp[gf] == ge) continue;
                            w.stamp[gf] = ge;
                            if (!patchPair(m_edgePatch[ge], m_edgePatch[gf])) continue;
                            Cloth& o = *m_active[m_edgeCloth[gf]];
                            const uint32_t f = gf - o.edgeBase;
                            if (&o == &c && edgesNear(c, e, f)) continue;
                            // (The volume test first: no closest points, and it
                            // turns away most of what reaches here.)
                            if (edgesApart(c, e, o, f, 3.0f * std::max(c.thickness, o.thickness))) continue;
                            if (edgesFar(c, e, o, f, 3.0f * std::max(c.thickness, o.thickness))) continue;
                            w.ee.push_back({ ge, gf });
                        }
                    }
            std::sort(w.ee.begin() + long(found), w.ee.end(), [](const EePair& lhsPair, const EePair& rhsPair) { return lhsPair.b < rhsPair.b; });
        }
    });
    m_eePairs.clear();
    for (const Worker& w : m_workers) m_eePairs.insert(m_eePairs.end(), w.ee.begin(), w.ee.end());
}

// The same queries on the GPU (khy::ClothGpu, engine/shaders/cloth_pairs.comp):
// everything they read packed into one buffer of 32-bit words, the header
// first (the shader's H_ words). False: the CPU must do it.
bool ClothSystem::searchOnGpu(size_t triTotal, size_t edgeTotal, float cell) {
    const uint32_t verts = m_vertBase.back();
    // Every edge whose patch is looked at, in a hash of its own: which of
    // them are near another surface is only known on the GPU.
    double sized = 0.0;
    size_t boxes = 0;
    for (size_t ge = 0; ge < edgeTotal; ++ge) {
        if (!m_edgeLooked[ge]) continue;
        const glm::vec3 ext = m_edgeHi[ge] - m_edgeLo[ge];
        sized += static_cast<double>(std::max(ext.x, std::max(ext.y, ext.z)));
        ++boxes;
    }
    const float edgeInv = 1.0f / std::max(cell, boxes ? float(sized / double(boxes)) : cell);
    m_edgeAllBox.assign(edgeTotal, CellBox{});
    for (size_t ge = 0; ge < edgeTotal; ++ge)
        if (m_edgeLooked[ge] && !cellBox(m_edgeLo[ge], m_edgeHi[ge], edgeInv, m_edgeAllBox[ge].lo, m_edgeAllBox[ge].hi)) m_edgeAllBox[ge] = CellBox{};
    m_edgeAllGrid.build(m_edgeAllBox);

    std::vector<uint32_t>& w = m_gpuWords;
    constexpr size_t kHeader = 33;
    w.assign(kHeader, 0u);
    auto begin = [&w](size_t word) { w[word] = uint32_t(w.size()); };
    auto f = [](float x) {
        uint32_t u;
        std::memcpy(&u, &x, 4);
        return u;
    };
    auto vec4 = [&w, &f](const glm::vec3& v, float x) { w.insert(w.end(), { f(v.x), f(v.y), f(v.z), f(x) }); };
    auto box = [&w](const CellBox& b) {
        const CellBox c = b.valid() ? b : CellBox{ glm::ivec3(0), glm::ivec3(-1) };
        w.insert(w.end(), { uint32_t(c.lo.x), uint32_t(c.lo.y), uint32_t(c.lo.z), uint32_t(c.hi.x), uint32_t(c.hi.y), uint32_t(c.hi.z) });
    };
    w[0] = verts;
    w[1] = uint32_t(triTotal);
    w[2] = uint32_t(edgeTotal);
    w[3] = m_triGrid.mask;
    w[4] = m_edgeAllGrid.mask;
    w[5] = m_patchTotal;
    w[6] = m_allPairs ? 1u : 0u;
    // (7, 8: how many pairs it may answer, filled in by ClothGpu.)
    begin(9); // positions, w = the cloth's thickness
    for (const Cloth* c : m_active)
        for (const glm::vec3& p : c->pos) vec4(p, c->thickness);
    begin(10); // at the last pass, w = the cloth's mean edge
    for (const Cloth* c : m_active)
        for (const glm::vec3& p : c->prev) vec4(p, c->meanEdge);
    begin(11); // at rest
    for (const Cloth* c : m_active)
        for (const glm::vec3& p : c->rest) vec4(p, 0.0f);
    begin(12); // 1 = can move, 2 = looked at
    for (const Cloth* c : m_active)
        for (size_t v = 0; v < c->pos.size(); ++v) w.push_back((c->invMass[v] > 0.0f ? 1u : 0u) | (c->vertLooked[v] ? 2u : 0u));
    begin(13); // patch (pass-wide), or none
    for (size_t ci = 0; ci < m_active.size(); ++ci)
        for (uint32_t p : m_active[ci]->vertPatch) w.push_back(p == UINT32_MAX ? UINT32_MAX : m_patchBase[ci] + p);
    begin(14); // cloth
    for (size_t ci = 0; ci < m_active.size(); ++ci) w.insert(w.end(), m_active[ci]->pos.size(), uint32_t(ci));
    begin(15);
    for (const CellBox& b : m_vertBox) box(b);
    begin(16); // neighbours: where each vertex's start (pass-wide), then them
    {
        uint32_t at = 0;
        for (const Cloth* c : m_active) {
            for (size_t v = 0; v < c->pos.size(); ++v) w.push_back(at + c->ringStart[v]);
            at += uint32_t(c->ring.size());
        }
        w.push_back(at);
        begin(17);
        for (size_t ci = 0; ci < m_active.size(); ++ci)
            for (uint32_t n : m_active[ci]->ring) w.push_back(m_vertBase[ci] + n);
    }
    begin(18); // triangles: pass-wide vertices, cloth
    for (size_t ci = 0; ci < m_active.size(); ++ci) {
        const Cloth& c = *m_active[ci];
        for (size_t t = 0; t + 2 < c.tris.size(); t += 3)
            w.insert(w.end(), { m_vertBase[ci] + c.tris[t], m_vertBase[ci] + c.tris[t + 1], m_vertBase[ci] + c.tris[t + 2], uint32_t(ci) });
    }
    begin(19);
    for (const Cloth* c : m_active)
        for (const glm::vec4& sph : c->triSphere) vec4(glm::vec3(sph), sph.w);
    begin(20);
    for (const Cloth* c : m_active)
        for (const glm::vec3& m : c->triMove) vec4(m, 0.0f);
    begin(21);
    for (size_t ci = 0; ci < m_active.size(); ++ci)
        for (uint32_t p : m_active[ci]->triPatch) w.push_back(m_patchBase[ci] + p);
    begin(22);
    for (const CellBox& b : m_triBox) box(b);
    begin(23);
    w.insert(w.end(), m_triGrid.start.begin(), m_triGrid.start.end());
    begin(24);
    w.insert(w.end(), m_triGrid.items.begin(), m_triGrid.items.end());
    begin(25); // edges: pass-wide ends, cloth, 1 = can move
    for (size_t ge = 0; ge < edgeTotal; ++ge) {
        const Cloth& c = *m_active[m_edgeCloth[ge]];
        const uint32_t* ends = &c.edges[size_t(ge - c.edgeBase) * 2];
        const uint32_t base = m_vertBase[m_edgeCloth[ge]];
        w.insert(w.end(), { base + ends[0], base + ends[1], m_edgeCloth[ge], uint32_t(m_edgeMoves[ge] & 1) });
    }
    begin(26);
    for (size_t ge = 0; ge < edgeTotal; ++ge) vec4(m_edgeLooked[ge] ? m_edgeLo[ge] : glm::vec3(0.0f), 0.0f);
    begin(27);
    for (size_t ge = 0; ge < edgeTotal; ++ge) vec4(m_edgeLooked[ge] ? m_edgeHi[ge] : glm::vec3(0.0f), 0.0f);
    begin(28);
    w.insert(w.end(), m_edgePatch.begin(), m_edgePatch.end());
    begin(29);
    for (const CellBox& b : m_edgeAllBox) box(b);
    begin(30);
    w.insert(w.end(), m_edgeAllGrid.start.begin(), m_edgeAllGrid.start.end());
    begin(31);
    w.insert(w.end(), m_edgeAllGrid.items.begin(), m_edgeAllGrid.items.end());
    begin(32);
    for (uint64_t bits : m_patchPairs) w.insert(w.end(), { uint32_t(bits), uint32_t(bits >> 32) });
    w.push_back(0u); // (no array may be empty past the end)

    if (!m_gpu->search(w, verts, uint32_t(edgeTotal), m_gpuVt, m_gpuEe, m_gpuFlags)) return false;

    // Sorted (the GPU answers in any order; the narrow phase fixes them in
    // this one, as the CPU finds them), each once.
    std::vector<uint64_t> keys(m_gpuVt.size() / 2);
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = (uint64_t(m_gpuVt[i * 2]) << 32) | m_gpuVt[i * 2 + 1];
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    m_vtPairs.clear();
    size_t ci = 0;
    for (uint64_t k : keys) {
        const uint32_t gv = uint32_t(k >> 32);
        while (gv >= m_vertBase[ci + 1]) ++ci;
        m_vtPairs.push_back({ uint32_t(ci), gv - m_vertBase[ci], uint32_t(k) });
    }
    keys.resize(m_gpuEe.size() / 2);
    for (size_t i = 0; i < keys.size(); ++i) keys[i] = (uint64_t(m_gpuEe[i * 2]) << 32) | m_gpuEe[i * 2 + 1];
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    m_eePairs.clear();
    for (uint64_t k : keys) m_eePairs.push_back({ uint32_t(k >> 32), uint32_t(k) });
    for (size_t c = 0; c < m_active.size(); ++c)
        for (size_t v = 0; v < m_active[c]->pos.size(); ++v) m_active[c]->nearOther[v] = m_gpuFlags[m_vertBase[c] + v] ? 1 : 0;
    return true;
}

// Cheap reject: two edges can only pass through each other when the
// tetrahedron they span turns inside out (its volume changes sign), and
// can only be closer than gap when their lines are.
bool ClothSystem::edgesApart(const Cloth& c, uint32_t e, const Cloth& o, uint32_t f, float gap) {
    const uint32_t a0 = c.edges[size_t(e) * 2], a1 = c.edges[size_t(e) * 2 + 1];
    const uint32_t b0 = o.edges[size_t(f) * 2], b1 = o.edges[size_t(f) * 2 + 1];
    const glm::vec3 uab = glm::cross(c.pos[a1] - c.pos[a0], o.pos[b1] - o.pos[b0]);
    const float vol = glm::dot(o.pos[b0] - c.pos[a0], uab);
    const float volPrev = glm::dot(o.prev[b0] - c.prev[a0], glm::cross(c.prev[a1] - c.prev[a0], o.prev[b1] - o.prev[b0]));
    return vol * volPrev > 0.0f && vol * vol >= gap * gap * glm::dot(uab, uab);
}

// Too far apart now, for how far they moved relative to each other this
// step, to have touched on the way: the distance between two segments
// changes by at most the most any point of one moved relative to the other.
bool ClothSystem::edgesFar(const Cloth& c, uint32_t e, const Cloth& o, uint32_t f, float gap) {
    const uint32_t a0 = c.edges[size_t(e) * 2], a1 = c.edges[size_t(e) * 2 + 1];
    const uint32_t b0 = o.edges[size_t(f) * 2], b1 = o.edges[size_t(f) * 2 + 1];
    const glm::vec3 mb = 0.5f * ((o.pos[b0] - o.prev[b0]) + (o.pos[b1] - o.prev[b1]));
    const float moved = std::max(glm::length(c.pos[a0] - c.prev[a0] - mb), glm::length(c.pos[a1] - c.prev[a1] - mb)) +
                        0.5f * glm::length((o.pos[b0] - o.prev[b0]) - (o.pos[b1] - o.prev[b1]));
    const float reach = gap + moved;
    // First the midpoints (cheap): no closer than they are, less both half lengths.
    const glm::vec3 ma = 0.5f * (c.pos[a0] + c.pos[a1]), mo = 0.5f * (o.pos[b0] + o.pos[b1]);
    const float far = reach + 0.5f * (glm::length(c.pos[a1] - c.pos[a0]) + glm::length(o.pos[b1] - o.pos[b0]));
    if (glm::dot(ma - mo, ma - mo) > far * far) return true;
    float s, t;
    closestSegments(c.pos[a0], c.pos[a1], o.pos[b0], o.pos[b1], s, t);
    const glm::vec3 d = glm::mix(c.pos[a0], c.pos[a1], s) - glm::mix(o.pos[b0], o.pos[b1], t);
    return glm::dot(d, d) > reach * reach;
}

bool ClothSystem::edgesNear(const Cloth& c, uint32_t e, uint32_t f) const {
    const uint32_t a0 = c.edges[size_t(e) * 2], a1 = c.edges[size_t(e) * 2 + 1];
    const uint32_t b0 = c.edges[size_t(f) * 2], b1 = c.edges[size_t(f) * 2 + 1];
    for (uint32_t a : { a0, a1 }) {
        const uint32_t* r0 = c.ring.data() + c.ringStart[a];
        const uint32_t* r1 = c.ring.data() + c.ringStart[a + 1];
        for (uint32_t b : { b0, b1 })
            if (a == b || std::binary_search(r0, r1, b)) return true;
    }
    return false;
}

template <bool Look>
bool ClothSystem::testEdgeEdge(Cloth& c, uint32_t e, Cloth& o, uint32_t f) {
    const uint32_t a0 = c.edges[size_t(e) * 2], a1 = c.edges[size_t(e) * 2 + 1];
    const uint32_t b0 = o.edges[size_t(f) * 2], b1 = o.edges[size_t(f) * 2 + 1];
    const float thick = std::max(c.thickness, o.thickness);
    if (edgesApart(c, e, o, f, thick)) return false;
    // (As testVertexTriangle: world cloth between a worn cloth and its body is let through.)
    if (&o != &c && !c.hair && !o.hair && c.worn != o.worn) {
        const Cloth& w = c.worn ? o : c;
        const uint32_t w0 = c.worn ? b0 : a0, w1 = c.worn ? b1 : a1;
        if (w.underWorn[w0] || w.underWorn[w1]) return false;
    }
    const glm::vec3 ua = c.pos[a1] - c.pos[a0], ub = o.pos[b1] - o.pos[b0];
    const glm::vec3 uab = glm::cross(ua, ub);
    const float vol = glm::dot(o.pos[b0] - c.pos[a0], uab);
    const float volPrev = glm::dot(o.prev[b0] - c.prev[a0], glm::cross(c.prev[a1] - c.prev[a0], o.prev[b1] - o.prev[b0]));
    const float uab2 = glm::dot(uab, uab);
    const bool tangled = tangledAt(std::max(std::max(c.undoneStreak[a0], c.undoneStreak[a1]), std::max(o.undoneStreak[b0], o.undoneStreak[b1])));
    // Nearly parallel edges have no well-defined closest points to compare.
    const bool crossing = vol * volPrev <= 0.0f && uab2 > 0.04f * glm::dot(ua, ua) * glm::dot(ub, ub);
    // A pass that only undoes crossings: nothing to do for edges that can't have crossed.
    if (m_onlyCrossings && (!crossing || tangled)) return false;
    float s, t;
    closestSegments(c.pos[a0], c.pos[a1], o.pos[b0], o.pos[b1], s, t);
    const glm::vec3 d = glm::mix(c.pos[a0], c.pos[a1], s) - glm::mix(o.pos[b0], o.pos[b1], t);
    const float l = glm::length(d);
    // Only edges meeting in their middles: at an end, the vertex against
    // triangle test is the one that sees it.
    auto middle = [](float u) { return u > 0.02f && u < 0.98f; };
    glm::vec3 n;
    float gap;
    bool crossed = false;
    // Which side of each other they were on: the closest points at the
    // last pass (only needed for edges that may have gone through).
    float sp = 0.0f, tp = 0.0f, lPrev = 0.0f;
    glm::vec3 dPrev(0.0f);
    if (crossing && !tangled) {
        closestSegments(c.prev[a0], c.prev[a1], o.prev[b0], o.prev[b1], sp, tp);
        dPrev = glm::mix(c.prev[a0], c.prev[a1], sp) - glm::mix(o.prev[b0], o.prev[b1], tp);
        lPrev = glm::length(dPrev);
    }
    // (An end that can't move (pinned, or its cloth asleep) has no vertex
    // against triangle test of its own: there, the edges' test sees it. A
    // throw sliding over one asleep was left 6 edges through it for good.)
    auto endOk = [&](float u, const Cloth& k, uint32_t v0, uint32_t v1) { return middle(u) || (m_eeEnds && k.invMass[u < 0.5f ? v0 : v1] <= 0.0f); };
    if (crossing && lPrev > 1e-6f && !tangled && endOk(sp, c, a0, a1) && endOk(tp, o, b0, b1) && endOk(s, c, a0, a1) && endOk(t, o, b0, b1) && glm::dot(d, dPrev) < 0.0f) {
        // Went through each other since the last pass: back to the side they came from.
        n = dPrev / lPrev;
        gap = glm::dot(d, n);
        crossed = true;
    } else {
        if (m_onlyCrossings || l >= thick || l < 1e-7f || !middle(s) || !middle(t)) return false;
        n = d / l;
        gap = l;
    }
    const float w0 = c.invMass[a0] * (1.0f - s), w1 = c.invMass[a1] * s;
    const float w2 = o.invMass[b0] * (1.0f - t), w3 = o.invMass[b1] * t;
    const float wsum = w0 * (1.0f - s) + w1 * s + w2 * (1.0f - t) + w3 * t;
    if (wsum <= 0.0f) return false;
    // (As testVertexTriangle: near, a band from kRestBand x thick up only stops the approach.)
    if constexpr (Look) return true;
    const float target = crossed ? thick : std::max(gap, kRestBand * thick);
    const float lambda = (target - gap) / wsum;
    c.movedIn[a0] = c.movedIn[a1] = o.movedIn[b0] = o.movedIn[b1] = m_pass;
    const float moved = std::max(std::max(c.motion[a0], c.motion[a1]), std::max(o.motion[b0], o.motion[b1]));
    for (float* r : { &c.reach[a0], &c.reach[a1], &o.reach[b0], &o.reach[b1] }) *r = std::max(*r, moved);
    c.pos[a0] += n * (w0 * lambda);
    c.pos[a1] += n * (w1 * lambda);
    o.pos[b0] -= n * (w2 * lambda);
    o.pos[b1] -= n * (w3 * lambda);
    // Velocity: no more approach along n.
    const glm::vec3 va = glm::mix(c.vel[a0], c.vel[a1], s), vb = glm::mix(o.vel[b0], o.vel[b1], t);
    const float vrel = glm::dot(va - vb, n);
    if (vrel < 0.0f) {
        const float j = -vrel / wsum;
        c.vel[a0] += n * (w0 * j);
        c.vel[a1] += n * (w1 * j);
        o.vel[b0] -= n * (w2 * j);
        o.vel[b1] -= n * (w3 * j);
    }
    countUp(c.stats.selfContacts);
    if (crossed) {
        countUp(c.stats.crossingsUndone);
        c.undoneNow[a0] = c.undoneNow[a1] = 1;
        o.undoneNow[b0] = o.undoneNow[b1] = 1;
    }
    return crossed;
}

template <bool Look>
bool ClothSystem::testVertexTriangle(Cloth& c, uint32_t v, Cloth& o, uint32_t tri) {
    const uint32_t* t = &o.tris[size_t(tri) * 3];
    const float thick = std::max(c.thickness, o.thickness);
    glm::vec3& p = c.pos[v];
    const glm::vec3 &a = o.pos[t[0]], &b = o.pos[t[1]], &d = o.pos[t[2]];
    const glm::vec3& nrm = o.triN[tri];
    const float s = glm::dot(p - a, nrm);
    // Which side it was on: the same test with last pass's positions.
    const glm::vec3 &pa = o.prev[t[0]], &pb = o.prev[t[1]], &pd = o.prev[t[2]];
    const float sp = glm::dot(c.prev[v] - pa, o.triNPrev[tri]);
    // Cloth of the world between a worn cloth and its body (a curtain
    // under a cape): let through to the outside, not carried off.
    if (&o != &c && !c.hair && !o.hair) {
        if (o.worn && !c.worn && sp < 0.0f && std::fabs(sp) < 4.0f * thick + c.motion[v] + o.motion[t[0]]) {
            if (inside(barycentric(c.prev[v], pa, pb, pd), 0.1f)) {
                if constexpr (Look) return !m_checkCrossed; // (not a crossing: let through)
                c.underWorn[v] = kUnderWornUpdates;
                return false;
            }
        }
        if (c.worn && !o.worn && (o.underWorn[t[0]] || o.underWorn[t[1]] || o.underWorn[t[2]])) return false;
    }
    // A triangle that turned over (crumpled in a heap) flips the sign of
    // every distance to it: that's not the vertex crossing it.
    const bool signFlip = sp * s < 0.0f && std::fabs(sp) > 1e-7f && glm::dot(nrm, o.triNPrev[tri]) > 0.0f;
    if (!signFlip && std::fabs(s) >= thick) return false; // the common case: nowhere near
    float side = 0.0f;
    bool crossed = false;
    if (signFlip) {
        // Where along the step it met the plane, and was it inside the triangle then?
        const float k = sp / (sp - s);
        const glm::vec3 bc = barycentric(glm::mix(c.prev[v], p, k), glm::mix(pa, a, k), glm::mix(pb, b, k), glm::mix(pd, d, k));
        if (inside(bc, 0.02f) && !tangledAt(c.undoneStreak[v])) {
            side = sp > 0.0f ? 1.0f : -1.0f;
            crossed = true;
        }
    }
    if (!crossed) {
        if (m_onlyCrossings || std::fabs(s) >= thick) return false;
        if (!inside(barycentric(p, a, b, d), 0.0f)) return false;
        const float ref = std::fabs(sp) > 1e-6f && !tangledAt(c.undoneStreak[v]) ? sp : s;
        side = ref >= 0.0f ? 1.0f : -1.0f;
    }
    const glm::vec3 bc = glm::clamp(barycentric(p, a, b, d), glm::vec3(0.0f), glm::vec3(1.0f));
    const float wp = c.invMass[v];
    const float wa = o.invMass[t[0]], wb = o.invMass[t[1]], wd = o.invMass[t[2]];
    const float wsum = wp + bc.x * bc.x * wa + bc.y * bc.y * wb + bc.z * bc.z * wd;
    if (wsum <= 0.0f) return false;
    // Position: back across, s -> side * thick. Only near (not through): a
    // band where it may rest, from kRestBand x thick up, that only stops it
    // coming closer; under it, out to the band. Pushed out to the full
    // thickness every pass, the solver pulled it back the next and two
    // layers lying on each other (an armpit) never came to rest.
    if constexpr (Look) return true;
    const float target = crossed ? thick : (std::fabs(s) >= kRestBand * thick ? std::fabs(s) : kRestBand * thick);
    const float lambda = (side * target - s) / wsum;
    c.movedIn[v] = o.movedIn[t[0]] = o.movedIn[t[1]] = o.movedIn[t[2]] = m_pass;
    const float moved = std::max(std::max(c.motion[v], o.motion[t[0]]), std::max(o.motion[t[1]], o.motion[t[2]]));
    for (float* r : { &c.reach[v], &o.reach[t[0]], &o.reach[t[1]], &o.reach[t[2]] }) *r = std::max(*r, moved);
    p += nrm * (wp * lambda);
    o.pos[t[0]] -= nrm * (wa * bc.x * lambda);
    o.pos[t[1]] -= nrm * (wb * bc.y * lambda);
    o.pos[t[2]] -= nrm * (wd * bc.z * lambda);
    // Velocity: no more approach along the normal.
    const glm::vec3 vt = o.vel[t[0]] * bc.x + o.vel[t[1]] * bc.y + o.vel[t[2]] * bc.z;
    const float vrel = glm::dot(c.vel[v] - vt, nrm);
    // How hard they were pressed together (as a speed x mass). Putting a
    // vertex back from the far side isn't pressing: counted as such, a cape
    // dragged through a curtain gripped it with all that and carried it off.
    float pushed = crossed ? 0.0f : std::fabs(lambda) / m_dt;
    if (vrel * side < 0.0f) {
        const float j = -vrel / wsum;
        c.vel[v] += nrm * (wp * j);
        o.vel[t[0]] -= nrm * (wa * bc.x * j);
        o.vel[t[1]] -= nrm * (wb * bc.y * j);
        o.vel[t[2]] -= nrm * (wd * bc.z * j);
        pushed += std::fabs(j);
    }
    // Friction (Coulomb): cloth on cloth grips as the two fabrics do, so a
    // throw stays on the blanket instead of sliding off it.
    const float mu = std::sqrt(c.fabric.friction * o.fabric.friction);
    const glm::vec3 vt2 = o.vel[t[0]] * bc.x + o.vel[t[1]] * bc.y + o.vel[t[2]] * bc.z;
    glm::vec3 slide = c.vel[v] - vt2;
    slide -= nrm * glm::dot(slide, nrm);
    const float slideLen = glm::length(slide);
    if (mu > 0.0f && slideLen > 1e-6f) {
        // The impulse that would stop the sliding, capped at mu x the normal one.
        const float j = std::min(slideLen / wsum, mu * pushed);
        const glm::vec3 dir = slide / slideLen;
        c.vel[v] -= dir * (wp * j);
        o.vel[t[0]] += dir * (wa * bc.x * j);
        o.vel[t[1]] += dir * (wb * bc.y * j);
        o.vel[t[2]] += dir * (wd * bc.z * j);
    }
    countUp(c.stats.selfContacts);
    if (crossed) {
        countUp(c.stats.crossingsUndone);
        c.undoneNow[v] = 1;
    }
    return crossed;
}

// Air on a strand: each segment a cylinder `hairWidth` wide, pushed by the
// air's velocity across it (drag along a hair is tiny). Implicit like
// air(): never more than the relative speed across the segment.
void ClothSystem::airOnStrands(Cloth& c, float dt) {
    if (c.fabric.airDrag <= 0.0f || c.strandVerts < 2) return;
    const glm::vec3 wind = m_wind * c.wind;
    const size_t n = c.pos.size();
    for (size_t b = 0; b + c.strandVerts <= n; b += c.strandVerts)
        for (size_t i = b + 1; i + 1 < b + c.strandVerts; ++i) {
            const glm::vec3 seg = c.pos[i + 1] - c.pos[i];
            const float len = glm::length(seg);
            if (len < 1e-7f) continue;
            const glm::vec3 t = seg / len;
            glm::vec3 rel = 0.5f * (c.vel[i] + c.vel[i + 1]) - wind;
            rel -= t * glm::dot(rel, t);
            const float speed = glm::length(rel);
            if (speed < 1e-6f) continue;
            // Force = 0.5 rho Cd (width x length) |v| v, Cd ~ 1.2 for a cylinder, half to each end.
            const float k = 0.5f * kAirDensity * 1.2f * c.fabric.airDrag * c.hairWidth * len * speed * dt * 0.5f;
            for (size_t v : { i, i + 1 }) {
                const float f = std::min(1.0f, k * c.invMass[v]);
                c.vel[v] -= rel * f;
            }
        }
}

// A head of hair as a whole: every guide vertex of its parts splatted into
// a grid of cells about a guide spacing wide (trilinear weights), then
// each free vertex pushed down the grid's density gradient (volume: where
// strands crowd, they spread, so hair keeps its body instead of lying flat
// as one sheet) and its velocity pulled towards the grid's (cohesion:
// strands rub, so neighbours move together). McAdams, Selle, Ward, Sifakis
// and Teran 2009 do the same on a grid of their own.
void ClothSystem::hairAsAWhole(const std::vector<uint32_t>& parts, float dt) {
    if (std::none_of(parts.begin(), parts.end(), [&](uint32_t id) {
            auto it = m_cloths.find(id);
            return it != m_cloths.end() && (it->second.hairVolume > 0.0f || it->second.hairCohesion > 0.0f);
        }))
        return;
    std::vector<std::pair<Cloth*, JPH::Body*>> live;
    const JPH::BodyLockInterfaceNoLock& locks = m_system.GetBodyLockInterfaceNoLock();
    float volume = 0.0f, cohesion = 0.0f, spacing = 0.0f;
    glm::vec3 lo(FLT_MAX), hi(-FLT_MAX);
    for (uint32_t id : parts) {
        auto it = m_cloths.find(id);
        if (it == m_cloths.end()) continue;
        Cloth& c = it->second;
        JPH::Body* body = locks.TryGetBody(c.body);
        if (!body || !body->IsActive() || c.hairMotion <= 0.0f) continue;
        volume = std::max(volume, c.hairVolume);
        cohesion = std::max(cohesion, c.hairCohesion);
        spacing = std::max(spacing, std::max(c.meanEdge, 2.0f * c.thickness));
        load(c, *body);
        for (const glm::vec3& p : c.pos) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        live.emplace_back(&c, body);
    }
    if (live.empty() || (volume <= 0.0f && cohesion <= 0.0f) || !(lo.x <= hi.x)) return;
    // Cells: about a segment wide, at most 48 a side (a strand flung wide gets bigger ones).
    const glm::vec3 ext = hi - lo;
    const float h = std::max(spacing, std::max(ext.x, std::max(ext.y, ext.z)) / 46.0f);
    const glm::ivec3 dim = glm::ivec3(ext / h) + 3;
    const size_t cells = size_t(dim.x) * size_t(dim.y) * size_t(dim.z);
    m_hairGrid.assign(cells * 4, 0.0f);
    const glm::vec3 origin = lo - h;
    auto corner = [&](const glm::vec3& p, glm::ivec3& c0, glm::vec3& f) {
        const glm::vec3 g = (p - origin) / h;
        c0 = glm::clamp(glm::ivec3(glm::floor(g)), glm::ivec3(0), dim - 2);
        f = glm::clamp(g - glm::vec3(c0), 0.0f, 1.0f);
    };
    auto at = [&](int x, int y, int z) { return (size_t(z) * size_t(dim.y) + size_t(y)) * size_t(dim.x) + size_t(x); };
    for (auto& [c, body] : live)
        for (size_t v = 0; v < c->pos.size(); ++v) {
            glm::ivec3 c0;
            glm::vec3 f;
            corner(c->pos[v], c0, f);
            for (int k = 0; k < 8; ++k) {
                const glm::ivec3 o((k & 1), (k >> 1) & 1, (k >> 2) & 1);
                const float w = (o.x ? f.x : 1.0f - f.x) * (o.y ? f.y : 1.0f - f.y) * (o.z ? f.z : 1.0f - f.z);
                float* cell = &m_hairGrid[at(c0.x + o.x, c0.y + o.y, c0.z + o.z) * 4];
                cell[0] += w;
                cell[1] += w * c->vel[v].x;
                cell[2] += w * c->vel[v].y;
                cell[3] += w * c->vel[v].z;
            }
        }
    // What counts as crowded: the mean density of the cells hair is in.
    double sum = 0.0;
    size_t used = 0;
    for (size_t i = 0; i < cells; ++i)
        if (m_hairGrid[i * 4] > 0.0f) {
            sum += static_cast<double>(m_hairGrid[i * 4]);
            ++used;
        }
    const float mean = used ? float(sum / double(used)) : 1.0f;
    for (auto& [c, body] : live) {
        for (size_t v = 0; v < c->pos.size(); ++v) {
            if (c->invMass[v] <= 0.0f) continue;
            glm::ivec3 c0;
            glm::vec3 f;
            corner(c->pos[v], c0, f);
            float rho = 0.0f;
            glm::vec3 grad(0.0f), gridVel(0.0f);
            for (int k = 0; k < 8; ++k) {
                const glm::ivec3 o((k & 1), (k >> 1) & 1, (k >> 2) & 1);
                const glm::vec3 wv(o.x ? f.x : 1.0f - f.x, o.y ? f.y : 1.0f - f.y, o.z ? f.z : 1.0f - f.z);
                const float* cell = &m_hairGrid[at(c0.x + o.x, c0.y + o.y, c0.z + o.z) * 4];
                const float w = wv.x * wv.y * wv.z;
                rho += w * cell[0];
                gridVel += w * glm::vec3(cell[1], cell[2], cell[3]);
                // d(weight)/dx etc: the sign of the corner, times the other two weights.
                grad += cell[0] * glm::vec3((o.x ? 1.0f : -1.0f) * wv.y * wv.z, (o.y ? 1.0f : -1.0f) * wv.x * wv.z, (o.z ? 1.0f : -1.0f) * wv.x * wv.y);
            }
            if (cohesion > 0.0f && rho > 1e-6f) c->vel[v] += (0.5f * cohesion) * (gridVel / rho - c->vel[v]);
            if (volume > 0.0f && rho > mean) {
                // Down the gradient, by up to 0.3 of a cell a step where it is crowded.
                const glm::vec3 push = -grad / std::max(rho, 1e-6f); // per cell
                const float pl = glm::length(push);
                if (pl > 1e-6f) {
                    const float crowd = std::min(1.0f, (rho - mean) / mean);
                    c->vel[v] += push / pl * (0.3f * volume * crowd * std::min(pl, 1.0f) * h / dt);
                }
            }
        }
        store(*c, *body);
    }
}

// Called from Jolt's worker threads while it steps: only reads m_cloths
// (which nothing changes during a step).
JPH::SoftBodyValidateResult ClothSystem::OnSoftBodyContactValidate(const JPH::Body& softBody, const JPH::Body&, JPH::SoftBodyContactSettings& settings) {
    auto it = m_cloths.find(uint32_t(softBody.GetUserData()));
    if (it != m_cloths.end()) settings.mInvMassScale1 = it->second.contactInvMassScale;
    return JPH::SoftBodyValidateResult::AcceptContact;
}

// Which vertices rest on a solid, and on which face (solidCorners()).
// Jolt forgets it at the end of the update. One soft body per call, so
// each cloth's arrays are written by one thread.
void ClothSystem::OnSoftBodyContactAdded(const JPH::Body& softBody, const JPH::SoftBodyManifold& manifold) {
    auto it = m_cloths.find(uint32_t(softBody.GetUserData()));
    if (it == m_cloths.end() || it->second.hair || it->second.level == ClothProtection::Off) return;
    Cloth& c = it->second;
    const auto& verts = manifold.GetVertices();
    c.solidNormal.resize(verts.size());
    const JPH::RMat44 com = softBody.GetCenterOfMassTransform();
    for (size_t i = 0; i < verts.size(); ++i)
        if (manifold.HasContact(verts[i])) {
            // (The contact normal points into the cloth's side; the face's out of the solid is the other way.)
            c.solidNormal[i] = toG(com.Multiply3x3(-manifold.GetContactNormal(verts[i])));
            const JPH::RVec3 at = com * manifold.GetLocalContactPoint(verts[i]);
            c.solidAt.resize(verts.size());
            c.solidAt[i] = glm::vec3(float(at.GetX()), float(at.GetY()), float(at.GetZ()));
            c.touchedSolid = true;
        }
}

// Before each collision step: air on the cloth that moves, and the
// protection pass for all but the first collision step of an update
// (that one had its pass at the end of the last update).
void ClothSystem::OnStep(const JPH::PhysicsStepListenerContext& ctx) {
    if (m_cloths.empty()) return;
    const auto t0 = std::chrono::steady_clock::now();
    m_dt = std::max(ctx.mDeltaTime, 1e-5f);
    // Jolt holds every body lock during a step listener: no locking here.
    const JPH::BodyLockInterfaceNoLock& locks = m_system.GetBodyLockInterfaceNoLock();
    skinBetween(locks);
    ++m_collisionStep;
    if (!m_protectedAfterStep) protectAll(locks);
    m_protectedAfterStep = false;
    {
        KHY_CLOTH_PART(air);
        for (auto& [id, c] : m_cloths) {
            if (c.fabric.airDrag <= 0.0f || (c.tris.empty() && !c.hair)) continue;
            JPH::Body* body = locks.TryGetBody(c.body);
            if (!body || !body->IsActive()) continue;
            load(c, *body);
            ++m_passes;
            if (c.hair)
                airOnStrands(c, ctx.mDeltaTime);
            else
                air(c, ctx.mDeltaTime);
            store(c, *body);
        }
    }
    {
        KHY_CLOTH_PART(hair);
        for (const auto& [hid, parts] : m_hairs) hairAsAWhole(parts, ctx.mDeltaTime);
    }
    m_stepMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// A skinned cloth (a cape) with sub-steps: Jolt moves the skinned
// positions from where they were to where setJoints() put them over one
// collision step's solver iterations. With sub-steps that is one iteration
// in the first of the update's collision steps: the whole update's move
// (5 cm for a runner) in a sixth of it, and the cape's pinned top and the
// vertices at their max distance were given six times the speed. The cape
// was flung (19 cm in a frame) each time the sub-steps came on (Kees's
// look check 2026-11-13: "The cape twitches often"). Each collision step
// is skinned its share of the way instead, as one step does it.
void ClothSystem::skinBetween(const JPH::BodyLockInterface& locks) {
    if (m_sub <= 1) return;
    const int k = m_collisionStep;
    if (k >= m_sub) return;
    for (auto& entry : m_cloths) {
        auto& c = entry.second;
        if (!c.skinned || !c.jointsMoved || c.jointsNow.empty() || c.jointsWere.size() != c.jointsNow.size()) continue;
        JPH::Body* body = locks.TryGetBody(c.body);
        if (!body || !body->IsActive()) continue;
        const JPH::RMat44 com = body->GetCenterOfMassTransform();
        const glm::mat4 toCom = glm::inverse(toG(com));
        std::vector<JPH::Mat44> rel(c.bindPose.size(), JPH::Mat44::sIdentity());
        auto skin = [&](float t) {
            for (size_t j = 0; j < rel.size(); ++j) {
                const size_t at = std::min(j, c.jointsNow.size() - 1);
                rel[j] = toJ(toCom * blendPose(c.jointsWere[at], c.jointsNow[at], t));
            }
            softOf(*body)->SkinVertices(com, rel.data(), uint32_t(rel.size()), false, m_skinTemp);
        };
        // (Each call starts from the last one's: the first from where they were.)
        if (k == 0) skin(0.0f);
        skin(float(k + 1) / float(m_sub));
    }
}

bool ClothSystem::anyAwake() const {
    const JPH::BodyInterface& bodies = m_system.GetBodyInterface();
    return std::any_of(m_cloths.begin(), m_cloths.end(), [&](const auto& c) { return bodies.IsActive(c.second.body); });
}

int ClothSystem::beginStep() {
    m_stepMs = 0.0;
    m_safeRounds = m_safeVerts = m_safeLeft = 0;
    m_collisionStep = 0;
    m_parts = {};
    m_passes = 0;
    m_undid = false;
    for (auto& [id, c] : m_cloths) {
        c.stats.selfContacts = 0;
        c.stats.solidCorners = 0;
        if (c.touchedSolid) std::fill(c.solidNormal.begin(), c.solidNormal.end(), glm::vec3(0.0f));
        c.touchedSolid = false;
        c.stats.crossingsUndone = 0;
        c.stats.untangled = 0;
        c.stats.failSafe = 0;
    }
    m_touched = false;
    // While crossings are being undone, all the sub-steps. Layers that
    // only lie on each other need fewer to stay apart (PF3: the bed takes
    // all six in three of every four updates it is awake; by this rule
    // about a fifth of those are at rest), so once all has been still for
    // kRestAfter updates (endStep), the rest count will do. Cloth falling,
    // landing or blown about is not still and keeps them all. Should a
    // crossing get through at the rest count, that ends it until the
    // cloth has slept or half a minute has passed. Only counts up to half
    // of them all: at 5 of 6 (and 4) nothing crosses at the rest count,
    // the layers are only pressed closer, and then go through each other
    // in the update the sub-steps stop (a second denim throw from a metre:
    // 2,200 edges through, none at 6 or at 3).
    int sub = 1;
    m_atRest = false;
    if (m_calm < m_calmNeeded) {
        sub = m_substeps;
        if (m_restSubsteps > 0 && m_restSubsteps * 2 <= m_substeps && !m_restFailed && m_still >= kRestAfter) {
            sub = m_restSubsteps;
            m_atRest = true;
        }
    }
    m_moved = 0.0f;
    m_thinnest = FLT_MAX;
    m_awake = false;
    if (sub != m_sub) {
            m_sub = sub;
        setIterations();
    }
    return m_sub;
}

void ClothSystem::setRestDrawn(bool on) {
    if (m_restDrawnFixed) return;
    m_restDrawn = on;
    if (!on)
        for (auto& [id, c] : m_cloths) c.drawRest.clear();
}

void ClothSystem::setSubsteps(int n) { m_substeps = std::clamp(n, 1, 16); } // the next update picks it up

void ClothSystem::setRestSubsteps(int n) {
    if (!m_restFixed) m_restSubsteps = std::clamp(n, 0, 16);
}

bool ClothSystem::tangledAt(uint8_t streak) const { return m_substeps == 1 && streak >= kTangledSteps; }

// Each soft body's solver iterations spread over the m_sub sub-steps.
void ClothSystem::setIterations() {
    const JPH::BodyLockInterfaceNoLock& locks = m_system.GetBodyLockInterfaceNoLock(); // between updates
    for (auto& [id, c] : m_cloths)
        if (JPH::Body* body = locks.TryGetBody(c.body)) softOf(*body)->SetNumIterations(uint32_t((c.iterations + m_sub - 1) / m_sub));
}

void ClothSystem::endStep() {
    // The pass runs after the step too, so what's drawn (and what the game
    // reads) is the cloth with every crossing the step made already undone.
    if (!m_cloths.empty()) {
        const auto t0 = std::chrono::steady_clock::now();
        m_between = true;
        const JPH::BodyLockInterfaceNoLock& locks = m_system.GetBodyLockInterfaceNoLock(); // between steps: nothing else touches the bodies
        // Settling: lifted for good, once, then asleep. Awake: lifted only
        // as drawn (lifted every update in the solver, it would creep off
        // the solid). A cloth to a thread.
        m_lifting.clear();
        for (auto& [id, c] : m_cloths) {
            JPH::Body* body = locks.TryGetBody(c.body);
            const bool awake = body && body->IsActive();
            clearDrawLift(c, awake, holdLift(c));
            if (c.level == ClothProtection::Off || !c.touchedSolid || c.tris.empty()) continue;
            if (awake) m_lifting.push_back({ &c, body });
        }
        m_passes += uint32_t(m_lifting.size());
        {
            KHY_CLOTH_PART(corners);
            parallel(uint32_t(m_lifting.size()), [&](uint32_t begin, uint32_t end, Worker&) {
                for (uint32_t i = begin; i < end; ++i) solidCorners(*m_lifting[i].first, *m_lifting[i].second, !m_lifting[i].first->liftForSleep);
            }, 1);
        }
        protectAll(locks);
        {
            KHY_CLOTH_PART(corners);
            restAsDrawn();
        }
        m_between = false;
        m_protectedAfterStep = true;
        // Once nothing touches anything (a sheet thrown up again, a cape
        // swinging free) there is nothing to press layers together: no
        // need to wait the half second out in sub-steps.
        // Layers that cross again as soon as the sub-steps stop (a shirt's
        // armpit, pinched between arm and side) were put back with a jolt
        // every half second, and the whole shirt shook from it: each time
        // that happens the sub-steps stay on twice as long, up to half a
        // minute, and back to kCalmUpdates once all has been quiet that long.
        if (m_undid && m_sub == 1 && !m_atRest && m_calm < m_calmNeeded + kRecrossWithin) m_calmNeeded = std::min(m_calmNeeded * 2u, kCalmMost);
        else if (m_calm >= m_calmNeeded + kCalmMost) m_calmNeeded = kCalmUpdates;
        // The rest sub-steps let a crossing through: these layers are
        // pressed together, not just lying on each other. All the
        // sub-steps from here on, until every cloth has slept (what wakes
        // them is something new) or kCalmMost updates have gone by.
        if (m_undid && m_atRest) {
            m_restFailed = true;
            m_restFailedFor = 0;
        } else if (m_restFailed && (!m_awake || ++m_restFailedFor >= kCalmMost)) {
            m_restFailed = false;
        }
        // Still: nothing undone, and nothing awake moved more between two
        // passes at the rest count than kRestMotion of the thinnest cloth.
        const bool still = !m_undid && (!m_awake || m_moved <= kRestMotion * m_thinnest * float(std::max(m_restSubsteps, 1)));
        m_still = still ? std::min(m_still + 1u, 1u << 20) : 0u;
        m_calm = m_undid ? 0u : !m_touched ? std::max(m_calm, m_calmNeeded) : std::min(m_calm + 1u, 1u << 20);
        m_stepMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    for (auto& [id, c] : m_cloths) c.jointsMoved = false;
    m_lastMs = m_stepMs;
    m_lastPasses = m_passes;
    m_parts.substeps = uint32_t(m_sub);
    m_lastParts = m_parts;
    if (m_timingEvery > 0) logTiming();
}

// KHY_CLOTH_TIMING=1 (or =N updates): every 60 (N) updates, each stage's
// mean and worst ms an update, and the worst update's own stages (PF3).
void ClothSystem::logTiming() {
    const ClothStepParts& p = m_parts;
    const double v[] = { p.air, p.hair, p.setup, p.broad, p.search, p.narrow, p.untangle, p.after, p.corners };
    double total = m_stepMs;
    for (size_t i = 0; i < std::size(v); ++i) {
        m_timingSum[i] += v[i];
        m_timingMax[i] = std::max(m_timingMax[i], v[i]);
    }
    m_timingSum[9] += total;
    m_timingSubsteps += p.substeps;
    m_timingPasses += m_passes;
    for (const auto& [id, cloth] : m_cloths) m_timingUndone += cloth.stats.crossingsUndone;
    if (m_atRest) ++m_timingAtRest;
    m_timingSearches += p.searches;
    m_timingGpuSearches += p.gpuSearches;
    m_timingSlowestSearch = std::max(m_timingSlowestSearch, p.slowestSearch);
    m_timingPairs += p.vtPairs;
    m_timingEdgePairs += p.eePairs;
    if (total > m_timingMax[9]) {
        m_timingMax[9] = total;
        m_timingWorst = p;
    }
    if (++m_timingCount < m_timingEvery) return;
    const double n = double(m_timingCount);
    static const char* const kNames[] = { "air", "hair", "setup", "broad", "search", "narrow", "untangle", "after", "corners" };
    std::string line;
    for (size_t i = 0; i < std::size(kNames); ++i)
        if (m_timingMax[i] >= 0.005) {
            char part[64];
            std::snprintf(part, sizeof part, " %s %.2f/%.2f", kNames[i], m_timingSum[i] / n, m_timingMax[i]);
            line += part;
        }
    const ClothStepParts& w = m_timingWorst;
    // (Nothing to say of updates with every cloth and hair asleep.)
    if (m_timingPasses > 0 || m_timingMax[1] >= 0.005)
        log::get("Cloth")->info("timing over {} updates (ms mean/max): pass {:.2f}/{:.2f};{}; sub-steps {:.1f} ({} updates at the rest count), crossings undone {}, searches {:.1f} ({:.1f} on the GPU, slowest {:.2f} ms; "
                                "averages GPU {:.2f} CPU {:.2f} ms), pairs {:.0f} vertex-triangle and {:.0f} edge-edge an update; "
                                "worst: setup {:.2f} broad {:.2f} search {:.2f} narrow {:.2f} ({} passes) untangle {:.2f} after {:.2f} corners {:.2f}, {} sub-steps",
                                m_timingCount, m_timingSum[9] / n, m_timingMax[9], line, double(m_timingSubsteps) / n, m_timingAtRest, m_timingUndone, double(m_timingSearches) / n,
                                double(m_timingGpuSearches) / n, m_timingSlowestSearch, m_gpuSearchMs, m_cpuSearchMs, double(m_timingPairs) / n,
                                double(m_timingEdgePairs) / n, w.setup, w.broad, w.search, w.narrow, w.narrowPasses, w.untangle, w.after, w.corners, w.substeps);
    m_timingSum = {};
    m_timingMax = {};
    m_timingWorst = {};
    m_timingCount = 0;
    m_timingSubsteps = m_timingSearches = m_timingGpuSearches = m_timingPasses = m_timingUndone = m_timingAtRest = 0;
    m_timingSlowestSearch = 0.0;
    m_timingPairs = m_timingEdgePairs = 0;
}

void ClothSystem::protectAll(const JPH::BodyLockInterface& locks) {
    KHY_CLOTH_PART_AS(setupTimer, setup);
    m_active.clear();
    // Hair on cloth (HairDesc::onCloth): a head's strands join the pass as
    // loose vertices (like a net's threads) where they come near a Full
    // cloth that is awake, so long hair lies on a cape or a collar instead
    // of through it. They have no triangles or edges of their own, so
    // strands still don't collide with each other.
    JPH::AABox fullBounds;
    bool anyFull = false;
    for (auto& [id, c] : m_cloths) {
        if (c.hair || c.level != ClothProtection::Full || c.tris.empty()) continue;
        // (Asleep too: hair that falls on a sheet at rest must still lie on it.)
        const JPH::Body* body = locks.TryGetBody(c.body);
        if (!body) continue;
        fullBounds.Encapsulate(body->GetWorldSpaceBounds());
        anyFull = true;
    }
    for (auto& [id, c] : m_cloths) {
        c.stepBody = nullptr;
        JPH::Body* body = locks.TryGetBody(c.body);
        if (!body) continue;
        if (c.hair) {
            // Asleep hair stays in as an obstacle: a sheet still settling (or
            // pulled) under hair that has come to rest would sag through it.
            if (!c.hairOnCloth || !anyFull || c.hairMotion <= 0.0f) continue;
            JPH::AABox b = body->GetWorldSpaceBounds();
            b.ExpandBy(JPH::Vec3::sReplicate(c.thickness + 0.05f));
            if (!b.Overlaps(fullBounds)) continue;
            if (c.vertPatch.size() != c.rest.size()) c.vertPatch.assign(c.rest.size(), UINT32_MAX);
        } else if (c.level != ClothProtection::Full) {
            continue;
        }
        load(c, *body);
        if (body->IsActive()) {
            c.stepBody = body;
        } else {
            // Asleep: still an obstacle for the others, but nothing of it moves.
            c.settleFrom.clear();
            std::fill(c.invMass.begin(), c.invMass.end(), 0.0f);
            std::fill(c.vel.begin(), c.vel.end(), glm::vec3(0.0f));
        }
        if (!c.prevValid || c.prev.size() != c.pos.size()) c.prev = c.pos;
        c.solved = c.pos;
        c.motion.resize(c.pos.size());
        for (size_t i = 0; i < c.pos.size(); ++i) c.motion[i] = glm::length(c.pos[i] - c.prev[i]);
        if (!c.hair) {
            // For endStep: is all of it still? The thinnest cloth in the
            // pass (asleep ones are in the way too), and how far the
            // fastest awake vertex goes in an update (hair lies on cloth
            // and pushes none of it through).
            m_thinnest = std::min(m_thinnest, c.thickness);
            if (c.stepBody) {
                m_awake = true;
                float most = 0.0f;
                for (size_t i = 0; i < c.pos.size(); ++i)
                    if (c.invMass[i] > 0.0f) most = std::max(most, c.motion[i]);
                m_moved = std::max(m_moved, most * float(m_sub));
            }
        }
        c.reach = c.motion;
        c.nearOther.assign(c.pos.size(), 0);
        c.undoneStreak.resize(c.pos.size(), 0);
        c.undoneNow.resize(c.pos.size(), 0);
        c.underWorn.resize(c.pos.size(), 0);
        if (m_between)
            for (uint8_t& u : c.underWorn) u = u > 0 ? uint8_t(u - 1) : uint8_t(0);
        m_active.push_back(&c);
    }
    if (m_active.empty()) return;
    // Nothing awake, nothing moves: no crossing can start.
    if (std::none_of(m_active.begin(), m_active.end(), [](const Cloth* c) { return c->stepBody != nullptr; })) return;
    m_passes += uint32_t(std::count_if(m_active.begin(), m_active.end(), [](const Cloth* c) { return c->stepBody != nullptr; }));
    m_focusNow = m_focus && !m_between && m_sub > 1;
    setupTimer.stop();
    protect();
    m_focusNow = false;
    m_untangledNow = false;
    if (m_between && m_untangle && ++m_untangleClock % kUntangleEvery == 0) {
        KHY_CLOTH_PART(untangle);
        untangle();
        m_untangledNow = true;
    }
    KHY_CLOTH_PART(after);
    for (Cloth* c : m_active) heatPatches(*c);
    std::vector<JPH::BodyID> sleep;
    bool clamped = false;
    for (Cloth* c : m_active) {
        if (c->stats.crossingsUndone > 0) m_undid = true;
        if (c->stats.selfContacts > 0) m_touched = true;
        for (size_t i = 0; i < c->pos.size(); ++i) {
            // (Counted once per update, however many sub-steps it has.)
            if (m_between) {
                c->undoneStreak[i] = c->undoneNow[i] ? uint8_t(std::min(255, c->undoneStreak[i] + 2)) : uint8_t(std::max(0, c->undoneStreak[i] - 1));
                c->undoneNow[i] = 0;
            }
            // However many contacts pile up on one vertex (a heap of cloth
            // on the floor), the pass moves it no further than the step
            // moved it or anything it touched, plus a little: enough to
            // undo any crossing, never enough to fight the solver and the
            // floor and feed energy into the heap.
            // And never more than a few thicknesses in one pass, however
            // fast things moved: a big jump stretches the fabric around it,
            // the solver springs back from that, and between layers pressed
            // together that can build up until the cloth flies apart.
            const float reach = std::min(c->reach[i] + 3.0f * c->thickness, kMostPerPass * (c->thickness + 0.1f * c->meanEdge));
            const glm::vec3 d = c->pos[i] - c->solved[i];
            const float l2 = glm::dot(d, d);
            if (l2 > reach * reach) {
                c->pos[i] = c->solved[i] + d * (reach / std::sqrt(l2));
                clamped = true;
            }
        }
    }
    // What the passes (and the clamp just above) left crossed, put back
    // where it was at the last pass: nothing goes through for good. (Not
    // needed when the passes ended with one that found nothing crossed,
    // and nothing moved since.)
    if (m_failSafe && m_protected && (!m_verified || clamped || m_untangledNow)) failSafe();
    for (Cloth* c : m_active) {
        if (m_between && c->stepBody && !c->hair) {
            if (!settle(*c)) {
                c->liftForSleep = false;
            } else if (!c->liftForSleep) {
                c->liftForSleep = true; // lifted off the solids' corners first (solidCorners()), then asleep
            } else {
                c->settleFrom.clear();
                c->windAsleep = m_wind;
                sleep.push_back(c->body);
                c->liftForSleep = false;
            }
        }
        if (c->stepBody && !c->hair && c->calm > 0.0f && m_between) {
            // (Hit or blown since the window began: let go now, not at its end.)
            double sum = 0.0;
            for (const glm::vec3& v : c->vel) sum += double(glm::length(v));
            if (sum > 2.0 * double(kCalmFrom) * double(c->vel.size())) {
                c->calm = 0.0f;
            } else {
                const float keep = 1.0f - kCalmDamping * c->calm;
                for (glm::vec3& v : c->vel) v *= keep;
            }
        }
        if (c->stepBody) store(*c, *c->stepBody);
        c->prev = c->pos;
        c->prevValid = true;
    }
    if (!sleep.empty()) m_system.GetBodyInterfaceNoLock().DeactivateBodies(sleep.data(), int(sleep.size())); // between updates
}

// Cloth already through cloth: an edge right through a triangle, both its
// ends further from it than the pass looks (it only sees what's within a
// thickness, or what crosses between two passes). A fold pressed through
// itself as it lands, a layer dragged through another: the pass would
// keep it so for good (a hole that's fought every step). Every few updates
// each such edge's shallower end, the one that poked through, goes back to
// the other end's side, a thickness clear; a few rounds undo a whole
// tangle from its rim inwards (after intersection contour minimisation,
// Volino and Magnenat-Thalmann 2006, done by the vertex).
void ClothSystem::untangle() {
    // Every triangle of every cloth in the pass (asleep too), in a hash of
    // cells two edges wide (Grid: a counting sort, no allocation once warm;
    // an unordered_map of vectors here cost ~7 ms every fourth update in a
    // heap, the cloth_tour hitches, PF3). Each bucket keeps its triangles
    // in order, and a cell's own are told from others sharing its bucket by
    // their boxes, so each edge meets the same triangles in the same order
    // as before, and the cloth comes out the same, bit for bit.
    std::vector<UntangleRef>& tris = m_untangleTris;
    tris.clear();
    float cell = 0.0f;
    for (Cloth* c : m_active) {
        if (c->hair || c->tris.empty()) continue;
        cell = std::max(cell, 2.0f * c->meanEdge);
        c->untangleBase = uint32_t(tris.size());
        for (uint32_t t = 0; t < uint32_t(c->tris.size() / 3); ++t) tris.push_back({ c, t });
        // (Asleep cloths too: an edge put back marks its triangle's corners
        // moved, whosever they are.)
        c->untangleStamp.resize(c->pos.size(), 0);
        if (c->vertTriStart.size() != c->pos.size() + 1) {
            // Each vertex's triangles (CSR), once: what an edge put back moves.
            c->vertTriStart.assign(c->pos.size() + 1, 0);
            for (uint32_t v : c->tris) ++c->vertTriStart[v + 1];
            for (size_t v = 0; v < c->pos.size(); ++v) c->vertTriStart[v + 1] += c->vertTriStart[v];
            c->vertTris.resize(c->tris.size());
            std::vector<uint32_t> fill(c->vertTriStart.begin(), c->vertTriStart.end() - 1);
            for (size_t k = 0; k < c->tris.size(); ++k) c->vertTris[fill[c->tris[k]]++] = uint32_t(k / 3);
        }
    }
    if (tris.empty() || cell <= 0.0f) return;
    const float inv = 1.0f / cell;
    m_untangleInv = inv;
    std::vector<CellBox>& boxes = m_untangleBoxes;
    boxes.resize(tris.size());
    for (uint32_t r = 0; r < uint32_t(tris.size()); ++r) {
        const Cloth& c = *tris[r].c;
        const uint32_t* t = &c.tris[size_t(tris[r].tri) * 3];
        untangleCells(inv, glm::min(c.pos[t[0]], glm::min(c.pos[t[1]], c.pos[t[2]])), glm::max(c.pos[t[0]], glm::max(c.pos[t[1]], c.pos[t[2]])), boxes[r]);
    }
    m_untangleGrid.build(boxes);
    // Each triangle's normal (as untangleEdge() works it out) and bounds, once.
    m_untangleShapes.resize(tris.size());
    parallel(uint32_t(tris.size()), [&](uint32_t begin, uint32_t end, Worker&) {
        for (uint32_t r = begin; r < end; ++r) {
            const Cloth& c = *tris[r].c;
            const uint32_t* t = &c.tris[size_t(tris[r].tri) * 3];
            const glm::vec3 &p0 = c.pos[t[0]], &p1 = c.pos[t[1]], &p2 = c.pos[t[2]];
            UntangleShape& sh = m_untangleShapes[r];
            glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
            const float len = glm::length(n);
            sh.flat = len >= 0.5e-12f; // (the real test's 1e-12, with room for rounding)
            // Nearly a line (the sine of its first corner under
            // kUntangleThin): the real test's barycentric arithmetic is
            // rounding noise there (seen up to a sine of 0.003), so the
            // look says maybe and leaves it to that test. (NaN: thin.)
            sh.thin = !(len * len >= kUntangleThin * kUntangleThin * glm::dot(p1 - p0, p1 - p0) * glm::dot(p2 - p0, p2 - p0));
            sh.n = sh.flat ? n / len : glm::vec3(0.0f);
            sh.lo = glm::min(p0, glm::min(p1, p2));
            sh.hi = glm::max(p0, glm::max(p1, p2));
        }
    }, 1024);

    // Every edge of every awake cloth, in order.
    m_untangleEdges.clear();
    for (Cloth* cp : m_active) {
        if (cp->hair || cp->tris.empty() || !cp->stepBody) continue;
        for (uint32_t e = 0; e + 1 < uint32_t(cp->edges.size()); e += 2) m_untangleEdges.push_back({ cp, e });
    }
    // As one edge after another, bit for bit (PF3), but on every thread:
    // first which edges are through a triangle, against the cloth as it is
    // now (few are); then, in order here, those are put back, and so is any
    // edge that what an earlier one moved could have changed: one of its
    // ends moved, or it reaches a cell of a triangle that moved. Every
    // other edge would see just what it saw on its thread: nothing to do.
    // (KHY_CLOTH_UNTANGLE_LOOK=0: no look, every edge is put to the real
    // test as it always was. The two must give the same cloth.)
    m_untangleFound.assign(m_untangleEdges.size(), 1);
    if (m_untangleLook)
        parallel(uint32_t(m_untangleEdges.size()), [&](uint32_t begin, uint32_t end, Worker&) {
            for (uint32_t i = begin; i < end; ++i) m_untangleFound[i] = untangleEdge(*m_untangleEdges[i].c, m_untangleEdges[i].e, false, nullptr) ? 1 : 0;
        }, 256);
    const uint32_t stamp = ++m_untangleStampNow;
    m_untangleDirty.clear();
    for (uint32_t i = 0; i < uint32_t(m_untangleEdges.size()); ++i) {
        Cloth& c = *m_untangleEdges[i].c;
        const uint32_t e = m_untangleEdges[i].e;
        bool again = m_untangleFound[i] != 0 || c.untangleStamp[c.edges[e]] == stamp || c.untangleStamp[c.edges[e + 1]] == stamp;
        if (!again && m_untangleDirty.size() > kUntangleDirtyMost) {
            again = true; // (a heap of fixes: the real test is cheaper than the list, and decides the same)
        } else if (!again && !m_untangleDirty.empty()) {
            CellBox eb;
            untangleCells(inv, glm::min(c.pos[c.edges[e]], c.pos[c.edges[e + 1]]), glm::max(c.pos[c.edges[e]], c.pos[c.edges[e + 1]]), eb);
            for (const CellBox& d : m_untangleDirty)
                if (eb.valid() && !glm::any(glm::lessThan(eb.hi, d.lo)) && !glm::any(glm::lessThan(d.hi, eb.lo))) {
                    again = true;
                    break;
                }
        }
        if (!again) continue;
        UntangleMoved moved{};
        if (!untangleEdge(c, e, true, &moved)) continue;
        // What it moved: those vertices, and the cells of every triangle they are corners of.
        CellBox dirty;
        auto mark = [&](Cloth& owner, uint32_t v) {
            owner.untangleStamp[v] = stamp;
            for (uint32_t k = owner.vertTriStart[v]; k < owner.vertTriStart[v + 1]; ++k) {
                const CellBox& tb = boxes[owner.untangleBase + owner.vertTris[k]];
                if (!tb.valid()) continue;
                if (!dirty.valid()) {
                    dirty = tb;
                } else {
                    dirty.lo = glm::min(dirty.lo, tb.lo);
                    dirty.hi = glm::max(dirty.hi, tb.hi);
                }
            }
        };
        mark(*moved.c, moved.v);
        for (uint32_t q : { moved.t0, moved.t1, moved.t2 }) mark(*moved.o, q);
        if (dirty.valid()) m_untangleDirty.push_back(dirty);
    }
}

// (As cellBox(), without its cap: cells floor(position / cell) from the box's corners.)
void ClothSystem::untangleCells(float inv, const glm::vec3& lo, const glm::vec3& hi, CellBox& box) {
    const glm::vec3 a = glm::floor(lo * inv), b = glm::floor(hi * inv);
    if (!std::isfinite(a.x + a.y + a.z + b.x + b.y + b.z) || glm::any(glm::greaterThan(glm::abs(a), glm::vec3(1.0e6f))) ||
        glm::any(glm::greaterThan(glm::abs(b), glm::vec3(1.0e6f)))) {
        box = CellBox{};
        return;
    }
    box.lo = glm::ivec3(a);
    box.hi = glm::ivec3(b);
}

// untangle()'s test of edge e (its first vertex's index in c.edges)
// against the triangles in its cells. apply: the test and the fix as they
// have always been, one triangle after another until the edge is found
// through one; true if it was put back, its moved vertices in *moved.
// apply false (on a thread, nothing moving): only whether it could be
// through one. That look is cheaper (each triangle's normal and bounds
// from m_untangleShapes, the cheapest tests first) and errs on the side of
// yes, with room for rounding, so it never misses an edge the real test
// would put back; the real test then decides.
bool ClothSystem::untangleEdge(Cloth& c, uint32_t e, bool apply, UntangleMoved* moved) {
    // Whether a corner of triangle t is a neighbour of vertex v.
    auto joined = [](const Cloth& cl, uint32_t v, const uint32_t* t) {
        if (size_t(v) + 1 >= cl.ringStart.size()) return false;
        for (uint32_t k = cl.ringStart[v]; k < cl.ringStart[v + 1]; ++k)
            if (cl.ring[k] == t[0] || cl.ring[k] == t[1] || cl.ring[k] == t[2]) return true;
        return false;
    };
    const std::vector<UntangleRef>& tris = m_untangleTris;
    const std::vector<CellBox>& boxes = m_untangleBoxes;
    const uint32_t a = c.edges[e], b = c.edges[e + 1];
    CellBox eb;
    untangleCells(m_untangleInv, glm::min(c.pos[a], c.pos[b]), glm::max(c.pos[a], c.pos[b]), eb);
    if (!eb.valid()) return false;
    const glm::vec3 edgeLo = glm::min(c.pos[a], c.pos[b]) - kUntangleSlack, edgeHi = glm::max(c.pos[a], c.pos[b]) + kUntangleSlack;
    for (int x = eb.lo.x; x <= eb.hi.x; ++x)
        for (int y = eb.lo.y; y <= eb.hi.y; ++y)
            for (int z = eb.lo.z; z <= eb.hi.z; ++z) {
                const uint32_t h = hashCell(x, y, z) & m_untangleGrid.mask;
                uint32_t seen = UINT32_MAX;
                for (uint32_t at = m_untangleGrid.start[h]; at < m_untangleGrid.start[h + 1]; ++at) {
                    const uint32_t r = m_untangleGrid.items[at];
                    // This cell's own (not another's sharing the bucket), once.
                    const CellBox& tb = boxes[r];
                    if (r == seen || x < tb.lo.x || x > tb.hi.x || y < tb.lo.y || y > tb.hi.y || z < tb.lo.z || z > tb.hi.z) continue;
                    seen = r;
                    Cloth& o = *tris[r].c;
                    const uint32_t* t = &o.tris[size_t(tris[r].tri) * 3];
                    const glm::vec3 &p0 = o.pos[t[0]], &p1 = o.pos[t[1]], &p2 = o.pos[t[2]];
                    if (!apply) {
                        const UntangleShape& shape = m_untangleShapes[r];
                        if (&o == &c && (t[0] == a || t[1] == a || t[2] == a || t[0] == b || t[1] == b || t[2] == b)) continue;
                        if (!shape.flat) continue;
                        if (!shape.thin) {
                            // Bounds a millimetre apart: they can't meet.
                            if (glm::any(glm::lessThan(shape.hi, edgeLo)) || glm::any(glm::lessThan(edgeHi, shape.lo))) continue;
                            // Both ends clear of its plane on one side, or the
                            // edge passing clear of the triangle: not through it.
                            // An end in the plane to within rounding: maybe.
                            const float da = glm::dot(c.pos[a] - p0, shape.n), db = glm::dot(c.pos[b] - p0, shape.n);
                            if (std::fabs(da) > kUntangleSlack * 0.1f && std::fabs(db) > kUntangleSlack * 0.1f) {
                                if ((da > 0.0f) == (db > 0.0f)) continue;
                                if (!inside(barycentric(glm::mix(c.pos[a], c.pos[b], da / (da - db)), p0, p1, p2), 0.01f)) continue;
                            }
                        }
                        // (The rest as below, none of it arithmetic that rounding could turn.)
                        if (&o == &c && m_skipCreases && (joined(c, a, t) || joined(c, b, t))) continue;
                        if (&o != &c && !c.hair && !o.hair && o.worn && !c.worn && (c.underWorn[a] || c.underWorn[b])) continue;
                        if (&o != &c && !c.hair && !o.hair && c.worn && !o.worn && (o.underWorn[t[0]] || o.underWorn[t[1]] || o.underWorn[t[2]])) continue;
                        return true;
                    }
                    if (&o == &c && (t[0] == a || t[1] == a || t[2] == a || t[0] == b || t[1] == b || t[2] == b)) continue;
                    // A triangle next to the edge (a corner of it joined to a or b): a
                    // sharp crease folding through itself, not a tangle. Pushed out, it
                    // folds back the next step, and the cloth never comes to rest (a
                    // shirt's armpit).
                    if (&o == &c && m_skipCreases && (joined(c, a, t) || joined(c, b, t))) continue;
                    if (&o != &c && !c.hair && !o.hair && o.worn && !c.worn && (c.underWorn[a] || c.underWorn[b])) continue;
                    if (&o != &c && !c.hair && !o.hair && c.worn && !o.worn && (o.underWorn[t[0]] || o.underWorn[t[1]] || o.underWorn[t[2]])) continue;
                    glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
                    const float len = glm::length(n);
                    if (len < 1e-12f) continue;
                    n /= len;
                    const float da = glm::dot(c.pos[a] - p0, n), db = glm::dot(c.pos[b] - p0, n);
                    if (da * db >= 0.0f) continue;
                    const float k = da / (da - db);
                    if (!inside(barycentric(glm::mix(c.pos[a], c.pos[b], k), p0, p1, p2), 0.0f)) continue;
                    // Through it. The shallower end poked through; back to its partner's side.
                    const bool aIn = std::fabs(da) < std::fabs(db);
                    const uint32_t v = aIn ? a : b;
                    const float dv = aIn ? da : db, side = aIn ? (db > 0.0f ? 1.0f : -1.0f) : (da > 0.0f ? 1.0f : -1.0f);
                    const float thick = std::max(c.thickness, o.thickness);
                    const float wv = c.invMass[v];
                    const float wt = (o.invMass[t[0]] + o.invMass[t[1]] + o.invMass[t[2]]) / 9.0f;
                    if (wv + wt <= 0.0f) continue;
                    const float need = side * thick - dv;
                    c.pos[v] += n * (need * wv / (wv + wt));
                    for (int q = 0; q < 3; ++q) o.pos[t[q]] -= n * (need * (o.invMass[t[q]] / 3.0f) / (wv + wt));
                    // No more motion back through.
                    const glm::vec3 vt = (o.vel[t[0]] + o.vel[t[1]] + o.vel[t[2]]) / 3.0f;
                    const float vn = glm::dot(c.vel[v] - vt, n);
                    if (vn * side < 0.0f) c.vel[v] -= n * vn;
                    ++c.stats.untangled;
                    if (moved) *moved = UntangleMoved{ &c, v, &o, t[0], t[1], t[2] };
                    return true; // this edge; the rest of it next time
                }
            }
    return false;
}

void ClothSystem::heatPatches(Cloth& c) {
    if (c.patchHeat.size() != c.patches) c.patchHeat.assign(c.patches, 0);
    for (uint8_t& h : c.patchHeat) h = h > 0 ? uint8_t(h - 1) : uint8_t(0);
    if (c.movedIn.size() != c.pos.size()) return;
    thread_local std::vector<uint8_t> moved;
    moved.assign(c.patches, 0);
    for (size_t v = 0; v < c.pos.size(); ++v)
        if (c.movedIn[v] && c.vertPatch[v] != UINT32_MAX) moved[c.vertPatch[v]] = 1;
    for (uint32_t p = 0; p < c.patches; ++p) {
        if (!moved[p]) continue;
        c.patchHeat[p] = kBusyPasses;
        // And the patches round it: a fold moves on.
        for (uint32_t k = c.patchNearStart[p]; k < c.patchNearStart[p + 1]; ++k) c.patchHeat[c.patchNear[k]] = kBusyPasses;
    }
}

// Jolt keeps each cloth vertex out of solids, not the triangles between
// them: a box's corner or edge (a pillow, a table) can poke up through a
// triangle whose three vertices all sit just outside it. Where a
// triangle's vertices rest on different faces (or some on nothing), the
// triangle itself, as thick as the cloth, is tested against the solids,
// and lifted off the deepest one. Once, as the cloth goes to sleep: the
// solver pulls it back taut over the edge every update, and lifted every
// update it loses its grip and creeps off the solid.
void ClothSystem::clearDrawLift(Cloth& c, bool awake, bool hold) {
    // Not off at once: a vertex on a table's edge is lifted one update and
    // not the next, and drawn so it flickers up and down a centimetre. It
    // rises at once (a solid must never show through) and sinks back
    // slowly. And not even slowly at first: lying still on a table, a
    // corner triangle is found needing its lift every 10 to 40 updates,
    // and sinking back in between it rose 13 mm at once, again and again:
    // the table cloth's edges bubbled up and slowly down (Kees's look check
    // 2026-11-13). Kept for kDrawLiftHold updates after it was last needed,
    // then it sinks. Asleep, it stays as it is (nothing moves).
    if (!awake && hold) return;
    if (c.drawLiftHold.size() != c.drawLift.size()) c.drawLiftHold.assign(c.drawLift.size(), 0);
    size_t keep = 0;
    for (const uint32_t v : c.drawLifted) {
        if (c.drawLiftHold[v] > 0) {
            --c.drawLiftHold[v];
            c.drawLifted[keep++] = v;
            continue;
        }
        c.drawLift[v] *= kDrawLiftKeep;
        if (c.drawLift[v].LengthSq() < 1e-8f) c.drawLift[v] = JPH::Vec3::sZero();
        else c.drawLifted[keep++] = v;
    }
    c.drawLifted.resize(keep);
}

void ClothSystem::solidCorners(Cloth& c, JPH::Body& body, bool drawOnly) {
    JPH::SoftBodyMotionProperties* mp = softOf(body);
    auto& verts = mp->GetVertices();
    if (!c.touchedSolid || c.tris.empty() || verts.size() != c.solidNormal.size()) return;
    // Triangles straddling a solid's edge or corner: some vertices resting on
    // it and some not, or resting on faces that point different ways.
    c.cornerTris.clear();
    for (size_t t = 0; t + 2 < c.tris.size(); t += 3) {
        const glm::vec3 n[3] = { c.solidNormal[c.tris[t]], c.solidNormal[c.tris[t + 1]], c.solidNormal[c.tris[t + 2]] };
        const int touching = int(n[0] != glm::vec3(0.0f)) + int(n[1] != glm::vec3(0.0f)) + int(n[2] != glm::vec3(0.0f));
        if (touching == 0) continue;
        bool corner = touching < 3;
        for (int k = 0; k < 3 && !corner; ++k) corner = glm::dot(n[k], n[(k + 1) % 3]) < kFlatContact;
        if (corner) c.cornerTris.push_back(uint32_t(t));
    }
    if (c.cornerTris.empty()) return;
    c.cornerLift.resize(verts.size(), JPH::Vec3::sZero());
    // Every solid near the cloth, in the cloth's own space as Jolt does it.
    const JPH::RMat44 com = body.GetCenterOfMassTransform();
    const JPH::RMat44 inv = com.InversedRotationTranslation();
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> near;
    m_system.GetBroadPhaseQuery().CollideAABox(body.GetWorldSpaceBounds(), near, m_system.GetDefaultBroadPhaseLayerFilter(m_layer),
                                               m_system.GetDefaultLayerFilter(m_layer));
    const JPH::BodyLockInterface& locks = m_system.GetBodyLockInterfaceNoLock();
    // Their middle and edges' midpoints go to the same exact test Jolt gives
    // each vertex (a query ball would miss: a box's queries round its edges
    // off). As drawn, twice: a lift along one face can leave the edge
    // through the triangle next to it.
    constexpr size_t perTri = 4;
    const float slack = (1.0f - kCornerSlop) * c.thickness; // a probe closer to a solid than this is in too far
    // (As drawn it may go further: nothing springs back from it.)
    const float most = drawOnly ? std::max(kCornerLift * c.thickness, kDrawLiftMost) : kCornerLift * c.thickness;
    for (int pass = 0; pass < (drawOnly ? 2 : 1); ++pass) {
        if (pass > 0) c.cornerBase = c.cornerLift; // where this pass's probes were
        c.cornerProbes.clear();
        for (const uint32_t t : c.cornerTris) {
            const uint32_t i0 = c.tris[t], i1 = c.tris[t + 1], i2 = c.tris[t + 2];
            const JPH::Vec3 a = verts[i0].mPosition + c.cornerLift[i0], b = verts[i1].mPosition + c.cornerLift[i1],
                            d = verts[i2].mPosition + c.cornerLift[i2];
            c.cornerProbes.push_back((a + b + d) / 3.0f);
            c.cornerProbes.push_back((a + b) * 0.5f);
            c.cornerProbes.push_back((b + d) * 0.5f);
            c.cornerProbes.push_back((d + a) * 0.5f);
        }
        const size_t probes = c.cornerProbes.size();
        c.cornerDeep.assign(probes, -slack);
        c.cornerPlane.resize(probes);
        c.cornerHit.assign(probes, -1);
        const float one = 1.0f;
        const JPH::CollideSoftBodyVertexIterator probe(JPH::StridedPtr<const JPH::Vec3>(c.cornerProbes.data()), JPH::StridedPtr<const float>(&one, 0),
                                                       JPH::StridedPtr<JPH::Plane>(c.cornerPlane.data()), JPH::StridedPtr<float>(c.cornerDeep.data()),
                                                       JPH::StridedPtr<int>(c.cornerHit.data()));
        for (const JPH::BodyID id : near.mHits) {
            if (id == body.GetID()) continue;
            JPH::BodyLockRead lock(locks, id);
            if (!lock.Succeeded()) continue;
            const JPH::Body& solid = lock.GetBody();
            if (solid.IsSoftBody() || solid.IsSensor()) continue;
            solid.GetShape()->CollideSoftBodyVertices((inv * solid.GetCenterOfMassTransform()).ToMat44(), JPH::Vec3::sOne(), probe,
                                                      uint32_t(probes), 0);
        }
        for (size_t k = 0; k < c.cornerTris.size(); ++k) {
            float deepest = -slack;
            size_t at = probes;
            for (size_t q = k * perTri; q < k * perTri + perTri; ++q)
                if (c.cornerHit[q] >= 0 && c.cornerDeep[q] > deepest) {
                    deepest = c.cornerDeep[q];
                    at = q;
                }
            if (at == probes) continue;
            // Up off the solid until the probe is a thickness clear, like a
            // vertex (the pass after it keeps the cloth over it out of the way).
            const JPH::Vec3 out = c.cornerPlane[at].GetNormal();
            // Each vertex once, however many of its triangles are lifted: as
            // far along each one's way out as that one needs.
            const uint32_t t = c.cornerTris[k];
            for (uint32_t j = 0; j < 3; ++j) {
                const uint32_t v = c.tris[t + j];
                if (verts[v].mInvMass <= 0.0f) continue;
                JPH::Vec3& up = c.cornerLift[v];
                if (up.IsNearZero()) c.cornerLifted.push_back(v);
                // (A second pass: on top of what the first gave it.)
                const float base = pass > 0 ? std::max(0.0f, c.cornerBase[v].Dot(out)) : 0.0f;
                const float lift = std::min(deepest + c.thickness + base, most);
                up += out * std::max(0.0f, lift - up.Dot(out));
            }
            if (pass == 0) ++c.stats.solidCorners;
        }
    }
    // A box's corner is a point, and its edge a line: either pokes through
    // a triangle between all the probes. As drawn, a box's edge passing
    // under a triangle and through it (on the side away from the box, within
    // a few thicknesses of its plane) lifts the triangle a thickness clear.
    if (drawOnly) {
        c.cornerBase = c.cornerLift; // where the corners are compared with
        for (const JPH::BodyID id : near.mHits) {
            if (id == body.GetID()) continue;
            JPH::BodyLockRead lock(locks, id);
            if (!lock.Succeeded()) continue;
            const JPH::Body& solid = lock.GetBody();
            if (solid.IsSoftBody() || solid.IsSensor() || solid.GetShape()->GetSubType() != JPH::EShapeSubType::Box) continue;
            const JPH::Mat44 toCloth = (inv * solid.GetCenterOfMassTransform()).ToMat44();
            const JPH::Vec3 half = static_cast<const JPH::BoxShape*>(solid.GetShape())->GetHalfExtent();
            const JPH::Vec3 centre = toCloth.GetTranslation();
            const JPH::Mat44 toBox = toCloth.InversedRotationTranslation();
            // Its 12 edges (their ends are its corners), in the cloth's space.
            JPH::Vec3 corner[8];
            for (int k = 0; k < 8; ++k)
                corner[k] = toCloth * JPH::Vec3(k & 1 ? half.GetX() : -half.GetX(), k & 2 ? half.GetY() : -half.GetY(), k & 4 ? half.GetZ() : -half.GetZ());
            std::pair<JPH::Vec3, JPH::Vec3> edges[12];
            int ne = 0;
            for (int k = 0; k < 8; ++k)
                for (int axis = 0; axis < 3; ++axis)
                    if (!(k & (1 << axis))) edges[ne++] = { corner[k], corner[k | (1 << axis)] };
            const float reach = most + 2.0f * c.meanEdge; // a triangle further from the box than this can't have it through
            for (const uint32_t t : c.cornerTris) {
                const uint32_t i0 = c.tris[t], i1 = c.tris[t + 1], i2 = c.tris[t + 2];
                const JPH::Vec3 a = verts[i0].mPosition + c.cornerLift[i0], b = verts[i1].mPosition + c.cornerLift[i1],
                                d = verts[i2].mPosition + c.cornerLift[i2];
                const JPH::Vec3 out = (toBox * ((a + b + d) / 3.0f)).Abs() - half;
                if (out.ReduceMax() > reach) continue;
                JPH::Vec3 n = (b - a).Cross(d - a);
                const float len = n.Length();
                if (len < 1e-12f) continue;
                n /= len;
                if (n.Dot((a + b + d) / 3.0f - centre) < 0.0f) n = -n; // away from the box
                // Each edge clipped to the prism over the triangle; along
                // what's left, how far it is through the triangle (that's
                // linear: the most is at one end).
                const JPH::Vec3 side[3] = { n.Cross(b - a), n.Cross(d - b), n.Cross(a - d) };
                const JPH::Vec3 from[3] = { a, b, d };
                const float sign = side[0].Dot(d - a) >= 0.0f ? 1.0f : -1.0f; // inwards
                float need = 0.0f;
                for (int e = 0; e < ne; ++e) {
                    const JPH::Vec3 p0 = edges[e].first, p1 = edges[e].second;
                    float t0 = 0.0f, t1 = 1.0f;
                    for (int k = 0; k < 3 && t0 <= t1; ++k) {
                        const float f0 = sign * side[k].Dot(p0 - from[k]), f1 = sign * side[k].Dot(p1 - from[k]);
                        if (f0 < 0.0f && f1 < 0.0f) {
                            t1 = -1.0f;
                        } else if (f0 < 0.0f) {
                            t0 = std::max(t0, f0 / (f0 - f1));
                        } else if (f1 < 0.0f) {
                            t1 = std::min(t1, f0 / (f0 - f1));
                        }
                    }
                    if (t0 > t1) continue;
                    const float above = std::max(n.Dot(p0 + (p1 - p0) * t0 - a), n.Dot(p0 + (p1 - p0) * t1 - a)); // > 0: through it
                    if (above <= -c.thickness || above > most) continue;
                    need = std::max(need, above + c.thickness);
                }
                if (need <= 0.0f) continue;
                need = std::min(need, most);
                for (const uint32_t v : { i0, i1, i2 }) {
                    if (verts[v].mInvMass <= 0.0f) continue;
                    JPH::Vec3& up = c.cornerLift[v];
                    if (up.IsNearZero()) c.cornerLifted.push_back(v);
                    up += n * std::max(0.0f, c.cornerBase[v].Dot(n) + need - up.Dot(n)); // each vertex once, as above
                }
            }
        }
    }
    if (drawOnly) {
        const bool hold = holdLift(c);
        c.drawLift.resize(verts.size(), JPH::Vec3::sZero());
        c.drawLiftHold.resize(verts.size(), 0);
        for (const uint32_t v : c.cornerLifted) {
            // The more of now and what's left of before (clearDrawLift()).
            JPH::Vec3& shown = c.drawLift[v];
            if (shown.IsNearZero()) c.drawLifted.push_back(v);
            // (Along the way it needs now at least as far as it needs: a
            // lift kept from before may point another way.)
            const float need = c.cornerLift[v].Length();
            if (!hold) {
                if (c.cornerLift[v].LengthSq() > shown.LengthSq()) shown = c.cornerLift[v];
            } else if (need > 0.0f) {
                const JPH::Vec3 out = c.cornerLift[v] / need;
                shown += out * std::max(0.0f, need - shown.Dot(out));
            }
            c.drawLiftHold[v] = hold ? kDrawLiftHold : 0;
            c.cornerLift[v] = JPH::Vec3::sZero();
        }
        c.cornerLifted.clear();
        return;
    }
    for (const uint32_t v : c.cornerLifted) {
        JPH::SoftBodyVertex& x = verts[v];
        const JPH::Vec3 up = c.cornerLift[v];
        x.mPosition += up;
        const JPH::Vec3 out = up.Normalized();
        // Lifted for good as it goes to sleep: drawn where it was (the
        // drawn lift already kept it off the solid). Drawn lifted again
        // on top, a table cloth's edge jumped up 1 to 2 cm as it fell
        // asleep, and then sank back for a second.
        if (holdLift(c)) {
            c.drawLift.resize(verts.size(), JPH::Vec3::sZero());
            if (c.drawLift[v].IsNearZero()) c.drawLifted.push_back(v);
            c.drawLift[v] -= up;
        }
        const float into = x.mVelocity.Dot(out);
        if (into < 0.0f) x.mVelocity -= out * into;
        c.cornerLift[v] = JPH::Vec3::sZero();
    }
    c.cornerLifted.clear();
}

// As drawn, each awake cloth laid onto what it rests on. A vertex is a
// ball of the cloth's thickness: it rests that far off a solid, and a
// layer rests the thicker one's thickness off another (a silk sheet 16 mm
// over a wool blanket), so that what's simulated keeps clear. But a cloth
// is drawn as a sheet with no thickness, and the gap shows as daylight
// between the layers (Kees's look check 2026-11-13: "you can see
// physical space between them"). Drawn, each vertex resting on something
// (a solid, or a triangle under it) is moved down to kRestShown over it,
// plus however far that is moved down itself, so a stack lies on itself
// all the way down. Vertices resting on nothing take a fading share of
// their neighbours' (an edge hanging over the side follows the top in a
// smooth bend, not a step), and a vertex under a triangle keeps the
// triangle kRestShown above it as drawn. Only what's drawn changes: the
// simulation, and every gap it keeps, stays as it was. TRIAL, off by
// default (Settings::clothRestDrawn): where layers fold over each other
// the drawn ones still cross (a bed: 522 edges), which a vertex-triangle
// rule alone can't see. The cloth round near the end of the plan takes it
// further (docs/CLOTH.md).
void ClothSystem::restAsDrawn() {
    const size_t na = m_active.size();
    if (na == 0 || !m_restDrawn) return;
    // Per vertex: what it rests on. dist < 0: kept as simulated (lifted off
    // a solid's corner as drawn); FLT_MAX: nothing; pair < 0: a solid.
    struct Rest {
        float dist = FLT_MAX;
        int32_t pair = -1;
        glm::vec3 n{ 0.0f };
    };
    thread_local std::vector<std::vector<Rest>> rests;
    thread_local std::vector<std::vector<glm::vec3>> target;
    thread_local std::vector<uint32_t> under;
    rests.resize(na);
    target.resize(na);
    bool any = false;
    for (size_t ci = 0; ci < na; ++ci) {
        Cloth& c = *m_active[ci];
        rests[ci].clear();
        target[ci].clear();
        if (!c.stepBody || c.hair || c.tris.empty()) continue;
        any = true;
        const size_t n = c.pos.size();
        rests[ci].assign(n, Rest{});
        target[ci].assign(n, glm::vec3(0.0f));
        if (c.drawRest.size() != n) c.drawRest.assign(n, glm::vec3(0.0f));
        const bool lifted = c.drawLift.size() == n;
        for (size_t v = 0; v < n; ++v)
            if (c.invMass[v] <= 0.0f || (lifted && !c.drawLift[v].IsNearZero())) rests[ci][v].dist = -1.0f;
        if (!c.touchedSolid || c.solidAt.size() != n || c.solidNormal.size() != n) continue;
        for (size_t v = 0; v < n; ++v) {
            const glm::vec3& nrm = c.solidNormal[v];
            if (rests[ci][v].dist < 0.0f || nrm.y < kRestUp) continue; // (lying on it, not against its side)
            const float d = glm::dot(c.pos[v] - c.solidAt[v], nrm);
            if (d > 0.0f && d < kRestReach * c.thickness) rests[ci][v] = { d, -1, nrm };
        }
    }
    if (!any) return;
    // On cloth: the nearest triangle under it (the pass's pairs).
    under.clear();
    auto corners = [&](const VtPair& pr, glm::vec3& a, glm::vec3& b, glm::vec3& d) -> const uint32_t* {
        const Cloth& o = *m_active[m_triCloth[pr.tri]];
        const uint32_t* t = &o.tris[size_t(pr.tri - o.triBase) * 3];
        a = o.pos[t[0]];
        b = o.pos[t[1]];
        d = o.pos[t[2]];
        return t;
    };
    for (uint32_t i = 0; i < m_vtPairs.size(); ++i) {
        const VtPair& pr = m_vtPairs[i];
        const uint32_t oi = m_triCloth[pr.tri];
        if (rests[pr.cloth].empty() && rests[oi].empty()) continue;
        const Cloth& c = *m_active[pr.cloth];
        const Cloth& o = *m_active[oi];
        if (c.hair || o.hair) continue;
        glm::vec3 a, b, d;
        corners(pr, a, b, d);
        glm::vec3 nrm = glm::cross(b - a, d - a);
        const float len = glm::length(nrm);
        if (len < 1e-12f) continue;
        nrm /= len;
        const glm::vec3& p = c.pos[pr.vertex];
        float s = glm::dot(p - a, nrm);
        if (s < 0.0f) {
            s = -s;
            nrm = -nrm; // from the triangle to the vertex
        }
        if (s > kRestReach * std::max(c.thickness, o.thickness) || !inside(barycentric(p, a, b, d), 0.0f)) continue;
        if (nrm.y >= kRestUp) {
            if (rests[pr.cloth].empty()) continue;
            Rest& r = rests[pr.cloth][pr.vertex];
            if (r.dist >= 0.0f && s < r.dist) r = { s, int32_t(i), nrm };
        } else if (nrm.y <= -kRestUp) {
            under.push_back(i);
        }
    }
    auto shown = [&](size_t ci, uint32_t v) {
        if (!target[ci].empty()) return target[ci][v];
        const Cloth& o = *m_active[ci];
        return o.drawRest.size() == o.pos.size() ? o.drawRest[v] : glm::vec3(0.0f);
    };
    // Down to kRestShown over it, and down with it (three times: a stack
    // of three layers on a mattress is laid all the way down).
    for (int sweep = 0; sweep < 3; ++sweep)
        for (size_t ci = 0; ci < na; ++ci)
            for (size_t v = 0; v < target[ci].size(); ++v) {
                const Rest& r = rests[ci][v];
                if (r.dist < 0.0f || r.dist == FLT_MAX) continue;
                glm::vec3 below(0.0f);
                if (r.pair >= 0) {
                    const VtPair& pr = m_vtPairs[size_t(r.pair)];
                    glm::vec3 a, b, d;
                    const uint32_t* t = corners(pr, a, b, d);
                    glm::vec3 bc = glm::clamp(barycentric(m_active[ci]->pos[v], a, b, d), glm::vec3(0.0f), glm::vec3(1.0f));
                    bc /= std::max(bc.x + bc.y + bc.z, 1e-6f);
                    const size_t oi = m_triCloth[pr.tri];
                    below = bc.x * shown(oi, t[0]) + bc.y * shown(oi, t[1]) + bc.z * shown(oi, t[2]);
                }
                target[ci][v] = below - r.n * std::max(0.0f, r.dist - kRestShown);
            }
    // Resting on nothing: a fading share of its neighbours'.
    for (int sweep = 0; sweep < 3; ++sweep)
        for (size_t ci = 0; ci < na; ++ci) {
            const Cloth& c = *m_active[ci];
            if (c.ringStart.size() != target[ci].size() + 1) continue;
            for (size_t v = 0; v < target[ci].size(); ++v) {
                if (rests[ci][v].dist != FLT_MAX) continue;
                glm::vec3 sum(0.0f);
                const uint32_t from = c.ringStart[v], to = c.ringStart[v + 1];
                for (uint32_t k = from; k < to; ++k) sum += target[ci][c.ring[k]];
                target[ci][v] = to > from ? sum * (kRestFade / float(to - from)) : glm::vec3(0.0f);
            }
        }
    // Never down through what's under it: a vertex under a triangle keeps
    // it kRestShown above, as drawn (the triangle laid down less).
    for (const uint32_t i : under) {
        const VtPair& pr = m_vtPairs[i];
        const size_t oi = m_triCloth[pr.tri];
        if (target[oi].empty()) continue;
        glm::vec3 a, b, d;
        const uint32_t* t = corners(pr, a, b, d);
        const glm::vec3& p = m_active[pr.cloth]->pos[pr.vertex];
        glm::vec3 up = glm::normalize(glm::cross(b - a, d - a));
        float s = glm::dot(a - p, up);
        if (s < 0.0f) {
            s = -s;
            up = -up; // from the vertex up to the triangle
        }
        glm::vec3 bc = glm::clamp(barycentric(p, a, b, d), glm::vec3(0.0f), glm::vec3(1.0f));
        bc /= std::max(bc.x + bc.y + bc.z, 1e-6f);
        const glm::vec3 over = bc.x * target[oi][t[0]] + bc.y * target[oi][t[1]] + bc.z * target[oi][t[2]];
        const float gap = s + glm::dot(over - shown(pr.cloth, pr.vertex), up);
        if (gap >= kRestShown) continue;
        for (int k = 0; k < 3; ++k) target[oi][t[k]] += up * (kRestShown - gap);
    }
    // Deeper a little at a time (no visible drop as it lands); shallower at
    // once (it never shows through what's under it).
    for (size_t ci = 0; ci < na; ++ci) {
        Cloth& c = *m_active[ci];
        for (size_t v = 0; v < target[ci].size(); ++v) {
            glm::vec3& now = c.drawRest[v];
            const glm::vec3& to = target[ci][v];
            if (glm::dot(to, to) < glm::dot(now, now)) now = to;
            else now += (to - now) * kRestFollow;
        }
    }
}

// Once an update, after the pass: has it stayed put long enough?
bool ClothSystem::settle(Cloth& c) {
    const size_t n = c.pos.size();
    if (c.settleFrom.size() != n) {
        c.settleFrom = c.pos;
        c.settledFor = 0;
        c.stillWindows = 0;
        c.calm = 0.0f;
        return false;
    }
    if (++c.settledFor < kSettleWindow) return c.stillWindows >= kSettledWindows;
    double sum = 0.0;
    float most = 0.0f;
    size_t moving = 0;
    for (size_t i = 0; i < n; ++i) {
        if (c.invMass[i] <= 0.0f) continue;
        const float d = glm::length(c.pos[i] - c.settleFrom[i]);
        sum += static_cast<double>(d);
        most = std::max(most, d);
        ++moving;
    }
    const float window = float(kSettleWindow) * kAssumedStep;
    const float mean = moving ? float(sum / double(moving)) : 0.0f;
    const bool still = mean < kSettledMean * window && most < kSettledMost * window;
    // Nearly at rest and nothing blowing on it: real cloth stops within a
    // second or two (the air in its weave, the fibres rubbing), Jolt's
    // light damping lets a draped sheet's corners sway on for many
    // seconds. From kCalmFrom down it is helped to rest, more the slower
    // it goes; a gust or a hit (faster than that) lets it go at once.
    const float air = glm::length(m_wind) * c.wind;
    const float speed = mean / window;
    c.calm = air > kCalmWind ? 0.0f : std::clamp((kCalmFrom - speed) / (kCalmFrom - kSettledMean), 0.0f, 1.0f);
    c.stillWindows = still ? uint8_t(std::min<uint32_t>(c.stillWindows + 1u, 255u)) : uint8_t(0);
    c.settleFrom = c.pos;
    c.settledFor = 0;
    return c.stillWindows >= kSettledWindows;
}

} // namespace khy::detail
