# khy/FluidGpu.h

The particle liquid's neighbour search on the GPU (docs/OPTIMIZATION.md #45): the 27-cell queries that cost about half of a khy::ParticleFluid step on the CPU, done by one GPU thread per particle (engine/shaders/fluid_neighbours.comp). It runs on a queue of its own beside the frame, so the step waits only for the search.

- `class FluidGpu : public FluidNeighbourSearch`: create() gives null when the GPU has no queue of its own for compute (the fluid then searches on the CPU, as always). KHY_FLUID_GPU=0 turns it off; KHY_FLUID_GPU=shared uses the graphics queue instead (a GPU with one queue, such as lavapipe: the search then waits for the frame); KHY_FLUID_GPU_CHECK=1 has the fluid search on both and count any difference (ParticleFluid::searchStats(); slow). The fluid itself keeps to whichever of GPU and CPU is faster on this machine.
- `static std::shared_ptr<FluidGpu> create(rhi::Device& device)`: The search on `device`, or null (see above: no compute queue of its own, KHY_FLUID_GPU=0, or its shader failed).
