// The KHY changes to FEMFX's scene step (task PF2c, third_party/FEMFX/KHY_FORK.md):
// a long thin kinematic box (a tennis court's invisible wall) no longer pairs
// with everything within its diagonal, a lone still kinematic box sleeps, a
// mesh coming at it still wakes it and is stopped, and the step reports its
// stages in order. One worker, tasks run inline: no threads in the test.

#include <gtest/gtest.h>

#if KHY_ENABLE_FEMFX

#include <AMD_FEMFX.h>

#include <algorithm>
#include <memory>

using namespace AMD;

namespace {

int numThreads() { return 1; }
int workerIndex() { return 0; }
void submit(const char*, FmTaskFuncCallback func, void* data, int32_t begin, int32_t end) { func(data, begin, end); }
struct Event {
    bool triggered = false;
};
FmSyncEvent* createEvent() { return reinterpret_cast<FmSyncEvent*>(new Event()); }
void destroyEvent(FmSyncEvent* e) { delete reinterpret_cast<Event*>(e); }
void waitEvent(FmSyncEvent*) {} // everything already ran inline
void triggerEvent(FmSyncEvent* e) { reinterpret_cast<Event*>(e)->triggered = true; }

// One tetrahedron with its corner at `at`, as tools/physics_benchmark spawns it.
FmTetMesh* spawnTet(FmScene* scene, const FmVector3& at, FmTetMeshBuffer** out) {
    const uint numVerts = 4, numTets = 1;
    FmVector3 rest[4] = {
        at, at + FmInitVector3(0.2f, 0.0f, 0.0f), at + FmInitVector3(0.0f, 0.2f, 0.0f), at + FmInitVector3(0.0f, 0.0f, 0.2f),
    };
    FmTetVertIds ids[1];
    ids[0].ids[0] = 0;
    ids[0].ids[1] = 1;
    ids[0].ids[2] = 2;
    ids[0].ids[3] = 3;
    FmArray<uint> incident[4];
    for (auto& a : incident) a.Add(0u);
    FmTetMeshBufferBounds bounds;
    FmComputeTetMeshBufferBounds(&bounds, nullptr, nullptr, incident, ids, nullptr, numVerts, numTets, false);
    FmTetMeshBufferSetupParams p;
    p.numVerts = bounds.numVerts;
    p.numTets = bounds.numTets;
    p.numVertIncidentTets = bounds.numVertIncidentTets;
    p.maxVertAdjacentVerts = bounds.maxVertAdjacentVerts;
    p.maxVerts = bounds.maxVerts;
    p.maxExteriorFaces = bounds.maxExteriorFaces;
    p.maxTetMeshes = bounds.maxTetMeshes;
    p.collisionGroup = 0;
    FmTetMesh* mesh = nullptr;
    FmTetMeshBuffer* buffer = FmCreateTetMeshBuffer(p, nullptr, nullptr, &mesh);
    if (!buffer) return nullptr;
    FmInitVertState(mesh, rest, FmMatrix3::identity(), FmInitVector3(0.0f), 1.0f, FmInitVector3(0.0f));
    FmTetMaterialParams material;
    material.restDensity = 700.0f;
    material.youngsModulus = 1.0e6f;
    material.poissonsRatio = 0.3f;
    material.fractureStressThreshold = 1.0e9f;
    FmInitTetState(mesh, ids, material);
    FmComputeMeshConstantMatrices(mesh);
    FmArray<uint> connectivity[4];
    for (auto& a : connectivity) a.Add(0u);
    if (!FmInitConnectivity(mesh, connectivity)) return nullptr;
    FmSetMassesFromRestDensities(mesh, 0.0f);
    if (FmFinishTetMeshInit(mesh) != 0) return nullptr;
    FmEnableSelfCollision(mesh, false);
    FmAddTetMeshBufferToScene(scene, buffer);
    *out = buffer;
    return mesh;
}

struct World {
    FmScene* scene = nullptr;
    FmRigidBody* wall = nullptr;
    FmTetMeshBuffer* buffer = nullptr;
    FmTetMesh* tet = nullptr;

    World() {
        FmSceneSetupParams sp;
        sp.maxTetMeshBuffers = 4;
        sp.maxTetMeshes = 4;
        sp.maxRigidBodies = 4;
        sp.maxDistanceContacts = 256;
        sp.maxVolumeContacts = 256;
        sp.maxVolumeContactVerts = 1024;
        sp.maxDeformationConstraints = 64;
        sp.maxGlueConstraints = 0;
        sp.maxPlaneConstraints = 0;
        sp.maxRigidBodyAngleConstraints = 4;
        sp.maxBroadPhasePairs = 64;
        sp.maxRigidBodyBroadPhasePairs = 64;
        sp.maxSceneVerts = 64;
        sp.maxTetMeshBufferFeatures = 256;
        sp.numWorkerThreads = 1;
        sp.rigidBodiesExternal = false;
        sp.maxConstraintSolverDataSize = FmEstimateSceneConstraintSolverDataSize(sp);
        scene = FmCreateScene(sp);
        FmTaskSystemCallbacks callbacks;
        callbacks.SetCallbacks(numThreads, workerIndex, submit, createEvent, destroyEvent, waitEvent, triggerEvent);
        FmSetSceneTaskSystemCallbacks(scene, callbacks);
        FmSceneControlParams control = FmGetSceneControlParams(*scene);
        control.gravityVector = FmInitVector3(0.0f); // nothing falls: only what the test pushes moves
        FmSetSceneControlParams(scene, control);

        // A wall 0.5 m thick, 5 m high, 10 m long round the origin: its
        // diagonal is ~11.2 m, so the old bound reached 11 m out on every axis.
        FmRigidBodySetupParams wp;
        wp.halfDimX = 0.25f;
        wp.halfDimY = 2.5f;
        wp.halfDimZ = 5.0f;
        wp.mass = 1.0f;
        wp.isKinematic = true;
        wp.collisionGroup = 0;
        wp.state.pos = FmInitVector3(0.0f);
        wp.bodyInertiaTensor = FmComputeBodyInertiaTensorForBox(0.25f, 2.5f, 5.0f, 1.0f);
        wall = FmCreateRigidBody(wp);
        FmAddRigidBodyToScene(scene, wall);
        FmEnableSleeping(scene, wall, true);
        // 3 m out from the wall's face: inside the old bound, far outside the box.
        tet = spawnTet(scene, FmInitVector3(3.0f, 0.0f, 0.0f), &buffer);
    }
    ~World() {
        if (scene) {
            FmRemoveRigidBodyFromScene(scene, FmGetObjectId(*wall));
            FmDestroyRigidBody(wall);
            FmDestroyTetMeshBuffer(buffer);
            FmDestroyScene(scene);
        }
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    void step() { FmUpdateScene(scene, 1.0f / 60.0f); }
};

} // namespace

TEST(FemfxScene, AThinWallOnlyPairsWithWhatIsNearIt) {
    World w;
    ASSERT_NE(w.tet, nullptr);
    w.step();
    const FmStepStageTimes& t = FmGetSceneStepStageTimes(*w.scene);
    EXPECT_EQ(t.numAwakeTetMeshes, 1u);
    EXPECT_EQ(t.numBroadPhasePairs, 0u); // was 1: the wall's cube reached the tet
}

TEST(FemfxScene, TheStepReportsItsStagesInOrder) {
    World w;
    w.step();
    const FmStepStageTimes& t = FmGetSceneStepStageTimes(*w.scene);
    for (int s = 1; s < FM_STEP_STAGE_COUNT; ++s) EXPECT_GE(t.endUs[s], t.endUs[s - 1]) << "stage " << s;
    EXPECT_GT(t.endUs[FM_STEP_STAGE_RETURN], 0.0);
}

TEST(FemfxScene, AStillWallSleepsAndAMeshComingAtItWakesItAndStops) {
    World w;
    for (int i = 0; i < 120; ++i) w.step();
    EXPECT_EQ(FmGetSceneStepStageTimes(*w.scene).numSleepingRigidBodies, 1u); // was never: a lone box had 1 fixed point of 3
    // Throw the tet at the wall's face (x = 0.25): it must stop at it.
    for (uint v = 0; v < 4; ++v) FmSetVertVelocity(w.scene, w.tet, v, FmInitVector3(-6.0f, 0.0f, 0.0f));
    float minX = 1.0e9f;
    bool touched = false;
    for (int i = 0; i < 90; ++i) {
        w.step();
        minX = std::min(minX, FmGetMinPosition(*w.tet).x);
        touched = touched || FmGetSceneStepStageTimes(*w.scene).numDistanceContacts > 0;
    }
    EXPECT_TRUE(touched);
    EXPECT_GT(minX, 0.2f); // not through the wall
}

// G391: FmSetState wakes the island of what it sets, even with the same state. PhysicsModule::setExternalBoxes set every
// Jolt proxy each step, so a stone box resting on the yard's still floor never slept, its stress crept past the armed
// threshold and it fell apart by itself; a proxy that hasn't moved is now left alone. This pins the FEMFX side of it.
TEST(FemfxScene, ResettingAStillBoxEveryStepKeepsWhatRestsOnItAwake) {
    World w;
    ASSERT_NE(w.tet, nullptr);
    FmSceneControlParams control = FmGetSceneControlParams(*w.scene);
    control.gravityVector = FmInitVector3(0.0f, -9.81f, 0.0f);
    FmSetSceneControlParams(w.scene, control);
    // Onto the wall's top (y = 2.5), the tet's flat face down.
    FmVector3 at[4] = { FmInitVector3(-0.1f, 2.51f, -0.1f), FmInitVector3(0.1f, 2.51f, -0.1f), FmInitVector3(-0.1f, 2.51f, 0.1f),
                        FmInitVector3(-0.1f, 2.71f, -0.1f) };
    for (uint v = 0; v < 4; ++v) {
        FmSetVertPosition(w.scene, w.tet, v, at[v]);
        FmSetVertVelocity(w.scene, w.tet, v, FmInitVector3(0.0f));
    }
    bool slept = false;
    for (int i = 0; i < 600 && !slept; ++i) {
        w.step();
        slept = FmIsTetMeshSleeping(*w.tet);
    }
    ASSERT_TRUE(slept) << "a tet resting on a still kinematic box falls asleep";
    EXPECT_GT(FmGetMinPosition(*w.tet).y, 2.4f); // on the wall, not through it
    for (int i = 0; i < 60; ++i) w.step(); // left alone: stays asleep
    EXPECT_TRUE(FmIsTetMeshSleeping(*w.tet));
    const FmRigidBodyState same = FmGetState(*w.wall);
    int awake = 0;
    for (int i = 0; i < 60; ++i) {
        FmSetState(w.scene, w.wall, same); // what the bridge did every step
        w.step();
        awake += !FmIsTetMeshSleeping(*w.tet);
    }
    EXPECT_GT(awake, 50) << "the same state, set again, wakes it";
}

#endif // KHY_ENABLE_FEMFX
