# khy/DungeonTheme.h

Credit: the idea of five corridor cell types (dead end, hallway, corner, junction, all-way) that a theme maps to pieces is catprisbrey/timchi_maze_generation (MIT, github.com/catprisbrey); the idea that a generator emits abstract markers (ground, wall, door, corridor straight/corner/T/cross, light, room centre, decor away from wall, ground clutter) and a theme maps markers to pieces with probabilities is the "theme graph" of a Godot 4.6 blueprint-dungeon plugin shown in a video (research/souls-dungeon-tools.md, row "Godot 4.6 procedural plugin"). Both are learned from and written anew here; no code is copied. The clutter fill is Wave Function Collapse (khy/Wfc.h, Gumin 2016).

- `enum class Corridor : uint8_t`: What a corridor cell is, by how many of its four sides are open.
- `const char* corridorMarker(Corridor kind)`: The marker kind of a corridor type: "corridor-dead-end", "corridor-straight", "corridor-corner", "corridor-tee", "corridor-cross".
- `struct CorridorCell`: One corridor cell and what it is. yaw (degrees, as Marker::yaw): straight 0 runs east-west and 90 north-south; a corner's open sides are (+x,+z) 0, (-x,+z) 90, (-x,-z) 180, (+x,-z) 270; a tee's closed side is -z 0, +x 90, +z 180, -x 270; a dead end's open side is +x 0, +z 90, -x 180, -z 270.
- `IsRoom roomTest(const Layout& layout)`: The room test of a layout: inside a node's rectangle, or a WFC room or door block.
- `std::vector<CorridorCell> classify(const Layout& layout, const IsRoom& isRoom)`: Every open cell that is not in a room, row by row, with its type. A cell with no open side is skipped.
- `struct PieceWant`: Which kit piece: a role (kit::Role name) with all of `all` tags and none of `none`.
- `struct Entry`: One rule: where a marker goes in a room or corridor, and which pieces it becomes.
- `struct Theme`: A theme: a name, the kit it picks from and its entries.
- `bool parse(const std::string& json, Theme& out, std::string* why = nullptr)`: Reads a theme from JSON text. False with `why` (line-free, names the entry) when it is not one.
- `bool load(const std::string& name, Theme& out, std::string* why = nullptr)`: Loads assets/themes/<name>.theme.json (KHY_THEMES_DIR first; the project's assets/themes folder when the layout runs in a project). False with `why` when missing or not valid.
- `void setFolders(std::vector<std::filesystem::path> folders)`: Looks for theme files only in these folders (tests); an empty list goes back to the usual ones.
- `std::vector<std::string> available()`: The names of the theme files found, sorted.
- `std::vector<std::string> unresolved(const Theme& theme)`: Checks a theme against a kit: every pick must find a piece (the entries that find none).
- `std::vector<int> assign(const Layout& layout, size_t themeCount)`: The theme (index into the list) each node takes: the entrance (the node of kind "entrance") 0, the boss room (kind "boss") the last, the rest by intensity in equal bands.
- `void dress(Context& ctx, const std::vector<std::string>& names)`: Dresses the layout: classifies the corridors, emits the markers and places the pieces of each room's theme (stage `ctx.stage()`). `names` is the theme graph (one or more). Fails the context when a theme cannot be loaded. Stats: theme-rooms, theme-markers, theme-pieces, theme-clutter, corridor-*.
- `struct Still`: A top-down picture of the layout (rooms tinted by theme, corridor types coloured, pieces as dots): RGBA, width * height * 4 bytes, `scale` pixels a cell. For stills and the editor's plan.
- `Still renderStill(const Layout& layout, int scale = 8, size_t themes = 1)`: `themes` is how many themes dressed it (their rooms get one tint each; 1 when it is not known).
- `bool writeStill(const Still& still, const std::string& path)`: Writes a still as a PNG. False when it cannot be written.
