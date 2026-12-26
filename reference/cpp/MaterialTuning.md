# khy/MaterialTuning.h

One object's own physics on top of its material (docs/MATERIALS.md "Per object"): this crate is tougher than wood usually is, that bottle shatters sooner, this sign is a 2 mm hollow sheet. Multipliers, so the material's values stay the default and a tuned object follows any change to the material. Like Unreal's per-component physical material override and Unity's per-collider material, but scaling the material instead of replacing it.

- `struct MaterialTuning`: Per-object scales and choices on a MaterialInfo. 1 (and Auto, 0 thickness) leaves the material as it is.
- `enum class Hollow : uint8_t`: Hollow or solid: Auto keeps the material's (cardboard is a shell, stone is solid).
- `bool isDefault() const`: True when nothing is changed.
- `MaterialInfo apply(const MaterialInfo& base) const`: `base` with these scales and choices (the id stays).
- `MaterialTuning then(const MaterialTuning& more) const`: This one, then `more` on top (an asset's tuning, then one copy's): the scales multiply, its thickness and hollow win where it sets them.
- `nlohmann::json toJson() const`: As data: { toughness, pierce, shatter, bend, thickness, hollow = "auto"|"solid"|"hollow" }, only what differs.
- `static bool fromJson(const nlohmann::json& in, MaterialTuning& out, std::string* error = nullptr)`: Reads what toJson writes; unknown keys or wrong types fail with `error`.
- `static const char* hollowName(Hollow h)`: "auto", "solid", "hollow".
- `static bool hollowFromName(const std::string& name, Hollow& out)`: From hollowName; false for anything else.
