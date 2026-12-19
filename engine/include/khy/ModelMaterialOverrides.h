#pragma once
// A game's own changes to the materials inside its model files (the Material Editor, docs/EDITOR.md "The Material
// Editor"): colour, metallic, roughness, glow, the texture maps, alpha test and opaque, per model and material name,
// kept in model_materials.json in the game's folder. The model file itself is never written: the change is laid over
// the file's material when the model loads, and over a model already loaded at once (ModelModule::setModelMaterial).
//
//   khy::ModelMaterialOverride o;
//   o.color = glm::vec3(0.8f, 0.1f, 0.1f);
//   o.roughness = 0.3f;
//   overrides.set("models/crate.glb", "Wood", o);
//   overrides.apply("models/crate.glb", data.materials); // the file's materials, changed
//
// Learned from (ideas only, no code copied): Godot's external materials for an imported scene (the Import dock's
// "Use External", https://docs.godotengine.org/en/stable/tutorials/assets_pipeline/importing_3d_scenes/import_configuration.html)
// and Unity's material remapping on a model importer (https://docs.unity3d.com/Manual/FBXImporter-Materials.html):
// the source file stays as it came, the game keeps what it changed beside it, by material name.
#include "khy/ModelAsset.h"

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// What a game changed on one material; a field left unset keeps the file's value.
struct ModelMaterialOverride {
    std::optional<glm::vec3> color;     // base colour 0..1, as the model file gives it (ModelMaterial::baseColor)
    std::optional<float> metallic;      // 0..1
    std::optional<float> roughness;     // 0..1
    std::optional<glm::vec3> emissive;  // glow, linear, 0 or more
    // Texture maps: a path as the game stores it (inside the game or a pack folder, or absolute); "" takes the map off.
    std::optional<std::string> albedo, normal, roughnessMap, metallicMap, emissiveMap;
    std::optional<bool> alphaTest;      // the albedo's alpha cuts holes
    std::optional<bool> opaque;         // the albedo's alpha is not coverage

    bool empty() const;                 // nothing set: the material is as the file has it
    // `m` with this laid over it. `resolve` turns a stored map path into a file on this machine ("" when not found);
    // without one the path is used as it is.
    void applyTo(ModelMaterial& m, const std::function<std::string(const std::string&)>& resolve = {}) const;
};

// Every override of a game: model path (as the game names it) -> material name -> override.
class ModelMaterialOverrides {
public:
    // The override of one material, or null.
    const ModelMaterialOverride* find(const std::string& model, const std::string& material) const;
    // Sets (an empty one removes it).
    void set(const std::string& model, const std::string& material, const ModelMaterialOverride& o);
    // Lays the model's overrides over its materials (by name); how many changed.
    int apply(const std::string& model, std::vector<ModelMaterial>& materials,
              const std::function<std::string(const std::string&)>& resolve = {}) const;
    // The models that have any.
    std::vector<std::string> models() const;
    bool empty() const { return m_all.empty(); } // no model has any
    void clear() { m_all.clear(); }              // every override gone

    // From data (the model_materials.json format above); false with `error` (and nothing taken) when it is wrong.
    bool fromJson(const nlohmann::json& j, std::string* error = nullptr);
    nlohmann::json toJson() const; // the same format back

private:
    std::map<std::string, std::map<std::string, ModelMaterialOverride>> m_all;
};

} // namespace khy
