#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// Many lights without a deferred path (ENG-F08, khy::ClusterLightPass).
// A deferred renderer pays for many lights with a G-buffer: no MSAA, no
// glass, a fat target read back per light. KHY stays forward and clusters
// instead (Olsson et al. 2012): the view is cut into a grid of cells, 24
// across, 14 down and 32 deep (thin near the camera, deep far away); once a
// frame a compute pass lists, per cell, the lights whose reach touches it,
// and each lit pixel walks only its cell's list. The 16 key lights
// (Lighting::lights, with shadows) are untouched; these are the many small
// ones beyond them (Lighting::manyLights): lamps, torches, sparks.
//
// Task 133e: the first slice runs from the eye to firstSlice metres and the
// rest grow evenly in log depth from there to the far distance (as id's
// Doom 2016 does), instead of starting at 0.1 m. Starting at 0.1 m spent a
// third of the slices on the first metre, so the far ones were 40 % deeper
// than each other and listed every lamp down a street (more than the 128 a
// cell keeps, so lamps went missing in cell-shaped steps). A light is also
// tested against the cell's four side planes, not only its box: far cells
// are long thin wedges whose box is much bigger than they are.
//
// Task 133f: the default cells are 24 across, 14 down and 32 deep, the first slice ending at 4 m.
// Soucouyant compared grids on the town at night (task 133e's runs, KHY_CLUSTER_GRID): 24x14x32@4 came
// within 0.1 ms of the best one tried, with 40 % fewer cells than 32x18x32 to list each frame and to keep
// in memory (10752 cells of 128 entries: 5.5 MB of light lists instead of 9.4 MB).
struct ClusterGrid {
    uint32_t x = 24, y = 14, z = 32;
    float firstSlice = 4.0f;      // view depth where the first slice ends (it starts at the eye)
    float farDistance = 300.0f;   // and where the last ends; lights past it are not drawn
    uint32_t maxPerCluster = 128; // lights a cell lists at most
};

// "24x14x32" (cells across, down, deep), optionally "@4" for the first slice's end in metres
// (KHY_CLUSTER_GRID); nullopt for anything else. Each count is 1..128 (deep: 2..128).
[[nodiscard]] std::optional<ClusterGrid> parseClusterGrid(const std::string& text);

// One light for the clustered pass: its place, colour and range.
struct ClusterLight {
    glm::vec3 position{0.0f}; // world space
    float range = 10.0f;      // metres; it reaches nothing past this
};

// A screen tile's four side planes through the eye, in view space, normals facing into the tile.
struct ClusterPlanes {
    glm::vec3 n[4];
    // Whether a sphere at view-space `c` with radius `r` is inside or within reach of all four.
    bool reaches(const glm::vec3& c, float r) const {
        for (const glm::vec3& k : n)
            if (glm::dot(k, c) < -r) return false;
        return true;
    }
};
// Tile (cx, cy)'s planes for perspective `proj` (Vulkan's flipped Y). cluster_lights.comp does the same.
ClusterPlanes clusterTilePlanes(const ClusterGrid& grid, uint32_t cx, uint32_t cy, const glm::mat4& proj);

// Whether a light at world `position` reaching `range` metres can touch any cell of the view: in front
// of the eye, nearer than the far distance and within reach of the screen's four edges. The lights
// that can't are left out before the cells are listed (Application, one view only).
bool clusterLightInView(const ClusterGrid& grid, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& position, float range);

// The slice (0 .. z-1) a view depth falls in; -1 behind the eye or past the far distance.
int clusterSlice(const ClusterGrid& grid, float viewDepth);
// The view depth where slice `s` starts (s = 0: the eye, s = 1: firstSlice, s = z: the far distance).
float clusterSliceDepth(const ClusterGrid& grid, float s);
// The cell index of pixel `pixel` (in a `screen`-pixel image) at view depth `viewDepth`; -1 outside.
int clusterIndex(const ClusterGrid& grid, const glm::vec2& pixel, const glm::vec2& screen, float viewDepth);
// For each cell, the lights (indices into `lights`) whose sphere touches it (its box and its four side planes),
// with a camera `view` and perspective `proj` (Vulkan's flipped Y). The CPU
// copy of engine/shaders/cluster_lights.comp.
std::vector<std::vector<uint32_t>> clusterLights(const ClusterGrid& grid, const std::vector<ClusterLight>& lights, const glm::mat4& view,
                                                 const glm::mat4& proj);

} // namespace khy
