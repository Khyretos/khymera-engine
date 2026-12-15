#pragma once

#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

// G669 (Kees 13 Dec: "I can see physically the character being outside of the car ... the feet are below"): does a
// seated rider stay inside the vehicle's shell? Every point of the posed body is tested from the joint that carries it:
// a skinned vertex from its strongest bone's joint, a joint from its parent's (and when that joint is itself through a
// surface, from the nearest one up the chain that is not: a sole under the floor from the knee). When the straight line from there
// to the point crosses a surface of the vehicle's body, the point is through that surface (a foot through the floor, a
// knee through the dashboard, a head through the roof); how far past the surface it is, is its depth. Wheels are not in
// the body (khy::VehicleModelParts::body), so a leg beside a wheel does not count.
// The same check for a rider on any vehicle, in the game (player.rideFit) and in a check without one (tests, BUILD's
// per-vehicle sheets).

// One part of the body (by its bones' names): "head", "body", "arms", "hands", "legs" or "feet".
struct RiderFitPart {
    std::string part;
    int pointsOut = 0;              // points through a surface by more than the margin
    float depth = 0.0f;             // m, the deepest of them past the surface
    glm::vec3 at{0.0f};             // that point, world
    std::string bone;               // the bone that carries it
};

// What checkRiderFit found: the parts through the shell (none: the rider fits).
struct RiderFit {
    std::vector<RiderFitPart> parts; // only parts with points out, deepest first
    int pointsChecked = 0;
    // Points through a surface but inside the body's solid (another surface further along the same line): not seen,
    // not in `parts` (KHY_RIDER_FIT_HIDDEN=1 counts them as out, the measure before G670).
    int pointsHidden = 0;
    float worst = 0.0f;              // m, the deepest of all (0: it fits)
    // True when no part is through the shell.
    bool fits() const { return parts.empty(); }
};

// The part of the body a bone belongs to, from its name (UAL / Synty / Mixamo names): head, hands, arms, feet, legs,
// else body.
std::string riderFitPartOf(const std::string& boneName);

// `vehicleBody`: the vehicle's drawn body (static meshes, model space) at `vehicleWorld`. `rider` posed with
// `riderBones` (model space, ModelModule::boneWorld order) at `riderWorld`. Points less than `margin` m past a surface
// are left alone (a sole on the floor, a hand on the wheel). `vertexStep`: every n-th vertex of skinned meshes (1 = all).
RiderFit checkRiderFit(const ModelData& vehicleBody, const glm::mat4& vehicleWorld, const ModelData& rider,
                       const glm::mat4& riderWorld, const std::vector<glm::mat4>& riderBones, float margin = 0.02f,
                       int vertexStep = 4);

} // namespace khy
