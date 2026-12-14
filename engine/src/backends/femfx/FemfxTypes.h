#pragma once

// The soft-body backend's private view (task 221): the solver's own types behind the opaque handles of khy/SoftScene.h,
// and the parts of PhysicsModule that hold them. Only the files in this folder (and the soft-body tools and tests) include it.
#include "FemfxHandles.h"
#include "khy/modules/PhysicsModule.h"

#include <cstdlib>

#if KHY_ENABLE_FEMFX

namespace khy {

struct PhysicsModule::ContactReport {
    std::vector<AMD::FmCollisionReportDistanceContact> contacts;
};

// A blast that wore a breakable part (wearWithin) while its split was still pending: the push it gave the whole
// part is soaked up by the stiff part within the ticks before the split, so splitBreakablePart gives it again to the
// pieces that come loose (G257). In FEMFX units, as physicsBlast works in them.
struct FemfxPendingBlast {
    glm::vec3 center{0.0f};
    float radius = 0.0f, speed = 0.0f;
};

struct PhysicsModule::SpawnedTet {
    AMD::FmTetMesh* tetMesh = nullptr;               // owned by tetMeshBuffer, not separately
    AMD::FmTetMeshBuffer* tetMeshBuffer = nullptr;
    uint32_t sceneBufferId = 0;                          // needed to remove it from the scene later
    Material material;
    // Render data. Only the *exterior* faces of the tet mesh are
    // drawn — interior faces are shared by two tets and can never be
    // seen, and they were most of the triangles (a 6x2x6 glass sheet
    // has 432 tets = 1,728 faces, of which ~150 are on the outside).
    // Fracture turns interior faces into new exterior ones, and
    // FEMFX's own exterior-face list tracks that, so crack surfaces
    // still show up. Flat-shaded, non-indexed: 3 unique vertices per
    // face (see docs/BUGS.md BUG-006 for why vertices aren't shared).
    //
    // cpuVerts is rebuilt only while some piece of the object is
    // awake; once FEMFX puts every piece to sleep, the last build is
    // reused as-is. One GPU buffer per frame in flight, so writing
    // this frame's copy never races the GPU reading last frame's.
    std::vector<Vertex> cpuVerts;
    uint64_t cpuVersion = 0;
    // objectsView()'s box round cpuVerts, worked out again only when cpuVersion moves on.
    mutable glm::vec3 viewLo{ 0.0f }, viewHi{ 0.0f };
    mutable uint64_t viewVersion = ~uint64_t(0);
    std::unique_ptr<rhi::Buffer> vertexBuffers[Renderer::kMaxFramesInFlight];
    uint64_t gpuVersion[Renderer::kMaxFramesInFlight] = {};
    uint32_t maxRenderVerts = 0;  // capacity of each vertexBuffers[] entry
    bool asleep = false;          // every piece asleep as of the last prepareRenderData()
    glm::vec3 color{1.0f};
    uint32_t numVerts = 0;
    uint32_t numTets = 0;

    // Real fracture support — see spawnTetMesh()'s own comment for
    // the full account of what this needed. A fracturable object can
    // split into many independently-moving FmTetMesh pieces at
    // runtime (FmGetNumTetMeshes() grows past 1); prepareRenderData()
    // walks every piece either way, so rendering no longer branches
    // on this flag.
    bool fracturable = false;
    bool plastic = false; // see spawnPlasticTetMesh()'s own comment
    uint32_t maxVerts = 0;
    uint32_t maxTets = 0;

    // Kept alive for this object's whole lifetime — see the struct
    // comment above for why. std::vector rather than fixed-size
    // arrays now that a spawned object's vertex/tet count is
    // genuinely variable, not always exactly 4/1 — safe for the
    // same reason fixed arrays were safe: SpawnedTet itself is
    // heap-allocated (std::unique_ptr, see m_objects below) and
    // never moved once created, so these vectors' own internal
    // buffers are just as stable as fixed member arrays were,
    // provided nothing resizes them after spawnTetMesh() finishes
    // building them once — which is exactly how they're used.
    std::vector<AMD::FmVector3> restPositions;
    std::vector<AMD::FmTetVertIds> tetVertIds;
    std::vector<AMD::FmArray<uint32_t>> vertIncidentTets;
    // Fracture-specific, only populated/used when fracturable —
    // same lifetime reasoning as the arrays above.
    std::vector<AMD::FmFractureGroupCounts> fractureGroupCounts;
    std::vector<uint32_t> tetFractureGroupIds;
    std::vector<uint16_t> tetFlags;                  // FM_TET_FLAG_* per tet, kept alive for FEMFX

    // Embedded render meshes (spawnTetMeshWithOptions drawOnlyCracks):
    // only faces that were *inside* the original mesh are drawn —
    // bit f of originalExterior[t] = face f of buffer tet t was on the
    // outside at spawn. restInverse[t] = inverse of the tet's rest
    // edge matrix, for deformation gradients.
    bool drawOnlyCracks = false;
    uint32_t loggedPieces = 1;                       // last piece count written to the log
    bool armPending = false;                         // see TetSpawnOptions::armFractureAfterSeconds
    uint32_t armAge = 0, armMaxTicks = 0;            // ticks since spawn, deadline
    AMD::FmTetMaterialParams armedParams{};          // the real material, applied when armed
    std::vector<float> settleStress;                 // per tet: peak stress while settling
    std::vector<float> tetStrength;                  // per tet threshold multiplier (TetSpawnOptions)
    rhi::BindGroup textureSet{};    // image file texture (TetSpawnOptions), else the material's own
    std::vector<glm::vec2> vertexUVs;                // per original vertex (optional)
    InteriorFill interior;                           // crack face colour (TetSpawnOptions::interior)
    std::vector<uint8_t> originalExterior;
    std::vector<glm::mat3> restInverse;
    // Part of a Breakable (below): which one, and the baked tet /
    // vertex each local tet / vertex is.
    ObjectHandle breakable = kInvalidHandle;
    std::vector<uint32_t> bakedTetOf, bakedVertOf;
    int breakGrace = 0;     // ticks before a freshly split part may break (see updateBreakables())
    int breakPending = -1;  // >= 0: overloaded, splits in this many ticks
    int breakWaited = 0;    // steps this part waited to split (PhysicsModule::setBreaksPerStep)
    uint64_t bornTick = 0;  // for the debris budget (oldest goes first)
    // Blasts that wore this part (wearWithin) while its split was still pending (FemfxPendingBlast, G257).
    std::vector<FemfxPendingBlast> pendingBlasts;
};

// KHY_FEMFX_BLAST_LOOSE=0: a blast's push is not given again to the pieces it wore loose (the way before G257).
inline bool blastLooseOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_FEMFX_BLAST_LOOSE");
        return !(v && v[0] == '0');
    }();
    return on;
}

} // namespace khy

#endif // KHY_ENABLE_FEMFX
