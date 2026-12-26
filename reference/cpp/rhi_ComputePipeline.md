# khy/rhi/ComputePipeline.h

Everything a compute pipeline is made from: one shader, its bind group layouts (set 0, 1, ...), its push constants and its specialization constants.

- `struct ComputePipelineDesc`: Everything a compute pipeline is made from: one shader, its bind group layouts (set 0, 1, ...), its push constants and its specialization constants.
- `class ComputePipeline`: A compute pipeline made by the Device (Device::createComputePipeline).
