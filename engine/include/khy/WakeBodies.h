#pragma once
// Things that bend when hit and stand still otherwise (row 29c step 2; step 1 is khy/WakeZones.h, the bookkeeping).
// research/femfx-worlds.md H1 + H2: a steel beam, a car door, a brick wall cost nothing while they stand; a hit wakes
// the one it struck into a soft body on a coarse cage of tetrahedra with its drawn mesh glued in it (khy/VehicleCage.h:
// FEMFX when the build has it, else the cage's springs), it bends and settles, then sleeps: its new shape is baked back
// into its still mesh and its tetrahedra are freed. A dent that goes too deep breaks it (the caller hands it to its rigid
// breakables). The awake-tetrahedra budget (WakeZones) keeps the frame time flat: past it a hit wakes the thing on its
// coarser cage, or bakes a less important awake one early, or is refused (the caller's fallback takes the hit).
//
//   khy::WakeBodies bodies(options);
//   const uint32_t beam = bodies.add(copyId, *models->model(modelOf(copyId)), models->transform(copyId));
//   khy::WakeBodies::Hit h = bodies.hit(point, pushDirection, depth, eye);   // a bullet, a hammer blow, a blast
//   every frame: for (uint32_t id : bodies.update(dt)) draw(bodies.body(id));  // the ones whose shape changed
//   for (uint32_t id : bodies.takeBroken()) ...                               // broke: the rigid breakables take them
//
// Pure CPU, no ModelModule: the caller draws Body::dented (ModelModule::setDeformedTopology on `rest` when
// `topology` is set, then setDeformedVertices). Tests: tests/test_wake_bodies.cpp.
#include "khy/ModelAsset.h"
#include "khy/VehicleCage.h"
#include "khy/VehicleFlex.h"
#include "khy/WakeZones.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// How the things are caged, how they bend and when they break.
struct WakeBodyOptions {
    WakeZoneOptions zones;          // the awake-tets budget, when one has settled, bake on settle (on) or only sleep
    VehicleCageOptions cage;        // the full cage: its cell size (m) and how the metal gives
    float coarseCell = 2.0f;        // the coarser cage's cells are this many times the full one's
    std::string solver;             // "femfx", "springs" or "" (FEMFX when the build has it)
    float hitRadius = 0.35f;        // m: a dent's radius at no depth; it grows 2.5 times the depth (as VehicleWreck)
    float maxEdge = 0.07f;          // m: the mesh is cut finer where a dent lands (khy::refineNear)
    float breakDepth = 0.0f;        // m a cage corner may be pushed from where it was made before the thing breaks (0: never)
};

// The things a hit can wake, each a placed model with its cage.
class WakeBodies {
public:
    // One thing: the copy it draws on, its mesh as dented, its cages and, while awake, its solver.
    struct Body {
        uint32_t zone = 0;               // its id (WakeZones')
        uint32_t instance = 0;           // the caller's copy (a ModelModule instance)
        std::string name;
        glm::mat4 place{1.0f};           // model to world, uniform scale
        float scale = 1.0f;              // model units to metres
        glm::vec3 lo{0.0f}, hi{0.0f};    // its box in the world
        DentedBody dented;               // what is drawn: `rest` (baked dents in it), `positions` and `normals` now
        bool topology = true;            // `rest` changed (cut finer, or a bake): ModelModule::setDeformedTopology again
        VehicleCage cage, coarseCage;
        std::unique_ptr<CageSolver> solver; // while awake or resting
        bool onCoarse = false;           // the solver runs the coarser cage
        CageSkin skin;
        std::vector<glm::vec3> now;      // the running cage's corners (body space, m)
        float deepest = 0.0f;            // m the furthest corner is from where it was made, this wake
        bool broken = false;             // a dent went past breakDepth: no longer woken (takeBroken)
        float breakDepth = -1.0f;        // m, this one's own (setBreakDepth); below 0: the options'
        size_t bakes = 0, wakes = 0;
        const VehicleCage& running() const { return onCoarse ? coarseCage : cage; } // the cage the solver runs
    };
    // What a hit did.
    struct Hit {
        uint32_t zone = 0;   // the thing it was in (0: none)
        bool woke = false;   // it is awake now (newly or again)
        bool coarse = false; // on its coarser cage (the budget was short)
        bool refused = false; // over the budget: nothing bent, the caller's fallback takes it
        size_t bakedEarly = 0; // awake ones baked early to make room
    };

    explicit WakeBodies(const WakeBodyOptions& options = {});

    // A thing that can wake: the caller's copy `instance` of `model` standing at `place` (model to world; its scale
    // makes metres), how much it matters (WakeZones::add) and a name for the log. Returns its id (0: no triangles).
    uint32_t add(uint32_t instance, const ModelData& model, const glm::mat4& place, float importance = 1.0f, const std::string& name = "");
    // A hit at `point` (world) pushing along `push` `depth` m deep, seen from `eye` (how big it looks: who wakes first).
    Hit hit(const glm::vec3& point, const glm::vec3& push, float depth, const glm::vec3& eye);
    // Steps the awake ones `dt` seconds, settles and bakes; returns the ones whose shape changed (draw them).
    std::vector<uint32_t> update(float dt);
    // The ones that broke since the last call (each once).
    std::vector<uint32_t> takeBroken();
    // Its drawn triangles changed since the last call (cut finer where a dent landed, or a dent baked in): the caller
    // gives ModelModule::setDeformedTopology `rest` again before the new positions.
    bool takeTopology(uint32_t zone);
    // This one breaks when a dent goes `metres` deep (0: never; below 0: as the options say).
    void setBreakDepth(uint32_t zone, float metres);
    // Forgets every thing (a scene change).
    void clear();

    const Body* body(uint32_t zone) const;            // null: unknown
    std::vector<uint32_t> ids() const;                // every thing's id, in the order added
    size_t size() const { return m_bodies.size(); }
    WakeZones& zones() { return m_zones; }            // the bookkeeping (stats, awakeTets, options)
    const WakeZones& zones() const { return m_zones; } // the same, to read
    WakeBodyOptions& options() { return m_options; }  // a new cage size counts for things added after
    // The box of `zone` widened by the zones' margin holds `point` (a blast's reach is the caller's).
    glm::vec3 closestPoint(uint32_t zone, const glm::vec3& point) const;

private:
    Body* find(uint32_t zone);    // the thing with this id (null: unknown)
    void wakeSolver(Body& b, bool coarse); // its solver on the full or the coarser cage, its mesh glued in that cage
    void bake(Body& b);           // its shape into `rest`, its solver freed
    WakeBodyOptions m_options;
    WakeZones m_zones;
    std::vector<std::unique_ptr<Body>> m_bodies;
    std::vector<uint32_t> m_broken;
};

} // namespace khy
