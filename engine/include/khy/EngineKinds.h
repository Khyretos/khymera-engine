#pragma once
// The engine's own objects described as parts (task 99, docs/PARTS.md "The engine's objects"): a light and a placed
// model say their fields ONCE here (name, label, kind, range, unit, tip, default) and the editor's inspector is made from
// that description (editor::fieldProp) instead of a hand-written row per value. The values themselves stay where the
// engine keeps them (Light in Application, a model's transform in ModelModule); lightValue / setLightValue read and
// write a Light by field name.
#include "khy/Parts.h"

#include <string_view>

namespace khy {
struct Light;
}

namespace khy::parts {

// A light (Application::lighting): on, position or travels, colour, strength, range, shadows, shadow reach.
const KindDesc& lightKind();
// A model copy in the scene: position, turn (scripts place them upright) or rotation, scale, tint, shown.
const KindDesc& placedModelKind();

// A light's value of `field` (a name lightKind() describes); an empty string for a name it doesn't.
Value lightValue(const Light& light, std::string_view field);
// Sets a light's `field` to `value` made to fit the field (clamped to its range). False: no such field, or it can't fit.
bool setLightValue(Light& light, std::string_view field, const Value& value);

} // namespace khy::parts
