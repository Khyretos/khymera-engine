#pragma once

// Task 156f: walls that read as one surface. Kees 2026-11-15: "you can see seams between placed walls".
// Each kit wall piece (POLYGON Shops, Office) maps its tiling brick or plaster on its own, so the
// pattern starts again at every 2.5 m joint and every 3 m storey. Here the tiling surfaces of a piece
// get their UVs again from where they are in the piece (a box mapping by each face's direction), at
// the image's own scale rounded so a whole number of repeats fits the kit's module along a wall and
// its storey up it: placed edge to edge on the grid, the pieces then continue each other's pattern.
// The atlas-mapped parts (window frames, doors, trims) keep their UVs. Learned from triplanar / box
// mapping as used for modular kits (e.g. GPU Gems 3 ch. 1's terrain texturing), written anew.

#include "kke/ModelAsset.h"

#include <functional>

namespace kke_crowd {

struct ContinuousUvResult {
    int surfaces = 0;          // materials remapped
    glm::vec2 tile{ 0.0f };    // metres per repeat chosen (along, up), of the last one
};

// `tiles`: whether a material is a tiling surface (not the atlas). `run`: the piece's length along its
// x once placed (the kit fit scales x to kKitModule; the UVs follow the placed size); `height` its
// storey. The image's scale is measured from the file's own UVs on those surfaces.
ContinuousUvResult continuousUvs(kke::ModelData& model, const std::function<bool(const kke::ModelMaterial&)>& tiles, float run, float height);

} // namespace kke_crowd
