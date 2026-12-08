#pragma once

#include "khy/DistanceMap.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace khy {

// How well a carried thing sits on the body in one pose: how deep the arms cut into it, on how many spots it rests,
// and whether those spots are under its weight. Kees 2026-12-01: "you try the three main poses and compare which
// sits better for each thing you pick up ... try to make the item clip the least ... the plank rests flush on both
// [palms and forearms] and make 4 contact points". A game tries each grip and keeps the one with the lowest score.
//
// The thing is its distance map (khy/DistanceMap.h, baked once per model); the body is a list of parts, each the
// points of one bone's shape. Every point of every part is looked up in the thing's map: inside by more than the
// tolerance is a clip; within a thin band of the surface, on a part that may carry, where the thing's surface
// faces down, is a spot it rests on. No physics world is needed and nothing is moved.
struct CarryPart {
    std::string name;
    std::vector<glm::vec3> points;  // the part's surface points in its own space (capsulePoints for a limb)
    glm::mat4 place{1.0f};          // the part in the world, in this pose
    bool mayCarry = false;          // a palm, a forearm, a shoulder, the top of the head: the thing may rest on it
};

// What counts as a clip or a touch, and what the score weighs.
struct CarryFitOptions {
    float tolerance = 0.005f;       // m: deeper inside the thing than this is a clip
    float band = 0.008f;            // m: nearer its surface than this (and not clipping) is touching
    float apart = 0.05f;            // m: resting points closer together than this are one spot
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    // The thing's centre of weight in its own space; left at the default it is the middle of its map's box.
    glm::vec3 centre{0.0f};
    bool centreGiven = false;
    // What the score counts, for a game to tune: per mm of the deepest clip, per clipped part, per carrying part
    // missing below `carriersWanted` (Kees: both palms and both forearms, "4 contact points"), per cm of overhang.
    float perClipMm = 1.0f, perClippedPart = 5.0f, perMissingCarrier = 10.0f, perOverhangCm = 2.0f;
    uint32_t carriersWanted = 4;
    float overhangCounted = 0.25f;  // m: overhang beyond this adds nothing more to the score (it is as bad as it gets)
};

// The result of one grip: clip depth, rest spots, overhang and the score that sums them.
struct CarryFit {
    // m: how far the worst part must move to be out of the thing. With pieces (CarryHull) this is exact for thin
    // things too; with a map it is the depth of the deepest point, at most half the thing's thickness there.
    float deepest = 0.0f;
    uint32_t clippedParts = 0;      // parts with a point deeper than the tolerance
    std::string worstPart;          // the part that goes deepest ("" when none is inside)
    float clipSum = 0.0f;           // m: depth past the tolerance summed over all clipping points (how much, roughly)
    // One spot the thing rests on.
    struct Rest {
        glm::vec3 at{0.0f};         // world
        uint32_t part = 0;          // index into the parts
    };
    std::vector<Rest> rests;        // the spots it rests on, at least `apart` from each other
    uint32_t restParts = 0;         // how many different parts carry it
    // How far (m, level) the thing's centre of weight lies outside the spots it rests on: 0 when it is over them
    // (between two spots, or inside three or more). With no spot at all: the size of the thing's map box.
    float overhang = 0.0f;
    // Lower is better; with the options as they come: 1 a millimetre of the deepest clip, 5 a clipped part, 10 a
    // carrying part missing below four, 2 a centimetre of overhang. A plank flush on both forearms and palms: 0.
    float score = 0.0f;
};

// Scores one pose of a thing given as a distance map against the body parts.
CarryFit carryFit(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options = {});

// The same for a thing made of bulging pieces (a plank, a crate, a breakable's chunks): exact at any size, where a
// map of a 2 m plank has cells of 3 cm. Each piece is its flat faces; carryHull makes one from a closed mesh that
// bulges everywhere, carryBox from a box.
struct CarryHull {
    std::vector<glm::vec4> faces;   // (normal, d): a point p is inside when dot(normal, p) + d <= 0 for every face
    glm::vec3 lo{0.0f}, hi{0.0f};   // its box
};
// Builds a piece from a closed bulging mesh; carryBox from a box; carryFit scores pieces like the map version.
CarryHull carryHull(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices);
// A carry hull from a box: half size and centre, in the item's own space.
CarryHull carryBox(const glm::vec3& halfSize, const glm::vec3& centre = glm::vec3(0.0f));
CarryFit carryFit(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options = {});

// A body part as the capsule the player's body already has for it: from a to b in the world, radius r.
struct CarryCapsule {
    glm::vec3 a{0.0f}, b{0.0f};
    float r = 0.04f;
    bool mayCarry = false;
    std::string name;
};
// Turns body capsules into parts with surface points about `spacing` apart.
std::vector<CarryPart> carryParts(std::span<const CarryCapsule> capsules, float spacing = 0.015f);
// One grip of one thing: call it for each grip and keep the lowest score.
CarryFit fitGrip(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options = {});
CarryFit fitGrip(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options = {});

// Points on a capsule along its own y axis (a limb's shape), about `spacing` apart, for CarryPart::points.
std::vector<glm::vec3> capsulePoints(float radius, float halfHeight, float spacing = 0.02f);
// Points on a box (a palm), about `spacing` apart.
std::vector<glm::vec3> boxPoints(const glm::vec3& halfSize, float spacing = 0.02f);

} // namespace khy
