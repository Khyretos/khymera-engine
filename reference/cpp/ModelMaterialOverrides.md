# khy/ModelMaterialOverrides.h

A game's own changes to the materials inside its model files (the Material Editor, docs/EDITOR.md "The Material Editor"): colour, metallic, roughness, glow, the texture maps, alpha test and opaque, per model and material name, kept in model_materials.json in the game's folder. The model file itself is never written: the change is laid over the file's material when the model loads, and over a model already loaded at once (ModelModule::setModelMaterial).

- `struct ModelMaterialOverride`: What a game changed on one material; a field left unset keeps the file's value.
- `bool empty() const`: nothing set: the material is as the file has it
- `void applyTo(ModelMaterial& m, const std::function<std::string(const std::string&)>& resolve = {}) const`: `m` with this laid over it. `resolve` turns a stored map path into a file on this machine ("" when not found); without one the path is used as it is.
- `class ModelMaterialOverrides`: Every override of a game: model path (as the game names it) -> material name -> override.
- `const ModelMaterialOverride* find(const std::string& model, const std::string& material) const`: The override of one material, or null.
- `void set(const std::string& model, const std::string& material, const ModelMaterialOverride& o)`: Sets (an empty one removes it).
- `int apply(const std::string& model, std::vector<ModelMaterial>& materials, const std::function<std::string(const std::string&)>& resolve = {}) const`: Lays the model's overrides over its materials (by name); how many changed.
- `std::vector<std::string> models() const`: The models that have any.
- `bool empty() const`: no model has any
- `void clear()`: every override gone
- `bool fromJson(const nlohmann::json& j, std::string* error = nullptr)`: From data (the model_materials.json format above); false with `error` (and nothing taken) when it is wrong.
- `nlohmann::json toJson() const`: the same format back
