#pragma once
// ShapeCook: a model's collision made from its own mesh in one step, with nobody typing a box (G816, SHAPE-2 of the Kontact report;
// research/contact-theory.md). A crane, a tipper or a digger gets parts that follow its real faces, the same on every device.
//
//   1. Split: the model's pieces are its islands of connected triangles (corners at one place to 0.1 mm join).
//   2. Structure or attachment: a piece named like one (stairs, ladder, rail, step, gate, door) or small against the main piece
//      (under attachShare of its box) and sticking out of the main piece's box is an attachment: it keeps a part of its own and is
//      never merged (the crane's stairs stay a ramp to walk up; stacking faces ignore them).
//   3. Simplest shape per piece: a box (its own turned box, from the spread of its corners) when that box is its convex wrap (no
//      corner more than boxSlack outside it), else the convex wrap of at most hullCorners corners.
//      A hollow piece (one island round an empty middle: a tipper's tray, a skip) whose shape would stick out past maxError is
//      filled on its own voxel grid and cut into boxes of its solid voxels (floor and walls), each shrunk onto its faces.
//   4. Merge: two structure parts become one wrap when the wrap round both sticks out no more than maxError past the real faces;
//      past maxParts the pairs that add least are merged anyway (and the error says so).
//   5. Measure: each part's surface is sampled and each sample's distance to the model's real faces taken where it is outside
//      them (inside is a SolidGrid fill of the whole model, so open Synty meshes work): `out`, how far the collision sticks out.
//      The real faces' corners are tested against their part: `in`, how far the model sticks out of its collision. This is the
//      distance Kontact's map stores on a grid, taken exactly (a 20 m crane's map at 128 cells is 16 cm a cell).
//
//     khy::shapecook::Result r = khy::shapecook::cookModel(model);   // r.parts, r.worstOut (m), r.ms
//
// Pure maths (no physics, no renderer), the same result on every machine (tests/test_shape_cook.cpp).
#include "khy/ShapeFit.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace khy {
struct ModelData;
class SolidGrid;
}

namespace khy::shapecook {

// What cook() is asked for.
struct Options {
    float maxError = 0.02f;   // m a merged part may stick out past the real faces
    int maxParts = 16;        // parts at most (attachments count)
    float attachShare = 0.15f; // a piece under this share of the main piece's box volume, sticking out of its box, is an attachment
    int hullCorners = 24;     // corners a convex wrap keeps at most
    float boxSlack = 0.005f;  // m: a piece is its own box when no corner of that box is further than this outside its wrap
    int samples = 600;        // points sampled over each part's surface to measure it
};

// One collision part.
struct Part {
    shapefit::Frustum shape;  // a box (no points: centre, rotation, half) or a convex wrap (points and planes)
    bool attachment = false;  // stairs, a rail, a ladder: its own part, never merged
    std::string name;         // the mesh name it came from (its first triangle's)
    std::vector<int> pieces;  // the islands it holds
    size_t triangles = 0;     // the model's triangles it stands for
    float out = 0.0f;         // m: the deepest its surface sticks out past the real faces
    float in = 0.0f;          // m: the deepest a real corner of its pieces sticks out of it
    // True when it is a box (else a convex wrap).
    [[nodiscard]] bool box() const { return shape.points.empty(); }
};

// What cook() made, and how well.
struct Result {
    std::vector<Part> parts;
    size_t pieces = 0;        // islands found
    size_t attachments = 0;   // parts that are attachments
    size_t boxes = 0, wraps = 0;
    float worstOut = 0.0f;    // m: the most any part sticks out past the real faces
    float worstIn = 0.0f;     // m: the most the real faces stick out of the parts
    double ms = 0.0;          // time the cook took
};

// Cooks a triangle mesh (three indices a triangle); triangleNames (one per triangle, or empty) names what each came from.
[[nodiscard]] Result cook(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices,
                          const std::vector<std::string>& triangleNames, const Options& options = {});
// cook() over a loaded model's meshes (skinned ones in their bind pose), in its own space, each triangle named by its mesh.
[[nodiscard]] Result cookModel(const khy::ModelData& model, const Options& options = {});
// True for a name that says attachment: stair, ladder, rail, step, gate, door (any case, anywhere in the name).
[[nodiscard]] bool attachmentName(const std::string& name);
// How far the real faces (points, indices) are from `p` where `p` is outside them, 0 inside: `inside` is the model's SolidGrid.
// floorY: the floor a piece built with closeBottom stands on (its lowest point); a point on it under the solid is 0, not the
// distance to the nearest wall. (Measures a part's surface; exposed for the tests.)
[[nodiscard]] float outsideBy(const glm::vec3& p, const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices,
                              const khy::SolidGrid& inside, float floorY = -1e30f);

} // namespace khy::shapecook
