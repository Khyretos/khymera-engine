#pragma once

#include "khy/TwoD.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace khy::autotile {

/// Auto-tile rules, as in LDtk: after a paint, each cell looks at its 3x3 neighbourhood and the first rule that fits gives the tile
/// to show there (a wall edge, a corner, a grass tuft). A map keeps its painted tiles; the rules decide what is drawn from them.

/// What a pattern cell asks of the tile there. A tile id above 0 asks for exactly that tile.
inline constexpr int32_t kAny = -1;      ///< anything, including nothing and outside the map
inline constexpr int32_t kEmpty = 0;     ///< no tile (tile 0), or outside the map
inline constexpr int32_t kNotEmpty = -2; ///< any tile at all

/// One rule: `pattern` is the 3x3 neighbourhood row by row, the row above the cell first (y + 1, as the map's y points up), each
/// row left to right, so index 4 is the cell itself. The first rule in a list whose nine cells all fit gives `out`.
struct Rule {
    std::array<int32_t, 9> pattern{ kAny, kAny, kAny, kAny, kAny, kAny, kAny, kAny, kAny };
    uint16_t out = 0; ///< the tile to show (0: none)
};

/// A rectangle of cells, `x`, `y` the lower-left cell.
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
};

/// True when the nine tiles around cell (x, y) of `map` fit `rule` (outside the map counts as empty).
bool matches(const Tilemap& map, int x, int y, const Rule& rule);

/// The tile the first fitting rule gives for cell (x, y); the map's own tile when none fits.
uint16_t tileFor(const Tilemap& map, int x, int y, std::span<const Rule> rules);

/// Runs the rules over `region` and one cell around it (a paint changes its neighbours' look too) and writes the result into
/// `out`, which must be the same size as `source`. Rules read `source`, never `out`, so the order of cells does not matter.
/// `out` cells outside that area keep what they had. Returns how many cells of `out` changed.
int apply(const Tilemap& source, Tilemap& out, std::span<const Rule> rules, Rect region);

/// The same over the whole map.
int applyAll(const Tilemap& source, Tilemap& out, std::span<const Rule> rules);

/// Rules from JSON text: `{"rules": [{"pattern": [9 numbers], "out": 5}, ...]}`. A pattern number is a tile id, -1 any, 0 empty, -2
/// not empty. False, with the reason in `error`, when the text is not that.
bool rulesFromJson(const std::string& text, std::vector<Rule>& out, std::string* error = nullptr);

/// Rules as JSON text, the format rulesFromJson reads.
std::string rulesToJson(std::span<const Rule> rules);

} // namespace khy::autotile
