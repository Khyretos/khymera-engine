# khy/EffectFields.h

EffectFields: what the particle effect editor knows about one layer of an effect (task 158-37). A layer is a JSON object (ParticleLibrary's data format, docs/PARTICLE_EFFECTS.md); this lists every key it takes with its kind of value, range, group and a plain-words tip, and edits a layer one key at a time with the library's own validation, so the panel draws one widget per field and never writes a layer the engine would refuse. No ImGui here, tested by itself (tests/test_effect_fields.cpp).

- `enum class EffectFieldType`: What kind of value an effect setting holds (how the Effects panel edits it).
- `struct EffectField`: One setting of a particle effect layer, as the Effects panel shows it.
- `std::span<const EffectField> effectFields()`: Every key a layer takes, grouped, in the order the panel shows them.
- `const EffectField* effectField(std::string_view key)`: nullptr for a key no layer takes
- `std::span<const char* const> effectFieldGroups()`: The groups in order.
- `nlohmann::json newLayer(const std::string& kind, bool stream)`: A layer that validates: a burst (count) or stream (rate) of this kind ("smoke", "spark", "glow", "flake" or "ring").
- `std::string checkLayer(const nlohmann::json& layer)`: "" when `layer` is a valid layer, else the engine's reason ("a layer needs a count (a burst) or a rate (a stream)").
- `std::string setLayerField(nlohmann::json& layer, const std::string& key, const nlohmann::json& value)`: Sets one key of a layer; "" when done, else the reason (the layer is unchanged). A value equal to the key's fallback is stored anyway: what the editor shows is what the file says.
- `std::string clearLayerField(nlohmann::json& layer, const std::string& key)`: Takes a key out (the engine's fallback applies again); "" when done, else the reason (a layer must keep its count or rate).
- `nlohmann::json layerFieldValue(const nlohmann::json& layer, const EffectField& field)`: The value a field shows: the layer's own, else the fallback as JSON.
- `std::string layerSummary(const nlohmann::json& layer)`: Words for a layer in a list: "smoke, a stream of 6 a second" / "spark, a burst of 24".
