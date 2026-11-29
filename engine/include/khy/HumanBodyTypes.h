#pragma once

#include "khy/BodyMeasure.h"
#include "khy/Human.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace khy {

// The body types of the character creator (docs/HUMANS.md "Body type"):
// the build sliders each one sets (decr|incr sliders run -1..1, the rest
// 0..1). Every build slider a body type leaves out goes back to its
// default. MakeHuman's own body-shape targets (bodyshapes-elvs-*) carry
// most of a silhouette; the measurements and muscles sharpen it. A
// woman's body type is then fitted to the proportion targets of
// bodyTargets(), measured on the finished body (BodyMeasure.h), so the
// sliders cannot add up to hips far wider than the shoulders.
struct BodyType {
    const char* name;
    std::vector<std::pair<const char*, float>> values, female, male; // female/male: added by gender
};

// MakeHuman's proportions slider runs 0 (squat) to 1 (the classical ideal:
// longer legs, a smaller head, a waist); its middle is the average person
// and looks heavy-headed on a screen, so a new body type starts at 0.7.
constexpr float kBodyProportions = 0.7f;

// Average first, then the rest.
const std::vector<BodyType>& bodyTypes();

// The sliders a body type owns (put back to default before one is applied).
bool isBuildSlider(const HumanModifier& m);

// What a woman's body of this type is held to; none for types without
// proportion targets (and for every man for now).
[[nodiscard]] std::optional<BodyTargets> bodyTargets(std::string_view bodyType);

// Sets the build sliders for the body type, cut for the human's gender,
// then fits the proportions when the type has targets. False when the
// name is no body type.
[[nodiscard]] bool applyBodyType(Human& human, std::string_view bodyType);

// Holds an already shaped woman to the type's targets (a random person
// built from a scaled body type). Does nothing for a man or a type with
// no targets.
void fitBodyType(Human& human, std::string_view bodyType);

} // namespace khy
