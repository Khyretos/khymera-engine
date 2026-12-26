# khy/ShellTets.h

ShellTets: a hollow thing's wall as tetrahedra, cut into flat pieces along its surface (a cardboard box, a vase, a plastic barrel), for khy::makeRigidFracture. Physics research 8.2: shell fracture is a pattern on the surface pushed through the wall, not a block of voxels (whose 3 cm steps showed on cardboard as slats).

- `struct ShellCut`: A wall cut into pieces: its tets, which piece each is in, and how many pieces.
- `ShellCut shellTets(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float thickness, float pieceSize, size_t maxPieces, uint32_t seed)`: The wall of the triangles (`indices` into `points`, outward-facing), `thickness` m thick inward, cut into pieces about `pieceSize` m across and at most `maxPieces` (at least 2). The same `seed`, the same pieces. Empty for no triangles.
