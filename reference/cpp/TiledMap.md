# khy/TiledMap.h

Maps made in Tiled (https://www.mapeditor.org), the free 2D level editor: .tmx (XML) and .tmj (JSON) maps, with their tilesets inside the map or in .tsx/.tsj files beside it (ENG-F19, docs/TWO_D.md "Tiled maps"). This is the file reader only: what is in the map, in Tiled's own units (pixels, y down, tile ids with flip bits). khy::ScriptTwoD turns it into tilemaps, atlases and objects (`twod.tiled`). Orthogonal maps; tile layers as CSV or base64 (plain, zlib or gzip; not zstd), finite or infinite; object, image and group layers; properties; tile animations.

- `struct TiledProperty`: A custom property: its Tiled type ("string", "int", "float", "bool", "color", "file", "object", "class") and its value as text.
- `bool asBool() const`: The value as true or false.
- `double asNumber(double fallback = 0.0) const`: The value as a number; the fallback when it is not one.
- `struct TiledObject`: One object on a Tiled map: its id, name, type, box and properties.
- `struct TiledTileset`: One tileset of a Tiled map: its image, tile size and special tiles.
- `struct Frame`: One frame of a tile's animation: a tile and how long it shows.
- `struct Tile`: What a tile has: properties, a type, animation and collision.
- `struct TiledLayer`: One layer of a Tiled map: tiles, objects or an image.
- `enum class Kind : uint8_t`: What the layer holds.
- `struct TiledMap`: A Tiled map: its size, tilesets and layers.
- `const TiledTileset* tilesetFor(uint32_t gid) const`: The tileset a gid (flip bits allowed) belongs to, or null.
- `inline uint32_t tiledGid(uint32_t raw)`: The tile number without Tiled's flip flags.
- `[[nodiscard]] bool loadTiledMap(const std::filesystem::path& file, const TiledReader& read, TiledMap& out, std::string& error)`: Loads a .tmx or .tmj map (by its extension, else by its first character). False with `error` saying what is wrong.
- `[[nodiscard]] std::optional<glm::vec4> parseTiledColor(const std::string& text)`: "#rrggbb" / "#aarrggbb" (Tiled's order) as 0..1 RGBA, the values as written (sRGB).
