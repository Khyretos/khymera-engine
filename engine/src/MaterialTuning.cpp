#include "khy/MaterialTuning.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {
// A scale as data may hold: finite, 0.01..100 (a typo can't make a wall of paper or of adamantium).
float scale(float s) { return std::isfinite(s) ? std::clamp(s, 0.01f, 100.0f) : 1.0f; }
} // namespace

bool MaterialTuning::isDefault() const {
    return toughness == 1.0f && pierce == 1.0f && shatter == 1.0f && bend == 1.0f && thickness <= 0.0f && hollow == Hollow::Auto;
}

MaterialInfo MaterialTuning::apply(const MaterialInfo& base) const {
    MaterialInfo m = base;
    if (m.indestructible()) return m;
    const float t = scale(toughness), p = scale(pierce), s = scale(shatter), b = scale(bend);
    m.compression *= t;
    m.shear *= t;
    m.crushEnergy *= t;
    m.bendStrength *= t;
    // Cracks: a material without its own crack strength cracks at its tension, so scale that one.
    if (m.crackStrength <= 0.0f && (s != 1.0f || t != 1.0f)) m.crackStrength = m.tension;
    m.crackStrength *= t * s;
    m.hitStrength *= t * s;
    m.bulletResistance *= t * p;
    m.bulletLimit *= t * p;
    const bool bends = m.breaks == BreakStyle::Bend || m.breaks == BreakStyle::Tear;
    m.tension *= t * (bends ? b : 1.0f);
    if (bends || m.crease > 0.0f) {
        m.crease *= t * b;
        m.tearStrain *= std::sqrt(t * b); // strain grows as the square root of the work it takes
    }
    if (thickness > 0.0f && std::isfinite(thickness)) {
        if (hollow != Hollow::Solid) m.shell = thickness;
    }
    if (hollow == Hollow::Solid) m.shell = 0.0f;
    else if (hollow == Hollow::Hollow && m.shell <= 0.0f) m.shell = thickness > 0.0f ? thickness : 0.01f;
    return m;
}

MaterialTuning MaterialTuning::then(const MaterialTuning& more) const {
    MaterialTuning t = *this;
    t.toughness = scale(toughness * more.toughness);
    t.pierce = scale(pierce * more.pierce);
    t.shatter = scale(shatter * more.shatter);
    t.bend = scale(bend * more.bend);
    if (more.thickness > 0.0f) t.thickness = more.thickness;
    if (more.hollow != Hollow::Auto) t.hollow = more.hollow;
    return t;
}

const char* MaterialTuning::hollowName(Hollow h) {
    switch (h) {
    case Hollow::Solid: return "solid";
    case Hollow::Hollow: return "hollow";
    case Hollow::Auto: break;
    }
    return "auto";
}

bool MaterialTuning::hollowFromName(const std::string& name, Hollow& out) {
    if (name == "auto") out = Hollow::Auto;
    else if (name == "solid") out = Hollow::Solid;
    else if (name == "hollow") out = Hollow::Hollow;
    else return false;
    return true;
}

nlohmann::json MaterialTuning::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (toughness != 1.0f) j["toughness"] = toughness;
    if (pierce != 1.0f) j["pierce"] = pierce;
    if (shatter != 1.0f) j["shatter"] = shatter;
    if (bend != 1.0f) j["bend"] = bend;
    if (thickness > 0.0f) j["thickness"] = thickness;
    if (hollow != Hollow::Auto) j["hollow"] = hollowName(hollow);
    return j;
}

bool MaterialTuning::fromJson(const nlohmann::json& in, MaterialTuning& out, std::string* error) try {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!in.is_object()) return fail("tuning must be an object");
    MaterialTuning t;
    for (auto it = in.begin(); it != in.end(); ++it) {
        const std::string& k = it.key();
        if (k == "hollow") {
            if (!it->is_string() || !hollowFromName(it->get<std::string>(), t.hollow)) return fail("hollow must be \"auto\", \"solid\" or \"hollow\"");
            continue;
        }
        float* f = k == "toughness" ? &t.toughness : k == "pierce" ? &t.pierce : k == "shatter" ? &t.shatter : k == "bend" ? &t.bend
                 : k == "thickness" ? &t.thickness : nullptr;
        if (!f) return fail("unknown tuning \"" + k + "\"");
        if (!it->is_number()) return fail(k + " must be a number");
        *f = it->get<float>();
        if (!std::isfinite(*f) || *f < 0.0f) return fail(k + " must be 0 or more");
        if (f != &t.thickness) *f = scale(*f);
    }
    out = t;
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

} // namespace khy
