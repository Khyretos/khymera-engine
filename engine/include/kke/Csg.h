#pragma once
// Solid modelling with polygons (task 158-39): join, cut and overlap closed shapes, the way a blockout carves a door out
// of a wall. A solid is a list of flat convex polygons facing out. The cut uses BSP trees built from the polygons: the
// method of Thibault and Naylor, "Set operations on polyhedra using binary space partitioning trees" (SIGGRAPH 1987), in
// the compact form of Evan Wallace's csg.js (MIT licence, github.com/evanw/csg.js); this is our own C++ of it.
// Pure maths: no renderer.
#include <glm/glm.hpp>

#include <vector>

namespace kke::csg {

// One flat face: its corners in order (counter-clockwise seen from outside), the plane they lie in and a tag the
// caller chooses (the level baker keeps the brush's material in it).
struct Polygon {
    std::vector<glm::vec3> points;
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    float offset = 0.0f; // dot(normal, a point on the plane)
    int tag = 0;
};

// A closed shape: the faces around it.
using Solid = std::vector<Polygon>;

// A polygon from its corners; its plane comes from the first three that are not in a line. Fewer than three corners, or
// all in a line, gives a polygon with no points.
Polygon polygon(std::vector<glm::vec3> points, int tag = 0);

// What is in either shape.
Solid unite(const Solid& a, const Solid& b);
// What is in `a` but not in `b`.
Solid subtract(const Solid& a, const Solid& b);
// What is in both.
Solid intersect(const Solid& a, const Solid& b);

// The space a closed solid holds (cubic metres), from its faces; 0 for an empty one. Handy for checking a cut.
double volume(const Solid& solid);
// The area of all faces together.
double area(const Solid& solid);

} // namespace kke::csg
