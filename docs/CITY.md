# Cities as data

`kke/City.h` (task 93) is a city made of data, with no drawing in it: maps you paint, centres to grow from, a road graph, the blocks the roads close, the lots in each block, a style for each block and a score. The editor's [City streets panel](EDITOR.md#city-streets-task-93) paints and shows it; a game can read the same JSON and put buildings on the lots.

| Part | Is |
|---|---|
| **Population map** | `cells x cells` numbers 0 to 1 over a `size` metre square (512 m, 64 cells by default). Roads grow only where it is at least `minPopulation`. |
| **Direction map** | an angle for each painted cell: which way streets run there. A quarter turn is the same direction; where nothing is painted, streets run along x and z. |
| **Centres** | places roads grow from: four main roads from each, along the direction map. With none placed, Grow starts from the most populated spot. |
| **Roads** | nodes and edges. Main roads (from a centre) and streets (branches every `spacing` metres, a quarter turn off). A road that meets another ends on it (splitting it) or on a node close by. `manual` roads (drawn by you) stay when the city grows again. |
| **Blocks** | the areas the roads close (faces of the road graph; dead ends cut off; areas under `minBlock` or over `maxBlock` left out). |
| **Lots** | plots (`lotWidth` x `lotDepth`) on a grid turned to the block's smallest box, kept where all four corners are at least a road's half width inside the block. |
| **Styles** | `Auto` (from the population under the block: over 0.75 Shops, over 0.4 Mixed, else Residential), `Residential`, `Shops`, `Mixed`, `Park` (no lots), `Work`. A style you set is remembered by where the block lies, so growing again keeps it. |
| **Score** | 0 to 1 for each block: how many of home, shop, work and park lie within `walk` metres of its middle (a quarter each). |

The same seed and maps grow the same roads.

## From C++

```cpp
kke::city::City city;                         // 512 m, 64 x 64 cells
city.paintPopulation({0, 0}, 150.0f, 1.0f);   // where, radius in metres, amount
city.paintDirection({0, 0}, 100.0f, 0.35f);   // radians
city.addCentre({0, 0});
city.grow();                                  // roads, blocks, lots, score
for (const auto& block : city.blocks)
    for (const auto& lot : block.lots) placeBuilding(lot.centre, lot.size, lot.angle, lot.use);
city.moveNode(city.nodeAt({40, 0}, 5.0f), {44, 3});   // drag a road: blocks and lots follow
city.save("city/town.json");
```

## The file

`city/<name>.json` (format `kke-city-1`): the settings, both maps (`population` numbers, `direction` numbers or `null` where unpainted), `centres`, `nodes`, `roads` (`a`, `b`, `kind`, `manual`) and `styles`. Blocks and lots are made again when it loads. `City::fromJson` refuses a wrong file with the reason (`population must hold cells x cells numbers`).

Unit-tested in `tests/test_city.cpp`.
