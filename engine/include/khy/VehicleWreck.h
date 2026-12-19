#pragma once
// A vehicle body that crashes like a car (task 200, step 2): its shell on a cage that bends like sheet metal
// (khy/VehicleCage.h) and its doors and bumpers bent loose and torn off (khy/VehicleParts.h), drawn on the vehicle's
// own body copy. vehicle.damage(id, {on = true, cage = true, parts = true}) in Lua (ScriptVehicles.cpp makes one per
// vehicle at its first hit); docs/VEHICLES.md "A cage that bends, doors and bumpers that come off".
//
//   khy::VehicleWreck wreck(bodyModel, scale, shape, options);
//   wreck.hit(localPoint, localPush, depth);              // each VehicleDamage dent (body space, metres)
//   every frame: wreck.update(dt, world, models, chassisBody, bodyCopy);
//   wreck.release(world, models);                          // before the vehicle goes (its loose parts go too)
//
// A hanging part is a body of its own (a hull of its triangles, debris: characters pass through it) on a hinge to the
// chassis that does not collide with it; torn off, the hinge goes and it falls where it is. Both are drawn as a copy
// of the body's model showing only that part's triangles, dented as they were; the body stops drawing them.
#include "khy/RigidWorld.h"
#include "khy/VehicleCage.h"
#include "khy/VehicleFlex.h"
#include "khy/VehicleParts.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class ModelModule;

// One vehicle's crash body: its cage, its loose parts and the soup it is drawn with.
class VehicleWreck {
public:
    // What it does; the cage and the parts can each be off.
    struct Options {
        bool cage = true;          // the body bends on a cage (off: each dent pressed in by itself, khy::dentMetal)
        std::string solver;        // "femfx", "springs" or "" (FEMFX when the build has it)
        bool parts = true;         // doors and bumpers hang and come off
        VehicleCageOptions cageOptions;
        VehiclePartsOptions partOptions;
        float maxEdge = 0.07f;     // m: the shell cut finer where a dent lands (khy::refineNear), so a big flat panel bends
    };
    // A part off its place: its body, hinge and drawn copy.
    struct Loose {
        size_t part = 0;
        uint32_t instance = 0;                       // ModelModule::InstanceId
        RigidWorld::BodyId body = RigidWorld::kNoBody;
        RigidWorld::JointId hinge = 0;
    };

    // `body`: the vehicle's body model (model space), drawn `scale` times its size as ModelModule model `bodyModel`.
    VehicleWreck(const ModelData& body, uint32_t bodyModel, float scale, const VehicleShape& shape, const Options& options);
    VehicleWreck(const VehicleWreck&) = delete;
    VehicleWreck& operator=(const VehicleWreck&) = delete;

    // A dent `depth` m deep at `at` pushing along `push` (body space, metres; a khy::VehicleDamage dent). Taken on the
    // next update().
    void hit(const glm::vec3& at, const glm::vec3& push, float depth);
    // Takes the hits, steps the cage while it moves, draws the body on `bodyCopy` (only when it changed), hangs and tears
    // parts and draws them where their bodies are. `chassis`: the vehicle's body in `world`.
    void update(float dt, RigidWorld& world, ModelModule& models, RigidWorld::BodyId chassis, uint32_t bodyCopy);
    // Its loose parts' bodies, hinges and copies gone (before the vehicle goes, and on a repair).
    void release(RigidWorld* world, ModelModule* models);
    // As made again: the cage unbent, every part back on, the body drawn as its model (`bodyCopy`'s deformation cleared).
    void repair(RigidWorld* world, ModelModule* models, uint32_t bodyCopy);

    const std::vector<VehiclePart>& parts() const { return m_parts; } // its doors and bumpers
    const std::vector<Loose>& loose() const { return m_loose; }       // the ones hanging or off
    const char* solverName() const { return m_solver ? m_solver->name() : "none"; } // "femfx", "springs" or "none"
    const std::string& solverWhy() const { return m_solverWhy; }    // why FEMFX was not used, when it was asked for
    size_t triangles() const { return m_body.triangles(); }          // the drawn shell's
    size_t cageCorners() const { return m_cage.tets.vertices.size(); } // the cage's (0: no cage)
    bool moving() const { return m_moving; }                          // the cage is still settling

private:
    // The part a body of its own on a hinge to the chassis, drawn by its own copy.
    void hang(size_t part, RigidWorld& world, ModelModule& models, RigidWorld::BodyId chassis, const glm::vec3& hitAt, uint32_t bodyCopy);
    // Its hinge gone, a shove away from the car.
    void tear(Loose& l, RigidWorld& world, RigidWorld::BodyId chassis);
    // The shell on `bodyCopy`, the parts not on it shrunk away.
    void draw(ModelModule& models, uint32_t bodyCopy);

    // A dent waiting for the next update().
    struct Hit {
        glm::vec3 at{0.0f}, push{0.0f};
        float depth = 0.0f;
    };
    Options m_options;
    uint32_t m_bodyModel = 0;
    float m_scale = 1.0f;
    DentedBody m_body;                              // the shell, cut finer where dents landed (model space)
    DentedBody m_made;                              // and as made (a repair puts it back)
    VehicleCage m_cage;
    CageSkin m_skin;
    std::unique_ptr<CageSolver> m_solver;
    std::string m_solverWhy;
    std::vector<glm::vec3> m_now;                   // the cage's corners now
    std::vector<VehiclePart> m_parts;
    std::vector<std::vector<int16_t>> m_partOf;     // per mesh part, per triangle: its part (-1 none)
    std::vector<Loose> m_loose;
    std::vector<Hit> m_hits;
    bool m_moving = false, m_topology = true, m_redraw = false;
};

} // namespace khy
