# khy/rhi/GraphicsPipeline.h

A shader as the backend takes it: SPIR-V in, made by the Device (R1h). Vulkan keeps a VkShaderModule; the OpenGL ES 3 backend turns the SPIR-V into GLSL ES at build time and keeps that.

- `class ShaderModule`: A shader as the backend takes it: SPIR-V in, made by the Device (R1h). Vulkan keeps a VkShaderModule; the OpenGL ES 3 backend turns the SPIR-V into GLSL ES at build time and keeps that.
- `struct RenderPassRef`: The render pass a pipeline draws into, as a handle the caller passes on (the passes themselves move behind the RHI in R1i).
- `struct GraphicsPipelineDesc`: Everything a graphics pipeline is made from. The fixed state is khy::PipelineConfig's, in the RHI's words (R1f); the spans point at the caller's arrays and are read while createGraphicsPipeline runs.
- `inline bool needsFullRate(const GraphicsPipelineDesc& d)`: True when a pipeline must shade every pixel under variable-rate shading: it asks for it, blends (glass, smoke, fades, UI) or tests stencil (see-through). Coarse tiles on those show as blocks (G148), so they stay full rate as in other engines; opaque draws follow the rate image.
- `class GraphicsPipeline`: A graphics pipeline made by the Device.
- `void setHashedAlphaTest(bool on)`: PF10: cut-out leaves tested with a hashed (noise) threshold instead of a plain 0.5 test, at one sample per pixel (Wyman and McGuire 2017). Baked into the Vulkan scene pipelines made afterwards, so call it before any module makes one. The noise only settles under TAA or FSR 2. Other backends ignore it.
- `void setLiteShadingBits(uint32_t bits)`: Lite shading: bits of the lighting parts the Vulkan surface shaders are built without (engine/shaders/lighting_ubo.glsl kLite: 2 cloud shadows, 4 contact and ray shadow lookups, 8 decals and weather, 256 ground mist, 512 volumetric fog grid). Baked into the scene pipelines made afterwards. 0 = all parts, as always.
- `void setMaxAnisotropy(float level)`: The most anisotropic filtering textures made after this get (1 = off; the device may allow less). Default 8 (G461: a phone sets 2).
- `float maxAnisotropy()`: (see setMaxAnisotropy)
