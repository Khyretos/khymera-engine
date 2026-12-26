# khy/Csg.h

Solid modelling with polygons (task 158-39): join, cut and overlap closed shapes, the way a blockout carves a door out of a wall. A solid is a list of flat convex polygons facing out. The cut uses BSP trees built from the polygons: the method of Thibault and Naylor, "Set operations on polyhedra using binary space partitioning trees" (SIGGRAPH 1987), in the compact form of Evan Wallace's csg.js (MIT licence, github.com/evanw/csg.js); this is our own C++ of it. Pure maths: no renderer.

- `struct Polygon`: One flat face: its corners in order (counter-clockwise seen from outside), the plane they lie in and a tag the caller chooses (the level baker keeps the brush's material in it).
- `Polygon polygon(std::vector<glm::vec3> points, int tag = 0)`: A polygon from its corners; its plane comes from the first three that are not in a line. Fewer than three corners, or all in a line, gives a polygon with no points.
- `Solid unite(const Solid& a, const Solid& b)`: What is in either shape.
- `Solid subtract(const Solid& a, const Solid& b)`: What is in `a` but not in `b`.
- `Solid intersect(const Solid& a, const Solid& b)`: What is in both.
- `void weld(Solid& solid, float tolerance = 1e-3f)`: Closes the hairline cracks a cut leaves (158-39b). Where one face's corner lies on the middle of another face's edge (a T-junction: the wall face split round a door meets the unsplit face beside it), that corner is added to the edge, so neighbouring faces share their corners exactly and no pixel can show through. Corners closer than `tolerance` metres become one point, and repeated corners in a face go.
- `double volume(const Solid& solid)`: The space a closed solid holds (cubic metres), from its faces; 0 for an empty one. Handy for checking a cut.
- `double area(const Solid& solid)`: The area of all faces together.
