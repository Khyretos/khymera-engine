#pragma once

// The editor's terrain brush (task 63, docs/EDITOR.md "The Terrain panel"): one dab of a brush on a Terrain, and the ray that
// finds where the pointer touches the land. The panel calls applyBrush every frame the mouse button is down.

#include "khy/Terrain.h"

#include <glm/glm.hpp>

namespace khy {

// What a brush does.
enum class TerrainBrushMode : uint8_t { Raise, Lower, Smooth, Flatten, Paint, CutHole, FillHole };

// A brush's settings.
struct TerrainBrush {
    TerrainBrushMode mode = TerrainBrushMode::Raise;
    float radius = 8.0f;         // metres
    float strength = 0.5f;       // 0..1: how hard it works
    int layer = 0;               // the layer Paint puts down (0..3)
    float flattenHeight = 0.0f;  // the world height Flatten levels to (the editor sets it where the stroke starts)
    // A level typed in the Terrain panel (G961): every stroke levels to flattenHeight, not to where it starts.
    bool flattenKeepsLevel = false;
    float metresPerSecond = 6.0f; // Raise and Lower at full strength
};

// The name of a mode ("Raise", "Flatten" ...).
const char* terrainBrushName(TerrainBrushMode mode);
// The mode with that name (any case), or false.
bool terrainBrushFromName(const std::string& name, TerrainBrushMode& mode);

// One dab at `at` standing for `seconds` of the mouse being held (1 gives the whole effect of one click): returns the samples changed.
Terrain::Rect applyBrush(Terrain& terrain, const TerrainBrush& brush, const glm::vec3& at, float seconds);

// Where a ray first meets the land (a hole lets it through); false when it misses within `maxDistance`.
bool rayTerrain(const Terrain& terrain, const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& hit);

} // namespace khy
