#include "khy/EffectFields.h"

#include "khy/ParticleLibrary.h"

#include <algorithm>
#include <cstdio>

namespace khy::editor {

using json = nlohmann::json;
using T = EffectFieldType;

namespace {

// Same order as the panel. fallback is what parseLayer uses when the key is missing.
const EffectField kFields[] = {
    { "kind", T::Choice, "What", "Kind", "What a particle is: smoke (soft, lit), spark (a bright streak), glow (soft light, added), flake (a small solid card), ring (an expanding band).", 0, 0, 0, 0, "smoke,spark,glow,flake,ring" },
    { "shape", T::Choice, "What", "Shape", "A flake's outline: square, disc, shard or star.", 0, 0, 0, 0, "square,disc,shard,star" },
    { "gpu", T::Bool, "What", "On the GPU", "The GPU moves these: cheap in the hundreds of thousands, but no curves, onDeath, ribbons or flames, and never sorted. Best for rain, snow, sparks, confetti.", 0, 0, 0, 0, nullptr },

    { "count", T::Number, "Emit", "Count", "A burst of this many particles, all at once. Give a count or a rate.", 0, 2000, 1, 0, nullptr },
    { "rate", T::Number, "Emit", "Rate", "A stream of this many particles a second. Give a count or a rate.", 0, 2000, 0.5f, 0, nullptr },
    { "duration", T::Number, "Emit", "Duration", "How long a stream runs when the effect is played once (seconds; 0 is a second).", 0, 60, 0.1f, 0, nullptr },
    { "delay", T::Number, "Emit", "Delay", "Seconds after the effect starts before this layer begins.", 0, 30, 0.05f, 0, nullptr },
    { "jitter", T::Number, "Emit", "Jitter", "Born up to this far from the spot (metres).", 0, 10, 0.01f, 0, nullptr },
    { "box", T::Vec3, "Emit", "Box", "Or born anywhere in this box around the spot (half sizes, metres): rain, snow.", 0, 100, 0.1f, 0, nullptr },
    { "offset", T::Vec3, "Emit", "Offset", "Born this far from the spot (metres, world axes; y is up): a lightning column over the ground.", -100, 100, 0.1f, 0, nullptr },

    { "speed", T::Range, "Motion", "Speed", "Start speed, m/s: a minimum and a maximum.", 0, 100, 0.05f, 1, nullptr },
    { "spread", T::Number, "Motion", "Spread", "Degrees around the surface normal the particles fly (180: every way).", 0, 180, 1, 30, nullptr },
    { "up", T::Bool, "Motion", "Spray up", "Spray around world up instead of the surface normal.", 0, 0, 0, 0, nullptr },
    { "inherit", T::Number, "Motion", "Inherit", "Times the speed of what the effect came from (a moving car's sparks).", 0, 2, 0.05f, 0, nullptr },
    { "waver", T::Number, "Motion", "Waver", "0 to 1: how far (m) a flame's tip wavers side to side, slowly, even standing still. 0: it stands still.", 0, 1, 0.01f, 0, nullptr },
    { "sway", T::Number, "Motion", "Sway", "0 to 10: m/s of lean for each metre the effect is moved (with Follow): a flame on a carried torch bends back from the way it goes.", 0, 10, 0.05f, 0, nullptr },
    { "follow", T::Number, "Motion", "Follow", "0 to 1: how much of each move() of a started effect its particles take with them (1: they ride along, a flame on a carried torch).", 0, 1, 0.05f, 0, nullptr },
    { "drag", T::Number, "Motion", "Drag", "Air drag, 1/s: how fast the speed dies away.", 0, 20, 0.05f, 1, nullptr },
    { "rise", T::Number, "Motion", "Rise", "Upward push, m/s squared (hot smoke); sparks fall with gravity instead.", -20, 20, 0.05f, 0, nullptr },
    { "life", T::Range, "Motion", "Life", "How long a particle lives, seconds: a minimum and a maximum.", 0.01f, 30, 0.05f, 1, nullptr },

    { "colors", T::ColourList, "Look", "Colours", "One colour picked per particle, linear light: smoke 0 to 1, sparks and glows above 1 to bloom.", 0, 20, 0.01f, 0, nullptr },
    { "colorEnd", T::Colour, "Look", "End colour", "The colour at the end of its life. Unset: it keeps its colour.", 0, 20, 0.01f, 0, nullptr },
    { "brightness", T::Number, "Look", "Brightness spread", "Plus or minus random brightness, 0 to 1.", 0, 1, 0.01f, 0, nullptr },
    { "radius", T::Range, "Look", "Radius", "Size at birth, metres: a minimum and a maximum.", 0.001f, 20, 0.005f, 0.15f, nullptr },
    { "growth", T::Number, "Look", "Growth", "Metres a second the radius grows (negative: shrinks).", -5, 5, 0.01f, 0, nullptr },
    { "opacity", T::Number, "Look", "Opacity", "At birth, fading to 0 over its life.", 0, 1, 0.01f, 1, nullptr },
    { "spin", T::Range, "Look", "Spin", "Turning speed, radians a second.", -20, 20, 0.1f, 0, nullptr },
    { "flip", T::Range, "Look", "Flip", "A flake's tumble, radians a second.", -30, 30, 0.1f, 0, nullptr },
    { "flutter", T::Number, "Look", "Flutter", "A flake's sway.", 0, 5, 0.05f, 0, nullptr },
    { "stretch", T::Number, "Look", "Stretch", "A spark's streak, in seconds of travel.", 0, 1, 0.005f, 0.03f, nullptr },
    { "thickness", T::Number, "Look", "Thickness", "A ring's band, as a fraction of its radius.", 0, 1, 0.01f, 0.15f, nullptr },
    { "flat", T::Bool, "Look", "Lies flat", "A ring lies flat on the ground instead of facing the camera.", 0, 0, 0, 0, nullptr },
    { "model", T::AssetName, "Look", "Model", "Each flake drawn as this model from the game's packs (a leaf, a shard, a pack's FX mesh), tumbling as a flake does. A build without the art draws the flake. CPU flake layers only.", 0, 0, 0, 0, nullptr },
    { "texture", T::AssetName, "Look", "Picture", "Each smoke puff or flake drawn as this picture from the game's packs on a card facing the camera (with a model: the model's texture swapped). A build without the art draws the kind's own look. CPU layers only.", 0, 0, 0, 0, nullptr },
    { "flame", T::Number, "Look", "Flame", "A glow drawn as a tongue of flame this many times as tall as wide (1 to 8; 0: a round glow). CPU glow layers only.", 0, 8, 0.1f, 0, nullptr },

    { "sizeOverLife", T::Curve, "Over life", "Size over life", "Times the size, evenly spaced from birth to death (1 to 16 numbers). CPU layers only.", 0, 10, 0.01f, 1, nullptr },
    { "opacityOverLife", T::Curve, "Over life", "Opacity over life", "Times the opacity over its life (1 to 16 numbers). CPU layers only.", 0, 1, 0.01f, 1, nullptr },
    { "colorOverLife", T::ColourCurve, "Over life", "Colour over life", "The colour over its life, replacing the colour (1 to 16 colours). CPU layers only.", 0, 20, 0.01f, 0, nullptr },

    { "vortex", T::Number, "Forces", "Vortex", "A swirl round the spot, m/s.", -20, 20, 0.1f, 0, nullptr },
    { "attract", T::Number, "Forces", "Attract", "A pull to the spot, m/s squared (negative pushes away).", -50, 50, 0.1f, 0, nullptr },
    { "turbulence", T::Number, "Forces", "Turbulence", "Swirling air, m/s.", 0, 20, 0.05f, 0, nullptr },
    { "turbulenceSize", T::Number, "Forces", "Eddy size", "The size of the air's eddies, metres (above 0).", 0.05f, 50, 0.05f, 2, nullptr },
    { "collide", T::Bool, "Forces", "Bounce off the world", "Particles bounce off what the game set as a collider.", 0, 0, 0, 0, nullptr },

    { "trail", T::Number, "Trails", "Trail", "Seconds of its path drawn behind each particle (0 to 10).", 0, 10, 0.05f, 0, nullptr },
    { "trailWidth", T::Number, "Trails", "Trail width", "Times the particle's radius (above 0).", 0.05f, 10, 0.05f, 1, nullptr },
    { "ribbon", T::Bool, "Trails", "Ribbon", "Joins a stream's particles into one strip (a stream, not a burst; CPU only).", 0, 0, 0, 0, nullptr },

    { "onDeath", T::EffectName, "Advanced", "On death", "The effect played where each particle dies (CPU layers only).", 0, 0, 0, 0, nullptr },
};

const char* const kGroups[] = { "What", "Emit", "Motion", "Look", "Over life", "Forces", "Trails", "Advanced" };

} // namespace

std::span<const EffectField> effectFields() { return kFields; }
std::span<const char* const> effectFieldGroups() { return kGroups; }

const EffectField* effectField(std::string_view key) {
    for (const EffectField& f : kFields)
        if (key == f.key) return &f;
    return nullptr;
}

json newLayer(const std::string& kind, bool stream) {
    json l = { { "kind", kind } };
    if (stream) {
        l["rate"] = 10;
        l["duration"] = 1.5;
    } else {
        l["count"] = 20;
    }
    const bool spark = kind == "spark";
    const bool glow = kind == "glow";
    l["speed"] = spark ? json::array({ 2, 6 }) : json::array({ 0.5, 1.5 });
    l["spread"] = 30;
    l["colors"] = spark ? json::array({ json::array({ 5, 1.6, 0.3 }) }) : glow ? json::array({ json::array({ 0.8, 0.4, 0.1 }) }) : json::array({ json::array({ 0.6, 0.6, 0.6 }) });
    l["radius"] = spark ? json::array({ 0.01, 0.02 }) : json::array({ 0.1, 0.2 });
    l["life"] = json::array({ 0.6, 1.2 });
    return l;
}

std::string checkLayer(const json& layer) {
    std::string error;
    if (ParticleLibrary::validate(json{ { "x", { { "layers", json::array({ layer }) } } } }, &error)) return std::string();
    // "effect 'x': a layer needs ..." -> the part after the name
    const size_t at = error.find("': ");
    return at == std::string::npos ? error : error.substr(at + 3);
}

std::string setLayerField(json& layer, const std::string& key, const json& value) {
    if (!effectField(key)) return "there is no layer setting '" + key + "'";
    json next = layer;
    next[key] = value;
    if (std::string error = checkLayer(next); !error.empty()) return error;
    layer = std::move(next);
    return std::string();
}

std::string clearLayerField(json& layer, const std::string& key) {
    if (!layer.contains(key)) return std::string();
    json next = layer;
    next.erase(key);
    if (std::string error = checkLayer(next); !error.empty()) return error;
    layer = std::move(next);
    return std::string();
}

json layerFieldValue(const json& layer, const EffectField& f) {
    if (layer.contains(f.key)) return layer[f.key];
    switch (f.type) {
    case T::Number: return f.fallback;
    case T::Range: return json::array({ f.fallback, f.fallback });
    case T::Bool: return false;
    case T::Vec3: return json::array({ 0, 0, 0 });
    case T::Colour: return json::array({ 0, 0, 0 });
    case T::ColourList: return json::array({ json::array({ 0.8, 0.8, 0.8 }) });
    case T::Curve: return json::array({ f.fallback });
    case T::ColourCurve: return json::array({ json::array({ 1, 1, 1 }) });
    case T::EffectName: return std::string();
    case T::AssetName: return std::string();
    case T::Choice: return std::string(f.key) == "kind" ? "smoke" : "square";
    }
    return json();
}

std::string layerSummary(const json& layer) {
    const std::string kind = layer.value("kind", std::string("smoke"));
    char buf[96];
    if (layer.contains("rate") && layer["rate"].is_number() && layer["rate"].get<double>() > 0) {
        std::snprintf(buf, sizeof buf, "%s, a stream of %g a second", kind.c_str(), layer["rate"].get<double>());
    } else if (layer.contains("count") && layer["count"].is_number()) {
        std::snprintf(buf, sizeof buf, "%s, a burst of %g", kind.c_str(), layer["count"].get<double>());
    } else {
        std::snprintf(buf, sizeof buf, "%s", kind.c_str());
    }
    return buf;
}

} // namespace khy::editor
