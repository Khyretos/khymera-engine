#include "kke/HumanBodyTypes.h"

#include <algorithm>

namespace kke {

const std::vector<BodyType>& bodyTypes() {
    static const std::vector<BodyType> list = {
        { "Average", {}, {}, {} },
        // Short and slight, or tall and long-legged: the two ends of height.
        { "Petite",
          { { "macrodetails-height/Height", 0.18f }, { "macrodetails-universal/Weight", 0.3f }, { "macrodetails-universal/Muscle", 0.4f },
            { "macrodetails-proportions/BodyProportions", 0.8f } },
          { { "bodyshapes/bodyshapes-elvs-fem-neat-hourglass", 0.4f } },
          { { "bodyshapes/bodyshapes-elvs-man-lean-column", 0.4f } } },
        { "Model",
          { { "macrodetails-height/Height", 0.64f }, { "macrodetails-universal/Weight", 0.18f }, { "macrodetails-universal/Muscle", 0.4f },
            { "macrodetails-proportions/BodyProportions", 1.0f }, { "measure/measure-waist-circ-decr|incr", -0.3f } },
          { { "bodyshapes/bodyshapes-elvs-fem-lean-column", 0.5f } },
          { { "bodyshapes/bodyshapes-elvs-man-lean-column", 0.4f } } },
        { "Slim",
          { { "macrodetails-universal/Weight", 0.25f }, { "macrodetails-universal/Muscle", 0.45f },
            { "measure/measure-waist-circ-decr|incr", -0.4f } },
          { { "bodyshapes/bodyshapes-elvs-fem-lean-column", 0.7f } },
          { { "bodyshapes/bodyshapes-elvs-man-lean-column", 0.7f } } },
        { "Athletic",
          { { "macrodetails-universal/Weight", 0.4f }, { "macrodetails-universal/Muscle", 0.85f },
            { "stomach/stomach-tone-decr|incr", 0.8f }, { "torso/torso-vshape-decr|incr", 0.45f },
            { "measure/measure-waist-circ-decr|incr", -0.45f }, { "armslegs/r-upperleg-muscle-decr|incr", 0.5f },
            { "armslegs/l-upperleg-muscle-decr|incr", 0.5f }, { "armslegs/r-lowerleg-muscle-decr|incr", 0.5f },
            { "armslegs/l-lowerleg-muscle-decr|incr", 0.5f }, { "buttocks/buttocks-volume-decr|incr", 0.3f } },
          { { "bodyshapes/bodyshapes-elvs-fem-neat-hourglass", 0.6f } },
          { { "bodyshapes/bodyshapes-elvs-man-invert-triangle", 0.6f } } },
        { "Strong",
          { { "macrodetails-universal/Weight", 0.62f }, { "macrodetails-universal/Muscle", 1.0f },
            { "torso/torso-vshape-decr|incr", 0.8f }, { "torso/torso-muscle-pectoral-decr|incr", 0.7f },
            { "torso/torso-muscle-dorsi-decr|incr", 0.7f }, { "armslegs/r-upperarm-muscle-decr|incr", 0.7f },
            { "armslegs/l-upperarm-muscle-decr|incr", 0.7f }, { "armslegs/r-upperarm-shoulder-muscle-decr|incr", 0.7f },
            { "armslegs/l-upperarm-shoulder-muscle-decr|incr", 0.7f }, { "armslegs/r-upperleg-muscle-decr|incr", 0.5f },
            { "armslegs/l-upperleg-muscle-decr|incr", 0.5f }, { "neck/neck-scale-horiz-decr|incr", 0.5f },
            { "measure/measure-shoulder-dist-decr|incr", 0.5f }, { "stomach/stomach-tone-decr|incr", 0.6f } },
          { { "bodyshapes/bodyshapes-elvs-fem-invert-triangle", 0.5f } },
          { { "bodyshapes/bodyshapes-elvs-man-trapezoid", 1.0f } } },
        { "Curvy",
          { { "macrodetails-universal/Weight", 0.6f }, { "macrodetails-universal/Muscle", 0.5f },
            { "measure/measure-waist-circ-decr|incr", -0.5f }, { "measure/measure-hips-circ-decr|incr", 0.45f },
            { "buttocks/buttocks-volume-decr|incr", 0.55f }, { "armslegs/r-upperleg-fat-decr|incr", 0.25f },
            { "armslegs/l-upperleg-fat-decr|incr", 0.25f } },
          { { "bodyshapes/bodyshapes-elvs-fem-full-hourglass", 1.0f }, { "breast/BreastSize", 0.9f },
            { "breast/BreastFirmness", 0.75f }, { "measure/measure-bust-circ-decr|incr", 0.5f } },
          { { "bodyshapes/bodyshapes-elvs-man-triangle", 0.6f } } },
        { "Heavy",
          { { "macrodetails-universal/Weight", 1.0f }, { "macrodetails-universal/Muscle", 0.5f },
            { "stomach/stomach-pregnant-decr|incr", 0.4f }, { "measure/measure-waist-circ-decr|incr", 0.7f },
            { "measure/measure-hips-circ-decr|incr", 0.5f }, { "neck/neck-double-decr|incr", 0.6f },
            { "armslegs/r-upperarm-fat-decr|incr", 0.7f }, { "armslegs/l-upperarm-fat-decr|incr", 0.7f },
            { "armslegs/r-upperleg-fat-decr|incr", 0.7f }, { "armslegs/l-upperleg-fat-decr|incr", 0.7f },
            { "buttocks/buttocks-volume-decr|incr", 0.4f } },
          { { "bodyshapes/bodyshapes-elvs-fem-apple", 0.6f }, { "breast/BreastSize", 0.8f } },
          { { "bodyshapes/bodyshapes-elvs-man-apple", 0.7f } } },
    };
    return list;
}
bool isBuildSlider(const HumanModifier& m) {
    if (m.macro == "Muscle" || m.macro == "Weight" || m.macro == "BreastSize" || m.macro == "BreastFirmness") return true;
    if (m.macro == "Height" || m.macro == "BodyProportions") return true; // a body type is a stature and a build
    for (const char* g : { "bodyshapes", "measure", "torso", "hip", "stomach", "buttocks" })
        if (m.group == g) return true;
    return m.group == "armslegs" && (m.name.find("muscle") != std::string::npos || m.name.find("fat") != std::string::npos);
}

std::optional<BodyTargets> bodyTargets(std::string_view bodyType) {
    // The most: waist:hip, hips over shoulders, hips over bust. Only maxima:
    // a waist is never pushed wider (the PC check showed the packs differ too
    // much for a minimum).
    // Provisional numbers from the plan (section 4): CC-1's measure tool
    // prints what every body type measures today, and these are tuned on
    // those numbers and on screenshots with Kees.
    BodyTargets t;
    if (bodyType == "Model") {
        t.waistToHipMax = 0.74f, t.hipToShoulderMax = 0.95f, t.hipToBustMax = 1.15f;
    } else if (bodyType == "Athletic") {
        t.waistToHipMax = 0.78f, t.hipToShoulderMax = 0.92f, t.hipToBustMax = 1.10f;
    } else if (bodyType == "Curvy") {
        t.waistToHipMax = 0.70f, t.hipToShoulderMax = 1.00f, t.hipToBustMax = 1.05f;
    } else if (bodyType == "Heavy") {
        t.waistToHipMax = 0.90f, t.hipToShoulderMax = 1.10f, t.hipToBustMax = 1.08f;
    } else {
        return std::nullopt;
    }
    return t;
}

void fitBodyType(Human& human, std::string_view bodyType) {
    if (human.get("macrodetails/Gender") >= 0.5f) return;
    if (const auto t = bodyTargets(bodyType)) fitProportions(human, *t);
}

bool applyBodyType(Human& human, std::string_view bodyType) {
    const BodyType* found = nullptr;
    for (const BodyType& b : bodyTypes())
        if (bodyType == b.name) found = &b;
    if (!found) return false;
    for (const HumanModifier& m : human.pack().modifiers())
        if (isBuildSlider(m)) human.set(m.name, m.macro == "BodyProportions" ? kBodyProportions : m.defaultValue);
    const bool female = human.get("macrodetails/Gender") < 0.5f;
    for (const auto* list : { &found->values, female ? &found->female : &found->male })
        for (const auto& [slider, value] : *list) human.set(slider, value);
    fitBodyType(human, bodyType);
    return true;
}

} // namespace kke
