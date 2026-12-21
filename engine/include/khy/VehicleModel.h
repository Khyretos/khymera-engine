#pragma once

#include "khy/Interactions.h"
#include "khy/ModelAsset.h"
#include "khy/Vehicle.h"

#include <glm/glm.hpp>

#include <cmath>
#include <string>
#include <vector>

namespace khy {

// A vehicle's art taken apart for khy::VehicleDesc: the body without its wheels, and each wheel as a model of its own,
// centred on the wheel. A part is a wheel when its name (the model file's node name) has "wheel" in it and is not a
// steering wheel: Synty's packs name them so (SM_Veh_Motorbike_01_Wheel_Front, SK_..._Wheel_fl). Model space: +Z is
// forward, +Y up, +X the vehicle's left, as khy/Vehicle.h.
struct VehicleModelParts {
    ModelData body;
    // In VehicleDesc order: front-left, front-right, rear-left, rear-right (a car; a three-axle truck has its middle
    // pair between) or front, rear (a bike).
    std::vector<ModelData> wheels;
    std::vector<glm::vec3> centres; // each wheel's middle, model space
    std::vector<float> radius, width;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f}; // the body without the wheels
    glm::vec3 seat{0.0f};                        // where a rider's hips go (a part named "seat", else a guess from the size)
    bool hasHandle = false;                      // a handlebar or steering wheel part was found
    glm::vec3 handle{0.0f};                      // its middle
    float handleReach = 0.0f;                    // m from its middle to where each hand holds it
    // G668: where a seated rider's feet go (between them, the soles), when found on a low cab's floor
    glm::vec3 feet{0.0f};
    // G668: true when `feet` was found (else vehicleRiderShapes guesses them under the seat at the body's bottom)
    bool hasFeet = false;
    // Degrees the model was turned about its up axis so it faces +Z (a model built along X, as Synty's
    // POLYGON_Construction trucks are: its wheels then lie along X). 0 when it already did.
    float turned = 0.0f;
    // Where it hitches, model space, first guesses (the vehicle's "hitch" shape in interactions.json wins, vehicle.hitch):
    // `hitch` the tow ball, the middle of its back a little over the wheels' middles; `drawbar` the tip of its front at
    // the height of what is there (a trailer's drawbar eye).
    glm::vec3 hitch{0.0f}, drawbar{0.0f};
    // Two wheels side by side on one axle: a trailer (an aanhanger), which only rolls behind what tows it.
    bool oneAxle() const { return wheels.size() == 2 && centres.size() == 2 && std::abs(centres[0].z - centres[1].z) < 0.3f; }
    // Two wheels one behind the other: a motorcycle.
    bool bike() const { return wheels.size() == 2 && !oneAxle(); }
    // On tracks (splitTrackedModel): its four wheels are the tracks' ends, not drawn (the wheel models are empty).
    bool tracked = false;
};

// A machine on tracks (G445, the mini digger): no wheel parts, so four wheels stand in at the tracks' ends, not drawn,
// and the chassis box covers only the length the tracks do (an arm reaching past them has no box). Model space after
// the turn: +Z forward. 0 = a guess: back/front the body's back and 45% of its length; gauge 85% of its width
// (between the tracks' middles); radius 0.3 m; turn as splitVehicleModel's (a body longer along X faces its +X end).
struct VehicleTracks {
    float back = 0.0f, front = 0.0f; // m along +Z where the tracks start and end
    float gauge = 0.0f;              // m between the left and right tracks' middles
    float radius = 0.0f;             // m: the stand-in wheels' radius (the tracks' end rollers)
    float turn = 0.0f;               // degrees about Y so it faces +Z (90: +X to +Z, -90: -X to +Z); 0 = a guess
    // The stand-in wheels feel the ground with rays (VehicleDesc::wheelRays: a kerb is stepped onto, as a track's
    // sloped front climbs it); false: cylinders, as a tyre's (vehicle.spawn tracks.rays = false)
    bool rays = true;
};
// splitVehicleModel for a tracked machine; false with `why` when it cannot be taken apart.
bool splitTrackedModel(const ModelData& model, const VehicleTracks& tracks, VehicleModelParts& out, std::string* why = nullptr);

// Takes a model apart. False with `why` when it has no two, four or six wheel parts to find (six: a three-axle truck,
// front axle steering, middle and rear driven).
bool splitVehicleModel(const ModelData& model, VehicleModelParts& out, std::string* why = nullptr);

// What vehicle.spawn may change about a vehicle made from a model; 0 keeps the bike's or car's own value.
struct VehicleModelOptions {
    float mass = 0.0f;   // kg (bike 240, car 1300)
    float torque = 0.0f; // Nm (bike 150, car 450)
    float rpm = 0.0f;    // the engine's top (bike 10000, car 6500)
    float steer = 0.0f;  // degrees of front lock (bike 30, car 35)
    float grip = 0.0f;   // x the tyres' grip (1)
    float lean = 0.0f;   // a bike's, degrees (45)
    float shift = 0.0f;  // s a gear change takes, the drive cut meanwhile (0.3; CB 15 Dec: lower, no lurch at each shift)
    float arcadeGrip = 0.0f; // above 0 (1/s): an arcade car, no slide, no spin (VehicleDesc::arcadeGrip; CB 16 Dec)
    float gear = 0.0f;   // above 0: one forward gear of this ratio, never a shift (an arcade car's even pull; CB 15 Dec 23:36)
    // An open load bed at the back (a pickup's), so what is loaded lies in it and rides along: `bed` m long from the
    // rear (0 = the chassis is one closed box), its floor's top `bedFloor` m up in the model's space (0: just over the
    // wheels' middles), its sides and tailgate `bedWall` m high over the floor (0.45). A car only.
    float bed = 0.0f;
    float bedFloor = 0.0f;
    float bedWall = 0.0f;
    float bedWidth = 0.0f; // m across, inside its sides (0: the chassis's width; a trailer's deck between its mudguards)
    // A trailer: nothing drives or steers its wheels (khy::VehicleDesc::towed). A one-axle model always is one; this
    // makes a four-wheeled model one too. Its bed (when `bed` is given) runs from the back for `bed` m and in front of
    // it is only a low drawbar, no cab.
    bool trailer = false;
};

// Where a rider sits and holds on, as interactions.json shapes in the vehicle's model space (so the editor moves them
// with its gizmos): "seat" (sit), "hand_l" and "hand_r" (grab) and "foot_l" and "foot_r" (use). These are first
// guesses from the parts' sizes; the vehicle's own shapes in interactions.json win.
// Also "hitch" (use): where it hitches, the drawbar's tip for a trailer (`trailer`, or one axle), else the tow ball.
std::vector<interact::Shape> vehicleRiderShapes(const VehicleModelParts& parts, bool trailer = false);

// The physics for a model taken apart: its wheels where the art has them, a chassis box above the wheels' middles.
VehicleDesc describeVehicle(const VehicleModelParts& parts, const VehicleModelOptions& options = {});

// A tipper's tray (vehicle.spawn tray, G305 KD tipper): its bed's floor and walls turned up about a hinge across the
// bed's back edge, so what lies in it slides out backwards. Body space; it turns about +x, its front rising.
struct VehicleTray {
    std::vector<int> boxes; // the VehicleDesc boxes that turn with it: the bed's floor and its walls
    int gate = -1;          // its rearmost wall (the tailgate): left out while the tray is up, so the load slides out
    glm::vec3 hinge{0.0f};  // on the bed's back edge, at the turning floor's underside
};
// The tray of a vehicle described with a bed (describeVehicle, options.bed > 0): the bed's floor (the box before its first
// wall) and its walls. A truck's bed floor is a block down to the chassis: it is split into the block under it, which
// stays, and a floor `floorThick` m thick on top that turns. False (d unchanged) when it has no bed.
bool makeVehicleTray(VehicleDesc& d, VehicleTray& out, float floorThick = 0.08f);
// The turn of the tray `degrees` up, in body space: a body space point on the tray goes to turn * point.
glm::mat4 vehicleTrayTurn(const VehicleTray& tray, float degrees);
// `boxes` (as made) with the tray `degrees` up; its tailgate left out from 1 degree up.
std::vector<VehicleDesc::Box> tiltedVehicleBoxes(const std::vector<VehicleDesc::Box>& boxes, const VehicleTray& tray, float degrees);

// A vehicle's glass (G670): the materials whose name says glass or window, any case ("Glass", "Window" (a
// model_cuts.json cut), "PolygonCity_Glass_01"). vehicle.spawn draws them see-through at kVehicleGlassAlpha unless
// the game's alpha = {...} names them or glass = false; glass = <number> sets that alpha instead.
std::vector<int> vehicleGlassMaterials(const std::vector<ModelMaterial>& materials);
inline constexpr float kVehicleGlassAlpha = 0.35f;

} // namespace khy
