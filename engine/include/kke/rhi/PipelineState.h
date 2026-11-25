#pragma once

#include "kke/rhi/CommandList.h" // Stage

#include <cstdint>

namespace kke::rhi {

// A graphics pipeline's fixed state in the RHI's own words (docs/plans/rhi.md, R1f):
// what kke::PipelineConfig says, so a backend other than Vulkan can read it.
// How vertices make shapes: triangles (a list or a strip), lines or points.
enum class Topology : uint8_t { TriangleList, TriangleStrip, LineList, PointList };
// Which faces are not drawn: none, the back faces or the front faces.
enum class CullMode : uint8_t { None, Back, Front };
// The winding that makes a triangle face the camera: clockwise or counter-clockwise.
enum class FrontFace : uint8_t { Clockwise, CounterClockwise };
// What a colour is multiplied by when blended: 0, 1, the source alpha or colour, the target colour, or one minus those.
enum class BlendFactor : uint8_t { Zero, One, SrcAlpha, OneMinusSrcAlpha, SrcColor, OneMinusSrcColor, DstColor, OneMinusDstColor };
// How a depth or stencil test compares the new value with the stored one.
enum class CompareOp : uint8_t { Never, Less, Equal, LessOrEqual, Greater, NotEqual, GreaterOrEqual, Always };
// What a stencil test does to the stored value: keep it, zero it, replace it, or step it up or down (clamped).
enum class StencilOp : uint8_t { Keep, Zero, Replace, IncrementAndClamp, DecrementAndClamp };

// The push constants a pipeline takes: the stages (Stage bits) and the bytes.
struct PushRange {
    uint32_t stages = 0;
    uint32_t offset = 0;
    uint32_t size = 0; // 0: no push constants
};

// A vertex attribute's type: 1 to 4 floats, or 4 bytes read as 0..1.
enum class VertexFormat : uint8_t { Float, Float2, Float3, Float4, UByte4Norm };
// A vertex buffer slot: its binding number, the bytes from one vertex (or instance) to the next, and which it steps by.
struct VertexBinding {
    uint32_t binding = 0;
    uint32_t stride = 0;
    bool perInstance = false; // advances per instance, not per vertex
};
// One vertex attribute: its place, binding and format.
struct VertexAttribute {
    uint32_t location = 0;
    uint32_t binding = 0;
    VertexFormat format = VertexFormat::Float3;
    uint32_t offset = 0;
};

} // namespace kke::rhi
