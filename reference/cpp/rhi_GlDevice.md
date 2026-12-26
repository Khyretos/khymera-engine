# khy/rhi/GlDevice.h

The RHI on OpenGL 3.3 core and OpenGL ES 3.0 / WebGL2 (docs/plans/rhi.md, R2): for PCs and phones without a Vulkan driver, and later the browser. The GL tier draws the classic forward picture (the plan's table); the compute passes never run here.

- `class GlDevice final : public Device`: The device on OpenGL 3.3 core and OpenGL ES 3.0 / WebGL2.
- `struct Caps`: What the GL driver supports.
- `const Caps& caps() const`: What the GL driver supports.
- `CommandList& commandList()`: The device's one command list (GL plays commands at once).
- `void updateTexture(const Texture& texture, const void* pixels)`: New pixels for level 0 of an uncompressed texture this device made (data the CPU remakes each frame; GL orders it after earlier draws).
- `struct Target`: A colour (and depth-stencil) target the GL frame draws into. 0: the window.
- `Target createTarget(uint32_t width, uint32_t height, TextureFormat format, bool depth)`: `format`: RGBA8Srgb, RGBA8 or RGBA16F. Throws when the GL can't render to it.
- `Target createShadowTarget(uint32_t width, uint32_t height)`: A depth-only target whose depth a later pass reads through a sampler2DShadow (compare less-or-equal, linear: 2x2 PCF in hardware, as Vulkan's shadow sampler).
- `void destroyTarget(Target& target)`: frees its framebuffer, textures and sampler
- `TextureRef sampled(const Target& target) const`: The target's colour (or a shadow target's depth) as a texture for a later pass: linear, clamped.
- `void beginTarget(const Target& target, const float clear[4], bool clearIt = true)`: Draws into `target` from here on, the whole of it cleared to `clear` (depth 1, stencil 0) when `clearIt`.
- `void clearDepthRect(int32_t x, int32_t y, uint32_t width, uint32_t height)`: Clears the depth of the bound target inside x, y, width, height (pixels, from the bottom left) only: one tile of a shadow atlas whose other tiles keep what they hold (G610 r6: the far cascade kept between frames).
- `std::vector<uint8_t> readPixels(const Target& target)`: The target's colour as RGBA8 (RGBA16F: converted), row 0 at the top, as Vulkan reads it back.
- `void presentToWindow(const Target& target, uint32_t width, uint32_t height)`: Shows the target in the window's framebuffer (turned upright), scaled to width x height.
- `std::vector<uint8_t> readWindow(uint32_t width, uint32_t height)`: The window's picture as it is now (the scene and what was drawn over it), top row first like readPixels.
- `void beginWindowOverlay(uint32_t width, uint32_t height)`: Before drawing over the window with GL code of its own (the UI): the window's framebuffer bound, written as it is (no sRGB encoding), with no depth, cull, stencil or scissor left on.
- `void restoreState()`: After GL code of its own (RmlUi's and ImGui's GL3 renderers): the state this device keeps set, and nothing assumed about the rest.
