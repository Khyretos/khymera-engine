# khy/LdtkMap.h

Levels made in LDtk (https://ldtk.io), the free 2D level editor (MIT): a .ldtk project with its levels inside it or in .ldtkl files beside it ("save levels to separate files"). ENG-F19, docs/TWO_D.md "LDtk levels". This is the file reader only: what the project holds in LDtk's own units (pixels, y down, from each level's top-left). khy::ScriptTwoD turns it into tilemaps, atlases and objects (`twod.ldtk`).

- `struct LdtkField`: A field value (a level's or an entity's custom field): its LDtk type ("Int", "Float", "Bool", "String", "Multilines", "Color", "Point", "FilePath", "EntityRef", "LocalEnum.X", "ExternEnum.X", "Tile", "Array<...>"), and its value.
- `struct LdtkTileset`: One tileset of an LDtk project.
- `int tileAt(int x, int y) const`: The tile id at a pixel rectangle's top-left in the image.
- `struct LdtkTile`: One tile of a layer: where it is and which tile it shows.
- `struct LdtkEntity`: One entity of a level: its name, position and fields.
- `struct LdtkLayer`: One layer of a level.
- `enum class Kind : uint8_t`: What the layer holds: an int grid, entities, tiles or an auto layer.
- `struct LdtkLevel`: One level: its place, size and layers.
- `struct LdtkProject`: An LDtk project: its tilesets and levels.
- `const LdtkTileset* tileset(int uid) const`: A tileset by uid, or null.
- `[[nodiscard]] bool loadLdtk(const std::filesystem::path& file, const TiledReader& read, LdtkProject& out, std::string& error)`: Loads a .ldtk project, its separate level files too. False with `error` saying what is wrong.
