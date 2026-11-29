#pragma once
// Blockout levels (task 78, docs/LEVEL.md): a level is boxes, wedges, cylinders and stairs on a grid plus entities
// (a player start, a light), saved as level.json, baked to one mesh with cut brushes carved out (158-39), checked for mistakes (leaks, missing things) and imported from the
// .map files TrenchBroom writes. Pure data and maths: no renderer, no physics; the editor's Level panel edits it and
// scripts read it with level.read.
#include "khy/Csg.h"

#include <glm/glm.hpp>

#include <map>
#include <functional>
#include <string>
#include <vector>

namespace khy {

struct ModelData;

// The shape of a brush.
enum class LevelShape { Box, Wedge, Cylinder, Stairs };
// "box", "wedge", "cylinder" or "stairs".
const char* levelShapeName(LevelShape shape);
// The shape a name means; false for an unknown name.
bool levelShapeFromName(const std::string& name, LevelShape& out);

// One blockout shape of a level: its shape, place, size, turn and material.
struct LevelBrush {
    std::string id;              // its UUID (khy/Uuid.h), "" until Level::ensureIds; kept in the file
    std::string name;
    LevelShape shape = LevelShape::Box;
    glm::vec3 position{ 0.0f };  // the centre, metres
    glm::vec3 size{ 1.0f };      // width, height, depth before the turn
    float yaw = 0.0f;            // degrees about up
    std::string material;        // what the surface is (steel, brick); free text
    bool subtract = false;       // a cut: takes its shape out of the brushes before it (a door in a wall, a window)
    // Collision layers by name (game.json "collisionLayers", G43), as a prefab's: empty "layers" is the first layer,
    // empty "collidesWith" every layer. blockout.boxes passes them on for physics.box{layers, collidesWith}.
    std::vector<std::string> layers;
    std::vector<std::string> collidesWith;
};

// A point in a level that is not a shape: a player start, a light, a thing to spawn.
struct LevelEntity {
    std::string id;              // its UUID (khy/Uuid.h), "" until Level::ensureIds; kept in the file
    std::string classname;       // "info_player_start", "light", "item_key" ...
    glm::vec3 position{ 0.0f };
    float yaw = 0.0f;
    std::map<std::string, std::string> props;
};

// Something the problems list found wrong with a level (a leak, no player start).
struct LevelProblem {
    // How bad it is.
    enum class Kind { Error, Warning, Info };
    Kind kind = Kind::Warning;
    std::string text;
    int brush = -1;   // the brush it is about, or -1
    int entity = -1;  // the entity it is about, or -1
};

// A blockout level: its brushes and entities, saved as levels/<name>.level.json.
struct Level {
    float grid = 0.5f;           // snap size in metres
    std::vector<LevelBrush> brushes;
    std::vector<LevelEntity> entities;

    // The level as JSON text.
    std::string toJson() const;
    // Reads JSON text; false (and `error`) when it is not valid.
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);
    // Reads a .level.json file; false (and `error`) when it fails.
    [[nodiscard]] bool load(const std::string& file, std::string* error = nullptr);
    // Gives every brush and entity without a UUID a new one (task 234); true when it changed any. Save calls it.
    bool ensureIds();
    // The entity or brush with this UUID, or null.
    const LevelEntity* findEntity(const std::string& id) const;
    const LevelBrush* findBrush(const std::string& id) const;
    // Writes a .level.json file; false (and `error`) when it fails.
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const;
};

// Level instances (Hammer's func_instance, Godot's scene instancing): an entity of class "func_instance" places another
// level file (prop "file": a level name or a path, as blockout.read takes) at its position, turned by its yaw. Props whose
// key starts with '$' are fix-ups: "$team" = "red" turns "$team wall" into "red wall" in every brush and entity name and
// entity prop of that copy (Hammer's replace fix-ups). Instances inside instances expand too, up to 8 deep; a file that
// places itself is an error. `load` reads a level by its "file" value. The instance entities are taken out; their
// copies' brushes and entities are added at the end, in order. False (and `error`) when a file can't be read.
// Credit: idea only (no code taken): Valve's Hammer func_instance with $ replace fix-ups
// (https://developer.valvesoftware.com/wiki/Func_instance) and Godot's scene instancing (https://godotengine.org, MIT).
[[nodiscard]] bool expandLevelInstances(Level& level, const std::function<bool(const std::string& file, Level& out, std::string* error)>& load,
                                        std::string* error = nullptr);

// A value snapped to the grid (a grid of 0 or less leaves it alone).
float snapToGrid(float value, float grid);
// Pulls one face of a brush (the mouse resizing): `axis` 0 width, 1 height, 2 depth in the brush's own frame, `sign` -1 or +1 for the
// face, `reach` how far out from the brush's centre the mouse is on that side. The opposite face stays put, the size snaps to the grid
// and is never under one grid step. True when the brush changed.
bool resizeBrushFace(LevelBrush& brush, int axis, float sign, float reach, float grid);
glm::vec3 snapToGrid(const glm::vec3& value, float grid);

// Is the point inside the brush (turned about its centre; a wedge slopes up toward +z of the brush, stairs rise toward +z)?
bool brushContains(const LevelBrush& brush, const glm::vec3& point);

// Is the point solid in the level: brushes in order, each one adds its shape or (subtract) cuts it away again.
bool levelSolidAt(const Level& level, const glm::vec3& point);

// A brush as a closed solid in the world (a cylinder has 16 sides, stairs 8 steps); every face carries `tag`.
csg::Solid brushSolid(const LevelBrush& brush, int tag = 0);

// The level's brushes as one model (158-39): added brushes are joined, so faces hidden inside walls are gone, and each
// cut carves its shape out of the brushes before it. One mesh per material (a cut face gets the cut's material), flat
// normals, texture coordinates one per metre seen from the face's main axis. Welded (csg::weld): faces share their
// corners exactly, so there are no hairline cracks where a cut split a face, and a flat face's triangles share vertices. hlodWriteObj saves it as .obj. `report`
// says how many brushes, cuts and triangles.
ModelData bakeLevel(const Level& level, std::string* report = nullptr);

// One box of levelCollisionBoxes.
struct LevelBox {
    glm::vec3 position{ 0.0f };
    glm::vec3 size{ 1.0f };
    float yaw = 0.0f; // degrees about up, the brush's own
    int brush = -1;   // the brush it came from
    // G45: not empty for a wedge or a cylinder: its exact convex hull, corners in the brush's own frame about
    // `position` (before the yaw), for physics.hull{pos = position, yaw = yaw, points = points}, so a ball rolls
    // down a ramp instead of sitting on the box around it. `size` is then the box around it.
    std::vector<glm::vec3> points;
};
// Boxes for physics.box: each added brush as the box it fills (turned as the brush is), with the cuts placed after it
// taken out (a door cut in a wall leaves the boxes around the hole, so bodies walk through). A cut carves a brush when
// their turns are the same or a quarter turn apart (a door in a turned wall); a cut at another angle leaves that brush
// whole. A cut takes out the box that holds its shape. Stairs are a box per step (exact); a wedge or a cylinder is one
// piece with its exact hull in `points` (G45), which cuts leave whole.
std::vector<LevelBox> levelCollisionBoxes(const Level& level);

// What is wrong with the level: a zero-sized brush, two brushes in the same place, a brush off the grid (Info), no player
// start, a start inside a wall, a cut that cuts nothing (Warning), and a LEAK: the empty space around the player start is open to the outside, so the
// level is not a closed room (only when there is a start and at least one brush). Checked on a grid of `cell` metres.
std::vector<LevelProblem> levelProblems(const Level& level, float cell = 0.5f);

// The .map text TrenchBroom writes (Quake and Valve 220 formats) as a level. Each brush is the convex shape its planes
// cut out, kept as the box that holds it (so a sloped brush becomes its bounding box; the report says how many). Quake
// units are scaled by `scale` (1/32 m by default) and turned from Z up to Y up. `report` gets what was skipped.
[[nodiscard]] bool importMap(const std::string& text, Level& out, std::string* error = nullptr, std::vector<std::string>* report = nullptr, float scale = 1.0f / 32.0f);

} // namespace khy
