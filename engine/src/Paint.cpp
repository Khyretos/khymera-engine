// Paint slots and their JSON (G448, khy/Paint.h).
#include "khy/Paint.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <cmath>
#include <utility>

namespace khy {

PaintSlot paintSlotOf(std::string_view name) {
    // "Paint2.doors" -> "paint2": the part before a dot names the slot
    const size_t dot = name.find('.');
    std::string head(name.substr(0, dot));
    for (char& c : head) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (head == "paint" || head == "paint1") return PaintSlot::Main;
    if (head == "paint2") return PaintSlot::Secondary;
    if (head == "paint3") return PaintSlot::Tertiary;
    if (head == "decal") return PaintSlot::Decal;
    return PaintSlot::None;
}

std::optional<glm::vec3> paintColour(const Paint& paint, PaintSlot slot) {
    switch (slot) {
    case PaintSlot::Main: return paint.main;
    case PaintSlot::Secondary: return paint.secondary;
    case PaintSlot::Tertiary: return paint.tertiary;
    default: return std::nullopt;
    }
}

nlohmann::json paintToJson(const Paint& paint) {
    nlohmann::json j = nlohmann::json::object();
    const auto put = [&](const char* key, const std::optional<glm::vec3>& c) {
        if (c) j[key] = { std::round(c->r * 1000.0f) / 1000.0f, std::round(c->g * 1000.0f) / 1000.0f, std::round(c->b * 1000.0f) / 1000.0f };
    };
    put("main", paint.main);
    put("secondary", paint.secondary);
    put("tertiary", paint.tertiary);
    if (!paint.decal.empty()) j["decal"] = paint.decal;
    return j;
}

bool paintFromJson(const nlohmann::json& j, Paint& out, std::string* error) try {
    const auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!j.is_object()) return fail("paint is not an object");
    Paint p;
    for (auto [key, dst] : { std::pair<const char*, std::optional<glm::vec3>*>{ "main", &p.main }, { "secondary", &p.secondary }, { "tertiary", &p.tertiary } }) {
        if (!j.contains(key)) continue;
        const nlohmann::json& c = j[key];
        if (!c.is_array() || c.size() != 3) return fail(std::string(key) + " is not [r, g, b]");
        glm::vec3 v;
        for (int i = 0; i < 3; ++i) {
            if (!c[size_t(i)].is_number()) return fail(std::string(key) + " is not [r, g, b]");
            const float x = c[size_t(i)].get<float>();
            if (!std::isfinite(x) || x < 0.0f || x > 1.0f) return fail(std::string(key) + ": each part from 0 to 1");
            v[i] = x;
        }
        *dst = v;
    }
    if (j.contains("decal")) {
        if (!j["decal"].is_string()) return fail("decal is not a file name");
        p.decal = j["decal"].get<std::string>();
    }
    out = std::move(p);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

} // namespace khy
