#pragma once
// Credit: see khy/EditorShell.h.

#include "khy/Parts.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// The inspector's properties (phase 2, docs/EDITOR.md "The inspector"):
// every value of the selected thing as one Prop, with what it means, its
// unit and range, how to read it and how to change it. The inspector draws
// them in sections (Godot's look), with undo, a reset arrow back to the
// default and a tooltip on each; text dumps and tests read them too. Plain
// logic, no ImGui.
namespace khy::editor {

using PropValue = std::variant<bool, int, float, glm::vec3, std::string>;

// The kind of a property: a check box, a number, text, a colour and so on.
enum class PropKind : uint8_t {
    Bool,      // a check box
    Int,       // a whole number
    Float,     // a number (unit after it)
    Angle,     // degrees
    Vec3,      // three numbers (a position, a size)
    Direction, // three numbers, normalised when set
    Colour,    // linear RGB, 0..1
    ColourHdr, // linear RGB, may go past 1 (lights)
    Choice,    // one of `choices` (an int)
    Text,      // words (typed; with choices a list to pick from, with drop a file dragged onto it)
};

// One property of the inspector: its section, name, kind and value.
struct Prop {
    std::string section; // "Transform", "Light", "Shadows": props group under it
    std::string name;    // "Intensity"
    std::string tip;     // what it is and what changing it does, in a sentence or two
    PropKind kind = PropKind::Float;
    std::string unit;    // "m", "kg", "m/s" ("" for none; Angle adds "deg")
    float min = 0.0f, max = 0.0f; // the range a drag keeps to (min == max: none)
    float speed = 0.01f;           // how much a pixel of dragging changes it
    std::vector<std::string> choices; // Choice: what it is one of; Text: suggestions in a list beside it
    std::string drop;                 // Text: a drag payload it takes ("KHY_TEXTURE": a file from Assets > Textures)
    // Reads the value.
    std::function<PropValue()> get;
    std::function<void(const PropValue&)> set; // empty: read only
    std::string readOnly; // why it can't be changed here (read-only props show it in their tooltip)
    std::optional<PropValue> reset; // the value the reset arrow puts back (none: no arrow)
    std::string kept;     // where a change goes: "Saved with the mood", "Live only: not saved"

    // True when it can be changed.
    bool editable() const { return static_cast<bool>(set); }
};

// Equal within `epsilon` for numbers (and per component), exactly otherwise;
// different kinds are never equal.
bool sameValue(const PropValue& a, const PropValue& b, float epsilon = 1e-4f);
// As the inspector writes it: "2.40 m", "1.00, 0.50, 0.25", "on", the choice's name.
std::string formatValue(const Prop& prop, const PropValue& value);
// The value kept to the prop's range (min..max when set; a Direction
// normalised; a Choice inside its list; Colour 0..1, ColourHdr 0 or more).
PropValue clampValue(const Prop& prop, PropValue value);
// The sections in the order they first appear, each with its props' indices.
std::vector<std::pair<std::string, std::vector<size_t>>> sections(const std::vector<Prop>& props);
// Sets a prop through its setter after clampValue; false when it is read only.
bool apply(const Prop& prop, const PropValue& value);

// A part field's value as the inspector holds it (task 99): numbers as float, Int as int, an Enum word as its number in
// `field.options`.
PropValue propValue(const parts::FieldDesc& field, const parts::Value& value);
// The inspector's value as a part value for `field` (an Enum's number as its word); not yet fitted to the field.
parts::Value partValue(const parts::FieldDesc& field, const PropValue& value);
// A property made from a field's description (task 99, docs/PARTS.md): its name (the label), tip, kind, unit, range,
// drag step and reset arrow (the field's default; none for a place) all come from the field; `section` is used when the
// field names no group. A Float in "deg" is an Angle, a Vec3 in "dir" a Direction, a Colour past 1 a ColourHdr.
// `get` and `set` reach the real value (set empty: read only).
Prop fieldProp(const parts::FieldDesc& field, const std::string& section, std::function<PropValue()> get,
               std::function<void(const PropValue&)> set, const std::string& kept);

} // namespace khy::editor
