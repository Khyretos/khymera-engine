#pragma once
// Cutting faces out of a model's material into a material of their own (a car's windows painted into the body's
// atlas): the faces whose texture corners all lie in a rectangle of the atlas (and, when given, whose middle is in a
// box in the model's space) move to a new mesh part with a new material, a copy of the one they came from under a
// new name. That material can then be drawn see-through (ModelModule::setMaterialAlpha, Lua models.materialAlpha),
// so the window shows what is behind it. The model file is never written: the cut is made as the model loads, from
// the game's model_cuts.json:
//
//   { "POLYGON_Construction/SK_Veh_Pickup_01": [
//       { "from": "PolygonConstruction_Texture_01_A", "name": "Window", "uv": [0.52, 0.10, 0.56, 0.14] } ] }
//
//   "box": [[x0, y0, z0], [x1, y1, z1]] (optional) keeps the cut to that part of the model (metres, model space).
//   "plain": true (optional) drops the new material's textures, so models.color paints it one flat colour (a team's
//   vehicle in its team colour: a colour multiplied into the atlas's own paint reads muddy).
//
// probeUvCells lists where a material's faces sit on the atlas, to find the window's rectangle without the file
// (KHY_UV_PROBE=<part of the model's name> logs it as the model loads).
// Learned from (ideas only): Unity's and Godot's submesh-per-material import, and selecting faces by UV island in
// Blender's UV editor.
#include "khy/ModelAsset.h"

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <map>
#include <string>
#include <vector>

namespace khy {

struct ModelFaceCut {
    std::string from;                        // the material the faces are in now (its name)
    std::string name;                        // the new material's name
    glm::vec2 uvMin{ 0.0f }, uvMax{ 0.0f };  // every corner's texture coordinate inside (v as the file has it)
    bool hasBox = false;
    glm::vec3 boxMin{ 0.0f }, boxMax{ 0.0f }; // the face's middle inside (model space; skinned parts: the mesh's space)
    bool plain = false; // the new material without its texture: a flat colour (white until models.color paints it)
};

// Every cut of a game: model name (as model_materials.json names it) -> its cuts.
class ModelFaceCuts {
public:
    // From data (the model_cuts.json format above); false with `error` (and nothing taken) when it is wrong.
    bool fromJson(const nlohmann::json& j, std::string* error = nullptr);
    // The cuts of a model: an entry whose name equals `model`, or that `model` ends with.
    std::vector<ModelFaceCut> forModel(const std::string& model) const;
    bool empty() const { return m_all.empty(); }

private:
    std::map<std::string, std::vector<ModelFaceCut>> m_all;
};

// Makes the cut in `data`: how many faces moved (0: none matched, or no material `from`). A morphing part is left
// alone. The new material is added once (a second cut with the same name adds to it).
int cutFaces(ModelData& data, const ModelFaceCut& cut);

// One cell of the atlas a material's faces use (probeUvCells): faces whose texture middle falls in it.
struct UvCell {
    uint32_t material = 0;
    glm::vec2 uvMin{ 0.0f }, uvMax{ 0.0f }; // the corners' extent of those faces
    int faces = 0;
    glm::vec3 boxMin{ 0.0f }, boxMax{ 0.0f }; // where they are on the model
    glm::vec3 normal{ 0.0f };                 // their mean facing
};
// The cells of a `cells` x `cells` grid over 0..1 the model's faces fall in, most faces first.
std::vector<UvCell> probeUvCells(const ModelData& data, int cells = 32);

} // namespace khy
