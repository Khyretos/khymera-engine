#include "khy/EditorProps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace khy::editor {

namespace {

std::string number(float v) {
    char b[32];
    const float a = std::abs(v);
    // Enough places to see a small value change, few enough to read.
    std::snprintf(b, sizeof b, a != 0.0f && a < 0.01f ? "%.4f" : a < 100.0f ? "%.2f" : "%.1f", static_cast<double>(v));
    return b;
}

} // namespace

bool sameValue(const PropValue& a, const PropValue& b, float epsilon) {
    if (a.index() != b.index()) return false;
    if (const float* x = std::get_if<float>(&a)) return std::abs(*x - std::get<float>(b)) <= epsilon;
    if (const glm::vec3* x = std::get_if<glm::vec3>(&a)) {
        const glm::vec3 d = glm::abs(*x - std::get<glm::vec3>(b));
        return d.x <= epsilon && d.y <= epsilon && d.z <= epsilon;
    }
    return a == b;
}

std::string formatValue(const Prop& prop, const PropValue& value) {
    std::string text;
    if (const bool* b = std::get_if<bool>(&value)) text = *b ? "on" : "off";
    else if (const int* i = std::get_if<int>(&value)) {
        if (prop.kind == PropKind::Choice && *i >= 0 && static_cast<size_t>(*i) < prop.choices.size()) return prop.choices[static_cast<size_t>(*i)];
        text = std::to_string(*i);
    } else if (const float* f = std::get_if<float>(&value)) text = number(*f);
    else if (const glm::vec3* v = std::get_if<glm::vec3>(&value)) text = number(v->x) + ", " + number(v->y) + ", " + number(v->z);
    else text = std::get<std::string>(value);
    const std::string unit = prop.kind == PropKind::Angle && prop.unit.empty() ? "deg" : prop.unit;
    if (!unit.empty() && !std::holds_alternative<std::string>(value) && !std::holds_alternative<bool>(value)) text += " " + unit;
    return text;
}

PropValue clampValue(const Prop& prop, PropValue value) {
    const bool ranged = prop.max > prop.min;
    if (float* f = std::get_if<float>(&value)) {
        if (!std::isfinite(*f)) *f = ranged ? prop.min : 0.0f;
        if (ranged) *f = std::clamp(*f, prop.min, prop.max);
    } else if (int* i = std::get_if<int>(&value)) {
        if (prop.kind == PropKind::Choice) *i = std::clamp(*i, 0, std::max(0, static_cast<int>(prop.choices.size()) - 1));
        else if (ranged) *i = std::clamp(*i, static_cast<int>(prop.min), static_cast<int>(prop.max));
    } else if (glm::vec3* v = std::get_if<glm::vec3>(&value)) {
        for (int k = 0; k < 3; ++k)
            if (!std::isfinite((*v)[k])) (*v)[k] = 0.0f;
        if (prop.kind == PropKind::Direction) {
            const float len = glm::length(*v);
            *v = len > 1e-6f ? *v / len : glm::vec3(0.0f, -1.0f, 0.0f);
        } else if (prop.kind == PropKind::Colour) {
            *v = glm::clamp(*v, glm::vec3(0.0f), glm::vec3(1.0f));
        } else if (prop.kind == PropKind::ColourHdr) {
            *v = glm::max(*v, glm::vec3(0.0f));
            if (ranged) *v = glm::min(*v, glm::vec3(prop.max));
        } else if (ranged) {
            *v = glm::clamp(*v, glm::vec3(prop.min), glm::vec3(prop.max));
        }
    }
    return value;
}

std::vector<std::pair<std::string, std::vector<size_t>>> sections(const std::vector<Prop>& props) {
    std::vector<std::pair<std::string, std::vector<size_t>>> out;
    for (size_t i = 0; i < props.size(); ++i) {
        auto it = std::find_if(out.begin(), out.end(), [&](const auto& s) { return s.first == props[i].section; });
        if (it == out.end()) {
            out.push_back({ props[i].section, {} });
            it = out.end() - 1;
        }
        it->second.push_back(i);
    }
    return out;
}

bool apply(const Prop& prop, const PropValue& value) {
    if (!prop.set) return false;
    prop.set(clampValue(prop, value));
    return true;
}

PropValue propValue(const parts::FieldDesc& field, const parts::Value& value) {
    using parts::FieldType;
    if (field.type == FieldType::Enum) {
        const auto* word = std::get_if<std::string>(&value);
        const auto at = word ? std::find(field.options.begin(), field.options.end(), *word) : field.options.end();
        return int(at == field.options.end() ? 0 : at - field.options.begin());
    }
    if (const auto* b = std::get_if<bool>(&value)) return *b;
    if (const auto* i = std::get_if<int64_t>(&value)) return field.type == FieldType::Float ? PropValue(float(*i)) : PropValue(int(*i));
    if (const auto* d = std::get_if<double>(&value)) return field.type == FieldType::Int ? PropValue(int(std::lround(*d))) : PropValue(float(*d));
    if (const auto* v = std::get_if<glm::vec3>(&value)) return *v;
    return std::get<std::string>(value);
}

parts::Value partValue(const parts::FieldDesc& field, const PropValue& value) {
    if (field.type == parts::FieldType::Enum) {
        if (const auto* i = std::get_if<int>(&value); i && *i >= 0 && size_t(*i) < field.options.size()) return field.options[size_t(*i)];
    }
    if (const auto* b = std::get_if<bool>(&value)) return *b;
    if (const auto* i = std::get_if<int>(&value)) return int64_t(*i);
    if (const auto* f = std::get_if<float>(&value)) return double(*f);
    if (const auto* v = std::get_if<glm::vec3>(&value)) return *v;
    return std::get<std::string>(value);
}

Prop fieldProp(const parts::FieldDesc& field, const std::string& section, std::function<PropValue()> get,
               std::function<void(const PropValue&)> set, const std::string& kept) {
    using parts::FieldType;
    Prop p;
    p.section = field.group.empty() ? section : field.group;
    p.name = field.label.empty() ? field.name : field.label;
    p.tip = field.tip;
    p.unit = field.unit;
    p.min = float(field.min);
    p.max = float(field.max);
    p.get = std::move(get);
    p.set = std::move(set);
    p.kept = kept;
    switch (field.type) {
    case FieldType::Bool: p.kind = PropKind::Bool; break;
    case FieldType::Int: p.kind = PropKind::Int; break;
    case FieldType::Float: p.kind = field.unit == "deg" ? PropKind::Angle : PropKind::Float; break;
    case FieldType::String: p.kind = PropKind::Text; break;
    case FieldType::Vec3: p.kind = field.unit == "dir" ? PropKind::Direction : PropKind::Vec3; break;
    case FieldType::Colour: p.kind = field.max > 1.0 ? PropKind::ColourHdr : PropKind::Colour; break;
    case FieldType::Enum:
        p.kind = PropKind::Choice;
        p.choices = field.options;
        break;
    }
    if (p.kind == PropKind::Angle || p.kind == PropKind::Direction) p.unit.clear(); // an Angle says deg itself; a direction has none
    if (p.kind == PropKind::Colour) p.min = p.max = 0.0f;                         // a colour keeps to 0..1 by its kind
    // A pixel of dragging: the field's own step, else a 500th of its range, else a hundredth.
    p.speed = field.step > 0.0 ? float(field.step) : field.max > field.min ? float((field.max - field.min) / 500.0) : 0.01f;
    const bool place = field.type == FieldType::Vec3 && field.unit == "m"; // a place has no default to go back to
    if (!place) p.reset = propValue(field, field.def);
    return p;
}

} // namespace khy::editor
