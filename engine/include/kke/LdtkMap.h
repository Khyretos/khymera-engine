#pragma once

#include "kke/TiledMap.h" // TiledReader: the same file-reading callback

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kke {

// Levels made in LDtk (https://ldtk.io), the free 2D level editor (MIT):
// a .ldtk project with its levels inside it or in .ldtkl files beside it
// ("save levels to separate files"). ENG-F19, docs/TWO_D.md "LDtk levels".
// This is the file reader only: what the project holds in LDtk's own units
// (pixels, y down, from each level's top-left). kke::ScriptTwoD turns it
// into tilemaps, atlases and objects (`twod.ldtk`).

// A field value (a level's or an entity's custom field): its LDtk type
// ("Int", "Float", "Bool", "String", "Multilines", "Color", "Point",
// "FilePath", "EntityRef", "LocalEnum.X", "ExternEnum.X", "Tile",
// "Array<...>"), and its value.
struct LdtkField {
    std::string type;
    bool null = true;
    double number = 0.0;
    bool flag = false;
    std::string text;                 // strings, enums, colours ("#rrggbb"), paths, entity refs (the entity's iid)
    std::optional<glm::ivec2> point;  // a Point: grid cell
    std::vector<LdtkField> items;     // an Array
};
using LdtkFields = std::map<std::string, LdtkField>;

// One tileset of an LDtk project.
struct LdtkTileset {
    int uid = 0;
    std::string identifier;
    std::filesystem::path image; // empty: an embedded (internal icons) or missing atlas
    int width = 0, height = 0;   // pixels
    int gridSize = 16, spacing = 0, padding = 0, columns = 1, rows = 1;
    std::map<int, std::vector<std::string>> tags; // tile id -> enum tags
    std::map<int, std::string> data;               // tile id -> custom data
    // The tile id at a pixel rectangle's top-left in the image.
    int tileAt(int x, int y) const;
};

// One tile of a layer: where it is and which tile it shows.
struct LdtkTile {
    glm::ivec2 px{0};   // in the layer, y down, from its top-left (without the layer's offset)
    int id = 0;         // in the tileset
    uint8_t flip = 0;   // 1 left-right, 2 upside down
    float alpha = 1.0f;
};

// One entity of a level: its name, position and fields.
struct LdtkEntity {
    std::string identifier, iid;
    glm::ivec2 px{0};      // its pivot, in the level
    glm::vec2 pivot{0.0f}; // 0..1 of its size, from its top-left
    int width = 0, height = 0;
    std::vector<std::string> tags;
    LdtkFields fields;
    int tilesetUid = -1, tileId = -1; // the tile it shows, if any
    glm::ivec2 tileCorner{0};         // that tile's top-left pixel in the tileset image
};

// One layer of a level.
struct LdtkLayer {
    // What the layer holds: an int grid, entities, tiles or an auto layer.
    enum class Kind : uint8_t { IntGrid, Entities, Tiles, AutoLayer };
    Kind kind = Kind::Tiles;
    std::string identifier;
    int columns = 0, rows = 0, gridSize = 16;
    glm::ivec2 offset{0}; // pixels (layer and its definition's offsets)
    float opacity = 1.0f;
    bool visible = true;
    int tilesetUid = -1;
    std::vector<int> intGrid;                 // columns * rows, the top row first; 0 empty
    std::map<int, std::string> intGridNames;  // value -> its identifier (may be empty)
    std::vector<LdtkTile> tiles;              // grid tiles and auto-layer tiles, in drawing order
    std::vector<LdtkEntity> entities;
};

// One level: its place, size and layers.
struct LdtkLevel {
    std::string identifier, iid;
    int worldX = 0, worldY = 0, width = 0, height = 0; // pixels
    std::optional<glm::vec4> background;
    LdtkFields fields;
    std::vector<LdtkLayer> layers; // bottom first (LDtk lists the top layer first)
};

// An LDtk project: its tilesets and levels.
struct LdtkProject {
    std::string version;
    int defaultGridSize = 16;
    std::vector<LdtkTileset> tilesets;
    std::vector<LdtkLevel> levels;
    // A tileset by uid, or null.
    const LdtkTileset* tileset(int uid) const;
};

// Loads a .ldtk project, its separate level files too. False with `error`
// saying what is wrong.
[[nodiscard]] bool loadLdtk(const std::filesystem::path& file, const TiledReader& read, LdtkProject& out, std::string& error);

} // namespace kke
