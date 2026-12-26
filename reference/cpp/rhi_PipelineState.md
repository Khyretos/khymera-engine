# khy/rhi/PipelineState.h

A graphics pipeline's fixed state in the RHI's own words (docs/plans/rhi.md, R1f): what khy::PipelineConfig says, so a backend other than Vulkan can read it. How vertices make shapes: triangles (a list or a strip), lines or points.

- `enum class Topology : uint8_t`: A graphics pipeline's fixed state in the RHI's own words (docs/plans/rhi.md, R1f): what khy::PipelineConfig says, so a backend other than Vulkan can read it. How vertices make shapes: triangles (a list or a strip), lines or points.
- `enum class CullMode : uint8_t`: Which faces are not drawn: none, the back faces or the front faces.
- `enum class FrontFace : uint8_t`: The winding that makes a triangle face the camera: clockwise or counter-clockwise.
- `enum class BlendFactor : uint8_t`: What a colour is multiplied by when blended: 0, 1, the source alpha or colour, the target colour, or one minus those.
- `enum class CompareOp : uint8_t`: How a depth or stencil test compares the new value with the stored one.
- `enum class StencilOp : uint8_t`: What a stencil test does to the stored value: keep it, zero it, replace it, or step it up or down (clamped).
- `struct PushRange`: The push constants a pipeline takes: the stages (Stage bits) and the bytes.
- `enum class VertexFormat : uint8_t`: A vertex attribute's type: 1 to 4 floats, or 4 bytes read as 0..1.
- `struct VertexBinding`: A vertex buffer slot: its binding number, the bytes from one vertex (or instance) to the next, and which it steps by.
- `struct VertexAttribute`: One vertex attribute: its place, binding and format.
