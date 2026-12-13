#pragma once

// HouseStatic (G430, Kees 2026-12-08: "every breakable building stays one cheap static mesh until a player is near or hits it"):
// the dormant look of a house: every piece of its walls, floors and roof as boxes merged into one model (one part a material
// kind), optionally simplified for a far view with khy::hlodBake (khy/Hlod.h). Pure CPU. The house kit's house at the origin
// is moved and turned to where the game puts it (a layout's lot: position and yaw about the vertical).
//
//   const khy::housekit::House h = khy::housekit::generate(params);
//   khy::HlodResult r = khy::housestatic::bake(h, { .ratio = 0.3f }, pos, yawRadians);
//   khy::hlodWriteObj(r.model, "dormant/lot1.obj");      // models.load("dormant/lot1.obj") in a game

#include "khy/HouseKit.h"
#include "khy/Hlod.h"

namespace khy::housestatic {

// How the static model is made.
struct Options {
    float ratio = 1.0f;       // share of the triangles kept (1 = every box face; 0.3 for a far stand-in); see HlodOptions::ratio
    bool dropHidden = true;   // leave out the box faces that face another box's face closely (inside walls, floors on walls)
};

// The house's pieces as one model in the house kit's space (no hlod simplification): a mesh for each kind of material.
ModelData model(const housekit::House& house, const Options& options = {});
// The model moved to `pos` (x, y, z) and turned `yaw` radians about the vertical (as khy::streetplan lots), simplified when
// options.ratio is under 1. The result's `model` is in town coordinates.
HlodResult bake(const housekit::House& house, const Options& options, const glm::vec3& pos, float yaw);

} // namespace khy::housestatic
