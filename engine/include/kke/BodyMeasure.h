#pragma once

#include "kke/Human.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// Tape-measure numbers of a Human's body (docs/CHARACTER_CREATOR_PLAN.md,
// section 4): what a body type is checked against, so "curvy" can never
// again mean hips far wider than the shoulders. Everything is read off the
// shaped skin vertices, so the same sliders give the same numbers on every
// machine. Pure CPU, unit-tested in tests/test_body_measure.cpp.
struct BodyMeasure {
    bool valid = false;  // false when the landmarks were not found (no body in the pack)
    float height = 0.0f; // metres, soles to crown
    // Widths are the side-to-side extent of the skin at the level, metres.
    float shoulderWidth = 0.0f; // bideltoid: the widest the arms reach at shoulder level
    float bustWidth = 0.0f, waistWidth = 0.0f, hipWidth = 0.0f;
    // Circumferences: the perimeter of the convex hull of the skin at the
    // level, like a tape, arms left out. Waist is the narrowest level
    // between hips and bust, bust and hips the widest in their bands.
    float bustCirc = 0.0f, waistCirc = 0.0f, hipCirc = 0.0f;
    // Ratios the body types are cut by.
    float waistToHip = 0.0f;      // waistCirc / hipCirc (0.7 is an hourglass, 0.9 a box)
    float hipToShoulder = 0.0f;   // hipWidth / shoulderWidth (above 1 the hips are wider than the shoulders)
    float waistToBust = 0.0f;     // waistCirc / bustCirc
    float hipToBust = 0.0f;       // hipCirc / bustCirc (1.0 is a classic hourglass, 1.2 pear-shaped)
    float legToHeight = 0.0f;     // the hip joint's height over height (0.5 is average, 0.53 long-legged)
    float headsTall = 0.0f;       // height over an estimated head height (eyes at 46% of the head's height)
};

// One line for logs and the measure tool.
std::string describe(const BodyMeasure& m);

// The landmarks the pure measuring needs, in metres, +Y up.
struct BodyLandmarks {
    float hipJointY = 0.0f;  // the hip joints' height
    float shoulderY = 0.0f;  // the upper arm joints' height
    float eyeY = 0.0f;
    float shoulderJointWidth = 0.0f; // the distance between the upper arm joints (fallback shoulder width)
};

// The pure part, no Human needed: skin points, a flag per point for "arm
// or hand" (left out of the torso levels), the landmarks.
BodyMeasure measurePoints(const std::vector<glm::vec3>& skin, const std::vector<uint8_t>& isArm,
                          const BodyLandmarks& landmarks);

// Measures bodies of one pack: finds the skin and the arms once.
class BodyMeasurer {
public:
    explicit BodyMeasurer(const HumanPack& pack);
    // The tape-measure numbers of this human's baked body.
    BodyMeasure measure(const Human& human) const;

private:
    const HumanPack* m_pack;
    std::vector<uint32_t> m_skin;  // pack vertices of the "body" group
    std::vector<uint8_t> m_isArm;  // per skin vertex, same order
};

// Measures once (builds a BodyMeasurer): fine for a tool or a test; use a
// BodyMeasurer when measuring many times.
BodyMeasure measureBody(const Human& human);

// What a body type aims for. A ratio left at its default is not checked.
struct BodyTargets {
    float waistToHipMin = 0.0f, waistToHipMax = 10.0f;
    float hipToShoulderMax = 10.0f;
    float hipToBustMax = 10.0f; // hip circumference over bust circumference
};

// What fitProportions did: the numbers before and after, and how often it measured.
struct BodyFit {
    BodyMeasure before, after;
    int measurements = 0; // how many times the body was measured
    bool met = false;     // every target holds in `after`
};

// Moves the hip, buttock and waist circumference sliders (and nothing
// else) the least that puts the body inside the targets: hips narrower
// until hipToShoulder is under its limit, then the waist in or out until
// waistToHip is inside its band. Bisection over the sliders, so it costs
// about 20 measurements: for choosing a body type, not for a drag. A
// slider already inside the targets is left alone.
BodyFit fitProportions(Human& human, const BodyTargets& targets);

} // namespace kke
