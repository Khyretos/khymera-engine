// Credit: see khy/ModelMaterialOverrides.h.
#include "khy/ModelMaterialOverrides.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

constexpr const char* kFields[] = { "color", "metallic", "roughness", "emissive", "albedo", "normal", "roughness_map", "metallic_map",
                                    "emissive_map", "alpha_test", "opaque" };

bool readVec(const nlohmann::json& j, glm::vec3& out) {
    if (!j.is_array() || j.size() != 3) return false;
    for (int k = 0; k < 3; ++k) {
        if (!j[size_t(k)].is_number()) return false;
        out[k] = j[size_t(k)].get<float>();
    }
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

nlohmann::json vecJson(const glm::vec3& v) {
    auto r = [](float x) { return std::round(double(x) * 10000.0) / 10000.0; }; // 0.8, not 0.800000011920929
    return nlohmann::json::array({ r(v.x), r(v.y), r(v.z) });
}

} // namespace

bool ModelMaterialOverride::empty() const {
    return !color && !metallic && !roughness && !emissive && !albedo && !normal && !roughnessMap && !metallicMap && !emissiveMap && !alphaTest &&
           !opaque;
}

void ModelMaterialOverride::applyTo(ModelMaterial& m, const std::function<std::string(const std::string&)>& resolve) const {
    auto file = [&resolve](const std::string& stored) { return stored.empty() || !resolve ? stored : resolve(stored); };
    if (color) m.baseColor = glm::clamp(*color, glm::vec3(0.0f), glm::vec3(1.0f));
    if (metallic) m.metallic = std::clamp(*metallic, 0.0f, 1.0f);
    if (roughness) m.roughness = std::clamp(*roughness, 0.0f, 1.0f);
    if (emissive) m.emissive = glm::max(*emissive, glm::vec3(0.0f));
    if (albedo) m.albedoTexture = file(*albedo);
    if (normal) m.normalTexture = file(*normal);
    if (roughnessMap) m.roughnessTexture = file(*roughnessMap);
    if (metallicMap) m.metallicTexture = file(*metallicMap);
    if (emissiveMap) m.emissiveTexture = file(*emissiveMap);
    if (alphaTest) m.alphaTest = *alphaTest;
    if (opaque) m.opaque = *opaque;
}

const ModelMaterialOverride* ModelMaterialOverrides::find(const std::string& model, const std::string& material) const {
    const auto m = m_all.find(model);
    if (m == m_all.end()) return nullptr;
    const auto o = m->second.find(material);
    return o == m->second.end() ? nullptr : &o->second;
}

void ModelMaterialOverrides::set(const std::string& model, const std::string& material, const ModelMaterialOverride& o) {
    if (o.empty()) {
        if (auto m = m_all.find(model); m != m_all.end()) {
            m->second.erase(material);
            if (m->second.empty()) m_all.erase(m);
        }
        return;
    }
    m_all[model][material] = o;
}

int ModelMaterialOverrides::apply(const std::string& model, std::vector<ModelMaterial>& materials,
                                  const std::function<std::string(const std::string&)>& resolve) const {
    const auto m = m_all.find(model);
    if (m == m_all.end()) return 0;
    int changed = 0;
    for (ModelMaterial& mat : materials)
        if (const auto o = m->second.find(mat.name); o != m->second.end()) {
            o->second.applyTo(mat, resolve);
            ++changed;
        }
    return changed;
}

std::vector<std::string> ModelMaterialOverrides::models() const {
    std::vector<std::string> out;
    out.reserve(m_all.size());
    for (const auto& [model, _] : m_all) out.push_back(model);
    return out;
}

bool ModelMaterialOverrides::fromJson(const nlohmann::json& j, std::string* error) try {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!j.is_object()) return fail("model materials are an object: { \"model path\": { \"material name\": { ... } } }");
    std::map<std::string, std::map<std::string, ModelMaterialOverride>> all;
    for (auto m = j.begin(); m != j.end(); ++m) {
        if (!m->is_object()) return fail("\"" + m.key() + "\": not an object of materials");
        for (auto it = m->begin(); it != m->end(); ++it) {
            const std::string where = "\"" + m.key() + "\" material \"" + it.key() + "\"";
            if (!it->is_object()) return fail(where + ": not an object");
            ModelMaterialOverride o;
            for (auto f = it->begin(); f != it->end(); ++f) {
                const std::string& k = f.key();
                if (std::find(std::begin(kFields), std::end(kFields), k) == std::end(kFields))
                    return fail(where + ": unknown field \"" + k + "\" (color, metallic, roughness, emissive, albedo, normal, roughness_map, "
                                                                   "metallic_map, emissive_map, alpha_test, opaque)");
                glm::vec3 v(0.0f);
                if (k == "color" || k == "emissive") {
                    if (!readVec(*f, v)) return fail(where + ": \"" + k + "\" is three numbers [r, g, b]");
                    (k == "color" ? o.color : o.emissive) = v;
                } else if (k == "metallic" || k == "roughness") {
                    if (!f->is_number()) return fail(where + ": \"" + k + "\" is a number 0..1");
                    (k == "metallic" ? o.metallic : o.roughness) = std::clamp(f->get<float>(), 0.0f, 1.0f);
                } else if (k == "alpha_test" || k == "opaque") {
                    if (!f->is_boolean()) return fail(where + ": \"" + k + "\" is true or false");
                    (k == "alpha_test" ? o.alphaTest : o.opaque) = f->get<bool>();
                } else {
                    if (!f->is_string()) return fail(where + ": \"" + k + "\" is a texture's path (\"\" takes the map off)");
                    std::optional<std::string>& slot = k == "albedo" ? o.albedo : k == "normal" ? o.normal : k == "roughness_map" ? o.roughnessMap
                                                                                 : k == "metallic_map" ? o.metallicMap : o.emissiveMap;
                    slot = f->get<std::string>();
                }
            }
            if (!o.empty()) all[m.key()][it.key()] = o;
        }
    }
    m_all = std::move(all);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

nlohmann::json ModelMaterialOverrides::toJson() const {
    nlohmann::json out = nlohmann::json::object();
    for (const auto& [model, materials] : m_all)
        for (const auto& [name, o] : materials) {
            nlohmann::json j = nlohmann::json::object();
            if (o.color) j["color"] = vecJson(*o.color);
            if (o.metallic) j["metallic"] = std::round(double(*o.metallic) * 10000.0) / 10000.0;
            if (o.roughness) j["roughness"] = std::round(double(*o.roughness) * 10000.0) / 10000.0;
            if (o.emissive) j["emissive"] = vecJson(*o.emissive);
            if (o.albedo) j["albedo"] = *o.albedo;
            if (o.normal) j["normal"] = *o.normal;
            if (o.roughnessMap) j["roughness_map"] = *o.roughnessMap;
            if (o.metallicMap) j["metallic_map"] = *o.metallicMap;
            if (o.emissiveMap) j["emissive_map"] = *o.emissiveMap;
            if (o.alphaTest) j["alpha_test"] = *o.alphaTest;
            if (o.opaque) j["opaque"] = *o.opaque;
            out[model][name] = std::move(j);
        }
    return out;
}

} // namespace khy
