# khy/ConvexPieces.h

A concave mesh cut into a few convex pieces for a moving body's collision (a hollow container, a vase): each piece is the points of one group of the mesh's triangles, and the physics wraps each in a convex hull (RigidWorld::Shape::Compound). A simple, fast stand-in for V-HACD / CoACD: the biggest piece is cut in two along its longest side at its triangles' middle, until there are maxPieces. Thin walls come out as thin pieces, so a box open at the top stays open. Collision benchmark (Kees 2026-11-28, "why collision shapes aren't the render mesh").

- `std::vector<std::vector<glm::vec3>> convexPieces(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, int maxPieces)`: Pieces of the mesh (points, triangle indices), at most maxPieces, each at least 4 points.
