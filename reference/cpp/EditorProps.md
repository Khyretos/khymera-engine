# khy/EditorProps.h

Credit: see khy/EditorShell.h.

- `enum class PropKind : uint8_t`: The kind of a property: a check box, a number, text, a colour and so on.
- `struct Prop`: One property of the inspector: its section, name, kind and value.
- `std::function<PropValue()> get`: Reads the value.
- `std::function<void(const PropValue&)> set`: empty: read only
- `bool editable() const`: True when it can be changed.
- `bool sameValue(const PropValue& a, const PropValue& b, float epsilon = 1e-4f)`: Equal within `epsilon` for numbers (and per component), exactly otherwise; different kinds are never equal.
- `std::string formatValue(const Prop& prop, const PropValue& value)`: As the inspector writes it: "2.40 m", "1.00, 0.50, 0.25", "on", the choice's name.
- `PropValue clampValue(const Prop& prop, PropValue value)`: The value kept to the prop's range (min..max when set; a Direction normalised; a Choice inside its list; Colour 0..1, ColourHdr 0 or more).
- `std::vector<std::pair<std::string, std::vector<size_t>>> sections(const std::vector<Prop>& props)`: The sections in the order they first appear, each with its props' indices.
- `bool apply(const Prop& prop, const PropValue& value)`: Sets a prop through its setter after clampValue; false when it is read only.
- `PropValue propValue(const parts::FieldDesc& field, const parts::Value& value)`: A part field's value as the inspector holds it (task 99): numbers as float, Int as int, an Enum word as its number in `field.options`.
- `parts::Value partValue(const parts::FieldDesc& field, const PropValue& value)`: The inspector's value as a part value for `field` (an Enum's number as its word); not yet fitted to the field.
- `Prop fieldProp(const parts::FieldDesc& field, const std::string& section, std::function<PropValue()> get, std::function<void(const PropValue&)> set, const std::string& kept)`: A property made from a field's description (task 99, docs/PARTS.md): its name (the label), tip, kind, unit, range, drag step and reset arrow (the field's default; none for a place) all come from the field; `section` is used when the field names no group. A Float in "deg" is an Angle, a Vec3 in "dir" a Direction, a Colour past 1 a ColourHdr. `get` and `set` reach the real value (set empty: read only).
