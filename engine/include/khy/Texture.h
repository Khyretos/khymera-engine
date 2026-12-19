#pragma once

#include "khy/rhi/Device.h"

#include <string>
#include <cstdint>
#include <memory>
#include <vector>

namespace khy {

namespace ktx2 {
struct Image;
}

// A real, general-purpose 2D texture for the 3D rendering pipeline —
// the first real consumer of stb_image outside RmlUi's own
// RmlVulkanRenderInterface (which has its own, separate texture
// creation code; deliberately not shared with this class, to avoid
// risking a working, already-verified RmlUi code path while building
// something new — see this class's own git history/README entry for
// the reasoning). Owns everything needed to bind and sample it:
// image, view, and a real sampler (LINEAR filtering, REPEAT wrap —
// standard defaults for a material texture, as opposed to
// RmlVulkanRenderInterface's own CLAMP_TO_EDGE-appropriate UI
// textures).
//
// Two ways to create one: from a real image file on disk (decoded via
// stb_image, forcing RGBA8 to match the fixed 8-bit RGBA format
// this always uses), or from raw in-memory RGBA8 pixels directly (used
// for a solid-color placeholder texture — see khy::Application's own
// default 1x1 white texture, the "untextured" stand-in every pipeline
// sharing cube.frag needs bound regardless of whether that specific
// object has a real texture of its own).
class Texture {
public:
    Texture(rhi::Device& device, const std::string& filePath);
    Texture(rhi::Device& device, const uint8_t* rgbaPixels, uint32_t width, uint32_t height);
    // Linear HDR light as RGBA half floats (rhi::TextureFormat::RGBA16F):
    // one level, wrapping sideways and clamped top and bottom, the way an
    // equirectangular sky is sampled (khy::SkyRenderer).
    struct HalfFloatSky {};
    Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, HalfFloatSky);
    // The same with `levels` mips stored one after another in halfRgba, level 0
    // first, each half as wide and tall as the one before (khy::EnvMap::toHalfRgba),
    // sampled trilinearly: the prefiltered sky the lit shaders reflect.
    struct HalfFloatSkyMips {};
    Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, uint32_t levels, HalfFloatSkyMips);
    // The same, its upload recorded into `record` (a frame's commands, outside a render pass) instead
    // of waited for; `staging` gets the buffer to keep until that frame is done (Renderer::retire).
    // The sky's reflections while the day/night clock runs (task 148: no stall twice a second).
    Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, uint32_t levels, HalfFloatSkyMips,
            rhi::CommandList& record, std::unique_ptr<rhi::Buffer>& staging);
    // Data, not colour (ENG-G03: normal, roughness and metallic maps):
    // linear 8-bit RGBA (rhi::TextureFormat::RGBA8), so the shader reads the stored numbers, and
    // mips averaged as stored (downsampleRgba8Linear), with no alpha-test
    // coverage fix.
    // ENG-F61: levels `firstLevel` .. the last of a KTX2 image (texture streaming: the
    // small ones first, more as the screen wants them), as colour (`srgb`) or data.
    // Throws when the image's colour space isn't `srgb`'s.
    Texture(rhi::Device& device, const ktx2::Image& image, uint32_t firstLevel, bool srgb);
    // The KTX2 file `filePath` loads from when there is one (the cooked twin, else the
    // texture cache's copy), "" when it decodes the image itself.
    static std::string ktx2Source(rhi::Device& device, const std::string& filePath, bool srgb);
    struct LinearData {}; // picks the constructors below: data, not colour (no sRGB decode)
    Texture(rhi::Device& device, const std::string& filePath, LinearData);
    Texture(rhi::Device& device, const uint8_t* rgbaPixels, uint32_t width, uint32_t height, LinearData);
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // What a bind group names (docs/plans/rhi.md, R1e).
    rhi::TextureRef ref() const { return m_gpu->ref(); }
    // The backend's texture (the Vulkan backend reads its image view and sampler: vk::view, vk::sampler).
    const rhi::Texture& gpu() const { return *m_gpu; }

    // The cooked twin khy::Texture loads instead of `filePath`: the same
    // name with .ktx2 (khy_texcook writes it), when it is there and
    // KHY_TEXTURE_KTX2 isn't 0; "" otherwise. A .ktx2 path is its own.
    // `astc`: look for the ASTC twin first (name.astc.ktx2, khy_texcook
    // --astc), for GPUs that sample ASTC (phones).
    static std::string compressedTwin(const std::string& filePath, bool astc = false);

private:
    explicit Texture(rhi::Device& device) : m_device(device) {} // nothing on the GPU (ktx2Source's probe)
    void loadFile(const std::string& filePath, bool srgb); // its cooked twin when it can, else the image decoded and its mips made
    // False when the file isn't a KTX2 this colour space can use (the
    // caller falls back to the source image), with the reason.
    [[nodiscard]] bool loadKtx2(const std::string& ktxPath, bool srgb, std::string& why);
    void createFromKtx2(const ktx2::Image& image, uint32_t firstLevel, bool srgb); // the levels from firstLevel down, as they are
    // Where the texture cache keeps a BC7 copy of these bytes; "" where it doesn't (no BC7, a cooked file, no cache).
    std::string cachePath(const std::string& filePath, const std::vector<uint8_t>& bytes, bool srgb) const;
    // RGBA8 pixels with their mip chain made here.
    void createFromPixels(const uint8_t* rgbaPixels, uint32_t width, uint32_t height, bool srgb = true);
    // A mip chain made already (buildMipChainRgba8, e.g. on a prefetch worker: texprefetch::Mips) sent to the GPU as it is.
    void createFromChain(const uint8_t* chain, uint32_t mipLevels, uint32_t width, uint32_t height, bool srgb);

    rhi::Device& m_device;
    std::unique_ptr<rhi::Texture> m_gpu; // made by the RHI device: the image, its view and its sampler
};

} // namespace khy
