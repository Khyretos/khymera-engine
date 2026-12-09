#include "khy/Texture.h"
#include "khy/TextureStyle.h"
#include "khy/CookedFile.h"
#include "khy/Hash.h"
#include "khy/Ktx2.h"
#include "khy/TextureCache.h"
#include "khy/TextureCompress.h"
#include "khy/TextureMips.h"
#include "khy/TexturePrefetch.h"
#include "khy/Log.h"

// The implementation is in engine/third_party_impl/stb_image.cpp.
#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace khy {

std::string Texture::compressedTwin(const std::string& filePath, bool astc) {
    std::filesystem::path p(filePath);
    std::string ext = p.extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".ktx2") return filePath;
    if (const char* off = std::getenv("KHY_TEXTURE_KTX2"); off && std::string(off) == "0") return {};
    std::error_code ec;
    if (astc) {
        std::filesystem::path a(filePath);
        a.replace_extension(".astc.ktx2");
        if (std::filesystem::is_regular_file(a, ec)) return a.string();
    }
    p.replace_extension(".ktx2");
    const std::string twin = p.string();
    return std::filesystem::is_regular_file(twin, ec) ? twin : std::string();
}

bool Texture::loadKtx2(const std::string& ktxPath, bool srgb, std::string& why) {
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(ktxPath, bytes, &why)) return false;
    ktx2::Image image;
    if (!ktx2::read(bytes.data(), bytes.size(), image, &why)) return false;
    if (ktx2::isSrgb(image.pixelFormat) != srgb) {
        why = srgb ? "cooked as data (khy_texcook --linear), used as colour" : "cooked as colour, used as data (normal, roughness or metallic map)";
        return false;
    }
    createFromKtx2(image, 0, srgb);
    return true;
}

void Texture::createFromKtx2(const ktx2::Image& image, uint32_t firstLevel, bool srgb) {
    // Sampled through a full chain or none: the GPU wants every level down
    // to 1x1 for trilinear filtering, as createFromPixels makes.
    // Streaming (ENG-F61) starts at a smaller level: that one is the top of this texture.
    const uint32_t count = static_cast<uint32_t>(image.levels.size());
    if (firstLevel >= count) firstLevel = count ? count - 1 : 0;
    rhi::TextureDesc desc;
    desc.width = std::max(1u, image.width >> firstLevel);
    desc.height = std::max(1u, image.height >> firstLevel);
    desc.levels = count - firstLevel;
    desc.anisotropic = true;
    const bool bc7 = image.pixelFormat == ktx2::kBc7Srgb || image.pixelFormat == ktx2::kBc7Unorm;
    const uint32_t astc = ktx2::astcBlock(image.pixelFormat);
    if (astc) {
        static std::once_flag said;
        std::call_once(said, [&] {
            log::get("Texture")->info(m_device.astcSupported() ? "compressed textures (.ktx2): ASTC, sampled as they are"
                                                               : "compressed textures (.ktx2): no ASTC on this GPU, decoded to RGBA8 on load");
        });
    }
    if (bc7) {
        static std::once_flag said;
        std::call_once(said, [&] {
            log::get("Texture")->info(m_device.bc7Supported() ? "compressed textures (.ktx2): BC7, sampled as they are"
                                                              : "compressed textures (.ktx2): no BC7 on this GPU, decoded to RGBA8 on load");
        });
    }
    std::vector<uint8_t> data;
    if (bc7 && m_device.bc7Supported()) {
        desc.format = srgb ? rhi::TextureFormat::BC7Srgb : rhi::TextureFormat::BC7;
        for (uint32_t l = firstLevel; l < count; ++l) data.insert(data.end(), image.levels[l].begin(), image.levels[l].end());
    } else if (astc && m_device.astcSupported()) {
        desc.format = astc == 6 ? (srgb ? rhi::TextureFormat::ASTC6x6Srgb : rhi::TextureFormat::ASTC6x6)
                                : (srgb ? rhi::TextureFormat::ASTC4x4Srgb : rhi::TextureFormat::ASTC4x4);
        for (uint32_t l = firstLevel; l < count; ++l) data.insert(data.end(), image.levels[l].begin(), image.levels[l].end());
    } else {
        // No BC on this GPU (most phones): decoded once here, so the game
        // still runs, at RGBA8's memory cost.
        desc.format = srgb ? rhi::TextureFormat::RGBA8Srgb : rhi::TextureFormat::RGBA8;
        if (firstLevel == 0) {
            data = toRgba8Chain(image);
        } else {
            ktx2::Image tail;
            tail.pixelFormat = image.pixelFormat;
            tail.width = desc.width;
            tail.height = desc.height;
            tail.levels.assign(image.levels.begin() + firstLevel, image.levels.end());
            data = toRgba8Chain(tail);
        }
    }
    m_gpu = m_device.createTexture(desc, data.data());
}

void Texture::loadFile(const std::string& filePath, bool srgb) {
    // A stylised colour picture (khy/TextureStyle.h) is made from the decoded pixels: no cooked twin, no cache.
    const TextureStyle* style = srgb ? TextureStyles::shared().find(filePath) : nullptr;
    // A cooked twin (khy_texcook) first: smaller on disk and in VRAM, and
    // its mips are already made.
    // The ASTC twin first where the GPU samples ASTC (phones), else the BC7 one.
    if (const std::string twin = style ? std::string() : compressedTwin(filePath, m_device.astcSupported()); !twin.empty()) {
        std::string why;
        if (loadKtx2(twin, srgb, why)) return;
        if (twin == filePath) throw std::runtime_error("khy::Texture: '" + filePath + "': " + why);
        log::get("Texture")->warn("'{}' not used ({}): loading '{}' instead", twin, why, filePath);
    }
    int width = 0, height = 0, channels = 0;
    // Forcing 4 channels (RGBA), same reasoning as
    // RmlVulkanRenderInterface::LoadTexture: matches this class's own
    // fixed VK_FORMAT_R8G8B8A8_SRGB exactly.
    // Through khy::cooked so cooked art (docs/COOKED_ART.md) loads too.
    std::vector<uint8_t> bytes;
    // Read and decoded on a worker since the program started (khy/TexturePrefetch.h)?
    std::vector<uint8_t> prefetched;
    uint32_t prefetchedW = 0, prefetchedH = 0;
    texprefetch::Mips mips; // made on the worker too (texprefetch::queueWithMips), when it was asked to
    const bool ahead = !style && texprefetch::take(filePath, bytes, prefetched, prefetchedW, prefetchedH, &mips);
    std::string readError;
    if (!ahead && !cooked::readAssetFile(filePath, bytes, &readError)) throw std::runtime_error("khy::Texture: " + readError);
    // The texture cache (khy/TextureCache.h): this image cooked on an earlier start.
    const std::string cached = style ? std::string() : cachePath(filePath, bytes, srgb);
    if (!cached.empty()) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(cached, ec)) {
            std::string why;
            if (loadKtx2(cached, srgb, why)) return;
            log::get("Texture")->warn("cached '{}' for '{}' not used ({}): cooking it again", cached, filePath, why);
            std::filesystem::remove(cached, ec);
        }
    }
    if (ahead) {
        if (mips.levels > 0 && mips.srgb == srgb) createFromChain(mips.chain.data(), mips.levels, prefetchedW, prefetchedH, srgb);
        else createFromPixels(prefetched.data(), prefetchedW, prefetchedH, srgb);
        if (!cached.empty()) texcache::cookLater(cached, std::move(prefetched), prefetchedW, prefetchedH, srgb);
        return;
    }
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4);
    if (!pixels) {
        throw std::runtime_error("khy::Texture: failed to load '" + filePath + "' (" +
                                  (stbi_failure_reason() ? stbi_failure_reason() : "unknown reason") + ")");
    }
    if (style) stylizeImage(pixels, static_cast<uint32_t>(width), static_cast<uint32_t>(height), *style);
    createFromPixels(pixels, static_cast<uint32_t>(width), static_cast<uint32_t>(height), srgb);
    if (!cached.empty())
        texcache::cookLater(cached, std::vector<uint8_t>(pixels, pixels + size_t(width) * size_t(height) * 4), static_cast<uint32_t>(width),
                            static_cast<uint32_t>(height), srgb);
    stbi_image_free(pixels);
}

// Where the texture cache keeps this image, "" when it doesn't: the cache is
// off, the GPU samples no BC7 (it would only be decoded again), or the image
// came from cooked art (docs/COOKED_ART.md): that must never be written out
// in a form anyone can lift.
std::string Texture::cachePath(const std::string& filePath, const std::vector<uint8_t>& bytes, bool srgb) const {
    if (!m_device.bc7Supported()) return {};
    static const std::string dir = texcache::folder();
    if (dir.empty()) return {};
    const size_t hash = filePath.find('#'); // an image inside a model file ("model.glb#image3.png")
    if (cooked::isCookedFile(hash == std::string::npos ? filePath : filePath.substr(0, hash))) return {};
    return texcache::pathFor(dir, hash64(bytes.data(), bytes.size()), srgb);
}

Texture::Texture(rhi::Device& device, const std::string& filePath) : m_device(device) { loadFile(filePath, true); }

Texture::Texture(rhi::Device& device, const ktx2::Image& image, uint32_t firstLevel, bool srgb) : m_device(device) {
    if (ktx2::isSrgb(image.pixelFormat) != srgb) throw std::runtime_error("khy::Texture: a KTX2 image cooked as the other colour space");
    createFromKtx2(image, firstLevel, srgb);
}

// The same choice loadFile makes, without loading: the cooked twin, else the cache's copy.
std::string Texture::ktx2Source(rhi::Device& device, const std::string& filePath, bool srgb) {
    if (std::string twin = compressedTwin(filePath, device.astcSupported()); !twin.empty()) return twin;
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(filePath, bytes, nullptr)) return {};
    Texture probe(device);
    const std::string cached = probe.cachePath(filePath, bytes, srgb);
    std::error_code ec;
    return !cached.empty() && std::filesystem::is_regular_file(cached, ec) ? cached : std::string();
}

Texture::Texture(rhi::Device& device, const std::string& filePath, LinearData) : m_device(device) { loadFile(filePath, false); }

Texture::Texture(rhi::Device& device, const uint8_t* rgbaPixels, uint32_t width, uint32_t height) : m_device(device) {
    createFromPixels(rgbaPixels, width, height);
}

Texture::Texture(rhi::Device& device, const uint8_t* rgbaPixels, uint32_t width, uint32_t height, LinearData) : m_device(device) {
    createFromPixels(rgbaPixels, width, height, false);
}

void Texture::createFromPixels(const uint8_t* rgbaPixels, uint32_t width, uint32_t height, bool srgb) {
    // The whole mip chain, level after level, for the device to upload.
    std::vector<uint8_t> chain;
    const uint32_t mipLevels = buildMipChainRgba8(rgbaPixels, width, height, srgb, chain);
    createFromChain(chain.data(), mipLevels, width, height, srgb);
}

void Texture::createFromChain(const uint8_t* chain, uint32_t mipLevels, uint32_t width, uint32_t height, bool srgb) {
    // LINEAR + REPEAT, trilinear and anisotropic where the GPU has it: floors and walls
    // seen at a glancing angle stay sharp (docs/RENDERING_PRINCIPLES.md).
    rhi::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.levels = mipLevels;
    desc.format = srgb ? rhi::TextureFormat::RGBA8Srgb : rhi::TextureFormat::RGBA8;
    desc.anisotropic = true;
    m_gpu = m_device.createTexture(desc, chain);
}

Texture::Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, HalfFloatSky) : m_device(device) {
    // Round the horizon, not over the poles; one level.
    rhi::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = rhi::TextureFormat::RGBA16F;
    desc.wrap = rhi::Wrap::RepeatAroundOnly;
    desc.blendLevels = false;
    m_gpu = m_device.createTexture(desc, halfRgba);
}

Texture::Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, uint32_t levels, HalfFloatSkyMips) : m_device(device) {
    // Trilinear between the roughness levels.
    rhi::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.levels = levels;
    desc.format = rhi::TextureFormat::RGBA16F;
    desc.wrap = rhi::Wrap::RepeatAroundOnly;
    m_gpu = m_device.createTexture(desc, halfRgba);
}

Texture::Texture(rhi::Device& device, const uint16_t* halfRgba, uint32_t width, uint32_t height, uint32_t levels, HalfFloatSkyMips,
                 rhi::CommandList& record, std::unique_ptr<rhi::Buffer>& staging)
    : m_device(device) {
    rhi::TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.levels = levels;
    desc.format = rhi::TextureFormat::RGBA16F;
    desc.wrap = rhi::Wrap::RepeatAroundOnly;
    m_gpu = m_device.createTexture(desc, halfRgba, record, staging);
}

Texture::~Texture() = default;


} // namespace khy
