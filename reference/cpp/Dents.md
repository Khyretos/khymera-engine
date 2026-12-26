# khy/Dents.h

Dents: a mesh that bends where it's hit and stays bent (steel plates, car panels, a bin lid), without a soft-body solver.

- `bool pushVertices(std::vector<glm::vec3>& vertices, const std::vector<glm::vec3>& made, const glm::vec3& point, const glm::vec3& direction, float depth, float radius, float maxDepth)`: The same bending for meshes a game keeps itself (a plane's skin, a ship's hull, with the vertices as they were made beside them): pushes the vertices within `radius` of `point` along `direction` by up to `depth`, most at the middle, never more than `maxDepth` from where they were made. True when any moved.
- `void bentNormals(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, std::vector<glm::vec3>& normals)`: Normals again after a push: each triangle's normal added to its corners, weighted by its area; a vertex no triangle reaches keeps its old one.
- `class Dents`: A mesh that bends where it is hit and stays bent.
- `static Dents box(const glm::vec3& size, int segments)`: A box of `size` (centred) whose faces are cut into squares about max(size) / segments wide, so it has vertices to bend.
- `float dent(const glm::vec3& point, const glm::vec3& direction, float radius, float depth)`: Pushes the surface near `point` along `direction` (unit) by up to `depth`, fading to nothing at `radius`. Returns how far the most moved vertex went this time.
- `float fold(const glm::vec3& point, const glm::vec3& direction, const glm::vec3& along, float width, float depth)`: Folds it: everything within `width` of the line through `point` along `along` moves along `direction` (unit), `depth` at the line and less straight out to nothing at `width`: a sharp crease, the plate bent. A fold moves where later dents measure from (maxDepth), so it stays. Returns how far the most moved vertex went.
- `void reset()`: Puts it back as it was made: no dents, folds or tears.
- `size_t tornTriangles() const`: Triangles torn away so far (tearStretch).
- `const glm::vec3& lastTear() const`: The middle of the last tear, in mesh space (where to put sparks).
- `const std::vector<glm::vec3>& tears() const`: Where each torn triangle was, as the mesh was made (its middle): what a plate's collision leaves out.
- `std::vector<std::vector<glm::vec3>> solidParts(float cell, float behind = 0.0f, bool bent = false) const`: A plate's collision without its holes, for a mesh made by box() (lying in x-y, facing +z): the plate cut into squares `cell` wide, a square with a tear in it left open, and each row's run of closed squares one box, from the front face to `behind` m past the back face (a thick body catches a fast ball). Each box as its 8 corners (a hull for RigidWorld::Shape::Compound), in mesh space. Empty when nothing is left. `bent`: each row's boxes moved by how far that row's points moved from the plate as made (its folds), so a folded plate's body is where it is drawn; false = the plate as made (folds left out).
- `const std::vector<glm::vec3>& positions() const`: The points.
- `const std::vector<glm::vec3>& normals() const`: The normals.
- `const std::vector<uint32_t>& indices() const`: The indices.
- `float deepest() const`: the deepest dent, m (from the folded shape: folds don't count)
- `uint64_t version() const`: up by one with every change to the shape
