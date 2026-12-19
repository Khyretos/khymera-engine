#pragma once

#include "khy/MeshLod.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace khy {

// Hierarchical level of detail for a streamed world (task 72b, docs/SCENES.md "HLOD"): what Unreal's World Partition calls
// an HLOD. When a cell is too far to be loaded as it is, a single cheap stand-in for everything in it is drawn instead.
// It is made by baking: every model the cell holds, placed where it stands, is merged into one mesh (parts that share a
// material become one part), then simplified with meshoptimizer (MeshLod.h).
//
//   std::vector<khy::HlodItem> items = { { &wall, placement1 }, { &tower, placement2 } };
//   khy::HlodResult far = khy::hlodBake(items, { .ratio = 0.1f });   // far.model is the stand-in
//   khy::hlodWriteObj(far.model, "hlod/tile_3_2.obj");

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
    // G757, with flatColours: each triangle takes its texture's colour where its UVs sit (the centre of its three), not the
    // whole picture's average, so a palette-textured pack (Synty: one atlas of colour swatches per pack) keeps its walls,
    // roofs and windows apart instead of turning into one grey-beige slab. A triangle whose UVs span over half the picture
    // (a repeating texture) still gets the average. Colours are rounded to colourLevels steps per channel (sRGB) and the
    // parts kept to at most maxColours: the rarest colours go to the nearest kept one. false = the old one average per picture.
    bool texelColours = true;
    int colourLevels = 16;
    int maxColours = 24;
    // Bake the textures into ONE atlas picture (HlodResult::atlas): every opaque material's texture, scaled to atlasCell pixels square and
    // multiplied by its base colour, gets a cell, and all those parts become one part with one material, so a far stand-in costs one small
    // texture. A triangle whose picture repeats across it (UVs over several tiles) gets its cell's centre colour. Materials with alpha
    // cut-outs keep their own parts and textures. Ignored when flatColours is on.
    bool atlas = false;
    int atlasCell = 64;
};

// An RGBA picture (row 0 on top), 8 bits per channel, sRGB.
struct HlodImage {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    bool empty() const { return rgba.empty(); } // no picture (nothing was baked)
};

// What a bake made.
struct HlodResult {
    ModelData model;                      // the stand-in, in world coordinates
    size_t items = 0;                     // models merged
    size_t skipped = 0;                   // models left out: skinned, or no model
    size_t trianglesBefore = 0, trianglesAfter = 0;
    size_t partsBefore = 0, partsAfter = 0;
    HlodImage atlas;                      // the baked atlas (options.atlas); the model's atlas material has albedoTexture "@atlas" until hlodWriteAtlas
};

// Every item's meshes in one model: placed by its transform (normals follow), meshes with the same material joined into
// one part. Skinned models are left out (a stand-in does not move). `skipped` (optional) counts them.
ModelData hlodMerge(std::span<const HlodItem> items, size_t* skipped = nullptr);

// The average colour of an image file (linear 0..1, alpha ignored); false when it cannot be read.
bool averageImageColour(const std::filesystem::path& file, glm::vec3& out);

// Merges and simplifies: the stand-in for a cell.
HlodResult hlodBake(std::span<const HlodItem> items, const HlodOptions& options = {});

// Writes the atlas as a PNG and points the model's atlas material at it (so hlodWriteObj and a preview use the file). False with `error` set.
bool hlodWriteAtlas(HlodResult& result, const std::filesystem::path& png, std::string* error = nullptr);

// Writes a model as Wavefront OBJ with a .mtl beside it (colour and albedo texture per material), which loadModel reads
// back. False with `error` set when it cannot.
bool hlodWriteObj(const ModelData& model, const std::filesystem::path& file, std::string* error = nullptr);

} // namespace khy
