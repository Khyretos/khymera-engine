# khy/HouseStatic.h

HouseStatic (G430, Kees 2026-12-08: "every breakable building stays one cheap static mesh until a player is near or hits it"): the dormant look of a house: every piece of its walls, floors and roof as boxes merged into one model (one part a material kind), optionally simplified for a far view with khy::hlodBake (khy/Hlod.h). Pure CPU. The house kit's house at the origin is moved and turned to where the game puts it (a layout's lot: position and yaw about the vertical).

- `struct Options`: How the static model is made.
- `ModelData model(const housekit::House& house, const Options& options = {})`: The house's pieces as one model in the house kit's space (no hlod simplification): a mesh for each kind of material.
- `HlodResult bake(const housekit::House& house, const Options& options, const glm::vec3& pos, float yaw)`: The model moved to `pos` (x, y, z) and turned `yaw` radians about the vertical (as khy::streetplan lots), simplified when options.ratio is under 1. The result's `model` is in town coordinates.
