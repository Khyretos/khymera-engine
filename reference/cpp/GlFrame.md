# khy/GlFrame.h

The GL tier's frame (docs/plans/rhi.md R2): what Application draws with when KHY_RENDERER=gl or gles. A small frame of its own rather than the Vulkan Renderer behind an abstraction: the key light's shadow cascades, the scene into RGBA16F (the sky first), then the tone map into 8-bit colour, shown in the window or read back for a screenshot. The CPU side is the Vulkan frame's: LightingBuffer::compose, SkyResolver, ShadowMap's cascades, makePostParams. What needs compute (GI, rays, volumetric fog, the cloud noise, GPU culling) is off on this tier.

- `enum class GpuBackend : uint8_t`: Which GPU API the game draws with: Vulkan, desktop GL 3.3 core or GLES 3.0.
- `const char* gpuBackendName(GpuBackend backend)`: "Vulkan", "OpenGL", "OpenGL ES"
- `enum class GpuChoice : uint8_t`: What to start with (docs/plans/rhi.md R4). The player's choice is settings.json's graphics.renderer; KHY_RENDERER (development builds) wins over it: "auto" (Vulkan where it starts, else GL, else GLES), "vulkan", "gl" or "gles". Anything else is auto.
- `GpuChoice gpuChoiceFromName(const std::string& name)`: "vulkan", "gl", "gles"; anything else is Auto
- `const char* gpuChoiceName(GpuChoice choice)`: "auto", "vulkan", "gl", "gles"
- `struct GpuStart`: Which renderer to start with and who chose it.
- `GpuStart gpuStartChoice(const std::string& saved)`: KHY_RENDERER, else `saved` (settings.json's graphics.renderer).
- `std::vector<GpuBackend> gpuBackendsToTry(const GpuStart& start)`: The APIs to try, in order: auto and a player's choice fall back to the next ones (Vulkan, GL, GLES) so a bad choice never leaves the game unable to start; a forced one is tried alone.
- `bool isSoftwareGlRenderer(const std::string& renderer)`: A GL driver that draws on the CPU (Mesa's llvmpipe and softpipe, SwiftShader, Windows' GDI Generic), from its GL_RENDERER string.
- `void prepareGlWindow(GpuBackend backend)`: Sets SDL's GL attributes for `backend` (before the window is made).
- `std::string tierShader(bool glTier, const std::string& path)`: A shader for the backend in use: "shaders/x.frag.spv" as it is on Vulkan, "shaders/x.gl.frag.spv" (its KHY_GL_TIER variant) on GL; the same for a ".vert.spv" that has a variant (one that reads the lighting block).
- `std::unique_ptr<rhi::Texture> loadDeviceTexture(rhi::Device& device, const std::string& path, bool srgb, rhi::Wrap wrap = rhi::Wrap::Repeat, bool nearest = false)`: An 8-bit image file (or a glTF's embedded one) with its mips, made on the CPU the way khy::Texture makes them (sRGB-correct for colour). Null when it doesn't load. `wrap` and `nearest` as rhi::TextureDesc's (a sprite atlas: Clamp, and nearest for pixel art).
- `std::unique_ptr<rhi::Texture> makeDeviceTexture(rhi::Device& device, const uint8_t* rgba, uint32_t width, uint32_t height, bool srgb, rhi::Wrap wrap = rhi::Wrap::Repeat, bool nearest = false)`: The same from RGBA8 pixels in memory (khy::Texture's mip chain, anisotropic).
- `class GlFrame`: The frame of the OpenGL tier.
- `rhi::GlDevice& device()`: The device.
- `const rhi::BindGroupLayout& lightingLayout() const`: Set 0 (the lighting block, the sky's reflections) and set 1 (the shadow map twice: cascades, point shadows) of every lit pipeline.
- `const rhi::BindGroupLayout& shadowLayout() const`: set 1's layout
- `rhi::BindGroup lightingGroup() const`: set 0 itself
- `rhi::BindGroup shadowGroup() const`: set 1 itself
- `uint32_t tileResolution() const`: The shadow atlas: one tile per cascade, `tileResolution()` texels a side.
- `glm::vec4 tileRect(uint32_t cascade) const`: x, y (top left), width, height in 0..1
- `const SkyEnvironment& prepareSky(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient)`: The sky for this frame: resolved on the CPU (SkyResolver), uploaded when it changed. Off async, every frame waits for the reflections (screenshots).
- `void setSkyAsync(bool on)`: (see prepareSky)
- `void updateLighting(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj, const glm::vec4* cascadeScaleOffsets, float skyTime, const SkyLife& life = {})`: The lighting block for this frame (LightingBuffer::compose). life: the sky as drawn (drawnSkyLife: the game's times the player's); G911: its cloudVolume above 0 draws the GL tier's cumulus heaps (sky.frag cloudHeapsGl).
- `rhi::CommandList& beginShadow(uint32_t cascade, bool keepOthers = false)`: Starts drawing cascade `cascade` of the shadow atlas (the first clears it all). keepOthers (G610 r6: the far cascade kept from an earlier frame): only this cascade's tile is cleared, the others keep their depth.
- `rhi::CommandList& beginScene(uint32_t width, uint32_t height, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& clearScene)`: Starts the scene at `width` x `height` and draws the sky. clearScene: the HDR scene value behind everything where no sky is drawn (sceneClearColor of the game's colour).
- `void drawSky(rhi::CommandList& list, const glm::mat4& view, const glm::mat4& proj)`: The sky for one camera into the viewport and scissor set on `list` (G640 r2: split screen, a view each).
- `rhi::CommandList& toneMap(const PostParams& post, const std::array<glm::vec4, 3>& colorRows)`: The tone map into the 8-bit picture (sRGB-encoded, `width()` x `height()`), left bound: what draws over the 3D view before the UI (Lua's 2D layer) draws on the returned list, as on Vulkan's targets.
- `void present()`: That picture into the window's back buffer; the UI draws over it (GL's own conventions there: bottom row first), then swap() shows it (`capture`: the window's picture read back first, top row first).
- `void swap(std::vector<uint8_t>* capture)`: (see present)
- `uint32_t windowWidth() const`: the window's back buffer, pixels
- `uint32_t windowHeight() const`: (and its height)
- `uint32_t width() const`: The width.
- `uint32_t height() const`: The height.
