# khy/Paint.h

Paint (G448): a model copy's own three colours and a decal, for vehicles and anything else a player or a game customises (a company's trucks in its colours, a team's cars). No new pass and no new shader: a model's paintable parts are materials with slot names, and painting sets those materials' colours for that copy (ModelModule::setMaterialColor, one push-constant colour per draw) and the decal material's picture (ModelModule::setMaterialTexture). Slot names, case does not matter, and a ".<anything>" after one keeps several parts in one slot ("Paint.doors"):

- `struct Paint`: One copy's paint. A colour that is not set draws the material's own; an empty decal the material's own picture.
- `bool empty() const`: nothing set: the model draws as its materials are
- `enum class PaintSlot`: The paint slots: None (a material that takes no paint), Main, Secondary, Tertiary (colours), Decal (a picture).
- `PaintSlot paintSlotOf(std::string_view materialName)`: The paint slot a material's name puts it in ("Paint2.doors" -> Secondary; "Body" -> None).
- `std::optional<glm::vec3> paintColour(const Paint& paint, PaintSlot slot)`: The colour a paint gives a slot (nullopt: none, or the Decal slot).
- `nlohmann::json paintToJson(const Paint& paint)`: Paint as JSON: {"main": [r, g, b], "secondary": ..., "tertiary": ..., "decal": "file"}; unset parts left out.
- `bool paintFromJson(const nlohmann::json& j, Paint& out, std::string* error = nullptr)`: False with `error` when the JSON is not that shape (a colour not 3 numbers 0..1, a decal not text).
