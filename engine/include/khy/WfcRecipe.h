#pragma once
// Credit: see khy/Wfc.h.

// A Wave Function Collapse problem written down as data (task 162,
// docs/WFC.md): what Lua's wfc.solve{...} reads, what the editor's Wave
// Function Collapse view shows and edits, and what a file can hold. build()
// turns it into the solver's Problem (khy/Wfc.h) with its tile set or
// overlap model (khy/WfcModels.h); describe() turns a finished grid back
// into named pieces.

#include "khy/Wfc.h"
#include "khy/WfcModels.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace khy::wfc {

// A Wave Function Collapse problem as data: tiles, rules, fixed cells, paths and counts.
struct Recipe {
    std::string name;   // shown in the editor ("" = "wfc 1", ...)
    std::string source; // the script that made it

    // ---- the simple tiled model
    Grid grid = Grid::Square;
    int width = 8, height = 8, depth = 1;
    bool wrap[3] = { false, false, false };
    // A tile of the recipe and its glyph for result maps.
    struct Tile {
        TileDef def;
        std::string glyph; // one character for result maps ("" = the name's first letter)
    };
    std::vector<Tile> tiles;
    // A rule between two tiles in a direction: allow, ban or turned.
    struct Rule {
        std::string a, b; // copy names ("corner@1") or piece names (every copy: allow/ban; turned: as given)
        int dir = 0;
        // The kind of rule.
        enum Kind : uint8_t { Allow, Ban, Turned } kind = Allow;
    };
    std::vector<Rule> rules;
    // A cell that must hold a given tile.
    struct Fixed {
        int x = 0, y = 0, z = 0;
        std::string tile; // a copy name, or a piece name for any of its copies
    };
    std::vector<Fixed> fixed;
    std::vector<std::string> border;    // pieces the border may hold (empty: any)
    std::vector<std::string> notBorder; // pieces the border may not hold
    // A path the result must contain: the tiles it uses, its ends and exits.
    struct Path {
        std::vector<std::string> tiles;
        std::vector<Fixed> ends; // .tile unused
        std::vector<std::pair<std::string, std::vector<int>>> exits; // piece -> its open sides (as listed in TileDef::sides order... solver dirs of copy 0)
    };
    std::optional<Path> path;
    // How many of some tiles the result must have, at least and at most.
    struct Count {
        std::vector<std::string> tiles;
        int min = -1, max = -1;
    };
    std::vector<Count> counts;

    // ---- the overlapping model (used when `sample` is not empty)
    std::vector<std::string> sample; // rows of characters
    int n = 3, symmetry = 8;
    bool periodicInput = true;
    // One cell painted on the sample map.
    struct Paint {
        int x = 0, y = 0;
        char glyph = '#';
    };
    std::vector<Paint> paint; // output characters fixed before solving

    Options options;

    // True when the recipe is made from a sample (overlap model).
    bool overlap() const { return !sample.empty(); }
};

// What build() makes: everything a worker thread needs, owned.
struct Built {
    Problem problem;
    std::unique_ptr<TileSet> tiles;        // tiled model
    std::unique_ptr<OverlapModel> overlap; // overlapping model
    int outW = 0, outH = 0;                // overlap output size
    std::vector<std::string> glyphs;       // per solver tile (tiled)
};

// False with a reason for a recipe that can't be built (an unknown piece in
// a rule, a sample with ragged rows, a size of 0, ...).
[[nodiscard]] bool build(const Recipe& recipe, Built& out, std::string& error);

// Solves it here (call from a worker for anything big).
Outcome solve(const Built& built);

// The finished grid as a character map, one string per row (square grids
// and the overlap model; the first layer of a cube). '?' for undecided.
std::vector<std::string> charMap(const Built& built, const std::vector<int>& tiles);

// The recipe as a Lua table for wfc.solve{...} (the editor's Copy as Lua):
// what wfc.solve reads back gives the same problem.
std::string toLua(const Recipe& recipe);

} // namespace khy::wfc
