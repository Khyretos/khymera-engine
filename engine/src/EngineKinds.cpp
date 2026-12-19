// Credit: see khy/ToneMap.h (the tone curve names).
#include "khy/EngineKinds.h"

#include "khy/Application.h"
#include "khy/LightPortals.h"
#include "khy/LightProbes.h"
#include "khy/MaterialLibrary.h"
#include "khy/ModelAsset.h"
#include "khy/Mood.h"
#include "khy/Prefab.h"
#include "khy/Wires.h"
#include "khy/Zones.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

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
            described("shadows", "Casts shadows", FT::Bool, false, "Lamp shadows: six extra shadow passes for a point light, only the faces its cone reaches for a spot (often one); off unless needed.",
                      0.0, 0.0, "", 0.0, "Shadows"),
            described("shadowRange", "Shadow reach", FT::Float, 20.0, "How far from the light its shadows are drawn.", 0.5, 200.0, "m", 0.1,
                      "Shadows"),
            // G837: a spot (khy/SpotLight.h): a cone round Travels. Cone 0 is a point light; the Inspector shows Travels for a spot too.
            described("spotInner", "Full light within", FT::Float, 0.0, "Spot: degrees from its axis (Travels) inside which the light is full.", 0.0,
                      double(kSpotMaxDegrees), "deg", 0.25, "Spot"),
            described("spotOuter", "Cone", FT::Float, 0.0,
                      "Spot: degrees from its axis where the light has faded to nothing (half the cone's full angle). 0: a point light, every way.",
                      0.0, double(kSpotMaxDegrees), "deg", 0.25, "Spot"),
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
    if (field == "spotInner") return double(light.spotInner);
    if (field == "spotOuter") return double(light.spotOuter);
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
    else if (field == "spotInner") light.spotInner = float(std::get<double>(v));
    else if (field == "spotOuter") light.spotOuter = float(std::get<double>(v));
    else light.shadowRange = float(std::get<double>(v)); // shadowRange: the one left
    return true;
}

namespace {
// How one field of a described kind is read from and written to the engine's own struct T (set null: read only).
template <class T>
struct Binding {
    const char* name;
    Value (*get)(const T&);
    void (*set)(T&, const Value&); // takes a value already fitted to the field
};

template <class T, size_t N>
Value boundValue(const Binding<T> (&bindings)[N], const T& thing, std::string_view field) {
    for (const Binding<T>& b : bindings)
        if (field == b.name) return b.get(thing);
    return std::string();
}

template <class T, size_t N>
bool setBoundValue(const KindDesc& kind, const Binding<T> (&bindings)[N], T& thing, std::string_view field, const Value& value) {
    for (const Binding<T>& b : bindings) {
        if (field != b.name || !b.set) continue;
        const int at = kind.find(std::string(field));
        Value v;
        if (at < 0 || !fitValue(kind.fields[size_t(at)], value, v)) return false;
        b.set(thing, v);
        return true;
    }
    return false;
}

float num(const Value& v) { return float(std::get<double>(v)); }
const glm::vec3& vec(const Value& v) { return std::get<glm::vec3>(v); }
} // namespace

// ---- the camera

const KindDesc& cameraKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const Camera d;
        KindDesc k;
        k.name = "camera";
        k.tip = "The game's camera: where it is, what it looks at and how wide it sees.";
        k.fields = {
            described("position", "Position", FT::Vec3, d.position, "Where the camera is, in metres (y is up).", 0.0, 0.0, "m", 0.02),
            described("target", "Looks at", FT::Vec3, d.target, "The point the camera aims at.", 0.0, 0.0, "m", 0.02),
            described("fov", "Field of view", FT::Float, double(d.fovDegrees), "How wide the camera sees, top to bottom (side to side on a tall screen).",
                      10.0, 120.0, "deg", 0.2),
            described("near", "Near", FT::Float, double(d.nearPlane), "The closest distance it draws. Too small makes far surfaces flicker.", 0.001,
                      10.0, "m", 0.001),
            described("far", "Far", FT::Float, double(d.farPlane), "The farthest distance it draws.", 1.0, 100000.0, "m", 1.0),
        };
        return k;
    }();
    return kind;
}

namespace {
const Binding<Camera> kCamera[] = {
    { "position", [](const Camera& c) { return Value(c.position); }, [](Camera& c, const Value& v) { c.position = vec(v); } },
    { "target", [](const Camera& c) { return Value(c.target); }, [](Camera& c, const Value& v) { c.target = vec(v); } },
    { "fov", [](const Camera& c) { return Value(double(c.fovDegrees)); }, [](Camera& c, const Value& v) { c.fovDegrees = num(v); } },
    { "near", [](const Camera& c) { return Value(double(c.nearPlane)); }, [](Camera& c, const Value& v) { c.nearPlane = num(v); } },
    { "far", [](const Camera& c) { return Value(double(c.farPlane)); }, [](Camera& c, const Value& v) { c.farPlane = num(v); } },
};
} // namespace

Value cameraValue(const Camera& camera, std::string_view field) { return boundValue(kCamera, camera, field); }
bool setCameraValue(Camera& camera, std::string_view field, const Value& value) { return setBoundValue(cameraKind(), kCamera, camera, field, value); }

// ---- the mood

const KindDesc& moodKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const Mood d;
        KindDesc k;
        k.name = "mood";
        k.tip = "The scene's named look: sky, sun, fill light, fog and colour grade, saved with the mood.";
        k.fields = {
            described("clouds", "Clouds", FT::Float, double(d.clouds),
                      "How much of the sky the drifting clouds cover: 0 clear, 1 overcast. Over a gradient sky; a sky picture has its own.", 0.0, 1.0,
                      "", 0.01, "Sky"),
            described("cloudWind", "Cloud wind", FT::Float, double(d.cloudWind),
                      "How fast the clouds drift, in metres a second at the ground (they move three times that up there).", 0.0, 60.0, "m/s", 0.1,
                      "Sky"),
            described("exposure", "Exposure", FT::Float, double(d.exposure), "Overall brightness before the tone curve. 1 is neutral, 2 twice as bright.",
                      0.05, 8.0, "", 0.01, "Exposure and tone"),
            described("sunFrom", "From", FT::Float, double(d.sunAzimuthDegrees), "Where the sun stands around the horizon: 0 is north (-z), 90 east (+x).",
                      -360.0, 360.0, "deg", 0.5, "Sun"),
            described("sunHeight", "Height", FT::Float, 45.0,
                      "How high the sun stands above the horizon: 0 is sunrise or sunset, 90 straight overhead, below 0 night.", -10.0, 90.0, "deg",
                      0.25, "Sun"),
            described("sunColor", "Colour", FT::Colour, glm::vec3(1.0f),
                      "The sunlight's colour (linear). Brighter than white is allowed: that is what Strength is for, though.", 0.0, 4.0, "", 0.0, "Sun"),
            described("sunStrength", "Strength", FT::Float, double(d.sunIntensity), "How strong the sunlight is. 2 to 3 is a clear day with exposure 1.",
                      0.0, 20.0, "", 0.02, "Sun"),
            described("fillColor", "Colour", FT::Colour, d.fillColor, "The soft light from the side away from the sun: usually the sky's blue.", 0.0,
                      4.0, "", 0.0, "Fill light"),
            described("fillStrength", "Strength", FT::Float, double(d.fillIntensity), "How strong the fill light is. 0 turns it off.", 0.0, 10.0, "",
                      0.01, "Fill light"),
            described("fog", "Fog on", FT::Bool, d.fog.enabled, "Height fog: thick near the ground, thinning upwards.", 0.0, 0.0, "", 0.0, "Fog"),
            described("fogDensity", "Density", FT::Float, double(d.fog.density),
                      "How thick the fog is at its height, per metre. 0.001 is a light haze, 0.05 a thick fog.", 0.0, 0.2, "/m", 0.0001, "Fog"),
            described("fogFalloff", "Height falloff", FT::Float, double(d.fog.heightFalloff),
                      "How fast it thins going up, per metre: larger hugs the ground.", 0.0001, 10.0, "/m", 0.001, "Fog"),
            described("fogHeight", "Height", FT::Float, double(d.fog.height), "The world height where the fog is as thick as Density.", 0.0, 0.0, "m",
                      0.05, "Fog"),
            described("fogMostOpacity", "Most opacity", FT::Float, double(d.fog.maxOpacity),
                      "The most the fog may hide, so far mountains don't vanish completely. 1 lets it hide all.", 0.0, 1.0, "", 0.005, "Fog"),
            described("fogSkyDistance", "Sky distance", FT::Float, double(d.fog.skyDistance),
                      "How many metres of air the sky is seen through; 0 = all of it (a hard line at the horizon of an empty sky).", 0.0, 100000.0, "m",
                      10.0, "Fog"),
            described("fogSunGlow", "Glow to the sun", FT::Float, double(d.fog.sunScatter), "How much the fog shines looking towards the sun.", 0.0,
                      10.0, "", 0.01, "Fog"),
            described("fogColorFromSky", "Colour from sky", FT::Bool, d.fog.colorFromSky,
                      "Take the fog's colour from the sky's horizon (on) or use Colour below (off).", 0.0, 0.0, "", 0.0, "Fog"),
            described("fogColor", "Colour", FT::Colour, d.fog.color, "The fog's own colour, when it doesn't come from the sky.", 0.0, 1.0, "", 0.0,
                      "Fog"),
            described("saturation", "Saturation", FT::Float, double(d.grade.saturation), "How colourful: 0 is grey, 1 unchanged, above 1 more colourful.",
                      0.0, 3.0, "", 0.005, "Colour grade"),
            described("slope", "Slope", FT::Vec3, d.grade.slope, "Multiplies each colour channel (film grading's gain): 1 is unchanged.", 0.0, 4.0, "",
                      0.005, "Colour grade"),
            described("offset", "Offset", FT::Vec3, d.grade.offset, "Adds to each channel (lifts or lowers the darks): 0 is unchanged.", -1.0, 1.0, "",
                      0.002, "Colour grade"),
            described("power", "Power", FT::Vec3, d.grade.power, "Bends each channel's curve (the mids): 1 is unchanged.", 0.1, 4.0, "", 0.005,
                      "Colour grade"),
        };
        return k;
    }();
    return kind;
}

namespace {
const Binding<Mood> kMood[] = {
    { "clouds", [](const Mood& m) { return Value(double(m.clouds)); }, [](Mood& m, const Value& v) { m.clouds = num(v); } },
    { "cloudWind", [](const Mood& m) { return Value(double(m.cloudWind)); }, [](Mood& m, const Value& v) { m.cloudWind = num(v); } },
    { "exposure", [](const Mood& m) { return Value(double(m.exposure)); }, [](Mood& m, const Value& v) { m.exposure = num(v); } },
    { "sunFrom", [](const Mood& m) { return Value(double(m.sunAzimuthDegrees)); }, [](Mood& m, const Value& v) { m.sunAzimuthDegrees = num(v); } },
    { "sunHeight", [](const Mood& m) { return Value(double(m.sunElevationDegrees.value_or(45.0f))); },
      [](Mood& m, const Value& v) { m.sunElevationDegrees = num(v); } },
    { "sunColor", [](const Mood& m) { return Value(m.sunColor.value_or(glm::vec3(1.0f))); }, [](Mood& m, const Value& v) { m.sunColor = vec(v); } },
    { "sunStrength", [](const Mood& m) { return Value(double(m.sunIntensity)); }, [](Mood& m, const Value& v) { m.sunIntensity = num(v); } },
    { "fillColor", [](const Mood& m) { return Value(m.fillColor); }, [](Mood& m, const Value& v) { m.fillColor = vec(v); } },
    { "fillStrength", [](const Mood& m) { return Value(double(m.fillIntensity)); }, [](Mood& m, const Value& v) { m.fillIntensity = num(v); } },
    { "fog", [](const Mood& m) { return Value(m.fog.enabled); }, [](Mood& m, const Value& v) { m.fog.enabled = std::get<bool>(v); } },
    { "fogDensity", [](const Mood& m) { return Value(double(m.fog.density)); }, [](Mood& m, const Value& v) { m.fog.density = num(v); } },
    { "fogFalloff", [](const Mood& m) { return Value(double(m.fog.heightFalloff)); }, [](Mood& m, const Value& v) { m.fog.heightFalloff = num(v); } },
    { "fogHeight", [](const Mood& m) { return Value(double(m.fog.height)); }, [](Mood& m, const Value& v) { m.fog.height = num(v); } },
    { "fogMostOpacity", [](const Mood& m) { return Value(double(m.fog.maxOpacity)); }, [](Mood& m, const Value& v) { m.fog.maxOpacity = num(v); } },
    { "fogSkyDistance", [](const Mood& m) { return Value(double(m.fog.skyDistance)); }, [](Mood& m, const Value& v) { m.fog.skyDistance = num(v); } },
    { "fogSunGlow", [](const Mood& m) { return Value(double(m.fog.sunScatter)); }, [](Mood& m, const Value& v) { m.fog.sunScatter = num(v); } },
    { "fogColorFromSky", [](const Mood& m) { return Value(m.fog.colorFromSky); }, [](Mood& m, const Value& v) { m.fog.colorFromSky = std::get<bool>(v); } },
    { "fogColor", [](const Mood& m) { return Value(m.fog.color); }, [](Mood& m, const Value& v) { m.fog.color = vec(v); } },
    { "saturation", [](const Mood& m) { return Value(double(m.grade.saturation)); }, [](Mood& m, const Value& v) { m.grade.saturation = num(v); } },
    { "slope", [](const Mood& m) { return Value(m.grade.slope); }, [](Mood& m, const Value& v) { m.grade.slope = vec(v); } },
    { "offset", [](const Mood& m) { return Value(m.grade.offset); }, [](Mood& m, const Value& v) { m.grade.offset = vec(v); } },
    { "power", [](const Mood& m) { return Value(m.grade.power); }, [](Mood& m, const Value& v) { m.grade.power = vec(v); } },
};
} // namespace

Value moodValue(const Mood& mood, std::string_view field) { return boundValue(kMood, mood, field); }
bool setMoodValue(Mood& mood, std::string_view field, const Value& value) { return setBoundValue(moodKind(), kMood, mood, field, value); }

// ---- a physics body

const KindDesc& bodyKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const RigidWorld::Surface d;
        KindDesc k;
        k.name = "body";
        k.tip = "A physics body: the physics world moves it; its surface can be changed while the game runs.";
        FieldDesc moves = described("moves", "Moves", FT::Enum, std::string("static"),
                                    "Static bodies never move, kinematic ones are moved by code, dynamic ones by physics.");
        moves.options = { "static", "kinematic", "dynamic" };
        k.fields = {
            moves,
            described("centre", "Centre", FT::Vec3, glm::vec3(0.0f), "Its middle, in metres.", 0.0, 0.0, "m"),
            described("halfSize", "Half size", FT::Vec3, glm::vec3(0.5f), "Half its width, height and depth.", 0.0, 0.0, "m"),
            described("velocity", "Velocity", FT::Vec3, glm::vec3(0.0f), "How fast it moves.", 0.0, 0.0, "m/s"),
            described("spin", "Spin", FT::Vec3, glm::vec3(0.0f), "How fast it turns, per axis.", 0.0, 0.0, "rad/s"),
            described("mass", "Mass", FT::Float, 0.0, "How heavy it is. Static and kinematic bodies have none (they can't be pushed).", 0.0, 0.0, "kg"),
            described("friction", "Friction", FT::Float, double(d.friction), "How much it grips what it slides on: 0 is ice, 1 is rubber.", 0.0, 2.0, "", 0.01),
            described("bounce", "Bounce", FT::Float, double(d.restitution), "How much it bounces back: 0 is a sandbag, 1 a rubber ball.", 0.0, 1.0, "", 0.01),
            described("surface", "Surface number", FT::Int, int64_t(d.material),
                      "A number the game gives its surfaces (wood, metal, ...): contacts report it, so the game picks the sound and dust. What it is "
                      "made of is under Made of.",
                      0.0, 1000.0, "", 1.0),
            // G696: the collision layer rows come from the description too (the inspector wrote them by hand).
            described("layer", "Layer", FT::Int, int64_t(0),
                      "The collision layer it is on (Game settings > Collision layers names them). A body on several layers shows the "
                      "lowest.",
                      0.0, 31.0, "", 1.0),
            described("collidesWith", "Collides with", FT::String, std::string("every layer"),
                      "The layers it bumps into (physics.box collidesWith); others pass through it."),
        };
        return k;
    }();
    return kind;
}

std::string layerListText(uint32_t bits, const std::vector<std::string>& layerNames) {
    if (bits == ~0u) return "every layer";
    std::string list;
    for (uint32_t i = 0; i < 32; ++i)
        if (bits & (1u << i)) {
            const std::string name = i < layerNames.size() && !layerNames[i].empty() ? layerNames[i] : "layer " + std::to_string(i);
            list += (list.empty() ? "" : ", ") + name;
        }
    return list.empty() ? "nothing" : list;
}

FieldDesc bodyLayerChoice(const std::vector<std::string>& layerNames) {
    const KindDesc& k = bodyKind();
    FieldDesc f = k.fields[size_t(k.find("layer"))];
    if (layerNames.empty()) return f;
    f.type = FieldType::Enum;
    f.options.assign(layerNames.begin(), layerNames.begin() + std::ptrdiff_t(std::min<size_t>(layerNames.size(), 32)));
    f.def = f.options.front();
    f.min = f.max = 0.0; // the list is the range
    return f;
}

Value bodyValue(const RigidWorld::BodyBox& box, const RigidWorld::Surface& surface, std::string_view field, const std::vector<std::string>& layerNames) {
    using M = RigidWorld::Motion;
    if (field == "moves") return std::string(box.motion == M::Static ? "static" : box.motion == M::Kinematic ? "kinematic" : "dynamic");
    if (field == "centre") return box.center;
    if (field == "halfSize") return box.halfExtents;
    if (field == "velocity") return box.velocity;
    if (field == "spin") return box.angularVelocity;
    if (field == "mass") return double(box.mass);
    if (field == "friction") return double(surface.friction);
    if (field == "bounce") return double(surface.restitution);
    if (field == "surface") return int64_t(surface.material);
    if (field == "layer") {
        int64_t lowest = 0;
        while (lowest < 31 && !(surface.layers & (1u << lowest))) ++lowest;
        return surface.layers ? lowest : int64_t(0);
    }
    if (field == "collidesWith") return layerListText(surface.collidesWith, layerNames);
    return std::string();
}

bool setBodySurfaceValue(RigidWorld::Surface& surface, std::string_view field, const Value& value) {
    if (field != "friction" && field != "bounce" && field != "surface" && field != "layer") return false; // the rest is the physics world's
    const KindDesc& k = bodyKind();
    Value v;
    if (!fitValue(k.fields[size_t(k.find(std::string(field)))], value, v)) return false;
    if (field == "friction") surface.friction = num(v);
    else if (field == "bounce") surface.restitution = num(v);
    else if (field == "layer") surface.layers = 1u << uint32_t(std::get<int64_t>(v));
    else surface.material = uint32_t(std::get<int64_t>(v));
    return true;
}

// ---- a material's look (G696: the Inspector wrote these rows by hand)

const KindDesc& materialLookKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const MaterialInfo d;
        KindDesc k;
        k.name = "materialLook";
        k.tip = "How breakables made of a material look: saved to material_looks.json in the game's folder.";
        k.fields = {
            described("texture", "Texture", FT::String, d.texture,
                      "The picture on the outer faces of breakables made of it: type a path, drop one from Assets > Textures, or pick one from the "
                      "list (the game's textures/ and models/ images). Empty: plain colour."),
            described("textureSize", "Texture size", FT::Float, double(d.textureSize),
                      "How many metres one repeat of the picture covers: smaller shows it smaller and more often.", 0.05, 20.0, "m",
                      0.01),
            described("textureTint", "Texture tint", FT::Colour, glm::pow(d.textureTint, glm::vec3(2.2f)),
                      "The picture is multiplied by this colour: white shows it as it is, red paints it red.", 0.0, 1.0),
        };
        return k;
    }();
    return kind;
}

Value materialLookValue(const MaterialInfo& material, std::string_view field) {
    if (field == "texture") return material.texture;
    if (field == "textureSize") return double(material.textureSize);
    if (field == "textureTint") return glm::pow(material.textureTint, glm::vec3(2.2f)); // the file's sRGB as linear light
    return std::string();
}

bool materialLookChange(std::string_view field, const Value& value, MaterialLook& out) {
    const KindDesc& k = materialLookKind();
    const int at = k.find(std::string(field));
    if (at < 0) return false;
    Value v;
    if (!fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "texture") out.texture = std::get<std::string>(v);
    else if (field == "textureSize") out.textureSize = num(v);
    else out.textureTint = glm::pow(glm::max(std::get<glm::vec3>(v), glm::vec3(0.0f)), glm::vec3(1.0f / 2.2f)); // back to sRGB
    return true;
}

// ---- the scene's exposure, tone curve and ambient colour (G696: the Inspector wrote these rows by hand)

namespace {
constexpr const char* kToneCurves[] = { "AgX", "ACES", "Reinhard", "None" }; // ToneMapper's order
} // namespace

const KindDesc& sceneToneKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const Lighting d;
        KindDesc k;
        k.name = "sceneTone";
        k.tip = "How the scene's light becomes screen colour: exposure, the tone curve and the light where there is no sky.";
        FieldDesc curve = described("toneCurve", "Tone curve", FT::Enum, std::string(kToneCurves[size_t(d.toneMapper)]),
                                    "How scene light becomes screen colour. AgX keeps bright colours from going flat.", 0.0, 0.0, "", 0.0,
                                    "Exposure and tone");
        curve.options.assign(std::begin(kToneCurves), std::end(kToneCurves));
        k.fields = {
            described("exposure", "Exposure", FT::Float, double(d.exposure), "Overall brightness before the tone curve. 1 is neutral.", 0.05, 8.0, "",
                      0.01, "Exposure and tone"),
            curve,
            described("ambient", "Ambient (no sky)", FT::Colour, d.ambientColor, "The light everything gets when there is no sky to light it.", 0.0,
                      1.0, "", 0.0, "Exposure and tone"),
        };
        return k;
    }();
    return kind;
}

Value sceneToneValue(const Lighting& lighting, std::string_view field) {
    if (field == "exposure") return double(lighting.exposure);
    if (field == "toneCurve") {
        const size_t i = size_t(lighting.toneMapper);
        return std::string(i < std::size(kToneCurves) ? kToneCurves[i] : kToneCurves[0]);
    }
    if (field == "ambient") return lighting.ambientColor;
    return std::string();
}

bool setSceneToneValue(Lighting& lighting, std::string_view field, const Value& value) {
    const KindDesc& k = sceneToneKind();
    const int at = k.find(std::string(field));
    if (at < 0) return false;
    Value v;
    if (!fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "exposure") lighting.exposure = num(v);
    else if (field == "ambient") lighting.ambientColor = std::get<glm::vec3>(v);
    else {
        const std::string& word = std::get<std::string>(v);
        for (size_t i = 0; i < std::size(kToneCurves); ++i)
            if (word == kToneCurves[i]) lighting.toneMapper = ToneMapper(i);
    }
    return true;
}

// ---- a model file (G696: the Inspector's "Model file" rows were written by hand)

const KindDesc& modelFileKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        KindDesc k;
        k.name = "modelFile";
        k.tip = "The numbers of the model file a placed model is a copy of, read only.";
        k.fields = {
            described("meshes", "Meshes", FT::Int, int64_t(0), "How many parts the file has (each drawn with one material)."),
            described("triangles", "Triangles", FT::Int, int64_t(0), "How many triangles one copy draws at full detail."),
            described("materials", "Materials", FT::Int, int64_t(0), "How many materials (colours and textures) the file has."),
            described("bones", "Bones", FT::Int, int64_t(0), "How many bones it has: 0 for a model that doesn't bend (a prop)."),
            described("clips", "Clips", FT::Int, int64_t(0), "How many animations come with it (Animation > Clip viewer plays them)."),
        };
        return k;
    }();
    return kind;
}

Value modelFileValue(const ModelData* model, std::string_view field) {
    const KindDesc& k = modelFileKind();
    if (k.find(std::string(field)) < 0) return std::string();
    if (!model) return int64_t(0);
    if (field == "meshes") return int64_t(model->meshes.size());
    if (field == "triangles") {
        size_t t = 0;
        for (const ModelMesh& m : model->meshes) t += m.indices.size() / 3;
        return int64_t(t);
    }
    if (field == "materials") return int64_t(model->materials.size());
    if (field == "bones") return int64_t(model->bones.size());
    return int64_t(model->animations.size()); // clips
}

// ---- the light probe grid

const KindDesc& probeGridKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        KindDesc k;
        k.name = "probes";
        k.tip = "The level's light probe grid: Lighting > Bounce light bakes, relights and saves it.";
        k.fields = {
            described("count", "Probes", FT::String, std::string("0 x 0 x 0"), "How many light probes the grid has along x, y and z."),
            described("from", "From", FT::Vec3, glm::vec3(0.0f), "The grid's lowest corner.", 0.0, 0.0, "m"),
            described("to", "To", FT::Vec3, glm::vec3(0.0f), "The grid's highest corner.", 0.0, 0.0, "m"),
            described("spacing", "Spacing", FT::Vec3, glm::vec3(0.0f), "The distance between neighbouring probes.", 0.0, 0.0, "m"),
            described("baked", "Baked", FT::Float, 0.0, "How much of the bake is done (100 when finished).", 0.0, 100.0, "%"),
        };
        return k;
    }();
    return kind;
}

Value probeGridValue(const LightProbeGrid& probes, float bakeProgress, std::string_view field) {
    if (field == "count") {
        const glm::ivec3 d = probes.dims();
        return std::to_string(d.x) + " x " + std::to_string(d.y) + " x " + std::to_string(d.z);
    }
    if (field == "from") return probes.min();
    if (field == "to") return probes.max();
    if (field == "spacing") return probes.cell();
    if (field == "baked") return double(bakeProgress < 0.0f ? 100.0f : bakeProgress * 100.0f);
    return std::string();
}

// ---- a light portal

const KindDesc& portalKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const LightPortal d;
        KindDesc k;
        k.name = "portal";
        k.tip = "A window or doorway letting sky light into a room (portal.add).";
        k.fields = {
            described("centre", "Centre", FT::Vec3, d.center, "Its middle, in metres.", 0.0, 0.0, "m"),
            described("size", "Size", FT::Vec3, glm::vec3(1.0f, 1.0f, 0.0f), "The opening's width, height (and 0).", 0.0, 0.0, "m"),
            described("into", "Into the room", FT::Vec3, d.normal, "The direction light comes in through it.", -1.0, 1.0, "dir"),
            described("tint", "Tint", FT::Colour, d.tint, "A colour the light coming through is multiplied by.", 0.0, 1.0),
            described("strength", "Strength", FT::Float, double(d.intensity), "How much sky light comes through: 1 is all of it.", 0.0, 10.0, "", 0.01),
        };
        return k;
    }();
    return kind;
}

namespace {
const Binding<LightPortal> kPortal[] = {
    { "centre", [](const LightPortal& p) { return Value(p.center); }, nullptr },
    { "size", [](const LightPortal& p) { return Value(glm::vec3(glm::length(p.halfU) * 2.0f, glm::length(p.halfV) * 2.0f, 0.0f)); }, nullptr },
    { "into", [](const LightPortal& p) { return Value(p.normal); }, nullptr },
    { "tint", [](const LightPortal& p) { return Value(p.tint); }, [](LightPortal& p, const Value& v) { p.tint = vec(v); } },
    { "strength", [](const LightPortal& p) { return Value(double(p.intensity)); }, [](LightPortal& p, const Value& v) { p.intensity = num(v); } },
};
} // namespace

Value portalValue(const LightPortal& portal, std::string_view field) { return boundValue(kPortal, portal, field); }
bool setPortalValue(LightPortal& portal, std::string_view field, const Value& value) { return setBoundValue(portalKind(), kPortal, portal, field, value); }

// ---- a shared material

const KindDesc& materialKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const MaterialInfo d;
        KindDesc k;
        k.name = "material";
        k.tip = "A shared material: every object made of it shares these numbers.";
        FieldDesc breaks = described("breaks", "Breaks by", FT::Enum, std::string(breakStyleName(d.breaks)),
                                     "How it gives way: shatter (glass), burst (tempered glass), crack (car glass), splinter (wood), crumble (brick), "
                                     "bend (steel), tear (aluminium), none (never breaks).");
        for (int i = 0; i < kBreakStyleCount; ++i) breaks.options.push_back(breakStyleName(BreakStyle(i)));
        k.fields = {
            described("density", "Density", FT::Float, double(d.density), "How heavy each cubic metre is: water is 1000, steel 7850. Its weight follows from it.",
                      1.0, 1.0e5, "kg/m3", 10.0),
            described("compression", "Crush strength", FT::Float, double(d.compression),
                      "How hard it can be pressed before it crushes (compression): concrete 25, steel 250.", 0.001, 1.0e7, "MPa", 1.0),
            described("tension", "Pull strength", FT::Float, double(d.tension), "How hard it can be pulled before it snaps (tension): concrete 1.2, steel 250.",
                      0.001, 1.0e7, "MPa", 1.0),
            described("shear", "Shear strength", FT::Float, double(d.shear), "How hard it can be slid along itself before it gives (shear).", 0.001, 1.0e7,
                      "MPa", 1.0),
            described("hitStrength", "Hit strength", FT::Float, double(d.hitStrength),
                      "How big a blow a square metre of it takes before a piece breaks off. Higher: hits break less.", 1.0, 1.0e13, "N s/m2", 10.0),
            described("cellSpread", "Per-cell strength", FT::Float, double(d.cellSpread),
                      "How much stronger or weaker each piece is than the rest (0 to 0.9): higher, and a wall gives at its weak spots first instead of "
                      "all at once.",
                      0.0, 0.9, "", 0.01),
            breaks,
            described("piece", "Piece size", FT::Float, double(d.piece), "About how big the pieces it breaks into are.", 0.02, 5.0, "m", 0.01),
            described("grain", "Grain", FT::Float, double(d.grain), "Wood: its pieces are this many times longer along the grain than across. 1 = no grain.",
                      1.0, 10.0, "x", 0.02),
            described("dent", "Deepest dent", FT::Float, double(d.dent), "The deepest a hit can bend it in. 0 = it doesn't dent.", 0.0, 1.0, "m", 0.001),
            described("stretch", "Tears at stretch", FT::Float, double(d.stretch),
                      "How far its surface may stretch in a dent before it tears: lower tears sooner. 0 = never tears.", 0.0, 10.0, "", 0.02),
            described("bendStrength", "Bends at hit", FT::Float, double(d.bendStrength),
                      "In a building's frame: a hit this hard bends a beam of it where it lands, instead of breaking it; the beam kinks and holds until "
                      "bent far. 0 = it doesn't bend.",
                      0.0, 1.0e13, "N s/m2", 10.0),
            described("crease", "Folds at", FT::Float, double(d.crease),
                      "A blow at least this hard folds a plate along a line instead of only denting it. 0 = it doesn't fold.", 0.0, 1.0e9, "J", 10.0),
        };
        return k;
    }();
    return kind;
}

namespace {
#define KHY_MATERIAL_FLOAT(field)                                                                                                                    \
    { #field, [](const MaterialInfo& m) { return Value(double(m.field)); }, [](MaterialInfo& m, const Value& v) { m.field = num(v); } }
const Binding<MaterialInfo> kMaterial[] = {
    KHY_MATERIAL_FLOAT(density), KHY_MATERIAL_FLOAT(compression), KHY_MATERIAL_FLOAT(tension), KHY_MATERIAL_FLOAT(shear),
    KHY_MATERIAL_FLOAT(hitStrength), KHY_MATERIAL_FLOAT(cellSpread),
    { "breaks", [](const MaterialInfo& m) { return Value(std::string(breakStyleName(m.breaks))); },
      [](MaterialInfo& m, const Value& v) {
          for (int i = 0; i < kBreakStyleCount; ++i)
              if (std::get<std::string>(v) == breakStyleName(BreakStyle(i))) m.breaks = BreakStyle(i);
      } },
    KHY_MATERIAL_FLOAT(piece), KHY_MATERIAL_FLOAT(grain), KHY_MATERIAL_FLOAT(dent), KHY_MATERIAL_FLOAT(stretch), KHY_MATERIAL_FLOAT(bendStrength),
    KHY_MATERIAL_FLOAT(crease),
};
#undef KHY_MATERIAL_FLOAT
} // namespace

Value materialValue(const MaterialInfo& material, std::string_view field) { return boundValue(kMaterial, material, field); }
bool setMaterialValue(MaterialInfo& material, std::string_view field, const Value& value) {
    return setBoundValue(materialKind(), kMaterial, material, field, value);
}

const KindDesc& zoneKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const ZoneDesc d;
        KindDesc k;
        k.name = "zone";
        k.tip = "A trigger area (docs/ZONES.md): tells when something goes in and comes out.";
        FieldDesc shape = described("shape", "Shape", FT::Enum, std::string(zoneShapeName(d.shape)), "Box, sphere or an upright capsule.");
        shape.options = { "box", "sphere", "capsule" };
        k.fields = {
            shape,
            described("position", "Position", FT::Vec3, d.position, "The centre, in metres.", 0.0, 0.0, "m", 0.05),
            described("size", "Size", FT::Vec3, d.size, "Width, height and depth in metres, before the turn.", 0.05, 1000.0, "m", 0.05),
            described("turn", "Turn", FT::Float, double(d.yaw), "Turned about the up axis.", -360.0, 360.0, "deg", 0.5),
            described("radius", "Radius", FT::Float, double(d.radius), "In metres.", 0.05, 500.0, "m", 0.02),
            described("height", "Height", FT::Float, double(d.height), "The whole height, the round ends included, in metres.", 0.1, 500.0, "m", 0.05),
            described("who", "Counts", FT::String, d.who, "Which kinds count: player, body, agent (space separated); empty is all."),
        };
        return k;
    }();
    return kind;
}

Value zoneValue(const ZoneDesc& zone, std::string_view field) {
    if (field == "shape") return std::string(zoneShapeName(zone.shape));
    if (field == "position") return zone.position;
    if (field == "size") return zone.size;
    if (field == "turn") return double(glm::degrees(zone.yaw));
    if (field == "radius") return double(zone.radius);
    if (field == "height") return double(zone.height);
    if (field == "who") return zone.who;
    return std::string();
}

bool setZoneValue(ZoneDesc& zone, std::string_view field, const Value& value) {
    const KindDesc& k = zoneKind();
    const int at = k.find(std::string(field));
    Value v;
    if (at < 0 || !fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "shape") return zoneShapeFromName(std::get<std::string>(v), zone.shape);
    if (field == "position") zone.position = std::get<glm::vec3>(v);
    else if (field == "size") zone.size = std::get<glm::vec3>(v);
    else if (field == "turn") zone.yaw = glm::radians(num(v));
    else if (field == "radius") zone.radius = num(v);
    else if (field == "height") zone.height = num(v);
    else zone.who = std::get<std::string>(v); // who: the last field described
    return true;
}

bool zoneUsesField(const ZoneDesc& zone, std::string_view field) {
    using S = ZoneDesc::Shape;
    if (field == "size" || field == "turn") return zone.shape == S::Box;
    if (field == "radius") return zone.shape != S::Box;
    if (field == "height") return zone.shape == S::Capsule;
    return zoneKind().find(std::string(field)) >= 0;
}

const KindDesc& wireKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const Wire d;
        KindDesc k;
        k.name = "wire";
        k.tip = "A wire (docs/WIRES.md): when one thing fires an output, another is sent an input.";
        k.fields = {
            described("from", "Thing", FT::String, d.from, "The thing that fires.", 0.0, 0.0, "", 0.0, "When"),
            described("output", "Output", FT::String, d.output, "What it fires.", 0.0, 0.0, "", 0.0, "When"),
            described("to", "Thing", FT::String, d.to, "The thing that is driven.", 0.0, 0.0, "", 0.0, "Send"),
            described("input", "Input", FT::String, d.input, "What it is sent.", 0.0, 0.0, "", 0.0, "Send"),
            described("arg", "Argument", FT::String, d.arg, "Sent along with the input when the output gives none.", 0.0, 0.0, "", 0.0, "Send"),
            described("delay", "Delay", FT::Float, double(d.delay), "Seconds between the output firing and the input being sent.", 0.0, 600.0, "s",
                      0.01, "Send"),
            described("once", "Once", FT::Bool, d.once, "Works one time only.", 0.0, 0.0, "", 0.0, "Send"),
        };
        return k;
    }();
    return kind;
}

Value wireValue(const Wire& wire, std::string_view field) {
    if (field == "from") return wire.from;
    if (field == "output") return wire.output;
    if (field == "to") return wire.to;
    if (field == "input") return wire.input;
    if (field == "arg") return wire.arg;
    if (field == "delay") return double(wire.delay);
    if (field == "once") return wire.once;
    return std::string();
}

bool setWireValue(Wire& wire, std::string_view field, const Value& value) {
    const KindDesc& k = wireKind();
    const int at = k.find(std::string(field));
    Value v;
    if (at < 0 || !fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "from") wire.from = std::get<std::string>(v);
    else if (field == "output") wire.output = std::get<std::string>(v);
    else if (field == "to") wire.to = std::get<std::string>(v);
    else if (field == "input") wire.input = std::get<std::string>(v);
    else if (field == "arg") wire.arg = std::get<std::string>(v);
    else if (field == "delay") wire.delay = num(v);
    else wire.once = std::get<bool>(v); // once: the last field described
    return true;
}

const KindDesc& prefabPartKind() {
    static const KindDesc kind = [] {
        using FT = FieldType;
        const prefab::Part d;
        KindDesc k;
        k.name = "prefabPart";
        k.tip = "A part of a prefab (docs/EDITOR.md \"Prefabs\"): it comes with every copy and moves with it.";
        k.fields = {
            described("position", "Place", FT::Vec3, d.position,
                      "Where the part is, in metres from the model's own origin (x right, y up, z forward). Or drag it with the gizmo.", -100.0,
                      100.0, "m", 0.01),
            described("turn", "Turn", FT::Vec3, d.rotationDegrees,
                      "Pitch, yaw and roll in degrees: which way a socket or origin points (its forward is +z).", -360.0, 360.0, "deg", 0.5),
            described("color", "Colour", FT::Colour, d.color, "The light's colour.", 0.0, 1.0),
            described("intensity", "Intensity", FT::Float, double(d.intensity), "How bright.", 0.0, 100.0, "", 0.05),
            described("range", "Range", FT::Float, double(d.range), "Where it fades out, in metres.", 0.1, 100.0, "m", 0.05),
            described("shadows", "Shadows", FT::Bool, d.shadows,
                      "The light casts shadows (costs a shadow map per light; most small lamps look fine without)."),
            described("inverseSquare", "Falls off with distance squared", FT::Bool, d.inverseSquare,
                      "Fades as real light does (inverse square), so a lamp makes a pool under it instead of an even disk; as "
                      "light.point's inverseSquare."),
            described("spotOuter", "Cone", FT::Float, double(d.spotOuter),
                      "A spot (G837): degrees from its axis where the light has faded to nothing; it shines down the part's own -y, so Turn "
                      "aims it. 0: a point light, every way.",
                      0.0, double(kSpotMaxDegrees), "deg", 0.25),
            described("spotInner", "Full light within", FT::Float, double(d.spotInner), "A spot: degrees from its axis inside which the light is full.",
                      0.0, double(kSpotMaxDegrees), "deg", 0.25),
            described("effect", "Effect", FT::String, d.asset, "The effect's name, as fx.start takes it (fx.names() lists them). Enter applies."),
            described("sound", "Sound", FT::String, d.asset,
                      "A sound file of the game's (assets/sounds/fire.ogg) or an event of the sound library (fire.torch). Enter applies."),
            described("model", "Model", FT::String, d.asset,
                      "A model as models.load takes it: pack/model or a path in the game's folder. Enter applies."),
            described("prefab", "Prefab", FT::String, d.asset, "Which prefab sits here, with all its parts. Not this one itself."),
            described("scale", "Scale", FT::Float, double(d.scale), "An effect's size; a model's or prefab's uniform scale.", 0.01, 100.0, "", 0.01),
            described("volume", "Volume", FT::Float, double(d.volume), "How loud: 1 is as the sound was made.", 0.0, 4.0, "", 0.01),
            described("name", "Name", FT::String, d.name, "What scripts call it: prefab.point(copy, name). Unique in the prefab. Enter applies."),
        };
        return k;
    }();
    return kind;
}

namespace {
bool isPrefabWhat(std::string_view field) { return field == "effect" || field == "sound" || field == "model" || field == "prefab"; }
} // namespace

Value prefabPartValue(const prefab::Part& part, std::string_view field) {
    if (field == "position") return part.position;
    if (field == "turn") return part.rotationDegrees;
    if (field == "color") return part.color;
    if (field == "intensity") return double(part.intensity);
    if (field == "range") return double(part.range);
    if (field == "shadows") return part.shadows;
    if (field == "inverseSquare") return part.inverseSquare;
    if (field == "spotOuter") return double(part.spotOuter);
    if (field == "spotInner") return double(part.spotInner);
    if (isPrefabWhat(field)) return part.asset;
    if (field == "scale") return double(part.scale);
    if (field == "volume") return double(part.volume);
    if (field == "name") return part.name;
    return std::string();
}

bool setPrefabPartValue(prefab::Part& part, std::string_view field, const Value& value) {
    const KindDesc& k = prefabPartKind();
    const int at = k.find(std::string(field));
    Value v;
    if (at < 0 || !fitValue(k.fields[size_t(at)], value, v)) return false;
    if (field == "position") part.position = std::get<glm::vec3>(v);
    else if (field == "turn") part.rotationDegrees = std::get<glm::vec3>(v);
    else if (field == "color") part.color = std::get<glm::vec3>(v);
    else if (field == "intensity") part.intensity = num(v);
    else if (field == "range") part.range = num(v);
    else if (field == "shadows") part.shadows = std::get<bool>(v);
    else if (field == "inverseSquare") part.inverseSquare = std::get<bool>(v);
    else if (field == "spotOuter") part.spotOuter = num(v);
    else if (field == "spotInner") part.spotInner = num(v);
    else if (isPrefabWhat(field)) part.asset = std::get<std::string>(v);
    else if (field == "scale") part.scale = num(v);
    else if (field == "volume") part.volume = num(v);
    else part.name = std::get<std::string>(v); // name: the last field described
    return true;
}

bool prefabPartUsesField(const prefab::Part& part, std::string_view field) {
    using K = prefab::PartKind;
    const K kind = part.kind;
    if (field == "position" || field == "turn" || field == "name") return true;
    if (field == "color" || field == "intensity" || field == "range" || field == "shadows" || field == "inverseSquare" || field == "spotOuter")
        return kind == K::Light;
    if (field == "spotInner") return kind == K::Light && part.spotOuter > 0.0f; // G837: only once it is a spot
    if (field == "effect") return kind == K::Effect;
    if (field == "sound" || field == "volume") return kind == K::Sound;
    if (field == "model") return kind == K::Model;
    if (field == "prefab") return kind == K::Prefab;
    if (field == "scale") return kind == K::Effect || kind == K::Model || kind == K::Prefab;
    return false;
}

} // namespace khy::parts
