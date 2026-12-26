# khy/ModelFaceCut.h

Cutting faces out of a model's material into a material of their own (a car's windows painted into the body's atlas): the faces whose texture corners all lie in a rectangle of the atlas (and, when given, whose middle is in a box in the model's space) move to a new mesh part with a new material, a copy of the one they came from under a new name. That material can then be drawn see-through (ModelModule::setMaterialAlpha, Lua models.materialAlpha), so the window shows what is behind it. The model file is never written: the cut is made as the model loads, from the game's model_cuts.json:

- `struct ModelFaceCut`: One cut: the faces of `from` with their UVs in a rectangle (and middle in the box, when given) become `name`.
- `class ModelFaceCuts`: Every cut of a game: model name (as model_materials.json names it) -> its cuts.
- `bool fromJson(const nlohmann::json& j, std::string* error = nullptr)`: From data (the model_cuts.json format above); false with `error` (and nothing taken) when it is wrong.
- `std::vector<ModelFaceCut> forModel(const std::string& model) const`: The cuts of a model: an entry whose name equals `model`, or that `model` ends with.
- `bool empty() const`: no cuts for any model
- `class CutPictures`: The atlas pictures plain cuts read their swatch from: the last one decoded is kept until this goes (one model's cuts read one atlas, decoded once).
- `std::optional<glm::vec3> colourAt(const std::string& file, glm::vec2 uv)`: The colour at `uv` of the picture `file` (0..1 as the file has it, the space of a material's base colour); nullopt when it can't be read.
- `int cutFaces(ModelData& data, const ModelFaceCut& cut, CutPictures* pictures = nullptr)`: Makes the cut in `data`: how many faces moved (0: none matched, or no material `from`). A morphing part is left alone. The new material is added once (a second cut with the same name adds to it). A plain cut reads its swatch through `pictures` (none given: one of its own); a picture that can't be read leaves it white.
- `struct UvCell`: One cell of the atlas a material's faces use (probeUvCells): faces whose texture middle falls in it.
- `std::vector<UvCell> probeUvCells(const ModelData& data, int cells = 32)`: The cells of a `cells` x `cells` grid over 0..1 the model's faces fall in, most faces first.
