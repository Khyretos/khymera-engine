#pragma once
// A car's doors and bumpers, which a crash bends loose and then tears off (task 200, step 2). Kees 2026-11-15: crashes
// should look like crashes; the plan: "only detachable parts (doors, bumpers, hood) are split off", with no hand
// rebuild of the models.
//
// Where they are: a mesh part named so (a model built with doors of their own: "Door_L", "SM_Veh_..._Bumper_Front")
// is that part whole. Most Synty cars are one shell, so the parts are found on it by where they sit: a door is the
// side faces between the wheel arches, from the sill to the window line (two a side when that stretch is long, as a
// saloon's), a bumper the low faces of the nose and the tail past the wheels.
//
// What becomes of them: each hit near a part adds its dent depth to the part's harm (all of it inside the part's box,
// fading out `reach` past it). Past `hang` the part hangs: a door on its front edge's hinge, a bumper from the end the
// hit was not (khy::VehicleWreck makes it a body of its own on a hinge to the chassis). Past `off` it tears off.
// Repaired, every part is back on.
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

struct DentedBody;

// One door or bumper of a vehicle's body (body space, metres).
struct VehiclePart {
    // What it is.
    enum class Kind : uint8_t {
        Door,   // swings on its front edge
        Bumper, // hangs from one end
    };
    // Where it is.
    enum class State : uint8_t {
        On,      // in its place, drawn with the body
        Hanging, // a body of its own on a hinge to the chassis
        Off,     // torn off, loose
    };
    std::string name;                 // "door_front_left", "door_rear_right", "bumper_front", "bumper_back"
    Kind kind = Kind::Door;
    int side = 0;                     // a door: +1 on the left (+X), -1 on the right; a bumper: +1 at the front, -1 at the back
    glm::vec3 min{0.0f}, max{0.0f};   // its box: the triangles whose middle is in it (and that face its way) are its own
    int mesh = -1;                    // a mesh part named for it: every triangle of that part is its own, the box only says where
    float mass = 20.0f;               // kg
    float harm = 0.0f;                // m of dent the hits near it added up
    State state = State::On;
};

// When parts hang and come off: m of dent added up near them (VehicleDamage dents: about 0.12 m at 10 m/s).
struct VehiclePartsOptions {
    float doorHang = 0.10f, doorOff = 0.28f;
    float bumperHang = 0.07f, bumperOff = 0.18f;
    float reach = 0.3f;               // m past a part's box a hit still harms it (fading to nothing there)
};

// The body's measures the parts are found from (body space, metres; khy::VehicleModelParts at the vehicle's scale).
struct VehicleShape {
    glm::vec3 min{0.0f}, max{0.0f};   // the body without its wheels
    std::vector<glm::vec3> wheels;    // each wheel's middle
    std::vector<float> radius;        // and radius
    float bedLength = 0.0f;           // m of open load bed at the back (a pickup's): no door there
};

// The doors and bumpers of `body` (model space, drawn `scale` times its size). None for a body without four or more
// wheels or with a side too short for a door.
std::vector<VehiclePart> findVehicleParts(const ModelData& body, float scale, const VehicleShape& shape);

// True when a triangle of mesh part `mesh` with its middle at `middle` and facing `normal` (body space, metres) is
// the part's own.
bool partHasTriangle(const VehiclePart& part, int mesh, const glm::vec3& middle, const glm::vec3& normal);

// Which part each triangle of the body's rest soup is (-1: none), per mesh part, per triangle.
std::vector<std::vector<int16_t>> partsOfTriangles(const std::vector<VehiclePart>& parts, const DentedBody& body, float scale);

// A hit `depth` m deep at `at` (body space, metres): its harm added to the parts it reaches. Returns the parts whose
// state changed (On to Hanging, either to Off).
std::vector<size_t> harmParts(std::vector<VehiclePart>& parts, const glm::vec3& at, float depth, const VehiclePartsOptions& options = {});

// Where a hanging part turns: a door on a hinge up its front edge (it swings out: degrees `minDeg`..`maxDeg` about
// `axis`, the start 0); a bumper from the end away from `hitAt`, about the way forward, its free end dropping.
struct PartHinge {
    glm::vec3 anchor{0.0f}, axis{0.0f, 1.0f, 0.0f};
    float minDeg = 0.0f, maxDeg = 0.0f;
};
// The hinge `part` hangs on after a hit at `hitAt` (body space, metres).
PartHinge partHinge(const VehiclePart& part, const glm::vec3& hitAt);

const char* partStateName(VehiclePart::State state); // "on", "hanging", "off"

} // namespace khy
