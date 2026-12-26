# khy/City.h

Credit: original (task 60: no source found in the code, docs or notes, so written here). Related, not known as the source: Parish and Muller 2001, "Procedural Modeling of Cities" (a population map and roads that grow by themselves) and Chen et al. 2008, "Interactive Procedural Street Modeling" (direction fields). A city made of data (task 93, docs/CITY.md): population and direction maps that you paint, centres to grow from, a road graph that grows by itself and that you can drag, the blocks the roads close, the lots in each block, a style for each block and a score for how much a walk of a few minutes reaches. It knows nothing of drawing or the engine: the editor's City panel paints and shows it, and a game can read the same JSON (City::load) and put buildings on the lots. Unit-tested in tests/test_city.cpp.

- `enum class Style : uint8_t`: What a block is for. Auto picks from the population under it.
- `const char* styleName(Style s)`: The style's name ("Auto", "Residential" ...).
- `bool styleFromName(const std::string& name, Style& out)`: Finds a style from its name (any case); false when unknown.
- `enum class Use : uint8_t`: What a lot is for.
- `struct Params`: Everything the grower and the lot maker read.
- `struct Node`: One end or crossing of roads.
- `struct Edge`: A road between two nodes: main (0) or street (1); manual ones stay when the city grows again.
- `struct Lot`: A building plot: its middle, size, turn (radians) and use.
- `struct Block`: An area the roads close, with its lots and score.
- `class City`: A city: the maps, centres, roads, blocks and lots, and what changes them (docs/CITY.md).
- `void paintPopulation(const glm::vec2& at, float radius, float amount)`: ---- painting Adds `amount` (negative takes away) to the population round `at`, fading to nothing at `radius` metres.
- `void paintDirection(const glm::vec2& at, float radius, float angle)`: Turns the direction round `at` towards `angle` (radians; a quarter turn is the same direction).
- `float populationAt(const glm::vec2& at) const`: The population at a spot (bilinear), 0 outside.
- `float directionAt(const glm::vec2& at, bool* painted = nullptr) const`: The direction at a spot, and whether anyone painted it.
- `void addCentre(const glm::vec2& at)`: ---- centres
- `bool removeCentre(const glm::vec2& at, float radius)`: Takes away the centre nearest `at` within `radius`; false when none.
- `void grow()`: ---- roads Grows roads from every centre along the direction map where the population is enough. The roads grown before (not manual) are taken away first; blocks are made again.
- `void clearRoads()`: Takes away the grown roads and the blocks (manual roads stay).
- `bool moveNode(int node, const glm::vec2& to)`: Moves a node and makes the blocks again.
- `int nodeAt(const glm::vec2& at, float radius) const`: The node nearest `at` within `radius`, or -1.
- `void addRoad(const glm::vec2& from, const glm::vec2& to, float snap)`: Adds a manual road between two spots (a node within `snap` metres is used, else a new one) and makes the blocks again.
- `bool removeRoadAt(const glm::vec2& at, float radius)`: Takes away the road nearest `at` within `radius` (manual or grown); false when none.
- `void rebuildBlocks()`: ---- blocks Finds the blocks the roads close, fills them with lots and scores them (styles asked for earlier stay).
- `int blockAt(const glm::vec2& at) const`: The block holding a spot, or -1.
- `bool setStyle(int block, Style style)`: Sets what a block is for and fills it again.
- `nlohmann::json toJson() const`: ---- files
- `[[nodiscard]] static bool fromJson(const nlohmann::json& j, City& out, std::string* error = nullptr)`: False with the reason when the data is wrong.
- `[[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const`: 
- `[[nodiscard]] static bool load(const std::filesystem::path& file, City& out, std::string* error = nullptr)`: fromJson() on a file
