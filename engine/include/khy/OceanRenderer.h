#pragma once

#include "khy/Mesh.h"
#include "khy/Module.h"
#include "khy/Ocean.h"
#include "khy/Pipeline.h"
#include "khy/rhi/Device.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace khy {

class Application;

// A hull's real shape for khy::WaterMask, measured from its mesh: its half-width at
// kSlices places along it (+Z bow) and kLevels heights from its keel to its rail, and
// how low its bottom reaches at each place (the keel rises toward the ends). Between the
// samples the shader reads straight lines, which stay inside a hull's usual convex
// curves; next to a place outside the hull (past the bow, behind a transom) it reads
// nothing, so the sea is never left out where the hull isn't.
struct HullShape {
    static constexpr int kSlices = 32, kLevels = 6;
    float z0 = 0.0f, z1 = 0.0f;  // ship space: the stern and bow ends
    float y0 = 0.0f, y1 = 0.0f;  // the lowest keel and the rail
    std::array<float, kSlices> keel{};                    // the bottom's height at each place (y1 = no hull)
    std::array<float, static_cast<size_t>(kSlices) * kLevels> halfWidth{};     // [slice * kLevels + level], 0 = no hull
    // True when the shape is usable.
    bool valid() const { return z1 > z0 && y1 > y0; }
    // From triangles in ship space (indices in threes). Up to `top` (the rail), at most;
    // `inset` metres inside the outside, so its walls hide the seam.
    static HullShape fromTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, float top, float inset = 0.04f);
    // The half-width at (z, y), ship space; negative outside the hull.
    float halfWidthAt(float z, float y) const;
};

// A place the water is not drawn: the inside of a boat's hull, so waves don't
// show through its deck or bottom (khy::OceanRenderer::setMasks). Best with
// `shape` (khy::HullShape::fromTriangles of the hull's mesh): the water is left out
// exactly inside it. Without one, the hull is a rounded box in its own space (+Z bow,
// +Y up, +X port): the water's surface is left out where it lies inside the footprint
// |x/halfBeam|^n + |z/halfLength|^n < 1 and between `bottom` (the keel) and `top` (the
// gunwale), ship space: a ship rolled over on its side keeps the sea under its keel. The
// ends narrow: at s = z / halfLength the beam is halfBeam * (1 - bowTaper * s) toward
// the bow (s > 0) and halfBeam * (1 + sternTaper * s) toward the stern. Make it a little
// smaller than the hull's outside (the walls hide the seam). n = `roundness`: 2 an
// ellipse, 2.5 a ship's pointed ends, 6 nearly a box (a barge).
struct WaterMask {
    glm::vec3 position{0.0f};                 // world, the hull's origin
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f}; // world from ship space
    HullShape shape;                          // when valid(), the rest below is not used
    glm::vec3 centre{0.0f};                   // the footprint's centre in ship space
    float halfBeam = 1.0f, halfLength = 3.0f;
    float top = 1.0f;                          // ship space y
    float bottom = -1e6f;                      // ship space y (the keel)
    float roundness = 2.5f;
    float bowTaper = 0.0f, sternTaper = 0.0f; // 0 square .. 1 to a point
};

// Draws a khy::OceanWaves sea (shaders/ocean.*), reflecting the scene's
// sky (khy::Lighting::sky, drawn by the engine's khy::SkyRenderer). The sea is one static grid (uploaded once) that
// follows the camera in whole-cell steps; all wave motion happens in the
// vertex shader, so the CPU cost per frame is one push-constant block.
// Grid: `cells` x `cells` quads over `extent` metres (default 200x200
// over 160 m = 80k triangles; plenty for a sandbox view, trivial for any
// GPU made this decade — lower it for min-spec).
//
// farExtent > extent: the middle half of the grid keeps its fine cells and
// the outer cells grow toward the edge, so the same vertex count reaches a
// far horizon (a naval battle seen from 100 m away). Waves too short for a
// cell are faded out there (each vertex knows its cell size), so the
// distant sea never flickers.
class OceanRenderer {
public:
    OceanRenderer(Application& app, int cells = 200, float extent = 160.0f, float farExtent = 0.0f);
    // A surface of its own instead of the grid (a river): world positions,
    // y the height above the waves' level, the colour's red each vertex's
    // cell size (for the shader's wave fade). Draw it with cameraPos 0.
    OceanRenderer(Application& app, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, float cellSize);
    // Swaps that surface for a new one (a river whose flow changed): the old one is
    // handed back once the frames in flight are done with it.
    // A surface made again every frame (the breaking waves, khy/SurfBreakers.h) goes in HostVisible memory: no
    // upload wait.
    void setSurface(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Mesh::Memory memory = Mesh::Memory::DeviceLocal);
    // Draws the surface with these waves at `time`.
    void drawOcean(const RenderContext& ctx, const OceanWaves& waves, float time, const glm::vec3& cameraPos);
    // The hulls the water stays out of this frame (at most kMaxMasks; the rest are
    // ignored). Set before drawOcean each frame they move; an empty list clears them.
    static constexpr size_t kMaxMasks = 16;
    // Sets the masks that keep water out of hulls.
    void setMasks(const std::vector<WaterMask>& masks);
    // How many masks there are.
    size_t maskCount() const { return m_masks.size(); }
    // The shader's own test on the CPU (for tests): is the water at `world` left out?
    static bool masked(const WaterMask& m, const glm::vec3& world);

private:
    void makePipeline(Application& app); // its pipeline, and the mask layout shared per Application
    struct Shared; // the mask group's layout and an empty one (per Application)
    Application* m_app = nullptr;
    std::shared_ptr<Shared> m_shared;
    std::vector<WaterMask> m_masks;
    // Once there are masks: one buffer and group per frame in flight.
    std::array<std::unique_ptr<rhi::Buffer>, 2> m_maskBuffers;
    std::array<rhi::BindGroup, 2> m_maskGroups{};
    std::unique_ptr<Pipeline> m_ocean;
    std::unique_ptr<Mesh> m_grid;
    float m_cellSize;

public:
    ~OceanRenderer();
    OceanRenderer(const OceanRenderer&) = delete;
    OceanRenderer& operator=(const OceanRenderer&) = delete;
};

} // namespace khy
