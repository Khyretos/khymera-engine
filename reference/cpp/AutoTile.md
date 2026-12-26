# khy/AutoTile.h

Auto-tile rules, as in LDtk: after a paint, each cell looks at its 3x3 neighbourhood and the first rule that fits gives the tile to show there (a wall edge, a corner, a grass tuft). A map keeps its painted tiles; the rules decide what is drawn from them.

- `struct Rule`: / One rule: `pattern` is the 3x3 neighbourhood row by row, the row above the cell first (y + 1, as the map's y points up), each / row left to right, so index 4 is the cell itself. The first rule in a list whose nine cells all fit gives `out`.
- `struct Rect`: / A rectangle of cells, `x`, `y` the lower-left cell.
- `bool matches(const Tilemap& map, int x, int y, const Rule& rule)`: / True when the nine tiles around cell (x, y) of `map` fit `rule` (outside the map counts as empty).
- `uint16_t tileFor(const Tilemap& map, int x, int y, std::span<const Rule> rules)`: / The tile the first fitting rule gives for cell (x, y); the map's own tile when none fits.
- `int apply(const Tilemap& source, Tilemap& out, std::span<const Rule> rules, Rect region)`: / Runs the rules over `region` and one cell around it (a paint changes its neighbours' look too) and writes the result into / `out`, which must be the same size as `source`. Rules read `source`, never `out`, so the order of cells does not matter. / `out` cells outside that area keep what they had. Returns how many cells of `out` changed.
- `int applyAll(const Tilemap& source, Tilemap& out, std::span<const Rule> rules)`: / The same over the whole map.
- `bool rulesFromJson(const std::string& text, std::vector<Rule>& out, std::string* error = nullptr)`: / Rules from JSON text: `{"rules": [{"pattern": [9 numbers], "out": 5}, ...]}`. A pattern number is a tile id, -1 any, 0 empty, -2 / not empty. False, with the reason in `error`, when the text is not that.
- `std::string rulesToJson(std::span<const Rule> rules)`: / Rules as JSON text, the format rulesFromJson reads.
