#pragma once
// Car bodies that dent like metal and tyres that flex (task 200, step 1: the cheap version that runs on every device).
// Kees 2026-11-15: "in racing the wheels do not deform like tyres and crashes do not dent like metal", without
// rebuilding every model by hand.
//
// Metal: a Synty car is a low-poly model (a door can be four corners), so pushing its own vertices dents nothing you
// can see. Each dent first cuts the body finer where it lands (a triangle soup whose edges there are at most `maxEdge`
// long; an edge two faces share is cut the same way on both, so a dent never opens a crack between them), then pushes
// it: flat at the bottom and steep at the rim, as sheet metal gives, never more than `maxDepth` from where the panel
// was made. The faces' normals turn with them, so the dent catches the light. Only dented places grow (a car of 3,000
// triangles gains a few hundred a dent), so it stays cheap on a phone.
//
// Tyres: a loaded tyre squashes where it meets the road. `tyreDeflection` is how far, from the wheel's load and air
// (a car tyre: about 200 kN/m at 2.2 bar, so 4 kN squashes it ~2 cm); `flexTyre` flattens the drawn wheel's tread
// there and bulges its sidewalls out, leaving the rim (inside `rim` of the radius) as it is.
//
//   khy::DentedBody body = khy::makeDentedBody(carModel);               // on the first hit
//   khy::dentMetal(body, hitModelSpace, pushDirection, 0.04f, 0.45f, 0.2f, 0.08f);
//   models.setDeformedTopology(car, body.rest); models.setDeformedVertices(car, body.positions, body.normals, true);
//
// The later step (TASKS 200's plan) puts a FEMFX cage under the body so dents come from the crash's forces and doors
// and bumpers come off; this step is the look on every device. docs/VEHICLES.md "Metal that dents, tyres that flex".
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// One mesh part cut finer: every triangle split (on its longest edge, and on any edge a neighbour split) until no edge
// is longer than `maxEdge`, as a triangle soup (three vertices a triangle, no indices); positions, normals, UVs and
// weights are carried along each split. Past `maxTriangles` no new long edge is split (the shared ones still are).
std::vector<ModelVertex> refineToSoup(const ModelMesh& mesh, float maxEdge, size_t maxTriangles);

// A body as a triangle soup that dents (model space, one entry per ModelData::meshes part, three vertices a triangle).
struct DentedBody {
    std::vector<std::vector<ModelVertex>> rest;  // as made, cut finer where it was dented (ModelModule::setDeformedTopology)
    std::vector<std::vector<glm::vec3>> positions; // now, with the dents
    std::vector<std::vector<glm::vec3>> normals;   // now
    std::vector<uint8_t> skinned;                  // per part: 1 = a skinned part, left as it is
    size_t triangles() const;                      // in all parts
    bool empty() const { return rest.empty(); }    // nothing to dent
};
// `body` (a vehicle's body, model space) as a soup to dent, its own triangles (cut finer only where dents land).
DentedBody makeDentedBody(const ModelData& body);
// Cuts the body finer within `reach` of `point` (model space) until no edge there is longer than `maxEdge`, keeping its
// dents (a new corner sits on its edge as dented). No new long edge is cut once the body has `maxTriangles`. Returns
// the triangles it added. Skinned parts are left as they are.
size_t refineNear(DentedBody& body, const glm::vec3& point, float reach, float maxEdge, size_t maxTriangles = 40000);

// How much of a dent's depth a point `distance` from the hit takes: 1 over its flat bottom (the inner 40% of the
// radius), falling steeply to 0 at `radius` (smoothstep), 0 beyond.
float metalDentShape(float distance, float radius);
// Presses a dent `depth` deep into the body at `point` along `direction` (model space, the body's units), over
// `radius`, after cutting it finer there (refineNear, `maxEdge`; 0 = as it is); no point ends up more than `maxDepth`
// from where it was made. Points at one place (the soup's copies of a corner) move together. False when nothing was
// in reach.
bool dentMetal(DentedBody& body, const glm::vec3& point, const glm::vec3& direction, float depth, float radius, float maxDepth,
               float maxEdge = 0.0f, size_t maxTriangles = 40000);

// How a tyre gives under load (docs/VEHICLES.md "Metal that dents, tyres that flex").
struct TyreFlex {
    float stiffness = 200000.0f; // N/m vertical, at `pressure` (a car tyre 150-300 kN/m)
    float pressure = 2.2f;       // bar the stiffness is for; the air carries most of it, so it scales with the pressure
    float carcass = 30000.0f;    // N/m the rubber alone holds up (a flat tyre's sidewalls)
    float most = 0.45f;          // at most this share of the sidewall (radius - rim) squashes
    float rim = 0.68f;           // the rim's radius as a share of the wheel's: inside it nothing flexes
    float bulge = 0.6f;          // how far the sidewalls bulge out sideways, as a share of the squash
    float scale = 1.0f;          // x the drawn squash (1 = as the numbers say)
};
// Metres a tyre of `radius` m squashes under `load` N at `pressureBar` (0 = flat: the carcass alone).
float tyreDeflection(const TyreFlex& flex, float load, float pressureBar, float radius);

// A wheel model's measure (model space, centred on the wheel, axle along X): its tread's radius and half its width.
struct WheelShape {
    float radius = 0.0f;
    float halfWidth = 0.0f;
};
// Measures a wheel model (every part's vertices).
WheelShape measureWheel(const ModelData& wheel);
// The wheel's tread flattened `deflection` (model units) in from its radius on the side `down` points to (model space;
// its part along the axle is ignored), and its sidewalls bulged out along the axle there; the rim stays. Writes every
// part's positions (sized to the parts' vertices). False when there is nothing to flex (no squash, or no way down).
bool flexTyre(const ModelData& wheel, const WheelShape& shape, const TyreFlex& flex, const glm::vec3& down, float deflection,
              std::vector<std::vector<glm::vec3>>& positions);

} // namespace khy
