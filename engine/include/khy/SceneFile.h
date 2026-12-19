#pragma once

#include "khy/NodeGraph.h"
#include "khy/Paint.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// A level made of pack assets, as JSON (assets/scenes/*.scene.json): what to put
// where, and how it collides. It names assets, never ships them: the
// Synty packs stay in the git-ignored assets/synty/, found by name through
// AssetCatalog, so anyone with the same packs gets the same scene.
// `assetsUsed()` lists them for reproducing a scene.
//
//   {
//     "format": "khy.scene", "version": 1,
//     "name": "Town block", "description": "...",
//     "packs": ["PolygonTown_Source_Files"],
//     "spawn": { "position": [0, 0, 8], "yaw": 180 },
//     "objects": [
//       { "asset": "SM_Env_Fence_White_Straight_01", "position": [2, 0, 1], "yaw": 90,
//         "collision": "box" },
//       { "asset": "SM_Env_Grass_01", "grid": { "count": [4, 4], "step": [5, 5] },
//         "position": [-10, 0, -10], "collision": "none" }
//     ]
//   }
//
// Placement is by bounds (Synty pivots vary: buildings sit on a corner,
// props on their centre): centred on `position` in X/Z with the bottom at
// its Y, unless "pivot": true keeps the asset's own origin. "grid"
// repeats an object on an X/Z grid (floors, fences, rows of trees).
//
// Optional, written by the sandbox editor (games/sandbox) and read by
// every game: per object "pack" (only where the scene's "packs" order
// would pick another pack's model of the same name), "texture" (a texture variant's file name from
// the asset's pack), "breakable" (a material the game can turn it into a
// FEMFX breakable with: "wood", "stone", "glass", "ceramic", "metal") and
// "fractureSeed"; per scene "worldSeed", "sun", "ambient" and "lights"
// (point lights, position relative to the scene):
//
//     "sun": { "direction": [-0.4, -1, -0.3], "color": [1, 0.98, 0.92], "intensity": 1 },
//     "ambient": [0.25, 0.25, 0.25],
//     "lights": [ { "position": [3, 2.5, 0], "color": [1, 0.7, 0.4], "intensity": 2 } ]
//
// Node graphs (play-to-make's Intermediate level, khy/NodeGraph.h), all
// optional: per object "graph" (what that one thing does), per scene
// "graph" (the level's own) and "recipes" (a palette block's graph, by
// block id, where it differs from the built-in one):
//
//     "graph": { "name": "Level", "nodes": [ ... ], "links": [ ... ] },
//     "recipes": { "bat": { "name": "Bat", "nodes": [ ... ], "links": [ ... ] } }
//
// save()/toJson() write the same format back (defaults left out), so a
// scene round-trips: load -> edit -> save -> load gives the same scene.
struct SceneObject {
    // Its static collision: the model's own triangles, its bounds as a box, or none.
    enum class Collision : uint8_t { Mesh, Box, None };
    std::string id;                 // its UUID (khy/Uuid.h; "id" in the file), "" until SceneFile::ensureIds
    std::string asset;              // file stem, e.g. "SM_Bld_Shop_01"
    glm::vec3 position{0.0f};
    float yaw = 0.0f;               // degrees around +Y
    // Its tilt in degrees ("pitch", "roll"; row 22: a leant sign, a plank on a step): after the yaw, about its own x,
    // then its own z (Ry * Rx * Rz, as the editor's PlacedOverride); 0 = upright, left out of the file.
    float pitch = 0.0f;
    float roll = 0.0f;
    glm::vec3 scale{1.0f};
    Collision collision = Collision::Mesh;
    bool pivot = false;             // true: place by the asset's own origin
    glm::ivec2 gridCount{1, 1};
    glm::vec2 gridStep{0.0f};
    std::string pack;               // "" = the scene's "packs" order decides; else this pack first
    std::string texture;            // texture variant file name, "" = the model's own
    std::string breakable;          // "" = static, else a break material name (see above)
    uint32_t fractureSeed = 0;      // 0 = let the game pick
    NodeGraph graph;                // what this thing does (empty = nothing of its own)
    // Its own Lua file instead of the graph ("script": "bell.lua", in the
    // game's scripts/ folder; the play-to-make Advanced tier): run with
    // `me` = this thing. Empty = none.
    std::string script;
    // Written by the editor's File > Save Scene (all optional): the name the Scene tree shows ("name"), the editor group
    // it is filed in ("group", "Town/Shop 3"), a colour it is tinted with ("tint": [r, g, b], 1 = its own colours) and
    // whether it is hidden ("hidden": true, the Scene tree's eye).
    std::string label;
    std::string group;
    glm::vec3 tint{1.0f};
    bool hidden = false;
    // Its look of its own (G899: carried over by Move into Scene): a material's own colour by its number ("colors":
    // {"0": [r, g, b]}, as models.color sets it) and its paint ("paint", khy/Paint.h: main, secondary, tertiary, decal).
    std::map<int, glm::vec3> colours;
    Paint paint;
    // Its colours and paint as one JSON text ({"colors": ..., "paint": ...}, what the .kkb keeps); "" when it has neither.
    std::string lookJson() const;
    // Reads lookJson()'s text back; false with `why` when it is not that shape.
    bool lookFromJson(const std::string& text, std::string* why = nullptr);
    // How it is turned: yaw, then pitch, then roll (no move, no scale).
    glm::mat4 turn() const;
};

// A light in a scene: where and what colour.
struct SceneLight {
    glm::vec3 position{0.0f};       // point light, relative to the scene origin
    glm::vec3 color{1.0f};
    float intensity = 1.0f;
};

// A scene file: its packs, spawn, placements and lights.
struct SceneFile {
    std::string name, description;
    std::vector<std::string> packs;
    glm::vec3 spawn{0.0f};
    float spawnYaw = 0.0f;
    // Optional flat ground under everything ("ground": {"size": [w, d],
    // "color": [r, g, b]}): a guaranteed floor below art that has gaps.
    glm::vec2 groundSize{0.0f};
    glm::vec3 groundColor{0.35f, 0.42f, 0.3f};
    std::vector<SceneObject> objects;
    uint32_t worldSeed = 0;         // 0 = not set
    // The scene's mood ("mood": "golden_hour", khy/Mood.h): sky, sun,
    // fog and look. Empty = the game keeps its own. A loader applies it
    // first, then any "sun" and "ambient" below on top.
    std::string mood;
    // Sun and ambient are optional: has* false = the game keeps its own.
    bool hasSun = false;
    glm::vec3 sunDirection{-0.4f, -1.0f, -0.3f}; // towards the ground, normalized on load
    glm::vec3 sunColor{1.0f, 0.98f, 0.92f};
    float sunIntensity = 1.0f;
    bool hasAmbient = false;
    glm::vec3 ambient{0.15f};
    std::vector<SceneLight> lights;
    NodeGraph graph;                           // the level's own graph
    std::map<std::string, NodeGraph> recipes;  // palette block id -> its graph

    // Throws std::runtime_error naming the file and the problem.
    //
    // Baked scenes (docs/BAKING_DATA.md): when <name>.scene.kkb sits next
    // to the text file and was baked from exactly that text, load() reads
    // the .kkb instead (no JSON or YAML parsing, 50-100x faster on big
    // levels). An edited text file makes the .kkb stale, and then the text
    // is read as before: an author's change is never ignored. A .kkb with
    // no text file beside it (a shipped game) is read on its own.
    struct LoadInfo {
        bool baked = false;   // read from the .kkb
        std::string file;     // the file that was read
        std::string note;     // why a .kkb beside it wasn't used ("" = none there, or used)
    };
    // Reads a scene from a file.
    static SceneFile load(const std::string& path, LoadInfo* info = nullptr);
    // Reads a scene from JSON text.
    static SceneFile parse(const std::string& json, const std::string& sourceName = "scene");
    // The scene as khy.scene v1 JSON text. save() throws std::runtime_error
    // naming the file if it can't be written; it writes to a temporary
    // file first and renames, so a crash mid-save never leaves half a level.
    std::string toJson() const;
    // Writes toJson() to `path` (see above).
    void save(const std::string& path) const;

    // The scene as .kkb bytes (FlatBuffers, engine/schemas/scene.fbs),
    // stamped with the hash of the text it came from (khy/Hash.h).
    std::string bake(uint64_t sourceHash = 0) const;
    // Reads .kkb bytes, verified first (a .kkb may come from a stranger's
    // mod): false with `error` for a damaged, foreign or older-format file.
    [[nodiscard]] static bool fromBaked(const void* data, size_t size, SceneFile& out, std::string* error = nullptr, uint64_t* sourceHash = nullptr);
    // Where a scene file's baked twin lives: "forest.scene.json" (or .yml,
    // .yaml) -> "forest.scene.kkb".
    static std::string bakedPath(const std::string& sceneFile);

    // Model transform of one instance (grid cell `cell`), given the
    // asset's bounds in model space.
    static glm::mat4 placement(const SceneObject& o, const glm::vec3& boundsMin, const glm::vec3& boundsMax, glm::ivec2 cell = {0, 0});
    // How many times each asset is placed (grids counted), by name.
    std::map<std::string, int> assetsUsed() const;
    size_t instanceCount() const; // every copy it places, grid cells counted
    // Gives every object without a UUID (or sharing one) a new one (task 234); true when it changed any. Save the file after.
    bool ensureIds();
    // The object with this UUID, or null.
    const SceneObject* findObject(const std::string& id) const;
};

} // namespace khy
