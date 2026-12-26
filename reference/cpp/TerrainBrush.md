# khy/TerrainBrush.h

The editor's terrain brush (task 63, docs/EDITOR.md "The Terrain panel"): one dab of a brush on a Terrain, and the ray that finds where the pointer touches the land. The panel calls applyBrush every frame the mouse button is down.

- `enum class TerrainBrushMode : uint8_t`: What a brush does.
- `struct TerrainBrush`: A brush's settings.
- `const char* terrainBrushName(TerrainBrushMode mode)`: The name of a mode ("Raise", "Flatten" ...).
- `bool terrainBrushFromName(const std::string& name, TerrainBrushMode& mode)`: The mode with that name (any case), or false.
- `Terrain::Rect applyBrush(Terrain& terrain, const TerrainBrush& brush, const glm::vec3& at, float seconds)`: One dab at `at` standing for `seconds` of the mouse being held (1 gives the whole effect of one click): returns the samples changed.
- `bool rayTerrain(const Terrain& terrain, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& hit)`: Where a ray first meets the land (a hole lets it through); false when it misses within `maxDistance`.
