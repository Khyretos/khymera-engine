#pragma once
// Paths and roads drawn as curves (G781, docs/PATHS.md): a spline through points, each with a width and two curve
// handles, sampled evenly along its length, turned into a road mesh (a ribbon with edges, lying on the ground), and
// saved as text. The editor's Paths panel draws them over the scene (click to add points, drag points, handles and
// width); Bake road makes the mesh a scene model with its own collider, so a road is scene content, never script-made.
// Scripts read the paths the editor drew (spline.path) and sample curves of their own (spline.sample), with the
// racing game's maths (centripetal Catmull-Rom, games/racing/src/Track.cpp uses catmullRomThrough).
#include <glm/glm.hpp>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace khy {

struct ModelData;
class ScriptVM;

// One point of a path: where it is, how wide the path is there and how the curve leaves it.
struct SplinePoint {
    glm::vec3 at{ 0.0f };
    // The curve's handle out of the point (towards the next one); the handle in is its mirror. Used when `smooth` is false.
    glm::vec3 handle{ 0.0f };
    // True: the handles follow the neighbours (a smooth curve with no setting); a dragged handle sets it false.
    bool smooth = true;
    float width = 4.0f; // metres, edge to edge
};

// One sample along a path: the place, the way it runs, the width there and how far along it is.
struct SplineSample {
    glm::vec3 at{ 0.0f };
    glm::vec3 along{ 0.0f, 0.0f, 1.0f }; // unit length
    float width = 0.0f;
    float distance = 0.0f; // metres from the first point, along the curve
    size_t segment = 0;    // between points `segment` and the next
    float t = 0.0f;        // how far through that segment, 0 to 1
};

// How a baked road looks and lies: its colour (or picture), how thick its edges are and how it meets the ground.
struct SplineLook {
    std::string preset = "road"; // the preset it came from: "road", "path" or "pavement" (splineLookPreset)
    glm::vec3 colour{ 0.17f, 0.17f, 0.19f };
    std::string texture;     // a picture laid along it ("" = the colour), relative to the game's folder or absolute
    float thickness = 0.25f; // how far its edges reach down (hides the seam where it meets sloping ground)
    float lift = 0.04f;      // how far above the ground its top lies (no flicker with the ground under it)
    float uvMetres = 4.0f;   // the picture repeats every this many metres along it
    bool followGround = true; // the road lies on what is under it, not on the straight line between its points
};

// A preset look by name: "road" (dark asphalt), "path" (a narrow dirt track) or "pavement" (light grey slabs). Any
// other name gives the road.
SplineLook splineLookPreset(const std::string& name);

// A path: points joined by cubic curves (Bezier, the handles from the points), open or closed into a loop.
struct Spline {
    std::vector<SplinePoint> points;
    bool closed = false;
    SplineLook look;
    // The scene model the last Bake made of it (the editor's key, "editor#12"), "" when not baked: baking again swaps it.
    std::string baked;

    // How many curves join the points: one fewer than the points (open) or as many (closed, two or more points).
    size_t segments() const;
    // The handle out of point i and the handle into it, as offsets from the point (the smooth ones worked out).
    glm::vec3 handleOut(size_t i) const;
    glm::vec3 handleIn(size_t i) const;
    // A place on the curve between point `segment` and the next, t from 0 (that point) to 1 (the next).
    glm::vec3 pointOn(size_t segment, float t) const;
    // The way the curve runs there (unit length; the chord where the curve stands still).
    glm::vec3 alongOn(size_t segment, float t) const;
    // The width there: the two points' widths blended smoothly.
    float widthOn(size_t segment, float t) const;
    // Samples about `spacing` metres apart along the whole curve, the first and last points included (a loop ends where it
    // started). Empty with fewer than two points.
    std::vector<SplineSample> sample(float spacing) const;
    // The curve's length in metres.
    float length() const;
    // The sample nearest `p` (all three axes): false when there is no curve. `spacing` sets how fine the search is.
    bool nearest(const glm::vec3& p, SplineSample& out, float spacing = 0.25f) const;
    // A new point on the curve at `t` of `segment` (the curve keeps its shape where the handles are smooth); returns its
    // index. A width between the two neighbours'.
    size_t insert(size_t segment, float t);

    // As JSON text: {"closed", "look", "points": [{"at": [x, y, z], "width", "handle": [x, y, z] (only when not smooth)}],
    // "baked"}.
    std::string toJson() const;
    // Reads toJson's text; false with `why` (the spline is left as it was).
    [[nodiscard]] bool fromJson(const std::string& text, std::string* why = nullptr);
};

// A path with its name, as a scene keeps them.
struct NamedSpline {
    std::string name;
    Spline spline;
};

// The scene's paths as JSON text: {"format": "khy-paths-1", "paths": [{"name", ...the spline}]}.
std::string splinesToJson(const std::vector<NamedSpline>& paths);
// Reads splinesToJson's text; false with `why` (out left as it was). Names are made unique ("Path 2").
[[nodiscard]] bool splinesFromJson(const std::string& text, std::vector<NamedSpline>& out, std::string* why = nullptr);
// Where a scene's paths are kept: <game>/paths/<scene>.paths.json, and the game's own world (no scene open) in
// <game>/paths/_world.paths.json. Beside the scene file, not in it, as the lightmaps are (a scene's .kkb is made by flatc).
std::filesystem::path scenePathsFile(const std::filesystem::path& game, const std::string& scene);
// Reads a scene's paths file (none there: true and no paths); false with `why` when it does not read.
[[nodiscard]] bool loadScenePaths(const std::filesystem::path& file, std::vector<NamedSpline>& out, std::string* why = nullptr);

// Where the ground is under (x, z): y comes in as the curve's height there (look near it, not from the sky: a roof or a
// tree above is not the ground) and goes out as the ground's; false when there is none. The road bake asks it for every
// sample when followGround is on.
using GroundHeight = std::function<bool(float x, float z, float& y)>;

// The road a path makes: one mesh in world space (the top, then an edge down each side, closed loops joined), one
// material (look's colour and texture), u across (0 left, 1 right) and v along (distance / uvMetres). Samples about
// half the narrowest width apart (0.5 to 2 m). With `ground` and followGround, each sample lies at the ground there plus
// lift; else at the curve's height plus lift. Empty (no meshes) with fewer than two points.
ModelData splineRoadMesh(const Spline& spline, const GroundHeight& ground = {});

// The points of a centripetal Catmull-Rom curve through `points`, about `spacing` apart (at least 4 per span), the
// racing game's track maths shared: open (the ends held straight; the last point added) or closed (back to the first,
// which is not repeated). Lengths are measured with each axis multiplied by `measure` (Track's (1, 1, 0) measures only
// across its flat x, y and carries z as height). Fewer than two points come back as they are.
std::vector<glm::vec3> catmullRomThrough(const std::vector<glm::vec3>& points, bool closed, float spacing, const glm::vec3& measure = glm::vec3(1.0f));

// spline.sample, spline.length, spline.paths and spline.path for scripts (ScriptSpline.cpp, docs/api/lua/spline.yaml).
// `pathsFile` names the open scene's paths file (scenePathsFile), read again on each call.
void bindSplineLua(ScriptVM& vm, std::function<std::filesystem::path()> pathsFile);

} // namespace khy
