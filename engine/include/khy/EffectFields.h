#pragma once
// EffectFields: what the particle effect editor knows about one layer of an effect (task 158-37). A layer is a JSON object
// (ParticleLibrary's data format, docs/PARTICLE_EFFECTS.md); this lists every key it takes with its kind of value, range,
// group and a plain-words tip, and edits a layer one key at a time with the library's own validation, so the panel draws one
// widget per field and never writes a layer the engine would refuse. No ImGui here, tested by itself (tests/test_effect_fields.cpp).
#include <nlohmann/json.hpp>

#include <span>
#include <string>
#include <string_view>

namespace khy::editor {

// What kind of value an effect setting holds (how the Effects panel edits it).
enum class EffectFieldType {
    Number,      // one number
    Range,       // [min, max] (a single number is read as both)
    Bool,
    Vec3,        // [x, y, z]
    Colour,      // [r, g, b], linear light (sparks and glows go above 1)
    ColourList,  // a list of [r, g, b], one picked per particle
    Curve,       // 1 to 16 numbers spread over the particle's life
    ColourCurve, // 1 to 16 [r, g, b] spread over its life
    EffectName,  // the name of another effect
    AssetName,   // the name of a model or picture in the game's asset packs ("" or missing: none)
    Choice,      // one of `choices` (a word)
};

// One setting of a particle effect layer, as the Effects panel shows it.
struct EffectField {
    const char* key;
    EffectFieldType type;
    const char* group;  // "What", "Emit", "Motion", "Look", "Over life", "Forces", "Trails", "Advanced"
    const char* label;
    const char* tip;
    float min, max, step; // number fields: the slider's range and step
    float fallback;       // what the engine uses when the key is missing (numbers)
    const char* choices;  // Choice: "smoke,spark,glow,flake,ring"
};

// Every key a layer takes, grouped, in the order the panel shows them.
std::span<const EffectField> effectFields();
const EffectField* effectField(std::string_view key); // nullptr for a key no layer takes
// The groups in order.
std::span<const char* const> effectFieldGroups();

// A layer that validates: a burst (count) or stream (rate) of this kind ("smoke", "spark", "glow", "flake" or "ring").
nlohmann::json newLayer(const std::string& kind, bool stream);
// "" when `layer` is a valid layer, else the engine's reason ("a layer needs a count (a burst) or a rate (a stream)").
std::string checkLayer(const nlohmann::json& layer);
// Sets one key of a layer; "" when done, else the reason (the layer is unchanged). A value equal to the key's fallback is stored
// anyway: what the editor shows is what the file says.
std::string setLayerField(nlohmann::json& layer, const std::string& key, const nlohmann::json& value);
// Takes a key out (the engine's fallback applies again); "" when done, else the reason (a layer must keep its count or rate).
std::string clearLayerField(nlohmann::json& layer, const std::string& key);
// The value a field shows: the layer's own, else the fallback as JSON.
nlohmann::json layerFieldValue(const nlohmann::json& layer, const EffectField& field);
// Words for a layer in a list: "smoke, a stream of 6 a second" / "spark, a burst of 24".
std::string layerSummary(const nlohmann::json& layer);

} // namespace khy::editor
