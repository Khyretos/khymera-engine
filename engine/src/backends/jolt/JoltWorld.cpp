// Jolt Physics backend of khy::RigidWorld: bodies, characters, cloth, hair, ragdolls and queries.
//
// Credit: the wrapper is original (task 60: no source found in the code, docs or notes, so written here); Jolt Physics is in docs/DEPENDENCIES.md (MIT).
// Learned from (ideas only, no code copied): Godot's CharacterBody3D floor_constant_speed
// (https://docs.godotengine.org/en/stable/classes/class_characterbody3d.html): a walk up a slope or over a step's
// edge keeps its speed across (stepCharacter, RigidWorld::CharacterDesc::constantFloorSpeed).
#include "JoltWorld.h"
#include "JoltDistanceMap.h"
#include "khy/DistanceMap.h"
#include "JoltLayerFilter.h"
#include "khy/RigidWorld.h"
#include "khy/Profiler.h"
#include "khy/KinematicDriver.h"
#include "khy/BenchRecorder.h"
#include "khy/Parse.h"
#include "khy/ClothEdits.h"
#include "khy/HairEdits.h"
#include "khy/LiveWatch.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Platform.h"

#include "JoltCloth.h"

#include "khy/Hash.h"
#include "khy/ProceduralAnim.h"
#include "khy/Ragdoll.h"
#include "khy/Tyre.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Geometry/ConvexHullBuilder.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/StateRecorderImpl.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/MotorcycleController.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/RegisterTypes.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <deque>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cfloat>
#include <climits>
#include <chrono>
#include <initializer_list>
#include <iterator>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cmath>

namespace khy {

namespace {

// Object layers: things that never move, and everything else; static vs
// static pairs are never tested. Cloth (soft bodies) collides with both
// and with cloth colliders (a character's inner body, clothOnly bodies),
// which nothing else sees. kQuery is never a body's layer: it's what
// rays, overlap tests and characters ask with, so they see the solid
// world and neither cloth nor cloth colliders (a curtain doesn't stop a
// ray or a player; it moves out of the way). kDebris is falling rubble
// (BodyDesc::debris): it lands on the level, other bodies and itself, but
// characters walk through it and rays don't see it, so a crumbling floor
// drops the player instead of throwing them.
namespace Layers {
constexpr JPH::ObjectLayer kStatic = 0;
constexpr JPH::ObjectLayer kMoving = 1;
constexpr JPH::ObjectLayer kCloth = 2;
constexpr JPH::ObjectLayer kClothCollider = 3;
constexpr JPH::ObjectLayer kQuery = 4;
constexpr JPH::ObjectLayer kDebris = 5;
constexpr JPH::ObjectLayer kQueryDebris = 6; // what kQuery sees and the debris too (raycastWithDebris: a bullet or a tool on loose rubble)
constexpr JPH::ObjectLayer kLoaded = 7; // in a load (loadBodies, G449): carried along, touches nothing
} // namespace Layers
namespace BroadLayers {
constexpr JPH::BroadPhaseLayer kStatic(0);
constexpr JPH::BroadPhaseLayer kMoving(1);
constexpr uint32_t kCount = 2;
} // namespace BroadLayers

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    uint32_t GetNumBroadPhaseLayers() const override { return BroadLayers::kCount; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer == Layers::kStatic ? BroadLayers::kStatic : BroadLayers::kMoving; // cloth and its colliders move
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == BroadLayers::kStatic ? "static" : "moving";
    }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override {
        if (layer == Layers::kLoaded) return false;
        if (layer == Layers::kStatic || layer == Layers::kClothCollider) return broad == BroadLayers::kMoving;
        return true;
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    // Settings::crumbsTouchCrumbs: off, rubble passes through rubble (it still lands on the floor and on solid pieces).
    std::atomic<bool> crumbsTouchCrumbs{ true };
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        if (a == Layers::kDebris && b == Layers::kDebris) return crumbsTouchCrumbs.load(std::memory_order_relaxed);
        if (a > b) std::swap(a, b);
        switch (a) {
        case Layers::kStatic:
        case Layers::kMoving: return b == Layers::kMoving || b == Layers::kCloth || b == Layers::kQuery || b == Layers::kDebris || b == Layers::kQueryDebris;
        case Layers::kCloth: return b == Layers::kClothCollider;
        case Layers::kDebris: return b == Layers::kDebris || b == Layers::kQueryDebris;
        default: return false;
        }
    }
};

JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
JPH::RVec3 toJR(const glm::vec3& v) { return JPH::RVec3(v.x, v.y, v.z); }
JPH::Quat toJ(const glm::quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
glm::vec3 toG(JPH::Vec3Arg v) { return glm::vec3(v.GetX(), v.GetY(), v.GetZ()); }
#ifdef JPH_DOUBLE_PRECISION
glm::vec3 toG(JPH::RVec3Arg v) { return glm::vec3(float(v.GetX()), float(v.GetY()), float(v.GetZ())); }
#endif
glm::quat toG(JPH::QuatArg q) { return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

void initJoltOnce() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory(); // process lifetime
        JPH::RegisterTypes();
        registerJoltDistanceMap();
    });
}

} // namespace


// G823: a job system that hands everything to Jolt's thread pool (JobSystemThreadPool is final, so it is held, not derived
// from) and times it. The main thread runs jobs while it waits for a step's barriers; what it spends in WaitForJobs beyond
// the jobs it ran itself is time it stood waiting for the workers (how long the main thread idles on physics). Job bodies
// are wrapped to tell main-thread work from the workers'. Jobs and barriers belong to the pool, so the queue hooks below
// are never called.
class TimedJobSystem final : public JPH::JobSystem {
public:
    TimedJobSystem(JPH::uint maxJobs, JPH::uint maxBarriers, int threads) : m_pool(maxJobs, maxBarriers, threads) {}
    int GetMaxConcurrency() const override { return m_pool.GetMaxConcurrency(); }
    JobHandle CreateJob(const char* name, JPH::ColorArg color, const JobFunction& function, JPH::uint32 dependencies = 0) override {
        return m_pool.CreateJob(
            name, color,
            [this, function]() {
                if (std::this_thread::get_id() != m_main) return function();
                const auto t0 = std::chrono::steady_clock::now();
                function();
                m_mainJobNs.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count(),
                                      std::memory_order_relaxed);
            },
            dependencies);
    }
    Barrier* CreateBarrier() override { return m_pool.CreateBarrier(); }
    void DestroyBarrier(Barrier* barrier) override { m_pool.DestroyBarrier(barrier); }
    void WaitForJobs(Barrier* barrier) override {
        const int64_t ranBefore = m_mainJobNs.load(std::memory_order_relaxed);
        const auto t0 = std::chrono::steady_clock::now();
        m_pool.WaitForJobs(barrier);
        const int64_t wall = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
        m_waitedNs += std::max<int64_t>(0, wall - (m_mainJobNs.load(std::memory_order_relaxed) - ranBefore));
    }
    // A step begins on this thread: its jobs count as the main thread's from here.
    void beginStep() {
        m_main = std::this_thread::get_id();
        m_waitedNs = 0;
    }
    // Milliseconds the main thread waited for the workers since beginStep().
    double waitedMs() const { return static_cast<double>(m_waitedNs) * 1e-6; }

protected:
    void QueueJob(Job*) override {}
    void QueueJobs(Job**, JPH::uint) override {}
    void FreeJob(Job*) override {}

private:
    JPH::JobSystemThreadPool m_pool;
    std::thread::id m_main;
    std::atomic<int64_t> m_mainJobNs{ 0 };
    int64_t m_waitedNs = 0; // only the main thread writes it (WaitForJobs is called there)
};

struct JoltWorld::Impl : public JPH::ContactListener {
    JPH::Ref<JPH::GroupFilter> layerFilter; // collision layers (JoltLayerFilter.cpp), made on first use (after Jolt's allocator is set)
    Settings settings;
    KinematicDriver kinematic; // moveKinematic's targets, applied by step() (khy/KinematicDriver.h)
    HairLod hairLod;       // RigidWorld::setHairLod, given to the cloth system once it exists
    glm::vec3 hairViewer{0.0f};
    BroadPhaseLayers broadLayers;
    ObjectVsBroadPhase objectVsBroad;
    ObjectPairs objectPairs;
    int crumbsEnv = -1; // KHY_CRUMBS_TOUCH_CRUMBS: -1 not set, else 0/1 (wins over setCrumbsTouchCrumbs)
    std::unique_ptr<JPH::TempAllocator> temp;
    uint32_t roomPairs = 0, roomContacts = 0; // how many touching pairs and contacts a step can hold (Settings::maxBodies)
    bool roomSaid = false;                    // that they ran out is said once a world
    std::unique_ptr<JPH::JobSystem> jobs;
    TimedJobSystem* timedJobs = nullptr; // jobs, when it is the thread pool (G823)
    JPH::PhysicsSystem system;
    struct Character {
        JPH::Ref<JPH::CharacterVirtual> ch;
        CharacterDesc desc;
        CharacterInput input;
        bool kinematic = false;
        JPH::Vec3 launch = JPH::Vec3::sZero(); // launchCharacter: added at the next step, ground or not
        JPH::BodyID ignore;                    // setCharacterIgnore: what it carries
        bool manual = false; // stepped by stepCharacter() only (input replay)
        bool wrapped = false; // limb wraps instead of the capsule (setCharacterWraps)
        double time = 0.0;   // seconds simulated (characterTime)
        glm::vec3 drawFrom{0.0f}; // feet before the latest physics step (characterDrawPosition)
        float still = 0.0f;       // s it has stood on the ground without being asked to move (see RestingCharacters)
        // The loose body under a standing character, where it was a second ago, and whether it has hardly moved
        // since: then his weight leaves it alone too (see stepCharacter).
        JPH::BodyID underId;
        JPH::RVec3 underAt = JPH::RVec3::sZero();
        float underFor = 0.0f;
        bool underSettled = false;
    };
    // A character that just stands does not wake what sleeps under and around it. Jolt's character leans its weight
    // on the body it stands on every step and pushes every body it overlaps a little, each through AddImpulse, which
    // wakes a sleeper; CB 2026-12-01 on the PC: a player standing in a slept rubble heap kept 150 pieces awake,
    // woken again a step after every sleep. After half a second of standing still, sleeping bodies get neither the
    // push nor the weight. Walking, jumping, landing or being moved ends it at once, and awake bodies always feel both.
    struct RestingCharacters final : JPH::CharacterContactListener {
        JPH::PhysicsSystem* system = nullptr;
        std::unordered_set<const JPH::CharacterVirtual*> resting;
        std::unordered_map<const JPH::CharacterVirtual*, JPH::BodyID> settledUnder; // the body under him that has come to rest
        void quiet(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& k, JPH::CharacterContactSettings& io) const {
            if (k.mMotionTypeB != JPH::EMotionType::Dynamic || !resting.count(ch)) return;
            // A sleeper is left asleep. An awake body is only pushed back when it comes at him (the normal points
            // to the character): one he merely leans on would be nudged every step for ever, never settle, and
            // wake everything round it (the barrel in CB's heap: a steady 0.6 m/s of push while hardly moving).
            if (!system->GetBodyInterfaceNoLock().IsActive(k.mBodyB) || k.mLinearVelocity.Dot(k.mContactNormal) < 0.3f) io.mCanReceiveImpulses = false;
            if (auto it = settledUnder.find(ch); it != settledUnder.end() && it->second == k.mBodyB) io.mCanReceiveImpulses = false;
        }
        // G540: small loose pieces the capsule walks through (CharacterDesc::passMass), and the ones it went through
        // this step, pushed aside afterwards (pushPassedPieces).
        struct Pass {
            float mass = 0.0f, height = 0.0f;
            std::vector<JPH::BodyID> passed;
            std::unordered_map<uint32_t, double> kickedAt; // body -> when the feet last kicked it (one kick a touch)
        };
        std::unordered_map<const JPH::CharacterVirtual*, Pass> pass;
        bool OnContactValidate(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& k) override {
            if (k.mMotionTypeB != JPH::EMotionType::Dynamic || k.mCharacterB) return true;
            const auto it = pass.find(ch);
            if (it == pass.end() || it->second.mass <= 0.0f) return true;
            JPH::BodyLockRead lock(system->GetBodyLockInterfaceNoLock(), k.mBodyB);
            if (!lock.Succeeded()) return true;
            const JPH::Body& b = lock.GetBody();
            if (!b.IsDynamic() || b.GetObjectLayer() != Layers::kMoving) return true;
            if (1.0f / std::max(b.GetMotionProperties()->GetInverseMass(), 1e-6f) > it->second.mass) return true;
            // how high it lies flat (its thinnest side), whatever its turn: a kicked piece tumbling through the legs stays small
            const JPH::Vec3 size = b.GetShape()->GetLocalBounds().GetSize();
            if (std::min({ size.GetX(), size.GetY(), size.GetZ() }) > it->second.height) return true;
            std::vector<JPH::BodyID>& v = it->second.passed;
            if (std::find(v.begin(), v.end(), k.mBodyB) == v.end()) v.push_back(k.mBodyB);
            return false; // walked through
        }
        void OnContactAdded(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& k, JPH::CharacterContactSettings& io) override { quiet(ch, k, io); }
        void OnContactPersisted(const JPH::CharacterVirtual* ch, const JPH::CharacterContact& k, JPH::CharacterContactSettings& io) override { quiet(ch, k, io); }
    } restingCharacters;
    void stepCharacter(Character& c, float dt);
    void kickLoosePieces(Character& c, const JPH::Vec3& move);
    void pushPassedPieces(Character& c, const JPH::Vec3& move);
    JPH::Vec3 groundCarry(const JPH::CharacterVirtual& ch, float looseMass = 0.0f);
    std::unordered_map<CharacterId, Character> characters;
    CharacterId nextCharacter = 1;
    // Balls never use a remembered touch. Jolt keeps a pair's contact points while the two bodies have moved little
    // against each other, in each body's own space; on a rolling ball that point turns away with the ball and the
    // floor stops braking it: with Jolt's own 1 mm a ball rolls on at 0.06 m/s for ever (never asleep, and with it
    // everything it touches), with a memory of 5 mm at 0.3 m/s. Before every step each moving ball's remembered
    // touches are thrown away; a ball's touch costs next to nothing to find again.
    struct Rollers final : JPH::PhysicsStepListener {
        std::vector<JPH::BodyID> balls;
        void OnStep(const JPH::PhysicsStepListenerContext& context) override {
            JPH::BodyInterface& bodies = context.mPhysicsSystem->GetBodyInterfaceNoLock();
            for (const JPH::BodyID& id : balls) {
                if (!bodies.IsActive(id)) continue;
                // Well under Jolt's own sleep speed (3 cm/s at its fastest corner, which on a rolling ball moves about
                // 2.7 times as fast as its middle) the memory is left alone: the ball may then stick at that speed,
                // slow enough to fall asleep, and a settled pile is spared the finding. At 2 cm/s it stuck too fast
                // to sleep and piles stayed awake.
                const JPH::Vec3 v = bodies.GetLinearVelocity(id), w = bodies.GetAngularVelocity(id);
                if (v.LengthSq() > 0.008f * 0.008f || w.LengthSq() > 0.08f * 0.08f)
                    bodies.InvalidateContactCache(id);
                else
                    // Below that it is braked to a stop (half its speed a step): left alone it crept on at about 6 mm/s
                    // for ever on its remembered touch and kept nudging what it leaned on, and 3 of 18 piles of 300
                    // then never fell asleep (0 of 18 with the brake; report section 27). On a slope of more than about
                    // 3 degrees gravity wins and the ball rolls off as it should.
                    bodies.SetLinearAndAngularVelocity(id, v * 0.5f, w * 0.5f);
            }
        }
        void forget(const JPH::BodyID& id) {
            for (size_t i = 0; i < balls.size(); ++i)
                if (balls[i] == id) {
                    balls[i] = balls.back();
                    balls.pop_back();
                    return;
                }
        }
    } rollers;
    bool rollersListening = false;
    JoltMapLookAhead mapLookAhead; // map bodies look one step ahead (JoltDistanceMap.h)
    // CharacterDesc::solidToCharacters: those characters collide with each other (Jolt checks
    // every pair; characters step one at a time, which it needs).
    JPH::CharacterVsCharacterCollisionSimple solidCharacters;
    // BodyDesc::shareKey -> the shape built for it the first time (OPTIMIZATION.md #48).
    std::unordered_map<std::string, JPH::ShapeRefC> sharedShapes;
    // Compound parts' hulls by their points: a breakable rebuilt after a
    // break (the same pieces, fewer of them) reuses its pieces' hulls, so
    // a building of hundreds of pieces costs one compound, not hundreds
    // of hulls, each time it splits. Kept to kMaxPartHulls; then started again.
    struct PartHull {
        std::vector<glm::vec3> points;
        float radius = 0.0f, density = 0.0f;
        JPH::ShapeRefC shape;
    };
    std::unordered_multimap<uint64_t, PartHull> partHulls;
    static constexpr size_t kMaxPartHulls = 65536;
    // BodyDesc::partKeys: hulls by the caller's key (their points not kept).
    struct KeyedHull {
        float radius = 0.0f, density = 0.0f;
        JPH::ShapeRefC shape;
    };
    std::unordered_map<uint64_t, KeyedHull> keyedHulls;
    std::atomic<size_t> hullsBuilt{ 0 }; // RigidWorld::hullBuildCount
    struct Ragdoll {
        std::vector<BodyId> bodies;
        std::vector<JPH::Ref<JPH::Constraint>> joints; // per RagdollDesc joint
        std::vector<float> mass;                         // per body
        std::vector<std::pair<int, int>> jointBodies;    // per joint: bodyA, bodyB
        // driveRagdoll's assist, applied before every step until the next drive.
        std::vector<std::pair<int, glm::mat4>> assisted; // body, target
        float assist = 0.0f;
        JPH::Ref<JPH::GroupFilterTable> filter;
    };
    std::unordered_map<RagdollId, Ragdoll> ragdolls;
    struct Joint {
        JPH::Ref<JPH::TwoBodyConstraint> c;
        JointType type = JointType::Ball;
        BodyId a = kNoBody, b = kNoBody;
        glm::vec3 localA{0.0f}, localB{0.0f}; // Spring ends, in each body's space (world point for kNoBody)
        bool apart = false;                    // JointDesc::collide false: listed in `passThrough`
    };
    std::unordered_map<JointId, Joint> joints;
    JointId nextJoint = 1;
    // Pairs of bodies a joint lets pass through each other (JointDesc::collide), as min << 32 | max, with how many
    // joints say so. Changed only between steps; the workers only read it (OnContactValidate).
    std::unordered_map<uint64_t, uint32_t> passThrough;
    static uint64_t pairKey(BodyId a, BodyId b) { return (uint64_t(std::min(a, b)) << 32) | uint64_t(std::max(a, b)); }
    void forgetApart(const Joint& j) {
        if (!j.apart) return;
        auto it = passThrough.find(pairKey(j.a, j.b));
        if (it != passThrough.end() && --it->second == 0) passThrough.erase(it);
    }
    void removeJointsOf(BodyId body) {
        for (auto it = joints.begin(); it != joints.end();) {
            if (it->second.a == body || it->second.b == body) {
                forgetApart(it->second);
                system.RemoveConstraint(it->second.c);
                it = joints.erase(it);
            } else {
                ++it;
            }
        }
    }
    void applyAssist(Ragdoll& rd, float dt);
    RagdollId nextRagdoll = 1;
    struct Vehicle {
        BodyId body = kNoBody;
        JPH::Ref<JPH::VehicleConstraint> constraint;
        JPH::WheeledVehicleController* controller = nullptr; // owned by the constraint
        std::vector<float> grip;  // per wheel (setVehicleWheelGrip), read by the tyre callback during step()
        std::vector<float> slipLoss; // per wheel: VehicleWheelDesc::combinedSlipLoss
        float torque = 0.0f;      // VehicleDesc::maxTorque (setVehiclePower scales it)
        bool manual = false;
        // Tyres (khy/Tyre.h): heat, wear, air, what's left; the ground each
        // wheel was on last step; the friction curves' peaks; the wheel
        // settings (the constraint holds them) whose radius a flat lowers.
        std::vector<Tyre> tyres;
        std::vector<GroundGrip> ground;
        std::vector<uint32_t> groundMaterial;
        std::vector<float> peakLong, peakLat, radius;
        std::vector<JPH::WheelSettingsWV*> settings;
        float nominalLoad = 0.0f; // N per wheel with the car at rest
        float mass = 1.0f;
        bool parked = false; // setVehicleParked: asleep, its constraint off and out of the step listeners
        bool out = false;    // its body is taken out of the world (setInWorld): the same
        bool running = true; // whether its constraint is on and Jolt steps it (runVehicle)
        // G541 motorcycles (VehicleDesc::maxLeanDegrees > 0): arcade lean, fallen, standing back up.
        bool bike = false, arcade = false, fallen = false;
        float maxLean = 0.0f;      // rad
        float fallImpulse = 600.0f, leanRate = 8.0f;
        float wheelbase = 1.4f;    // m between the wheels' contact points
        float arcadeGrip = 0.0f;   // a car's: VehicleDesc::arcadeGrip (carBeforeStep)
        float lastRollRateSet = 0.0f; // rad/s about its forward the arcade hold set before the last step
        float lean = 0.0f;         // rad, + to its right (after the last step)
        float uprightLeft = 0.0f, uprightTime = 0.0f; // uprightVehicle: s still to go, s in all
        JPH::Quat uprightFrom = JPH::Quat::sIdentity(), uprightTo = JPH::Quat::sIdentity();
        JPH::RVec3 uprightAt = JPH::RVec3::sZero();
    };
    // G541: an arcade bike's lean set for the coming step, a knock that tips it, uprightVehicle's turn back.
    void bikeBeforeStep(Vehicle& v, float dt);
    void runVehicle(Vehicle& v); // on or off as its body is parked or taken out
    void holdAttached(BodyId body, bool in);
    // An arcade car's grip (VehicleDesc::arcadeGrip): its sideways slide taken away and its turn held to what its wheels ask.
    void carBeforeStep(Vehicle& v, float dt);
    void updateTyres(Vehicle& v, float dt);
    // G451: park / wake one vehicle (the step listener and the constraint go out / come back).
    void park(Vehicle& v);
    void unpark(VehicleId id, Vehicle& v);
    std::vector<VehicleId> wokenVehicles; // takeWokenVehicles
    // Loads (G449, loadBodies): bodies carried by a carrier as one, out of the simulation, set where they lie in it after
    // each step. By carrier.
    struct Loaded {
        JPH::BodyID id;
        JPH::Mat44 rel;           // in the carrier's space
        JPH::ObjectLayer layer;   // given back by unloadBodies
        JPH::EMotionType motion;
        float kg = 0.0f;
    };
    struct Load {
        std::vector<Loaded> bodies;
        float kg = 0.0f;
        float tipCos = 0.0f; // the carrier tilted past this (cos of LoadOptions::tipDegrees): it all goes loose
        float jolt = 0.0f;   // LoadOptions::joltMps2: the carrier's speed changing faster than this shakes it loose (0 never)
        // The carrier's velocity over the last kJoltWindow seconds (time, velocity), oldest first: the jolt rule measures
        // the change over that time, so a 60 Hz step and a slow PC's 1/15 s step judge the same bump the same way.
        std::deque<std::pair<float, JPH::Vec3>> recent;
        float clock = 0.0f;
    };
    static constexpr float kJoltWindow = 0.1f;
    std::unordered_map<BodyId, Load> loads;
    std::unordered_set<uint32_t> takenOut; // setInWorld(false): made, but not in the world
    std::unordered_map<uint32_t, BodyId> loadedIn; // body (index and sequence) -> its carrier
    void carryLoads(float dt);                      // after each step
    void scaleMass(const JPH::BodyID& id, float addKg);
    std::vector<BodyId> unload(BodyId carrier, const glm::vec3& push);
    void forgetLoaded(const JPH::BodyID& id);       // a body removed: out of its load (or its load let go: a carrier)
    std::unordered_map<uint32_t, GroundGrip> groundGrip; // setGroundGrip, by body material
    float ambient = 20.0f;
    std::unordered_map<VehicleId, Vehicle> vehicles;
    VehicleId nextVehicle = 1;
    JPH::Ref<JPH::VehicleCollisionTester> wheelTester; // shared by every vehicle with tyres
    JPH::Ref<JPH::VehicleCollisionTester> wheelRayTester; // shared by every vehicle with VehicleDesc::wheelRays (tracks)
    std::mutex contactMutex;
    std::vector<Contact> contacts;
    // Deep start overlaps (takeDeepOverlaps), under contactMutex: each pair of bodies once (deepPairs, the two ids).
    std::vector<DeepOverlap> deepOverlaps;
    std::unordered_set<uint64_t> deepPairs;
    float pushOutEnv = -1.0f; // KHY_PUSH_OUT_SPEED (m/s), wins over setPushOutSpeed; below 0: not set
    // Settings::pushOutSpeed's cut this step before any growing (cutBase; mMaxPenetrationDistance is that times
    // pushOutGrow), read by the workers, and the pairs found deeper than it this step (clampedSeen) and how long each has been so in a row (clampedFor, s). Two things hooked into
    // each other (rings that start linked) are pushed out of one side and into the other; with every touch cut to the
    // same depth neither side wins and they never come apart (DistanceMapBodies.RingsThatStartInsideEachOtherComeApart,
    // BUILD gate 19 Dec). A pair held by the cut for half a second lets the cut grow back toward Jolt's own a quarter a
    // step (pushOutGrow), so it comes apart as before, still gradually. It shrinks again only once no pair has been
    // deeper than the base cut for a second (clampedQuiet): r2 shrank it whenever no pair was held, so under a settling
    // demolition heap (600 pieces, single-threaded) the cut went up and down every few steps and the heap never slept
    // (Demolition.TheRubbleGoesQuietWhicheverWayItFalls, BUILD gate g27; r1's fixed cut slept).
    std::atomic<float> cutBase{ 0.2f };
    std::mutex clampedMutex;
    std::unordered_set<uint64_t> clampedSeen;
    std::unordered_map<uint64_t, float> clampedFor;
    float pushOutGrow = 1.0f;
    float clampedQuiet = 0.0f; // s since a step last had a pair deeper than the base cut
    // A touch deeper than the cut (OnContactAdded and OnContactPersisted, on a worker).
    void noteClamped(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold) {
        if (settings.pushOutSpeed <= 0.0f || manifold.mPenetrationDepth <= cutBase.load(std::memory_order_relaxed) + settings.overlapAllowed) return;
        const uint32_t a = b1.GetID().GetIndexAndSequenceNumber(), b = b2.GetID().GetIndexAndSequenceNumber();
        std::lock_guard<std::mutex> lock(clampedMutex);
        clampedSeen.insert((uint64_t(std::min(a, b)) << 32) | uint64_t(std::max(a, b)));
    }
    // G697 (watchLoads, contactLoads): steady pushes on watched bodies.
    std::vector<uint32_t> loadWatch; // by body index: the body's id while it is watched, else kNoBody (written between steps)
    float loadInvMassMost = 0.01f;   // 1 / setLoadMinMass: lighter bodies don't count
    // A dynamic body touching a watched one, as a worker heard it this step: where, and the way it was pushed (onDyn).
    struct LoadTouch {
        uint32_t dyn = 0, other = 0;
        JPH::Vec3 at = JPH::Vec3::sZero(), onDyn = JPH::Vec3::sZero();
        uint32_t points = 1;
    };
    std::mutex loadMutex;
    std::vector<LoadTouch> loadTouches; // this step's, from the workers
    // A body that touched a watched one: its velocity before this step, and the loads it put on them last.
    struct Toucher {
        JPH::Vec3 before = JPH::Vec3::sZero();
        bool hasBefore = false;
        std::vector<ContactLoad> loads;
    };
    std::unordered_map<uint32_t, Toucher> touchers;
    std::vector<uint8_t> toucherFlag; // by body index, read by the workers: every touch of these is noted, not only those on watched bodies
    std::vector<ContactLoad> loadsNow; // what contactLoads() gives
    // KHY_LOAD_TRACE=1 (G697 round 4, the KD roller on Windows: its push never reached the solve): twice a second, what each
    // vehicle's wheels stand on and give, and every heavy body touching a watched one, counted or why not. Off: nothing.
    double loadTraceAt = -1.0;
    bool loadWatched(const JPH::BodyID& id) const {
        return id.GetIndex() < loadWatch.size() && loadWatch[id.GetIndex()] == id.GetIndexAndSequenceNumber();
    }
    void noteLoad(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold);
    void loadsBeforeStep();
    void loadsAfterStep(float dt, int collisionSteps);
    double stepMs = 0.0;
    RigidWorld::StepParts stepParts;
    std::atomic<size_t> touching{ 0 }; // pairs the contact listener heard this step (StepParts::touchingPairs)
    double simulatedTime = 0.0;
    float lastDt = 1.0f / 60.0f; // the last step (a wheel's load is its suspension impulse over it)
    std::unique_ptr<detail::ClothSystem> cloth; // made on the first addCloth (it adds a step listener)
    std::shared_ptr<ClothGpu> clothGpu;
    detail::ClothSystem& clothSystem() {
        if (!cloth) {
            cloth = std::make_unique<detail::ClothSystem>(system, Layers::kCloth, *temp, jobs.get(), settings.clothSubsteps, settings.clothSubstepFocus);
            cloth->setRestSubsteps(settings.clothRestSubsteps);
            cloth->setRestDrawn(settings.clothRestDrawn);
            cloth->setGpu(clothGpu);
            cloth->setHairLod(hairLod);
            cloth->setHairViewer(hairViewer);
        }
        return *cloth;
    }

    JPH::BodyInterface& bodies() { return system.GetBodyInterface(); }
    const JPH::BodyInterface& bodies() const { return system.GetBodyInterface(); }

    // ---- The still part of a heap rests early (Settings::stillPartsRest). A held body is kinematic and asleep: Jolt
    // wakes a sleeping dynamic body the moment an awake one touches it, and so keeps a whole heap awake for its last
    // wobbling piece; a kinematic one it leaves alone and does not link into the heap's island.
    struct Held {
        float alone = 0.0f;             // s since something awake last touched it
        float pushed = 0.0f;            // s something has been moving into it, however slowly
        std::vector<uint32_t> touchers; // the awake bodies that touched it in the last step, sorted
    };
    struct SeenHeld {
        uint32_t held, other;
        JPH::RVec3 at; // where they touch, at the point farthest from the other body's centre
        JPH::Vec3 into; // from the other body into the held one there
        bool deep;      // pressed into each other deeper than a body may be to be held
    };
    std::unordered_map<uint32_t, Held> held;
    // KHY_STILL_PARTS_LOG=1: once a simulated second, how many were held and why held bodies were let go (G471).
    enum LetGoWhy { kWhyLeft, kWhyDeep, kWhyFast, kWhyPushed, kWhyAsleep, kWhySweep, kWhyOther, kWhyCount };
    bool restLog = false;
    int letGoWhy = kWhyOther; // the reason letGo counts under
    std::array<size_t, kWhyCount> letGoCount{};
    size_t heldCount = 0;
    float restLogT = 0.0f;
    // KHY_STILL_PARTS_LOG: for each "fast" let-go, what touched it (G479): its speed where it touched, its own speed,
    // its spin and how fast it came in.
    struct FastTouch {
        float at, own, spin, in;
    };
    std::vector<FastTouch> fastTouches;
    std::unordered_map<uint32_t, float> stillFor; // s each awake loose body has been still
    // G984 round 3: KD showed 520 of 1015 bodies awake for minutes on some starts (before any edit, and after Move
    // into Scene in a running editor). Jolt puts a body to sleep once it stays in place (its sleep test follows where
    // its points go, not how it jitters), so one that stays awake there without moving is woken again by a call. Each
    // call that wakes a body is counted (noteWake), and every 10 s the bodies that have been awake for 10 s within
    // 5 mm of one spot are named in the log with the call that woke them most: what to fix next.
    struct Quiet {
        JPH::RVec3 at;
        float since = 0.0f;
    };
    std::unordered_map<uint32_t, Quiet> quiet;
    struct Woken {
        const char* by = "";
        uint32_t times = 0;
    };
    std::unordered_map<uint32_t, Woken> woken; // since the last report
    float quietLook = 0.0f, quietReportIn = 10.0f;
    void noteWake(BodyId body, const char* by) {
        Woken& w = woken[uint32_t(body)];
        w.by = by;
        ++w.times;
    }
    void reportRestless(float dt);
    std::unordered_set<uint32_t> loose;           // the bodies add() made dynamic: only these are ever held
    std::vector<uint8_t> heldFlag;                // by body index; the workers read it during a step, written between steps only
    std::mutex seenMutex;
    std::vector<SeenHeld> seenHeld; // what touched a held body this step (from the workers)
    // By body index: set by the workers during a step for a body that is pressed into another deeper than the
    // overlap allowed. Such a body is still being pushed out; held now, the overlap would stay for good.
    std::unique_ptr<std::atomic<uint8_t>[]> pressed;
    size_t pressedSize = 0;
    void notePressed(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold) {
        if (!pressed || manifold.mPenetrationDepth <= settings.overlapAllowed + settings.stillPartsRestPressedIn) return;
        for (const JPH::Body* b : {&b1, &b2})
            if (b->GetID().GetIndex() < pressedSize) pressed[b->GetID().GetIndex()].store(1, std::memory_order_relaxed);
    }
    bool isHeld(const JPH::BodyID& id) const { return id.GetIndex() < heldFlag.size() && heldFlag[id.GetIndex()] != 0; }
    bool jointed(uint32_t body) const {
        for (const auto& [id, j] : joints)
            if (j.a == body || j.b == body) return true;
        return false;
    }
    void hold(const JPH::BodyID& id);
    void letGo(const JPH::BodyID& id, bool wake);
    void letGoIn(const JPH::AABox& box);
    bool awakeNear(const JPH::BodyID& id);
    void restStillParts(float dt);
    void letGoAhead(float dt);
    // Before a call moves, pushes or changes a body: a held one becomes the ordinary sleeping body it stands for.
    // A body about to be removed: no longer loose or held, and what was held against it is let go (it may have
    // stood on it).
    void forgetLoose(const JPH::BodyID& id) {
        const uint32_t key = id.GetIndexAndSequenceNumber();
        loose.erase(key);
        stillFor.erase(key);
        if (held.erase(key)) heldFlag[id.GetIndex()] = 0;
        if (held.empty()) return;
        JPH::AABox box = system.GetBodyInterfaceNoLock().GetTransformedShape(id).GetWorldSpaceBounds();
        box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
        letGoIn(box);
    }
    // Everything held that touches where this body is now is let go: held bodies don't feel each other (or a body that
    // is moved away at once, or removed), so what leans or stands on this one would stay hanging.
    void letGoAround(const JPH::BodyID& id) {
        if (held.empty() || !system.GetBodyInterfaceNoLock().IsAdded(id)) return;
        JPH::AABox box = system.GetBodyInterfaceNoLock().GetTransformedShape(id).GetWorldSpaceBounds();
        box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
        letGoIn(box);
    }
    void unhold(BodyId body) {
        if (held.empty() || body == kNoBody || !isHeld(JPH::BodyID(body))) return;
        letGoAround(JPH::BodyID(body)); // this one too
    }
    // Called from worker threads during step(): an awake body touches a held one.
    void noteHeld(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold) {
        const bool h1 = isHeld(b1.GetID()), h2 = isHeld(b2.GetID());
        if (h1 == h2) return;
        const JPH::Body& other = h1 ? b2 : b1;
        // Where, not how fast: during the step a body at rest already carries this step's gravity (0.16 m/s at 60 a second),
        // which read as "something fast touches it" and let every held body go again. Its speed is read after the step.
        JPH::RVec3 farthest = manifold.GetWorldSpaceContactPointOn1(0);
        const JPH::RVec3 centre = other.GetCenterOfMassPosition();
        for (JPH::uint i = 1; i < manifold.mRelativeContactPointsOn1.size(); ++i) {
            const JPH::RVec3 at = manifold.GetWorldSpaceContactPointOn1(i);
            if ((at - centre).LengthSq() > (farthest - centre).LengthSq()) farthest = at;
        }
        std::lock_guard<std::mutex> lock(seenMutex);
        seenHeld.push_back({(h1 ? b1 : b2).GetID().GetIndexAndSequenceNumber(), other.GetID().GetIndexAndSequenceNumber(), farthest, h1 ? -manifold.mWorldSpaceNormal : manifold.mWorldSpaceNormal,
                            manifold.mPenetrationDepth > settings.overlapAllowed + settings.stillPartsRestPressedIn});
    }
    void OnContactPersisted(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold, JPH::ContactSettings&) override {
        touching.fetch_add(1, std::memory_order_relaxed);
        notePressed(b1, b2, manifold);
        if (!held.empty()) noteHeld(b1, b2, manifold);
        noteClamped(b1, b2, manifold);
        if (!loadWatch.empty()) noteLoad(b1, b2, manifold);
    }

    // Called from worker threads during step(): two bodies a joint lets pass through each other don't touch.
    JPH::ValidateResult OnContactValidate(const JPH::Body& b1, const JPH::Body& b2, JPH::RVec3Arg, const JPH::CollideShapeResult&) override {
        if (!passThrough.empty() && passThrough.count(pairKey(b1.GetID().GetIndexAndSequenceNumber(), b2.GetID().GetIndexAndSequenceNumber())))
            return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }
    // Called from worker threads during step().
    void OnContactAdded(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold, JPH::ContactSettings&) override {
        touching.fetch_add(1, std::memory_order_relaxed);
        notePressed(b1, b2, manifold);
        if (!held.empty()) noteHeld(b1, b2, manifold);
        if (!loadWatch.empty()) noteLoad(b1, b2, manifold);
        JPH::RVec3 p = manifold.GetWorldSpaceContactPointOn1(0);
        JPH::Vec3 rel = b2.GetPointVelocity(p) - b1.GetPointVelocity(p);
        float speed = std::fabs(rel.Dot(manifold.mWorldSpaceNormal));
        noteClamped(b1, b2, manifold);
        // Placed or spawned inside each other (deep, and barely moving: not a fast hit sunk in for a step).
        if (settings.overlapReportDepth > 0.0f && manifold.mPenetrationDepth > settings.overlapReportDepth && speed < 0.5f &&
            !b1.IsSensor() && !b2.IsSensor() && (b1.IsDynamic() || b2.IsDynamic()))
            noteDeepOverlap(b1, b2, manifold, p);
        if (speed < settings.contactReportSpeed) return;
        Contact c;
        c.a = b1.GetID().GetIndexAndSequenceNumber();
        c.b = b2.GetID().GetIndexAndSequenceNumber();
        c.point = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
        c.normal = toG(manifold.mWorldSpaceNormal);
        c.speed = speed;
        c.materialA = static_cast<uint32_t>(b1.GetUserData());
        c.materialB = static_cast<uint32_t>(b2.GetUserData());
        std::lock_guard<std::mutex> lock(contactMutex);
        // Budget: a pile settling can report thousands (takeContacts keeps 4096). Collected
        // wider here: which ones arrive first depends on the worker threads.
        if (contacts.size() < 4 * kContactBudget) contacts.push_back(c);
    }
    static constexpr size_t kContactBudget = 4096;
    // A deep start overlap, once a pair (OnContactAdded, on a worker).
    void noteDeepOverlap(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold, JPH::RVec3Arg p) {
        const uint32_t a = b1.GetID().GetIndexAndSequenceNumber(), b = b2.GetID().GetIndexAndSequenceNumber();
        const uint64_t key = (uint64_t(std::min(a, b)) << 32) | uint64_t(std::max(a, b));
        std::lock_guard<std::mutex> lock(contactMutex);
        if (deepPairs.size() > 100000) deepPairs.clear(); // a world that ran for days: may name an old pair again
        if (!deepPairs.insert(key).second || deepOverlaps.size() >= 256) return;
        DeepOverlap o;
        o.a = a;
        o.b = b;
        o.point = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
        o.depth = manifold.mPenetrationDepth;
        deepOverlaps.push_back(o);
    }
};

JoltWorld::JoltWorld(const RigidWorld::Settings& settings) : m(std::make_unique<Impl>()) {
    initJoltOnce();
    m->settings = settings;
    // Room for the touches of one step. What doesn't fit is dropped without a word and the body falls through: 20,000
    // boxes packed tight have 60,000 contacts and 260,000 pairs, and with a quarter as many contacts as bodies about 1,000
    // of them went through the floor (code review R16). A page costs memory only once it is written to, so the room is
    // free until a heap uses it; a web page has a fixed amount of memory and keeps the smaller room.
#ifdef __EMSCRIPTEN__
    m->roomContacts = std::max<uint32_t>(settings.maxBodies / 4, 4);
    m->roomPairs = std::max<uint32_t>(settings.maxBodies, 4);
#else
    m->roomContacts = std::clamp<uint32_t>(settings.maxBodies, 4096, JPH::PhysicsSystem::cMaxContactConstraintsLimit / 2);
    m->roomPairs = static_cast<uint32_t>(std::min<uint64_t>(uint64_t(m->roomContacts) * 4, JPH::PhysicsSystem::cMaxBodyPairsLimit / 2));
#endif
    // The step's scratch memory: the contacts take a fixed share of it. 16 MB whatever maxBodies was stopped the program
    // when it ran out (R17); now it follows the contacts, and what still doesn't fit comes from the heap.
    m->temp = std::make_unique<JPH::TempAllocatorImplWithMallocFallback>(
        JPH::uint(std::min<uint64_t>(16ull * 1024 * 1024 + uint64_t(m->roomContacts) * JPH::ContactConstraintManager::cMaxConstraintSize, 1ull << 30)));
    int threads = settings.threads;
    if (threads < 0) threads = std::max(1, static_cast<int>(platform::usableCpuCount()) - 1);
    if (threads == 0) m->jobs = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
    else {
        auto pool = std::make_unique<TimedJobSystem>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);
        m->timedJobs = pool.get();
        m->jobs = std::move(pool);
    }
    m->system.Init(settings.maxBodies, 0, m->roomPairs, m->roomContacts, m->broadLayers, m->objectVsBroad, m->objectPairs);
    m->system.SetGravity(toJ(settings.gravity));
    m->system.SetContactListener(m.get());
    m->system.SetSimShapeFilter(&m->mapLookAhead);
    if (const char* still = std::getenv("KHY_STILL_PARTS_REST")) m->settings.stillPartsRest = still[0] == '1';
    if (m->settings.stillPartsRest) {
        m->restLog = dev::env("KHY_STILL_PARTS_LOG") != nullptr; // dev builds only
        m->heldFlag.assign(settings.maxBodies, 0);
        m->pressed = std::make_unique<std::atomic<uint8_t>[]>(settings.maxBodies);
        m->pressedSize = settings.maxBodies;
        for (size_t i = 0; i < m->pressedSize; ++i) m->pressed[i].store(0, std::memory_order_relaxed);
    }
    setOverlapAllowed(settings.overlapAllowed); // always: a default of ours that differs from Jolt's must still reach it
    if (const char* push = std::getenv("KHY_PUSH_OUT_SPEED")) m->pushOutEnv = std::max(0.0f, khy::toFloat(push)); // A/B: wins over the game's
    if (m->pushOutEnv >= 0.0f) m->settings.pushOutSpeed = m->pushOutEnv;
    setCrumbsTouchCrumbs(settings.crumbsTouchCrumbs);
    if (const char* crumbs = std::getenv("KHY_CRUMBS_TOUCH_CRUMBS")) m->crumbsEnv = crumbs[0] == '1' ? 1 : 0; // A/B: wins over the game's
    if (m->crumbsEnv >= 0) m->objectPairs.crumbsTouchCrumbs = m->crumbsEnv == 1;
    {
        // The rounds the solver takes a step (Settings::solverSpeedRounds, solverPushRounds); to try values without
        // a rebuild KHY_SOLVER_ROUNDS="speed,push" (say "10,6") overrides both.
        int speed = settings.solverSpeedRounds, push = settings.solverPushRounds;
        if (const char* asked = std::getenv("KHY_SOLVER_ROUNDS")) readNumbers(asked, ',', speed, push);
        setSolverRounds(speed, push);
    }
    if (settings.contactMemory != RigidWorld::Settings{}.contactMemory) {
        // The remembered touch: Jolt keeps a pair's contact while the two have moved less than this against each other.
        JPH::PhysicsSettings ps = m->system.GetPhysicsSettings();
        const float memory = std::clamp(settings.contactMemory, 0.0f, 0.02f);
        ps.mUseBodyPairContactCache = memory > 0.0f;
        ps.mBodyPairCacheMaxDeltaPositionSq = memory * memory;
        ps.mBodyPairCacheCosMaxDeltaRotationDiv2 = std::cos(0.5f * glm::radians(std::min(10.0f, 2.0f * memory / 0.001f)));
        m->system.SetPhysicsSettings(ps);
    }
}

// Jolt does all of it.
bool JoltWorld::supports(Feature) const { return true; }

JoltWorld::~JoltWorld() {
    for (auto& [id, v] : m->vehicles) {
        if (v.running) m->system.RemoveStepListener(v.constraint);
        m->system.RemoveConstraint(v.constraint);
    }
    m->vehicles.clear();
    m->cloth.reset();
    m->solidCharacters.mCharacters.clear();
    m->characters.clear();
    for (auto& [id, j] : m->joints) m->system.RemoveConstraint(j.c);
    m->joints.clear();
    for (auto& [id, rd] : m->ragdolls)
        for (auto& c : rd.joints) m->system.RemoveConstraint(c);
    m->ragdolls.clear();
    JPH::BodyIDVector ids;
    m->system.GetBodies(ids);
    m->kinematic.clear();
    m->rollers.balls.clear();
    for (JPH::BodyID id : ids) {
        m->bodies().RemoveBody(id);
        m->bodies().DestroyBody(id);
    }
}

namespace {
// Shapes from a BodyDesc's points, used by add() and by buildShape (any thread: nothing here touches a world).
JPH::ShapeRefC shapeFromSettings(const JPH::ShapeSettings& s) {
    JPH::ShapeSettings::ShapeResult r = s.Create();
    return r.HasError() ? nullptr : r.Get();
}
// A hull from points. Jolt's builder can give up on points it can't place within its tolerance (a big flat slab piece cut from voxels,
// ~1 mm by default); then again a little coarser, which changes the shape by at most that much (1 cm, then 5 cm).
JPH::ShapeRefC hullFromPoints(float hullRadius, float density, const std::vector<glm::vec3>& points, std::atomic<size_t>& built) {
    KHY_PROFILE_SCOPE("Jolt.hullBuild"); // also on the hull workers (their own zones)
    built.fetch_add(1, std::memory_order_relaxed);
    JPH::Array<JPH::Vec3> pts;
    pts.reserve(points.size());
    for (const glm::vec3& p : points) pts.push_back(toJ(p));
    for (const float tolerance : { 1.0e-3f, 1.0e-2f, 5.0e-2f }) {
        JPH::ConvexHullShapeSettings s(pts, std::clamp(hullRadius, 0.0f, 0.05f));
        s.mDensity = density;
        s.mHullTolerance = tolerance;
        if (JPH::ShapeRefC made = shapeFromSettings(s)) return made;
    }
    return nullptr;
}
JPH::ShapeRefC meshFromDesc(const RigidWorld::BodyDesc& d) {
    JPH::VertexList verts;
    verts.reserve(d.points.size());
    for (const glm::vec3& p : d.points) verts.push_back(JPH::Float3(p.x, p.y, p.z));
    JPH::IndexedTriangleList tris;
    for (size_t i = 0; i + 2 < d.indices.size(); i += 3) tris.push_back(JPH::IndexedTriangle(d.indices[i], d.indices[i + 1], d.indices[i + 2]));
    return shapeFromSettings(JPH::MeshShapeSettings(verts, tris));
}
// The cache key: the kind is part of it, so a moving body's hull and a static body's mesh never mix.
std::string sharedShapeKey(const RigidWorld::BodyDesc& d) {
    const bool dynamic = d.motion == RigidWorld::Motion::Dynamic;
    if (d.shape == RigidWorld::Shape::DistanceMap) return d.shareKey + (dynamic || d.clothOnly ? "#map" : "#mesh");
    if (d.shape == RigidWorld::Shape::Automatic) return d.shareKey + (dynamic ? "#auto" : "#mesh");
    const bool hull = d.shape == RigidWorld::Shape::ConvexHull || (dynamic && !d.exactMoving);
    return d.shareKey + (hull ? "#hull" : "#mesh");
}
} // namespace

RigidWorld::BodyId JoltWorld::add(const BodyDesc& d) {
    JPH::ShapeRefC shape;
    auto fromSettings = [&](const JPH::ShapeSettings& s) -> JPH::ShapeRefC { return shapeFromSettings(s); };
    auto hullOf = [&](const std::vector<glm::vec3>& points) -> JPH::ShapeRefC { return hullFromPoints(d.hullRadius, d.density, points, m->hullsBuilt); };
    const bool dynamic = d.motion == Motion::Dynamic;
    // A shared mesh or hull (BodyDesc::shareKey): built once, then reused by
    // every body that names the same key. The key says which kind it is, so a
    // moving body never gets a static one's triangle mesh.
    const bool shareable = !d.shareKey.empty() && (d.shape == Shape::Mesh || d.shape == Shape::ConvexHull || d.shape == Shape::DistanceMap || d.shape == Shape::Automatic);
    std::string sharedKey;
    if (shareable) {
        sharedKey = sharedShapeKey(d);
        if (auto it = m->sharedShapes.find(sharedKey); it != m->sharedShapes.end()) shape = it->second;
    }
    if (!shape) switch (d.shape) {
    case Shape::Box: {
        JPH::BoxShapeSettings s(toJ(glm::max(d.halfExtents, glm::vec3(0.01f))), std::min(0.05f, glm::min(glm::min(d.halfExtents.x, d.halfExtents.y), d.halfExtents.z) * 0.5f));
        s.mDensity = d.density;
        shape = fromSettings(s);
        break;
    }
    case Shape::Sphere: {
        JPH::SphereShapeSettings s(std::max(0.005f, d.radius));
        s.mDensity = d.density;
        shape = fromSettings(s);
        break;
    }
    case Shape::Capsule: {
        JPH::CapsuleShapeSettings s(std::max(0.005f, d.halfHeight), std::max(0.005f, d.radius));
        s.mDensity = d.density;
        shape = fromSettings(s);
        break;
    }
    case Shape::HeightField: {
        if (d.motion != Motion::Static || d.heightSamples < 4 || d.heights.size() != size_t(d.heightSamples) * d.heightSamples) return kNoBody;
        JPH::HeightFieldShapeSettings s(d.heights.data(), JPH::Vec3::sZero(), JPH::Vec3(d.heightSpacing, 1.0f, d.heightSpacing), d.heightSamples);
        s.mBlockSize = 4;
        s.mBitsPerSample = 8;
        shape = fromSettings(s);
        break;
    }
    case Shape::Automatic:
        if (dynamic && automaticShape(d.points, d.indices) == Shape::ConvexHull) {
            shape = hullOf(d.points);
            break;
        }
        [[fallthrough]]; // dents or holes, or standing still: as a DistanceMap body
    case Shape::DistanceMap:
        // Moving: its points and its distance map (JoltDistanceMap.h). Standing still a triangle mesh is exact already.
        // A body only cloth and hair see (a head, a mannequin's arm) takes the map as well: a cloth or hair point
        // reads the map once, where a triangle mesh has it walk a tree of triangles (hair on a bust: 4.0 ms a step
        // on the mesh, section 46).
        if (dynamic || (d.clothOnly && d.shape == Shape::DistanceMap && m->settings.mapClothOnFaces)) {
            if (d.scale != glm::vec3(1.0f)) return kNoBody;
            shape = makeJoltDistanceMap(d.points, d.indices, hullOf(d.points), d.mapCells, d.mapPointSpacing, d.density,
                                        JoltMapRules{m->settings.mapOnePlane, m->settings.mapGapRule, m->settings.mapClothOnFaces});
        } else {
            shape = meshFromDesc(d);
        }
        break;
    case Shape::Mesh:
        if (!dynamic || d.exactMoving) {
            shape = meshFromDesc(d);
            break;
        }
        [[fallthrough]]; // a moving triangle mesh can't collide robustly: use its hull
    case Shape::ConvexHull:
        if (d.hullKey) { // a piece's hull by its key (G468): the one it had in the whole, when that was built
            const std::vector<glm::vec3>* points = d.points.empty() && d.partRefs.size() == 1 && d.partRefs[0] ? d.partRefs[0] : &d.points;
            if (points->size() < 4) return kNoBody;
            const std::vector<const std::vector<glm::vec3>*> part{ points };
            const std::vector<uint64_t> key{ d.hullKey };
            prepareHulls(part, key, d.hullRadius, d.density);
            const auto it = m->keyedHulls.find(d.hullKey);
            if (it == m->keyedHulls.end() || !it->second.shape) return kNoBody;
            shape = it->second.shape;
            break;
        }
        shape = hullOf(d.points);
        break;
    case Shape::Compound: {
        // Up to 4096 parts: a street or a building in small pieces is one
        // body while it holds together (Jolt spends 12 bits of the
        // sub-shape id on it, of 32).
        const bool keyed = !d.partRefs.empty();
        const size_t count = keyed ? d.partRefs.size() : d.parts.size();
        if ((count == 0 && (keyed || d.primitives.empty())) || count + d.primitives.size() > 4096 || (keyed && (d.partKeys.size() != count || !d.primitives.empty())))
            return kNoBody;
        JPH::StaticCompoundShapeSettings s;
        const float radius = std::clamp(d.hullRadius, 0.0f, 0.05f);
        if (keyed) {
            for (size_t k = 0; k < count; ++k)
                if (!d.partRefs[k] || d.partRefs[k]->size() < 4) return kNoBody;
            // The hulls not made yet, made on worker threads when there are many (CB load time 2026-12-07: a base's wall
            // and house are hundreds of hulls, one after another on the main thread); kept by key for every later body.
            prepareHulls(d.partRefs, d.partKeys, d.hullRadius, d.density);
            for (size_t k = 0; k < count; ++k) {
                const auto it = m->keyedHulls.find(d.partKeys[k]);
                if (it == m->keyedHulls.end() || !it->second.shape) return kNoBody;
                s.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), it->second.shape.GetPtr());
            }
            shape = fromSettings(s);
            break;
        }
        if (m->partHulls.size() > Impl::kMaxPartHulls) m->partHulls.clear();
        for (const std::vector<glm::vec3>& part : d.parts) {
            if (part.size() < 4) return kNoBody;
            const uint64_t key = hash64(part.data(), part.size() * sizeof(glm::vec3), hash64(&radius, sizeof(radius), hash64(&d.density, sizeof(d.density))));
            JPH::ShapeRefC hull;
            for (auto [it, end] = m->partHulls.equal_range(key); it != end; ++it)
                if (it->second.radius == radius && it->second.density == d.density && it->second.points == part) {
                    hull = it->second.shape;
                    break;
                }
            if (!hull) {
                hull = hullOf(part);
                if (!hull) return kNoBody;
                m->partHulls.emplace(key, Impl::PartHull{ part, radius, d.density, hull });
            }
            s.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), hull.GetPtr());
        }
        // Boxes, balls and capsules placed in the body (BodyDesc::primitives): each its own Jolt shape, no hull.
        for (const BodyDesc::Primitive& p : d.primitives) {
            JPH::ShapeRefC part;
            if (p.shape == Shape::Box) {
                const glm::vec3 half = glm::max(p.halfExtents, glm::vec3(0.01f));
                JPH::BoxShapeSettings b(toJ(half), std::min(0.05f, 0.5f * glm::min(glm::min(half.x, half.y), half.z)));
                b.mDensity = d.density;
                part = fromSettings(b);
            } else if (p.shape == Shape::Sphere) {
                JPH::SphereShapeSettings b(std::max(0.005f, p.radius));
                b.mDensity = d.density;
                part = fromSettings(b);
            } else if (p.shape == Shape::Capsule) {
                JPH::CapsuleShapeSettings b(std::max(0.005f, p.halfHeight), std::max(0.005f, p.radius));
                b.mDensity = d.density;
                part = fromSettings(b);
            }
            if (!part) return kNoBody;
            s.AddShape(toJ(p.centre), toJ(glm::normalize(p.rotation)), part.GetPtr());
        }
        shape = fromSettings(s);
        break;
    }
    }
    if (!shape) return kNoBody;
    if (shareable) m->sharedShapes.emplace(sharedKey, shape);
    if (d.scale != glm::vec3(1.0f)) {
        // Scale on top of the (possibly shared) shape: no copy of its triangles.
        if (!shape->IsValidScale(toJ(d.scale))) return kNoBody;
        shape = fromSettings(JPH::ScaledShapeSettings(shape, toJ(d.scale)));
        if (!shape) return kNoBody;
    }
    const JPH::EMotionType motion = d.motion == Motion::Static ? JPH::EMotionType::Static
                                    : d.motion == Motion::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
    // A cloth-only collider moves only when told to (nothing else can push it).
    const JPH::EMotionType bodyMotion = d.clothOnly && motion == JPH::EMotionType::Dynamic ? JPH::EMotionType::Kinematic : motion;
    const JPH::ObjectLayer layer = d.clothOnly                      ? Layers::kClothCollider
                                   : d.motion == Motion::Static      ? Layers::kStatic
                                   : d.debris                         ? Layers::kDebris
                                                                     : Layers::kMoving;
    JPH::BodyCreationSettings bcs(shape, toJR(d.position), toJ(glm::normalize(d.rotation)), bodyMotion, layer);
    bcs.mFriction = d.friction;
    bcs.mRestitution = d.restitution;
    bcs.mAngularDamping = d.spinLoss >= 0.0f ? d.spinLoss : (dynamic && d.shape == Shape::Sphere ? 2.0f : 0.05f);
    bcs.mGravityFactor = d.gravity;
    bcs.mLinearVelocity = toJ(d.velocity);
    bcs.mAngularVelocity = toJ(d.angularVelocity);
    bcs.mUserData = d.material;
    // Collision layers: only bodies that leave the defaults carry the filter, so everything else costs what it did.
    if ((d.layers != 1u || d.collidesWith != ~0u) && !m->layerFilter) m->layerFilter = makeJoltLayerFilter();
    if (d.layers != 1u || d.collidesWith != ~0u)
        bcs.mCollisionGroup = JPH::CollisionGroup(m->layerFilter, static_cast<JPH::CollisionGroup::GroupID>(d.layers),
                                                  static_cast<JPH::CollisionGroup::SubGroupID>(d.collidesWith));
    if (bodyMotion == JPH::EMotionType::Dynamic) bcs.mMotionQuality = JPH::EMotionQuality::LinearCast; // no tunnelling for fast rocks
    if (dynamic && d.exactMoving && d.shape == Shape::Mesh) {
        // A moving mesh has no volume of its own to Jolt: mass and inertia from its hull.
        const JPH::ShapeRefC hull = hullOf(d.points);
        if (!hull) return kNoBody;
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        bcs.mMassPropertiesOverride = hull->GetMassProperties();
        if (d.mass > 0.0f) bcs.mMassPropertiesOverride.ScaleToMass(d.mass);
    } else if (d.mass > 0.0f && dynamic && !d.clothOnly) {
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bcs.mMassPropertiesOverride.mMass = d.mass;
    }
    if (bodyMotion == JPH::EMotionType::Kinematic && bcs.mOverrideMassProperties == JPH::EOverrideMassProperties::CalculateMassAndInertia &&
        bcs.GetShape()->GetMassProperties().mMass <= 0.0f) {
        // A kinematic triangle mesh (a body's hit pieces, BonePieceColliders) has no mass of its own, and Jolt wants one for
        // anything that moves even though nothing pushes it: 1 kg and a unit inertia, never used.
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        bcs.mMassPropertiesOverride.mMass = 1.0f;
        bcs.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
    }
    JPH::BodyID id = m->bodies().CreateAndAddBody(bcs, d.motion == Motion::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (!id.IsInvalid() && dynamic && d.shape == Shape::Sphere) {
        if (!m->rollersListening) {
            m->system.AddStepListener(&m->rollers);
            m->rollersListening = true;
        }
        m->rollers.balls.push_back(id);
    }
    if (!id.IsInvalid() && m->settings.stillPartsRest && bodyMotion == JPH::EMotionType::Dynamic && (layer == Layers::kMoving || layer == Layers::kDebris))
        m->loose.insert(id.GetIndexAndSequenceNumber());
    return id.IsInvalid() ? kNoBody : id.GetIndexAndSequenceNumber();
}

void JoltWorld::setStepsPerFrame(int steps) { m->settings.stepsPerFrame = std::clamp(steps, 0, 8); }
int JoltWorld::stepsPerFrame() const { return std::max(1, m->settings.stepsPerFrame); }

void JoltWorld::setOverlapAllowed(float metres) {
    JPH::PhysicsSettings ps = m->system.GetPhysicsSettings();
    ps.mPenetrationSlop = std::clamp(metres, 0.0f, 0.05f);
    m->system.SetPhysicsSettings(ps);
    m->settings.overlapAllowed = ps.mPenetrationSlop;
}
float JoltWorld::overlapAllowed() const { return m->system.GetPhysicsSettings().mPenetrationSlop; }
void JoltWorld::setPushOutSpeed(float metresPerSecond) {
    if (m->pushOutEnv >= 0.0f) return; // KHY_PUSH_OUT_SPEED wins (an A/B run)
    m->settings.pushOutSpeed = std::clamp(metresPerSecond, 0.0f, 100.0f);
}
float JoltWorld::pushOutSpeed() const { return m->settings.pushOutSpeed; }
std::vector<RigidWorld::DeepOverlap> JoltWorld::takeDeepOverlaps() {
    std::vector<DeepOverlap> out;
    {
        std::lock_guard<std::mutex> lock(m->contactMutex);
        out.swap(m->deepOverlaps);
    }
    // The workers finish in any order: sorted, the same run names them in the same order.
    std::sort(out.begin(), out.end(), [](const DeepOverlap& x, const DeepOverlap& y) { return x.a != y.a ? x.a < y.a : x.b < y.b; });
    return out;
}
void JoltWorld::setCrumbsTouchCrumbs(bool touch) {
    m->settings.crumbsTouchCrumbs = touch;
    // Pairs already touching keep their contact until they part; new pairs follow the rule from the next step.
    m->objectPairs.crumbsTouchCrumbs = m->crumbsEnv >= 0 ? m->crumbsEnv == 1 : touch;
}
bool JoltWorld::crumbsTouchCrumbs() const { return m->objectPairs.crumbsTouchCrumbs.load(std::memory_order_relaxed); }
void JoltWorld::setSolverRounds(int speed, int push) {
    if (speed <= 0 && push <= 0) return;
    JPH::PhysicsSettings ps = m->system.GetPhysicsSettings();
    if (speed > 0) ps.mNumVelocitySteps = JPH::uint(std::clamp(speed, 2, 64));
    if (push > 0) ps.mNumPositionSteps = JPH::uint(std::clamp(push, 1, 32));
    m->system.SetPhysicsSettings(ps);
}
int JoltWorld::solverSpeedRounds() const { return int(m->system.GetPhysicsSettings().mNumVelocitySteps); }
int JoltWorld::solverPushRounds() const { return int(m->system.GetPhysicsSettings().mNumPositionSteps); }

bool JoltWorld::dent(BodyId body, const glm::vec3& centre, float radius) {
    const JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return false;
    const JPH::Body* b = m->system.GetBodyLockInterfaceNoLock().TryGetBody(id); // between steps, from the thread that steps
    if (!b || !isJoltDistanceMap(b->GetShape()) || b->GetShape()->GetRefCount() != 1) return false;
    const JPH::Vec3 local = b->GetCenterOfMassTransform().InversedRotationTranslation() * toJR(centre);
    if (!joltMapDent(b->GetShape(), toG(local), radius)) return false;
    // What rested on the spot rests on something else now.
    JPH::AABox box = b->GetWorldSpaceBounds();
    box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
    m->letGoIn(box);
    m->bodies().ActivateBodiesInAABox(box, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQueryDebris), m->system.GetDefaultLayerFilter(Layers::kQueryDebris));
    return true;
}

bool JoltWorld::touchView(BodyId body, std::vector<RigidWorld::TouchViewPoint>& out) const {
    out.clear();
    const JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return false;
    const JPH::BodyLockInterface& locks = m->system.GetBodyLockInterfaceNoLock(); // between steps, from the thread that steps
    const JPH::Body* a = locks.TryGetBody(id);
    if (!a || !isJoltDistanceMap(a->GetShape())) return false;
    std::vector<JoltTouchViewPoint> points;
    const float seconds = m->mapLookAhead.stepSeconds;
    const float reach = m->system.GetPhysicsSettings().mSpeculativeContactDistance;
    JPH::AABox box = a->GetWorldSpaceBounds();
    box.ExpandBy(JPH::Vec3::sReplicate(reach + a->GetLinearVelocity().Length() * seconds));
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
    m->system.GetBroadPhaseQuery().CollideAABox(box, hits, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQueryDebris), m->system.GetDefaultLayerFilter(Layers::kQueryDebris));
    const JPH::Mat44 comA = a->GetCenterOfMassTransform().ToMat44();
    for (const JPH::BodyID& other : hits.mHits) {
        if (other == id) continue;
        const JPH::Body* b = locks.TryGetBody(other);
        if (!b || !isJoltDistanceMap(b->GetShape())) continue;
        joltMapTouchView(a->GetShape(), comA, toG(a->GetLinearVelocity()), toG(a->GetAngularVelocity()), b->GetShape(), b->GetCenterOfMassTransform().ToMat44(),
                         toG(b->GetLinearVelocity()), toG(b->GetAngularVelocity()), seconds, reach, points);
    }
    if (points.empty()) // nothing exact near it: every point skipped, at its place
        joltMapTouchView(a->GetShape(), comA, glm::vec3(0.0f), glm::vec3(0.0f), a->GetShape(), JPH::Mat44::sTranslation(JPH::Vec3(1e6f, 0.0f, 0.0f)), glm::vec3(0.0f), glm::vec3(0.0f), seconds, reach, points);
    out.resize(points.size());
    for (size_t i = 0; i < points.size(); ++i) out[i] = {points[i].at, points[i].out, points[i].gap, static_cast<RigidWorld::TouchViewPoint::State>(points[i].state)};
    return true;
}
size_t JoltWorld::heldBodyCount() const { return m->held.size(); }
size_t JoltWorld::sharedShapeCount() const { return m->sharedShapes.size(); }
size_t JoltWorld::partHullCount() const { return m->partHulls.size() + m->keyedHulls.size(); }
size_t JoltWorld::hullBuildCount() const { return m->hullsBuilt.load(std::memory_order_relaxed); }

size_t JoltWorld::prepareHulls(const std::vector<const std::vector<glm::vec3>*>& parts, const std::vector<uint64_t>& keys, float hullRadius, float density) {
    KHY_PROFILE_SCOPE("Jolt.prepareHulls");
    if (parts.size() != keys.size()) return 0;
    const float radius = std::clamp(hullRadius, 0.0f, 0.05f);
    if (m->keyedHulls.size() > Impl::kMaxPartHulls) m->keyedHulls.clear();
    std::vector<size_t> missing;
    for (size_t k = 0; k < parts.size(); ++k) {
        if (!parts[k] || parts[k]->size() < 4) continue;
        const auto it = m->keyedHulls.find(keys[k]);
        if (it == m->keyedHulls.end() || !it->second.shape || it->second.radius != radius || it->second.density != density) missing.push_back(k);
    }
    if (missing.empty()) return 0;
    std::vector<JPH::ShapeRefC> made(missing.size());
    std::atomic<size_t> next{ 0 };
    auto work = [&] {
        for (size_t i = next++; i < missing.size(); i = next++) made[i] = hullFromPoints(radius, density, *parts[missing[i]], m->hullsBuilt);
    };
    // Threads only when there are many (starting one costs about what a few hulls do).
    const size_t hw = std::max(1u, std::thread::hardware_concurrency());
    const size_t threads = std::min<size_t>(missing.size() / 32, hw > 1 ? hw - 1 : 1);
    std::vector<std::thread> pool;
    for (size_t t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
    size_t built = 0;
    for (size_t i = 0; i < missing.size(); ++i) {
        if (!made[i]) { // Jolt gave up on these points: the body that asks for it gets none, as before
            m->keyedHulls.erase(keys[missing[i]]);
            continue;
        }
        Impl::KeyedHull& known = m->keyedHulls[keys[missing[i]]];
        known.shape = std::move(made[i]);
        known.radius = radius;
        known.density = density;
        ++built;
    }
    return built;
}

bool JoltWorld::hasSharedShape(const BodyDesc& d) const {
    if (d.shareKey.empty() || (d.shape != Shape::Mesh && d.shape != Shape::ConvexHull)) return false;
    return m->sharedShapes.count(sharedShapeKey(d)) != 0;
}

std::shared_ptr<const void> JoltWorld::buildShape(const BodyDesc& d) const {
    if (d.shareKey.empty() || (d.shape != Shape::Mesh && d.shape != Shape::ConvexHull) || d.points.empty()) return nullptr;
    const bool hull = d.shape == Shape::ConvexHull || (d.motion == Motion::Dynamic && !d.exactMoving);
    JPH::ShapeRefC shape = hull ? hullFromPoints(d.hullRadius, d.density, d.points, m->hullsBuilt) : meshFromDesc(d);
    if (!shape) return nullptr;
    return std::make_shared<JPH::ShapeRefC>(std::move(shape)); // a shared_ptr<const void> to the reference: the Jolt shape counts its own users
}

bool JoltWorld::adoptShape(const BodyDesc& d, const std::shared_ptr<const void>& shape) {
    if (!shape || d.shareKey.empty() || (d.shape != Shape::Mesh && d.shape != Shape::ConvexHull)) return false;
    return m->sharedShapes.emplace(sharedShapeKey(d), *static_cast<const JPH::ShapeRefC*>(shape.get())).second;
}

void JoltWorld::forgetSharedShapes() { m->sharedShapes.clear(); }

void JoltWorld::optimizeBroadPhase() { m->system.OptimizeBroadPhase(); }

// Where a body's neighbours may rest on it: a slab over its top, 5 cm wider and up to 5 cm above it (from a third of its
// height down, for things lying in a hollow of it). Jolt does not wake what lay on a body that is removed, so a sleeping
// piece stayed asleep in mid-air once what held it was gone (Kees 2026-12-03, KD: "small pieces stay hanging in the
// air"). remove() wakes everything in that slab after the body is gone; what is still held falls asleep again. A
// breakable that splits uses removeWithoutWaking(), which does not: its pieces take the same place and wake what they touch,
// and waking the neighbours at every split kept a hammered street about a tenth more awake (Demolition test).
static JPH::AABox restedOn(JoltWorld::Impl& w, JPH::BodyID id) {
    const JPH::Body* b = w.system.GetBodyLockInterfaceNoLock().TryGetBody(id); // between steps, from the thread that steps
    if (!b) return {};
    const JPH::AABox bounds = b->GetWorldSpaceBounds();
    const float height = bounds.mMax.GetY() - bounds.mMin.GetY();
    JPH::Vec3 lo = bounds.mMin - JPH::Vec3(0.05f, 0.0f, 0.05f), hi = bounds.mMax + JPH::Vec3::sReplicate(0.05f);
    lo.SetY(bounds.mMax.GetY() - height / 3.0f);
    return JPH::AABox(lo, hi);
}

static void wakeIn(JoltWorld::Impl& w, const JPH::AABox& box) {
    if (!box.IsValid()) return;
    w.bodies().ActivateBodiesInAABox(box, w.system.GetDefaultBroadPhaseLayerFilter(Layers::kQueryDebris), w.system.GetDefaultLayerFilter(Layers::kQueryDebris));
}

void JoltWorld::remove(BodyId body) {
    JPH::BodyID id(body);
    if (body != kNoBody && m->takenOut.count(body)) return removeWithoutWaking(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    const JPH::AABox around = restedOn(*m, id);
    removeWithoutWaking(body);
    wakeIn(*m, around);
}

void JoltWorld::Impl::runVehicle(Vehicle& v) {
    const bool run = !v.parked && !v.out;
    if (run == v.running) return;
    v.running = run;
    v.constraint->SetEnabled(run); // off: the solver skips it, and it keeps nothing awake
    if (run) system.AddStepListener(v.constraint);
    else system.RemoveStepListener(v.constraint); // no wheel casts, engine or gearbox each step
}

// The joints and the vehicle of a body taken out of the world (setInWorld) wait, and go on when it is back.
void JoltWorld::Impl::holdAttached(BodyId body, bool in) {
    for (auto& [id, j] : joints)
        if (j.a == body || j.b == body) j.c->SetEnabled(!takenOut.count(j.a) && !takenOut.count(j.b));
    for (auto& [id, v] : vehicles)
        if (v.body == body) {
            v.out = !in;
            runVehicle(v);
        }
}

bool JoltWorld::setInWorld(BodyId body, bool in) {
    const JPH::BodyID id(body);
    if (body == kNoBody) return false;
    if (in) {
        if (!m->takenOut.erase(body)) return false;
        m->bodies().AddBody(id, JPH::EActivation::DontActivate);
        m->holdAttached(body, true);
        wakeIn(*m, restedOn(*m, id));
        return true;
    }
    if (!m->bodies().IsAdded(id)) return false;
    const JPH::AABox around = restedOn(*m, id);
    // What works on the body by itself stops with it: the step took a joint or a car whose body was out into Jolt's
    // broad phase, where the body no longer is, and the program stopped (code review R15).
    if (!m->loadedIn.empty() || !m->loads.empty()) m->forgetLoaded(id); // what it carried lies loose
    m->kinematic.forget(body);
    if (m->settings.stillPartsRest) m->letGoAround(id);
    m->bodies().RemoveBody(id);
    m->takenOut.insert(body);
    m->holdAttached(body, false);
    wakeIn(*m, around);
    return true;
}

void JoltWorld::removeWithoutWaking(BodyId body) {
    JPH::BodyID id(body);
    if (body == kNoBody || (!m->takenOut.erase(body) && !m->bodies().IsAdded(id))) return;
    if (!m->loadedIn.empty() || !m->loads.empty()) m->forgetLoaded(id);
    if (!m->joints.empty()) m->removeJointsOf(body);
    m->kinematic.forget(body);
    if (!m->rollers.balls.empty()) m->rollers.forget(id);
    if (m->settings.stillPartsRest) {
        m->letGoAround(id);
        m->forgetLoose(id);
    }
    m->bodies().RemoveBody(id);
    m->bodies().DestroyBody(id);
}

void JoltWorld::remove(std::span<const BodyId> bodies) {
    JPH::BodyIDVector ids;
    ids.reserve(bodies.size());
    for (BodyId body : bodies) {
        JPH::BodyID id(body);
        if (body != kNoBody && m->takenOut.count(body)) {
            removeWithoutWaking(body); // out of the world nothing rests on it, but its joints go with it
            continue;
        }
        if (body == kNoBody || !m->bodies().IsAdded(id)) continue;
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    if (ids.empty()) return;
    if (!m->loadedIn.empty() || !m->loads.empty())
        for (const JPH::BodyID& id : ids) m->forgetLoaded(id);
    if (!m->joints.empty())
        for (const JPH::BodyID& id : ids) m->removeJointsOf(id.GetIndexAndSequenceNumber());
    if (!m->rollers.balls.empty()) // ids is sorted
        std::erase_if(m->rollers.balls, [&ids](const JPH::BodyID& ball) { return std::binary_search(ids.begin(), ids.end(), ball); });
    if (m->settings.stillPartsRest)
        for (const JPH::BodyID& id : ids) {
            m->letGoAround(id);
            m->forgetLoose(id);
        }
    std::vector<JPH::AABox> around;
    around.reserve(ids.size());
    for (const JPH::BodyID& id : ids) around.push_back(restedOn(*m, id));
    m->bodies().RemoveBodies(ids.data(), static_cast<int>(ids.size()));
    m->bodies().DestroyBodies(ids.data(), static_cast<int>(ids.size()));
    for (const JPH::AABox& box : around) wakeIn(*m, box);
}

// Rigid bodies only: characters' cloth colliders and the cloth itself aren't counted.
uint64_t JoltWorld::stateHash() const {
    JPH::BodyIDVector ids;
    m->system.GetBodies(ids);
    std::sort(ids.begin(), ids.end(), [](const JPH::BodyID& a, const JPH::BodyID& b) { return a.GetIndex() < b.GetIndex(); });
    struct State {
        uint32_t id;
        glm::vec3 position;
        glm::quat rotation;
        glm::vec3 velocity, spin;
    };
    uint64_t h = hash64("khy.rigid", 9);
    for (const JPH::BodyID& id : ids) {
        if (m->bodies().GetMotionType(id) == JPH::EMotionType::Static) continue;
        State s{};
        s.id = id.GetIndexAndSequenceNumber();
        s.position = toG(m->bodies().GetPosition(id));
        s.rotation = toG(m->bodies().GetRotation(id));
        s.velocity = toG(m->bodies().GetLinearVelocity(id));
        s.spin = toG(m->bodies().GetAngularVelocity(id));
        h = hash64(&s, sizeof s, h);
    }
    return h;
}

size_t JoltWorld::bodyCount() const { return m->system.GetNumBodies() - m->characters.size() - (m->cloth ? m->cloth->count() : 0); }
size_t JoltWorld::staticTriangles(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, size_t maxTriangles) const {
    JPH::BodyIDVector ids;
    m->system.GetBodies(ids);
    size_t added = 0;
    constexpr int kBatch = 256;
    std::vector<JPH::Float3> tri(size_t(kBatch) * 3);
    for (const JPH::BodyID& id : ids) {
        if (added >= maxTriangles) break;
        JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), id);
        if (!lock.Succeeded()) continue;
        const JPH::Body& body = lock.GetBody();
        if (!body.IsStatic() || body.IsSensor() || body.GetObjectLayer() != Layers::kStatic) continue;
        // A compound shape (a house made of boxes) cannot give its triangles itself: Jolt asserts. Its parts can, each with
        // its own place, so the body is split into them first (a plain shape comes back as itself).
        JPH::AllHitCollisionCollector<JPH::TransformedShapeCollector> parts;
        body.GetTransformedShape().CollectTransformedShapes(JPH::AABox::sBiggest(), parts);
        for (const JPH::TransformedShape& part : parts.mHits) {
            if (added >= maxTriangles) break;
            const JPH::Shape* shape = part.mShape;
            JPH::Shape::GetTrianglesContext ctx;
            shape->GetTrianglesStart(ctx, JPH::AABox::sBiggest(), part.mShapePositionCOM, part.mShapeRotation, part.GetShapeScale());
            for (;;) {
                const int n = shape->GetTrianglesNext(ctx, kBatch, tri.data());
                if (n <= 0) break;
                for (int t = 0; t < n && added < maxTriangles; ++t, ++added) {
                    const uint32_t base = uint32_t(vertices.size());
                    for (int k = 0; k < 3; ++k) {
                        const JPH::Float3& f = tri[size_t(t) * 3 + size_t(k)];
                        vertices.push_back({ f.x, f.y, f.z });
                    }
                    indices.insert(indices.end(), { base, base + 1, base + 2 });
                }
                if (added >= maxTriangles) break;
            }
        }
    }
    return added;
}

std::vector<RigidWorld::BodyId> JoltWorld::activeBodies() const {
    JPH::BodyIDVector ids;
    m->system.GetActiveBodies(JPH::EBodyType::RigidBody, ids);
    std::vector<BodyId> out;
    out.reserve(ids.size());
    for (const JPH::BodyID& id : ids) out.push_back(id.GetIndexAndSequenceNumber());
    return out;
}

size_t JoltWorld::activeBodyCount() const { return m->system.GetNumActiveBodies(JPH::EBodyType::RigidBody); }
glm::vec3 JoltWorld::gravity() const { return m->settings.gravity; }
bool JoltWorld::isActive(BodyId body) const { return m->bodies().IsActive(JPH::BodyID(body)); }
bool JoltWorld::exists(BodyId body) const { return body != kNoBody && m->bodies().IsAdded(JPH::BodyID(body)); }

glm::vec3 JoltWorld::position(BodyId body) const {
    JPH::RVec3 p = m->bodies().GetPosition(JPH::BodyID(body));
    return glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
}
glm::quat JoltWorld::rotation(BodyId body) const { return toG(m->bodies().GetRotation(JPH::BodyID(body))); }
glm::mat4 JoltWorld::transform(BodyId body) const {
    return glm::translate(glm::mat4(1.0f), position(body)) * glm::mat4_cast(rotation(body));
}
glm::vec3 JoltWorld::velocity(BodyId body) const { return toG(m->bodies().GetLinearVelocity(JPH::BodyID(body))); }
glm::vec3 JoltWorld::pointVelocity(BodyId body, const glm::vec3& worldPoint) const {
    return toG(m->bodies().GetPointVelocity(JPH::BodyID(body), toJR(worldPoint)));
}
glm::vec3 JoltWorld::centerOfMass(BodyId body) const {
    const JPH::RVec3 p = m->bodies().GetCenterOfMassPosition(JPH::BodyID(body));
    return glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
}
namespace {
// The body a query's `accept` is being asked about on this thread, and its world's held flags (they tell worlds apart).
// The query holds that body's lock, and locking it once more on the same thread is not allowed (it can hang).
struct AskedBody {
    const JPH::Body* body = nullptr;
    const std::vector<uint8_t>* world = nullptr;
};
thread_local AskedBody t_asked;
struct AskedEnds {
    AskedEnds() = default;
    AskedEnds(const AskedEnds&) = delete;
    AskedEnds& operator=(const AskedEnds&) = delete;
    ~AskedEnds() { t_asked = {}; }
};
} // namespace

float JoltWorld::mass(BodyId body) const {
    const auto massOf = [this](const JPH::Body& b) {
        if (!b.IsDynamic() && !m->isHeld(b.GetID())) return 0.0f; // a held body weighs what it did
        const float inv = b.GetMotionProperties()->GetInverseMassUnchecked();
        return inv > 0.0f ? 1.0f / inv : 0.0f;
    };
    if (t_asked.body && t_asked.world == &m->heldFlag && t_asked.body->GetID() == JPH::BodyID(body)) return massOf(*t_asked.body);
    JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), JPH::BodyID(body));
    return lock.Succeeded() ? massOf(lock.GetBody()) : 0.0f;
}
void JoltWorld::setVelocity(BodyId body, const glm::vec3& v) {
    if (!exists(body)) return; // taken out (setInWorld), it would be woken without being in the world
    m->unhold(body);
    if (v != glm::vec3(0.0f)) m->noteWake(body, "setVelocity");
    m->bodies().SetLinearVelocity(JPH::BodyID(body), toJ(v));
}
glm::vec3 JoltWorld::angularVelocity(BodyId body) const { return toG(m->bodies().GetAngularVelocity(JPH::BodyID(body))); }
void JoltWorld::setAngularVelocity(BodyId body, const glm::vec3& w) {
    if (!exists(body)) return;
    m->unhold(body);
    if (w != glm::vec3(0.0f)) m->noteWake(body, "setAngularVelocity");
    m->bodies().SetAngularVelocity(JPH::BodyID(body), toJ(w));
}
void JoltWorld::sleep(BodyId body) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    m->unhold(body);
    m->bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    m->bodies().DeactivateBody(id);
}
void JoltWorld::addImpulse(BodyId body, const glm::vec3& impulse, const glm::vec3& point) {
    if (!exists(body)) return;
    m->unhold(body);
    m->noteWake(body, "addImpulse");
    m->bodies().AddImpulse(JPH::BodyID(body), toJ(impulse), toJR(point));
}
void JoltWorld::addVelocity(BodyId body, const glm::vec3& dv) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    m->unhold(body);
    m->bodies().AddLinearVelocity(id, toJ(dv));
}
// Only the target is kept: step() moves the body over the physics step (khy/KinematicDriver.h, task 218-15). Moving it here with the
// caller's frame dt made it too fast above 60 fps, where no step runs between two calls.
void JoltWorld::moveKinematic(BodyId body, const glm::vec3& position, const glm::quat& rotation, float dt) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    m->unhold(body);
    m->kinematic.set(body, position, rotation, dt);
}
void JoltWorld::setMotion(BodyId body, Motion motion) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id) || motion == Motion::Static) return;
    m->unhold(body);
    if (m->bodies().GetMotionType(id) == JPH::EMotionType::Static) return; // static bodies stay static (Jolt needs them created movable)
    m->noteWake(body, "setMotion");
    m->bodies().SetMotionType(id, motion == Motion::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic, JPH::EActivation::Activate);
}
void JoltWorld::setDebris(BodyId body, bool debris) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    const JPH::ObjectLayer layer = m->bodies().GetObjectLayer(id);
    if (layer != Layers::kMoving && layer != Layers::kDebris) return; // static, cloth and its colliders keep theirs
    if ((layer == Layers::kDebris) == debris) return;
    m->bodies().SetObjectLayer(id, debris ? Layers::kDebris : Layers::kMoving);
}
bool JoltWorld::isDebris(BodyId body) const {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return false;
    return m->bodies().GetObjectLayer(id) == Layers::kDebris;
}
RigidWorld::Surface JoltWorld::surface(BodyId body) const {
    Surface out;
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return out;
    JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), id);
    if (!lock.Succeeded()) return out;
    const JPH::Body& b = lock.GetBody();
    out.friction = b.GetFriction();
    out.restitution = b.GetRestitution();
    out.material = static_cast<uint32_t>(b.GetUserData());
    // Layers live in the collision group, but only when it is the layer filter's (a ragdoll's group is its own).
    const JPH::CollisionGroup& g = b.GetCollisionGroup();
    if (m->layerFilter && g.GetGroupFilter() == m->layerFilter.GetPtr()) {
        out.layers = static_cast<uint32_t>(g.GetGroupID());
        out.collidesWith = static_cast<uint32_t>(g.GetSubGroupID());
    }
    return out;
}
void JoltWorld::setSurface(BodyId body, const Surface& s) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    // G984 round 3: woken only when something changed. A caller that sets the same surface each frame (the prefab
    // copies' layers are put back every update when they read back otherwise) kept the body and all it touches awake.
    // A body in a group of its own (a ragdoll's) keeps it, so its layers are no change either: such a body read back the
    // defaults, was given its layers again each frame, and stayed awake.
    const Surface was = surface(body);
    bool ownGroup = false;
    {
        JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), id);
        if (lock.Succeeded()) {
            const JPH::GroupFilter* f = lock.GetBody().GetCollisionGroup().GetGroupFilter();
            ownGroup = f && !(m->layerFilter && f == m->layerFilter.GetPtr());
        }
    }
    const bool same = was.friction == std::max(0.0f, s.friction) && was.restitution == std::clamp(s.restitution, 0.0f, 1.0f) &&
                      was.material == s.material && (ownGroup || (was.layers == s.layers && was.collidesWith == s.collidesWith));
    {
        JPH::BodyLockWrite lock(m->system.GetBodyLockInterface(), id);
        if (!lock.Succeeded()) return;
        JPH::Body& b = lock.GetBody();
        b.SetFriction(std::max(0.0f, s.friction));
        b.SetRestitution(std::clamp(s.restitution, 0.0f, 1.0f));
        b.SetUserData(s.material);
        const JPH::CollisionGroup& g = b.GetCollisionGroup();
        const bool ours = !g.GetGroupFilter() || (m->layerFilter && g.GetGroupFilter() == m->layerFilter.GetPtr());
        if (ours) { // a ragdoll limb keeps its own group
            if (s.layers == 1u && s.collidesWith == ~0u) b.SetCollisionGroup(JPH::CollisionGroup());
            else {
                if (!m->layerFilter) m->layerFilter = makeJoltLayerFilter();
                b.SetCollisionGroup(JPH::CollisionGroup(m->layerFilter, static_cast<JPH::CollisionGroup::GroupID>(s.layers),
                                                        static_cast<JPH::CollisionGroup::SubGroupID>(s.collidesWith)));
            }
        }
    }
    if (same) return;
    m->noteWake(body, "setSurface");
    m->bodies().ActivateBody(id); // a sleeping body feels its new surface at once
}
void JoltWorld::setTransform(BodyId body, const glm::vec3& position, const glm::quat& rotation) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return;
    m->letGoAround(id); // also when it was not held itself: what stood on it must fall
    m->noteWake(body, "setTransform");
    m->bodies().SetPositionAndRotation(id, toJR(position), toJ(glm::normalize(rotation)), JPH::EActivation::Activate);
}

bool JoltWorld::setBoxHalfExtents(BodyId body, const glm::vec3& halfExtents) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return false;
    const JPH::Shape* old = m->bodies().GetShape(id);
    if (old->GetSubType() != JPH::EShapeSubType::Box) return false;
    const JPH::Vec3 was = static_cast<const JPH::BoxShape*>(old)->GetHalfExtent();
    const glm::vec3 half = glm::max(halfExtents, glm::vec3(0.01f));
    JPH::BoxShapeSettings settings(toJ(half), std::min(0.05f, glm::min(glm::min(half.x, half.y), half.z) * 0.5f));
    const float volume = 8.0f * was.GetX() * was.GetY() * was.GetZ();
    if (volume > 1e-9f) settings.mDensity = old->GetMassProperties().mMass / volume; // the same stuff, more or less of it
    const JPH::ShapeSettings::ShapeResult made = settings.Create();
    if (made.HasError()) return false;
    m->bodies().SetShape(id, made.Get(), /*inUpdateMassProperties=*/true, JPH::EActivation::Activate);
    return true;
}

bool JoltWorld::setSphereRadius(BodyId body, float radius) {
    JPH::BodyID id(body);
    if (body == kNoBody || !m->bodies().IsAdded(id)) return false;
    const JPH::Shape* old = m->bodies().GetShape(id);
    if (old->GetSubType() != JPH::EShapeSubType::Sphere) return false;
    const float was = static_cast<const JPH::SphereShape*>(old)->GetRadius();
    JPH::SphereShapeSettings settings(std::max(0.005f, radius));
    const float volume = 4.18879f * was * was * was;
    if (volume > 1e-9f) settings.mDensity = old->GetMassProperties().mMass / volume;
    const JPH::ShapeSettings::ShapeResult made = settings.Create();
    if (made.HasError()) return false;
    m->bodies().SetShape(id, made.Get(), /*inUpdateMassProperties=*/true, JPH::EActivation::Activate);
    return true;
}

void JoltWorld::bodiesInBox(const glm::vec3& min, const glm::vec3& max, std::vector<BodyBox>& out, bool withDebris) const {
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
    const JPH::ObjectLayer asks = withDebris ? Layers::kQueryDebris : Layers::kQuery;
    m->system.GetBroadPhaseQuery().CollideAABox(JPH::AABox(toJ(min), toJ(max)), hits, m->system.GetDefaultBroadPhaseLayerFilter(asks),
                                                m->system.GetDefaultLayerFilter(asks));
    for (const JPH::BodyID& id : hits.mHits) {
        JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), id);
        if (!lock.Succeeded()) continue;
        const JPH::Body& b = lock.GetBody();
        const JPH::Shape* shape = b.GetShape();
        if (shape->GetSubType() == JPH::EShapeSubType::Mesh) continue;
        BodyBox box;
        box.id = id.GetIndexAndSequenceNumber();
        box.motion = b.IsStatic() ? Motion::Static : b.IsKinematic() && !m->isHeld(id) ? Motion::Kinematic : Motion::Dynamic;
        box.rotation = toG(b.GetRotation());
        if (shape->GetSubType() == JPH::EShapeSubType::Box) {
            box.center = toG(JPH::Vec3(b.GetCenterOfMassPosition()));
            box.halfExtents = toG(static_cast<const JPH::BoxShape*>(shape)->GetHalfExtent());
        } else {
            const JPH::AABox local = shape->GetLocalBounds();
            box.center = toG(JPH::Vec3(b.GetCenterOfMassTransform() * local.GetCenter()));
            box.halfExtents = toG(local.GetExtent());
        }
        if (box.motion == Motion::Dynamic) {
            box.velocity = toG(b.GetLinearVelocity());
            box.angularVelocity = toG(b.GetAngularVelocity());
            const float inv = b.GetMotionProperties()->GetInverseMassUnchecked(); // unchecked: it may be held still
            box.mass = inv > 0.0f ? 1.0f / inv : 0.0f;
        } else if (box.motion == Motion::Kinematic) {
            box.velocity = toG(b.GetLinearVelocity());
            box.angularVelocity = toG(b.GetAngularVelocity());
        }
        out.push_back(box);
    }
}

RigidWorld::RayHit JoltWorld::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const {
    return raycast(origin, direction, maxDistance, {});
}

namespace {
class AcceptBodies final : public JPH::BodyFilter {
public:
    // held: the bodies held still by Settings::stillPartsRest, by body index; they are dynamic to whoever asks.
    AcceptBodies(const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& accept, const std::vector<uint8_t>& held) : m_accept(accept), m_held(held) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        const bool held = body.GetID().GetIndex() < m_held.size() && m_held[body.GetID().GetIndex()] != 0;
        const RigidWorld::Motion motion = body.IsStatic() ? RigidWorld::Motion::Static
                                          : body.IsKinematic() && !held ? RigidWorld::Motion::Kinematic : RigidWorld::Motion::Dynamic;
        t_asked = { &body, &m_held };
        const AskedEnds ends;
        return m_accept(body.GetID().GetIndexAndSequenceNumber(), motion);
    }

private:
    const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& m_accept;
    const std::vector<uint8_t>& m_held;
};
} // namespace

RigidWorld::RayHit JoltWorld::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                                       const std::function<bool(BodyId, Motion)>& accept) const {
    return castRay(origin, direction, maxDistance, accept, false);
}

RigidWorld::RayHit JoltWorld::raycastWithDebris(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                                                 const std::function<bool(BodyId, Motion)>& accept) const {
    return castRay(origin, direction, maxDistance, accept, true);
}

RigidWorld::RayHit JoltWorld::castRay(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                                       const std::function<bool(BodyId, Motion)>& accept, bool debris) const {
    RayHit out;
    glm::vec3 dir = glm::length(direction) > 1e-9f ? glm::normalize(direction) : glm::vec3(0, -1, 0);
    JPH::RRayCast ray(toJR(origin), toJ(dir * maxDistance));
    // Hit both sides of triangles, like the character does: Synty meshes
    // are often open or flipped, and a ray that slips through a back face
    // would say "nothing there" in front of a wall the capsule can't pass.
    JPH::RayCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> closest;
    const JPH::ObjectLayer asks = debris ? Layers::kQueryDebris : Layers::kQuery;
    const auto broad = m->system.GetDefaultBroadPhaseLayerFilter(asks);
    const auto layers = m->system.GetDefaultLayerFilter(asks);
    if (accept) m->system.GetNarrowPhaseQuery().CastRay(ray, settings, closest, broad, layers, AcceptBodies(accept, m->heldFlag));
    else m->system.GetNarrowPhaseQuery().CastRay(ray, settings, closest, broad, layers);
    if (!closest.HadHit()) return out;
    const JPH::RayCastResult& r = closest.mHit;
    out.hit = true;
    out.body = r.mBodyID.GetIndexAndSequenceNumber();
    out.distance = r.mFraction * maxDistance;
    out.point = origin + dir * out.distance;
    JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), r.mBodyID);
    if (lock.Succeeded()) {
        out.normal = toG(lock.GetBody().GetWorldSpaceSurfaceNormal(r.mSubShapeID2, ray.GetPointOnRay(r.mFraction)));
        out.material = static_cast<uint32_t>(lock.GetBody().GetUserData());
    }
    if (glm::dot(out.normal, dir) > 0.0f) { // a back face: the side the ray came from
        out.normal = -out.normal;
        out.backFace = true;
    }
    return out;
}

namespace {
// World bounds of an oriented box (rotation + center in `t`).
void orientedBounds(const glm::mat4& t, const glm::vec3& half, glm::vec3& lo, glm::vec3& hi) {
    glm::vec3 ext(0.0f);
    for (int c = 0; c < 3; ++c) ext += glm::abs(glm::vec3(t[c])) * half[c];
    lo = glm::vec3(t[3]) - ext;
    hi = glm::vec3(t[3]) + ext;
}

glm::quat rotationOf(const glm::mat4& t) {
    glm::mat3 r(t);
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(r[c]);
        r[c] = len > 1e-12f ? r[c] / len : glm::vec3(0.0f);
    }
    return glm::normalize(glm::quat_cast(r));
}

// Any unit vector perpendicular to `v` (unit).
glm::vec3 perpendicular(const glm::vec3& v) {
    glm::vec3 p = glm::cross(v, std::fabs(v.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0));
    return glm::normalize(p);
}

// Shortest rotation taking unit `a` to unit `b`.
glm::quat fromTo(const glm::vec3& a, const glm::vec3& b) {
    const float d = glm::dot(a, b);
    if (d < -0.9999f) return glm::angleAxis(glm::pi<float>(), perpendicular(a));
    const glm::vec3 c = glm::cross(a, b);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

glm::vec3 unitOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    return len > 1e-6f ? v / len : fallback;
}
} // namespace

RigidWorld::RagdollId JoltWorld::addRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity) {
    const int n = static_cast<int>(desc.bodies.size());
    if (n == 0) return 0;
    for (const RagdollJoint& j : desc.joints)
        if (j.bodyA < 0 || j.bodyB < 0 || j.bodyA >= n || j.bodyB >= n || j.bodyA == j.bodyB) return 0;
    const RagdollId id = m->nextRagdoll++;
    Impl::Ragdoll rd;
    rd.filter = new JPH::GroupFilterTable(static_cast<uint32_t>(n));
    for (const RagdollJoint& j : desc.joints) rd.filter->DisableCollision(static_cast<JPH::CollisionGroup::SubGroupID>(j.bodyA),
                                                                         static_cast<JPH::CollisionGroup::SubGroupID>(j.bodyB));
    // Limbs that already overlap (an arm resting against the torso) would
    // be pushed apart violently: they don't collide either.
    std::vector<glm::vec3> lo(static_cast<size_t>(n)), hi(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) orientedBounds(desc.bodies[static_cast<size_t>(i)].transform, desc.bodies[static_cast<size_t>(i)].halfExtents * 0.9f, lo[static_cast<size_t>(i)], hi[static_cast<size_t>(i)]);
    for (int a = 0; a < n; ++a)
        for (int b = a + 1; b < n; ++b)
            if (glm::all(glm::lessThan(lo[static_cast<size_t>(a)], hi[static_cast<size_t>(b)])) && glm::all(glm::lessThan(lo[static_cast<size_t>(b)], hi[static_cast<size_t>(a)])))
                rd.filter->DisableCollision(static_cast<JPH::CollisionGroup::SubGroupID>(a), static_cast<JPH::CollisionGroup::SubGroupID>(b));

    auto fail = [&](const char*) {
        for (auto& c : rd.joints) m->system.RemoveConstraint(c);
        for (BodyId b : rd.bodies) remove(b);
        return RagdollId(0);
    };
    for (int i = 0; i < n; ++i) {
        const RagdollBody& b = desc.bodies[static_cast<size_t>(i)];
        JPH::BoxShapeSettings box(toJ(glm::max(b.halfExtents, glm::vec3(0.01f))),
                                  std::min(0.05f, glm::min(glm::min(b.halfExtents.x, b.halfExtents.y), b.halfExtents.z) * 0.5f));
        JPH::ShapeSettings::ShapeResult shape = box.Create();
        if (shape.HasError()) return fail("shape");
        JPH::BodyCreationSettings bcs(shape.Get(), toJR(glm::vec3(b.transform[3])), toJ(rotationOf(b.transform)), JPH::EMotionType::Dynamic,
                                      Layers::kMoving);
        bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bcs.mMassPropertiesOverride.mMass = std::max(0.1f, b.mass);
        bcs.mLinearVelocity = toJ(initialVelocity);
        bcs.mFriction = 0.7f;
        bcs.mRestitution = 0.05f;
        bcs.mCollisionGroup = JPH::CollisionGroup(rd.filter, static_cast<JPH::CollisionGroup::GroupID>(id),
                                                  static_cast<JPH::CollisionGroup::SubGroupID>(i));
        bcs.mMotionQuality = JPH::EMotionQuality::LinearCast; // thrown limbs don't tunnel through thin walls
        JPH::BodyID body = m->bodies().CreateAndAddBody(bcs, JPH::EActivation::Activate);
        if (body.IsInvalid()) return fail("body");
        rd.bodies.push_back(body.GetIndexAndSequenceNumber());
        rd.mass.push_back(std::max(0.1f, b.mass));
    }
    for (const RagdollJoint& j : desc.joints) {
        const glm::vec3 centerB(desc.bodies[static_cast<size_t>(j.bodyB)].transform[3]);
        const glm::vec3 along = unitOr(centerB - j.anchor, glm::vec3(0, -1, 0));
        // Muscle tone: auto scales with the lighter body, so small animals
        // aren't stiff and big ones aren't floppy.
        const float friction = j.frictionTorque >= 0.0f
                                   ? j.frictionTorque
                                   : 0.5f + 0.4f * std::min(desc.bodies[static_cast<size_t>(j.bodyA)].mass, desc.bodies[static_cast<size_t>(j.bodyB)].mass);
        JPH::Ref<JPH::TwoBodyConstraintSettings> settings;
        if (j.hinge) {
            JPH::HingeConstraintSettings* h = new JPH::HingeConstraintSettings;
            settings = h;
            const glm::vec3 axis = unitOr(j.hingeAxis, glm::vec3(1, 0, 0));
            glm::vec3 normal = along - axis * glm::dot(along, axis);
            normal = glm::length(normal) > 1e-4f ? glm::normalize(normal) : perpendicular(axis);
            h->mSpace = JPH::EConstraintSpace::WorldSpace;
            h->mPoint1 = h->mPoint2 = toJR(j.anchor);
            h->mHingeAxis1 = h->mHingeAxis2 = toJ(axis);
            h->mNormalAxis1 = h->mNormalAxis2 = toJ(normal);
            if (j.limited) {
                const float lowLimit = glm::radians(std::min(j.hingeMinDegrees, j.hingeMaxDegrees));
                const float highLimit = glm::radians(std::max(j.hingeMinDegrees, j.hingeMaxDegrees));
                h->mLimitsMin = std::clamp(lowLimit, -glm::pi<float>(), 0.0f);
                h->mLimitsMax = std::clamp(highLimit, 0.0f, glm::pi<float>());
            } else {
                h->mLimitsMin = -glm::pi<float>();
                h->mLimitsMax = glm::pi<float>();
            }
            h->mMaxFrictionTorque = friction;
        } else {
            JPH::SwingTwistConstraintSettings* st = new JPH::SwingTwistConstraintSettings;
            settings = st;
            const glm::vec3 center = unitOr(j.swingAxis, along);
            // Plane axis = what the main swing turns about (a hip's side
            // axis). Jolt's constraint space is X = twist, Y = plane x twist
            // (the "normal"), Z = plane: mPlaneHalfConeAngle limits turning
            // about Y (swinging within the plane), mNormalHalfConeAngle
            // turning about Z = the plane axis, i.e. our main swing.
            const glm::vec3 bend = j.swingBendAxis - center * glm::dot(j.swingBendAxis, center);
            const glm::vec3 plane1 = glm::length(bend) > 1e-3f ? glm::normalize(bend) : perpendicular(center);
            // Same frame on B, turned the way B already points.
            const glm::vec3 plane2 = fromTo(center, along) * plane1;
            st->mSpace = JPH::EConstraintSpace::WorldSpace;
            st->mPosition1 = st->mPosition2 = toJR(j.anchor);
            st->mTwistAxis1 = toJ(center);
            st->mPlaneAxis1 = toJ(plane1);
            st->mTwistAxis2 = toJ(along);
            st->mPlaneAxis2 = toJ(glm::normalize(plane2 - along * glm::dot(plane2, along)));
            const float limitMax = j.limited ? 179.0f : 180.0f;
            auto angle = [&](float degrees) { return glm::radians(j.limited ? std::clamp(degrees, 0.0f, limitMax) : limitMax); };
            st->mNormalHalfConeAngle = angle(j.swingDegrees);
            st->mPlaneHalfConeAngle = angle(j.swingSideDegrees < 0.0f ? j.swingDegrees : j.swingSideDegrees);
            const float twist = angle(j.twistDegrees);
            st->mTwistMinAngle = -twist;
            st->mTwistMaxAngle = twist;
            st->mMaxFrictionTorque = friction;
        }
        // Heavy bodies on light limbs (a horse's chest on its shins) need
        // more solver passes, or limits give on impact.
        settings->mNumVelocityStepsOverride = 20;
        settings->mNumPositionStepsOverride = 8;
        JPH::TwoBodyConstraint* c = m->bodies().CreateConstraint(settings, JPH::BodyID(rd.bodies[static_cast<size_t>(j.bodyA)]), JPH::BodyID(rd.bodies[static_cast<size_t>(j.bodyB)]));
        if (!c) return fail("joint");
        rd.joints.emplace_back(c);
        rd.jointBodies.emplace_back(j.bodyA, j.bodyB);
        m->system.AddConstraint(c);
    }
    m->ragdolls.emplace(id, std::move(rd));
    return id;
}

void JoltWorld::removeRagdoll(RagdollId id) {
    auto it = m->ragdolls.find(id);
    if (it == m->ragdolls.end()) return;
    for (auto& c : it->second.joints) m->system.RemoveConstraint(c);
    for (BodyId b : it->second.bodies) remove(b);
    m->ragdolls.erase(it);
}

bool JoltWorld::ragdollTransforms(RagdollId id, std::vector<glm::mat4>& out) const {
    auto it = m->ragdolls.find(id);
    if (it == m->ragdolls.end()) return false;
    out.resize(it->second.bodies.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = transform(it->second.bodies[i]);
    return true;
}

std::vector<RigidWorld::BodyId> JoltWorld::ragdollBodies(RagdollId id) const {
    auto it = m->ragdolls.find(id);
    return it == m->ragdolls.end() ? std::vector<BodyId>{} : it->second.bodies;
}

size_t JoltWorld::ragdollCount() const { return m->ragdolls.size(); }

float JoltWorld::ragdollHingeAngle(RagdollId id, int joint) const {
    auto it = m->ragdolls.find(id);
    if (it == m->ragdolls.end() || joint < 0 || joint >= static_cast<int>(it->second.joints.size())) return 0.0f;
    const JPH::Constraint* c = it->second.joints[static_cast<size_t>(joint)].GetPtr();
    if (c->GetSubType() != JPH::EConstraintSubType::Hinge) return 0.0f;
    return glm::degrees(static_cast<const JPH::HingeConstraint*>(c)->GetCurrentAngle());
}

bool JoltWorld::driveRagdoll(RagdollId id, const RagdollDrive& drive) {
    auto it = m->ragdolls.find(id);
    if (it == m->ragdolls.end()) return false;
    Impl::Ragdoll& rd = it->second;
    const size_t nb = rd.bodies.size(), nj = rd.joints.size();
    if (drive.targets.size() != nb || drive.jointStrength.size() != nj) return false;
    bool anyMotor = false;
    for (size_t j = 0; j < nj; ++j) {
        const float strength = std::clamp(drive.jointStrength[j], 0.0f, 1.0f);
        const auto [a, b] = rd.jointBodies[j];
        // Body B relative to body A, as the animation has them (Jolt's
        // SetTargetOrientationBS: R_B = R_A * q), like JPH::Ragdoll does.
        const glm::quat q = glm::normalize(glm::inverse(rotationOf(drive.targets[static_cast<size_t>(a)])) * rotationOf(drive.targets[static_cast<size_t>(b)]));
        const float torque = drive.torquePerKg * std::max(rd.mass[static_cast<size_t>(a)], rd.mass[static_cast<size_t>(b)]) * strength;
        const JPH::EMotorState state = strength > 1e-3f ? JPH::EMotorState::Position : JPH::EMotorState::Off;
        anyMotor = anyMotor || state != JPH::EMotorState::Off;
        JPH::Constraint* c = rd.joints[j].GetPtr();
        // Task 196: a relaxed joint springs to its own rest (muscle tone), at its own stiffness.
        const bool relaxed = j < drive.relaxed.size() && drive.relaxed[j] != 0;
        const float freq = drive.frequency * (j < drive.jointFrequency.size() ? std::clamp(drive.jointFrequency[j], 0.05f, 10.0f) : 1.0f);
        auto setMotor = [&](JPH::MotorSettings& ms) {
            ms.mSpringSettings.mFrequency = std::max(0.1f, freq);
            ms.mSpringSettings.mDamping = 1.0f;
            ms.SetTorqueLimit(torque);
        };
        if (c->GetSubType() == JPH::EConstraintSubType::SwingTwist) {
            auto* st = static_cast<JPH::SwingTwistConstraint*>(c);
            setMotor(st->GetSwingMotorSettings());
            setMotor(st->GetTwistMotorSettings());
            st->SetSwingMotorState(state);
            st->SetTwistMotorState(state);
            // Relaxed: the constraint's own frame, i.e. the middle of the cone, untwisted.
            if (state != JPH::EMotorState::Off) {
                if (relaxed) st->SetTargetOrientationCS(JPH::Quat::sIdentity());
                else st->SetTargetOrientationBS(toJ(q));
            }
        } else if (c->GetSubType() == JPH::EConstraintSubType::Hinge) {
            auto* h = static_cast<JPH::HingeConstraint*>(c);
            setMotor(h->GetMotorSettings());
            h->SetMotorState(state);
            if (state != JPH::EMotorState::Off) {
                if (relaxed) {
                    const float rest = j < drive.restAngle.size() ? drive.restAngle[j] : 0.0f;
                    h->SetTargetAngle(std::clamp(glm::radians(rest), h->GetLimitsMin(), h->GetLimitsMax()));
                } else {
                    h->SetTargetOrientationBS(toJ(q));
                }
            }
        }
    }
    // The assist is applied before every physics step (RigidWorld::step),
    // so it pulls as hard at 20 fps as at 144.
    const float assist = std::clamp(drive.assist, 0.0f, 1.0f);
    rd.assist = assist;
    rd.assisted.clear();
    if (assist > 0.0f)
        for (int b : drive.assistBodies)
            if (b >= 0 && static_cast<size_t>(b) < nb) rd.assisted.emplace_back(b, drive.targets[static_cast<size_t>(b)]);
    if (anyMotor || assist > 0.0f)
        for (BodyId b : rd.bodies) m->bodies().ActivateBody(JPH::BodyID(b));
    return true;
}

RigidWorld::JointId JoltWorld::addJoint(const JointDesc& d) {
    auto known = [&](BodyId b) { return b == kNoBody || m->bodies().IsAdded(JPH::BodyID(b)); };
    if ((d.a == kNoBody && d.b == kNoBody) || d.a == d.b || !known(d.a) || !known(d.b)) return 0;
    const bool needsAxis = d.type == JointType::Hinge || d.type == JointType::Slider;
    if (needsAxis && !(glm::length(d.axis) > 1e-6f)) return 0;
    const glm::vec3 axis = unitOr(d.axis, glm::vec3(0, 1, 0));
    const glm::vec3 normal = perpendicular(axis);
    JPH::Ref<JPH::TwoBodyConstraintSettings> settings;
    switch (d.type) {
    case JointType::Fixed: {
        auto* f = new JPH::FixedConstraintSettings;
        f->mAutoDetectPoint = true; // they stay as they are now
        settings = f;
        break;
    }
    case JointType::Ball: {
        auto* b = new JPH::PointConstraintSettings;
        b->mSpace = JPH::EConstraintSpace::WorldSpace;
        b->mPoint1 = b->mPoint2 = toJR(d.anchor);
        settings = b;
        break;
    }
    case JointType::Hinge: {
        auto* h = new JPH::HingeConstraintSettings;
        h->mSpace = JPH::EConstraintSpace::WorldSpace;
        h->mPoint1 = h->mPoint2 = toJR(d.anchor);
        h->mHingeAxis1 = h->mHingeAxis2 = toJ(axis);
        h->mNormalAxis1 = h->mNormalAxis2 = toJ(normal);
        if (d.limited) {
            h->mLimitsMin = glm::radians(std::clamp(std::min(d.min, d.max), -180.0f, 0.0f));
            h->mLimitsMax = glm::radians(std::clamp(std::max(d.min, d.max), 0.0f, 180.0f));
        }
        h->mMaxFrictionTorque = std::max(0.0f, d.friction);
        settings = h;
        break;
    }
    case JointType::Slider: {
        auto* sl = new JPH::SliderConstraintSettings;
        sl->mSpace = JPH::EConstraintSpace::WorldSpace;
        sl->mPoint1 = sl->mPoint2 = toJR(d.anchor);
        sl->mSliderAxis1 = sl->mSliderAxis2 = toJ(axis);
        sl->mNormalAxis1 = sl->mNormalAxis2 = toJ(normal);
        if (d.limited) {
            // Jolt wants min <= 0 <= max: the start is inside the range.
            sl->mLimitsMin = std::min(0.0f, std::min(d.min, d.max));
            sl->mLimitsMax = std::max(0.0f, std::max(d.min, d.max));
        }
        sl->mMaxFrictionForce = std::max(0.0f, d.friction);
        settings = sl;
        break;
    }
    case JointType::Spring: {
        auto* sp = new JPH::DistanceConstraintSettings;
        sp->mSpace = JPH::EConstraintSpace::WorldSpace;
        sp->mPoint1 = toJR(d.anchorB); // body 1 is b (see CreateConstraint below)
        sp->mPoint2 = toJR(d.anchor);
        const float length = glm::length(d.anchorB - d.anchor);
        sp->mMinDistance = d.limited ? std::max(0.0f, std::min(d.min, d.max)) : length;
        sp->mMaxDistance = d.limited ? std::max(0.0f, std::max(d.min, d.max)) : length;
        sp->mLimitsSpringSettings = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, std::max(0.0f, d.frequency), std::max(0.0f, d.damping));
        settings = sp;
        break;
    }
    }
    // b first: Jolt measures body 2 against body 1, and a hinge's angle or
    // a slider's travel is a's. Invalid ids lock nothing: Jolt joins that
    // side to the world.
    m->unhold(d.a); // a body with a joint is never held still (Settings::stillPartsRest)
    m->unhold(d.b);
    JPH::TwoBodyConstraint* c = m->bodies().CreateConstraint(settings, d.b == kNoBody ? JPH::BodyID() : JPH::BodyID(d.b),
                                                             d.a == kNoBody ? JPH::BodyID() : JPH::BodyID(d.a));
    if (!c) return 0;
    Impl::Joint j;
    j.c = c;
    j.type = d.type;
    j.a = d.a;
    j.b = d.b;
    auto local = [&](BodyId body, const glm::vec3& p) { return body == kNoBody ? p : glm::vec3(glm::inverse(transform(body)) * glm::vec4(p, 1.0f)); };
    j.localA = local(d.a, d.anchor);
    j.localB = local(d.b, d.type == JointType::Spring ? d.anchorB : d.anchor);
    if (!d.collide && d.a != kNoBody && d.b != kNoBody) {
        j.apart = true;
        ++m->passThrough[Impl::pairKey(d.a, d.b)];
    }
    m->system.AddConstraint(c);
    m->bodies().ActivateConstraint(c);
    const JointId id = m->nextJoint++;
    m->joints.emplace(id, std::move(j));
    return id;
}

void JoltWorld::removeJoint(JointId id) {
    auto it = m->joints.find(id);
    if (it == m->joints.end()) return;
    m->bodies().ActivateConstraint(it->second.c); // what it held may now fall
    m->forgetApart(it->second);
    m->system.RemoveConstraint(it->second.c);
    m->joints.erase(it);
}

bool JoltWorld::setJointMotor(JointId id, JointMotor mode, float target, float maxForce) {
    auto it = m->joints.find(id);
    if (it == m->joints.end()) return false;
    const float limit = maxForce > 0.0f ? maxForce : FLT_MAX;
    const JPH::EMotorState state = mode == JointMotor::Velocity ? JPH::EMotorState::Velocity
                                   : mode == JointMotor::Position ? JPH::EMotorState::Position
                                                                  : JPH::EMotorState::Off;
    // Position motors pull like a 10 Hz spring (Jolt's 2 Hz default sags
    // 6 cm under gravity): firm, and still well under the 60 Hz step.
    if (it->second.type == JointType::Hinge) {
        auto* h = static_cast<JPH::HingeConstraint*>(it->second.c.GetPtr());
        h->GetMotorSettings().SetTorqueLimit(limit);
        h->GetMotorSettings().mSpringSettings = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, 10.0f, 1.0f);
        if (mode == JointMotor::Velocity) h->SetTargetAngularVelocity(glm::radians(target));
        if (mode == JointMotor::Position) h->SetTargetAngle(glm::radians(target));
        h->SetMotorState(state);
    } else if (it->second.type == JointType::Slider) {
        auto* sl = static_cast<JPH::SliderConstraint*>(it->second.c.GetPtr());
        sl->GetMotorSettings().SetForceLimit(limit);
        sl->GetMotorSettings().mSpringSettings = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, 10.0f, 1.0f);
        if (mode == JointMotor::Velocity) sl->SetTargetVelocity(target);
        if (mode == JointMotor::Position) sl->SetTargetPosition(target);
        sl->SetMotorState(state);
    } else {
        return false;
    }
    m->bodies().ActivateConstraint(it->second.c);
    return true;
}

float JoltWorld::jointValue(JointId id) const {
    auto it = m->joints.find(id);
    if (it == m->joints.end()) return 0.0f;
    const Impl::Joint& j = it->second;
    switch (j.type) {
    case JointType::Hinge: return glm::degrees(static_cast<const JPH::HingeConstraint*>(j.c.GetPtr())->GetCurrentAngle());
    case JointType::Slider: return static_cast<const JPH::SliderConstraint*>(j.c.GetPtr())->GetCurrentPosition();
    case JointType::Spring: {
        auto world = [&](BodyId body, const glm::vec3& p) { return body == kNoBody ? p : glm::vec3(transform(body) * glm::vec4(p, 1.0f)); };
        return glm::length(world(j.b, j.localB) - world(j.a, j.localA));
    }
    default: return 0.0f;
    }
}

glm::vec3 JoltWorld::jointForce(JointId id) const {
    auto it = m->joints.find(id);
    if (it == m->joints.end()) return glm::vec3(0.0f);
    const Impl::Joint& j = it->second;
    // Jolt keeps each constraint's impulse over the last step (its lambda, applied to body 2: a); over that step's
    // time it is the force.
    const float perSecond = 1.0f / std::max(m->lastDt, 1e-4f);
    switch (j.type) {
    case JointType::Fixed: return toG(static_cast<const JPH::FixedConstraint*>(j.c.GetPtr())->GetTotalLambdaPosition()) * perSecond;
    case JointType::Ball: return toG(static_cast<const JPH::PointConstraint*>(j.c.GetPtr())->GetTotalLambdaPosition()) * perSecond;
    case JointType::Hinge: return toG(static_cast<const JPH::HingeConstraint*>(j.c.GetPtr())->GetTotalLambdaPosition()) * perSecond;
    case JointType::Spring: {
        auto world = [&](BodyId body, const glm::vec3& p) { return body == kNoBody ? p : glm::vec3(transform(body) * glm::vec4(p, 1.0f)); };
        const glm::vec3 d = world(j.a, j.localA) - world(j.b, j.localB);
        const float len = glm::length(d);
        const float lambda = static_cast<const JPH::DistanceConstraint*>(j.c.GetPtr())->GetTotalLambdaPosition();
        return len > 1e-6f ? d / len * (lambda * perSecond) : glm::vec3(0.0f);
    }
    case JointType::Slider: break;
    }
    return glm::vec3(0.0f);
}

bool JoltWorld::hasJoint(JointId id) const { return m->joints.count(id) != 0; }
size_t JoltWorld::jointCount() const { return m->joints.size(); }

namespace {
// A capsule standing on the origin (the character's position is its feet).
JPH::RefConst<JPH::Shape> characterShape(float height, float radius) {
    const float halfCylinder = std::max(0.01f, height * 0.5f - radius);
    JPH::RotatedTranslatedShapeSettings shapeSettings(JPH::Vec3(0.0f, halfCylinder + radius, 0.0f), JPH::Quat::sIdentity(),
                                                      new JPH::CapsuleShape(halfCylinder, radius));
    return shapeSettings.Create().Get();
}
} // namespace

RigidWorld::CharacterId JoltWorld::addCharacter(const CharacterDesc& d) {
    JPH::CharacterVirtualSettings s;
    s.mShape = characterShape(d.height, d.radius);
    s.mMaxSlopeAngle = JPH::DegreesToRadians(d.maxSlopeDegrees);
    s.mMaxStrength = d.pushStrength;
    s.mMass = d.mass;
    s.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -d.radius); // only the bottom sphere counts as feet
    s.mEnhancedInternalEdgeRemoval = d.smoothEdges; // G540: no catches on the inner edges of rubble and slab seams
    // An inner body only cloth collides with: walking into a curtain
    // pushes it aside (nothing else sees it, see Layers).
    if (d.clothFeelsIt) {
        s.mInnerBodyShape = s.mShape;
        s.mInnerBodyLayer = Layers::kClothCollider;
    }
    Impl::Character c;
    c.ch = new JPH::CharacterVirtual(&s, toJR(d.position), JPH::Quat::sIdentity(), 0, &m->system);
    m->restingCharacters.system = &m->system;
    c.ch->SetListener(&m->restingCharacters);
    if (d.passMass > 0.0f) {
        Impl::RestingCharacters::Pass& p = m->restingCharacters.pass[c.ch.GetPtr()];
        p.mass = d.passMass;
        p.height = d.passHeight;
    }
    c.desc = d;
    c.drawFrom = d.position;
    if (d.solidToCharacters) {
        m->solidCharacters.Add(c.ch.GetPtr());
        c.ch->SetCharacterVsCharacterCollision(&m->solidCharacters);
    }
    CharacterId id = m->nextCharacter++;
    m->characters.emplace(id, std::move(c));
    return id;
}

void JoltWorld::removeCharacter(CharacterId id) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return;
    if (it->second.desc.solidToCharacters) m->solidCharacters.Remove(it->second.ch.GetPtr());
    m->restingCharacters.resting.erase(it->second.ch.GetPtr());
    m->restingCharacters.settledUnder.erase(it->second.ch.GetPtr());
    m->restingCharacters.pass.erase(it->second.ch.GetPtr());
    m->characters.erase(it);
}

bool JoltWorld::setCharacterHeight(CharacterId id, float height) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return false;
    Impl::Character& c = it->second;
    height = std::max(height, 2.0f * c.desc.radius + 0.02f);
    if (std::abs(height - c.desc.height) < 1e-4f) return true;
    // Growing: refuse if the taller capsule would overlap anything
    // (a tiny tolerance so resting contacts don't count).
    const float tolerance = height > c.desc.height ? 0.01f : FLT_MAX;
    if (!c.ch->SetShape(characterShape(height, c.desc.radius), tolerance, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery),
                        m->system.GetDefaultLayerFilter(Layers::kQuery), {}, {}, *m->temp))
        return false;
    if (c.desc.clothFeelsIt) c.ch->SetInnerBodyShape(c.ch->GetShape());
    c.desc.height = height;
    c.wrapped = false;
    return true;
}

bool JoltWorld::setCharacterShape(CharacterId id, float height, float radius) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return false;
    Impl::Character& c = it->second;
    radius = std::max(0.05f, radius);
    height = std::max(height, 2.0f * radius + 0.02f);
    if (std::abs(height - c.desc.height) < 1e-4f && std::abs(radius - c.desc.radius) < 1e-4f && !c.wrapped) return true;
    // Growing (taller or wider): refused where the new capsule would overlap anything (setCharacterHeight's tolerance).
    const bool grows = height > c.desc.height + 1e-4f || radius > c.desc.radius + 1e-4f;
    if (!c.ch->SetShape(characterShape(height, radius), grows ? 0.01f : FLT_MAX, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery),
                        m->system.GetDefaultLayerFilter(Layers::kQuery), {}, {}, *m->temp))
        return false;
    if (c.desc.clothFeelsIt) c.ch->SetInnerBodyShape(c.ch->GetShape());
    c.desc.height = height;
    c.desc.radius = radius;
    c.wrapped = false;
    return true;
}

bool JoltWorld::setCharacterWraps(CharacterId id, const std::vector<std::vector<glm::vec3>>& hulls) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return false;
    Impl::Character& c = it->second;
    if (hulls.empty() && !c.wrapped) return true;
    JPH::RefConst<JPH::Shape> shape;
    if (hulls.empty()) {
        shape = characterShape(c.desc.height, c.desc.radius);
    } else {
        JPH::StaticCompoundShapeSettings limbs;
        for (const std::vector<glm::vec3>& hull : hulls) {
            if (hull.size() < 4) continue;
            JPH::Array<JPH::Vec3> pts;
            pts.reserve(hull.size());
            for (const glm::vec3& p : hull) pts.push_back(toJ(p));
            JPH::ConvexHullShapeSettings one(pts, 0.005f);
            const JPH::ShapeSettings::ShapeResult r = one.Create();
            if (r.IsValid()) limbs.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), r.Get());
        }
        if (limbs.mSubShapes.empty()) return false;
        const JPH::ShapeSettings::ShapeResult r = limbs.Create();
        if (!r.IsValid()) return false;
        shape = r.Get();
    }
    // Only when the new shape touches nobody (a hair of resting contact allowed): research/contact-theory.md 37c.
    if (!c.ch->SetShape(shape, 0.005f, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery), m->system.GetDefaultLayerFilter(Layers::kQuery), {}, {},
                        *m->temp))
        return false;
    if (c.desc.clothFeelsIt) c.ch->SetInnerBodyShape(c.ch->GetShape());
    c.wrapped = !hulls.empty();
    return true;
}

bool JoltWorld::characterWrapped(CharacterId id) const {
    auto it = m->characters.find(id);
    return it != m->characters.end() && it->second.wrapped;
}

float JoltWorld::characterHeight(CharacterId id) const {
    auto it = m->characters.find(id);
    return it == m->characters.end() ? 0.0f : it->second.desc.height;
}

float JoltWorld::characterRadius(CharacterId id) const {
    auto it = m->characters.find(id);
    return it == m->characters.end() ? 0.0f : it->second.desc.radius;
}

std::vector<RigidWorld::CharacterId> JoltWorld::characterIds() const {
    std::vector<CharacterId> ids;
    ids.reserve(m->characters.size());
    for (const auto& [id, c] : m->characters) ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    return ids;
}

void JoltWorld::setCharacterIgnore(CharacterId id, BodyId body) {
    auto it = m->characters.find(id);
    if (it != m->characters.end()) it->second.ignore = body == kNoBody ? JPH::BodyID() : JPH::BodyID(body);
}

void JoltWorld::setCharacterInput(CharacterId id, const CharacterInput& input) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return;
    CharacterInput& cur = it->second.input;
    // A jump not yet taken by a step stays (see CharacterInput::jump).
    const bool pending = cur.jump && !input.jump;
    const float speed = cur.jumpSpeed;
    const bool inAir = cur.jumpInAir;
    cur = input;
    if (pending) {
        cur.jump = true;
        cur.jumpSpeed = speed;
        cur.jumpInAir = inAir;
    }
}

glm::vec3 JoltWorld::characterPosition(CharacterId id) const {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return glm::vec3(0.0f);
    JPH::RVec3 p = it->second.ch->GetPosition();
    return glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
}

glm::vec3 JoltWorld::characterDrawPosition(CharacterId id, float alpha) const {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return glm::vec3(0.0f);
    const JPH::RVec3 p = it->second.ch->GetPosition();
    const glm::vec3 now(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
    return glm::mix(it->second.drawFrom, now, std::clamp(alpha, 0.0f, 1.0f));
}

glm::vec3 JoltWorld::characterVelocity(CharacterId id) const {
    auto it = m->characters.find(id);
    return it == m->characters.end() ? glm::vec3(0.0f) : toG(it->second.ch->GetLinearVelocity());
}

bool JoltWorld::characterOnGround(CharacterId id) const {
    auto it = m->characters.find(id);
    return it != m->characters.end() && it->second.ch->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

void JoltWorld::teleportCharacter(CharacterId id, const glm::vec3& feet) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return;
    it->second.ch->SetPosition(toJR(feet));
    it->second.ch->SetLinearVelocity(JPH::Vec3::sZero());
    it->second.drawFrom = feet; // no sweep from where it was
}

void JoltWorld::setCharacterKinematic(CharacterId id, bool kinematic) {
    auto it = m->characters.find(id);
    if (it != m->characters.end()) it->second.kinematic = kinematic;
}

bool JoltWorld::characterKinematic(CharacterId id) const {
    auto it = m->characters.find(id);
    return it != m->characters.end() && it->second.kinematic;
}

void JoltWorld::moveCharacter(CharacterId id, const glm::vec3& feet) {
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return;
    const JPH::RVec3 was = it->second.ch->GetPosition();
    it->second.ch->SetPosition(toJR(feet));
    // Moved as it is (a snap to the floor, a kinematic climb): the drawn
    // position moves with it, keeping whatever step it was between.
    it->second.drawFrom += feet - glm::vec3(float(was.GetX()), float(was.GetY()), float(was.GetZ()));
}

void JoltWorld::setCharacterVelocity(CharacterId id, const glm::vec3& velocity) {
    auto it = m->characters.find(id);
    if (it != m->characters.end()) it->second.ch->SetLinearVelocity(toJ(velocity));
}

void JoltWorld::launchCharacter(CharacterId id, const glm::vec3& velocity) {
    auto it = m->characters.find(id);
    if (it != m->characters.end() && std::isfinite(velocity.x) && std::isfinite(velocity.y) && std::isfinite(velocity.z))
        it->second.launch += toJ(velocity);
}

void JoltWorld::setCharacterManual(CharacterId id, bool manual) {
    auto it = m->characters.find(id);
    if (it != m->characters.end()) it->second.manual = manual;
}

bool JoltWorld::characterManual(CharacterId id) const {
    auto it = m->characters.find(id);
    return it != m->characters.end() && it->second.manual;
}

void JoltWorld::stepCharacter(CharacterId id, float dt) {
    auto it = m->characters.find(id);
    if (it == m->characters.end() || dt <= 0.0f) return;
    m->stepCharacter(it->second, dt);
    // Stepped by the caller (on its own clock): drawn where it is.
    const JPH::RVec3 p = it->second.ch->GetPosition();
    it->second.drawFrom = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
}

double JoltWorld::characterTime(CharacterId id) const {
    auto it = m->characters.find(id);
    return it == m->characters.end() ? 0.0 : it->second.time;
}

RigidWorld::CharacterState JoltWorld::characterState(CharacterId id) const {
    CharacterState out;
    auto it = m->characters.find(id);
    if (it == m->characters.end()) return out;
    const Impl::Character& c = it->second;
    JPH::StateRecorderImpl rec;
    c.ch->SaveState(rec);
    out.jolt = rec.GetData();
    out.input = c.input;
    out.height = c.desc.height;
    out.kinematic = c.kinematic;
    out.time = c.time;
    return out;
}

void JoltWorld::setCharacterState(CharacterId id, const CharacterState& state) {
    auto it = m->characters.find(id);
    if (it == m->characters.end() || state.jolt.empty()) return;
    Impl::Character& c = it->second;
    // The capsule first (a crouch), with no room check: it was this size there.
    if (std::abs(state.height - c.desc.height) >= 1e-4f) {
        c.ch->SetShape(characterShape(state.height, c.desc.radius), FLT_MAX, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery),
                       m->system.GetDefaultLayerFilter(Layers::kQuery), {}, {}, *m->temp);
        if (c.desc.clothFeelsIt) c.ch->SetInnerBodyShape(c.ch->GetShape());
        c.wrapped = false;
        c.desc.height = state.height;
    }
    JPH::StateRecorderImpl rec;
    rec.WriteBytes(state.jolt.data(), state.jolt.size());
    rec.Rewind();
    c.ch->RestoreState(rec);
    c.input = state.input;
    c.kinematic = state.kinematic;
    c.time = state.time;
}

bool JoltWorld::capsuleFits(const glm::vec3& feet, float height, float radius) const {
    JPH::RefConst<JPH::Shape> shape = characterShape(height, radius);
    // CollideShape places the shape by its centre of mass, not its origin.
    JPH::CollideShapeSettings settings;
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideOnlyWithActive;
    settings.mMaxSeparationDistance = 0.0f;
    JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> hit;
    m->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(toJR(feet) + shape->GetCenterOfMass()), settings, JPH::RVec3::sZero(),
                                                  hit, m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery),
                                                  m->system.GetDefaultLayerFilter(Layers::kQuery));
    return !hit.HadHit();
}

RigidWorld::ShapeHit JoltWorld::sweepCapsule(const glm::vec3& a0, const glm::vec3& b0, const glm::vec3& a1, const glm::vec3& b1, float radius,
                                               int steps, const std::function<bool(BodyId, Motion)>& accept) const {
    ShapeHit out;
    steps = std::clamp(steps, 1, 64);
    JPH::CollideShapeSettings settings;
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideOnlyWithActive;
    settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces; // open Synty walls, like raycast
    settings.mMaxSeparationDistance = 0.0f;
    const auto broad = m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery);
    const auto layers = m->system.GetDefaultLayerFilter(Layers::kQuery);
    const float r = std::max(radius, 1e-3f);
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const glm::vec3 a = glm::mix(a0, a1, t), b = glm::mix(b0, b1, t);
        const glm::vec3 axis = b - a;
        const float len = glm::length(axis);
        // Jolt's capsule runs along its Y: turn Y onto the blade.
        JPH::RefConst<JPH::Shape> shape;
        JPH::Quat rot = JPH::Quat::sIdentity();
        if (len < 1e-4f) shape = new JPH::SphereShape(r);
        else {
            shape = new JPH::CapsuleShape(0.5f * len, r);
            rot = JPH::Quat::sFromTo(JPH::Vec3::sAxisY(), toJ(axis / len));
        }
        const JPH::RMat44 at = JPH::RMat44::sRotationTranslation(rot, toJR(0.5f * (a + b)));
        JPH::ClosestHitCollisionCollector<JPH::CollideShapeCollector> hit;
        if (accept)
            m->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f), at, settings, JPH::RVec3::sZero(), hit, broad, layers,
                                                          AcceptBodies(accept, m->heldFlag));
        else m->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f), at, settings, JPH::RVec3::sZero(), hit, broad, layers);
        if (!hit.HadHit()) continue;
        const JPH::CollideShapeResult& h = hit.mHit;
        out.hit = true;
        out.when = t;
        out.body = h.mBodyID2.GetIndexAndSequenceNumber();
        out.point = toG(JPH::Vec3(h.mContactPointOn2));
        // The penetration axis points from the capsule into the body.
        const JPH::Vec3 n = h.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY());
        out.normal = -toG(n);
        JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), h.mBodyID2);
        if (lock.Succeeded()) out.material = static_cast<uint32_t>(lock.GetBody().GetUserData());
        return out;
    }
    return out;
}

RigidWorld::ShapeHit JoltWorld::castConvex(const std::vector<glm::vec3>& points, const glm::vec3& move,
                                             const std::function<bool(BodyId, Motion)>& accept) const {
    ShapeHit out;
    if (points.size() < 4) return out;
    glm::vec3 mid(0.0f);
    for (const glm::vec3& p : points) mid += p;
    mid /= static_cast<float>(points.size());
    JPH::Array<JPH::Vec3> local;
    local.reserve(points.size());
    for (const glm::vec3& p : points) local.push_back(toJ(p - mid));
    // (no convex radius: a sole is a few millimetres thick at its edges, a radius would round its outline in)
    JPH::ConvexHullShapeSettings settings(local, 0.0f);
    const JPH::ShapeSettings::ShapeResult made = settings.Create();
    if (made.HasError()) return out; // flat in every direction (fewer than 4 points not in a plane): a ray's job
    const JPH::RShapeCast cast(made.Get(), JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(toJR(mid)), toJ(move));
    JPH::ShapeCastSettings cs;
    cs.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces; // open Synty meshes, like raycast
    cs.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;          // a stair's edge is what it should land on
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
    const auto broad = m->system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery);
    const auto layers = m->system.GetDefaultLayerFilter(Layers::kQuery);
    if (accept) m->system.GetNarrowPhaseQuery().CastShape(cast, cs, JPH::RVec3::sZero(), hit, broad, layers, AcceptBodies(accept, m->heldFlag));
    else m->system.GetNarrowPhaseQuery().CastShape(cast, cs, JPH::RVec3::sZero(), hit, broad, layers);
    if (!hit.HadHit()) return out;
    const JPH::ShapeCastResult& h = hit.mHit;
    out.hit = true;
    out.when = h.mFraction;
    out.body = h.mBodyID2.GetIndexAndSequenceNumber();
    out.point = toG(JPH::Vec3(h.mContactPointOn2));
    out.normal = -toG(h.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
    JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), h.mBodyID2);
    if (lock.Succeeded()) out.material = static_cast<uint32_t>(lock.GetBody().GetUserData());
    return out;
}

// What the ground under the capsule carries it with. A moving platform (kinematic) carries it at its own speed. A loose
// piece (dynamic) only across, up to a walk's pace: standing on a piece that spun or was
// kicked, Jolt's ground velocity at the contact point flung the player up, and the next step stood on the same piece again
// (Kees 2026-11-30, Kreative Destruction: "launched infinitely far away to the top because I hit like a piece").
JPH::Vec3 JoltWorld::Impl::groundCarry(const JPH::CharacterVirtual& ch, float looseMass) {
    const JPH::Vec3 g = ch.GetGroundVelocity();
    if (g.IsNearZero()) return g;
    const JPH::BodyID ground = ch.GetGroundBodyID();
    if (ground.IsInvalid() || system.GetBodyInterfaceNoLock().GetMotionType(ground) != JPH::EMotionType::Dynamic) return g;
    // (G540 r3) a loose piece of rubble no heavier than the kick's mass is no ride: knocked along by the pieces the feet
    // kicked, it carried the runner 2 m/s faster than the run (7 m/s at 5 on the CB heap)
    if (looseMass > 0.0f) {
        JPH::BodyLockRead lock(system.GetBodyLockInterfaceNoLock(), ground);
        if (lock.Succeeded() && lock.GetBody().GetObjectLayer() == Layers::kMoving &&
            1.0f / std::max(lock.GetBody().GetMotionProperties()->GetInverseMass(), 1e-6f) <= looseMass)
            return JPH::Vec3::sZero();
    }
    // (and never up or down: the launch proof's trace showed a splinter under the feet bouncing +1.7 / -0.7 / +1.5 m/s frame
    // after frame as the capsule pressed on it, and each bounce went into the player; capped at 1 m/s up he still bobbed
    // 4 cm a frame. The capsule's own collision keeps it on a piece that really rises.)
    constexpr float kAcross = 2.0f; // m/s
    JPH::Vec3 across(g.GetX(), 0.0f, g.GetZ());
    if (across.Length() > kAcross) across = across.Normalized() * kAcross;
    return across;
}

void JoltWorld::Impl::stepCharacter(Character& c, float dt) {
    c.time += static_cast<double>(dt);
    if (c.kinematic) {
        c.input.jump = false; // placed by the caller (vaults, climbs): no jump left over for later
        return;
    }
    const JPH::Vec3 gravity = system.GetGravity();
    JPH::CharacterVirtual& ch = *c.ch;
    ch.UpdateGroundVelocity();
    const bool grounded = ch.GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
    const JPH::Vec3 current = ch.GetLinearVelocity();
    JPH::Vec3 move(c.input.move.x, 0.0f, c.input.move.z);
    JPH::Vec3 v;
    bool lifted = false; // the walk was turned up a slope this step (constantFloorSpeed)
    const bool launched = !c.launch.IsNearZero();
    if (grounded) {
        // On the ground: walk with it (moving platforms), jump off it.
        JPH::Vec3 walk = move;
        // KHY_NO_FLOOR_SPEED=1: the walk as before (the stairs proof's old run, same build).
        static const bool noFloorSpeed = [] { const char* e = dev::env("KHY_NO_FLOOR_SPEED"); return e && *e && *e != '0'; }();
        if (c.desc.constantFloorSpeed && !noFloorSpeed) {
            // Uphill the walk follows the ground plane at the asked speed across (Godot's
            // floor_constant_speed): Jolt would slide the flat move along the slope and lose the
            // part that points into it, which after every stair step-up (the capsule's round bottom
            // riding the edge) halved a run's speed for a third of a second.
            // The ground and every other contact low on the capsule it walks into (a step's edge
            // touches the round bottom ahead of the ground contact) set the lift: the most any of
            // them needs, never more than the walk itself (a riser is too steep: a step-up, not a ramp).
            const float feetY = float(ch.GetPosition().GetY());
            const float speed = move.Length();
            float lift = 0.0f;
            auto need = [&](const JPH::Vec3& n) {
                const float into = n.GetX() * move.GetX() + n.GetZ() * move.GetZ();
                if (into < 0.0f && n.GetY() > 0.0f) lift = std::max(lift, std::min(-into / n.GetY(), speed));
            };
            if (!ch.IsSlopeTooSteep(ch.GetGroundNormal())) need(ch.GetGroundNormal());
            for (const JPH::CharacterContact& k : ch.GetActiveContacts())
                if (k.mHadCollision && !k.mIsSensorB && !k.mWasDiscarded && float(k.mPosition.GetY()) < feetY + c.desc.stepUp && !ch.IsSlopeTooSteep(k.mContactNormal))
                    need(k.mContactNormal);
            if (lift > 0.0f && !c.input.jump) {
                walk += JPH::Vec3(0.0f, lift, 0.0f);
                lifted = true;
            }
        }
        v = groundCarry(ch, c.desc.passMass > 0.0f ? c.desc.kickMass : 0.0f) + walk;
        if (c.input.jump) v += JPH::Vec3(0.0f, c.input.jumpSpeed, 0.0f);
    } else {
        // In the air: keep the fall, some steering (airSteer).
        JPH::Vec3 horizontal(current.GetX(), 0.0f, current.GetZ());
        horizontal = horizontal + (move - horizontal) * std::min(1.0f, c.input.airSteer * dt);
        // A jump the caller allows off the ground (coyote time) replaces
        // the fall; any other jump in the air does nothing.
        const float vy = c.input.jump && c.input.jumpInAir ? std::max(current.GetY(), 0.0f) + c.input.jumpSpeed : current.GetY();
        v = horizontal + JPH::Vec3(0.0f, vy, 0.0f);
    }
    // Standing on walkable ground, only gravity's push *into* the
    // ground applies: its slope-parallel part would make an idle
    // character creep downhill (~5 cm/s on a 24 degree ramp).
    if (launched) {
        // Thrown (a trampoline): off the ground with it, like a jump.
        v += c.launch;
        c.launch = JPH::Vec3::sZero();
    }
    if (grounded && !c.input.jump && !launched) {
        const JPH::Vec3 n = ch.GetGroundNormal();
        v += n * n.Dot(gravity) * dt;
    } else {
        v += gravity * (grounded ? 1.0f : std::max(0.0f, c.input.gravityScale)) * dt;
    }
    ch.SetLinearVelocity(v);
    // KHY_CHARACTER_TRACE=1 (the launch proof, Kees 2026-11-30): every frame the capsule stands on a loose (dynamic) body or
    // goes up faster than 2 m/s, what it stands on and every contact: the frame-by-frame record of why it went up.
    static const bool trace = [] { const char* e = dev::env("KHY_CHARACTER_TRACE"); return e && *e && *e != '0'; }();
    if (trace) {
        const JPH::BodyID ground = ch.GetGroundBodyID();
        const bool looseHere = !ground.IsInvalid() && system.GetBodyInterfaceNoLock().GetMotionType(ground) == JPH::EMotionType::Dynamic;
        if (looseHere || v.GetY() > 2.0f || current.GetY() > 2.0f) {
            const JPH::Vec3 gv = ch.GetGroundVelocity(), gn = ch.GetGroundNormal();
            const JPH::RVec3 p = ch.GetPosition();
            std::string contactsHere;
            for (const JPH::CharacterContact& k : ch.GetActiveContacts()) {
                const char* motion = k.mMotionTypeB == JPH::EMotionType::Dynamic ? "dynamic" : k.mMotionTypeB == JPH::EMotionType::Kinematic ? "kinematic" : "static";
                contactsHere += fmt::format(" [body {} {} normal {:.2f} {:.2f} {:.2f} dist {:.3f} speed {:.2f} {:.2f} {:.2f}]", k.mBodyB.GetIndexAndSequenceNumber(), motion,
                                        k.mContactNormal.GetX(), k.mContactNormal.GetY(), k.mContactNormal.GetZ(), k.mDistance, k.mLinearVelocity.GetX(),
                                        k.mLinearVelocity.GetY(), k.mLinearVelocity.GetZ());
            }
            log::get("Character")->info("character trace: t {:.3f} pos {:.3f} {:.3f} {:.3f} grounded {} ground {} {} ground speed {:.2f} {:.2f} {:.2f} normal {:.2f} {:.2f} {:.2f} "
                                        "was {:.2f} {:.2f} {:.2f} now {:.2f} {:.2f} {:.2f} launch {}{}",
                                        c.time, double(p.GetX()), double(p.GetY()), double(p.GetZ()), grounded ? 1 : 0, ground.IsInvalid() ? 0u : ground.GetIndexAndSequenceNumber(),
                                        looseHere ? "dynamic" : "fixed", gv.GetX(), gv.GetY(), gv.GetZ(), gn.GetX(), gn.GetY(), gn.GetZ(), current.GetX(), current.GetY(),
                                        current.GetZ(), v.GetX(), v.GetY(), v.GetZ(), launched ? 1 : 0, contactsHere);
        }
    }
    // G540 r3: with small pieces walked through (passMass), the heavier loose ones the capsule still meets are kicked on as
    // before (up to kickMass), unless passKick is 0 (r2: only pushed aside).
    if (grounded && (c.desc.passMass <= 0.0f || c.desc.passKick > 0.0f)) kickLoosePieces(c, move);
    // Standing still (RestingCharacters): on the ground, not asked to move, not jumping or thrown, hardly moving.
    // Judged by what it is asked to do, not by its speed: standing on loose rubble against a barrel it creeps at
    // 0.1 m/s for as long as it stands (PC trace 2026-12-01). Only a real shove (over 0.5 m/s sideways against
    // what it stands on) counts as being moved.
    const JPH::Vec3 slip = current - ch.GetGroundVelocity();
    const bool quietHere = grounded && !c.input.jump && !launched && move.LengthSq() < 0.05f * 0.05f &&
                       slip.GetX() * slip.GetX() + slip.GetZ() * slip.GetZ() < 0.5f * 0.5f;
    c.still = quietHere ? c.still + dt : 0.0f;
    const bool resting = c.still > 0.5f && !settings.standingCharactersWakeSleepers;
    if (resting) restingCharacters.resting.insert(&ch);
    else restingCharacters.resting.erase(&ch);
    // Its weight on a sleeper under its feet: Jolt adds it whenever the character has mass.
    const JPH::BodyID under = ch.GetGroundBodyID();
    const bool onLoose = resting && !under.IsInvalid() && system.GetBodyInterfaceNoLock().GetMotionType(under) == JPH::EMotionType::Dynamic;
    // The body under him is awake but going nowhere: his weight, added every step, shows as speed on it (0.5 m/s
    // a step on a 27 kg barrel, taken out again by the solver), so it never sleeps and slides a centimetre a
    // second (PC 2026-12-01: 14 s awake, 13 cm). Judged by where it is, not its speed: under 2 cm in a second
    // and his weight leaves it alone until he moves or stands on something else.
    if (!onLoose || under != c.underId) {
        c.underId = onLoose ? under : JPH::BodyID();
        c.underFor = 0.0f;
        c.underSettled = false;
        if (onLoose) c.underAt = system.GetBodyInterfaceNoLock().GetCenterOfMassPosition(under);
    } else if (!c.underSettled) {
        c.underFor += dt;
        if (c.underFor >= 1.0f) {
            const JPH::RVec3 at = system.GetBodyInterfaceNoLock().GetCenterOfMassPosition(under);
            c.underSettled = JPH::Vec3(at - c.underAt).Length() < 0.02f;
            c.underAt = at;
            c.underFor = 0.0f;
        }
    }
    if (c.underSettled) restingCharacters.settledUnder[&ch] = under;
    else restingCharacters.settledUnder.erase(&ch);
    const bool onSleeper = onLoose && (c.underSettled || !system.GetBodyInterfaceNoLock().IsActive(under));
    const float mass = ch.GetMass();
    if (onSleeper) ch.SetMass(0.0f);
    JPH::CharacterVirtual::ExtendedUpdateSettings eus;
    eus.mWalkStairsStepUp = JPH::Vec3(0.0f, c.desc.stepUp, 0.0f);
    eus.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.5f, 0.0f);
    const JPH::IgnoreSingleBodyFilter carried(c.ignore); // what it carries passes through it (setCharacterIgnore)
    const JPH::BodyFilter noFilter;
    const JPH::BodyFilter& bodies = c.ignore.IsInvalid() ? noFilter : static_cast<const JPH::BodyFilter&>(carried);
    ch.ExtendedUpdate(dt, gravity, eus, system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery),
                      system.GetDefaultLayerFilter(Layers::kQuery), bodies, {}, *temp);
    if (lifted) {
        // The lift only follows the ground: where the slope (a step's edge) ends under the capsule it
        // would carry on upward and throw the body over the next tread, so it is taken out of the
        // velocity again and a body that left the ground this way is put back down on it.
        JPH::Vec3 after = ch.GetLinearVelocity();
        if (after.GetY() > 0.0f) ch.SetLinearVelocity(JPH::Vec3(after.GetX(), 0.0f, after.GetZ()));
        if (!ch.IsSupported())
            ch.StickToFloor(eus.mStickToFloorStepDown, system.GetDefaultBroadPhaseLayerFilter(Layers::kQuery), system.GetDefaultLayerFilter(Layers::kQuery), bodies, {}, *temp);
    }
    if (onSleeper) ch.SetMass(mass); // after both moves: StickToFloor above is still this standing step
    if (c.desc.passMass > 0.0f) pushPassedPieces(c, move);
    c.input.jump = false; // one jump per press
    if (!held.empty()) {
        // A held body is let go by a character that walks into it or lands on it; one that walks over it leaves it
        // (it is ground, as a sleeping body under a walker is).
        const JPH::Vec3 vHere = ch.GetLinearVelocity();
        if (vHere.Length() > 0.15f) {
            const JPH::BodyID ground = ch.GetGroundBodyID();
            for (const JPH::CharacterContact& k : ch.GetActiveContacts()) {
                if (k.mCharacterB || !isHeld(k.mBodyB) || k.mDistance > 0.1f) continue;
                if (k.mBodyB == ground && k.mContactNormal.GetY() > 0.75f && vHere.GetY() > -1.0f) continue;
                letGo(k.mBodyB, true);
            }
        }
    }
}

// CB 2026-11-26 (Kees: "the rocks never reacted to the player"): Jolt's push (mMaxStrength) only leans on
// what holds the capsule back, and a stone under the step height is slid onto by the capsule's round bottom
// instead, so loose rubble lay still under the feet. Before the move, a light loose body the last step found
// just ahead of the legs (below the knees, a face that turns the walk back, not one stood on) is kicked along
// the walk: at least the walking speed, a little lift and a forward tumble, less the heavier it is up to
// CharacterDesc::kickMass. Heavier pieces are stepped onto or climbed as before.
void JoltWorld::Impl::kickLoosePieces(Character& c, const JPH::Vec3& move) {
    const float speed = move.Length();
    if (c.desc.kickMass <= 0.0f || speed < 0.3f) return;
    JPH::CharacterVirtual& ch = *c.ch;
    const JPH::Vec3 along = move / speed;
    const float feetY = float(ch.GetPosition().GetY());
    const JPH::BodyID ground = ch.GetGroundBodyID();
    for (const JPH::CharacterContact& k : ch.GetActiveContacts()) {
        if (k.mIsSensorB || k.mCharacterB || k.mMotionTypeB != JPH::EMotionType::Dynamic || k.mDistance > 0.15f) continue;
        if (float(k.mPosition.GetY()) > feetY + 0.5f) continue;                 // above the knees: Jolt's push leans on it
        if (k.mContactNormal.GetY() > 0.75f && k.mBodyB == ground) continue;   // stood on
        // (G540 r3) never the piece the feet stand on, however steep: kicked from under the feet, it carried the capsule
        // along at its own speed (7 m/s at a 5 m/s run on the CB heap)
        if (c.desc.passMass > 0.0f && k.mBodyB == ground) continue;
        if (k.mContactNormal.Dot(along) > -0.3f) continue;                       // not in the way of the walk
        JPH::BodyLockWrite lock(system.GetBodyLockInterface(), k.mBodyB);
        if (!lock.Succeeded()) continue;
        JPH::Body& b = lock.GetBody();
        if (!b.IsDynamic() || b.GetObjectLayer() != Layers::kMoving) continue;
        const float mass = 1.0f / std::max(b.GetMotionProperties()->GetInverseMass(), 1e-6f);
        if (mass > c.desc.kickMass) continue;
        const float share = 1.0f - 0.5f * mass / c.desc.kickMass; // the lightest go at the walk, the heaviest half of it
        const JPH::Vec3 v = b.GetLinearVelocity();
        const float want = speed * 1.2f * share;
        const float now = v.Dot(along);
        if (now >= want) continue;
        // the hop sets the upward speed, never adds to it: a piece in touch for several steps was lifted again each step and
        // went up 2 m (G540 r3 follow-up, Kees: kicks that look fun, not pieces flying)
        JPH::Vec3 kicked = v + along * (want - now);
        kicked.SetY(std::max(v.GetY(), 0.6f * share));
        b.SetLinearVelocity(kicked);
        if (b.GetAngularVelocity().Length() < 6.0f) // tumbles forward (once: not spun up a step at a time)
            b.SetAngularVelocity(b.GetAngularVelocity() + along.Cross(JPH::Vec3::sAxisY()) * (-4.0f * share));
        if (!b.IsActive()) system.GetBodyInterfaceNoLock().ActivateBody(k.mBodyB);
    }
}

// G540: the small pieces the capsule walked through this step (RestingCharacters::OnContactValidate) are kicked by the
// feet (Kees 13 Dec, r3: "the old way, where he actually kicks the little pieces to the side, looks more fun ... pieces
// still kicked, but you're not stalled"): once a touch, on along the walk and out to the side they lie on, the lightest at
// 1.3 x the walk + 2 m/s and the heaviest at half that, a low hop and a forward tumble. The walk itself never stops for them.
// passKick 0: only pushed aside along the ground (no lift, a roll, at most 0.9 x the walk). One already moving away that
// fast is left alone, and a character standing still kicks nothing.
void JoltWorld::Impl::pushPassedPieces(Character& c, const JPH::Vec3& move) {
    auto it = restingCharacters.pass.find(c.ch.GetPtr());
    if (it == restingCharacters.pass.end()) return;
    std::vector<JPH::BodyID> passed;
    passed.swap(it->second.passed);
    const float speed = move.Length();
    if (speed < 0.3f || passed.empty()) return;
    const JPH::Vec3 along = move / speed;
    const JPH::RVec3 feet = c.ch->GetPosition();
    const float kick = std::max(0.0f, c.desc.passKick);
    if (it->second.kickedAt.size() > 256)
        for (auto k = it->second.kickedAt.begin(); k != it->second.kickedAt.end();) k = c.time - k->second > 1.0 ? it->second.kickedAt.erase(k) : std::next(k);
    for (const JPH::BodyID& id : passed) {
        JPH::BodyLockWrite lock(system.GetBodyLockInterface(), id);
        if (!lock.Succeeded()) continue;
        JPH::Body& b = lock.GetBody();
        if (!b.IsDynamic()) continue;
        JPH::Vec3 away = JPH::Vec3(b.GetCenterOfMassPosition() - feet);
        away.SetY(0.0f);
        const float d = away.Length();
        if (d > c.desc.radius + 0.3f) continue; // only what is round the legs
        // only on the ground at the feet, and once a touch: a piece flying along beside the legs isn't kicked again and again
        if (float(b.GetCenterOfMassPosition().GetY() - feet.GetY()) > c.desc.passHeight + 0.1f) continue;
        if (kick > 0.0f) {
            double& last = it->second.kickedAt[id.GetIndexAndSequenceNumber()];
            if (last > 0.0 && c.time - last < 0.6) continue;
            last = c.time;
        }
        away = d > 1e-4f ? away / d : along;
        // out to the side it lies on, more the further aside (straight ahead: along the walk)
        const JPH::Vec3 side = away - along * away.Dot(along);
        JPH::Vec3 dir = along + side * (kick > 0.0f ? 1.2f : 1.0f);
        dir.SetY(0.0f);
        dir = dir.Length() > 1e-4f ? dir.Normalized() : along;
        const float share = 1.0f - 0.5f * std::min(1.0f, (1.0f / std::max(b.GetMotionProperties()->GetInverseMass(), 1e-6f)) / c.desc.passMass);
        // (r3, Kees 13 Dec: the kicked pieces should scatter like before, "more fun"): about 1.3x the walk plus 2 m/s and a hop
        const float want = kick > 0.0f ? (1.3f * speed + 2.0f) * share * kick : speed * (share - 0.1f);
        const JPH::Vec3 v = b.GetLinearVelocity();
        const float now = v.Dot(dir);
        if (now >= want) continue;
        const float lift = kick > 0.0f ? std::min(1.0f * share * kick, 1.5f) : 0.0f; // a low hop: about 5 cm up
        JPH::Vec3 kicked = v + dir * (want - now);
        kicked.SetY(std::max(v.GetY(), lift)); // sets, never adds (see kickLoosePieces)
        b.SetLinearVelocity(kicked);
        b.SetAngularVelocity(b.GetAngularVelocity() + dir.Cross(JPH::Vec3::sAxisY()) * (-(kick > 0.0f ? 4.0f * share * kick : 2.0f * want)));
        if (!b.IsActive()) system.GetBodyInterfaceNoLock().ActivateBody(id);
    }
}

// Each assisted body's velocity pulled toward what reaches its target in
// `reach` seconds (what keeps a hit character standing), plus what
// gravity takes away in a step, so it holds its height instead of sagging.
void JoltWorld::Impl::applyAssist(Ragdoll& rd, float dt) {
    if (rd.assist <= 0.0f) return;
    constexpr float reach = 0.15f, share = 0.35f;
    const glm::vec3 gravity = toG(system.GetGravity());
    for (const auto& [index, target] : rd.assisted) {
        const JPH::BodyID body(rd.bodies[static_cast<size_t>(index)]);
        JPH::RVec3 pos;
        JPH::Quat rot;
        bodies().GetPositionAndRotation(body, pos, rot);
        const glm::vec3 p(float(pos.GetX()), float(pos.GetY()), float(pos.GetZ()));
        const glm::quat r(rot.GetW(), rot.GetX(), rot.GetY(), rot.GetZ());
        const glm::vec3 wantV = (glm::vec3(target[3]) - p) / reach - gravity * dt / share;
        glm::quat err = glm::normalize(rotationOf(target) * glm::inverse(r));
        if (err.w < 0.0f) err = -err;
        const float angle = 2.0f * std::acos(std::clamp(err.w, -1.0f, 1.0f));
        const glm::vec3 axis(err.x, err.y, err.z);
        const glm::vec3 wantW = glm::length(axis) > 1e-6f ? glm::normalize(axis) * (angle / reach) : glm::vec3(0.0f);
        const glm::vec3 v = toG(bodies().GetLinearVelocity(body)), w = toG(bodies().GetAngularVelocity(body));
        bodies().SetLinearAndAngularVelocity(body, toJ(glm::mix(v, wantV, rd.assist * share)), toJ(glm::mix(w, wantW, rd.assist * share)));
    }
}

// ---- The still part of a heap rests early (Settings::stillPartsRest; research/contact-theory.md, section 43).

namespace {
constexpr float kStillSpeed = 0.03f; // m/s and
constexpr float kStillSpin = 0.1f;   // rad/s: slower than both is still
constexpr float kLetGoSpeed = 0.15f; // m/s coming into a held body where it touches it: faster lets that one go
// (only coming in: a crumb rattling or spinning on a held piece while it moves off it is no blow. Counted by its speed at
// the touch, the spin of a few loose crumbs let ~20 held pieces a second go in the KD sledge wreck and the heap never
// slept, G479.)
constexpr float kFastSpeed = 1.0f;   // m/s: what moves faster lets go what it is about to reach
constexpr float kPushedFor = 0.5f;   // s something moves into it at more than kStillSpeed: let go
constexpr float kNear = 1.0f;        // m round it in which nothing may be awake before it becomes an ordinary sleeper
constexpr float kAloneFor = 1.0f;    // s with nothing awake touching it: an ordinary sleeping body again
} // namespace

void JoltWorld::Impl::hold(const JPH::BodyID& id) {
    JPH::BodyInterface& bi = system.GetBodyInterfaceNoLock();
    bi.SetMotionType(id, JPH::EMotionType::Kinematic, JPH::EActivation::DontActivate);
    bi.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    bi.DeactivateBody(id);
    heldFlag[id.GetIndex()] = 1;
    held[id.GetIndexAndSequenceNumber()] = {};
    ++heldCount;
}

void JoltWorld::Impl::letGo(const JPH::BodyID& id, bool wake) {
    if (!held.erase(id.GetIndexAndSequenceNumber())) return;
    heldFlag[id.GetIndex()] = 0;
    ++letGoCount[size_t(letGoWhy)];
    JPH::BodyInterface& bi = system.GetBodyInterfaceNoLock();
    if (bi.IsAdded(id)) bi.SetMotionType(id, JPH::EMotionType::Dynamic, wake ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
}

void JoltWorld::Impl::letGoIn(const JPH::AABox& box) {
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
    system.GetBroadPhaseQuery().CollideAABox(box, hits, system.GetDefaultBroadPhaseLayerFilter(Layers::kQueryDebris), system.GetDefaultLayerFilter(Layers::kQueryDebris));
    for (const JPH::BodyID& id : hits.mHits)
        if (isHeld(id)) letGo(id, true);
}

bool JoltWorld::Impl::awakeNear(const JPH::BodyID& id) {
    JPH::BodyInterface& bi = system.GetBodyInterfaceNoLock();
    JPH::AABox box = bi.GetTransformedShape(id).GetWorldSpaceBounds();
    box.ExpandBy(JPH::Vec3::sReplicate(kNear));
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> hits;
    system.GetBroadPhaseQuery().CollideAABox(box, hits, system.GetDefaultBroadPhaseLayerFilter(Layers::kQueryDebris), system.GetDefaultLayerFilter(Layers::kQueryDebris));
    for (const JPH::BodyID& other : hits.mHits)
        if (other != id && bi.IsActive(other)) return true;
    return false;
}

// Before a step: what is fast, and what a game moves by hand (a kinematic body touches no held one, so it would pass
// through it): everything held on its way this step and the next is let go before it gets there. Before the step, not
// after it: a piece a blast or a split set flying since the last step met the held ones as walls in its first step,
// and so bounced off differently than with the rest off (G480).
void JoltWorld::Impl::letGoAhead(float dt) {
    if (held.empty()) return;
    const JPH::BodyLockInterface& locks = system.GetBodyLockInterfaceNoLock();
    JPH::BodyIDVector active;
    system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    for (const JPH::BodyID& id : active) {
        const JPH::Body* b = locks.TryGetBody(id);
        if (!b) continue;
        const float speed = b->GetLinearVelocity().Length(), spin = b->GetAngularVelocity().Length();
        if (!(b->IsKinematic() ? speed > 1e-4f || spin > 1e-4f : speed > kFastSpeed)) continue;
        JPH::AABox box = b->GetWorldSpaceBounds(), ahead = box;
        ahead.Translate(b->GetLinearVelocity() * (2.0f * dt));
        box.Encapsulate(ahead);
        box.ExpandBy(JPH::Vec3::sReplicate(0.05f));
        letGoWhy = b->IsKinematic() ? kWhySweep : kWhyFast;
        letGoIn(box);
        letGoWhy = kWhyOther;
        if (held.empty()) return;
    }
}

void JoltWorld::Impl::restStillParts(float dt) {
    JPH::BodyInterface& bi = system.GetBodyInterfaceNoLock();
    const JPH::BodyLockInterface& locks = system.GetBodyLockInterfaceNoLock();
    std::vector<SeenHeld> seen;
    {
        std::lock_guard<std::mutex> lock(seenMutex);
        seen.swap(seenHeld);
    }
    if (!held.empty()) {
        // What touched each held body this step, and how fast.
        std::sort(seen.begin(), seen.end(), [](const SeenHeld& a, const SeenHeld& b) { return a.held != b.held ? a.held < b.held : a.other < b.other; });
        std::vector<std::pair<uint32_t, int>> awake;
        std::vector<uint32_t> asleep, touchersHere;
        for (auto& [id, h] : held) {
            touchersHere.clear();
            float pushing = 0.0f;
            FastTouch why{};
            bool deep = false;
            for (auto s = std::lower_bound(seen.begin(), seen.end(), id, [](const SeenHeld& a, uint32_t key) { return a.held < key; }); s != seen.end() && s->held == id; ++s) {
                if (touchersHere.empty() || touchersHere.back() != s->other) touchersHere.push_back(s->other);
                deep = deep || s->deep;
                if (const JPH::Body* other = locks.TryGetBody(JPH::BodyID(s->other))) {
                    const JPH::Vec3 speed = other->GetPointVelocity(s->at);
                    if (restLog && speed.Dot(s->into) > pushing)
                        why = {speed.Length(), other->GetLinearVelocity().Length(), other->GetAngularVelocity().Length(), speed.Dot(s->into)};
                    pushing = std::max(pushing, speed.Dot(s->into));
                }
            }
            // Something that touched it is gone: removed, or moving and no longer touching (it may have stood on it).
            bool left = false;
            for (uint32_t was : h.touchers) {
                if (std::binary_search(touchersHere.begin(), touchersHere.end(), was)) continue;
                const JPH::BodyID other(was);
                if (isHeld(other)) continue;
                // Awake but still itself: the touch only flickered (two things a hair apart). Letting go for that woke
                // a heap of boxes again and again, and it never slept.
                if (!bi.IsAdded(other) || (bi.IsActive(other) && (bi.GetLinearVelocity(other).Length() > kStillSpeed || bi.GetAngularVelocity(other).Length() > kStillSpin))) {
                    left = true;
                    break;
                }
            }
            h.alone = touchersHere.empty() ? h.alone + dt : 0.0f;
            h.touchers = touchersHere;
            // A slow push (a cart leaned on, a thing sinking in) is no jitter: it keeps coming the same way.
            h.pushed = pushing > kStillSpeed ? h.pushed + dt : 0.0f;
            // Something awake is pressed into it: held, it cannot give way, and the other one is squeezed against it for
            // good (one piece of 600 stayed awake for ever, and more pairs were left deeper than 2 mm).
            const bool hit = pushing > kLetGoSpeed;
            if (left || deep || hit || h.pushed >= kPushedFor)
                awake.emplace_back(id, left ? kWhyLeft : deep ? kWhyDeep : hit ? kWhyFast : kWhyPushed);
            if (restLog && !left && !deep && hit) fastTouches.push_back(why);
            else if (h.alone >= kAloneFor) {
                // An ordinary sleeper is woken by the lightest touch and wakes its neighbours in turn: with something
                // restless near, a heap of them woke in waves (446 of 600 a second after 2 were awake). It stays held
                // until nothing awake is near.
                if (awakeNear(JPH::BodyID(id))) h.alone = 0.0f;
                else asleep.push_back(id);
            }
        }
        for (const auto& [id, why] : awake) {
            letGoWhy = why;
            letGo(JPH::BodyID(id), true);
        }
        letGoWhy = kWhyAsleep;
        for (uint32_t id : asleep) letGo(JPH::BodyID(id), false);
        letGoWhy = kWhyOther;
    }
    JPH::BodyIDVector active;
    system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::unordered_map<uint32_t, float> stillNow;
    std::vector<JPH::BodyID> toHold;
    for (const JPH::BodyID& id : active) {
        const JPH::Body* b = locks.TryGetBody(id);
        if (!b) continue;
        const float speed = b->GetLinearVelocity().Length(), spin = b->GetAngularVelocity().Length();
        const uint32_t key = id.GetIndexAndSequenceNumber();
        const bool deep = id.GetIndex() < pressedSize && pressed[id.GetIndex()].exchange(0, std::memory_order_relaxed) != 0;
        if (deep || !b->IsDynamic() || speed > kStillSpeed || spin > kStillSpin || !loose.count(key)) continue;
        const auto was = stillFor.find(key);
        const float still = (was == stillFor.end() ? 0.0f : was->second) + dt;
        if (still >= settings.stillPartsRestAfter && !jointed(key)) toHold.push_back(id);
        else stillNow.emplace(key, still);
    }
    stillFor.swap(stillNow);
    for (const JPH::BodyID& id : toHold) hold(id);
    if (restLog && (restLogT += dt) >= 1.0f) {
        restLogT = 0.0f;
        const auto& n = letGoCount;
        log::get("Physics")->info("still parts rest: {} held now, {} held this second; let go: {} left, {} pressed in, {} fast, {} pushed, {} alone "
                     "(asleep), {} moved by hand, {} other (calls, removals); {} awake",
                     held.size(), heldCount, n[kWhyLeft], n[kWhyDeep], n[kWhyFast], n[kWhyPushed], n[kWhyAsleep], n[kWhySweep],
                     n[kWhyOther], system.GetNumActiveBodies(JPH::EBodyType::RigidBody));
        if (!fastTouches.empty()) {
            // middle and largest of each, over the "fast" let-gos of this second
            auto mid = [&](float FastTouch::*f) {
                std::vector<float> v;
                v.reserve(fastTouches.size());
                for (const FastTouch& t : fastTouches) v.push_back(t.*f);
                std::sort(v.begin(), v.end());
                return std::pair<float, float>(v[v.size() / 2], v.back());
            };
            const auto at = mid(&FastTouch::at), own = mid(&FastTouch::own), spin = mid(&FastTouch::spin), in = mid(&FastTouch::in);
            const size_t turning = size_t(std::count_if(fastTouches.begin(), fastTouches.end(), [](const FastTouch& t) { return t.own <= kLetGoSpeed; }));
            log::get("Physics")->info("still parts rest: the fast let-gos, middle/most: speed where it touched {:.2f}/{:.2f} m/s, own speed {:.2f}/{:.2f} m/s, "
                                      "spin {:.2f}/{:.2f} rad/s, coming in {:.2f}/{:.2f} m/s; {} of {} only fast by turning",
                                      at.first, at.second, own.first, own.second, spin.first, spin.second, in.first, in.second, turning, fastTouches.size());
            fastTouches.clear();
        }
        letGoCount = {};
        heldCount = 0;
    }
}

void JoltWorld::Impl::reportRestless(float dt) {
    constexpr float kLookEvery = 0.25f;  // s between looks
    constexpr float kQuietMove = 0.005f; // m from where it was: it has not gone anywhere
    constexpr float kAwakeFor = 10.0f;   // s awake there: Jolt would have put it to sleep long before
    quietLook += dt;
    quietReportIn -= dt;
    if (quietLook < kLookEvery) return;
    const float step = quietLook;
    quietLook = 0.0f;
    JPH::BodyIDVector active;
    system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
    std::unordered_map<uint32_t, Quiet> now;
    std::vector<uint32_t> restless;
    const JPH::BodyLockInterface& locks = system.GetBodyLockInterfaceNoLock(); // between steps, from the thread that steps
    for (const JPH::BodyID& id : active) {
        const JPH::Body* b = locks.TryGetBody(id);
        if (!b || !b->IsDynamic()) continue;
        const uint32_t key = id.GetIndexAndSequenceNumber();
        const JPH::RVec3 at = b->GetPosition();
        Quiet q{ at, 0.0f };
        if (const auto was = quiet.find(key);
            was != quiet.end() && double((at - was->second.at).LengthSq()) < double(kQuietMove) * double(kQuietMove))
            q = Quiet{ was->second.at, was->second.since + step };
        if (q.since >= kAwakeFor) restless.push_back(key);
        now.emplace(key, q);
    }
    quiet.swap(now);
    if (quietReportIn > 0.0f) return;
    quietReportIn = 10.0f;
    if (!restless.empty()) {
        // Named by the call that woke them, most bodies first, then a few of them.
        std::unordered_map<std::string, size_t> byCall;
        for (uint32_t key : restless) {
            const auto w = woken.find(key);
            ++byCall[w == woken.end() ? std::string("no call (something next to it moves, or Jolt's own)") : std::string(w->second.by)];
        }
        std::vector<std::pair<std::string, size_t>> calls(byCall.begin(), byCall.end());
        std::sort(calls.begin(), calls.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::string text;
        for (const auto& [call, n] : calls) text += (text.empty() ? "" : ", ") + std::to_string(n) + " by " + call;
        std::string some;
        for (size_t k = 0; k < restless.size() && k < 3; ++k) {
            const JPH::Body* b = locks.TryGetBody(JPH::BodyID(restless[k]));
            if (!b) continue;
            const JPH::RVec3 p = b->GetPosition();
            const auto w = woken.find(restless[k]);
            some += fmt::format("{}body {} at ({:.1f}, {:.1f}, {:.1f}) {:.3f} m/s, woken {} times", some.empty() ? "" : "; ", restless[k],
                                double(p.GetX()), double(p.GetY()), double(p.GetZ()), double(b->GetLinearVelocity().Length()),
                                w == woken.end() ? 0u : w->second.times);
        }
        log::get("Physics")->warn("physics: {} bodies have been awake for {:.0f} s without moving (Jolt would have put them to sleep), {} "
                                  "awake in all: {}. {}",
                                  restless.size(), kAwakeFor, active.size(), text, some);
    }
    woken.clear();
}

void JoltWorld::step(float dt) {
    if (dt <= 0.0f) return;
    if (!m->kinematic.empty()) {
        // The velocity that takes each kinematic body to its target in the time it has left (what moveKinematic used to do at once).
        m->kinematic.beforeStep(
            dt,
            [this](uint32_t body, const glm::vec3& position, const glm::quat& rotation, float time) {
                const JPH::BodyID id(body);
                if (!m->bodies().IsAdded(id)) return;
                // Told to stay where it is (a mannequin's arms that have come down, moved every frame anyway): stopped, not moved,
                // so it can fall asleep. Moved by zero, Jolt woke it and so everything it touches: a shirt on it was woken the
                // update after it fell asleep, again and again.
                JPH::RVec3 at;
                JPH::Quat turn;
                m->bodies().GetPositionAndRotation(id, at, turn);
                const JPH::Quat to = toJ(glm::normalize(rotation));
                if (double((at - toJR(position)).LengthSq()) < 1e-14 && std::abs(std::abs(turn.Dot(to)) - 1.0f) < 1e-7f) {
                    m->bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
                    return;
                }
                m->bodies().MoveKinematic(id, toJR(position), to, time);
            },
            [this](uint32_t b) {
                const JPH::BodyID id(b);
                if (m->bodies().IsAdded(id) && m->bodies().GetMotionType(id) == JPH::EMotionType::Kinematic) m->bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
            });
    }
    auto t0 = std::chrono::steady_clock::now();
    Stopwatch lap;
    StepParts& parts = m->stepParts;
    parts = {};
    {
        KHY_PROFILE_SCOPE("Jolt.characters");
        for (auto& [id, rd] : m->ragdolls) m->applyAssist(rd, dt);
        for (auto& [id, c] : m->characters) {
            if (c.manual) continue;
            const JPH::RVec3 p = c.ch->GetPosition();
            c.drawFrom = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
            m->stepCharacter(c, dt);
            ++parts.characters;
        }
    }
    parts.charactersMs = lap.lapMs();
    {
        KHY_PROFILE_SCOPE("Jolt.update");
        // One collision step per 1/60 s (more for bigger steps), cut in
        // sub-steps while cloth is being kept from going through cloth
        // (ClothSystem::beginStep).
        int collisionSteps = std::max(1, static_cast<int>(std::ceil(dt * 60.0f - 0.01f))) * std::max(1, m->settings.stepsPerFrame);
        if (m->cloth) collisionSteps *= m->cloth->beginStep();
        m->mapLookAhead.beginStep(dt / float(collisionSteps));
        m->touching.store(0, std::memory_order_relaxed);
        if (m->settings.stillPartsRest) m->letGoAhead(dt);
        for (auto& [id, v] : m->vehicles)
            if ((v.bike || v.uprightLeft > 0.0f) && v.running) m->bikeBeforeStep(v, dt);
            else if (v.arcadeGrip > 0.0f && v.running) m->carBeforeStep(v, dt);
        if (m->timedJobs) m->timedJobs->beginStep();
        if (!m->loadWatch.empty()) m->loadsBeforeStep();
        {
            // Settings::pushOutSpeed: a push round moves an overlapping touch point apart by Baumgarte times its depth, the
            // depth first cut to mMaxPenetrationDistance (Jolt: 0.2 x 0.2 m = 4 cm a round). Jolt solves a pair's touch
            // points one after another, and each still sees the cut depth while the overlap is deep, so a face on a face
            // (4 points, as many as a reduced manifold keeps) is moved 4 times that a round [theory, read from Jolt 5.6
            // ContactConstraintManager::sSolvePositionConstraint]. Cut so that 4 points over all the rounds of one
            // collision step move the pair at most pushOutSpeed x the step's time; a single point (a ball) a quarter of it.
            JPH::PhysicsSettings ps = m->system.GetPhysicsSettings();
            float cut = JPH::PhysicsSettings{}.mMaxPenetrationDistance;
            if (m->settings.pushOutSpeed > 0.0f) {
                const float rounds = float(std::max<JPH::uint>(1, ps.mNumPositionSteps));
                const float base = std::clamp(m->settings.pushOutSpeed * (dt / float(collisionSteps)) /
                                                  (std::max(ps.mBaumgarte, 0.01f) * rounds * 4.0f), 0.001f, cut);
                m->cutBase.store(base, std::memory_order_relaxed);
                cut = std::min(base * m->pushOutGrow, cut);
            }
            if (ps.mMaxPenetrationDistance != cut) {
                ps.mMaxPenetrationDistance = cut;
                m->system.SetPhysicsSettings(ps);
            }
        }
        const JPH::EPhysicsUpdateError full = m->system.Update(dt, collisionSteps, m->temp.get(), m->jobs.get());
        if (full != JPH::EPhysicsUpdateError::None && !std::exchange(m->roomSaid, true))
            log::get("Physics")->warn("more bodies touch than a step has room for ({} pairs, {} contacts): touches are dropped and bodies can sink "
                                      "into each other. {} of at most {} bodies are awake; a higher RigidWorld::Settings::maxBodies makes more room",
                                      m->roomPairs, m->roomContacts, m->system.GetNumActiveBodies(JPH::EBodyType::RigidBody), m->settings.maxBodies);
        if (!m->loadWatch.empty()) m->loadsAfterStep(dt, collisionSteps);
        if (m->settings.pushOutSpeed > 0.0f) {
            // Pairs the cut has held for half a second in a row: the cut grows back toward Jolt's own (see clampedFor).
            bool held = false, deep = false;
            {
                std::lock_guard<std::mutex> lock(m->clampedMutex);
                std::erase_if(m->clampedFor, [&](const auto& kv) { return m->clampedSeen.count(kv.first) == 0; });
                for (const uint64_t key : m->clampedSeen) held = (m->clampedFor[key] += dt) >= 0.5f || held;
                deep = !m->clampedSeen.empty();
                m->clampedSeen.clear();
            }
            // Grows while a pair is held; stays put while any pair is still deep; shrinks after a second with none (r3).
            m->clampedQuiet = deep ? 0.0f : m->clampedQuiet + dt;
            if (held) m->pushOutGrow = std::min(m->pushOutGrow * 1.25f, 1000.0f);
            else if (m->clampedQuiet >= 1.0f) m->pushOutGrow = std::max(1.0f, m->pushOutGrow * 0.9f);
        }
        parts.updateWaitMs = m->timedJobs ? m->timedJobs->waitedMs() : 0.0;
        m->mapLookAhead.endStep();
        if (m->cloth) m->cloth->endStep();
        if (m->settings.stillPartsRest) m->restStillParts(dt);
        m->reportRestless(dt);
        parts.touchingPairs = m->touching.load(std::memory_order_relaxed) / size_t(collisionSteps);
    }
    parts.updateMs = lap.lapMs();
    m->lastDt = dt;
    {
        KHY_PROFILE_SCOPE("Jolt.vehicles");
        for (auto& [id, v] : m->vehicles) {
            if (v.out) continue;
            if (v.parked) {
                // Something woke the body during the step (a hit, a push, a call that moves it): it drives again.
                if (!m->bodies().IsActive(JPH::BodyID(v.body))) continue;
                m->unpark(id, v);
            }
            m->updateTyres(v, dt);
        }
    }
    if (!m->loads.empty()) m->carryLoads(dt);
    parts.vehiclesMs = lap.lapMs();
    parts.awakeBodies = m->system.GetNumActiveBodies(JPH::EBodyType::RigidBody);
    parts.heldBodies = m->held.size();
    m->simulatedTime += static_cast<double>(dt);
    m->stepMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// ---- vehicles (khy/Vehicle.h)

namespace {

glm::mat4 toG(JPH::RMat44Arg t) {
    glm::mat4 out(1.0f);
    for (int c = 0; c < 3; ++c) out[c] = glm::vec4(toG(t.GetColumn3(static_cast<JPH::uint>(c))), 0.0f);
    const JPH::RVec3 p = t.GetTranslation();
    out[3] = glm::vec4(float(p.GetX()), float(p.GetY()), float(p.GetZ()), 1.0f);
    return out;
}

} // namespace

RigidWorld::VehicleId JoltWorld::addVehicle(const VehicleDesc& d) {
    if (d.wheels.empty()) return 0;
    // The chassis: a box or a hull, its centre of mass moved (low: a car
    // that corners instead of rolling over).
    JPH::ShapeRefC shape;
    if (d.hull.size() >= 4) {
        JPH::Array<JPH::Vec3> pts;
        pts.reserve(d.hull.size());
        for (const glm::vec3& p : d.hull) pts.push_back(toJ(p));
        JPH::ShapeSettings::ShapeResult r = JPH::ConvexHullShapeSettings(pts, 0.02f).Create();
        if (!r.HasError()) shape = r.Get();
    }
    if (!shape && !d.boxes.empty()) {
        JPH::StaticCompoundShapeSettings parts;
        for (const VehicleDesc::Box& b : d.boxes) {
            const glm::vec3 half = glm::max(b.halfExtents, glm::vec3(0.02f));
            const float rounding = std::min(0.05f, 0.5f * std::min(half.x, std::min(half.y, half.z)));
            parts.AddShape(toJ(b.center), toJ(glm::normalize(b.rotation)), new JPH::BoxShapeSettings(toJ(half), rounding));
        }
        JPH::ShapeSettings::ShapeResult r = parts.Create();
        if (!r.HasError()) shape = r.Get();
    }
    if (!shape) {
        JPH::RotatedTranslatedShapeSettings box(toJ(d.boxOffset), JPH::Quat::sIdentity(),
                                                new JPH::BoxShapeSettings(toJ(glm::max(d.halfExtents, glm::vec3(0.05f))), 0.05f));
        JPH::ShapeSettings::ShapeResult r = box.Create();
        if (r.HasError()) return 0;
        shape = r.Get();
    }
    JPH::ShapeSettings::ShapeResult offset = JPH::OffsetCenterOfMassShapeSettings(toJ(d.centerOfMassOffset), shape).Create();
    if (offset.HasError()) return 0;
    JPH::BodyCreationSettings bcs(offset.Get(), toJR(d.position), toJ(glm::normalize(d.rotation)), JPH::EMotionType::Dynamic, Layers::kMoving);
    bcs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    bcs.mMassPropertiesOverride.mMass = std::max(1.0f, d.mass);
    bcs.mFriction = d.friction;
    bcs.mRestitution = d.restitution;
    bcs.mUserData = d.material;
    bcs.mMotionQuality = JPH::EMotionQuality::LinearCast; // 60 m/s into a wall: no tunnelling
    JPH::Body* body = m->bodies().CreateBody(bcs);
    if (!body) return 0;
    m->bodies().AddBody(body->GetID(), JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vcs;
    vcs.mUp = JPH::Vec3::sAxisY();
    vcs.mForward = JPH::Vec3::sAxisZ();
    std::vector<JPH::WheelSettingsWV*> wheelSettings;
    for (const VehicleWheelDesc& w : d.wheels) {
        JPH::WheelSettingsWV* ws = new JPH::WheelSettingsWV;
        wheelSettings.push_back(ws);
        ws->mPosition = toJ(w.position);
        const float caster = glm::radians(glm::clamp(w.casterDegrees, -60.0f, 60.0f));
        ws->mSuspensionDirection = JPH::Vec3(0.0f, -1.0f, std::tan(caster)).Normalized(); // down and forward along the fork
        if (w.casterDegrees != 0.0f) ws->mSteeringAxis = -ws->mSuspensionDirection;
        ws->mRadius = std::max(0.05f, w.radius);
        ws->mWidth = std::max(0.02f, w.width);
        ws->mSuspensionMinLength = std::max(0.0f, w.suspensionMin);
        ws->mSuspensionMaxLength = std::max(ws->mSuspensionMinLength + 0.01f, w.suspensionMax);
        ws->mSuspensionSpring.mFrequency = w.suspensionFrequency;
        ws->mSuspensionSpring.mDamping = w.suspensionDamping;
        ws->mMaxSteerAngle = glm::radians(w.maxSteerDegrees);
        ws->mMaxBrakeTorque = w.maxBrakeTorque;
        ws->mMaxHandBrakeTorque = w.maxHandBrakeTorque;
        const float slide = glm::clamp(w.slideGrip, 0.05f, 1.0f);
        ws->mLongitudinalFriction.Clear();
        ws->mLongitudinalFriction.Reserve(4);
        ws->mLongitudinalFriction.AddPoint(0.0f, 0.0f);
        ws->mLongitudinalFriction.AddPoint(0.06f, w.longitudinalGrip);
        ws->mLongitudinalFriction.AddPoint(0.2f, w.longitudinalGrip * (0.5f + 0.5f * slide));
        ws->mLongitudinalFriction.AddPoint(1.0f, w.longitudinalGrip * slide);
        ws->mLateralFriction.Clear();
        ws->mLateralFriction.Reserve(4);
        ws->mLateralFriction.AddPoint(0.0f, 0.0f);
        ws->mLateralFriction.AddPoint(3.0f, w.lateralGrip);
        ws->mLateralFriction.AddPoint(20.0f, w.lateralGrip * (0.5f + 0.5f * slide));
        ws->mLateralFriction.AddPoint(90.0f, w.lateralGrip * slide);
        vcs.mWheels.push_back(ws);
    }
    const bool bike = !d.towed && d.maxLeanDegrees > 0.0f && d.wheels.size() == 2;
    const int pairs = static_cast<int>(d.wheels.size()) / 2;
    // Jolt hands an anti-roll bar's impulse to the suspension as a velocity
    // bias, which the solver multiplies by the suspension's (softened)
    // effective mass: a bar given in N/m came out ~58x stiffer (BUG-090).
    // solverMass is that mass at 60 Hz, worked out as Jolt does it.
    auto solverMass = [&](const JPH::WheelSettingsWV& ws) {
        const JPH::MotionProperties* mp = body->GetMotionProperties();
        const JPH::Vec3 at = ws.mPosition + 0.5f * (ws.mSuspensionMinLength + ws.mSuspensionMaxLength) * ws.mSuspensionDirection;
        const JPH::Vec3 arm = at.Cross(-JPH::Vec3::sAxisY());
        const float effectiveMass = 1.0f / (mp->GetInverseMass() + arm.Dot(mp->GetLocalSpaceInverseInertia().Multiply3x3(arm)));
        const float omega = 2.0f * JPH::JPH_PI * ws.mSuspensionSpring.mFrequency;
        const float k = effectiveMass * omega * omega, c = 2.0f * effectiveMass * ws.mSuspensionSpring.mDamping * omega, dt = 1.0f / 60.0f;
        return 1.0f / (1.0f / effectiveMass + 1.0f / (dt * (c + dt * k)));
    };
    if (d.antiRollStiffness > 0.0f && !bike)
        for (int a = 0; a < pairs; ++a) {
            JPH::VehicleAntiRollBar bar;
            bar.mLeftWheel = 2 * a;
            bar.mRightWheel = 2 * a + 1;
            const float mass = 0.5f * (solverMass(*wheelSettings[size_t(bar.mLeftWheel)]) + solverMass(*wheelSettings[size_t(bar.mRightWheel)]));
            bar.mStiffness = d.antiRollStiffness / mass;
            vcs.mAntiRollBars.push_back(bar);
        }
    JPH::WheeledVehicleControllerSettings* cs;
    if (bike) {
        auto* moto = new JPH::MotorcycleControllerSettings;
        moto->mMaxLeanAngle = glm::radians(glm::clamp(d.maxLeanDegrees, 1.0f, 70.0f));
        cs = moto;
    } else {
        cs = new JPH::WheeledVehicleControllerSettings;
    }
    cs->mEngine.mMaxTorque = d.maxTorque;
    cs->mEngine.mMinRPM = d.minRpm;
    cs->mEngine.mMaxRPM = std::max(d.minRpm + 100.0f, d.maxRpm);
    cs->mTransmission.mMode = d.manualGearbox ? JPH::ETransmissionMode::Manual : JPH::ETransmissionMode::Auto;
    cs->mTransmission.mGearRatios.clear();
    for (float g : d.gearRatios) cs->mTransmission.mGearRatios.push_back(g);
    if (cs->mTransmission.mGearRatios.empty()) cs->mTransmission.mGearRatios.push_back(1.0f);
    cs->mTransmission.mReverseGearRatios.clear();
    cs->mTransmission.mReverseGearRatios.push_back(d.reverseRatio);
    cs->mTransmission.mShiftUpRPM = d.shiftUpRpm;
    cs->mTransmission.mShiftDownRPM = d.shiftDownRpm;
    cs->mTransmission.mSwitchTime = d.gearSwitchSeconds;
    cs->mTransmission.mClutchReleaseTime = d.gearSwitchSeconds * 0.6f;
    cs->mTransmission.mSwitchLatency = d.gearSwitchSeconds;
    std::vector<int> driven = d.drivenAxles;
    if (driven.empty()) driven.push_back(std::max(0, pairs - 1));
    if (d.towed) driven.clear(); // a trailer: no differential, so the engine turns none of its wheels
    if (bike) { // one differential with only the rear wheel on it
        driven.clear();
        JPH::VehicleDifferentialSettings diff;
        diff.mLeftWheel = -1;
        diff.mRightWheel = 1;
        diff.mDifferentialRatio = d.differentialRatio;
        cs->mDifferentials.push_back(diff);
    }
    for (int a : driven) {
        if (a < 0 || a >= pairs) continue;
        JPH::VehicleDifferentialSettings diff;
        diff.mLeftWheel = 2 * a;
        diff.mRightWheel = 2 * a + 1;
        diff.mDifferentialRatio = d.differentialRatio;
        diff.mLimitedSlipRatio = d.limitedSlipRatio;
        cs->mDifferentials.push_back(diff);
    }
    for (JPH::VehicleDifferentialSettings& diff : cs->mDifferentials)
        diff.mEngineTorqueRatio = 1.0f / static_cast<float>(cs->mDifferentials.size());
    vcs.mController = cs;

    const VehicleId id = m->nextVehicle++;
    Impl::Vehicle& v = m->vehicles[id];
    v.body = body->GetID().GetIndexAndSequenceNumber();
    v.constraint = new JPH::VehicleConstraint(*body, vcs);
    v.controller = static_cast<JPH::WheeledVehicleController*>(v.constraint->GetController());
    v.grip.assign(d.wheels.size(), 1.0f);
    v.slipLoss.clear();
    for (const VehicleWheelDesc& w : d.wheels) v.slipLoss.push_back(glm::clamp(w.combinedSlipLoss, 0.0f, 0.95f));
    v.torque = d.maxTorque;
    v.manual = d.manualGearbox;
    v.settings = wheelSettings;
    for (const VehicleWheelDesc& w : d.wheels) {
        v.tyres.emplace_back(w.tyre, m->ambient);
        v.peakLong.push_back(w.longitudinalGrip);
        v.peakLat.push_back(w.lateralGrip);
        v.radius.push_back(std::max(0.05f, w.radius));
    }
    v.ground.assign(d.wheels.size(), GroundGrip::tarmac());
    v.groundMaterial.assign(d.wheels.size(), 0);
    v.mass = std::max(1.0f, d.mass);
    v.nominalLoad = v.mass * 9.81f / static_cast<float>(d.wheels.size());
    if (!bike && d.arcadeGrip > 0.0f && d.wheels.size() >= 2) {
        v.arcadeGrip = std::min(d.arcadeGrip, 60.0f);
        float zMin = d.wheels[0].position.z, zMax = zMin;
        for (const auto& w : d.wheels) { zMin = std::min(zMin, w.position.z); zMax = std::max(zMax, w.position.z); }
        v.wheelbase = std::max(0.5f, zMax - zMin);
    }
    if (bike) {
        v.bike = true;
        v.arcade = d.arcade;
        v.maxLean = glm::radians(glm::clamp(d.maxLeanDegrees, 1.0f, 70.0f));
        v.fallImpulse = std::max(1.0f, d.fallImpulse);
        v.leanRate = glm::clamp(d.arcadeLeanRate, 0.5f, 40.0f);
        v.wheelbase = std::max(0.3f, std::abs(d.wheels[0].position.z - d.wheels[1].position.z));
        // The arcade bike's lean is set each step (bikeBeforeStep), not balanced by Jolt's lean spring.
        if (d.arcade) static_cast<JPH::MotorcycleController*>(v.controller)->EnableLeanController(false);
    }
    // Cylinders: the tyre's width meets kerbs and bumps. Rays for a tracked machine's stand-in wheels
    // (VehicleDesc::wheelRays): Jolt pushes the suspension along the contact's normal, so a big drum's cylinder on a
    // kerb's edge (normal 19 degrees from up) shoved the roller back (G697); a ray steps onto the kerb's top instead.
    // KHY_TRACK_RAYS=0: cylinders for every vehicle (the A/B). kQuery sees the solid world and other vehicles, not cloth.
    static const bool kTrackRays = [] { const char* e = std::getenv("KHY_TRACK_RAYS"); return !(e && e[0] == '0'); }();
    if (d.wheelRays && kTrackRays) {
        if (!m->wheelRayTester) m->wheelRayTester = new JPH::VehicleCollisionTesterRay(Layers::kQuery);
        v.constraint->SetVehicleCollisionTester(m->wheelRayTester);
    } else {
        if (!m->wheelTester) m->wheelTester = new JPH::VehicleCollisionTesterCastCylinder(Layers::kQuery);
        v.constraint->SetVehicleCollisionTester(m->wheelTester);
    }
    const Impl::Vehicle* vp = &v; // stable: unordered_map nodes don't move
    v.controller->SetTireMaxImpulseCallback([vp](JPH::uint wheel, float& outLongitudinal, float& outLateral, float suspensionImpulse,
                                                 float longitudinalFriction, float lateralFriction, float longitudinalSlip, float lateralSlip, float deltaTime) {
        if (wheel >= vp->grip.size()) {
            outLongitudinal = longitudinalFriction * suspensionImpulse;
            outLateral = lateralFriction * suspensionImpulse;
            return;
        }
        const Tyre& tyre = vp->tyres[wheel];
        const GroundGrip& ground = vp->ground[wheel];
        // The grip now: the game's scale, the tyre's heat, air and wear,
        // the ground, and the load (twice the weight, less than twice the grip).
        const float load = deltaTime > 0.0f ? suspensionImpulse / deltaTime : 0.0f;
        const float g = vp->grip[wheel] * tyre.grip() * ground.grip * tyre.loadFactor(load, vp->nominalLoad);
        // Loose ground: a sliding tyre keeps most of its peak (it digs in).
        if (ground.loose > 0.0f && tyre.condition() == TyreCondition::Inflated) {
            if (std::fabs(longitudinalSlip) > 0.06f) longitudinalFriction += ground.loose * std::max(0.0f, vp->peakLong[wheel] - longitudinalFriction);
            if (std::fabs(lateralSlip) > glm::radians(3.0f)) lateralFriction += ground.loose * std::max(0.0f, vp->peakLat[wheel] - lateralFriction);
        }
        // Past the grip peak (~10% slip) sideways grip fades, all the loss
        // by 70% (a locked or spinning wheel).
        const float loss = vp->slipLoss[wheel];
        const float spin = glm::clamp((std::fabs(longitudinalSlip) - 0.1f) / 0.6f, 0.0f, 1.0f);
        outLongitudinal = longitudinalFriction * suspensionImpulse * g;
        outLateral = lateralFriction * suspensionImpulse * g * (1.0f - loss * spin);
    });
    m->system.AddConstraint(v.constraint);
    m->system.AddStepListener(v.constraint);
    return id;
}

// After each step: what every tyre did (its load, the forces the ground
// gave and how fast the tread slid over it) heats, wears and deflates it;
// the ground under it sets the next step's grip; rolling resistance (the
// ground's, more on a flat) slows the car; a flat or missing tyre lowers
// the wheel.
void JoltWorld::Impl::updateTyres(Vehicle& v, float dt) {
    const JPH::BodyID body(v.body);
    for (size_t i = 0; i < v.tyres.size(); ++i) {
        const JPH::WheelWV& w = *static_cast<const JPH::WheelWV*>(v.constraint->GetWheel(static_cast<JPH::uint>(i)));
        Tyre& tyre = v.tyres[i];
        Tyre::Step s;
        s.dt = dt;
        if (w.HasContact()) {
            const JPH::BodyID groundId = w.GetContactBodyID();
            const uint32_t material = static_cast<uint32_t>(bodies().GetUserData(groundId));
            v.groundMaterial[i] = material;
            const auto g = groundGrip.find(material);
            v.ground[i] = g == groundGrip.end() ? GroundGrip::tarmac() : g->second;
            const JPH::Vec3 rel = bodies().GetPointVelocity(body, w.GetContactPosition()) - w.GetContactPointVelocity();
            const float vLong = rel.Dot(w.GetContactLongitudinal());
            const float vLat = rel.Dot(w.GetContactLateral());
            s.load = std::max(0.0f, w.GetSuspensionLambda() / dt);
            s.speed = rel.Length();
            s.longitudinalForce = w.GetLongitudinalLambda() / dt;
            s.lateralForce = w.GetLateralLambda() / dt;
            s.longitudinalSlipSpeed = std::fabs(w.GetAngularVelocity() * w.GetSettings()->mRadius - vLong);
            s.lateralSlipSpeed = std::fabs(vLat);
            s.groundHeat = v.ground[i].heat;
            // Rolling resistance against the way it rolls, never more than
            // stops it (a quarter of its speed per step at most).
            if (std::fabs(vLong) > 0.3f) {
                const float force = v.ground[i].rolling * tyre.dragScale() * s.load;
                const float impulse = std::min(force * dt, 0.25f * std::fabs(vLong) * v.mass / static_cast<float>(v.tyres.size()));
                bodies().AddImpulse(body, w.GetContactLongitudinal() * (vLong > 0.0f ? -impulse : impulse), w.GetContactPosition());
            }
        }
        tyre.update(s);
        const float radius = v.radius[i] * tyre.radiusScale();
        if (std::fabs(v.settings[i]->mRadius - radius) > 0.001f) v.settings[i]->mRadius = radius;
    }
}

void JoltWorld::setGroundGrip(uint32_t material, const GroundGrip& grip) { m->groundGrip[material] = grip; }

void JoltWorld::setAmbientTemperature(float celsius) {
    m->ambient = celsius;
    for (auto& [id, v] : m->vehicles)
        for (Tyre& t : v.tyres) t.setAmbient(celsius);
}

void JoltWorld::setVehicleTyre(VehicleId id, int wheel, TyreCondition condition) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || wheel < 0 || wheel >= static_cast<int>(it->second.tyres.size())) return;
    it->second.tyres[static_cast<size_t>(wheel)].setCondition(condition);
    m->bodies().ActivateBody(JPH::BodyID(it->second.body));
}

void JoltWorld::punctureVehicleTyre(VehicleId id, int wheel, float leak) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || wheel < 0 || wheel >= static_cast<int>(it->second.tyres.size())) return;
    it->second.tyres[static_cast<size_t>(wheel)].puncture(leak);
}

void JoltWorld::setVehicleTyreTemperature(VehicleId id, int wheel, float surface, float core) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end()) return;
    for (size_t i = 0; i < it->second.tyres.size(); ++i)
        if (wheel < 0 || static_cast<size_t>(wheel) == i) it->second.tyres[i].setTemperature(surface, core);
}

void JoltWorld::replaceVehicleTyres(VehicleId id) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end()) return;
    for (Tyre& t : it->second.tyres) t.replace();
}

// ---- loads (G449): loose bodies in a bed or a skip carried as one until it tips or they are let go

void JoltWorld::Impl::scaleMass(const JPH::BodyID& id, float addKg) {
    JPH::BodyLockWrite lock(system.GetBodyLockInterface(), id);
    if (!lock.Succeeded() || !lock.GetBody().IsDynamic()) return;
    JPH::MotionProperties* mp = lock.GetBody().GetMotionProperties();
    const float inv = mp->GetInverseMassUnchecked();
    if (inv <= 0.0f) return;
    const float was = 1.0f / inv, now = std::max(0.1f * was, was + addKg);
    // The same shape of mass, heavier: inertia grows with the mass (the load lies about where the body is)
    mp->SetInverseMass(1.0f / now);
    mp->SetInverseInertia(mp->GetInverseInertiaDiagonal() * (was / now), mp->GetInertiaRotation());
}

void JoltWorld::Impl::carryLoads(float dt) {
    JPH::BodyInterface& bi = bodies();
    for (auto it = loads.begin(); it != loads.end();) {
        const JPH::BodyID carrier(it->first);
        Load& load = it->second;
        const JPH::RMat44 at = bi.GetWorldTransform(carrier);
        if (at.GetAxisY().GetY() < load.tipCos) { // tipped: the load goes loose and slides out
            const BodyId c = it->first;
            log::get("Physics")->info("load: carrier {} tipped ({:.0f} deg): {} bodies go loose", c,
                                      glm::degrees(std::acos(std::clamp(float(at.GetAxisY().GetY()), -1.0f, 1.0f))), load.bodies.size());
            ++it;
            unload(c, glm::vec3(0.0f));
            continue;
        }
        // A crash (or a hard jerk): the carrier's speed along the ground changed faster than the load could hold on.
        // Loose, it would have gone on at the speed it had: it goes loose at that speed. Only the change across gravity
        // counts: a bed pushed up (a bump, the suspension taking the load's weight as it starts off) presses the load
        // into it, and one dropping falls no faster than the load. (G449: on a slow PC the pickup starting off bounced
        // 0.55 m/s up in one step, 33 m/s^2, and the load let go at 0.2 m/s.)
        // G449 r3: the change is taken over the last 0.1 s, not one step. Per step, the rule was 0.2 m/s at 60 Hz but 0.8 m/s
        // at a slow PC's 15 fps: the same ramp edge (0.61 m/s in one 1/60 step, Windows proof) shook the load loose at a fixed
        // step and not in real time. Over 0.1 s it is 1.2 m/s on every machine; a crash (metres per second) still is one.
        const JPH::Vec3 velocity = bi.GetLinearVelocity(carrier);
        load.clock += dt;
        load.recent.emplace_back(load.clock, velocity);
        while (load.recent.size() > 2 && load.recent[1].first <= load.clock - kJoltWindow) load.recent.pop_front();
        const float span = std::max(load.clock - load.recent.front().first, kJoltWindow);
        const JPH::Vec3 change = load.recent.front().second - velocity;
        const JPH::Vec3 gravity = system.GetGravity();
        const JPH::Vec3 up = gravity.LengthSq() > 1e-6f ? -gravity.Normalized() : JPH::Vec3::sAxisY();
        const JPH::Vec3 along = change - up * change.Dot(up);
        if (load.jolt > 0.0f && dt > 0.0f && along.Length() > load.jolt * span) {
            const BodyId c = it->first;
            log::get("Physics")->info("load: carrier {} jolted ({:.2f} m/s along the ground in {:.3f} s = {:.1f} m/s^2, over {:.0f}): {} bodies go loose",
                                      c, along.Length(), span, along.Length() / span, load.jolt, load.bodies.size());
            ++it;
            unload(c, glm::vec3(change.GetX(), change.GetY(), change.GetZ()));
            continue;
        }
        // (a static carrier, G444's bucket, is moved by teleports and never awake: its load is put back every step)
        const bool moving = bi.IsActive(carrier) || bi.GetMotionType(carrier) == JPH::EMotionType::Static;
        for (const Loaded& l : load.bodies) {
            const bool nudged = bi.IsActive(l.id); // something woke it (a call): it is put back as it lies in the load
            if (!moving && !nudged) continue;
            const JPH::RMat44 t = at * l.rel;
            bi.SetPositionAndRotation(l.id, t.GetTranslation(), t.GetRotation().GetQuaternion().Normalized(), JPH::EActivation::DontActivate);
            if (nudged) {
                bi.SetMotionType(l.id, JPH::EMotionType::Kinematic, JPH::EActivation::DontActivate);
                bi.DeactivateBody(l.id);
            }
        }
        ++it;
    }
}

std::vector<RigidWorld::BodyId> JoltWorld::Impl::unload(BodyId carrierId, const glm::vec3& push) {
    std::vector<BodyId> out;
    auto it = loads.find(carrierId);
    if (it == loads.end()) return out;
    Load load = std::move(it->second);
    loads.erase(it);
    JPH::BodyInterface& bi = bodies();
    const JPH::BodyID carrier(carrierId);
    const JPH::RMat44 at = bi.GetWorldTransform(carrier);
    const JPH::RVec3 com = bi.GetCenterOfMassPosition(carrier);
    const JPH::Vec3 lin = bi.GetLinearVelocity(carrier), ang = bi.GetAngularVelocity(carrier);
    for (const Loaded& l : load.bodies) {
        loadedIn.erase(l.id.GetIndexAndSequenceNumber());
        if (!bi.IsAdded(l.id)) continue;
        const JPH::RMat44 t = at * l.rel;
        bi.SetPositionAndRotation(l.id, t.GetTranslation(), t.GetRotation().GetQuaternion().Normalized(), JPH::EActivation::DontActivate);
        bi.SetObjectLayer(l.id, l.layer);
        // A piece put to rest (kinematic, still) falls out as an ordinary loose piece
        bi.SetMotionType(l.id, JPH::EMotionType::Dynamic, JPH::EActivation::Activate);
        const JPH::Vec3 r = JPH::Vec3(t.GetTranslation() - com);
        bi.SetLinearAndAngularVelocity(l.id, lin + ang.Cross(r) + toJ(push), ang);
        out.push_back(l.id.GetIndexAndSequenceNumber());
    }
    if (bi.IsAdded(carrier)) {
        scaleMass(carrier, -load.kg);
        if (bi.GetMotionType(carrier) != JPH::EMotionType::Static) bi.ActivateBody(carrier);
    }
    return out;
}

void JoltWorld::Impl::forgetLoaded(const JPH::BodyID& id) {
    const BodyId key = id.GetIndexAndSequenceNumber();
    if (loads.count(key)) log::get("Physics")->info("load: carrier {} removed: its load goes loose", key);
    if (loads.count(key)) unload(key, glm::vec3(0.0f)); // the carrier goes: what it carried is loose where it is
    auto in = loadedIn.find(key);
    if (in == loadedIn.end()) return;
    auto l = loads.find(in->second);
    loadedIn.erase(in);
    if (l == loads.end()) return;
    auto& list = l->second.bodies;
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == id) {
            l->second.kg -= list[i].kg;
            scaleMass(JPH::BodyID(l->first), -list[i].kg);
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    if (list.empty()) loads.erase(l);
}

size_t JoltWorld::loadBodies(BodyId carrierId, std::span<const BodyId> bodies, const LoadOptions& options) {
    const JPH::BodyID carrier(carrierId);
    JPH::BodyInterface& bi = m->bodies();
    if (carrierId == kNoBody || !bi.IsAdded(carrier)) return 0;
    if (bi.GetMotionType(carrier) == JPH::EMotionType::Static && !options.staticCarrier) return 0;
    if (m->loadedIn.count(carrierId)) return 0; // a carrier can't itself be carried
    Impl::Load& load = m->loads[carrierId];
    load.tipCos = std::cos(glm::radians(glm::clamp(options.tipDegrees, 1.0f, 180.0f)));
    load.jolt = std::max(0.0f, options.joltMps2);
    load.recent.assign(1, { 0.0f, bi.GetLinearVelocity(carrier) });
    load.clock = 0.0f;
    const JPH::RMat44 inv = bi.GetWorldTransform(carrier).InversedRotationTranslation();
    size_t taken = 0;
    float kg = 0.0f;
    for (BodyId body : bodies) {
        const JPH::BodyID id(body);
        if (body == kNoBody || body == carrierId || !bi.IsAdded(id) || m->loadedIn.count(body) || m->loads.count(body)) continue;
        if (bi.GetMotionType(id) == JPH::EMotionType::Static || m->jointed(body)) continue; // fixed, or held by a joint
        if (m->settings.stillPartsRest) m->unhold(body);
        Impl::Loaded l;
        l.id = id;
        l.rel = JPH::Mat44(inv * bi.GetWorldTransform(id));
        l.layer = bi.GetObjectLayer(id);
        l.motion = bi.GetMotionType(id);
        {
            JPH::BodyLockRead lock(m->system.GetBodyLockInterface(), id); // a piece put to rest is kinematic: it still weighs
            const JPH::MotionProperties* mp = lock.Succeeded() ? lock.GetBody().GetMotionPropertiesUnchecked() : nullptr;
            l.kg = mp && mp->GetInverseMassUnchecked() > 0.0f ? 1.0f / mp->GetInverseMassUnchecked() : 0.0f;
        }
        bi.SetObjectLayer(id, Layers::kLoaded);
        bi.SetMotionType(id, JPH::EMotionType::Kinematic, JPH::EActivation::DontActivate);
        bi.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        bi.DeactivateBody(id);
        m->loadedIn[body] = carrierId;
        load.bodies.push_back(l);
        load.kg += l.kg;
        kg += l.kg;
        ++taken;
    }
    if (load.bodies.empty()) {
        m->loads.erase(carrierId);
        return 0;
    }
    m->scaleMass(carrier, kg);
    return taken;
}

std::vector<RigidWorld::BodyId> JoltWorld::unloadBodies(BodyId carrier, const glm::vec3& push) { return m->unload(carrier, push); }

RigidWorld::CarrierLoad JoltWorld::loadOf(BodyId carrier) const {
    CarrierLoad info;
    auto it = m->loads.find(carrier);
    if (it == m->loads.end()) return info;
    info.bodies = it->second.bodies.size();
    info.kg = it->second.kg;
    return info;
}

RigidWorld::BodyId JoltWorld::loadedIn(BodyId body) const {
    if (m->loadedIn.empty()) return kNoBody; // the usual case: asked for every piece of an awake breakable each frame
    auto it = m->loadedIn.find(body);
    return it == m->loadedIn.end() ? kNoBody : it->second;
}

void JoltWorld::Impl::park(Vehicle& v) {
    const JPH::BodyID body(v.body);
    bodies().SetLinearAndAngularVelocity(body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    bodies().DeactivateBody(body);
    v.parked = true;
    runVehicle(v);
}

void JoltWorld::Impl::unpark(VehicleId id, Vehicle& v) {
    v.parked = false;
    runVehicle(v);
    bodies().ActivateBody(JPH::BodyID(v.body));
    wokenVehicles.push_back(id);
}

void JoltWorld::setVehicleParked(VehicleId id, bool parked) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || it->second.out || it->second.parked == parked) return;
    if (parked) {
        m->park(it->second);
    } else {
        m->unpark(id, it->second);
        m->wokenVehicles.pop_back(); // woken by the caller: nothing to tell it
    }
}

bool JoltWorld::vehicleParked(VehicleId id) const {
    auto it = m->vehicles.find(id);
    return it != m->vehicles.end() && it->second.parked;
}

std::vector<RigidWorld::VehicleId> JoltWorld::takeWokenVehicles() { return std::exchange(m->wokenVehicles, {}); }

void JoltWorld::removeVehicle(VehicleId id) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end()) return;
    if (it->second.running) m->system.RemoveStepListener(it->second.constraint);
    m->system.RemoveConstraint(it->second.constraint);
    const BodyId body = it->second.body;
    m->vehicles.erase(it);
    remove(body);
}

size_t JoltWorld::vehicleCount() const { return m->vehicles.size(); }

RigidWorld::BodyId JoltWorld::vehicleBody(VehicleId id) const {
    auto it = m->vehicles.find(id);
    return it == m->vehicles.end() ? kNoBody : it->second.body;
}

void JoltWorld::setVehicleInput(VehicleId id, const VehicleInput& in) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || it->second.out) return;
    Impl::Vehicle& v = it->second;
    if (v.parked) m->unpark(id, v); // a driver: it wakes (G451)
    // Jolt steers positive = right on the input (the wheels' angle is positive to the left).
    float forward = glm::clamp(in.throttle, -1.0f, 1.0f);
    if (v.manual) {
        const int gears = static_cast<int>(v.controller->GetTransmission().mGearRatios.size());
        forward = std::max(0.0f, forward);
        // Braking off the throttle the driver holds the clutch in: an engine
        // at idle in gear would otherwise creep the car through its brakes.
        const float clutch = forward == 0.0f && in.brake > 0.0f ? 0.0f : 1.0f;
        v.controller->GetTransmission().Set(glm::clamp(in.gear, -1, gears), clutch);
    }
    v.controller->SetDriverInput(forward, glm::clamp(in.steer, -1.0f, 1.0f), glm::clamp(in.brake, 0.0f, 1.0f), glm::clamp(in.handBrake, 0.0f, 1.0f));
    if (forward != 0.0f || in.steer != 0.0f || in.brake != 0.0f || in.handBrake != 0.0f) m->bodies().ActivateBody(JPH::BodyID(v.body));
}

void JoltWorld::Impl::bikeBeforeStep(Vehicle& v, float dt) {
    JPH::BodyInterface& bi = bodies();
    const JPH::BodyID id(v.body);
    if (!bi.IsAdded(id) || dt <= 0.0f) return;
    if (v.uprightLeft > 0.0f) { // uprightVehicle: turned back up about its heading, a little lifted, still
        v.uprightLeft = std::max(0.0f, v.uprightLeft - dt);
        const float t = 1.0f - v.uprightLeft / std::max(1e-3f, v.uprightTime);
        const float e = t * t * (3.0f - 2.0f * t);
        const JPH::Quat q = v.uprightFrom.SLERP(v.uprightTo, e).Normalized();
        bi.SetPositionAndRotation(id, v.uprightAt + JPH::RVec3(0.0, JPH::Real(0.12f * std::sin(e * glm::pi<float>()) + 0.04f * e), 0.0), q,
                                  JPH::EActivation::Activate);
        bi.SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        if (v.uprightLeft <= 0.0f) {
            v.fallen = false;
            v.lastRollRateSet = 0.0f;
        }
        return;
    }
    if (!v.bike) return; // a car being turned back up: nothing more
    const JPH::Quat q = bi.GetRotation(id);
    const JPH::Vec3 f = q * JPH::Vec3::sAxisZ(), u = q * JPH::Vec3::sAxisY(), up = JPH::Vec3::sAxisY();
    JPH::Vec3 flat = f - up * f.Dot(up);
    if (flat.LengthSq() < 1e-4f) return; // nose straight up or down
    flat = flat.Normalized();
    const JPH::Vec3 right = flat.Cross(up); // the bike's right (steering right turns it to -X when it faces +Z)
    v.lean = std::atan2(u.Dot(right), u.Dot(up));
    const JPH::Vec3 w = bi.GetAngularVelocity(id);
    const float rollRate = w.Dot(f); // + leans it further right
    if (!v.fallen) {
        if (std::abs(v.lean) > glm::radians(70.0f)) v.fallen = true; // any bike lying on its side
        if (v.arcade) {
            // Knocked: the roll the world gave it since the hold's last word, as an impulse at about the seat's height.
            const float inertia = v.mass * 0.3f;                    // kg m^2 about its length (a bike's, roughly)
            const float knock = std::abs(rollRate - v.lastRollRateSet) * inertia / 0.6f;
            if (knock > v.fallImpulse || std::abs(v.lean) > v.maxLean + glm::radians(25.0f)) v.fallen = true;
        }
    }
    if (!v.arcade || v.fallen) return;
    // The lean the turn needs: tan(lean) = v^2 / (r g), r = wheelbase / tan(steer); none below walking pace.
    const float speed = bi.GetLinearVelocity(id).Dot(f);
    float steer = 0.0f;
    if (!v.constraint->GetWheels().empty()) steer = -v.constraint->GetWheels()[0]->GetSteerAngle(); // Jolt: + is left
    const float fade = glm::clamp((std::abs(speed) - 1.0f) / 2.0f, 0.0f, 1.0f);
    float target = std::atan(speed * speed * std::tan(steer) / (v.wheelbase * 9.81f)) * fade;
    if (speed < 0.0f) target = -target;
    target = glm::clamp(target, -v.maxLean, v.maxLean);
    // Critically damped toward it: the roll rate set, never balanced (no wobble); its yaw and pitch untouched.
    const float want = glm::clamp((target - v.lean) * v.leanRate, -3.0f, 3.0f);
    bi.SetAngularVelocity(id, w + f * (want - rollRate));
    v.lastRollRateSet = want;
}

void JoltWorld::Impl::carBeforeStep(Vehicle& v, float dt) {
    if (dt <= 0.0f || v.fallen) return;
    const auto& wheels = v.constraint->GetWheels();
    bool ground = false;
    float steer = 0.0f;
    for (const JPH::Wheel* w : wheels) {
        ground = ground || w->HasContact();
        if (std::abs(w->GetSteerAngle()) > std::abs(steer)) steer = w->GetSteerAngle();
    }
    if (!ground) return; // in the air it flies as it flies
    JPH::BodyInterface& bi = bodies();
    const JPH::BodyID id(v.body);
    const JPH::Quat q = bi.GetRotation(id);
    const JPH::Vec3 f = q * JPH::Vec3::sAxisZ(), r = q * JPH::Vec3::sAxisX(), up = q * JPH::Vec3::sAxisY();
    if (up.GetY() < 0.5f) return; // on its side or roof: no grip to give
    const float k = std::min(1.0f, v.arcadeGrip * dt);
    JPH::Vec3 vel = bi.GetLinearVelocity(id);
    const float side = vel.Dot(r);
    vel -= r * (side * k); // the slide dies
    const float speed = vel.Dot(f);
    // The turn its wheels ask for (a bicycle model, signed: Jolt's steer angle and the yaw about up are both + to the
    // left, and backing up turns the other way), no sharper than kArcadeSideAccel allows at this speed. Over it, or
    // the wrong way (a spin), it is pulled to it at once; under it, gently toward it (tight, arcade).
    // BUILD 16 Dec r3: the old cap (|yaw| <= |speed| tan(steer) / wheelbase) let a full-lock LEFT turn at 17.6 m/s spin
    // 235 deg at 166 deg/s while the right turn held (the cap allowed ~200 deg/s at that speed, so only the tyres
    // decided, and they were not the same both ways) [theory for the asymmetry: an off-centre mass].
    constexpr float kArcadeSideAccel = 14.0f; // m/s2, about 1.4 g: tighter than a real truck (arcade)
    float want = speed * std::tan(std::clamp(steer, -1.2f, 1.2f)) / v.wheelbase;
    const float limit = kArcadeSideAccel / std::max(std::abs(speed), 1.0f) + 0.1f;
    want = std::clamp(want, -limit, limit);
    JPH::Vec3 w = bi.GetAngularVelocity(id);
    const float yaw = w.Dot(up);
    const bool over = std::abs(yaw) > std::abs(want) + 0.05f || (yaw * want < 0.0f && std::abs(yaw) > 0.1f);
    w += up * ((want - yaw) * (over ? std::max(k, 0.5f) : k * 0.5f));
    bi.SetLinearVelocity(id, vel);
    bi.SetAngularVelocity(id, w);
}

bool JoltWorld::uprightVehicle(VehicleId id, float seconds) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || it->second.out) return false;
    Impl::Vehicle& v = it->second;
    if (v.parked) m->unpark(id, v);
    JPH::BodyInterface& bi = m->bodies();
    const JPH::BodyID body(v.body);
    const JPH::Quat q = bi.GetRotation(body);
    JPH::Vec3 f = q * JPH::Vec3::sAxisZ();
    f.SetY(0.0f);
    if (f.LengthSq() < 1e-4f) f = q * JPH::Vec3::sAxisY(); // nose straight up: its top is the way it pointed
    f.SetY(0.0f);
    const float yaw = f.LengthSq() > 1e-6f ? std::atan2(f.GetX(), f.GetZ()) : 0.0f;
    v.uprightFrom = q;
    v.uprightTo = JPH::Quat::sRotation(JPH::Vec3::sAxisY(), yaw);
    v.uprightAt = bi.GetPosition(body);
    v.uprightTime = v.uprightLeft = std::max(1.0f / 60.0f, seconds);
    bi.ActivateBody(body);
    return true;
}

bool JoltWorld::vehicleState(VehicleId id, VehicleState& out) const {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end()) return false;
    const Impl::Vehicle& v = it->second;
    const JPH::VehicleConstraint& c = *v.constraint;
    const JPH::BodyID body(v.body);
    const JPH::Vec3 forward = m->bodies().GetRotation(body) * JPH::Vec3::sAxisZ();
    out.speed = m->bodies().GetLinearVelocity(body).Dot(forward);
    out.rpm = v.controller->GetEngine().GetCurrentRPM();
    out.gear = v.controller->GetTransmission().GetCurrentGear();
    out.switchingGear = v.controller->GetTransmission().IsSwitchingGear();
    out.leanDegrees = glm::degrees(v.lean);
    out.fallen = v.fallen;
    const JPH::uint n = static_cast<JPH::uint>(c.GetWheels().size());
    out.wheels.resize(n);
    for (JPH::uint i = 0; i < n; ++i) {
        const JPH::WheelWV& w = *static_cast<const JPH::WheelWV*>(c.GetWheel(i));
        const JPH::WheelSettings& ws = *w.GetSettings();
        VehicleWheelState& o = out.wheels[i];
        // Wheel meshes are modelled in the car's own axes, centred on the
        // wheel: the car's right (-X) is the wheel's right, on both sides.
        o.transform = toG(c.GetWheelWorldTransform(i, -JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY()));
        o.contact = w.HasContact();
        o.groundBody = o.contact ? w.GetContactBodyID().GetIndexAndSequenceNumber() : kNoBody;
        if (o.contact) {
            const JPH::RVec3 p = w.GetContactPosition();
            o.contactPoint = glm::vec3(float(p.GetX()), float(p.GetY()), float(p.GetZ()));
        }
        o.longitudinalSlip = w.mLongitudinalSlip;
        o.lateralSlip = glm::degrees(w.mLateralSlip);
        o.angularVelocity = w.GetAngularVelocity();
        const float range = ws.mSuspensionMaxLength - ws.mSuspensionMinLength;
        o.suspension = range > 0.0f ? glm::clamp((ws.mSuspensionMaxLength - w.GetSuspensionLength()) / range, 0.0f, 1.0f) : 0.0f;
        o.steerDegrees = glm::degrees(w.GetSteerAngle());
        if (i < v.tyres.size()) {
            const Tyre& t = v.tyres[i];
            o.load = o.contact ? std::max(0.0f, w.GetSuspensionLambda() / m->lastDt) : 0.0f;
            o.surfaceTemp = t.surfaceTemp();
            o.coreTemp = t.coreTemp();
            o.pressure = t.pressure();
            o.wear = t.wear();
            o.condition = t.condition();
            o.slidePower = t.slidePower();
            o.groundMaterial = v.groundMaterial[i];
            o.grip = v.grip[i] * t.grip() * v.ground[i].grip * t.loadFactor(o.load, v.nominalLoad);
            o.radius = ws.mRadius;
        }
    }
    return true;
}

void JoltWorld::setVehiclePower(VehicleId id, float scale) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end()) return;
    it->second.controller->GetEngine().mMaxTorque = it->second.torque * std::max(0.0f, scale);
}

void JoltWorld::setVehicleWheelGrip(VehicleId id, int wheel, float scale) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || wheel < 0 || wheel >= static_cast<int>(it->second.grip.size())) return;
    it->second.grip[static_cast<size_t>(wheel)] = std::max(0.0f, scale);
}

void JoltWorld::resetVehicle(VehicleId id) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || it->second.out) return;
    Impl::Vehicle& v = it->second;
    for (JPH::Wheel* w : v.constraint->GetWheels()) w->SetAngularVelocity(0.0f);
    v.controller->GetEngine().SetCurrentRPM(v.controller->GetEngine().mMinRPM);
    v.controller->SetDriverInput(0.0f, 0.0f, 0.0f, 0.0f);
    const JPH::BodyID body(v.body);
    m->bodies().SetLinearAndAngularVelocity(body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
    m->bodies().ActivateBody(body);
}

bool JoltWorld::setVehicleBoxes(VehicleId id, const std::vector<VehicleDesc::Box>& boxes) {
    auto it = m->vehicles.find(id);
    if (it == m->vehicles.end() || boxes.empty()) return false;
    const JPH::BodyID body(it->second.body);
    if (!m->bodies().IsAdded(body)) return false;
    JPH::StaticCompoundShapeSettings parts;
    for (const VehicleDesc::Box& b : boxes) { // as addVehicle builds them
        const glm::vec3 half = glm::max(b.halfExtents, glm::vec3(0.02f));
        const float rounding = std::min(0.05f, 0.5f * std::min(half.x, std::min(half.y, half.z)));
        parts.AddShape(toJ(b.center), toJ(glm::normalize(b.rotation)), new JPH::BoxShapeSettings(toJ(half), rounding));
    }
    const JPH::ShapeSettings::ShapeResult made = parts.Create();
    if (made.HasError()) return false;
    // Its centre of mass where it was (the body's position is that point to Jolt: it doesn't jump), mass and inertia kept.
    const JPH::Vec3 was = m->bodies().GetShape(body)->GetCenterOfMass();
    const JPH::ShapeSettings::ShapeResult moved = JPH::OffsetCenterOfMassShapeSettings(was - made.Get()->GetCenterOfMass(), made.Get()).Create();
    if (moved.HasError()) return false;
    m->bodies().SetShape(body, moved.Get(), /*inUpdateMassProperties=*/false, JPH::EActivation::Activate);
    return true;
}

double JoltWorld::lastStepMs() const { return m->stepMs; }
RigidWorld::StepParts JoltWorld::lastStepParts() const { return m->stepParts; }

RigidWorld::ClothId JoltWorld::addCloth(const ClothDesc& desc) {
    // The project's saved Cloth panel edits for this name (khy/ClothEdits.h), if any.
    if (const auto& edits = watch::clothEdits(); edits && !desc.name.empty() && edits->cloths.count(desc.name) != 0) {
        ClothDesc tuned = desc;
        edits->apply(tuned);
        return m->clothSystem().add(tuned);
    }
    return m->clothSystem().add(desc);
}
void JoltWorld::removeCloth(ClothId id) {
    if (m->cloth) m->cloth->remove(id);
}
size_t JoltWorld::clothCount() const { return m->cloth ? m->cloth->clothCount() : 0; }
bool JoltWorld::clothPositions(ClothId id, std::vector<glm::vec3>& out) const { return m->cloth && m->cloth->positions(id, out); }
void JoltWorld::setClothJoints(ClothId id, const std::vector<glm::mat4>& joints) {
    if (m->cloth) m->cloth->setJoints(id, joints);
}
void JoltWorld::setClothProtection(ClothId id, ClothProtection level) {
    if (m->cloth) m->cloth->setProtection(id, level);
}
ClothProtection JoltWorld::clothProtection(ClothId id) const { return m->cloth ? m->cloth->protection(id) : ClothProtection::Off; }
void JoltWorld::resetCloth(ClothId id) {
    if (m->cloth) m->cloth->reset(id);
}
ClothStats JoltWorld::clothStats(ClothId id) const { return m->cloth ? m->cloth->stats(id) : ClothStats{}; }
std::vector<RigidWorld::ClothId> JoltWorld::clothIds() const { return m->cloth ? m->cloth->clothIds() : std::vector<ClothId>{}; }
const ClothDesc* JoltWorld::clothDesc(ClothId id) const { return m->cloth ? m->cloth->desc(id) : nullptr; }
bool JoltWorld::retuneCloth(ClothId id, const ClothDesc& desc) { return m->cloth && m->cloth->retune(id, desc); }
size_t JoltWorld::clothInsideSolids(ClothId id, std::vector<uint32_t>* vertices) const {
    return m->cloth ? m->cloth->insideSolids(id, vertices) : 0;
}
void JoltWorld::setClothSewing(ClothId id, float share) {
    if (m->cloth) m->cloth->setSewing(id, share);
}
void JoltWorld::setClothSewing(ClothId id, const std::vector<float>& shares) {
    if (m->cloth) m->cloth->setSewing(id, shares);
}
void JoltWorld::setWind(const glm::vec3& velocity) { m->clothSystem().setWind(velocity); }
glm::vec3 JoltWorld::wind() const { return m->cloth ? m->cloth->wind() : glm::vec3(0.0f); }
double JoltWorld::lastClothMs() const { return m->cloth ? m->cloth->lastMs() : 0.0; }
uint32_t JoltWorld::lastClothPasses() const { return m->cloth ? m->cloth->lastPasses() : 0u; }
ClothStepParts JoltWorld::lastClothParts() const {
    if (!m->cloth) return {};
    ClothStepParts p = m->cloth->lastParts();
    // The update's time less the pass's own: Jolt's soft-body solve, and
    // its rigid bodies with it (Jolt times neither apart). Nothing when
    // every cloth slept: that update was all rigid bodies.
    const double ours = p.air + p.hair + p.setup + p.broad + p.search + p.narrow + p.untangle + p.after + p.corners;
    p.solve = m->cloth->anyAwake() ? std::max(0.0, m->stepParts.updateMs - ours) : 0.0;
    return p;
}

void JoltWorld::reportClothParts(BenchRecorder& bench) const {
    if (!m->cloth || m->cloth->count() == 0) return;
    const ClothStepParts p = lastClothParts();
    bench.addPart("Cloth: solve", p.solve);
    bench.addPart("Cloth: air", p.air);
    bench.addPart("Cloth: hair", p.hair);
    bench.addPart("Cloth: setup", p.setup);
    bench.addPart("Cloth: broad", p.broad);
    bench.addPart("Cloth: search", p.search);
    bench.addPart("Cloth: narrow", p.narrow);
    bench.addPart("Cloth: untangle", p.untangle);
    bench.addPart("Cloth: after", p.after);
    bench.addPart("Cloth: corners", p.corners);
}
void JoltWorld::setClothGpu(const std::shared_ptr<ClothGpu>& gpu) {
    m->clothGpu = gpu;
    if (m->cloth) m->cloth->setGpu(m->clothGpu);
}
RigidWorld::HairId JoltWorld::addHair(const HairDesc& desc) {
    // The project's saved Hair panel edits for this name (khy/HairEdits.h), if any.
    if (const auto& edits = watch::hairEdits(); edits && !desc.name.empty() && edits->hairs.count(desc.name) != 0) {
        HairDesc tuned = desc;
        edits->apply(tuned);
        return m->clothSystem().addHair(tuned);
    }
    return m->clothSystem().addHair(desc);
}
std::vector<RigidWorld::HairId> JoltWorld::hairIds() const { return m->cloth ? m->cloth->hairIds() : std::vector<HairId>{}; }
const HairDesc* JoltWorld::hairDesc(HairId id) const { return m->cloth ? m->cloth->hairDesc(id) : nullptr; }
bool JoltWorld::retuneHair(HairId id, const HairDesc& desc) { return m->cloth && m->cloth->retuneHair(id, desc); }
void JoltWorld::removeHair(HairId id) {
    if (m->cloth) m->cloth->removeHair(id);
}
size_t JoltWorld::hairCount() const { return m->cloth ? m->cloth->hairCount() : 0; }
bool JoltWorld::hairPositions(HairId id, std::vector<glm::vec3>& out) const { return m->cloth && m->cloth->hairPositions(id, out); }
void JoltWorld::setHairLod(const HairLod& lod) {
    m->hairLod = lod;
    if (m->cloth) m->cloth->setHairLod(lod);
}

const HairLod& JoltWorld::hairLod() const { return m->hairLod; }

void JoltWorld::setHairViewer(const glm::vec3& position) {
    m->hairViewer = position;
    if (m->cloth) m->cloth->setHairViewer(position);
}

void JoltWorld::setHairMotion(HairId id, float motion) {
    if (m->cloth) m->cloth->setHairMotion(id, motion);
}
void JoltWorld::setHairOnCloth(HairId id, bool on) {
    if (m->cloth) m->cloth->setHairOnCloth(id, on);
}
void JoltWorld::setHairVolume(HairId id, float volume, float cohesion) {
    if (m->cloth) m->cloth->setHairVolume(id, volume, cohesion);
}
void JoltWorld::setClothSubsteps(int substeps) {
    m->settings.clothSubsteps = substeps;
    if (m->cloth) m->cloth->setSubsteps(substeps);
}
void JoltWorld::setClothRestSubsteps(int substeps) {
    m->settings.clothRestSubsteps = substeps;
    if (m->cloth) m->cloth->setRestSubsteps(substeps);
}
void JoltWorld::setClothRestDrawn(bool on) {
    m->settings.clothRestDrawn = on;
    if (m->cloth) m->cloth->setRestDrawn(on);
}

void JoltWorld::setClothSubstepFocus(bool on) {
    m->settings.clothSubstepFocus = on;
    if (m->cloth) m->cloth->setFocus(on);
}
float JoltWorld::hairMotion(HairId id) const { return m->cloth ? m->cloth->hairMotion(id) : 1.0f; }
void JoltWorld::setHairJoint(HairId id, const glm::mat4& head) {
    if (m->cloth) m->cloth->setHairJoint(id, head);
}
void JoltWorld::resetHair(HairId id) {
    if (m->cloth) m->cloth->resetHair(id);
}
HairStats JoltWorld::hairStats(HairId id) const { return m->cloth ? m->cloth->hairStats(id) : HairStats{}; }
double JoltWorld::simulatedTime() const { return m->simulatedTime; }

// ---- steady loads (G697): what rests on or leans on a watched body, and how hard

// Any thread, during a step: a dynamic body (not watched itself, heavy enough) touching a watched one, or any touch of a
// body that touched one last step (its other touches share its push: the ground under half a drum takes half).
void JoltWorld::Impl::noteLoad(const JPH::Body& b1, const JPH::Body& b2, const JPH::ContactManifold& manifold) {
    for (int side = 0; side < 2; ++side) {
        const JPH::Body& d = side == 0 ? b1 : b2;
        const JPH::Body& o = side == 0 ? b2 : b1;
        if (!d.IsDynamic() || loadWatched(d.GetID())) continue;
        const JPH::uint di = d.GetID().GetIndex();
        const bool toucher = di < toucherFlag.size() && toucherFlag[di] != 0;
        if (!toucher && !loadWatched(o.GetID())) continue;
        if (d.GetMotionProperties()->GetInverseMass() > loadInvMassMost) continue; // too light to count
        const JPH::uint n = std::max<JPH::uint>(1, static_cast<JPH::uint>(manifold.mRelativeContactPointsOn1.size()));
        JPH::Vec3 at = JPH::Vec3::sZero();
        for (JPH::uint i = 0; i < n && i < manifold.mRelativeContactPointsOn1.size(); ++i) at += JPH::Vec3(manifold.GetWorldSpaceContactPointOn1(i));
        // Jolt's normal points from body 1 to body 2: body 2 is pushed along it, body 1 against it.
        LoadTouch t;
        t.dyn = d.GetID().GetIndexAndSequenceNumber();
        t.other = o.GetID().GetIndexAndSequenceNumber();
        t.at = at / float(n);
        t.onDyn = side == 1 ? manifold.mWorldSpaceNormal : -manifold.mWorldSpaceNormal;
        t.points = n;
        std::lock_guard<std::mutex> lock(loadMutex);
        loadTouches.push_back(t);
    }
}

// Before a step: the velocity of every body that touched a watched one (its momentum change over the step is what held it).
void JoltWorld::Impl::loadsBeforeStep() {
    loadTouches.clear();
    for (auto it = touchers.begin(); it != touchers.end();) {
        const JPH::BodyID id(it->first);
        const bool added = bodies().IsAdded(id);
        if (added && isHeld(id)) { // held still (Settings::stillPartsRest): it lies as it lay, pushing as it did
            it->second.hasBefore = false;
            ++it;
            continue;
        }
        if (!added || bodies().GetMotionType(id) != JPH::EMotionType::Dynamic) {
            if (id.GetIndex() < toucherFlag.size()) toucherFlag[id.GetIndex()] = 0;
            it = touchers.erase(it);
            continue;
        }
        it->second.before = bodies().GetLinearVelocity(id);
        it->second.hasBefore = true;
        ++it;
    }
}

// After a step: each toucher's push, shared among what it touched; the wheels of vehicles on watched bodies.
void JoltWorld::Impl::loadsAfterStep(float dt, int collisionSteps) {
    loadsNow.clear();
    const float sub = dt / float(std::max(collisionSteps, 1)); // a wheel's lambdas are its last collision step's
    const JPH::Vec3 g = system.GetGravity();
    static const bool traceOn = dev::env("KHY_LOAD_TRACE") && dev::env("KHY_LOAD_TRACE")[0] == '1';
    const bool trace = traceOn && simulatedTime >= loadTraceAt;
    if (trace) loadTraceAt = simulatedTime + 0.5;
    auto kn = [](const JPH::Vec3& v) { return fmt::format("({:.1f} {:.1f} {:.1f}) kN", v.GetX() / 1000.0f, v.GetY() / 1000.0f, v.GetZ() / 1000.0f); };
    if (trace) {
        for (const auto& [vid, v] : vehicles) {
            if (!v.constraint) continue;
            std::string wheels;
            int k = 0;
            for (const JPH::Wheel* w : v.constraint->GetWheels()) {
                if (!w->HasContact()) {
                    wheels += fmt::format(" | w{} air", k++);
                    continue;
                }
                const JPH::Vec3 n = w->GetContactNormal();
                wheels += fmt::format(" | w{} on {}{} n ({:.2f} {:.2f} {:.2f}) susp {:.1f} long {:.1f} lat {:.1f} kN", k++, w->GetContactBodyID().GetIndexAndSequenceNumber(),
                                      loadWatched(w->GetContactBodyID()) ? " (watched)" : "", n.GetX(), n.GetY(), n.GetZ(), w->GetSuspensionLambda() / sub / 1000.0f,
                                      w->GetLongitudinalLambda() / sub / 1000.0f, w->GetLateralLambda() / sub / 1000.0f);
            }
            const JPH::BodyID id(v.body);
            const JPH::Vec3 vel = bodies().IsAdded(id) ? bodies().GetLinearVelocity(id) : JPH::Vec3::sZero();
            const uint32_t di = id.GetIndex();
            log::get("Physics")->info("load trace t {:.2f}: vehicle body {} {:.0f} kg{} speed ({:.2f} {:.2f} {:.2f}) m/s, toucher {}{}", simulatedTime, v.body, v.mass,
                                      v.parked ? " PARKED" : "", vel.GetX(), vel.GetY(), vel.GetZ(), di < toucherFlag.size() && toucherFlag[di] ? "yes" : "no", wheels);
        }
    }
    // The impulses a vehicle's wheels gave its body over the step (what is not a contact's), and the wheels' loads.
    std::unordered_map<uint32_t, JPH::Vec3> wheelsGave;
    for (const auto& [vid, v] : vehicles) {
        if (!v.running || !v.constraint) continue;
        JPH::Vec3 gave = JPH::Vec3::sZero();
        for (const JPH::Wheel* w : v.constraint->GetWheels()) {
            if (!w->HasContact()) continue;
            // Jolt solves the wheel along minus the contact normal (and minus its tyre directions) with the vehicle as
            // body 1: the vehicle gets +lambda along them, the ground the opposite.
            const JPH::Vec3 on = w->GetSuspensionLambda() * w->GetContactNormal() + w->GetLongitudinalLambda() * w->GetContactLongitudinal() +
                                 w->GetLateralLambda() * w->GetContactLateral();
            gave += on * float(collisionSteps);
            if (!loadWatched(w->GetContactBodyID())) continue;
            ContactLoad l;
            l.body = w->GetContactBodyID().GetIndexAndSequenceNumber();
            l.by = v.body;
            l.point = toG(JPH::Vec3(w->GetContactPosition()));
            l.force = toG(-on / sub);
            loadsNow.push_back(l);
        }
        wheelsGave[v.body] = gave;
    }
    // The workers' notes in a fixed order (whatever thread heard them first): the same loads every run.
    std::sort(loadTouches.begin(), loadTouches.end(), [](const LoadTouch& a, const LoadTouch& b) {
        if (a.dyn != b.dyn) return a.dyn < b.dyn;
        if (a.other != b.other) return a.other < b.other;
        for (int k = 0; k < 3; ++k)
            if (a.at[uint32_t(k)] != b.at[uint32_t(k)]) return a.at[uint32_t(k)] < b.at[uint32_t(k)];
        return a.points < b.points;
    });
    std::unordered_set<uint32_t> heard;
    for (size_t i = 0; i < loadTouches.size();) {
        size_t end = i;
        bool onWatched = false;
        while (end < loadTouches.size() && loadTouches[end].dyn == loadTouches[i].dyn) {
            onWatched = onWatched || loadWatched(JPH::BodyID(loadTouches[end].other));
            ++end;
        }
        const uint32_t dyn = loadTouches[i].dyn;
        const JPH::BodyID id(dyn);
        heard.insert(dyn);
        auto found = touchers.find(dyn);
        if (trace) {
            float invMass = 0.0f;
            {
                JPH::BodyLockRead lock(system.GetBodyLockInterface(), id);
                if (lock.Succeeded() && lock.GetBody().IsDynamic()) invMass = lock.GetBody().GetMotionProperties()->GetInverseMass();
            }
            int onW = 0;
            for (size_t k = i; k < end; ++k) onW += loadWatched(JPH::BodyID(loadTouches[k].other)) ? 1 : 0;
            log::get("Physics")->info("load trace t {:.2f}: body {} {:.0f} kg touches {} ({} on watched): {}", simulatedTime, dyn, invMass > 0.0f ? 1.0f / invMass : 0.0f,
                                      end - i, onW, !onWatched ? "none on a watched body" : found == touchers.end() ? "new, counted from the next step"
                                                                : !found->second.hasBefore ? "no velocity before (held or just added)" : "counted");
        }
        if (!onWatched) { // touches only others now: no longer pushing on a watched body
            if (found != touchers.end()) {
                if (id.GetIndex() < toucherFlag.size()) toucherFlag[id.GetIndex()] = 0;
                touchers.erase(found);
            }
            i = end;
            continue;
        }
        if (found == touchers.end()) { // new: counted from the next step (its velocity before that step is needed)
            if (toucherFlag.size() <= id.GetIndex()) toucherFlag.resize(std::max<size_t>(id.GetIndex() + 1, loadWatch.size()), 0);
            toucherFlag[id.GetIndex()] = 1;
            touchers.emplace(dyn, Toucher{});
            i = end;
            continue;
        }
        Toucher& t = found->second;
        if (t.hasBefore && bodies().IsAdded(id)) { // (held still, it keeps the loads it had)
            t.loads.clear();
            float invMass = 0.0f;
            {
                JPH::BodyLockRead lock(system.GetBodyLockInterface(), id);
                if (lock.Succeeded() && lock.GetBody().IsDynamic()) invMass = lock.GetBody().GetMotionProperties()->GetInverseMass();
            }
            if (invMass > 0.0f) {
                // What its contacts gave it: its momentum change less gravity's (and less its wheels').
                JPH::Vec3 got = (bodies().GetLinearVelocity(id) - t.before - g * dt) / invMass;
                const JPH::Vec3 whole = got;
                if (const auto w = wheelsGave.find(dyn); w != wheelsGave.end()) got -= w->second;
                const float size = got.Length();
                if (trace)
                    log::get("Physics")->info("load trace t {:.2f}: body {} momentum change less gravity {}, less its wheels {} (a step's push)", simulatedTime, dyn,
                                              kn(whole / dt), kn(got / dt));
                if (size > 1e-6f) {
                    const JPH::Vec3 way = got / size;
                    float total = 0.0f;
                    for (size_t k = i; k < end; ++k) total += float(loadTouches[k].points) * std::max(0.0f, loadTouches[k].onDyn.Dot(way));
                    if (total > 0.0f)
                        for (size_t k = i; k < end; ++k) {
                            const LoadTouch& c = loadTouches[k];
                            const float share = float(c.points) * std::max(0.0f, c.onDyn.Dot(way)) / total;
                            if (share <= 0.0f || !loadWatched(JPH::BodyID(c.other))) continue;
                            // What it pushed back with; one load for each manifold (a compound's parts each have their own),
                            // so the push lands on the piece it is on.
                            t.loads.push_back({ c.other, dyn, toG(c.at), toG(-got * (share / dt)) });
                            if (trace)
                                log::get("Physics")->info("load trace t {:.2f}: body {} on {} share {:.2f} normal ({:.2f} {:.2f} {:.2f}) -> {}", simulatedTime, dyn, c.other, share,
                                                          c.onDyn.GetX(), c.onDyn.GetY(), c.onDyn.GetZ(), kn(-got * (share / dt)));
                        }
                }
            }
        }
        loadsNow.insert(loadsNow.end(), t.loads.begin(), t.loads.end());
        i = end;
    }
    // Touchers not heard this step: asleep where they lay keep their push; awake, they have left.
    for (auto it = touchers.begin(); it != touchers.end();) {
        if (heard.count(it->first)) {
            ++it;
            continue;
        }
        const JPH::BodyID id(it->first);
        if (bodies().IsAdded(id) && (!bodies().IsActive(id) || isHeld(id))) {
            for (const ContactLoad& l : it->second.loads)
                if (loadWatched(JPH::BodyID(l.body))) loadsNow.push_back(l);
            ++it;
            continue;
        }
        if (id.GetIndex() < toucherFlag.size()) toucherFlag[id.GetIndex()] = 0;
        it = touchers.erase(it);
    }
    loadTouches.clear();
}

void JoltWorld::watchLoads(BodyId body, bool on) {
    const JPH::BodyID id(body);
    if (body == kNoBody) return;
    if (on && m->loadWatch.size() <= id.GetIndex()) m->loadWatch.resize(std::max<size_t>(id.GetIndex() + 1, m->settings.maxBodies), kNoBody);
    if (id.GetIndex() >= m->loadWatch.size()) return;
    if (on) m->loadWatch[id.GetIndex()] = body;
    else if (m->loadWatch[id.GetIndex()] == body) m->loadWatch[id.GetIndex()] = kNoBody;
    if (m->toucherFlag.size() < m->loadWatch.size()) m->toucherFlag.resize(m->loadWatch.size(), 0);
}

void JoltWorld::setLoadMinMass(float kg) { m->loadInvMassMost = kg > 0.0f ? 1.0f / kg : FLT_MAX; }

std::vector<RigidWorld::ContactLoad> JoltWorld::contactLoads() const { return m->loadsNow; }

std::vector<RigidWorld::Contact> JoltWorld::takeContacts() {
    std::vector<Contact> out;
    {
        std::lock_guard<std::mutex> lock(m->contactMutex);
        out.swap(m->contacts);
    }
    // The worker threads report contacts in whatever order they finish:
    // sorted, the same step gives the same list every run, whatever the
    // thread count, and what breaks first is the same (Jolt itself is
    // deterministic with threads; task 132c: the implosion test went quiet
    // 1 s later in one run of four with 3 worker threads on soucouyant).
    std::sort(out.begin(), out.end(), [](const Contact& x, const Contact& y) {
        if (x.a != y.a) return x.a < y.a;
        if (x.b != y.b) return x.b < y.b;
        if (x.point.x != y.point.x) return x.point.x < y.point.x;
        if (x.point.y != y.point.y) return x.point.y < y.point.y;
        if (x.point.z != y.point.z) return x.point.z < y.point.z;
        return x.speed < y.speed;
    });
    if (out.size() > Impl::kContactBudget) out.resize(Impl::kContactBudget);
    return out;
}

RigidWorld::Shape automaticShape(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    if (indices.size() < 12 || !DistanceMap::closed(indices)) return RigidWorld::Shape::ConvexHull;
    const std::vector<glm::vec3> wrap = convexHullTriangles(points, 1.0e-4f);
    double sum = 0.0;
    for (size_t i = 0; i + 2 < wrap.size(); i += 3) sum += glm::dot(glm::dvec3(wrap[i]), glm::cross(glm::dvec3(wrap[i + 1]), glm::dvec3(wrap[i + 2])));
    const float wrapVolume = float(std::fabs(sum) / 6.0);
    return DistanceMap::volume(points, indices) < 0.9f * wrapVolume ? RigidWorld::Shape::DistanceMap : RigidWorld::Shape::ConvexHull;
}

std::vector<glm::vec3> convexHullTriangles(const std::vector<glm::vec3>& points, float tolerance) {
    std::vector<glm::vec3> out;
    if (points.size() < 4) return out;
    JPH::ConvexHullBuilder::Positions in;
    in.reserve(points.size());
    for (const glm::vec3& p : points) in.push_back(toJ(p));
    JPH::ConvexHullBuilder hull(in);
    const char* error = nullptr;
    const JPH::ConvexHullBuilder::EResult r = hull.Initialize(INT_MAX, tolerance, error);
    if (r != JPH::ConvexHullBuilder::EResult::Success && r != JPH::ConvexHullBuilder::EResult::MaxVerticesReached) return out;
    for (const JPH::ConvexHullBuilder::Face* f : hull.GetFaces()) {
        if (f->mRemoved || !f->mFirstEdge) continue;
        // Each face is a polygon (its edges, counter-clockwise): a fan of triangles.
        const JPH::ConvexHullBuilder::Edge* e = f->mFirstEdge;
        const glm::vec3 a = points[size_t(e->mStartIdx)];
        for (e = e->mNextEdge; e->mNextEdge != f->mFirstEdge; e = e->mNextEdge)
            out.insert(out.end(), { a, points[size_t(e->mStartIdx)], points[size_t(e->mNextEdge->mStartIdx)] });
    }
    return out;
}

std::unique_ptr<PhysicsBackend> makeJoltBackend(const RigidWorld::Settings& settings) { return std::make_unique<JoltWorld>(settings); }

} // namespace khy
