#pragma once

// Credit: original (task 60: no source found in the code, docs or notes, so written here). Related, not known as the source: Parish and Muller 2001, "Procedural Modeling of
// Cities" (a population map and roads that grow by themselves) and Chen et al. 2008, "Interactive Procedural Street
// Modeling" (direction fields).
// A city made of data (task 93, docs/CITY.md): population and direction maps that you paint, centres to grow from, a road
// graph that grows by itself and that you can drag, the blocks the roads close, the lots in each block, a style for each
// block and a score for how much a walk of a few minutes reaches. It knows nothing of drawing or the engine: the
// editor's City panel paints and shows it, and a game can read the same JSON (City::load) and put buildings on the lots.
// Unit-tested in tests/test_city.cpp.

#include <glm/glm.hpp>

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace khy::city {

// What a block is for. Auto picks from the population under it.
enum class Style : uint8_t { Auto, Residential, Shops, Mixed, Park, Work };
// The style's name ("Auto", "Residential" ...).
const char* styleName(Style s);
// Finds a style from its name (any case); false when unknown.
bool styleFromName(const std::string& name, Style& out);

// What a lot is for.
enum class Use : uint8_t { Home, Shop, Work };

// Everything the grower and the lot maker read.
struct Params {
    float size = 512.0f;        // metres along a side; the city lies from (-size/2, -size/2) to (size/2, size/2)
    int cells = 64;             // cells along a side of the population and direction maps
    uint32_t seed = 1;          // the same seed and maps grow the same roads
    float spacing = 64.0f;      // metres between side streets
    float step = 12.0f;         // metres a road grows at a time
    float minPopulation = 0.15f; // roads stop where the population is below this
    float roadHalfWidth = 6.0f; // metres from a road's middle to its edge
    float lotWidth = 12.0f;     // metres along the street
    float lotDepth = 16.0f;     // metres from the street
    float walk = 300.0f;        // metres reached on foot, for the score
    float minBlock = 400.0f;    // square metres: smaller blocks are left out
    float maxBlock = 60000.0f;  // square metres: bigger ones too (the outside of the roads)
};

// One end or crossing of roads.
struct Node {
    glm::vec2 p{ 0.0f };
};
// A road between two nodes: main (0) or street (1); manual ones stay when the city grows again.
struct Edge {
    int a = 0, b = 0;
    uint8_t kind = 1;
    bool manual = false;
};
// A building plot: its middle, size, turn (radians) and use.
struct Lot {
    glm::vec2 centre{ 0.0f }, size{ 0.0f };
    float angle = 0.0f;
    Use use = Use::Home;
};
// An area the roads close, with its lots and score.
struct Block {
    std::vector<glm::vec2> outline; // counter-clockwise, on the roads' middles
    glm::vec2 centre{ 0.0f };
    float area = 0.0f;
    Style style = Style::Auto;      // what was asked for
    Style resolved = Style::Residential; // what Auto turned into
    std::vector<Lot> lots;
    float score = 0.0f;             // 0..1: the share of homes, shops, work and park within a walk
};

// A city: the maps, centres, roads, blocks and lots, and what changes them (docs/CITY.md).
class City {
public:
    Params params;
    // The maps, params.cells squared, row by row from the corner (-size/2, -size/2).
    std::vector<float> population; // 0..1
    std::vector<float> direction;  // radians; where `directed` is 0 the map says nothing and roads run along x and z
    std::vector<uint8_t> directed;
    std::vector<glm::vec2> centres;
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<Block> blocks;

    // A city with empty maps (and `params` as given).
    explicit City(Params p = {});

    // ---- painting
    // Adds `amount` (negative takes away) to the population round `at`, fading to nothing at `radius` metres.
    void paintPopulation(const glm::vec2& at, float radius, float amount);
    // Turns the direction round `at` towards `angle` (radians; a quarter turn is the same direction).
    void paintDirection(const glm::vec2& at, float radius, float angle);
    // The population at a spot (bilinear), 0 outside.
    float populationAt(const glm::vec2& at) const;
    // The direction at a spot, and whether anyone painted it.
    float directionAt(const glm::vec2& at, bool* painted = nullptr) const;

    // ---- centres
    void addCentre(const glm::vec2& at);
    // Takes away the centre nearest `at` within `radius`; false when none.
    bool removeCentre(const glm::vec2& at, float radius);

    // ---- roads
    // Grows roads from every centre along the direction map where the population is enough. The roads grown before
    // (not manual) are taken away first; blocks are made again.
    void grow();
    // Takes away the grown roads and the blocks (manual roads stay).
    void clearRoads();
    // Moves a node and makes the blocks again.
    bool moveNode(int node, const glm::vec2& to);
    // The node nearest `at` within `radius`, or -1.
    int nodeAt(const glm::vec2& at, float radius) const;
    // Adds a manual road between two spots (a node within `snap` metres is used, else a new one) and makes the blocks again.
    void addRoad(const glm::vec2& from, const glm::vec2& to, float snap);
    // Takes away the road nearest `at` within `radius` (manual or grown); false when none.
    bool removeRoadAt(const glm::vec2& at, float radius);

    // ---- blocks
    // Finds the blocks the roads close, fills them with lots and scores them (styles asked for earlier stay).
    void rebuildBlocks();
    // The block holding a spot, or -1.
    int blockAt(const glm::vec2& at) const;
    // Sets what a block is for and fills it again.
    bool setStyle(int block, Style style);

    // ---- files
    nlohmann::json toJson() const;
    // False with the reason when the data is wrong.
    [[nodiscard]] static bool fromJson(const nlohmann::json& j, City& out, std::string* error = nullptr);
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    [[nodiscard]] static bool load(const std::filesystem::path& file, City& out, std::string* error = nullptr); // fromJson() on a file

    static constexpr size_t kMaxNodes = 3000, kMaxBlocks = 1500, kMaxLotsPerBlock = 400;

private:
    int cellIndex(int x, int z) const { return z * params.cells + x; } // a grid cell's index, row by row
    int addNode(const glm::vec2& p);  // a new road node; its index
    void addEdgeIfNew(int a, int b, uint8_t kind, bool manual); // a road a-b unless one joins them already
    void splitEdge(size_t edge, int middle); // the road now ends at `middle`; a new one goes on to its old end
    void fillLots(Block& b) const;    // cuts the block into building lots (parks get none)
    // A style the player gave a block, and where that block lay.
    struct StyleMemory {
        glm::vec2 at;
        Style style;
    };
    std::vector<StyleMemory> m_styles; // what was asked for, by where the block lies (survives growing again)
};

} // namespace khy::city
