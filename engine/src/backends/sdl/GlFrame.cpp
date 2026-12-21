#include "khy/GlFrame.h"

#include "khy/Application.h"
#include "khy/CookedFile.h"
#include "khy/DevTools.h"
#include "khy/EnvMap.h"
#include "khy/LightingBlock.h"
#include "khy/Log.h"
#include "khy/Pipeline.h"
#include "khy/TextureMips.h"
#include "khy/TextureStyle.h"
#include "khy/rhi/GlDevice.h"

#include <SDL3/SDL.h>
#include <stb_image.h>

#include <algorithm>
#include <memory>

#include <stdexcept>
#include <string>

namespace khy {

namespace {
// sky.frag's push block (the same as Vulkan's SkyPush): the view's inverse and a debug vec4 (KHY_SKY_DEBUG; zero here).
struct SkyPush {
    glm::mat4 invViewProj;
    glm::vec4 debug;
};
} // namespace


const char* gpuBackendName(GpuBackend backend) {
    switch (backend) {
    case GpuBackend::Gl: return "OpenGL";
    case GpuBackend::Gles: return "OpenGL ES";
    case GpuBackend::Vulkan: break;
    }
    return "Vulkan";
}

GpuChoice gpuChoiceFromName(const std::string& name) {
    if (name == "vulkan") return GpuChoice::Vulkan;
    if (name == "gl") return GpuChoice::Gl;
    if (name == "gles") return GpuChoice::Gles;
    return GpuChoice::Auto;
}

const char* gpuChoiceName(GpuChoice choice) {
    switch (choice) {
    case GpuChoice::Vulkan: return "vulkan";
    case GpuChoice::Gl: return "gl";
    case GpuChoice::Gles: return "gles";
    case GpuChoice::Auto: break;
    }
    return "auto";
}

GpuStart gpuStartChoice(const std::string& saved) {
    GpuStart s;
    if (const char* env = dev::env("KHY_RENDERER"); env && *env) {
        s.choice = gpuChoiceFromName(env);
        s.forced = s.choice != GpuChoice::Auto;
        s.source = "KHY_RENDERER";
        return s;
    }
    s.choice = gpuChoiceFromName(saved);
    s.source = s.choice == GpuChoice::Auto ? "default" : "settings";
    return s;
}

std::vector<GpuBackend> gpuBackendsToTry(const GpuStart& start) {
#ifdef __EMSCRIPTEN__
    (void)start;
    return { GpuBackend::Gles }; // a browser has WebGL2 (GLES 3.0) and no Vulkan (docs/WEB.md)
#else
    std::vector<GpuBackend> order;
    switch (start.choice) {
    case GpuChoice::Gl: order = { GpuBackend::Gl, GpuBackend::Gles, GpuBackend::Vulkan }; break;
    case GpuChoice::Gles: order = { GpuBackend::Gles, GpuBackend::Gl, GpuBackend::Vulkan }; break;
    case GpuChoice::Vulkan:
    case GpuChoice::Auto: order = { GpuBackend::Vulkan, GpuBackend::Gl, GpuBackend::Gles }; break;
    }
    if (start.forced) order.resize(1);
    return order;
#endif
}

bool isSoftwareGlRenderer(const std::string& renderer) {
    for (const char* name : { "llvmpipe", "softpipe", "SwiftShader", "GDI Generic", "Software Rasterizer" })
        if (renderer.find(name) != std::string::npos) return true;
    return false;
}

void prepareGlWindow(GpuBackend backend) {
    const bool es = backend == GpuBackend::Gles;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
}

std::string tierShader(bool glTier, const std::string& path) {
    if (!glTier) return path;
    for (const std::string suffix : { ".frag.spv", ".vert.spv" })
        if (path.size() >= suffix.size() && path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
            return path.substr(0, path.size() - suffix.size()) + ".gl" + suffix;
    return path;
}

std::unique_ptr<rhi::Texture> loadDeviceTexture(rhi::Device& device, const std::string& path, bool srgb, rhi::Wrap wrap, bool nearest) {
    // Through the asset reader: glTF-embedded images are in-memory files (khy/CookedFile.h).
    std::vector<uint8_t> file;
    if (!cooked::readAssetFile(path, file)) return nullptr;
    int w = 0, h = 0, n = 0;
    stbi_uc* pixels = stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &w, &h, &n, 4);
    if (!pixels) return nullptr;
    if (srgb)
        if (const TextureStyle* style = TextureStyles::shared().find(path)) stylizeImage(pixels, uint32_t(w), uint32_t(h), *style);
    std::unique_ptr<rhi::Texture> t = makeDeviceTexture(device, pixels, static_cast<uint32_t>(w), static_cast<uint32_t>(h), srgb, wrap, nearest);
    stbi_image_free(pixels);
    return t;
}

std::unique_ptr<rhi::Texture> makeDeviceTexture(rhi::Device& device, const uint8_t* rgba, uint32_t width, uint32_t height, bool srgb, rhi::Wrap wrap,
                                                bool nearest) {
    std::vector<uint8_t> chain;
    const uint32_t levels = buildMipChainRgba8(rgba, width, height, srgb, chain);
    const rhi::TextureDesc desc{ width, height, levels, srgb ? rhi::TextureFormat::RGBA8Srgb : rhi::TextureFormat::RGBA8, wrap, true, true, nearest };
    return device.createTexture(desc, chain.data());
}

namespace {

// tonemap_post.frag's push constants (Renderer's PostPush).
struct PostPush {
    PostParams post;
    glm::vec4 colorRow0, colorRow1, colorRow2;
    glm::vec4 upscale;
};
static_assert(sizeof(PostPush) == 128);

} // namespace

struct GlFrame::Targets {
    rhi::GlDevice& device;
    rhi::GlDevice::Target shadow, scene, display;
    explicit Targets(rhi::GlDevice& d) : device(d) {}
    ~Targets() {
        device.destroyTarget(display);
        device.destroyTarget(scene);
        device.destroyTarget(shadow);
    }
};

GlFrame::GlFrame(SDL_Window* window, bool es) : m_window(window) {
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (!context) throw std::runtime_error(std::string("GL context: ") + SDL_GetError());
    m_context = context;
    m_device = std::make_unique<rhi::GlDevice>([](const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }, es);
    SDL_GL_SetSwapInterval(0);
    if (es) m_tileResolution = 1024; // a 2048 atlas: every GLES 3.0 device has one
    m_targets = std::make_unique<Targets>(*m_device);
    m_targets->shadow = m_device->createShadowTarget(m_tileResolution * 2, m_tileResolution * 2);

    const uint16_t blackHalf[4] = { 0, 0, 0, 0x3C00 };
    m_blackSky = m_device->createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::Repeat, false, false }, blackHalf);

    // Set 0: the lighting block and the sky's reflections.
    const std::vector<uint8_t> block = LightingBlock::compose(Lighting{}, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f));
    m_lightingBuffer = m_device->createBuffer({ block.size(), rhi::kUniformBuffer, rhi::Memory::Upload }, block.data());
    const rhi::BindingLayout lighting[2] = { { 0, rhi::BindingType::UniformBuffer, rhi::kVertex | rhi::kFragment },
                                             { 1, rhi::BindingType::Texture, rhi::kFragment } };
    m_lightingLayout = m_device->createBindGroupLayout(lighting);
    m_lightingGroup = m_device->createBindGroup(*m_lightingLayout);
    // Set 1: the shadow atlas (and again where point shadows would be: never read, no slots).
    const rhi::BindingLayout shadow[2] = { { 0, rhi::BindingType::Texture, rhi::kFragment }, { 1, rhi::BindingType::Texture, rhi::kFragment } };
    m_shadowLayout = m_device->createBindGroupLayout(shadow);
    m_shadowGroup = m_device->createBindGroup(*m_shadowLayout);
    {
        rhi::BindingWrite w[2];
        w[0].binding = 0;
        w[0].texture = m_device->sampled(m_targets->shadow);
        w[1].binding = 1;
        w[1].texture = m_device->sampled(m_targets->shadow);
        m_device->writeBindGroup(m_shadowGroup, *m_shadowLayout, w);
    }
    const rhi::BindingLayout oneTexture{ 0, rhi::BindingType::Texture, rhi::kFragment };
    m_oneTextureLayout = m_device->createBindGroupLayout({ &oneTexture, 1 });
    m_skyGroup = m_device->createBindGroup(*m_oneTextureLayout);
    const rhi::BindingLayout post[3] = { { 0, rhi::BindingType::Texture, rhi::kFragment },
                                         { 1, rhi::BindingType::Texture, rhi::kFragment },
                                         { 2, rhi::BindingType::Texture, rhi::kFragment } };
    m_postLayout = m_device->createBindGroupLayout(post);
    m_postGroup = m_device->createBindGroup(*m_postLayout);

    // The engine's sky and tone map shaders, the sky in its GL-tier variant.
    PipelineConfig skyConfig;
    skyConfig.useVertexInput = false;
    skyConfig.cullMode = rhi::CullMode::None;
    skyConfig.depthWriteEnable = false;
    skyConfig.pushConstantRange = { rhi::kFragment, 0, sizeof(SkyPush) };
    skyConfig.bindGroupLayouts = { m_lightingLayout.get(), m_oneTextureLayout.get() };
    m_sky = std::make_unique<Pipeline>(*m_device, rhi::RenderPassRef{}, "shaders/sky.vert.spv", "shaders/sky.gl.frag.spv", skyConfig);
    PipelineConfig postConfig;
    postConfig.useVertexInput = false;
    postConfig.cullMode = rhi::CullMode::None;
    postConfig.depthTestEnable = false;
    postConfig.depthWriteEnable = false;
    postConfig.pushConstantRange = { rhi::kFragment, 0, sizeof(PostPush) };
    postConfig.bindGroupLayouts = { m_postLayout.get() };
    m_tonemap = std::make_unique<Pipeline>(*m_device, rhi::RenderPassRef{}, "shaders/rml_fullscreen.vert.spv", "shaders/tonemap_post.frag.spv", postConfig);
}

GlFrame::~GlFrame() {
    // Everything GL goes while the context still exists.
    m_sky.reset();
    m_tonemap.reset();
    m_targets.reset();
    m_skyImage.reset();
    m_skyReflections.reset();
    m_blackSky.reset();
    m_lightingBuffer.reset();
    m_lightingLayout.reset();
    m_shadowLayout.reset();
    m_oneTextureLayout.reset();
    m_postLayout.reset();
    m_device.reset();
    SDL_GL_DestroyContext(static_cast<SDL_GLContext>(m_context));
}

glm::vec4 GlFrame::tileRect(uint32_t cascade) const {
    const uint32_t column = cascade % 2, row = cascade / 2; // a 2 x 2 atlas
    return glm::vec4(static_cast<float>(column) * 0.5f, static_cast<float>(row) * 0.5f, 0.5f, 0.5f);
}

void GlFrame::setSkyAsync(bool on) { m_resolver.setAsync(on); }

const SkyEnvironment& GlFrame::prepareSky(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient) {
    const SkyEnvironment& env = m_resolver.resolve(sky, fog, flatAmbient);
    m_env = &env;
    // GL keeps a texture alive while it's bound, so no wait: the old one goes now.
    const std::shared_ptr<const SkyImage> image = env.kind == Sky::Kind::Image ? env.image : nullptr;
    if (image != m_skyImageSource) {
        m_skyImage.reset();
        if (image) {
            const std::vector<uint16_t> half = image->toHalfRgba(1.0f);
            m_skyImage = m_device->createTexture(
                { image->width(), image->fullHeight(), 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::RepeatAroundOnly, true, false }, half.data());
        }
        rhi::BindingWrite w;
        w.texture = m_skyImage ? m_skyImage->ref() : m_blackSky->ref();
        m_device->writeBindGroup(m_skyGroup, *m_oneTextureLayout, { &w, 1 });
        m_skyImageSource = image;
    }
    if (env.reflections != m_reflectionsSource || !m_reflectionsSource) {
        m_skyReflections.reset();
        m_reflectionLevels = 0;
        if (env.reflections) {
            const std::vector<uint16_t> half = env.reflections->toHalfRgba();
            const uint32_t w = static_cast<uint32_t>(env.reflections->levelWidth(0));
            m_reflectionLevels = static_cast<uint32_t>(env.reflections->levelCount());
            m_skyReflections = m_device->createTexture({ w, w / 2, m_reflectionLevels, rhi::TextureFormat::RGBA16F, rhi::Wrap::RepeatAroundOnly, true, false },
                                                       half.data());
        }
        rhi::BindingWrite w[2];
        w[0].binding = 0;
        w[0].buffer = m_lightingBuffer->ref();
        w[1].binding = 1;
        w[1].texture = m_skyReflections ? m_skyReflections->ref() : m_blackSky->ref();
        m_device->writeBindGroup(m_lightingGroup, *m_lightingLayout, w);
        m_reflectionsSource = env.reflections;
    }
    return env;
}

void GlFrame::updateLighting(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                             const glm::vec4* cascadeScaleOffsets, float skyTime, const SkyLife& life) {
    glm::vec4 tiles[kCascades];
    for (uint32_t c = 0; c < kCascades; ++c) tiles[c] = tileRect(c);
    // No many-lights pass here: past 16, the lights nearest the camera are the ones drawn.
    std::unique_ptr<Lighting> folded;
    if (std::any_of(lighting.manyLights.begin(), lighting.manyLights.end(), [](const Light& l) { return l.enabled; })) {
        folded = std::make_unique<Lighting>(lighting);
        foldManyLights(*folded, cameraPos);
    }
    const std::vector<uint8_t> block = LightingBlock::compose(folded ? *folded : lighting, cameraPos, lightViewProj, viewProj, m_env, m_reflectionLevels,
                                                               life, skyTime, tiles, cascadeScaleOffsets);
    // G911: say once which clouds the GL tier draws when a game asks for volumetric ones.
    static bool told = false;
    if (!told && life.cloudVolume > 0.0f && lighting.weather.clouds > 0.0f) {
        told = true;
        log::get("Render")->info("volumetric clouds on the GL tier: cumulus heaps from the cloud layer (cloudVolume {:.2f})", life.cloudVolume);
    }
    m_lightingBuffer->upload(block.data(), block.size());
}

rhi::CommandList& GlFrame::beginShadow(uint32_t cascade, bool keepOthers) {
    const float clear[4] = { 0, 0, 0, 1 };
    m_device->beginTarget(m_targets->shadow, clear, cascade == 0 && !keepOthers);
    const glm::vec4 r = tileRect(cascade) * static_cast<float>(m_tileResolution * 2);
    if (keepOthers) m_device->clearDepthRect(static_cast<int32_t>(r.x), static_cast<int32_t>(r.y), static_cast<uint32_t>(r.z), static_cast<uint32_t>(r.w));
    rhi::CommandList& list = m_device->commandList();
    list.setViewport(r.x, r.y, r.z, r.w);
    list.setScissor(static_cast<int32_t>(r.x), static_cast<int32_t>(r.y), static_cast<uint32_t>(r.z), static_cast<uint32_t>(r.w));
    return list;
}

rhi::CommandList& GlFrame::beginScene(uint32_t width, uint32_t height, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& clearScene) {
    if (width != m_width || height != m_height) {
        m_device->destroyTarget(m_targets->display);
        m_device->destroyTarget(m_targets->scene);
        m_targets->scene = m_device->createTarget(width, height, rhi::TextureFormat::RGBA16F, true);
        m_targets->display = m_device->createTarget(width, height, rhi::TextureFormat::RGBA8, false);
        rhi::BindingWrite w[3];
        for (uint32_t i = 0; i < 3; ++i) {
            w[i].binding = i;
            w[i].texture = m_device->sampled(m_targets->scene); // no bloom (its share 0), no LUT (size 0)
        }
        m_device->writeBindGroup(m_postGroup, *m_postLayout, w);
        m_width = width;
        m_height = height;
    }
    const float clear[4] = { clearScene.r, clearScene.g, clearScene.b, 1 };
    m_device->beginTarget(m_targets->scene, clear);
    rhi::CommandList& list = m_device->commandList();
    list.setViewport(0, 0, static_cast<float>(width), static_cast<float>(height));
    list.setScissor(0, 0, width, height);
    drawSky(list, view, proj);
    return list;
}

void GlFrame::drawSky(rhi::CommandList& list, const glm::mat4& view, const glm::mat4& proj) {
    if (m_env && m_env->kind != Sky::Kind::None) {
        m_sky->bind(list);
        const rhi::BindGroup groups[2] = { m_lightingGroup, m_skyGroup };
        list.bindGroups(*m_sky, 0, groups);
        // G802: sky.frag's push block is the matrix and a debug vec4 (80 bytes). The GL pipeline's push range was only the matrix (64
        // bytes), so the shader read `debug` past the end of the bound uniform range: undefined, and debug.x == 3 turns the clouds
        // off (1, 4, 5, 6 draw debug pictures). That is why the same seed showed clouds in 2 of 10 GL runs. Range and push now
        // cover all 80 bytes, debug zero (no debug picture, the sky's own fog distance).
        const SkyPush push{ glm::inverse(proj * view), glm::vec4(0.0f) };
        list.pushConstants(*m_sky, rhi::kFragment, 0, sizeof push, &push);
        list.draw(3, 1, 0, 0);
    }
}

rhi::CommandList& GlFrame::toneMap(const PostParams& post, const std::array<glm::vec4, 3>& colorRows) {
    const float clear[4] = { 0, 0, 0, 1 };
    m_device->beginTarget(m_targets->display, clear);
    rhi::CommandList& list = m_device->commandList();
    list.setViewport(0, 0, static_cast<float>(m_width), static_cast<float>(m_height));
    list.setScissor(0, 0, m_width, m_height);
    m_tonemap->bind(list);
    list.bindGroups(*m_tonemap, 0, { &m_postGroup, 1 });
    PostPush push{ post, colorRows[0], colorRows[1], colorRows[2], glm::vec4(0.0f) };
    push.post.tone.z = 1.0f; // an RGBA8 target: the shader encodes sRGB
    push.post.tone.w = 0.0f; // no bloom
    push.post.lookPower.w = 0.0f; // no colour LUT
    list.pushConstants(*m_tonemap, rhi::kFragment, 0, sizeof push, &push);
    list.draw(3, 1, 0, 0);
    return list;
}

void GlFrame::present() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window, &w, &h);
    m_windowWidth = static_cast<uint32_t>(w);
    m_windowHeight = static_cast<uint32_t>(h);
    m_device->presentToWindow(m_targets->display, m_windowWidth, m_windowHeight);
}

void GlFrame::swap(std::vector<uint8_t>* capture) {
    if (capture) *capture = m_device->readWindow(m_windowWidth, m_windowHeight);
    SDL_GL_SwapWindow(m_window);
}

} // namespace khy
