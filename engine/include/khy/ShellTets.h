#pragma once
// ShellTets: a hollow thing's wall as tetrahedra, cut into flat pieces along its surface (a cardboard box, a vase, a
// plastic barrel), for khy::makeRigidFracture. Physics research 8.2: shell fracture is a pattern on the surface pushed
// through the wall, not a block of voxels (whose 3 cm steps showed on cardboard as slats).
//
// The surface is cut into small triangles (about a third of a piece wide), each pushed inward by the wall thickness
// along the surface's normal into a prism of three tets (split the same way on both sides of every shared face, after
// Dompierre, Labbe, Vallet and Camarero 1999, "How to Subdivide Pyramids, Prisms and Hexahedra into Tetrahedra",
// 8th International Meshing Roundtable, https://dblp1.uni-trier.de/rec/conf/imr/DompierreLVC99.html), so neighbours
// share faces and makeRigidFracture bonds them.
// The pieces are Voronoi cells on the surface: seeds spread by farthest-point sampling, each small triangle to its
// nearest seed, borders smoothed so they don't zig-zag.
//
//   khy::ShellCut cut = khy::shellTets(points, indices, 0.005f, 0.15f, 60, 1);
//   auto fracture = khy::makeRigidFracture(cut.mesh, cut.chunkOfTet, 400.0f, 0.001f);
#include "khy/TetMeshAsset.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// A wall cut into pieces: its tets, which piece each is in, and how many pieces.
struct ShellCut {
    TetMeshData mesh;
    std::vector<uint32_t> chunkOfTet;
    size_t pieces = 0;
};

// The wall of the triangles (`indices` into `points`, outward-facing), `thickness` m thick inward, cut into pieces about
// `pieceSize` m across and at most `maxPieces` (at least 2). The same `seed`, the same pieces. Empty for no triangles.
ShellCut shellTets(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float thickness, float pieceSize,
                   size_t maxPieces, uint32_t seed);

} // namespace khy
