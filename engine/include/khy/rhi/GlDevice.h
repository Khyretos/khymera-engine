#pragma once

// The RHI on OpenGL 3.3 core and OpenGL ES 3.0 / WebGL2 (docs/plans/rhi.md, R2):
// for PCs and phones without a Vulkan driver, and later the browser. The GL
// tier draws the classic forward picture (the plan's table); the compute
// passes never run here.
//
// Conventions:
// - The device keeps Vulkan's image layout: row 0 of a target is the top of
//   the picture, the same projection matrices work, and readPixels() gives
//   the rows in the order a Vulkan read-back does. Only presentToWindow()
//   turns the picture over. (So triangles wind the other way in GL's window
//   space: the device swaps the front face.)
// - Shaders are the engine's SPIR-V, turned into GLSL by SPIRV-Cross when a
//   pipeline is made (GlShaderCross.h).
// - The command list plays each call at once on the context's thread.

#include "khy/rhi/Device.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace khy::rhi {

// The device on OpenGL 3.3 core and OpenGL ES 3.0 / WebGL2.
class GlDevice final : public Device {
// What the GL driver supports.
public:
    struct Caps {
        bool es = false;
        int major = 0, minor = 0;
        bool bc7 = false;  // GL_ARB_texture_compression_bptc / EXT_texture_compression_bptc
        bool astc = false; // GL_KHR_texture_compression_astc_ldr
        float maxAnisotropy = 1.0f; // 1: none
        bool storageBuffers = false; // GL 4.3 / ES 3.1
        std::string vendor, renderer, version;
    };

    // The context must be current. `getProc`: its loader (SDL_GL_GetProcAddress,
    // eglGetProcAddress). Throws std::runtime_error when a function is missing.
    GlDevice(void* (*getProc)(const char* name), bool es);
    ~GlDevice() override;
    GlDevice(const GlDevice&) = delete;
    GlDevice& operator=(const GlDevice&) = delete;

    // What the GL driver supports.
    const Caps& caps() const;
    // The device's one command list (GL plays commands at once).
    CommandList& commandList();

    std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc, const void* initial = nullptr) override; // rhi::Device's, on GL
    std::unique_ptr<BindGroupLayout> createBindGroupLayout(std::span<const BindingLayout> bindings) override; // rhi::Device's, on GL
    BindGroup createBindGroup(const BindGroupLayout& layout) override; // rhi::Device's, on GL
    void writeBindGroup(BindGroup group, const BindGroupLayout& layout, std::span<const BindingWrite> writes) override; // rhi::Device's, on GL
    void releaseBindGroup(BindGroup group) override; // rhi::Device's, on GL
    std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels) override; // rhi::Device's, on GL
    // New pixels for level 0 of an uncompressed texture this device made
    // (data the CPU remakes each frame; GL orders it after earlier draws).
    void updateTexture(const Texture& texture, const void* pixels);
    std::unique_ptr<ShaderModule> createShaderModule(std::span<const uint32_t> spirv) override; // rhi::Device's, on GL
    std::unique_ptr<GraphicsPipeline> createGraphicsPipeline(const GraphicsPipelineDesc& desc) override; // rhi::Device's, on GL

    // A colour (and depth-stencil) target the GL frame draws into. 0: the window.
    struct Target {
        uint32_t framebuffer = 0, color = 0, depth = 0;
        uint32_t sampler = 0;       // how a later pass samples it (sampled())
        bool depthTexture = false;  // a shadow target: `depth` is a texture, `color` none
        uint32_t width = 0, height = 0;
        TextureFormat format = TextureFormat::RGBA8Srgb;
    };
    // `format`: RGBA8Srgb, RGBA8 or RGBA16F. Throws when the GL can't render to it.
    Target createTarget(uint32_t width, uint32_t height, TextureFormat format, bool depth);
    // A depth-only target whose depth a later pass reads through a sampler2DShadow
    // (compare less-or-equal, linear: 2x2 PCF in hardware, as Vulkan's shadow sampler).
    Target createShadowTarget(uint32_t width, uint32_t height);
    void destroyTarget(Target& target); // frees its framebuffer, textures and sampler
    // The target's colour (or a shadow target's depth) as a texture for a later pass: linear, clamped.
    TextureRef sampled(const Target& target) const;
    // Draws into `target` from here on, the whole of it cleared to `clear` (depth 1, stencil 0) when `clearIt`.
    void beginTarget(const Target& target, const float clear[4], bool clearIt = true);
    // Clears the depth of the bound target inside x, y, width, height (pixels, from the bottom left) only: one tile of a
    // shadow atlas whose other tiles keep what they hold (G610 r6: the far cascade kept between frames).
    void clearDepthRect(int32_t x, int32_t y, uint32_t width, uint32_t height);
    // The target's colour as RGBA8 (RGBA16F: converted), row 0 at the top, as Vulkan reads it back.
    std::vector<uint8_t> readPixels(const Target& target);
    // Shows the target in the window's framebuffer (turned upright), scaled to width x height.
    void presentToWindow(const Target& target, uint32_t width, uint32_t height);
    // The window's picture as it is now (the scene and what was drawn over
    // it), top row first like readPixels.
    std::vector<uint8_t> readWindow(uint32_t width, uint32_t height);
    // Before drawing over the window with GL code of its own (the UI): the
    // window's framebuffer bound, written as it is (no sRGB encoding), with
    // no depth, cull, stencil or scissor left on.
    void beginWindowOverlay(uint32_t width, uint32_t height);
    // After GL code of its own (RmlUi's and ImGui's GL3 renderers): the
    // state this device keeps set, and nothing assumed about the rest.
    void restoreState();

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace khy::rhi
