#include "khy/EngineKinds.h"

#include "khy/Application.h"

namespace khy::parts {

namespace {
FieldDesc described(const char* name, const char* label, FieldType type, Value def, const char* tip, double lo = 0.0, double hi = 0.0,
                    const char* unit = "", double step = 0.0, const char* group = "") {
    FieldDesc f;
    f.name = name;
    f.label = label;
    f.type = type;
    f.def = std::move(def);
    f.tip = tip;
    f.min = lo;
    f.max = hi;
    f.unit = unit;
    f.step = step;
    f.group = group;
    return f;
}
} // namespace

const KindDesc& lightKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        KindDesc k;
        k.name = "light";
        k.tip = "A light: the sun and fill light are directional, the rest shine from a place.";
        k.fields = {
            described("on", "On", FT::Bool, true, "Whether the light shines."),
            described("position", "Position", FT::Vec3, glm::vec3(0.0f), "Where the light is, in metres.", 0.0, 0.0, "m", 0.02),
            described("travels", "Travels", FT::Vec3, glm::vec3(0.0f, -1.0f, 0.0f), "Which way the light goes (normalised).", -1.0, 1.0, "dir",
                      0.01),
            described("color", "Colour", FT::Colour, glm::vec3(1.0f), "The light's colour (linear). Above 1 is brighter.", 0.0, 16.0),
            described("intensity", "Strength", FT::Float, 1.0, "How strong the light is.", 0.0, 100.0, "", 0.02),
            described("range", "Range", FT::Float, 0.0, "How far it reaches before fading out to nothing. 0 reaches everywhere.", 0.0, 500.0, "m",
                      0.05),
            described("shadows", "Casts shadows", FT::Bool, false, "Point-light shadows: six extra shadow passes for this light, so off unless needed.",
                      0.0, 0.0, "", 0.0, "Shadows"),
            described("shadowRange", "Shadow reach", FT::Float, 20.0, "How far from the light its shadows are drawn.", 0.5, 200.0, "m", 0.1,
                      "Shadows"),
        };
        return k;
    }();
    return kind;
}

const KindDesc& placedModelKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const char* tint = "A colour this one copy's own colours are multiplied by: white leaves them as they are, and yellow on a blue shape looks "
                           "dark green. To change the colour itself, use Colour under Shape (a shape made with + Add).";
        KindDesc k;
        k.name = "model";
        k.tip = "A copy of a model file standing in the scene.";
        k.fields = {
            described("position", "Position", FT::Vec3, glm::vec3(0.0f), "Where it stands, in metres (y is up).", 0.0, 0.0, "m", 0.02),
            described("turn", "Turn", FT::Float, 0.0, "How far it is turned about the up axis (scripts place models upright).", -360.0, 360.0, "deg",
                      0.5),
            described("rotation", "Rotation", FT::Vec3, glm::vec3(0.0f), "Turned about x, y and z, in degrees.", -360.0, 360.0, "deg", 0.5),
            described("scale", "Scale", FT::Vec3, glm::vec3(1.0f), "How much bigger or smaller than its file it is drawn, per axis.", 0.01, 100.0, "",
                      0.01),
            described("tint", "Tint", FT::Colour, glm::vec3(1.0f), tint, 0.0, 1.0),
            described("visible", "Shown", FT::Bool, true, "Whether it is drawn."),
        };
        return k;
    }();
    return kind;
}

Value lightValue(const Light& light, std::string_view field) {
    if (field == "on") return light.enabled;
    if (field == "position") return light.position;
    if (field == "travels") return light.direction;
    if (field == "color") return light.color;
    if (field == "intensity") return double(light.intensity);
    if (field == "range") return double(light.range);
    if (field == "shadows") return light.castsShadows;
    if (field == "shadowRange") return double(light.shadowRange);
    return std::string();
}

bool setLightValue(Light& light, std::string_view field, const Value& value) {
    const KindDesc& k = lightKind();
    const int at = k.find(std::string(field));
    Value v;
    if (at < 0 || !fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "on") light.enabled = std::get<bool>(v);
    else if (field == "position") light.position = std::get<glm::vec3>(v);
    else if (field == "travels") light.direction = std::get<glm::vec3>(v);
    else if (field == "color") light.color = std::get<glm::vec3>(v);
    else if (field == "intensity") light.intensity = float(std::get<double>(v));
    else if (field == "range") light.range = float(std::get<double>(v));
    else if (field == "shadows") light.castsShadows = std::get<bool>(v);
    else light.shadowRange = float(std::get<double>(v)); // shadowRange: the last field described
    return true;
}

} // namespace khy::parts
