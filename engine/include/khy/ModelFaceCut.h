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
//   "plain": true (optional) draws the new material as one flat colour, the swatch's own (the atlas at the rectangle's
//   middle), with no picture: a paint slot (khy/Paint.h, "Paint"/"Paint2"...) then shows the paint's colour as it is,
//   not multiplied by the atlas (G448). Its other maps go too. The picture is read once for all the plain cuts of a
//   load (CutPictures); one that can't be read leaves it white.
//
// probeUvCells lists where a material's faces sit on the atlas, to find the window's rectangle without the file
// (KHY_UV_PROBE=<part of the model's name> logs it as the model loads).
// Learned from: Unity's and Godot's submesh-per-material import, and selecting faces by UV island in Blender's UV
// editor. Credit: idea only (nothing copied).
#include "khy/ModelAsset.h"

#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// One cut: the faces of `from` with their UVs in a rectangle (and middle in the box, when given) become `name`.
struct ModelFaceCut {
    std::string from;                        // the material the faces are in now (its name)
    std::string name;                        // the new material's name
    glm::vec2 uvMin{ 0.0f }, uvMax{ 0.0f };  // every corner's texture coordinate inside (v as the file has it)
    bool hasBox = false;
    glm::vec3 boxMin{ 0.0f }, boxMax{ 0.0f }; // the face's middle inside (model space; skinned parts: the mesh's space)
    bool plain = false;                       // the new material: the swatch's flat colour, no picture
};

// Every cut of a game: model name (as model_materials.json names it) -> its cuts.
class ModelFaceCuts {
public:
    // From data (the model_cuts.json format above); false with `error` (and nothing taken) when it is wrong.
    bool fromJson(const nlohmann::json& j, std::string* error = nullptr);
    // The cuts of a model: an entry whose name equals `model`, or that `model` ends with.
    std::vector<ModelFaceCut> forModel(const std::string& model) const;
    bool empty() const { return m_all.empty(); } // no cuts for any model

private:
    std::map<std::string, std::vector<ModelFaceCut>> m_all;
};

// The atlas pictures plain cuts read their swatch from: the last one decoded is kept until this goes (one model's
// cuts read one atlas, decoded once).
class CutPictures {
public:
    CutPictures() = default;
    CutPictures(const CutPictures&) = delete;
    CutPictures& operator=(const CutPictures&) = delete;
    ~CutPictures();
    // The colour at `uv` of the picture `file` (0..1 as the file has it, the space of a material's base colour); nullopt when it can't be read.
    std::optional<glm::vec3> colourAt(const std::string& file, glm::vec2 uv);

private:
    std::string m_file;
    unsigned char* m_pixels = nullptr;
    int m_width = 0, m_height = 0;
};

// Makes the cut in `data`: how many faces moved (0: none matched, or no material `from`). A morphing part is left
// alone. The new material is added once (a second cut with the same name adds to it). A plain cut reads its swatch
// through `pictures` (none given: one of its own); a picture that can't be read leaves it white.
int cutFaces(ModelData& data, const ModelFaceCut& cut, CutPictures* pictures = nullptr);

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
