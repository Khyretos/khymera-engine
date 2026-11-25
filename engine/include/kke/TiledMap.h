#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kke {

// Maps made in Tiled (https://www.mapeditor.org), the free 2D level editor:
// .tmx (XML) and .tmj (JSON) maps, with their tilesets inside the map or in
// .tsx/.tsj files beside it (ENG-F19, docs/TWO_D.md "Tiled maps"). This is
// the file reader only: what is in the map, in Tiled's own units (pixels,
// y down, tile ids with flip bits). kke::ScriptTwoD turns it into tilemaps,
// atlases and objects (`twod.tiled`). Orthogonal maps; tile layers as CSV
// or base64 (plain, zlib or gzip; not zstd), finite or infinite; object,
// image and group layers; properties; tile animations.

// A custom property: its Tiled type ("string", "int", "float", "bool",
// "color", "file", "object", "class") and its value as text.
struct TiledProperty {
    std::string type = "string";
    std::string value;
    // The value as true or false.
    bool asBool() const { return value == "true" || value == "1"; }
    // The value as a number; the fallback when it is not one.
    double asNumber(double fallback = 0.0) const;
};
using TiledProperties = std::map<std::string, TiledProperty>;

// One object on a Tiled map: its id, name, type, box and properties.
struct TiledObject {
    int id = 0;
    std::string name, type; // type: Tiled 1.9+ calls it "class"
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f, rotation = 0.0f; // pixels, y down
    uint32_t gid = 0;       // a tile object (its x, y is the tile's bottom-left)
    bool point = false, ellipse = false, visible = true;
    std::vector<glm::vec2> polygon, polyline; // relative to x, y
    std::string text;
    TiledProperties properties;
};

// One tileset of a Tiled map: its image, tile size and special tiles.
struct TiledTileset {
    int firstGid = 1;
    std::string name;
    std::filesystem::path image; // empty: a collection of images (not supported for drawing)
    int imageWidth = 0, imageHeight = 0;
    int tileWidth = 0, tileHeight = 0, columns = 0, tileCount = 0, spacing = 0, margin = 0;
    // One frame of a tile's animation: a tile and how long it shows.
    struct Frame { int tile = 0; int ms = 100; };
    // What a tile has: properties, a type, animation and collision.
    struct Tile {
        TiledProperties properties;
        std::string type;
        std::vector<Frame> animation;
        bool collision = false; // drew shapes in Tiled's collision editor
    };
    std::map<int, Tile> tiles; // by local tile id; only tiles with something set
    TiledProperties properties;
};

// One layer of a Tiled map: tiles, objects or an image.
struct TiledLayer {
    // What the layer holds.
    enum class Kind : uint8_t { Tiles, Objects, Image };
    Kind kind = Kind::Tiles;
    std::string name;
    int x = 0, y = 0;          // tiles: the layer's first cell (infinite maps start anywhere)
    int width = 0, height = 0; // tiles
    std::vector<uint32_t> gids; // width * height, the top row first; with Tiled's flip bits
    glm::vec2 offset{0.0f};    // pixels, y down (group offsets added)
    glm::vec2 parallax{1.0f};
    float opacity = 1.0f;
    glm::vec4 tint{1.0f};
    bool visible = true;
    std::vector<TiledObject> objects;
    std::filesystem::path image;
    TiledProperties properties;
};

// A Tiled map: its size, tilesets and layers.
struct TiledMap {
    std::string orientation = "orthogonal";
    int x = 0, y = 0;                  // tiles: the first cell (an infinite map's layers can start anywhere)
    int width = 0, height = 0;         // tiles (an infinite map: its tile layers' bounds)
    int tileWidth = 0, tileHeight = 0; // pixels
    bool infinite = false;
    std::optional<glm::vec4> background;
    std::vector<TiledTileset> tilesets;
    std::vector<TiledLayer> layers; // bottom first; groups flattened into their layers
    TiledProperties properties;

    // The tileset a gid (flip bits allowed) belongs to, or null.
    const TiledTileset* tilesetFor(uint32_t gid) const;
};

// Tiled's flip bits on a gid, and the gid without them.
constexpr uint32_t kTiledFlipH = 0x80000000u, kTiledFlipV = 0x40000000u, kTiledFlipD = 0x20000000u, kTiledRotHex = 0x10000000u;
// The tile number without Tiled's flip flags.
inline uint32_t tiledGid(uint32_t raw) { return raw & ~(kTiledFlipH | kTiledFlipV | kTiledFlipD | kTiledRotHex); }

// Reads a file for the loader (the map and the tilesets it names), or nothing
// when it can't or may not (ScriptTwoD keeps games inside their folders).
using TiledReader = std::function<std::optional<std::string>(const std::filesystem::path&)>;

// Loads a .tmx or .tmj map (by its extension, else by its first character).
// False with `error` saying what is wrong.
[[nodiscard]] bool loadTiledMap(const std::filesystem::path& file, const TiledReader& read, TiledMap& out, std::string& error);

// "#rrggbb" / "#aarrggbb" (Tiled's order) as 0..1 RGBA, the values as written (sRGB).
[[nodiscard]] std::optional<glm::vec4> parseTiledColor(const std::string& text);

} // namespace kke
