# khy/WfcRecipe.h

Credit: see khy/Wfc.h.

- `struct Recipe`: A Wave Function Collapse problem as data: tiles, rules, fixed cells, paths and counts.
- `struct Tile`: A tile of the recipe and its glyph for result maps.
- `struct Rule`: A rule between two tiles in a direction: allow, ban or turned.
- `enum Kind : uint8_t`: The kind of rule.
- `struct Fixed`: A cell that must hold a given tile.
- `struct Path`: A path the result must contain: the tiles it uses, its ends and exits.
- `struct Count`: How many of some tiles the result must have, at least and at most.
- `struct Paint`: One cell painted on the sample map.
- `bool overlap() const`: True when the recipe is made from a sample (overlap model).
- `struct Built`: What build() makes: everything a worker thread needs, owned.
- `[[nodiscard]] bool build(const Recipe& recipe, Built& out, std::string& error)`: False with a reason for a recipe that can't be built (an unknown piece in a rule, a sample with ragged rows, a size of 0, ...).
- `Outcome solve(const Built& built)`: Solves it here (call from a worker for anything big).
- `std::vector<std::string> charMap(const Built& built, const std::vector<int>& tiles)`: The finished grid as a character map, one string per row (square grids and the overlap model; the first layer of a cube). '?' for undecided.
- `std::string toLua(const Recipe& recipe)`: The recipe as a Lua table for wfc.solve{...} (the editor's Copy as Lua): what wfc.solve reads back gives the same problem.
