#pragma once

// Private to khy::RigidWorld: the cloth and hair it owns (Jolt soft
// bodies), air drag and wind on them, and the engine's clipping protection
// pass, run before every Jolt step. khy/Cloth.h, khy/Hair.h, docs/CLOTH.md
// and docs/HAIR.md describe what it does.

#include "khy/Cloth.h"
#include "khy/Hair.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/PhysicsStepListener.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/SoftBody/SoftBodyContactListener.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {
class ClothGpu;
}

namespace khy::detail {

class ClothSystem final : public JPH::PhysicsStepListener, public JPH::SoftBodyContactListener {
public:
    // jobs: the protection pass's broad phase runs on it (nullptr: one thread).
    // substeps: RigidWorld::Settings::clothSubsteps; focus: clothSubstepFocus.
    ClothSystem(JPH::PhysicsSystem& system, JPH::ObjectLayer layer, JPH::TempAllocator& temp, JPH::JobSystem* jobs, int substeps,
                bool focus = true);
    ~ClothSystem() override;
    ClothSystem(const ClothSystem&) = delete;
    ClothSystem& operator=(const ClothSystem&) = delete;

    // reuse: the id to give it (retune()), 0 = a new one.
    uint32_t add(const ClothDesc& desc, uint32_t reuse = 0);
    // RigidWorld::clothIds / clothDesc / retuneCloth / clothInsideSolids.
    std::vector<uint32_t> clothIds() const;
    const ClothDesc* desc(uint32_t id) const;
    bool retune(uint32_t id, const ClothDesc& desc);
    size_t insideSolids(uint32_t id, std::vector<uint32_t>* vertices) const;
    // Hair: guide strands (chains of distance constraints), in soft bodies of up to
    // kHairPart guides each (Jolt steps each body on its own thread).
    // reuse: the id to give it (retuneHair()), 0 = a new one.
    uint32_t addHair(const HairDesc& desc, uint32_t reuse = 0);
    // RigidWorld::hairIds / hairDesc / retuneHair (the editor's Hair panel).
    std::vector<uint32_t> hairIds() const;
    const HairDesc* hairDesc(uint32_t id) const;
    bool retuneHair(uint32_t id, const HairDesc& desc);
    void remove(uint32_t id);
    size_t count() const { return m_cloths.size(); } // soft bodies: cloth and hair parts
    size_t hairCount() const { return m_hairs.size(); }
    size_t clothCount() const;
    bool isHair(uint32_t id) const { return m_hairs.count(id) != 0; }
    bool hairPositions(uint32_t id, std::vector<glm::vec3>& out) const;
    void setHairJoint(uint32_t id, const glm::mat4& head);
    void setHairMotion(uint32_t id, float motion); // RigidWorld::setHairMotion
    void setHairLod(const HairLod& lod);           // RigidWorld::setHairLod
    void setHairViewer(const glm::vec3& position) { m_hairViewer = position; }
    void setHairOnCloth(uint32_t id, bool on);     // RigidWorld::setHairOnCloth
    void setHairVolume(uint32_t id, float volume, float cohesion); // RigidWorld::setHairVolume
    void setFocus(bool on) { m_focus = on; }       // RigidWorld::setClothSubstepFocus
    void setRestDrawn(bool on);                    // RigidWorld::setClothRestDrawn
    void setSubsteps(int n);                       // RigidWorld::setClothSubsteps
    void setRestSubsteps(int n);                   // RigidWorld::setClothRestSubsteps
    float hairMotion(uint32_t id) const;
    void resetHair(uint32_t id);
    void removeHair(uint32_t id);
    HairStats hairStats(uint32_t id) const;
    bool positions(uint32_t id, std::vector<glm::vec3>& out) const;
    // hard: snap every skinned vertex onto its skinned position (creation, reset).
    void setJoints(uint32_t id, const std::vector<glm::mat4>& joints, bool hard = false);
    void setProtection(uint32_t id, ClothProtection level);
    ClothProtection protection(uint32_t id) const;
    void reset(uint32_t id);
    ClothStats stats(uint32_t id) const;
    void setSewing(uint32_t id, float share); // RigidWorld::setClothSewing
    void setSewing(uint32_t id, const std::vector<float>& shares);
    void setWind(const glm::vec3& v);
    glm::vec3 wind() const { return m_wind; }
    // Full protection's pair search on the GPU (null: the CPU).
    void setGpu(std::shared_ptr<ClothGpu> gpu) { m_gpu = std::move(gpu); }
    double lastMs() const { return m_lastMs; }
    // The last update's time by stage (solve is left 0: RigidWorld fills it in).
    const ClothStepParts& lastParts() const { return m_lastParts; }
    // Cloths the engine's pass worked on last step (air, lifting, protection): 0 while every cloth sleeps.
    uint32_t lastPasses() const { return m_lastPasses; }
    bool anyAwake() const; // a cloth or hair Jolt is simulating now
    // Called by RigidWorld::step before Jolt's update. Returns how many
    // sub-steps to cut each collision step into: more than one while the
    // protection pass is undoing crossings (RigidWorld::Settings::clothSubsteps).
    int beginStep();
    void endStep(); // after the Jolt update: the protection pass on what it left

    void OnStep(const JPH::PhysicsStepListenerContext& context) override;
    JPH::SoftBodyValidateResult OnSoftBodyContactValidate(const JPH::Body& softBody, const JPH::Body& other, JPH::SoftBodyContactSettings& settings) override;
    void OnSoftBodyContactAdded(const JPH::Body& softBody, const JPH::SoftBodyManifold& manifold) override;

private:
    struct Cloth {
        JPH::BodyID body;
        std::shared_ptr<const ClothDesc> desc; // as added (null: a hair part); retune() makes it anew from this
        ClothProtection level = ClothProtection::Full;
        float contactInvMassScale = 1.0f;    // ClothDesc::contactMass as Jolt's inverse mass scale
        Fabric fabric;
        float wind = 1.0f;                   // ClothDesc::wind
        float thickness = 0.008f;
        int iterations = 6;                  // solver sub-steps per physics step (ClothDesc / HairStyle)
        std::vector<uint32_t> tris;          // faces (protection, air)
        // ClothMesh::seams: the Jolt edges they became (after Optimize's
        // reordering) and how long each started; setClothSewing() shortens them.
        JPH::Ref<JPH::SoftBodySharedSettings> shared;
        std::vector<uint32_t> seamEdges;
        std::vector<float> seamStart;
        std::vector<uint32_t> seamPair;      // per seam edge: its pair in ClothMesh::seams
        std::vector<glm::vec3> rest;         // rest pose, world
        std::vector<float> restArea;         // per triangle, m^2
        float meanEdge = 0.05f;
        std::vector<uint32_t> ringStart, ring; // each vertex's neighbours (CSR)
        std::vector<glm::vec3> prev;         // world positions after the last pass
        std::vector<glm::vec3> pos, vel;     // scratch: this pass
        // Per vertex: how often it was put back through a triangle lately
        // (+2 an update it was, -1 one it wasn't). Without sub-steps
        // (clothSubsteps = 1), a vertex undone again and again is let go
        // until it settles on a side (tangledAt): layers a solid presses
        // together would otherwise fight the solver until it blows up. With
        // sub-steps they are kept apart instead, and nothing is let go.
        std::vector<uint8_t> undoneStreak, undoneNow;
        std::vector<uint16_t> movedIn;       // scratch: the protection pass (1-based) that last moved it, 0 = none
        // untangle(): each vertex's triangles (CSR, rest topology), the
        // untangle() that last moved it, and its first triangle's index there.
        std::vector<uint32_t> vertTriStart, vertTris, untangleStamp;
        uint32_t untangleBase = 0;
        std::vector<glm::vec3> solved;       // scratch: pos as the solver left it, before protect()
        std::vector<uint8_t> nearOther;      // scratch: within an edge of a triangle not its own neighbourhood
        std::vector<float> motion, reach;    // scratch: how far each vertex moved this step; the most it or anything it touched moved
        std::vector<float> invMass;
        std::vector<glm::vec3> solidNormal; // per vertex, this update: the normal of the solid it rests on (world), 0 = none
        bool touchedSolid = false;          // solidNormal has any this update
        bool liftForSleep = false;          // settled: lifted off the solids' corners this update, then put to sleep
        glm::vec3 windAsleep{ 0.0f };       // the wind when it went to sleep: setWind() wakes it only for a real change
        std::vector<uint32_t> cornerTris;   // solidCorners() scratch: triangles straddling a solid's edge,
        std::vector<JPH::Vec3> cornerProbes; // 4 points each (local), and what the solids made of them
        std::vector<JPH::Plane> cornerPlane;
        std::vector<float> cornerDeep;
        std::vector<int> cornerHit;
        std::vector<JPH::Vec3> cornerLift;  // per vertex, zero between calls
        std::vector<JPH::Vec3> cornerBase;  // solidCorners() scratch: cornerLift at the start of its second pass
        std::vector<uint32_t> cornerLifted;
        // Awake: the same lift off the solids' corners, only for drawing
        // (positions()), so an edge never shows through a cloth that moves.
        std::vector<JPH::Vec3> drawLift;     // per vertex (local), zero but at drawLifted
        std::vector<uint32_t> drawLifted;
        std::vector<uint8_t> drawLiftHold;   // per vertex: updates its draw lift is kept before it sinks back (clearDrawLift())
        // As drawn, laid down onto what it rests on (restAsDrawn()): a vertex
        // is simulated a thickness off a solid or another layer (its ball),
        // but drawn as a sheet with no thickness, so that would show as
        // daylight between the layers. Per vertex, world space; empty = none.
        std::vector<glm::vec3> drawRest;
        std::vector<glm::vec3> solidAt;      // per vertex, this update: the point on the solid it rests on (world), with solidNormal
        std::vector<glm::mat4> bindPose;
        bool skinned = false;                // has Jolt skinned constraints
        // setJoints() this update: where the joints were and are (world). With
        // sub-steps, each collision step is skinned a share of the way
        // (skinBetween()), not the whole update's move in the first one.
        std::vector<glm::mat4> jointsWere, jointsNow;
        bool jointsMoved = false;
        // Worn (skinned, free to swing, with a back stop): its triangles'
        // fronts face away from the body. Cloth of the world (a curtain)
        // that gets between it and the body isn't kept there: let through
        // to the outside instead of carried along (underWorn).
        bool worn = false;
        std::vector<uint8_t> underWorn;      // per vertex, cloth of the world: updates since it was last between a worn cloth and its body (0 = not lately)
        bool prevValid = false;
        std::vector<glm::vec3> settleFrom;   // settle(): pos at the start of this window
        uint32_t settledFor = 0;             // settle(): updates into this window
        uint8_t stillWindows = 0;            // settle(): windows in a row it stayed put
        float calm = 0.0f;                   // settle(): 0 .. 1, how much it is helped to come to rest
        ClothStats stats;
        JPH::Body* stepBody = nullptr;       // this step's body when awake (OnStep only)
        std::vector<glm::vec3> triN, triNPrev; // per triangle, this pass: unit normal now and at the last pass
        std::vector<glm::vec4> triSphere;    // per triangle, this pass: bounding sphere (centre, radius), now and at the last pass
        std::vector<glm::vec3> triMove;      // per triangle, this pass: how far its centroid moved since the last pass
        std::vector<glm::vec3> triMixed;     // per triangle, this step: the cross term of its normal now and at the last pass (unit)
        uint32_t triBase = 0;                // first triangle's index in the pass's triangle arrays
        std::vector<uint32_t> edges;         // every edge once, pairs of vertices
        // Patches: small pieces of the surface (kPatchTriangles triangles
        // grown from a seed across shared edges), for skipping the parts of
        // the pass that can't find anything (ClothSystem::markPatches).
        uint32_t patches = 0;
        std::vector<uint32_t> triPatch, vertPatch, edgePatch; // the patch each is part of
        std::vector<uint8_t> vertLooked;     // scratch, this step: part of a patch the broad phase looks at
        std::vector<uint32_t> patchNearStart, patchNear;      // per patch: the patches sharing an edge with it (CSR)
        // Per patch: passes left in which it counts as busy (the pass moved
        // one of its vertices, or a neighbouring patch's, lately). Between
        // sub-steps only pairs with a busy patch are looked at (focus).
        std::vector<uint8_t> patchHeat;
        uint32_t edgeBase = 0;               // first edge's index in the pass's edge arrays
        // Hair: strands of `strandVerts` vertices (root, follicle, segments);
        // the air pushes on each segment as a cylinder `hairWidth` wide.
        bool hair = false;
        float hairMotion = 1.0f;             // setHairMotion: 1 natural .. 0 solid (not simulated)
        bool hairFree = false;               // hold 0: hangs free at natural
        bool hairOnCloth = true;             // HairDesc::onCloth: kept out of Full cloth by the protection pass
        float hairVolume = 0.0f, hairCohesion = 0.0f; // HairStyle::volume, cohesion
        int baseIterations = 6;              // the style's, before hairMotion
        uint32_t strandVerts = 0;
        float hairWidth = 0.0f;
    };
    // Cells an item's swept bounds cover (empty: skip it).
    struct CellBox {
        glm::ivec3 lo{0}, hi{-1};
        bool valid() const { return hi.x >= lo.x; }
    };
    // Spatial hash of items by cell (counting sort, Teschner et al. 2003).
    struct Grid {
        std::vector<uint32_t> start, fill, items;
        uint32_t mask = 0;
        void build(const std::vector<CellBox>& boxes);
        // Optional: what a query tests first, next to every entry in bucket
        // order, so it rejects most of a bucket reading memory in a row
        // (the edges' grid: its bounds, m_edgeMoves and CellBox lo; filled
        // after build()). Measured: 30% off the edge search in a heap; the
        // triangles' grid gained nothing (fewer candidates per bucket).
        struct Packed {
            glm::vec3 lo;
            uint32_t index;
            glm::vec3 hi;
            uint32_t moves;
            glm::ivec3 cell;
            uint32_t unused;
        };
        std::vector<Packed> packed;
    };
    void load(Cloth& c, JPH::Body& body);
    void store(Cloth& c, JPH::Body& body);
    uint32_t addHairPart(const HairDesc& desc, const std::vector<glm::vec3>& rest, size_t first, size_t count);
    void air(Cloth& c, float dt);
    void airOnStrands(Cloth& c, float dt);
    void hairAsAWhole(const std::vector<uint32_t>& parts, float dt); // HairStyle::volume and cohesion over a head's parts
    std::vector<float> m_hairGrid;     // hairAsAWhole() scratch: per cell, weight then velocity (4 floats)
    void protectAll(const JPH::BodyLockInterface& locks); // load, protect(), store every Full cloth
    void setHairMotionOf(Cloth& c, float motion);
    bool settle(Cloth& c);                                // has it stayed put long enough to sleep?
    void solidCorners(Cloth& c, JPH::Body& body, bool drawOnly); // lift triangles off the solids' edges and corners
    static void clearDrawLift(Cloth& c, bool awake, bool hold);
    void restAsDrawn();                                   // drawRest of every awake cloth, after the pass
    void protect();
    void untangle(); // cloth already through cloth, every few updates
    uint32_t m_untangleClock = 0;
    // untangle()'s scratch: every triangle, its cells, and their hash.
    struct UntangleRef {
        Cloth* c;
        uint32_t tri;
    };
    std::vector<UntangleRef> m_untangleTris;
    std::vector<CellBox> m_untangleBoxes;
    Grid m_untangleGrid;
    struct UntangleEdge {
        Cloth* c;
        uint32_t e; // its first vertex's index in c->edges
    };
    struct UntangleMoved {
        Cloth* c = nullptr;
        uint32_t v = 0;
        Cloth* o = nullptr;
        uint32_t t0 = 0, t1 = 0, t2 = 0;
    };
    struct UntangleShape {
        glm::vec3 n{0.0f}, lo{0.0f}, hi{0.0f};
        bool flat = false; // has a normal (not a sliver)
        bool thin = false; // nearly a line: the normal is not to be trusted
    };
    std::vector<UntangleShape> m_untangleShapes; // per triangle, as untangle() began
    std::vector<UntangleEdge> m_untangleEdges;
    std::vector<uint8_t> m_untangleFound;   // per edge: through a triangle, as untangle() began
    std::vector<CellBox> m_untangleDirty;   // cells of triangles an edge put back moved, this untangle()
    uint32_t m_untangleStampNow = 0;
    float m_untangleInv = 1.0f;
    static void untangleCells(float inv, const glm::vec3& lo, const glm::vec3& hi, CellBox& box);
    bool untangleEdge(Cloth& c, uint32_t e, bool apply, UntangleMoved* moved);
    void shapeTriangles(); // triN, triNPrev, triSphere of every active cloth
    bool nearInTopology(const Cloth& c, uint32_t v, uint32_t tri) const;
    bool edgesNear(const Cloth& c, uint32_t e, uint32_t f) const;
    static bool edgesApart(const Cloth& c, uint32_t e, const Cloth& o, uint32_t f, float gap);
    static bool edgesFar(const Cloth& c, uint32_t e, const Cloth& o, uint32_t f, float gap);
    // Both return true when they undid a crossing.
    // Look = true: only asks, writing nothing, "would the real test change
    // anything now?" (true where the real one starts writing), so the
    // threads can ask it of every pair at once (protect()).
    template <bool Look> bool testVertexTriangle(Cloth& c, uint32_t v, Cloth& o, uint32_t tri);
    template <bool Look> bool testEdgeEdge(Cloth& c, uint32_t e, Cloth& o, uint32_t f);
    template <bool Look> bool narrowPair(uint32_t i);
    // A vertex of pair i was last moved in that pass (untangled: by the last untangle()).
    bool pairMovedIn(uint32_t i, uint16_t pass, bool untangled = false) const;
    bool pairSelf(uint32_t i) const; // both sides of narrow pair i are of one cloth
    // The first narrow pass in tiles, on threads (task 134c): the crossings
    // undone, or UINT32_MAX when it can't (the old pass runs instead).
    uint32_t tiledPass(uint32_t pairCount);
    bool m_tiles = false;              // KHY_CLOTH_TILES=1: the first pass in tiles on the threads (off: one pair after another, one thread, as before task 134c)
    static constexpr float kTileEdges = 1.5f;        // a tile's side: this many of the coarsest cloth's edges (or 3 thicknesses)
    static constexpr uint32_t kTileColours = 27;     // 3 x 3 x 3
    static constexpr int kTileAxis = 1023;           // tiles along an axis at most (10 bits; more: the old pass)
    static constexpr uint32_t kMostTiles = 1u << 22; // tiles in all at most
    static constexpr uint32_t kTileParallel = 1024;  // a colour with fewer pairs runs on one thread (not worth waking the others)
    std::vector<uint32_t> m_vertTile;    // per vertex (pass-wide): its tile, x y z packed (UINT32_MAX: outside)
    std::vector<uint32_t> m_pairTile;    // per pair: its tile, or the tile count (left over)
    std::vector<uint32_t> m_tileRank;    // per tile: its place in colour order
    std::vector<uint32_t> m_colourFirst; // per colour: its first tile (in rank), and the end
    std::vector<uint32_t> m_tileStart, m_tileFill, m_tileOrder; // the pairs by tile rank
    std::vector<uint32_t> m_tileCut;     // tiledPass(): a colour's tiles shared out over the threads
    bool m_narrowLook = true;          // KHY_CLOTH_NARROW_LOOK=0: every pair gets the real test, one thread (to check the look against)
    std::vector<uint8_t> m_look;       // protect(): per pair, this pass's look said yes
    // The fail-safe (failSafe()): with it on, a look answers "is this pair
    // crossed now?" (in an only-crossings pass), not "would it write".
    bool m_checkCrossed = false;
    bool m_failSafe = true;            // KHY_CLOTH_FAIL_SAFE=0: off (what was there before task 134b)
    bool m_verified = false;           // protect(): its passes ended with one that found nothing crossed
    bool m_protected = false;          // protect() ran its passes this call (the pair lists are this step's)
    std::vector<uint32_t> m_safeGroup; // failSafe(): per vertex (pass-wide), its group (union-find), UINT32_MAX = not put back
    std::vector<glm::vec4> m_safeSum;  // failSafe(): per group, momentum and mass
    std::vector<uint8_t> m_safeBack;   // failSafe(): per vertex (pass-wide): 0 not put back, then the stage (failSafe())
    std::vector<glm::vec3> m_safeFrom; // failSafe(): per vertex, where it was before it was put back
    std::vector<int> m_safeBy;         // failSafe(): per vertex, the active worn cloth it is carried with (-1 none)
    bool m_safeHalf = true;            // KHY_CLOTH_FAIL_SAFE_HALF=0: put back all the way at once, not a step at a time
    std::vector<uint8_t> m_safeWhen;   // failSafe(): per vertex, the round it was last put back in
    std::vector<glm::mat4> m_safeCarry;   // failSafe(): per active cloth, a worn one's move with the body this collision step
    std::vector<uint8_t> m_safeCarried;   // failSafe(): per active cloth, 1 = worn and moved (m_safeCarry)
    bool m_eeEnds = true;              // KHY_CLOTH_EDGE_ENDS=0: edges crossing at the end of an edge that can't move are left to a vertex test (as before 134b round 2)
    bool m_failSafeWorn = true;        // KHY_CLOTH_FAIL_SAFE_WORN=0: a worn cloth is put back as any other
    uint32_t m_safeRounds = 0, m_safeVerts = 0, m_safeLeft = 0; // this update: rounds run, vertices put back, crossings left after the last round
    void failSafe();
    bool m_untangledNow = false;       // protectAll(): untangle() ran this call (failSafe() leaves what it put back)

    JPH::PhysicsSystem& m_system;
    JPH::ObjectLayer m_layer;
    JPH::TempAllocator& m_temp;
    JPH::TempAllocatorMalloc m_skinTemp; // skinBetween(): Jolt's own is in use while it steps
    int m_collisionStep = 0;             // OnStep: the update's collision step about to run (0-based)
    void skinBetween(const JPH::BodyLockInterface& locks);
    std::unordered_map<uint32_t, Cloth> m_cloths;
    uint32_t m_next = 1;
    std::unordered_map<uint32_t, std::vector<uint32_t>> m_hairs; // hair id -> its parts (ids in m_cloths)
    std::unordered_map<uint32_t, std::shared_ptr<const HairDesc>> m_hairDescs; // hair id -> as added (retuneHair makes it anew from this)
    // Hair LOD (khy/Hair.h): a hair's motion is what the game asked for (m_hairWanted, 1 by default)
    // times what its head's distance to the viewer allows (m_hairFar, 1 when near), in steps of a tenth.
    HairLod m_hairLod;
    glm::vec3 m_hairViewer{0.0f};
    std::unordered_map<uint32_t, float> m_hairWanted, m_hairFar;
    void applyHairMotion(uint32_t id);
    glm::vec3 m_wind{0.0f};
    float m_dt = 1.0f / 60.0f; // this collision step (OnStep), for friction
    bool m_onlyCrossings = false; // protect(): this pass only undoes crossings (checking the last one's pushes)
    uint16_t m_pass = 0;       // protect(): the narrow-phase pass running (1-based)
    bool m_protectedAfterStep = false; // endStep() ran the pass: the next step's first OnStep needn't
    int m_substeps = 1;        // while undoing crossings (RigidWorld::Settings::clothSubsteps)
    int m_sub = 1;             // sub-steps per collision step this update (beginStep)
    // Fewer sub-steps while layers only rest on each other (RigidWorld::
    // Settings::clothRestSubsteps; 0: always m_substeps).
    int m_restSubsteps = 0;
    bool m_restFixed = false;  // KHY_CLOTH_REST_SUBSTEPS set it: setRestSubsteps() leaves it
    bool m_restFailed = false; // a crossing got through at the rest count: m_substeps until every cloth has slept, or kCalmMost updates
    uint32_t m_restFailedFor = 0; // updates since
    bool m_atRest = false;     // this update takes the rest count (beginStep)
    uint32_t m_still = 0;      // updates in a row with nothing undone and nothing moving (kRestMotion); a new cloth starts it again
    float m_moved = 0.0f;      // this update: the most an awake vertex moved between two passes, times the sub-steps (so metres an update)
    float m_thinnest = 0.0f;   // this update: the thinnest cloth in the pass
    bool m_awake = false;      // this update: a cloth in the pass was awake
    bool m_skipCreases = true; // untangle() leaves a crease folding through its own neighbours (KHY_CLOTH_UNTANGLE_CREASES=1: those too)
    bool m_untangle = true; // a vertex poked through alone goes back to its neighbours' side (KHY_CLOTH_UNTANGLE=0: off)
    bool m_untangleLook = true; // untangle() looks on threads first (KHY_CLOTH_UNTANGLE_LOOK=0: every edge gets the real test, one thread, to check the look against)
    bool m_focus = true;       // RigidWorld::Settings::clothSubstepFocus
    bool m_restDrawn = false;  // RigidWorld::Settings::clothRestDrawn
    // Drawn lifts off solids' corners kept a while, and kept as it falls
    // asleep (task 134; the table cloths' edges "bubbled"): -1 (default,
    // task 134b) while the cloth is being helped to rest (calm > 0: not in
    // wind, where a held lift pointing the old way let an edge show
    // through), 1 always (KHY_CLOTH_LIFT_HOLD=1), 0 never (=0).
    int m_liftHold = -1;
    bool holdLift(const Cloth& c) const { return m_liftHold > 0 || (m_liftHold < 0 && c.calm > 0.0f); }
    bool m_restDrawnFixed = false; // KHY_CLOTH_REST_DRAWN set: the setting can't change it
    bool m_focusNow = false;   // this pass is between sub-steps and looks only at busy patches
    std::vector<uint8_t> m_patchBusy; // markPatches(): per patch (pass-wide), busy (patchHeat > 0)
    void heatPatches(Cloth& c); // after a pass: what it moved makes its patches busy, the rest cool down
    uint32_t m_calm = 1u << 20; // updates in a row in which the pass undid no crossing
    uint32_t m_calmNeeded = 30; // updates of m_calm before sub-steps stop (kCalmUpdates; longer where layers cross again at once)
    bool m_undid = false;      // this update's passes undid a crossing
    bool m_touched = false;    // this update's passes found any contact at all
    void setIterations();
    bool tangledAt(uint8_t streak) const;
    double m_stepMs = 0.0, m_lastMs = 0.0;
    ClothStepParts m_parts, m_lastParts; // this update's stages so far, and the last whole update's
    // KHY_CLOTH_TIMING: the stages summed over m_timingEvery updates, then logged.
    uint32_t m_timingEvery = 0, m_timingCount = 0, m_timingSubsteps = 0, m_timingSearches = 0, m_timingGpuSearches = 0, m_timingPasses = 0;
    uint32_t m_timingUndone = 0, m_timingAtRest = 0; // crossings undone; updates at the rest sub-steps
    double m_timingSlowestSearch = 0.0;
    uint64_t m_timingPairs = 0, m_timingEdgePairs = 0;
    std::array<double, 10> m_timingSum{}, m_timingMax{}; // the stages, then the whole pass
    ClothStepParts m_timingWorst;
    void logTiming();
    uint32_t m_passes = 0, m_lastPasses = 0;
    // Protection scratch, reused.
    std::vector<CellBox> m_triBox, m_edgeBox;
    std::vector<glm::vec3> m_triLo, m_triHi;        // per triangle: swept bounds + thickness
    std::vector<uint32_t> m_triCloth;               // per triangle (all active cloths): index in m_active
    std::vector<uint32_t> m_edgeCloth;              // per edge: index in m_active
    std::vector<glm::vec3> m_edgeLo, m_edgeHi;      // per edge: swept bounds + thickness
    std::vector<uint8_t> m_edgeMoves;               // per edge: 1 = an end can move, 2 = an end is near another surface
    struct VtPair { uint32_t cloth, vertex, tri; }; // m_active index, vertex, triangle (pass-wide index)
    struct EePair { uint32_t a, b; };               // pass-wide edge indices
    std::vector<VtPair> m_vtPairs;                  // this step's broad phase
    std::vector<EePair> m_eePairs;
    std::vector<uint32_t> m_vertBase;               // first vertex of each active cloth in the pass's vertex numbering
    // Patches of every active cloth, numbered through (m_patchBase per
    // cloth): this step's bounds and normal cones, and which pairs of them
    // the broad phase has to look at (a bit matrix).
    std::vector<uint32_t> m_patchBase;
    std::vector<glm::vec3> m_patchLo, m_patchHi;
    std::vector<glm::vec4> m_patchCone;             // axis, half-angle (radians)
    std::vector<uint8_t> m_patchLooked;             // in any pair the broad phase looks at
    std::vector<uint64_t> m_patchPairs;             // bit a * total + b: look for contacts between patches a and b
    std::vector<uint32_t> m_edgePatch;              // per edge (pass-wide): its patch (pass-wide)
    std::vector<glm::vec3> m_patchSum;              // scratch: sum of each patch's normals
    std::vector<float> m_patchLowest;               // scratch: the lowest cosine from each patch's axis (-2: no cone)
    uint32_t m_patchTotal = 0;
    bool m_allPairs = false;                        // too many patches for the bit matrix: look at every pair
    static void buildPatches(Cloth& c);
    void markPatches();
    bool patchPair(uint32_t a, uint32_t b) const {
        if (m_allPairs) return true;
        const uint64_t bit = uint64_t(a) * m_patchTotal + b;
        return (m_patchPairs[bit >> 6] >> (bit & 63)) & 1u;
    }
    struct Worker {                                 // one thread's broad-phase scratch and results
        std::vector<uint32_t> stamp;
        std::vector<VtPair> vt;
        std::vector<EePair> ee;
        double sized = 0.0;                         // box sizes summed, and how many (cell size)
        size_t boxes = 0;
        size_t misses = 0;                          // a phase's own count (colouredPass: crossings undone)
    };
    std::vector<Worker> m_workers;
    struct Crew;
    std::vector<std::pair<Cloth*, JPH::Body*>> m_lifting; // endStep() scratch: the cloths solidCorners() looks at
    std::unique_ptr<Crew> m_crew;                   // parallel()'s threads, started on first use
    std::vector<uint32_t> m_queries;                // searchOnCpu: the vertices (then edges) that look
    JPH::JobSystem* m_jobs = nullptr;
    bool m_between = false; // endStep(): after Jolt's update, not between its sub-steps
    // grain: the fewest items worth a job of their own.
    void parallel(uint32_t count, const std::function<void(uint32_t, uint32_t, Worker&)>& fn, uint32_t grain = 256);
    Grid m_triGrid, m_edgeGrid;
    std::vector<Cloth*> m_active;
    // The GPU's search (khy::ClothGpu): the queries packed for it, its
    // answers, and every edge in a hash of its own (the CPU's holds only
    // those near another surface, known only after the vertex queries).
    std::shared_ptr<ClothGpu> m_gpu;
    bool m_gpuCheck = false; // KHY_CLOTH_GPU_CHECK=1: the CPU searches too, and differences are logged
    std::vector<uint32_t> m_gpuWords, m_gpuVt, m_gpuEe, m_gpuFlags;
    std::vector<CellBox> m_vertBox, m_edgeAllBox;
    Grid m_edgeAllGrid;
    bool searchOnGpu(size_t triTotal, size_t edgeTotal, float cell);
    void searchOnCpu(size_t triTotal, size_t edgeTotal, float cell);
    std::vector<uint8_t> m_edgeLooked; // per edge: its patch is looked at
    uint64_t m_gpuChecks = 0, m_gpuDiffered = 0;
    // Which searches faster here (averages of recent searches, ms); the
    // slower one is timed again every kSearchProbe searches.
    double m_gpuSearchMs = 0.0, m_cpuSearchMs = 0.0;
    uint64_t m_searches = 0;
    bool m_cpuFaster = false;
    // The slower one's next timing, and the searches between timings: a
    // timing that finds it still far slower doubles the gap (a GPU slower
    // than the CPU was a spike every 64 searches); a scene that doubles or
    // halves in size starts over.
    uint64_t m_nextProbe = 1, m_probeGap = 64;
    size_t m_probeSize = 0;
    // Seen from cell c only when it is the first cell (per axis) that the
    // query's box (from qa) and this box both cover, and the box covers it
    // (it is not in the bucket only by sharing a hash): once per pair,
    // whichever cells they share, the same on the CPU and the GPU.
    static bool firstShared(const glm::ivec3& c, const glm::ivec3& qa, const CellBox& box) {
        if (glm::any(glm::lessThan(c, box.lo)) || glm::any(glm::greaterThan(c, box.hi))) return false;
        return c == glm::max(qa, box.lo);
    }
};

} // namespace khy::detail
