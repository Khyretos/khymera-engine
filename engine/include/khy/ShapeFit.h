#pragma once
// Credit: A. Ganeshan, M. Gadelha, T. Groueix, Z. Chen, S. Chaudhuri, V. Kim, W. Yifan, D. Ritchie (2025), "Residual Primitive Fitting of 3D Shapes
// with SuperFrusta" (and its supplementary): the primitive (a rounded cross-section that tapers along an axis, with a dilation) and the "fit one, take it
// away, fit what is left" loop. The rounded-rectangle distance is the usual 2D rounded box (Inigo Quilez, "2D distance functions", 2018; idea only, written here). Learned and reimplemented, not copied: this is a plain voxel search, with no learned part (task 183).
//
// ShapeFit: a handful of convex parts that stand in for a mesh. A weapon, a trunk or a crate model gives a few boxes, capsules and tapered
// pieces instead of a hand-made collider: a cheap collision shape, a volume estimate and the cage a soft body needs.
//
//     khy::shapefit::Result r = khy::shapefit::fit(positions, indices);          // a closed triangle mesh
//     for (const auto& p : r.parts) { auto c = khy::shapefit::collider(p); ... } // Box, Capsule, Sphere or Hull points
//
// A flat-sided convex mesh (a few face planes, every point behind each of them) is one exact hull part of its own corners instead, unless one
// plain part already fits it (a box stays a box).
//
// How it works: the mesh is filled into a grid (a ray through each column counts the surfaces it crosses). The deepest spot that no part covers yet
// seeds a part: its region's main axes give the box, then a coordinate search moves, sizes, turns, rounds and tapers it to cover the solid and spill
// as little as possible. Its voxels are taken away and the next seed is looked for in what is left, until enough is covered. A mesh with holes or
// open sides is filled from the outside instead (khy::SolidGrid, G815): what the faces shut in is its solid. Pure maths: no renderer, no physics (tests/test_shape_fit.cpp).
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {
struct ModelData;
}

namespace khy::shapefit {

// One convex part: a cross-section (a rectangle with rounded corners) that shrinks along its own z axis, grown outward by a dilation.
struct Frustum {
    glm::vec3 centre{ 0.0f };             // middle of the part, in the mesh's space
    glm::quat rotation{ 1, 0, 0, 0 };     // turns the part's own axes into the mesh's
    glm::vec3 half{ 0.5f };               // half the width (x), height (y) and length (z) before the dilation
    float roundness = 0.0f;               // 0 square corners, 1 a circle (or an ellipse when x and y differ)
    float taper = 0.0f;                   // how much the cross-section shrinks from the -z end to the +z end: 0 none, 0.9 nearly a point
    float dilation = 0.0f;                // grows the whole shape outward by this much (metres)
    // A flat-sided convex model (a prism, a wedge, a ramp) is one exact part instead: the convex hull of these points (at most 64), in the
    // mesh's space; the fields above are then its box (no turn, no rounding). Round parts fitted to flat faces stuck out past them and below
    // the model (a prism stood on its tubes, 14 cm up and tilted). hullPart() makes one.
    std::vector<glm::vec3> points;
    std::vector<glm::vec4> planes; // with points: the hull's faces (outward normal, offset), for sdf() and the outline
    // Distance from a point (in the mesh's space) to the part's surface: negative inside, positive outside. Exact for the straight and
    // the rounded forms; under a taper it is a close estimate (the paper's exact slice form is not used).
    [[nodiscard]] float sdf(const glm::vec3& p) const;
};

// What fit() is asked for.
struct Options {
    int grid = 32;              // voxels along the longest side of the mesh (8 to 96)
    int maxParts = 6;           // parts at most
    float coverage = 0.95f;     // stop when this much of the solid is inside a part
    float minPartShare = 0.02f; // a part must cover at least this share of the solid to be kept
};

// What fit() found: the parts and how well they stand in for the mesh.
struct Result {
    std::vector<Frustum> parts;
    float coverage = 0.0f;      // share of the solid that is inside a part, 0 to 1
    float spill = 0.0f;         // share of the parts' volume that is outside the solid, 0 to 1
    float solidVolume = 0.0f;   // the mesh's volume as the grid sees it (cubic metres)
};

// Fits parts to a closed triangle mesh (three indices a triangle). Same input, same parts, on every machine.
[[nodiscard]] Result fit(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, const Options& options = {});

// What a part is best given to the physics world as.
struct Collider {
    // Which physics shape fits the part.
    enum class Kind : uint8_t { Box, Sphere, Capsule, Hull };
    Kind kind = Kind::Box;
    glm::vec3 centre{ 0.0f };
    glm::quat rotation{ 1, 0, 0, 0 };
    glm::vec3 half{ 0.5f };             // Box: the half sizes. Sphere: x is the radius. Capsule: x the radius, z the half length of the whole capsule
    std::vector<glm::vec3> hull;        // Hull: points in the mesh's space (a tapered or rounded part)
};
// The physics shape that stands in for a part: a box when it is straight and square, a sphere or capsule when it is round, else hull points
// (always for a hull part).
[[nodiscard]] Collider collider(const Frustum& part);

// The corners of a part as points in the mesh's space: what a physics hull is built from (a box gives its 8 corners, a round part rings of points).
[[nodiscard]] std::vector<glm::vec3> hullPoints(const Frustum& part);

// The part's outline for a wireframe: `rings` cross-sections from one end to the other, each a closed loop of points in the mesh's space.
// A hull part gives its edges instead, each a loop of two points.
[[nodiscard]] std::vector<std::vector<glm::vec3>> outline(const Frustum& part, int rings = 3);

// One exact hull part from a convex set of points (kept to 64 at most; duplicates merged): points, planes and its box. Empty points when
// they are flat or fewer than four.
[[nodiscard]] Frustum hullPart(const std::vector<glm::vec3>& points);

// fit() over a loaded model: all its meshes together, in the model's own space.
[[nodiscard]] Result fitModel(const khy::ModelData& model, const Options& options = {});

// The part's volume in cubic metres, counted on a fine grid.
[[nodiscard]] float volume(const Frustum& part);

// Fits kept on disk between starts (G376, Chaos Buddies' start: props.lua fitted five Synty props on every start, 0.1 to
// 0.7 s each). An append-only file of records (key, then the result); a key names the model file's name, size and contents
// and the options, so an edited model or other options fit again, and a copy in another place (an install) does not. kVersion goes in every key: bump it when fit() changes.
// A file that does not read (another format, a torn last record from two games writing) is read up to there.
class FitCache {
public:
    static constexpr int kVersion = 2; // 2: open meshes filled from the outside (G815)
    // Reads the cache file, if there is one.
    explicit FitCache(std::string file);
    // The key for a model file and options; empty when the file is not there (nothing is kept then).
    [[nodiscard]] static std::string keyFor(const std::string& modelFile, const Options& options);
    // A fit kept for this key, read from the file the first time.
    [[nodiscard]] bool find(const std::string& key, Result& out);
    // Keeps a fit: in memory, and appended to the file.
    void keep(const std::string& key, const Result& result);
    // The cache file's path.
    [[nodiscard]] const std::string& file() const { return m_file; }
    // G813 (Kontact NET-7, "same shapes everywhere"): the fits a packaged game ships, made on the PC that packs it
    // (tools/packaging/ship_shapes.py: <game>/shapes/shape-fits.bin, this file's format). They are found like kept
    // ones (no fitting at start, on the phone too) and never written to the cache file. Their number (shapesNumber)
    // becomes this run's shippedShapesNumber(), which NetModule compares at join. False when there is no such file.
    bool readShipped(const std::string& file);
    // The number of the shipped fits read (0: none).
    [[nodiscard]] uint32_t shippedNumber() const { return m_shippedNumber; }

private:
    // Reads every whole record in the file.
    void read();
    std::string m_file;
    bool m_read = false;
    bool m_restart = false; // the file is another format: the next keep starts it over
    std::map<std::string, Result> m_kept;
    uint32_t m_shippedNumber = 0;
};

// A number for a fit file's shapes (G813): the same for the same parts whatever the order of its records, different
// when a part moved a tenth of a millimetre or more (positions and sizes counted in 0.1 mm, turns in 1/10000). The
// coverage and other figures are left out: only what collides counts. 0: no file, another format or no fits.
// tools/packaging/ship_shapes.py prints the same number for a file.
[[nodiscard]] uint32_t shapesNumber(const std::string& fitFile);
// The same for fits in memory (by key).
[[nodiscard]] uint32_t shapesNumber(const std::map<std::string, Result>& fits);
// This run's shipped shapes: the number of the last FitCache::readShipped that found a file (0: none). NetModule sends it
// at join and compares it with the host's (NetConfig::shapes, docs/NETWORKING.md "Same shapes everywhere").
[[nodiscard]] uint32_t shippedShapesNumber();

} // namespace khy::shapefit
