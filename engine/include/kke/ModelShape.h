#pragma once

// Where things sit on a model, measured from its vertices rather than its
// box (task 133h). A box says where a model ends, not where its parts are:
// a wall torch's box is centred between the bracket and the torch, so a
// flame put on the box's middle floats beside the torch head; a floor
// tile's box ends at its highest pebble, not at the face you walk on.
//
// Static meshes only (skinned ones are in their bind space); a model with
// none falls back to its box. Everything here is in model space.

#include "kke/ModelAsset.h"

#include <glm/vec3.hpp>

namespace kke {

// The middle of the model's vertices whose height lies between `from` and
// `to` (fractions of the box's height, 0 = its bottom, 1 = its top): the
// head of a torch is centreAt(d, 0.9, 1), its handle at a third up is
// centreAt(d, 0.28, 0.38). Each vertex counts once per mesh. If no vertex
// lies in the band, the box's middle at the band's middle height.
glm::vec3 modelCentreAt(const ModelData& d, float from, float to);

// The height of the face you stand on: of the area of every upward-facing
// triangle (normal within ~45 degrees of up), the height half of it lies
// below. A flat tile gives its top; a tile of rounded flagstones gives the
// height of the stones' faces, not the highest pebble or the grout lines.
// Without upward faces, the box's top.
float modelWalkTop(const ModelData& d);

} // namespace kke
