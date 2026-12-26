# khy/ClothGpu.h

The cloth protection pass's pair search on the GPU (docs/CLOTH.md, "On the GPU"): which vertices may touch which triangles and which edges which edges, the part of Full protection that costs. The GPU looks at every candidate at once, where the CPU goes through dozens per vertex for each real pair in a crumpled pile. It runs on a queue of its own beside the frame, so the physics step waits only for the search, not for the frame being drawn.

- `class ClothGpu`: create() gives null when the GPU has no queue of its own for compute (the physics then searches on the CPU, as always). KHY_CLOTH_GPU=0 turns it off; KHY_CLOTH_GPU=shared uses the graphics queue instead (for testing on a GPU with one queue: the search then waits for the frame). The CPU also takes over whenever the GPU can't answer (more pairs than its buffers hold, which it grows for next time), and whenever it is the faster of the two here: the physics times both now and then (on a phone the GPU, busy drawing, can take longer than the CPU).
- `static std::shared_ptr<ClothGpu> create(rhi::Device& device)`: nullptr when KHY_CLOTH_GPU=0/off, there is no compute queue of its own (=shared tries the graphics one) or it fails.
- `struct Stats`: Counts of searches the GPU answered and declined.
- `Stats stats() const`: The counts.
- `void setTimes(double gpuMs, double cpuMs, bool onCpu)`: For RigidWorld: the averages it compares, and which one it picked.
- `bool search(std::vector<uint32_t>& words, uint32_t vertices, uint32_t edges, std::vector<uint32_t>& vt, std::vector<uint32_t>& ee, std::vector<uint32_t>& flags)`: For RigidWorld: the queries packed by the cloth pass (the layout is engine/shaders/cloth_pairs.comp's), answered as pairs of pass-wide indices and a flag per vertex. False: the CPU must do it.
