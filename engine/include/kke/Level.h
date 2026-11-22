#pragma once
// Blockout levels (task 78, docs/LEVEL.md): a level is boxes, wedges, cylinders and stairs on a grid plus entities
// (a player start, a light), saved as level.json, checked for mistakes (leaks, missing things) and imported from the
// .map files TrenchBroom writes. Pure data and maths: no renderer, no physics; the editor's Level panel edits it and
// scripts read it with level.read.
#include <glm/glm.hpp>

#include <map>
#include <string>
#include <vector>

namespace kke {

// The shape of a brush.
enum class LevelShape { Box, Wedge, Cylinder, Stairs };
// "box", "wedge", "cylinder" or "stairs".
const char* levelShapeName(LevelShape shape);
// The shape a name means; false for an unknown name.
bool levelShapeFromName(const std::string& name, LevelShape& out);

// One blockout shape of a level: its shape, place, size, turn and material.
struct LevelBrush {
    std::string name;
    LevelShape shape = LevelShape::Box;
    glm::vec3 position{ 0.0f };  // the centre, metres
    glm::vec3 size{ 1.0f };      // width, height, depth before the turn
    float yaw = 0.0f;            // degrees about up
    std::string material;        // what the surface is (steel, brick); free text
};

// A point in a level that is not a shape: a player start, a light, a thing to spawn.
struct LevelEntity {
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
    bool fromJson(const std::string& text, std::string* error = nullptr);
    // Reads a .level.json file; false (and `error`) when it fails.
    bool load(const std::string& file, std::string* error = nullptr);
    // Writes a .level.json file; false (and `error`) when it fails.
    bool save(const std::string& file, std::string* error = nullptr) const;
};

// A value snapped to the grid (a grid of 0 or less leaves it alone).
float snapToGrid(float value, float grid);
// Pulls one face of a brush (the mouse resizing): `axis` 0 width, 1 height, 2 depth in the brush's own frame, `sign` -1 or +1 for the
// face, `reach` how far out from the brush's centre the mouse is on that side. The opposite face stays put, the size snaps to the grid
// and is never under one grid step. True when the brush changed.
bool resizeBrushFace(LevelBrush& brush, int axis, float sign, float reach, float grid);
glm::vec3 snapToGrid(const glm::vec3& value, float grid);

// Is the point inside the brush (turned about its centre; a wedge slopes up toward +z of the brush, stairs rise toward +z)?
bool brushContains(const LevelBrush& brush, const glm::vec3& point);

// What is wrong with the level: a zero-sized brush, two brushes in the same place, a brush off the grid (Info), no player
// start, a start inside a wall, and a LEAK: the empty space around the player start is open to the outside, so the
// level is not a closed room (only when there is a start and at least one brush). Checked on a grid of `cell` metres.
std::vector<LevelProblem> levelProblems(const Level& level, float cell = 0.5f);

// The .map text TrenchBroom writes (Quake and Valve 220 formats) as a level. Each brush is the convex shape its planes
// cut out, kept as the box that holds it (so a sloped brush becomes its bounding box; the report says how many). Quake
// units are scaled by `scale` (1/32 m by default) and turned from Z up to Y up. `report` gets what was skipped.
bool importMap(const std::string& text, Level& out, std::string* error = nullptr, std::vector<std::string>* report = nullptr, float scale = 1.0f / 32.0f);

} // namespace kke
