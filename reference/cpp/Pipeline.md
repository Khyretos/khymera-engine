# khy/Pipeline.h

Every knob a graphics pipeline in this engine might need to flip. Grid, particles, and the cube all go through this one config struct instead of each getting a bespoke Pipeline subclass — new draw styles (wireframe, skybox, UI-in-world, ...) are new configs, not new classes.

- `struct PipelineConfig`: Every knob a graphics pipeline in this engine might need to flip. Grid, particles, and the cube all go through this one config struct instead of each getting a bespoke Pipeline subclass — new draw styles (wireframe, skybox, UI-in-world, ...) are new configs, not new classes.
- `class Pipeline`: One graphics pipeline: shaders + fixed-function state for drawing geometry, configured by PipelineConfig above. This is the "lego piece" boundary — a new visual style is a new Pipeline instance with a new config, not a new code path in the renderer.
- `void bind(rhi::CommandList& list) const`: Binds the pipeline.
- `const rhi::GraphicsPipeline& gpu() const`: The backend's pipeline, for the command lists.
- `static rhi::GraphicsPipelineDesc describe(const PipelineConfig& config, std::span<const rhi::BindGroupLayout* const> layouts)`: `config` as the Device takes it (R1h): the fixed state, the vertex layout (khy::Vertex's when the config names none and uses vertex input) and `layouts` as the bind group layouts. The shaders and the pass are left for the caller; the spans point into `config` and `layouts`.
