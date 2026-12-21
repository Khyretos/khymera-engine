#pragma once

// The GL tier's frame (docs/plans/rhi.md R2): what Application draws with
// when KHY_RENDERER=gl or gles. A small frame of its own rather than the
// Vulkan Renderer behind an abstraction: the key light's shadow cascades,
// the scene into RGBA16F (the sky first), then the tone map into 8-bit
// colour, shown in the window or read back for a screenshot. The CPU side
// is the Vulkan frame's: LightingBuffer::compose, SkyResolver, ShadowMap's
// cascades, makePostParams. What needs compute (GI, rays, volumetric fog,
// the cloud noise, GPU culling) is off on this tier.

#include "khy/Sky.h"
#include "khy/ToneMap.h"
#include "khy/rhi/Device.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct SDL_Window;

namespace khy {

struct Lighting;
class Pipeline;
namespace rhi {
class GlDevice;
class CommandList;
}

// Which GPU API the game draws with: Vulkan, desktop GL 3.3 core or GLES 3.0.
enum class GpuBackend : uint8_t { Vulkan, Gl, Gles };
const char* gpuBackendName(GpuBackend backend); // "Vulkan", "OpenGL", "OpenGL ES"

// What to start with (docs/plans/rhi.md R4). The player's choice is
// settings.json's graphics.renderer; KHY_RENDERER (development builds) wins
// over it: "auto" (Vulkan where it starts, else GL, else GLES), "vulkan",
// "gl" or "gles". Anything else is auto.
enum class GpuChoice : uint8_t { Auto, Vulkan, Gl, Gles };
GpuChoice gpuChoiceFromName(const std::string& name); // "vulkan", "gl", "gles"; anything else is Auto
const char* gpuChoiceName(GpuChoice choice); // "auto", "vulkan", "gl", "gles"
// Which renderer to start with and who chose it.
struct GpuStart {
    GpuChoice choice = GpuChoice::Auto;
    bool forced = false;  // KHY_RENDERER: that API or nothing (a developer testing it)
    std::string source;   // for the log: "KHY_RENDERER", "settings" or "default"
};
// KHY_RENDERER, else `saved` (settings.json's graphics.renderer).
GpuStart gpuStartChoice(const std::string& saved);
// The APIs to try, in order: auto and a player's choice fall back to the
// next ones (Vulkan, GL, GLES) so a bad choice never leaves the game unable
// to start; a forced one is tried alone.
std::vector<GpuBackend> gpuBackendsToTry(const GpuStart& start);
// A GL driver that draws on the CPU (Mesa's llvmpipe and softpipe, SwiftShader,
// Windows' GDI Generic), from its GL_RENDERER string.
bool isSoftwareGlRenderer(const std::string& renderer);
// Sets SDL's GL attributes for `backend` (before the window is made).
void prepareGlWindow(GpuBackend backend);

// A shader for the backend in use: "shaders/x.frag.spv" as it is on Vulkan,
// "shaders/x.gl.frag.spv" (its KHY_GL_TIER variant) on GL; the same for a
// ".vert.spv" that has a variant (one that reads the lighting block).
std::string tierShader(bool glTier, const std::string& path);

// An 8-bit image file (or a glTF's embedded one) with its mips, made on the
// CPU the way khy::Texture makes them (sRGB-correct for colour). Null when
// it doesn't load.
// `wrap` and `nearest` as rhi::TextureDesc's (a sprite atlas: Clamp, and nearest for pixel art).
std::unique_ptr<rhi::Texture> loadDeviceTexture(rhi::Device& device, const std::string& path, bool srgb, rhi::Wrap wrap = rhi::Wrap::Repeat,
                                                bool nearest = false);
// The same from RGBA8 pixels in memory (khy::Texture's mip chain, anisotropic).
std::unique_ptr<rhi::Texture> makeDeviceTexture(rhi::Device& device, const uint8_t* rgba, uint32_t width, uint32_t height, bool srgb,
                                                rhi::Wrap wrap = rhi::Wrap::Repeat, bool nearest = false);

// The frame of the OpenGL tier.
class GlFrame {
public:
    static constexpr uint32_t kCascades = 4; // ShadowMap::kCascades, in a 2x2 atlas

    // `window` was made with SDL_WINDOW_OPENGL after prepareGlWindow().
    GlFrame(SDL_Window* window, bool es);
    ~GlFrame();
    GlFrame(const GlFrame&) = delete;
    GlFrame& operator=(const GlFrame&) = delete;

    // The device.
    rhi::GlDevice& device() { return *m_device; }

    // Set 0 (the lighting block, the sky's reflections) and set 1 (the
    // shadow map twice: cascades, point shadows) of every lit pipeline.
    const rhi::BindGroupLayout& lightingLayout() const { return *m_lightingLayout; }
    const rhi::BindGroupLayout& shadowLayout() const { return *m_shadowLayout; } // set 1's layout
    rhi::BindGroup lightingGroup() const { return m_lightingGroup; }              // set 0 itself
    rhi::BindGroup shadowGroup() const { return m_shadowGroup; }                  // set 1 itself

    // The shadow atlas: one tile per cascade, `tileResolution()` texels a side.
    uint32_t tileResolution() const { return m_tileResolution; }
    glm::vec4 tileRect(uint32_t cascade) const; // x, y (top left), width, height in 0..1

    // The sky for this frame: resolved on the CPU (SkyResolver), uploaded
    // when it changed. Off async, every frame waits for the reflections
    // (screenshots).
    const SkyEnvironment& prepareSky(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient);
    void setSkyAsync(bool on); // (see prepareSky)

    // The lighting block for this frame (LightingBuffer::compose). life: the sky as drawn (drawnSkyLife: the game's
    // times the player's); G911: its cloudVolume above 0 draws the GL tier's cumulus heaps (sky.frag cloudHeapsGl).
    void updateLighting(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                        const glm::vec4* cascadeScaleOffsets, float skyTime, const SkyLife& life = {});

    // Starts drawing cascade `cascade` of the shadow atlas (the first clears it all). keepOthers (G610 r6: the far cascade
    // kept from an earlier frame): only this cascade's tile is cleared, the others keep their depth.
    rhi::CommandList& beginShadow(uint32_t cascade, bool keepOthers = false);
    // Starts the scene at `width` x `height` and draws the sky.
    // clearScene: the HDR scene value behind everything where no sky is drawn (sceneClearColor of the game's colour).
    rhi::CommandList& beginScene(uint32_t width, uint32_t height, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& clearScene);
    // The sky for one camera into the viewport and scissor set on `list` (G640 r2: split screen, a view each).
    void drawSky(rhi::CommandList& list, const glm::mat4& view, const glm::mat4& proj);
    // The tone map into the 8-bit picture (sRGB-encoded, `width()` x
    // `height()`), left bound: what draws over the 3D view before the UI
    // (Lua's 2D layer) draws on the returned list, as on Vulkan's targets.
    rhi::CommandList& toneMap(const PostParams& post, const std::array<glm::vec4, 3>& colorRows);
    // That picture into the window's back buffer; the UI draws over it (GL's
    // own conventions there: bottom row first), then swap() shows it
    // (`capture`: the window's picture read back first, top row first).
    void present();
    void swap(std::vector<uint8_t>* capture); // (see present)
    uint32_t windowWidth() const { return m_windowWidth; }   // the window's back buffer, pixels
    uint32_t windowHeight() const { return m_windowHeight; } // (and its height)

    // The width.
    uint32_t width() const { return m_width; }
    // The height.
    uint32_t height() const { return m_height; }

private:
    struct Targets;

    SDL_Window* m_window;
    void* m_context = nullptr;
    std::unique_ptr<rhi::GlDevice> m_device;
    std::unique_ptr<Targets> m_targets;
    uint32_t m_width = 0, m_height = 0, m_tileResolution = 2048;
    uint32_t m_windowWidth = 0, m_windowHeight = 0;

    std::unique_ptr<rhi::BindGroupLayout> m_lightingLayout, m_shadowLayout, m_oneTextureLayout, m_postLayout;
    rhi::BindGroup m_lightingGroup{}, m_shadowGroup{}, m_skyGroup{}, m_postGroup{};
    std::unique_ptr<rhi::Buffer> m_lightingBuffer;
    std::unique_ptr<rhi::Texture> m_blackSky, m_skyImage, m_skyReflections;
    uint32_t m_reflectionLevels = 0;
    std::shared_ptr<const SkyImage> m_skyImageSource;
    std::shared_ptr<const EnvMap> m_reflectionsSource;
    SkyResolver m_resolver;
    const SkyEnvironment* m_env = nullptr;
    std::unique_ptr<Pipeline> m_sky, m_tonemap;
};

} // namespace khy
