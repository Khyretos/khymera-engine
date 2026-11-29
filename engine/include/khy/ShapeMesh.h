#pragma once

// Built-in shapes (the editor's "+ Add" menu, docs/EDITOR.md "Adding things"): a cube, sphere, capsule, plane,
// cylinder or triangle made in code, as a mesh. The editor writes the mesh to the project as a plain .obj file
// (assets/shapes/cube.obj) next to a prefab that says what made it (prefabs/cube.prefab.json "shape"), so the
// project holds everything it needs and a baked game draws it like any other model. Change the size in the
// Inspector and the file is made again.
//
// Every shape stands on its origin: its bottom is at y = 0 and it is centred on x and z, so a shape placed on
// the ground stands on it. The plane is flat at y = 0, facing up.

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy::shapes {

// Which built-in shape.
// Marker: a small diamond the editor shows for things with no look of their own (an Empty, a Light, a Camera); the
// game hides it (ScriptPrefabBodies.cpp).
enum class Kind : uint8_t { Cube, Sphere, Capsule, Plane, Cylinder, Triangle, Marker, Count };

const char* name(Kind kind);                          // "cube", "sphere", ...
[[nodiscard]] bool fromName(const std::string& text, Kind& out);    // false: not a built-in shape
// The size a new one gets (metres: width x, height y, depth z): a 1 m cube, a 1 m ball, a 2 m capsule, a 10 m floor.
glm::vec3 defaultSize(Kind kind);
// A line for people: what the size means for this shape.
const char* sizeMeaning(Kind kind);

// A mesh: corners with their normals and texture places, and triangles (counter-clockwise seen from outside).
struct Mesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
    std::vector<uint32_t> indices;
};

// The shape at `size` (metres). Sphere: an ellipsoid in the box size. Capsule: x and z the diameter, y the whole
// height (at least the diameter). Plane: x by z (y is unused). Cylinder: x and z the diameter, y the height.
// Triangle: a triangle x wide and y high seen from the front, z deep (a triangular prism).
// segments: how many steps round a curve (8..96; 24 looks round at arm's length).
Mesh make(Kind kind, const glm::vec3& size, int segments = 24);

// The colour a new one gets (linear RGB 0..1), one per kind so a cube on a plane stands out: an orange cube, a blue
// ball, a green capsule, a yellow cylinder, a grey-blue floor.
glm::vec3 defaultColour(Kind kind);

// The mesh as Wavefront .obj text (v, vt, vn and f lines), with `header` as a comment on top. With `mtlFile` (a file
// name beside it) the faces use its material "shape" (mtlText writes that file).
std::string toObj(const Mesh& mesh, const std::string& header, const std::string& mtlFile = {});
// The .mtl text for that material: its colour (Kd), a little shine. Edit Kd to change the colour.
std::string mtlText(const glm::vec3& colour, const std::string& header);

// Where the code that makes the shapes lives, for the editor's "Open source" (read-only there).
const char* sourceFile();

} // namespace khy::shapes
