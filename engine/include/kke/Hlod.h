#pragma once

#include "kke/MeshLod.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace kke {

// Hierarchical level of detail for a streamed world (task 72b, docs/SCENES.md "HLOD"): what Unreal's World Partition calls
// an HLOD. When a cell is too far to be loaded as it is, a single cheap stand-in for everything in it is drawn instead.
// It is made by baking: every model the cell holds, placed where it stands, is merged into one mesh (parts that share a
// material become one part), then simplified with meshoptimizer (MeshLod.h).
//
//   std::vector<kke::HlodItem> items = { { &wall, placement1 }, { &tower, placement2 } };
//   kke::HlodResult far = kke::hlodBake(items, { .ratio = 0.1f });   // far.model is the stand-in
//   kke::hlodWriteObj(far.model, "hlod/tile_3_2.obj");

// One thing a cell holds: a model and where it stands (its matrix, in the world).
struct HlodItem {
    const ModelData* model = nullptr;
    glm::mat4 transform{1.0f};
};

// How the stand-in is made.
struct HlodOptions {
    float ratio = 0.1f;      // about this share of the merged triangles is kept (0..1)
    float maxError = 0.05f;  // the biggest shape change allowed, as a share of the mesh's size
    bool acrossSeams = true; // let collapses cross UV and normal seams (far away nobody sees the bleed)
    bool prune = true;       // drop small pieces once they would be smaller than the error
    // Bake the textures to colours: each material with an albedo texture gets that image's average colour times its base
    // colour and no texture, so a far stand-in costs no texture memory or sampling; parts that end up the same colour join.
    bool flatColours = false;
};

// What a bake made.
struct HlodResult {
    ModelData model;                      // the stand-in, in world coordinates
    size_t items = 0;                     // models merged
    size_t skipped = 0;                   // models left out: skinned, or no model
    size_t trianglesBefore = 0, trianglesAfter = 0;
    size_t partsBefore = 0, partsAfter = 0;
};

// Every item's meshes in one model: placed by its transform (normals follow), meshes with the same material joined into
// one part. Skinned models are left out (a stand-in does not move). `skipped` (optional) counts them.
ModelData hlodMerge(std::span<const HlodItem> items, size_t* skipped = nullptr);

// The average colour of an image file (linear 0..1, alpha ignored); false when it cannot be read.
bool averageImageColour(const std::filesystem::path& file, glm::vec3& out);

// Merges and simplifies: the stand-in for a cell.
HlodResult hlodBake(std::span<const HlodItem> items, const HlodOptions& options = {});

// Writes a model as Wavefront OBJ with a .mtl beside it (colour and albedo texture per material), which loadModel reads
// back. False with `error` set when it cannot.
bool hlodWriteObj(const ModelData& model, const std::filesystem::path& file, std::string* error = nullptr);

} // namespace kke
