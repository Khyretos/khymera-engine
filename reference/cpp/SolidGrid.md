# khy/SolidGrid.h

SolidGrid: what is inside a mesh, for any mesh, closed or not (G815, SHAPE-1 of the Kontact report). The simple-shape fit (ShapeFit) and the distance map (DistanceMap) both counted surfaces along rays, which needs a closed mesh: most Synty pieces are open (a crate without its underside, a rail that is one sheet) or made of parts pushed through each other, and gave no parts or a map that was wrong inside.

- `class SolidGrid`: A voxel grid round a mesh, each voxel outside, on a face or shut in by the faces (see above).
- `enum State : uint8_t`: What a voxel is: reached from outside, crossed by a face, or shut in by the faces.
- `static SolidGrid build(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float cell, int closeGaps = 0, int maxCells = 160, bool closeBottom = false)`: Fills a mesh (three indices a triangle) on voxels `cell` m wide, with one free voxel all round. closeGaps: holes up to that many voxels wide are closed too (the shell is grown by that much before the fill and the outside grown back after). At most maxCells voxels along the longest side (the cell is widened to keep to it). Empty when there are no faces. closeBottom: the mesh stands on a floor at its lowest point (-y), which shuts what is open underneath: a Synty crate or a car body without its underside is solid, while a skip or a bucket open at the top stays hollow.
- `bool empty() const`: True when nothing was built.
- `State at(const glm::vec3& p) const`: The state of the voxel holding `p` (outside the grid: Outside).
- `State at(int x, int y, int z) const`: The state of voxel (x, y, z).
- `glm::ivec3 size() const`: Voxels along each axis.
- `float cell() const`: The width of a voxel, m.
- `glm::vec3 origin() const`: The lowest corner of the grid.
- `glm::vec3 centre(int x, int y, int z) const`: The middle of voxel (x, y, z).
- `size_t count(State s) const`: Voxels shut in (Inside), crossed by a face (Shell).
- `float volume() const`: The solid's volume (m^3): the shut-in voxels and half the shell's (the faces run through their middle on average).
- `static bool watertight(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices)`: True when the mesh is closed by where its corners are (each edge shared by an even number of faces, two per closed piece, once corners at the same place to 0.1 mm are counted as one): a mesh split per face for flat shading is closed, an open crate is not.
- `static size_t pieces(const std::vector<uint32_t>& indices, size_t pointCount)`: How many separate pieces the faces make (joined by shared corner indices). More than one closed piece may be pushed through another, where counting faces along a ray calls their overlap outside: such a mesh is filled from the outside too.
