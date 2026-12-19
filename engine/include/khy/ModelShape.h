#pragma once

// Where things sit on a model, measured from its vertices rather than its
// box (task 133h). A box says where a model ends, not where its parts are:
// a wall torch's box is centred between the bracket and the torch, so a
// flame put on the box's middle floats beside the torch head; a floor
// tile's box ends at its highest pebble, not at the face you walk on.
//
// Static meshes only (skinned ones are in their bind space); a model with
// none falls back to its box. Everything here is in model space.

#include "khy/ModelAsset.h"

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <utility>
#include <vector>

namespace khy {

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

// How a hand holds a long thing (a torch, a stick) by its handle, task 133j.
// Most pieces stand upright in their file, but some lie on their side (a
// torch along z): measured by height, their "top" is the whole stick and
// the flame lands in the fist. When the model's longest side is clearly
// longer than its height (`lyingRatio` x), it is turned so that side points
// up, the wide end (the torch head, khy::findLongAxis) on top; otherwise
// it is used as it stands.
struct HeldShape {
    glm::mat4 grip{1.0f};   // model space: the handle at `grip` of the length, its y along the length
    glm::vec3 top{0.0f};    // model space: the middle of the head's end (the very top)
    // Model space: the middle of the head (the vertices of its top tenth): a basket torch's fire
    // burns here, in the basket, not on its rim (task 133k: a flame put on `top` floated above it).
    glm::vec3 head{0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f}; // model space: the direction held up (+y unless it lies)
    float length = 0.0f;    // along `up`, m
    bool turned = false;    // it lay on its side and was turned up
};
// Where a held model sits in a hand, from its shape.
HeldShape modelHeldShape(const ModelData& d, float grip, float lyingRatio = 1.5f);

// Which end of a long thing the hand holds, along model axis `axis` (0 x, 1 y, 2 z), task 202b:
// -1 the low end, +1 the high end, 0 can't tell. A cross guard (a slice much wider than the
// rest, with narrow slices on both sides: grip and blade) is near the handle's end; a head (a
// hammer's, an axe's, a torch's basket) at one end puts the handle at the other. The points
// version reads what it is given; the model version samples the triangles' edges (a low-poly grip
// has vertices only at its two ends). modelHeldShape uses it: a sword standing point down in its
// file is held by the hilt, not the blade.
int modelHandleEnd(const ModelData& d, int axis);
int modelHandleEnd(const std::vector<glm::vec3>& points, int axis); // the same from bare points

// `grip` (item space, +Y along the blade) turned about its +Y so that its +Z is the blade's thin
// side: the palm faces the flat, the edge leads (task 202b). A round or square item (its spread
// across the length under `flatRatio` x its thinnest) comes back as it was.
glm::mat4 bladeFacedGrip(const ModelData& item, const glm::mat4& grip, float flatRatio = 2.0f);

// What of a wall piece is the thing a hand carries, task 133k. A wall torch
// (POLYGON_Dungeon SM_Prop_Torch_Ornate_02) comes with its bracket and wall
// plate in the same file; held, they stick out of the fist as a block (in
// the hand camera's face) and pull the grip and flame off the stick.
//
// The model's pieces are its islands of connected triangles (vertices at
// the same place count as joined: hard edges split them in the file). The
// carried thing is the island at the very top (the torch head) and every
// island whose middle lies in its column: the cylinder round the torch's
// axis (from the head's middle down to the top island's foot when that
// island is the whole torch, so it follows a wall torch's lean; else
// straight down), as wide as the head (x `widen`, at least 3 cm). A wall
// plate, or a bracket arm reaching from the wall to the stick, has its
// middle outside and is dropped. A piece that is one island, or lies on its
// side, is left whole.
struct HeldTrim {
    bool trimmed = false;           // something was dropped; `model` holds the rest
    ModelData model;                // the carried part (bounds recomputed), when trimmed
    size_t islands = 0;             // islands in the piece
    size_t islandsDropped = 0;
    size_t trianglesDropped = 0;
    glm::vec3 droppedCentre{0.0f};  // model space: the middle of what was dropped
};
// How a held model should be trimmed, from its shape.
HeldTrim modelHeldTrim(const ModelData& d, float widen = 1.25f);

// A model's islands of connected triangles (vertices at the same place to 0.1 mm count as joined, as modelHeldTrim):
// a Synty building's planks, trims, roof sheets and hinges are each one (Kees 2026-11-29: "just add the nails and
// rebuild it piece by piece"). Each with its triangles (mesh, first index of the triangle), its bounds, the middle of
// its vertices, and its own box: the axes of its spread (a principal-axis fit, longest first) and its half sizes
// along them, so a tilted roof sheet is a thin box, not the fat box round it.
struct ModelIsland {
    std::vector<std::pair<uint32_t, uint32_t>> triangles; // (mesh, first index) of each triangle
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
    glm::vec3 centre{0.0f};       // the middle of its own box
    glm::mat3 axes{1.0f};         // columns: its box's axes, longest first (right-handed)
    glm::vec3 half{0.0f};         // half sizes along them
    glm::vec2 uv{0.0f};           // the middle of its texture coordinates (which swatch of an atlas it wears)
};
// The model's islands of connected triangles (shared corners join them; union-find), each with its own box: a building
// model's planks, posts and roof as the pieces to rebuild it from (models.islands, KD building.lua).
std::vector<ModelIsland> modelIslands(const ModelData& d);

} // namespace khy
