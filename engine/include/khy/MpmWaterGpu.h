#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

namespace khy {

class MpmWater;
namespace rhi {
class Device;
}

// khy::MpmWater on the GPU (docs/OPTIMIZATION.md #46): the particles live
// in GPU memory and every substep is four compute passes
// (engine/shaders/mpm_p2g_tiled.comp, mpm_grid.comp, mpm_bodies.comp, mpm_g2p.comp),
// after a sort by grid block once a step (mpm_sort_*.comp, setSorted),
// all recorded into one submit a step; the step then reads back positions,
// velocities and what the water did to the bodies. Melting and freezing
// (Params::thermal) run there too: temperatures through the grid, solids'
// elastic stress, latent heat; the step also reads back each particle's
// temperature, melt progress and whether it is solid.
//
//     water.setGpu(khy::MpmWaterGpu::create(app.gpu()));
//
// Particles write the grid with integer atomics (fixed point), which every
// Vulkan GPU has, so the sums don't depend on the order the GPU runs them
// in. create() gives null on a software GPU such as lavapipe (the CPU is
// faster there) unless KHY_MPM_GPU=1; KHY_MPM_GPU=0 turns it off. It uses
// a compute queue of its own when there is one, else the graphics queue.
// One MpmWaterGpu serves one MpmWater.
class MpmWaterGpu {
public:
    // The water's steps on `device`; null when KHY_MPM_GPU=0, no queue fits, or its shaders fail (the CPU steps it).
    static std::shared_ptr<MpmWaterGpu> create(rhi::Device& device);
    ~MpmWaterGpu(); // waits for work in flight
    MpmWaterGpu(const MpmWaterGpu&) = delete;
    MpmWaterGpu& operator=(const MpmWaterGpu&) = delete;

    // Fixed point of the grid's mass and momentum (per particle mass) and
    // of the bodies' impulses (N s): engine/shaders/mpm_common.glsl has the same.
    static constexpr float kGridScale = 524288.0f;  // 2^19
    static constexpr float kImpulseScale = 16384.0f; // 2^14
    // Params::thermal: the grid's mass x temperature, and how many heat
    // zones the GPU takes (more: the water steps on the CPU).
    static constexpr float kHeatScale = 4096.0f;    // 2^12
    static constexpr size_t kMaxHeatZones = 32;

    // Used by MpmWater.
    // `substeps` of `dt` each; false = not finished in time (the water
    // skips this step and the GPU is used again once it has finished).
    bool step(MpmWater& water, float dt, int substeps);
    // The particles' full state (velocity gradients and volumes too) into
    // the water's arrays.
    void download(MpmWater& water);

    // Pipelined (off by default): step() submits the GPU's work and
    // returns at once; the next step() reads that work's results first.
    // The CPU no longer waits for the GPU every step (the Radeon PC lost
    // 11 to 14 ms a step to that wait at 150k particles), and what the
    // water shows, and what it did to the bodies, is one step late (1/60
    // s). Off: step() waits and reads back the step it just ran.
    void setPipelined(bool pipelined);
    bool pipelined() const; // (see setPipelined)

    // Sorted (on by default; KHY_MPM_GPU_SORT=0 turns it off): once a step
    // the particles are sorted by grid block on the GPU, and each substep's
    // particles -> grid pass adds them up in shared memory first
    // (engine/shaders/mpm_p2g_tiled.comp), with about 4 atomic adds on the grid a
    // particle instead of 108; grid -> particles walks the same order, so
    // neighbouring threads read neighbouring nodes. The grid sums are
    // integers, so both ways give the same water to the last bit. Off: the
    // straight version, kept to compare against.
    void setSorted(bool sorted);
    bool sorted() const; // (see setSorted)

private:
    struct Impl;
    explicit MpmWaterGpu(std::unique_ptr<Impl> impl); // create() makes it
    std::unique_ptr<Impl> m_impl;
};

} // namespace khy
