#pragma once
// Paths and roads drawn as curves (G781, docs/PATHS.md): a spline through points, each with a width and two curve
// handles, sampled evenly along its length, turned into a road mesh (a ribbon with edges, lying on the ground), and
// saved as text. The editor's Paths panel draws them over the scene (click to add points, drag points, handles and
// width); Bake road makes the mesh a scene model with its own collider, so a road is scene content, never script-made.
// Scripts read the paths the editor drew (spline.path) and sample curves of their own (spline.sample), with the
// racing game's maths (centripetal Catmull-Rom, games/racing/src/Track.cpp uses catmullRomThrough).
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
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
    std::string preset = "road"; // the preset it came from: "road", "street", "path" or "pavement" (splineLookPreset)
    glm::vec3 colour{ 0.17f, 0.17f, 0.19f };
    std::string texture;     // a picture laid along it ("" = the colour), relative to the game's folder or absolute
    float thickness = 0.25f; // how far its edges reach down (hides the seam where it meets sloping ground)
    float lift = 0.04f;      // how far above the ground its top lies (no flicker with the ground under it)
    float uvMetres = 4.0f;   // the picture repeats every this many metres along it
    bool followGround = true; // the road lies on what is under it, not on the straight line between its points
    // A pavement along each side (G781 step 3): this wide (0: none), its top this far above the road, a kerb face where it
    // meets the road. Its own material, so it can be another colour.
    float pavement = 0.0f;
    float kerb = 0.12f;
    glm::vec3 pavementColour{ 0.55f, 0.55f, 0.53f };
    // A retaining wall's height above the curve ("wall": the path's width is the wall's thickness), and a stream's bed: how
    // far Level the ground digs under the points ("stream"; its water lies at the points' height plus lift).
    float height = 2.0f;
    float depth = 0.0f; // a stream bed's depth under the points (Dig the bed)
};

// A row of props along a path (G781 step 3: street lamps, fence posts, bollards): one copy of `asset` every `spacing`
// metres, `offset` metres out from the road's edge (past its pavement; negative: in over the road), on one side or both.
// The editor places them as ordinary scene models, each one picked, moved and deleted on its own.
struct SplineProps {
    std::string asset;              // as the Assets panel names it ("POLYGON_Town/SM_Prop_LightPole_01")
    float spacing = 12.0f;          // metres between copies along the path
    float offset = 0.5f;            // metres out from the edge
    float startAt = 0.0f;           // metres along the path before the first
    std::string side = "both";      // "left", "right" or "both" (left: on your left walking from the first point)
    float turn = 0.0f;              // degrees about up added to facing along the path (90: the left row faces the road)
    float randomTurn = 0.0f;        // up to this many degrees either way, the same every time for the same seed
    uint32_t seed = 1;
    std::vector<std::string> placed; // the scene copies the editor placed last (its keys): placing again swaps them
};

// Where one prop of a row stands: its place (on the ground when there is some) and its turn about up in degrees (as
// models.spawn's yaw: 0 faces -z), and the side it is on (-1 left, 1 right).
struct SplinePlace {
    glm::vec3 at{ 0.0f };
    float yawDegrees = 0.0f;
    int side = 1;
};

// A preset look by name: "road" (dark asphalt), "street" (the road with a 2 m pavement and kerb each side), "path" (a
// narrow dirt track), "pavement" (light grey slabs), "stream" (water along the path, its bed dug 0.8 m: no mesh, the
// engine's flowing water) or "wall" (a stone retaining wall, 2 m above the curve). Any other name gives the road.
SplineLook splineLookPreset(const std::string& name);

// A path: points joined by cubic curves (Bezier, the handles from the points), open or closed into a loop.
struct Spline {
    std::vector<SplinePoint> points;
    bool closed = false;
    SplineLook look;
    // Rows of props along it (lamps, fences), placed by the editor as scene models.
    std::vector<SplineProps> props;
    // The scene model the last Bake made of it (the editor's key, "editor#12"), "" when not baked: baking again swaps it.
    std::string baked;
    // Words for scripts (G781 step 4): "ai_road", "patrol", "race" (spline.paths(tag), spline.path(name).tags). Kept in
    // the order given, no repeats, no empty ones.
    std::vector<std::string> tags;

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
    // The widest point's width.
    float widest() const;
    // True when it has this tag.
    bool hasTag(const std::string& tag) const;
    // True when the look makes water ("stream"), not a mesh; a wall when "wall".
    bool isStream() const { return look.preset == "stream"; }
    bool isWall() const { return look.preset == "wall"; } // a retaining wall (splineWallMesh)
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

// Another road a road meets (G781 step 3: junctions and crossings). Where the two overlap, the one that gives way leaves
// its surface and edges out (and lies 1.5 cm lower, so the strip it keeps under the other's edge never flickers); a
// pavement is left out wherever it would lie on either road, and also on the other's pavement when this one gives way.
struct SplineCrossing {
    const Spline* other = nullptr;
    bool giveWay = false; // true: this road gives way to `other` (the editor: the narrower one, else the later one)
};

// The road a path makes: one mesh in world space (the top, then an edge down each side, closed loops joined), one
// material (look's colour and texture), u across (0 left, 1 right) and v along (distance / uvMetres). Samples about
// half the narrowest width apart (0.5 to 2 m). With `ground` and followGround, each sample lies at the ground there plus
// lift; else at the curve's height plus lift. Empty (no meshes) with fewer than two points.
// With look.pavement, a second mesh and material: the pavements, a kerb face where each meets the road. `crossings`: the
// other roads it meets (SplineCrossing).
ModelData splineRoadMesh(const Spline& spline, const GroundHeight& ground = {}, const std::vector<SplineCrossing>& crossings = {});

// A retaining wall along a path ("wall" look): as thick as the path is wide, from under the ground (look.thickness below
// the lower of the ground and the curve) up to look.height above the curve (above the ground with followGround), with a
// top, both faces and closed ends; one mesh and material in world space, as splineRoadMesh's.
ModelData splineWallMesh(const Spline& spline, const GroundHeight& ground = {});

// A stream's water line ("stream" look): the curve about a metre apart at the points' heights plus look.lift (the water
// surface), for the engine's flowing water (ScriptWater::addRiver). Empty with no curve.
std::vector<glm::vec3> splineWaterLine(const Spline& spline);

// Tags as typed in a field ("ai_road, patrol"): split at commas and spaces, empty and repeated ones left out.
std::vector<std::string> splineTagsFromText(const std::string& text);
// Back as text: "ai_road, patrol".
std::string splineTagsText(const std::vector<std::string>& tags);

// Where a row of props stands along a path: every `spacing` metres from `startAt` to the end, beside the road's edge (its
// width there and its pavement) plus `offset`, on the ground when `ground` finds it. Facing along the path, turned by
// `turn` (the right row turned the other way, so both face the road at 90) and a random turn from the seed. Empty with no
// curve or a spacing under 0.25 m.
std::vector<SplinePlace> splinePropPlaces(const Spline& spline, const SplineProps& props, const GroundHeight& ground = {});

// The points of a centripetal Catmull-Rom curve through `points`, about `spacing` apart (at least 4 per span), the
// racing game's track maths shared: open (the ends held straight; the last point added) or closed (back to the first,
// which is not repeated). Lengths are measured with each axis multiplied by `measure` (Track's (1, 1, 0) measures only
// across its flat x, y and carries z as height). Fewer than two points come back as they are.
std::vector<glm::vec3> catmullRomThrough(const std::vector<glm::vec3>& points, bool closed, float spacing, const glm::vec3& measure = glm::vec3(1.0f));

// spline.sample, spline.length, spline.paths and spline.path for scripts (ScriptSpline.cpp, docs/api/lua/spline.yaml).
// `pathsFile` names the open scene's paths file (scenePathsFile), read again on each call.
void bindSplineLua(ScriptVM& vm, const std::function<std::filesystem::path()>& pathsFile);

} // namespace khy
