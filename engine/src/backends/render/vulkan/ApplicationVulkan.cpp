// Credit: see khy/ShadowMap.h.
// The Vulkan half of Application: the parts that drive the Vulkan renderer
// (its frame, its passes and their lighting inputs). Application.cpp keeps the
// game loop, the modules and the settings; it calls in here (task 221).
#include "khy/Application.h"
#include "DrawSkip.h"
#include "khy/BuildCommit.h"
#include "khy/SettingsCatalog.h"
#include "khy/Gui.h"
#include "ApplicationParts.h"
#include "khy/InputEvent.h"
#include "VulkanViews.h"
#include "VulkanRenderer.h"
#include "VulkanShadowMap.h"
#include "LightingBuffer.h"
#include "DebugUi.h"
#include "backends/imgui/vulkan/DebugUiVulkan.h"
#include "VulkanGpuDevice.h"
#include "VulkanCommandList.h"
#include "VulkanDevice.h"
#include "khy/TextureStreaming.h"
#include "VirtualTexture.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"
#include "khy/GlFrame.h"
#include "khy/Timers.h"
#include "khy/rhi/GlDevice.h"
#include "Xr.h"
#include "khy/modules/XrModule.h"
#include "khy/InputDevices.h"
#include "backends/sdl/TestHarness.h"
#include "khy/Random.h"
#include "SkyRenderer.h"
#include "BehindPass.h"
#include "ClusterLightPass.h"
#include "DecalTextures.h"
#include "ShadowRayPass.h"
#include "PathTracePass.h"
#include "khy/PathTrace.h"
#include "ContactShadowPass.h"
#include "LightProbeTextures.h"
#include "CloudNoiseTextures.h"
#include "CloudPass.h"
#include "khy/modules/EditorModule.h"
#include "modules/LiveLinkModule.h"
#include "khy/modules/DroneCameraModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/EditorWatch.h"
#include "khy/modules/RigidBodyModule.h"
#include "VolumetricFogPass.h"
#include "RefractionRays.h"
#include "ReflectionPass.h"
#include "ScreenGiPass.h"
#include "khy/Capabilities.h"
#include "khy/Accessibility.h"
#include "khy/CrashReporter.h"
#include "khy/server/CrashUploader.h"
#include "khy/AssetCatalog.h"
#include "khy/Localization.h"
#include "khy/Printf.h"
#include "khy/Profiler.h"
#include "khy/GameManifest.h"
#include "khy/modules/ScriptModule.h"
#include "QueueWait.h"
#include "UploadQueue.h"
#include "RayScene.h"
#include "khy/SphereImpostors.h"
#include "khy/Mood.h"
#include "khy/ProbeMeshScene.h"
#include "khy/ProbeTransfer.h"
#include "khy/Hash.h"
#include "khy/modules/ModelModule.h"
#include "khy/EngineSettings.h"
#include "LogoIntro.h"
#include "khy/DevTools.h"
#include "khy/BenchRecorder.h"
#include "khy/BenchmarkReport.h"
#include "khy/Picking.h"
#include "PipelineCache.h"
#include "khy/Platform.h"
#include <cstdlib>
#include "khy/Log.h"
#include "VulkanCheck.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <stb_image_write.h>
#include <algorithm>
#include <cstddef>
#include <atomic>
#include <cstdio>
#include <cctype>
#include <cmath>
#include <chrono>
#include <future>
#include <cstring>
#include <filesystem>
#include <optional>
#include <map>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>
#include <thread>
#include <queue>
#include <stdexcept>
#include <string>
#include <cstdint>
#include <utility>
#include <vector>

namespace {
bool g_skyAfterSolids = false; // G458: set at start (phone target or KHY_SKY_LAST)
std::chrono::steady_clock::time_point g_startCoverSince{}; // when the start cover took over from the load screen
// The logo's fade after a quick load, done over the game's first frames instead of before them (CB PC load6 2026-12-07:
// the logo faded to black, then ~1.2 s of black on a software GPU while the first frames built their pipelines).
// fadeFor 0: the cover just ends; from: when the covered frames were done and the fade began.
float g_coverFadeFor = 0.0f;
std::chrono::steady_clock::time_point g_coverFadeFrom{};
bool g_coverFading = false;
}

namespace khy {

template <class T>
void BackendDelete<T>::operator()(T* object) const {
    delete object;
}
template struct BackendDelete<VulkanRenderer>;
template struct BackendDelete<LightingBuffer>;
template struct BackendDelete<ScreenGiPass>;
template struct BackendDelete<ReflectionPass>;
template struct BackendDelete<BehindPass>;
template struct BackendDelete<VolumetricFogPass>;
template struct BackendDelete<ShadowRayPass>;
template struct BackendDelete<PathTracePass>;
template struct BackendDelete<ContactShadowPass>;
template struct BackendDelete<LightProbeTextures>;
template struct BackendDelete<CloudNoiseTextures>;
template struct BackendDelete<CloudPass>;
template struct BackendDelete<ClusterLightPass>;
template struct BackendDelete<DecalTextures>;
template struct BackendDelete<Buffer>;
template struct BackendDelete<rhi::VulkanCommandList>;
template struct BackendDelete<rhi::VulkanGpuDevice>;
template struct BackendDelete<RefractionRays>;
template struct BackendDelete<RayScene>;
template struct BackendDelete<VulkanShadowMap>;

// The constructor's Vulkan half: the headset, the device and renderer, and what
// the settings need before any module makes a pipeline. False on the GL tier.
bool Application::startVulkan(const std::string& title) {
    // A VR headset (ENG-F20, khy/Xr.h): its runtime says what the Vulkan
    // device needs, so it starts before the device is made.
    std::unique_ptr<XrSession> headset;
    if (xr::wanted()) {
        std::string error;
        headset = XrSession::start(title, &error);
        if (!headset) log::get("XR")->warn("no headset: {}; the game runs flat", error);
    }
    if (!startGpu()) return false; // the GL tier
    markStart("GPU device and renderer");
    m_gpu = std::make_unique<rhi::VulkanGpuDevice>(m_renderer->device());
    m_device = m_gpu.get();
    m_commandList = std::make_unique<rhi::VulkanCommandList>();
    if (headset) addModule<XrModule>(std::move(headset));
    {
        // The game's own defaults (game.json "settings"): the hardware target's defaults are changed by them, the player's saved
        // settings and KHY_MSAA and the like are applied over that.
        std::string folder;
        if (const ScriptModule* scripts = getModule<ScriptModule>()) folder = scripts->gameFolder();
        m_gameSettingsJson = currentProjectManifest(folder).settingsJson;
        if (!m_gameSettingsJson.empty()) log::get("Application")->info("game defaults from game.json: {}", m_gameSettingsJson);
    }
    {
        // A CPU-only Vulkan device draws every pixel and triangle on the CPU:
        // the automatic target moves to software-gpu (khy/HardwareTarget.h),
        // and the budget with it.
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(m_renderer->device().physicalDevice(), &props);
        m_gpuName = props.deviceName;
        TargetChoice refined = refineForSoftwareGpu(m_target, m_renderer->device().isSoftwareRasterizer(), props.deviceName);
        refined = refineForIntegratedGpu(refined, props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, props.deviceName);
        if (refined.target != m_target.target) {
            m_target = std::move(refined);
            log::get("Application")->info("Hardware target: {} ({})", m_target.target->name, m_target.reason);
            setBuildStampNote("target " + m_target.target->name + (std::filesystem::exists("settings.json") ? ", settings: saved file" : ""));
            EngineSettings defaults = targetDefaultSettings();
            if (const char* all = dev::env("KHY_USE_EVERYTHING"); all && *all == '1') defaults.performance.useEverything = true;
            setResourceBudget(computeBudget(defaults, usableCpuCount()));
        }
    }
    m_renderer->setRenderScale(m_budget.renderScale);
    m_renderer->setPixelBudget(m_budget.pixelBudgetMpx);
    {
        // MSAA is baked into every scene pipeline, so it's chosen here,
        // before any module creates one: the saved setting (settings.json
        // next to the executable, as SettingsModule writes it), off on a
        // software rasteriser (min-spec), KHY_MSAA=n overrides both.
        EngineSettings saved = loadSettingsFile("settings.json", nullptr, targetDefaultSettings());
        // G849 r5: KHY_QUALITY's preset here too, as SettingsModule applies it later: MSAA, the picture limit and the shading
        // bits are chosen from these settings now, so without it a "low" run kept the file's MSAA (phone: 2x, not Low's 1x).
        if (const char* want = std::getenv("KHY_QUALITY"); want && *want) // getenv as SettingsModule: shipping builds read it too
            if (const int k = qualityPresetNamed(want); k >= 0) applyQualityPreset(saved, static_cast<QualityPreset>(k));
        saved.sanitize();
        // G686: the frame cap and the rest of the budget from the saved settings too. A game's SettingsModule applies them
        // again later; a program without one (the editor, demos) kept the hardware target's defaults ("frame cap 0").
        {
            EngineSettings budgetFrom = saved;
            if (const char* all = dev::env("KHY_USE_EVERYTHING"); all && *all == '1') budgetFrom.performance.useEverything = true;
            setResourceBudget(computeBudget(budgetFrom, usableCpuCount()));
        }
        int msaa = m_renderer->device().isSoftwareRasterizer() ? 1 : saved.graphics.msaa;
        if (const char* env = dev::env("KHY_MSAA"); env && *env) msaa = std::max(1, khy::toInt(env));
        m_renderer->setMsaaSamples(static_cast<uint32_t>(msaa));
        // PF10: hashed alpha testing for cut-out leaves (needs one sample and TAA/FSR 2 to settle); baked into the pipelines.
        bool hashed = saved.graphics.hashedAlpha;
        if (const char* env = dev::env("KHY_HASHED_ALPHA"); env && *env) hashed = env[0] == '1';
        rhi::setHashedAlphaTest(hashed);
        // Lite shading: leave the lookups of features that are off out of the surface shaders (KHY_LITE_SHADING=0/1 overrides).
        bool lite = saved.graphics.liteShading;
        if (const char* env = dev::env("KHY_LITE_SHADING"); env && *env) lite = env[0] == '1';
        // KHY_SURFACE_DECALS=0/1 overrides the setting, to time it on a phone whose saved settings can't be reached.
        if (const char* env = dev::env("KHY_SURFACE_DECALS"); env && *env) saved.graphics.surfaceDecals = env[0] == '1';
        // KHY_LITE_KEEP=<bits> keeps those parts in the shaders anyway (768: mist and fog grid), to time one part alone.
        // KHY_LEAN_SHADING=0/1 overrides the lean surfaces setting (G462). Lean surfaces are not part of lite shading: they stay when it is off.
        if (const char* env = dev::env("KHY_LEAN_SHADING"); env && *env) saved.graphics.leanShading = env[0] == '1';
        // G458/G495: the sky is drawn after the solids everywhere (KHY_SKY_LAST=0 draws it first again): the picture is the same (0.0% of pixels differ
        // on KD, CB, biomes and the crowd town at night, cloud; PC 9070 XT n136 0.00%), the covered pixels no longer pay for the sky.
        g_skyAfterSolids = true;
        if (const char* env = dev::env("KHY_SKY_LAST"); env && *env) g_skyAfterSolids = env[0] == '1';
        log::get("Application")->info("Sky drawn {} the solids", g_skyAfterSolids ? "after" : "before");
        uint32_t liteBits = liteShadingBits(saved.graphics);
        if (!lite) liteBits &= (2048u | 4096u);
        if (const char* env = dev::env("KHY_LITE_KEEP"); env && *env) liteBits &= ~static_cast<uint32_t>(khy::toInt(env));
        // KHY_LEAN_SKY=0/1: the lean sky (bit 4096) on its own, for A/B pictures of the sky alone (G533).
        if (const char* env = dev::env("KHY_LEAN_SKY"); env && *env) liteBits = env[0] == '1' ? (liteBits | 4096u) : (liteBits & ~4096u);
        rhi::setLiteShadingBits(liteBits);
        {
            float aniso = static_cast<float>(saved.graphics.anisotropy);
            if (const char* env = dev::env("KHY_ANISOTROPY"); env && *env) aniso = std::max(1.0f, static_cast<float>(khy::toInt(env)));
            rhi::setMaxAnisotropy(aniso);
        }
        log::get("Application")->info("Lite shading {} (bits {}; cloud shadows {}, contact shadows {}, ray shadows {})", lite ? "on" : "off", liteBits, saved.graphics.cloudShadows, saved.graphics.contactShadows, saved.graphics.shadowRays);
        // Keep the frame rate (khy/DynamicResolution.h): the player's setting, or KHY_DYNRES=1 / 0.
        m_dynamicResolution = saved.performance.dynamicResolution;
        if (const char* env = dev::env("KHY_DYNRES"); env && *env) m_dynamicResolution = khy::toInt(env) != 0;
        log::get("Application")->info("MSAA {}x{}", m_renderer->msaaSamples(),
                                      m_renderer->device().isSoftwareRasterizer() ? " (software rasteriser)" : "");
    }
    m_lightingBuffer = std::make_unique<LightingBuffer>(m_renderer->device());
    m_textureStreamer = std::make_unique<TextureStreamer>(*this);
    m_lightingBuffer->setTextureFeedback(m_textureStreamer->feedback());
    addFrameCompute(m_textureStreamer.get(), [this](const ComputeContext& ctx) { m_textureStreamer->frame(*ctx.list); });
    // Software rays (ENG-F86) where there's no ray query, or KHY_SOFTWARE_RAYS=1.
    m_raysSoftware = m_renderer->device().softwareRays();
    return true;
}

// The constructor's Vulkan resources, after the settings: the shadow maps, the
// default material, the developer UI.
void Application::startVulkanResources() {
    // KHY_RAY_SELFTEST=1: trace a few rays through a small scene on the GPU and
    // check them (ENG-F02), so a driver's ray tracing is known good or not.
    if (const char* env = dev::env("KHY_RAY_SELFTEST"); env && env[0] == '1') {
        std::string report;
        // No ray query (MoltenVK, older GPUs) is not a failure: there is nothing to test.
        if (!m_renderer->device().rayQuery()) log::get("Application")->info("ray query self-test skipped: no ray query on this device");
        else if (rayQuerySelfTest(m_renderer->device(), &report)) log::get("Application")->info("ray query self-test passed: {}", report);
        else log::get("Application")->error("ray query self-test failed: {}", report);
        // Software ray tracing (ENG-F86) too, with or without ray query.
        if (m_renderer->device().bufferAddresses()) {
            if (softwareRaySelfTest(m_renderer->device(), &report)) log::get("Application")->info("software ray self-test passed: {}", report);
            else log::get("Application")->error("software ray self-test failed: {}", report);
        }
    }
    // Real shadow mapping — see khy::ShadowMap's own class comment for
    // the full scope. 2048 is ShadowMap's own default resolution,
    // passed explicitly here anyway so the choice is visible at the
    // call site, not buried in a default argument.
    m_shadowMap = std::make_unique<VulkanShadowMap>(m_renderer->device(), 2048);
    m_pointShadowMap = std::make_unique<VulkanShadowMap>(m_renderer->device(), ShadowMap::kPointTileResolution);

    // The shadow map sampler's own descriptor set layout/pool/set (set
    // 1 in cube.frag) -- separate from ShadowMap's own render
    // pass/framebuffer (see Application.h's own comment on why this
    // lives here). One combined-image-sampler binding, fragment-stage
    // only (the vertex stage only needs the light-space matrix, which
    // already travels through LightingBuffer's own UBO, not this).
    {
        // Made by the RHI device (R1g); compute reads them too: volumetric fog's shafts.
        const rhi::BindingLayout bindings[2] = { { 0, rhi::BindingType::Texture, rhi::kFragment | rhi::kCompute },
                                                 { 1, rhi::BindingType::Texture, rhi::kFragment | rhi::kCompute } };
        m_shadowMapLayout = m_gpu->createBindGroupLayout(bindings);
        m_shadowMapGroup = m_gpu->createBindGroup(*m_shadowMapLayout);

        writeShadowMapDescriptor();
    }

    // The material albedo texture's own descriptor infrastructure (set
    // 2 in cube.frag) -- same pattern as the shadow map's own set just
    // above. A 1x1 opaque white pixel as the default: sampling it and
    // multiplying into a fragment's albedo (see cube.frag) is an exact
    // no-op, so every object drawn through this shader keeps rendering
    // exactly as it did before this feature existed, unless it's given
    // a real texture of its own (see khy::Texture, CubeModule).
    {
        const uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        m_defaultWhiteTexture = std::make_unique<Texture>(gpu(), whitePixel, 1, 1);

        // Set 2 (cube.frag): one texture, made by the RHI device (R1d).
        const rhi::BindingLayout binding{ 0, rhi::BindingType::Texture, rhi::kFragment };
        m_materialTextureLayout = m_gpu->createBindGroupLayout({ &binding, 1 });
        const rhi::BindGroup group = m_gpu->createBindGroup(*m_materialTextureLayout);
        const rhi::BindingWrite write{ .binding = 0, .texture = rhi::VulkanGpuDevice::texture(*m_defaultWhiteTexture) };
        m_gpu->writeBindGroup(group, *m_materialTextureLayout, { &write, 1 });
        m_defaultTextureGroup = group;
    }

    m_debugUi = makeDebugUi(m_window, m_renderer->device(), m_renderer->overlayRenderPass(), m_renderer->swapChainImageCount(),
                            !m_renderer->outputEncodesSrgb());
    // Shipping builds start (and stay) with the developer panels hidden.
    gui::setImageProvider([this](const std::string& path) { return guiImage(path); }); // gui::imageFile (2D editor atlas)
    gui::setPixelsProvider([this](const std::string& key, const uint8_t* rgba, int w, int h) { return guiPixels(key, rgba, w, h); }); // video frames
    m_debugUi->setVisible(dev::kEnabled);
}

Application::VulkanFrameTimes Application::drawVulkanFrame(float dt, bool advancingThisFrame) {
    using BenchClock = std::chrono::steady_clock;
    // The views drawn this frame: split screen / picture-in-picture
    // (views()), or camera() over the whole window.
    struct DrawView {
        Camera camera;
        ViewRect rect;
        glm::mat4 view, proj;
        float aspect;
        LightingBuffer* lighting;
        int cutout = -1; // View::cutout
    };
    std::array<DrawView, kMaxViews> drawViews;
    uint32_t viewCount = 0;
    // G640: windows closed since the last frame go before anything is drawn (closeWindow).
    if (!m_windowsToClose.empty()) {
        for (int id : m_windowsToClose) {
            m_renderer->removeWindowOutput(id);
            m_window.destroyExtra(id);
        }
        m_windowsToClose.clear();
    }
    // With extra windows open, every window's views go into one picture, the windows side by side
    // (VulkanRenderer::canvas): a view's rect is a part of its own window, placed in the canvas here.
    const VulkanRenderer::Canvas canvas = m_renderer->canvas();
    const bool onCanvas = m_renderer->canvasActive();
    // The editor's scene view (setGameArea), as the last UI frame left it.
    const auto areaRect = [this]() -> std::optional<PixelRect> {
        if (!m_gameArea || m_gameArea->w < 1.0f || m_gameArea->h < 1.0f) return std::nullopt;
        const ScreenRect& a = *m_gameArea;
        const int32_t x = static_cast<int32_t>(std::lround(a.x)), y = static_cast<int32_t>(std::lround(a.y));
        return PixelRect{ std::max(0, x), std::max(0, y), static_cast<uint32_t>(std::lround(a.w)), static_cast<uint32_t>(std::lround(a.h)) };
    };
    const std::optional<PixelRect> areaAtStart = areaRect();
    m_renderer->setDisplayRect(areaAtStart);
    const VkExtent2D sceneExtent = m_renderer->renderExtent();
    auto addView = [&](const Camera& c, const ViewRect& given, int cutout = -1, int window = 0) {
        ViewRect r = given;
        if (onCanvas) {
            const auto at = std::find(canvas.ids.begin(), canvas.ids.end(), window);
            if (at == canvas.ids.end()) return; // its window is not open
            const PixelRect& part = canvas.layout.windows[static_cast<size_t>(at - canvas.ids.begin())];
            if (part.width == 0 || part.height == 0) return; // minimised: nothing to draw it in
            r = viewInCanvas(given, part, canvas.layout.size);
        } else if (window != 0) {
            return; // a view of a window that is not drawn (not open, or a headset takes the picture)
        }
        DrawView& d = drawViews[viewCount];
        d.camera = c;
        d.rect = r;
        d.cutout = cutout;
        d.aspect = viewAspect(r, sceneExtent);
        d.view = glm::lookAt(c.position, c.target, c.up);
        d.proj = engineProjection(c.fovDegrees, d.aspect, c.nearPlane, c.farPlane); // Vulkan's flipped Y, tall screens
        if (viewCount == 0) {
            d.lighting = m_lightingBuffer.get();
        } else {
            while (m_viewLighting.size() < viewCount) {
                m_viewLighting.push_back(std::make_unique<LightingBuffer>(m_renderer->device()));
                m_viewLighting.back()->setTextureFeedback(m_textureStreamer->feedback());
            }
            d.lighting = m_viewLighting[viewCount - 1].get();
        }
        ++viewCount;
    };
    std::array<EyeView, kMaxViews> eyes;
    const uint32_t eyeCount = m_eyeViews ? std::min(m_eyeViews(m_camera, eyes.data(), kMaxViews), kMaxViews) : 0;
    for (uint32_t i = 0; i < eyeCount; ++i) {
        addView(eyes[i].camera, eyes[i].rect);
        drawViews[i].view = eyes[i].view;
        drawViews[i].proj = eyes[i].proj;
    }
    if (eyeCount == 0 && m_views.empty()) addView(m_camera, ViewRect{});
    for (const View& v : m_views)
        if (eyeCount == 0 && viewCount < kMaxViews) addView(v.camera, v.rect, v.cutout, v.window);
    if (viewCount == 0) addView(m_camera, ViewRect{}); // every view was for a window that is not drawn: the main camera
    if (viewCount == 0) { // not even the main window has room (minimised on the canvas): the whole picture, as without windows
        DrawView& d = drawViews[viewCount++];
        d.camera = m_camera;
        d.rect = ViewRect{};
        d.aspect = viewAspect(d.rect, sceneExtent);
        d.view = glm::lookAt(m_camera.position, m_camera.target, m_camera.up);
        d.proj = engineProjection(m_camera.fovDegrees, d.aspect, m_camera.nearPlane, m_camera.farPlane);
        d.lighting = m_lightingBuffer.get();
    }
    // One view over the whole picture: the effects made for that (TAA, FSR 2, screen-space passes, culled lights)
    // may run. A canvas is never that, even with one view in it.
    const bool singleView = viewCount == 1 && !onCanvas;
    // FSR 2 (ENG-F14): one view, jittered in FSR 2's own pattern; it replaces TAA.
    const bool fsr2On = m_renderer->fsr2Wanted() && singleView;
    if (fsr2On) {
        Renderer::Fsr2Camera c;
        c.viewProj = drawViews[0].proj * drawViews[0].view;
        c.jitterPixels = m_renderer->fsr2Jitter(m_taaFrame++);
        drawViews[0].proj = taaJitteredProjection(drawViews[0].proj, c.jitterPixels,
                                                  glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)));
        c.jitteredViewProj = drawViews[0].proj * drawViews[0].view;
        c.nearPlane = drawViews[0].camera.nearPlane;
        c.farPlane = drawViews[0].camera.farPlane;
        c.fovYRadians = glm::radians(drawViews[0].camera.fovDegrees);
        c.frameMs = dt * 1000.0f;
        m_renderer->setFsr2Camera(c);
    }
    // TAA (ENG-F05 part 2): one view drawn with a sub-pixel offset that changes every frame.
    const bool taaOn = m_taaOn && singleView && !fsr2On;
    if (taaOn)
        drawViews[0].proj = taaJitteredProjection(drawViews[0].proj, taaJitter(m_taaFrame++, m_taaSettings),
                                                  glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)));
    m_renderer->setTaa(taaOn);
    const glm::mat4& view = drawViews[0].view;
    const glm::mat4& proj = drawViews[0].proj;
    m_renderer->setTaaCamera(proj * view);
    m_renderer->setDofCamera(proj, dt);
    m_renderer->setOcclusionSingleView(singleView); // its depth map is the first view's

    // Cascaded shadow maps (khy::ShadowMap) from the key light (lights[0])
    // only. Each view's frustum, out to kShadowDistance, is cut into
    // ShadowMap::kCascades slices, nearest first, each drawn into its own
    // tile of the map, so near shadows are sharp and far ones still exist.
    // lightViewProjs[i] is view i's far cascade; the nearer ones are it
    // scaled and shifted (ShadowMap::cascadeScaleOffset), which is how the
    // shaders pick one. Every cascade is snapped to its own texels so
    // edges don't shimmer as the camera moves. Split screen: each view has
    // its own cascades, framed on its own camera.
    constexpr float kShadowDistance = 80.0f;
    if (m_shadowMap->setTiles(viewCount * ShadowMap::kCascades)) {
        writeShadowMapDescriptor();
        m_farCascade.valid = false; // a new image: nothing cached in it
    }
    std::array<glm::mat4, kMaxViews> lightViewProjs;
    std::array<std::array<glm::mat4, ShadowMap::kCascades>, kMaxViews> cascadeViewProjs;
    std::array<std::array<glm::vec4, ShadowMap::kCascades>, kMaxViews> cascadeScaleOffsets, cascadeTiles;
    const glm::vec3 lightDir = m_lighting.lights[0].direction;
    const uint32_t tileRes = m_shadowMap->tileResolution();
    // Cached far cascade (PF8): the far cascade (and the light matrix the nearer ones are placed in) is kept from
    // the frame it was drawn, until it is shadowCacheFrames old, the sun turns, a camera moves past a tenth of
    // the cascade's reach or the views change. The nearer cascades are placed in the kept matrix and drawn as usual.
    bool keepFar = m_shadowCacheFrames > 1 && m_farCascade.valid && m_farCascade.views == viewCount &&
                   m_farCascade.age + 1 < static_cast<uint32_t>(m_shadowCacheFrames) &&
                   glm::dot(lightDir, m_farCascade.lightDir) > 0.99999f && m_shadowMap->holdsDepth();
    std::array<std::array<glm::vec4, ShadowMap::kCascades>, kMaxViews> viewSpheres;
    for (uint32_t i = 0; i < viewCount; ++i) {
        const DrawView& d = drawViews[i];
        glm::vec3 forward = d.camera.target - d.camera.position;
        if (glm::dot(forward, forward) < 1e-12f) forward = glm::vec3(0.0f, 0.0f, -1.0f);
        const float tanHalfFovY = 1.0f / std::abs(d.proj[1][1]);
        const float aspect = std::abs(d.proj[1][1] / d.proj[0][0]);
        // The lens from the projection (it already handles tall screens).
        // A near plane at 0 would put every logarithmic split at 0.
        const float nearPlane = std::max(0.01f, d.camera.nearPlane);
        viewSpheres[i] = ShadowMap::cascadeSpheres(d.camera.position, forward, tanHalfFovY, aspect, nearPlane,
                                                   std::min(d.camera.farPlane, kShadowDistance));
        const glm::vec4& far = viewSpheres[i][ShadowMap::kCascades - 1];
        const glm::vec4& kept = m_farCascade.sphere[i];
        if (keepFar && (glm::length(glm::vec3(far) - glm::vec3(kept)) > 0.1f * kept.w || std::abs(far.w - kept.w) > 0.05f * kept.w))
            keepFar = false;
    }
    if (keepFar) {
        ++m_farCascade.age;
    } else {
        m_farCascade.age = 0;
        m_farCascade.views = viewCount;
        m_farCascade.lightDir = lightDir;
        m_farCascade.valid = m_shadowCacheFrames > 1;
        for (uint32_t i = 0; i < viewCount; ++i) {
            const glm::vec4& far = viewSpheres[i][ShadowMap::kCascades - 1];
            m_farCascade.sphere[i] = far;
            m_farCascade.lightViewProj[i] = ShadowMap::computeLightViewProj(lightDir, glm::vec3(far), far.w, tileRes);
        }
    }
    for (uint32_t i = 0; i < viewCount; ++i) {
        const auto& spheres = viewSpheres[i];
        const float farRadius = m_farCascade.sphere[i].w;
        lightViewProjs[i] = m_farCascade.lightViewProj[i];
        for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
            cascadeScaleOffsets[i][c] = c + 1 == ShadowMap::kCascades
                ? glm::vec4(1.0f, 1.0f, 0.0f, 0.0f)
                : ShadowMap::cascadeScaleOffset(lightViewProjs[i], lightDir, farRadius, glm::vec3(spheres[c]), spheres[c].w, tileRes);
            cascadeViewProjs[i][c] = ShadowMap::cascadeViewProj(lightViewProjs[i], cascadeScaleOffsets[i][c]);
            cascadeTiles[i][c] = m_shadowMap->tileRect(i * ShadowMap::kCascades + c);
        }
    }
    const bool drawFarCascade = !keepFar;
    const glm::mat4& lightViewProj = lightViewProjs[0];
    m_frameViews.count = viewCount;
    for (uint32_t i = 0; i < viewCount; ++i) {
        m_frameViews.viewProj[i] = drawViews[i].proj * drawViews[i].view;
        m_frameViews.proj[i] = drawViews[i].proj;
        m_frameViews.eye[i] = drawViews[i].camera.position;
        m_frameViews.cutout[i] = drawViews[i].cutout;
        m_frameViews.cascades[i] = cascadeViewProjs[i];
    }

    // Point-light shadows: the first ShadowMap::kMaxPointShadows point lights that cast shadows
    // (Lighting::pointShadowSlots) get six faces each, in their slot's tiles of the point map:
    // tile = slot * ShadowMap::kPointFaces + face. The map shrinks to one tile when none casts.
    const std::array<int, Lighting::kMaxLights> pointSlots = m_lighting.pointShadowSlots();
    bool anyPointShadow = false;
    for (int s : pointSlots) anyPointShadow = anyPointShadow || s >= 0;
    if (m_pointShadowMap->setTiles(anyPointShadow ? ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces : 1)) writeShadowMapDescriptor();
    std::array<glm::mat4, size_t{ ShadowMap::kMaxPointShadows } * ShadowMap::kPointFaces> pointViewProjs{};
    std::array<glm::vec4, size_t{ ShadowMap::kMaxPointShadows } * ShadowMap::kPointFaces> pointTiles{};
    for (uint32_t t = 0; t < ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces; ++t) pointTiles[t] = m_pointShadowMap->tileRect(t);
    for (int l = 0; l < Lighting::kMaxLights; ++l) {
        if (pointSlots[static_cast<size_t>(l)] < 0) continue;
        const Light& light = m_lighting.lights[static_cast<size_t>(l)];
        for (uint32_t f = 0; f < ShadowMap::kPointFaces; ++f)
            pointViewProjs[static_cast<uint32_t>(pointSlots[static_cast<size_t>(l)]) * ShadowMap::kPointFaces + f] =
                ShadowMap::pointFaceViewProj(light.position, f, light.shadowRange, m_pointShadowMap->tileResolution());
    }

    RenderContext renderCtx{};
    renderCtx.pass = scenePass();
    renderCtx.shadowMapGroup = m_shadowMapGroup;
    renderCtx.defaultMaterialGroup = m_defaultTextureGroup;
    renderCtx.viewCount = viewCount;

    // The lighting buffers are written once per frame, after
    // beginFrame() below and before any module's render() binds them:
    // every lit module shares one buffer and descriptor set per view
    // and frame in flight (see LightingBuffer.h).
    if (m_toneMapperOverride) m_lighting.toneMapper = *m_toneMapperOverride;
    m_renderer->setPostParams(makePostParams(m_lighting.toneMapper, m_lighting.exposure, m_lighting.grade));
    m_renderer->setColorLut(m_lighting.lut);
    const SkyEnvironment* skyEnv = nullptr;
    if (m_lighting.sky.kind != Sky::Kind::None && !m_skyRenderer) {
        m_skyRenderer = std::make_unique<SkyRenderer>(*this);
        // Screenshot tests compare exact pictures: no frame may show the previous sky's reflections.
        if (m_harness && !m_harness->shots.empty()) m_skyRenderer->setAsyncReflections(false);
    }
    if (m_skyRenderer) {
        KHY_ENGINE_SECTION("sky prepare");
        skyEnv = &m_skyRenderer->prepare(m_lighting.sky, m_lighting.fog, m_lighting.ambientColor);
    }
    m_bakeSky = skyEnv ? skyEnv->ambient : SkySH::constant(m_lighting.ambientColor);
    {
        KHY_ENGINE_SECTION("light probes");
        autoBakeLightProbes(dt);
        stepLightProbeBake();
        stepLiveLightProbes(dt);
    }
    // Ground mist: after the modules pushed it this frame, before the lit shaders read it. It drifts with
    // the weather's wind unless the game set its own (setGroundMistWind).
    if (m_groundMist) {
        KHY_ENGINE_SECTION("ground mist");
        const auto mistStart = std::chrono::steady_clock::now();
        m_groundMist->setWind(m_groundMistWindSet ? m_groundMistWind : m_lighting.weather.wind);
        m_groundMist->follow(m_groundMistFocusSet ? m_groundMistFocus : m_camera.position);
        m_groundMist->update(dt);
        m_groundMistMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - mistStart).count();
    } else {
        m_groundMistMs = 0.0f;
    }

    // ImGui's NewFrame() (inside beginFrame()) must only be called
    // for a frame that will also reach Render() — calling it here,
    // unconditionally, before knowing whether m_renderer->beginFrame()
    // will even succeed, was a real bug: when the swapchain is out
    // of date (e.g. mid-resize) and beginFrame() returns false, this
    // whole block gets skipped, so Render() never runs for that
    // frame — and the *next* frame's NewFrame() call then fires
    // without a matching Render() in between, which is exactly
    // ImGui's own "Forgot to call Render() or EndFrame()" assertion.
    // Found by actually reproducing it (resizing the window under
    // Xvfb crashed a real running session), not by inspection alone.
    // Fixed by moving both calls inside the success branch below,
    // so they only ever run for a frame guaranteed to complete.
    const auto benchBeforeBegin = BenchClock::now();
    // Verifying draws one frame a second's worth of frames apart: the
    // check only needs the simulation, and a picture now and then shows it's alive.
    constexpr uint64_t kVerifyDrawEvery = 60;
    const bool drawThisFrame = !m_replay->verifying || m_replay->frame % kVerifyDrawEvery == 0;
    // Timed (task 162e): the wait for this frame slot's GPU work and the swapchain image is
    // where a long GPU frame or a slow present shows up on the CPU side.
    const bool frameBegun = drawThisFrame && [this] {
        // Not a benchmark section: the report times this wait itself (benchAfterBegin).
        static const uint32_t zone = Profiler::get().intern("engine: begin frame (GPU and swapchain wait)");
        const EngineSection timed(zone, "begin frame", nullptr);
        return m_renderer->beginFrame();
    }();
    m_nothingShown = drawThisFrame && !frameBegun; // a minimised window: finishFrame keeps the loop from spinning
    if (m_benchShots || m_harness || !m_screenshotsTaken.empty() || m_videoRec) {
        // beginFrame() read back an earlier frame's screenshot: this
        // frame paid for the copy, so it isn't measured either.
        const auto handOver = BenchClock::now();
        std::vector<Renderer::FrameCapture> captures = m_renderer->takeCaptures();
        if (m_bench && !captures.empty()) m_bench->excludeFrame();
        for (Renderer::FrameCapture& c : captures) {
            if (c.tag & kVideoTag) finishVideoFrame(std::move(c));
            else if (c.tag & kScreenshotTag) finishScreenshot(std::move(c));
            else if (m_harness && (c.tag & Harness::kTag)) m_harness->save(std::move(c));
            else if (m_benchShots) m_benchShots->keep(c.tag, std::move(c));
        }
        // The frame-rate readout leaves the copy and the hand-over out (khy/FpsCounter.h): a
        // recorded video shows the game's frame rate, not the recording's.
        if (!captures.empty()) {
            const double saving = m_renderer->takeCaptureSeconds() + std::chrono::duration<double>(BenchClock::now() - handOver).count();
            m_debugUi->addFrameSaving(saving);
            if (m_harness) m_harness->pendingSaving += saving;
        }
    }
    const auto benchAfterBegin = BenchClock::now();
    auto benchBeforeEnd = benchAfterBegin, benchAfterEnd = benchAfterBegin;
    if (frameBegun) {
        // The passes' setup and the lighting buffers, up to the UI (ended below).
        static const uint32_t passSetupZone = Profiler::get().intern("engine: pass setup");
        std::optional<EngineSection> passSetup(std::in_place, passSetupZone, "pass setup", m_bench.get());
        // A new sky reflection map (the day/night clock's), uploaded with this frame's commands.
        if (m_skyRenderer) {
            m_commandList->reset(m_renderer->currentCommandBuffer());
            m_skyRenderer->recordUploads(*m_commandList);
        }
        // After beginFrame's fence wait: this frame slot's buffers are
        // free, while the other slot may still be drawing on the GPU.
        // Screen-space GI: last frame's result for the first view's shading
        // (one view only), its images sized for this frame first.
        const bool giOn = m_screenGiOn && singleView;
        if (giOn) {
            if (!m_screenGi) m_screenGi = std::make_unique<ScreenGiPass>(m_renderer->device());
            m_screenGi->prepare(sceneExtent);
        }
        const bool giReady = giOn && m_screenGi->ready();
        // Reflections the same way (ENG-F02).
        const bool reflOn = m_reflections != Reflections::Off && singleView;
        if (reflOn) {
            if (!m_reflectionPass) m_reflectionPass = std::make_unique<ReflectionPass>(m_renderer->device());
            m_reflectionPass->prepare(sceneExtent);
        }
        const bool reflReady = reflOn && m_reflectionPass->ready();
        // Refraction: this frame's scene before the see-through surfaces, copied mid-pass (ENG-F02 part 4).
        const bool refractOn = reflOn && !m_refractionsOff && !m_sceneCovered;
        // Task 203: the same copy for the heat haze over flames, without refraction (wantSceneBehind).
        const bool behindOn = refractOn || (!m_behindWanted.empty() && singleView && !m_sceneCovered && !glTier() &&
                                            m_renderer->sceneDepthReadable());
        // Volumetric fog (ENG-F03): this frame's grid, lit after the shadow pass, read by this frame's shading.
        // The ground mist is drawn per pixel (lighting_ubo.glsl groundMistAlong), not in the grid, but the
        // misty air above it is the mood's fog with its light shafts: mist to draw turns the grid on too
        // (setGroundMistFogGrid(false) or KHY_MIST_FOG_GRID=0: the plain fog above it instead, cheaper).
        const bool mistOn = m_groundMist && m_groundMistAmount > 0.0f;
        const bool fogVolumeOn = (m_volumetricFogOn || (mistOn && m_groundMistFogGrid)) && singleView && m_lighting.fog.enabled && !m_sceneCovered;
        bool cloudPassOn = false; // decided with the first view's lighting (volumetric clouds' noise ready)
        if (fogVolumeOn && !m_volumetricFog)
            m_volumetricFog = std::make_unique<VolumetricFogPass>(m_renderer->device(), m_lightingBuffer->descriptorSetLayout(),
                                                                  rhi::VulkanBindGroupLayout::vk(*m_shadowMapLayout));
        if (fogVolumeOn) m_volumetricFog->prepare(m_volumetricFogSettings);
        if (behindOn) {
            if (!m_behindPass) m_behindPass = std::make_unique<BehindPass>(m_renderer->device());
            m_behindPass->prepare(sceneExtent);
        }
        // Meshes record themselves for rays while they draw (recordRayDraw).
        m_rayDraws.clear();
        // Ray-traced sun shadows (ENG-F07): last frame's rays for this frame's shading, cast again after it.
        // Through ray query, or the compute BVH tracer where there's none (ENG-F86).
        const bool hardwareRays = m_renderer->device().rayQuery() && !m_raysSoftware;
        const bool shadowRaysOn = m_shadowRays != ShadowRays::Off && singleView && (hardwareRays || m_raysSoftware) && !m_sceneCovered;
        if (shadowRaysOn) {
            if (!m_shadowRayPass) m_shadowRayPass = std::make_unique<ShadowRayPass>(m_renderer->device(), m_raysSoftware);
            m_shadowRayPass->prepare(sceneExtent);
        }
        const bool shadowRaysReady = shadowRaysOn && m_shadowRayPass->ready();
        // The path-traced reference view (task 68b, khy/PathTrace.h): one camera, ray query only (it says why when not).
        const bool pathTraceOn = pathtrace::on() && singleView && !m_sceneCovered;
        if (pathTraceOn && !hardwareRays) {
            pathtrace::Stats why;
            why.available = false;
            why.reason = m_raysSoftware ? "off with software rays (KHY_SOFTWARE_RAYS): the path tracer needs ray query"
                                        : "needs inline ray tracing (VK_KHR_ray_query), which this device does not have";
            pathtrace::report(why);
        }
        // Contact shadows (ENG-F16): last frame's march for this frame's shading, marched again after it.
        const Light& contactSun = m_lighting.lights[0];
        const bool contactOn = m_contactShadowsOn && singleView && !m_sceneCovered && contactSun.enabled && contactSun.isDirectional &&
                               contactSun.intensity > 0.0f;
        if (contactOn) {
            if (!m_contactShadowPass) m_contactShadowPass = std::make_unique<ContactShadowPass>(m_renderer->device());
            m_contactShadowPass->prepare(sceneExtent);
        }
        const bool contactReady = contactOn && m_contactShadowPass->ready();
        // Many lights (ENG-F08): this frame's, listed per cell after the shadow pass (one view; split screen walks them all).
        // With one view the ones out of it are left out first (task 133e): the cells' pass then
        // tests only the lamps in front of the camera, not the whole town's.
        std::vector<ClusterLightPass::GpuLight> manyLights;
        const bool cullMany = singleView && !m_clustersOff;
        for (const Light& l : m_lighting.manyLights)
            if (l.enabled && !l.isDirectional && l.intensity > 0.0f) {
                // A light kept to its room (Light::clipHalf, task 133i) reaches no farther than the room's far corner.
                const float reach = l.clipped() ? std::min(l.range > 0.0f ? l.range : Lighting::kDefaultManyRange, l.clippedReach())
                                                : (l.range > 0.0f ? l.range : Lighting::kDefaultManyRange);
                if (cullMany && !clusterLightInView(m_clusterGrid, view, proj, l.position, reach)) continue;
                // A lamp that fades with the square of the distance (Light::inverseSquare) goes up with its
                // intensity negative (pbr_common.glsl's many-light loop; task 133f). The fade keeps its own
                // range (the window), the reach only says which cells list it.
                ClusterLightPass::GpuLight g;
                g.positionRange = glm::vec4(l.position, reach);
                g.colorIntensity = glm::vec4(l.color, l.inverseSquare ? -l.intensity : l.intensity);
                g.clipCentreRange = glm::vec4(l.clipCentre, l.range > 0.0f ? l.range : Lighting::kDefaultManyRange);
                if (l.clipped()) g.clipHalfYaw = glm::vec4(l.clipHalf, l.clipYaw);
                g.cone = l.spotCone(); // G837
                manyLights.push_back(g);
            }
        if (!manyLights.empty()) {
            if (!m_clusterLights) m_clusterLights = std::make_unique<ClusterLightPass>(m_renderer->device(), m_clusterGrid);
            m_clusterLights->upload(m_renderer->currentFrameIndex(), manyLights);
        }
        const bool manyOn = !manyLights.empty();
        // Decals (ENG-F12): this frame's records, and their bounding spheres listed per cell like the many lights.
        m_decals.update(m_now);
        const uint32_t frameSlot = m_renderer->currentFrameIndex();
        bool decalsOn = false;
        if (m_decalTextures && m_decals.count() > 0) {
            m_decals.build(m_now, m_decalRecords, m_decalSpheres);
            decalsOn = !m_decalRecords.empty();
        }
        if (decalsOn) {
            if (!m_decalCells) m_decalCells = std::make_unique<ClusterLightPass>(m_renderer->device(), m_clusterGrid);
            BackendPtr<Buffer>& records = m_decalBuffers[frameSlot];
            if (!records)
                records = std::make_unique<Buffer>(m_renderer->device(), DecalSet::kMax * sizeof(GpuDecal), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                   BufferMemory::Upload);
            records->upload(m_decalRecords.data(), m_decalRecords.size() * sizeof(GpuDecal));
            std::vector<ClusterLightPass::GpuLight> spheres;
            spheres.reserve(m_decalSpheres.size());
            for (const glm::vec4& s : m_decalSpheres) spheres.push_back({ s, glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f) });
            m_decalCells->upload(frameSlot, spheres);
        }
        m_recordRays = shadowRaysOn || (reflOn && (m_reflections == Reflections::Khy || m_reflections == Reflections::Classic) &&
                                        hardwareRays) || (pathTraceOn && hardwareRays);
        for (uint32_t i = 0; i < viewCount; ++i) {
            if (i == 0 && giReady)
                drawViews[i].lighting->setScreenGi(m_screenGi->light(), m_screenGi->depth(), m_screenGi->sampler(), m_screenGi->viewProj(),
                                                   m_screenGi->size());
            else
                drawViews[i].lighting->setScreenGi(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, glm::mat4(1.0f), glm::vec2(0.0f));
            if (i == 0 && fogVolumeOn) drawViews[i].lighting->setFogVolume(m_volumetricFog->volume(), m_volumetricFog->sampler(), m_volumetricFog->settings());
            else drawViews[i].lighting->setFogVolume(VK_NULL_HANDLE, VK_NULL_HANDLE, m_volumetricFogSettings);
            drawViews[i].lighting->setGroundMist(mistOn ? m_groundMist.get() : nullptr, m_groundMistAmount);
            if (manyOn) {
                const uint32_t f = m_renderer->currentFrameIndex();
                drawViews[i].lighting->setManyLights(m_clusterLights->lights(f), m_clusterLights->counts(f), m_clusterLights->indices(f),
                                                     m_clusterLights->count(f), m_clusterLights->grid(),
                                                     glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)),
                                                     !singleView || m_clustersOff);
            } else {
                drawViews[i].lighting->setManyLights(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0, m_clusterGrid, glm::vec2(1.0f), false);
            }
            // Decals in the first view only for now: their cells are made for its camera.
            if (i == 0 && decalsOn && singleView)
                drawViews[i].lighting->setDecals(m_decalBuffers[frameSlot]->handle(), m_decalCells->counts(frameSlot), m_decalCells->indices(frameSlot),
                                                 static_cast<uint32_t>(m_decalRecords.size()), m_decalCells->grid(),
                                                 glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)),
                                                 m_decalTextures->view(), m_decalTextures->sampler());
            else
                drawViews[i].lighting->setDecals(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0, m_clusterGrid, glm::vec2(1.0f), VK_NULL_HANDLE,
                                                 VK_NULL_HANDLE);
            if (i == 0 && shadowRaysReady)
                drawViews[i].lighting->setShadowRays(m_shadowRayPass->image(), m_shadowRayPass->sampler(), m_shadowRayPass->viewProj(),
                                                     m_shadowRayPass->size(), m_shadowRaySettings.reprojectSlack);
            else
                drawViews[i].lighting->setShadowRays(VK_NULL_HANDLE, VK_NULL_HANDLE, glm::mat4(1.0f), glm::vec2(0.0f), m_shadowRaySettings.reprojectSlack);
            if (i == 0 && contactReady)
                drawViews[i].lighting->setContactShadows(m_contactShadowPass->image(), m_contactShadowPass->sampler(), m_contactShadowPass->viewProj(),
                                                         m_contactShadowPass->size(), m_contactShadowSettings.reprojectSlack);
            else
                drawViews[i].lighting->setContactShadows(VK_NULL_HANDLE, VK_NULL_HANDLE, glm::mat4(1.0f), glm::vec2(0.0f),
                                                         m_contactShadowSettings.reprojectSlack);
            // Volumetric clouds (the living sky): their noise is made on a worker thread
            // (prepareVolumetricClouds) and uploaded when ready; the flat layer until then.
            if (i == 0 && !m_cloudNoise && m_lighting.weather.clouds > 0.0f && drawnSkyLife(m_lighting.life, m_skyQuality).cloudVolume > 0.0f) {
                prepareVolumetricClouds();
                const bool repeatable = m_harness && m_harness->fixedDt.has_value();
                if (repeatable || m_cloudNoiseJob->data.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    const auto waited = std::chrono::steady_clock::now();
                    const CloudNoiseData data = m_cloudNoiseJob->data.get();
                    const auto uploaded = std::chrono::steady_clock::now();
                    m_cloudNoise = std::make_unique<CloudNoiseTextures>(m_renderer->device(), data);
                    const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
                    log::get("Application")->info("volumetric clouds: noise made in {:.1f} ms on a worker ({:.1f} ms after it was asked for), "
                                                  "this frame waited {:.1f} ms for it, upload {:.1f} ms",
                                                  m_cloudNoiseJob->madeMs, ms(m_cloudNoiseJob->asked, uploaded), ms(waited, uploaded),
                                                  ms(uploaded, std::chrono::steady_clock::now()));
                    m_cloudNoiseJob.reset();
                }
            }
            if (m_cloudNoise) drawViews[i].lighting->setCloudNoise(m_cloudNoise->shape(), m_cloudNoise->detail(), m_cloudNoise->sampler());
            else drawViews[i].lighting->setCloudNoise(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE);
            // The cloud pass (one view): half the rays a side, blended over frames, for the sky to read.
            if (i == 0) {
                cloudPassOn = singleView && m_cloudNoise && !m_cloudsFullRes && !m_sceneCovered && engineCloudsDrawn(m_lighting.sky.kind, m_lighting.life.cloudsOverPicture) &&
                              m_lighting.weather.clouds > 0.0f && drawnSkyLife(m_lighting.life, m_skyQuality).cloudVolume > 0.0f;
                if (cloudPassOn) {
                    if (!m_cloudPass) m_cloudPass = std::make_unique<CloudPass>(m_renderer->device(), m_lightingBuffer->descriptorSetLayout());
                    m_cloudPass->beginFrame(glm::uvec2(sceneExtent.width, sceneExtent.height));
                }
            }
            if (i == 0 && cloudPassOn)
                drawViews[i].lighting->setCloudImage(m_cloudPass->image(), m_cloudPass->sampler(),
                                                     glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)),
                                                     m_cloudPass->history());
            else
                drawViews[i].lighting->setCloudImage(VK_NULL_HANDLE, VK_NULL_HANDLE, glm::vec2(1.0f), 0.0f);
            if (m_lightProbeTextures && m_lightProbesOn)
                drawViews[i].lighting->setLightProbes({ m_lightProbeTextures->view(0), m_lightProbeTextures->view(1), m_lightProbeTextures->view(2), m_lightProbeTextures->view(3) },
                                                      m_lightProbeTextures->sampler(), m_lightProbeGrid.min(), m_lightProbeGrid.cell(),
                                                      m_lightProbeGrid.dims(), m_probeVisibility ? m_lightProbeTextures->depthView() : VK_NULL_HANDLE);
            else
                drawViews[i].lighting->setLightProbes({}, VK_NULL_HANDLE, glm::vec3(0.0f), glm::vec3(1.0f), glm::ivec3(1));
            if (i == 0 && behindOn) drawViews[i].lighting->setBehind(m_behindPass->image(), m_behindPass->sampler(), m_behindPass->size(), refractOn);
            else drawViews[i].lighting->setBehind(VK_NULL_HANDLE, VK_NULL_HANDLE, glm::vec2(0.0f));
            if (i == 0 && reflReady)
                drawViews[i].lighting->setReflections(m_reflectionPass->light(), m_reflectionPass->depth(), m_reflectionPass->sampler(),
                                                      m_reflectionPass->viewProj(), m_reflectionPass->size(), m_reflectionSettings.maxRoughness);
            else
                drawViews[i].lighting->setReflections(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, glm::mat4(1.0f), glm::vec2(0.0f),
                                                      m_reflectionSettings.maxRoughness);
            drawViews[i].lighting->setFrame(m_renderer->currentFrameIndex());
            // The living sky: twinkle and meteors run on the frame clock (fixed under KHY_FIXED_DT and in
            // replays), wrapped every hour so the shader's sines stay precise.
            drawViews[i].lighting->setSky(drawnSkyLife(m_lighting.life, m_skyQuality), std::fmod(m_now, 3600.0f));
            drawViews[i].lighting->setEnvironmentMap(m_skyRenderer ? m_skyRenderer->reflections() : nullptr,
                                                     m_skyRenderer ? m_skyRenderer->reflectionLevels() : 0);
            drawViews[i].lighting->setCutout(drawViews[i].cutout); // each view its own player's (G614)
            drawViews[i].lighting->update(m_lighting, drawViews[i].camera.position, lightViewProjs[i],
                                          drawViews[i].proj * drawViews[i].view, skyEnv,
                                          cascadeTiles[i].data(), cascadeScaleOffsets[i].data(),
                                          anyPointShadow ? pointViewProjs.data() : nullptr, pointTiles.data());
        }
        passSetup.reset();
        {
            KHY_ENGINE_SECTION("developer UI");
            const VkExtent2D extent = m_renderer->extent();
            m_debugUi->beginFrame(windowSafeRect(), static_cast<float>(extent.width), static_cast<float>(extent.height)); // the panels use the whole window
        }
        // Developer panels: compiled out of shipping builds (khy/DevTools.h).
        // The players' UI (UiModule's RmlUi menus and HUDs) runs here too
        // and stays in them: without it a shipping build had no menus at all.
        for (Module* m : m_initOrder) {
            if ((dev::kEnabled || m->playerUi()) && m->uiVisible()) safeInvoke(m, "renderUi", [&] { m->renderUi(); });
            if constexpr (dev::kEnabled) safeInvoke(m, "renderUiOverlay", [&] { m->renderUiOverlay(); });
        }
        // G784 (Windows 5d4b9a34d: on every Ctrl+J the first frame had half the UI view's game picture black, the next four
        // clean): the editor moves the game's area in its UI, after this frame's scene was set up for the old one (its size,
        // its passes). The picture keeps that size and is put into the new area for this one frame (Renderer::setPresentRect),
        // a slight stretch instead of a black half; the next frame sets the scene up for the new area.
        if (const std::optional<PixelRect> areaNow = areaRect(); areaNow.has_value() != areaAtStart.has_value() ||
            (areaNow && (areaNow->x != areaAtStart->x || areaNow->y != areaAtStart->y || areaNow->width != areaAtStart->width ||
                         areaNow->height != areaAtStart->height)))
            m_renderer->setPresentRect(areaNow);

        VkCommandBuffer cmd = m_renderer->currentCommandBuffer();
        m_commandList->reset(cmd);
        const ComputeContext computeCtx{ m_commandList.get() };

        // compute() is gated by the same advancingThisFrame flag as
        // fixedUpdate/update: a compute-driven simulation (e.g.
        // ParticleModule) that ran unconditionally here would keep
        // visibly moving every frame even while "paused," defeating
        // the entire point of holding a frame steady for inspection.
        if (advancingThisFrame) {
            for (Module* m : m_initOrder) {
                safeInvoke(m, "compute", [&] { m->onCompute(computeCtx); });
            }
        }
        // computeEveryFrame() runs paused or not, unless a menu covers the
        // scene (nothing is drawn then): see Module.h.
        if (!m_sceneCovered) {
            for (Module* m : m_initOrder) {
                safeInvoke(m, "computeEveryFrame", [&] { m->computeEveryFrame(computeCtx); });
            }
        }
        // The ground mist's drawn grid for this frame (khy::LightingBuffer::recordGroundMist), before
        // anything that shades with the lighting set.
        bool mistToWork = false;
        for (uint32_t i = 0; i < viewCount; ++i) mistToWork = mistToWork || drawViews[i].lighting->groundMistPending();
        if (mistToWork) {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("ground mist"));
            for (uint32_t i = 0; i < viewCount; ++i) drawViews[i].lighting->recordGroundMist(cmd);
        }
        // Engine parts that step on the GPU before the 3D pass (addFrameCompute).
        {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("frame compute"));
            for (const auto& step : m_frameCompute) step.second(computeCtx);
        }

        // The shadow pass — a real, separate render pass, entirely
        // before the main color pass begins (see ShadowMap.h's own
        // comment on why: its render pass ends with the depth
        // image transitioned to SHADER_READ_ONLY, which the main
        // pass's fragment shader then samples directly). Most
        // modules' renderShadow() is the Module base class's own
        // no-op default; only real shadow casters (see CubeModule)
        // do anything here.
        ShadowRenderContext shadowCtx{};
        shadowCtx.list = m_commandList.get();
        shadowCtx.pass = shadowPass();
        shadowCtx.lightViewProj = lightViewProj;
        shadowCtx.frameIndex = m_renderer->currentFrameIndex();
        // A full-screen opaque menu hides the 3D view (setSceneCovered):
        // the shadow pass and render() are skipped. The scene pass
        // still begins, so its clear and the overlay are unchanged;
        // prepass() still runs (thumbnails for that very menu are made
        // there) and scene-only prepass work checks sceneCovered.
        const bool drawScene = !m_sceneCovered;
        if (!drawScene) m_farCascade.valid = false; // the far tile isn't drawn with this frame's matrix
        if (drawScene) {
            const int sunShadows = m_renderer->beginGpuZone(gpuZoneId("sun shadows"));
            // Shadows off (settings, the phone profile): the pass still runs, so the map is cleared and left readable,
            // but no caster is drawn. Before this the casters were drawn anyway: 9 ms of "sun shadows" on the Xiaomi
            // in CB with shadows=false (7 Dec capture). The far tile is redrawn when shadows come back.
            const bool sunCasters = m_lighting.shadowsEnabled;
            if (!sunCasters) m_farCascade.valid = false;
            m_shadowMap->beginRenderPass(cmd, sunCasters && !drawFarCascade); // keep: the far tiles hold last frame's depth
            m_shadowCascadesDrawn = 0;
            m_hairShadowNow = {};
            for (uint32_t i = 0; sunCasters && i < viewCount; ++i) {
                for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
                    const uint32_t tile = i * ShadowMap::kCascades + c;
                    if (!drawFarCascade && c + 1 == ShadowMap::kCascades) continue; // cached (PF8)
                    if (!drawFarCascade) m_shadowMap->clearTile(cmd, tile);
                    ++m_shadowCascadesDrawn;
                    m_shadowMap->beginTile(cmd, tile);
                    shadowCtx.lightViewProj = cascadeViewProjs[i][c];
                    shadowCtx.viewIndex = i;
                    shadowCtx.cascade = c;
                    shadowCtx.tile = tile;
                    for (Module* m : m_initOrder) {
                        // KHY_SHADOW_SPLIT=1 (profiling): the GPU time of each module's casters in each cascade, as
                        // "gpu: shadow c<cascade> <module>" (view 1 and up add "v<view>"). Off: no zones, no queries.
                        int splitZone = -1;
                        if (m_shadowSplit) {
                            char name[96];
                            if (i == 0) std::snprintf(name, sizeof name, "shadow c%u %s", c, m->name());
                            else std::snprintf(name, sizeof name, "shadow v%u c%u %s", i, c, m->name());
                            auto [it, added] = m_shadowSplitIds.try_emplace(name, 0u);
                            if (added) it->second = Profiler::get().intern(std::string("gpu: ") + name);
                            splitZone = m_renderer->beginGpuZone(it->second);
                        }
                        safeInvoke(m, "renderShadow", [&] { m->renderShadow(shadowCtx); });
                        if (splitZone >= 0) m_renderer->endGpuZone(splitZone);
                    }
                }
            }
            m_shadowMap->endRenderPass(cmd);
            m_renderer->endGpuZone(sunShadows);
            m_hairShadowLast = m_hairShadowNow;
            // The point map's pass runs every frame, even when no point light casts:
            // it clears the map and leaves it readable for the shaders.
            const int pointShadows = m_renderer->beginGpuZone(gpuZoneId("point shadows"));
            m_pointShadowMap->beginRenderPass(cmd);
            if (anyPointShadow) {
                shadowCtx.pass = { rhi::VulkanCommandList::toHandle(m_pointShadowMap->renderPass()) };
                for (int l = 0; l < Lighting::kMaxLights; ++l) {
                    if (pointSlots[static_cast<size_t>(l)] < 0) continue;
                    // G837 step 2: a spot draws only the faces its cone reaches (one for a lamp pointing down).
                    const uint32_t faces = m_lighting.lights[static_cast<size_t>(l)].shadowFaces();
                    for (uint32_t f = 0; f < ShadowMap::kPointFaces; ++f) {
                        if ((faces & (1u << f)) == 0) continue;
                        const uint32_t t = static_cast<uint32_t>(pointSlots[static_cast<size_t>(l)]) * ShadowMap::kPointFaces + f;
                        m_pointShadowMap->beginTile(cmd, t);
                        shadowCtx.lightViewProj = pointViewProjs[t];
                        shadowCtx.viewIndex = 0;
                        shadowCtx.cascade = 0;
                        shadowCtx.pointLight = static_cast<int>(l);
                        shadowCtx.tile = kMaxViews * ShadowMap::kCascades + t;
                        for (Module* m : m_initOrder) {
                            safeInvoke(m, "renderShadow", [&] { m->renderShadow(shadowCtx); });
                        }
                    }
                }
            }
            m_pointShadowMap->endRenderPass(cmd);
            m_renderer->endGpuZone(pointShadows);
        }

        if (manyOn && singleView && !m_clustersOff) {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("light clusters"));
            m_clusterLights->record(cmd, m_renderer->currentFrameIndex(), view, proj);
        }
        if (decalsOn && singleView) {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("decal cells"));
            m_decalCells->record(cmd, m_renderer->currentFrameIndex(), view, proj);
        }
        if (cloudPassOn) {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("volumetric clouds"));
            const glm::mat4 viewProj = proj * view;
            m_cloudPass->record(cmd, drawViews[0].lighting->descriptorSet(), glm::inverse(viewProj), m_cloudPrevViewProj);
            m_cloudPrevViewProj = viewProj;
        }
        if (fogVolumeOn) {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("volumetric fog"));
            m_volumetricFog->record(cmd, drawViews[0].lighting->descriptorSet(), rhi::VulkanGpuDevice::set(m_shadowMapGroup), glm::inverse(proj * view));
        }
        PrepassContext prepassCtx{ m_commandList.get(), view, proj, drawViews[0].camera.position, { sceneExtent.width, sceneExtent.height }, m_lightingBuffer->group(),
                                   m_renderer->currentFrameIndex(), m_sceneCovered };
        {
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("depth prepass"));
            for (Module* m : m_initOrder) {
                safeInvoke(m, "prepass", [&] { m->prepass(prepassCtx); });
            }
        }

        ReflectionRays frameRays; // the frame's ray scene, once (buildRayScene), for refraction and reflections
        // Contact shadows march the solid scene's depth, taken before the
        // see-through draws: clear water writes its depth too, and its
        // ragged edge on a wall cast dark speckles there (task 147).
        const bool contactNow = contactOn && drawScene;
        // Any pause of the scene pass (refraction copy, contact shadows, the per-module split probe) needs a pass that STOREs colour and
        // depth. A whole pass drops the depth (DONT_CARE) when nothing reads it later: on a tile GPU that data is gone at the pause and the
        // resume loads garbage (Adreno 730: the world drew black with contact shadows off, because behindOn can be true with refractOn false).
        m_renderer->beginRenderPass(refractOn || behindOn || contactNow || m_sceneSplitPasses);
        renderCtx.list = m_commandList.get();
        renderCtx.frameIndex = m_renderer->currentFrameIndex();
        for (uint32_t i = 0; drawScene && i < viewCount; ++i) {
            const DrawView& d = drawViews[i];
            renderCtx.view = d.view;
            renderCtx.proj = d.proj;
            renderCtx.cameraPos = d.camera.position;
            renderCtx.aspectRatio = d.aspect;
            renderCtx.lightingGroup = d.lighting->group();
            renderCtx.viewIndex = i;
            // The first view's part was cleared with the pass; later
            // ones may sit over it (picture-in-picture).
            if (!singleView) m_renderer->beginView(viewPixels(d.rect, sceneExtent), i > 0);
            // The main scene pass in GPU zones (the phone's ~70 ms was unlabelled): sky, opaque, translucent; KHY_SHADOW_SPLIT=1 adds
            // one per module ("gpu: scene <module>", "gpu: translucent <module>").
            const int opaqueZone = m_renderer->beginGpuZone(gpuZoneId("scene sky and opaque"));
            // G458: the sky after the solids. It is tested at the far plane (LESS_OR_EQUAL, no depth write), so drawn last its fragment shader
            // only runs where nothing solid is: on the tile GPU the sky cost the whole screen before, and the solids then covered most of it.
            const bool skyLast = g_skyAfterSolids && m_skyRenderer && !m_renderer->seeThrough();
            if (m_skyRenderer && !m_renderer->seeThrough() && !skyLast) // passthrough: the real sky
                m_skyRenderer->draw(*renderCtx.list, d.view, d.proj, renderCtx.lightingGroup);
            for (Module* m : m_initOrder) {
                const int splitZone = beginSceneSplit("scene ", m);
                safeInvoke(m, "render", [&] { m->render(renderCtx); });
                endSceneSplit(splitZone);
            }
            if (skyLast) m_skyRenderer->draw(*renderCtx.list, d.view, d.proj, renderCtx.lightingGroup);
            m_renderer->endGpuZone(opaqueZone);
            if (behindOn || contactNow) {
                // What's drawn so far, readable by the see-through surfaces drawn next.
                m_renderer->pauseScenePass();
                if (behindOn) {
                    const Renderer::GpuZone z(*m_renderer, gpuZoneId("refraction copy"));
                    m_behindPass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), d.proj);
                }
                if (contactNow) {
                    // One view only (contactOn): d is the frame's camera.
                    const Renderer::GpuZone z(*m_renderer, gpuZoneId("contact shadows"));
                    m_contactShadowPass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), d.view, d.proj,
                                                -contactSun.direction, m_contactShadowSettings);
                }
                if (refractOn && m_recordRays && hardwareRays) {
                    // Rays for refraction: the ray scene from the opaque draws, built now (outside the pass).
                    buildRayScene(*m_commandList, d.view, skyEnv, frameRays);
                    if (!m_refractionRays) m_refractionRays = std::make_unique<RefractionRays>(m_renderer->device());
                    renderCtx.refractionRays = rhi::VulkanCommandList::group(m_refractionRays->update(m_renderer->currentFrameIndex(), *m_rayScene, m_rayMaterials,
                                                                        frameRays.viewToWorld, frameRays.sunDirection, frameRays.sunColor,
                                                                        frameRays.ambient, frameRays.classic));
                }
                m_renderer->resumeScenePass(m_sceneSplitPasses); // the translucent zones pause it again
            }
            renderCtx.refraction = refractOn;
            const int translucentZone = m_renderer->beginGpuZone(gpuZoneId("scene translucent"));
            for (Module* m : m_initOrder) {
                const int splitZone = beginSceneSplit("translucent ", m);
                safeInvoke(m, "renderTranslucent", [&] { m->renderTranslucent(renderCtx); });
                endSceneSplit(splitZone);
            }
            m_renderer->endGpuZone(translucentZone);
            renderCtx.refraction = false;
            renderCtx.refractionRays = {};
        }
        // GI from this frame's scene, for the next frame's shading.
        if (giOn && drawScene) {
            m_renderer->endScenePass();
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("screen GI"));
            // AO-C: the noisy mode is only used while a temporal filter (TAA or FSR 2) averages it; otherwise the clean pass runs.
            // The fallback is the full clean pass (the KHY_GI=1 picture): only the noisy pass takes its few samples.
            ScreenGiSettings giNow = m_screenGiSettings;
            if (giNow.noisy) {
                const bool temporal = m_taaOn || m_renderer->fsr2Wanted();
                giNow.noisy = temporal;
                if (temporal) {
                    giNow.slices = m_screenGiNoisySlices;
                    giNow.steps = m_screenGiNoisySteps;
                }
                if (m_screenGiNoisyShown != (temporal ? 1 : 0)) {
                    m_screenGiNoisyShown = temporal ? 1 : 0;
                    if (temporal) log::get("Application")->info("Screen GI: noisy pass ({} slices, {} steps; TAA or FSR 2 averages it)", giNow.slices, giNow.steps);
                    else log::get("Application")->info("Screen GI: noisy asked, no TAA or FSR 2: clean pass ({} slices, {} steps)", giNow.slices, giNow.steps);
                }
            }
            m_screenGi->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, giNow);
        } else if (m_screenGi) {
            m_screenGi->invalidate();
        }
        if (reflOn && drawScene) {
            m_renderer->endScenePass();
            // KHY ray tracing: this frame's stand-ins from every module that has them (built already when refraction traced).
            const bool traced = (m_reflections == Reflections::Khy || m_reflections == Reflections::Classic) && hardwareRays;
            if (traced && !frameRays.built) buildRayScene(*m_commandList, view, skyEnv, frameRays);
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("reflections"));
            m_reflectionPass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, m_reflectionSettings,
                                     traced ? &frameRays : nullptr);
        } else if (m_reflectionPass) {
            m_reflectionPass->invalidate();
        }
        if (shadowRaysOn && drawScene) {
            m_renderer->endScenePass();
            if (!frameRays.built) buildRayScene(*m_commandList, view, skyEnv, frameRays);
            ReflectionRays shadowRays = frameRays;
            shadowRays.classic = m_shadowRays == ShadowRays::Classic; // every pixel, or only past the shadow map
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("shadow rays"));
            // The torch's rays (Light::rayShadows, task 133c): towards the first ray-shadowed point light.
            glm::vec4 point(0.0f);
            float pointNear = 0.3f;
            if (const int rl = m_lighting.rayShadowLight(); rl >= 0) {
                const Light& l = m_lighting.lights[static_cast<size_t>(rl)];
                point = glm::vec4(l.position, l.range > 0.0f ? l.range : l.shadowRange);
                pointNear = std::max(0.0f, l.rayShadowNear);
            }
            m_shadowRayPass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, shadowRays, m_shadowRaySettings,
                                    point, pointNear);
        } else if (m_shadowRayPass) {
            m_shadowRayPass->invalidate();
        }
        if (pathTraceOn && hardwareRays && drawScene) {
            // Last, so it replaces the finished scene light (the reflections and shadow rays above feed the next frame).
            m_renderer->endScenePass();
            if (!frameRays.built || !frameRays.classic) buildRayScene(*m_commandList, view, skyEnv, frameRays);
            if (!m_pathTracePass) m_pathTracePass = std::make_unique<PathTracePass>(m_renderer->device());
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("path trace"));
            m_pathTracePass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, frameRays);
        }
        if (!contactNow && m_contactShadowPass) m_contactShadowPass->invalidate(); // marched above, before the see-through draws
        // The overlay covers the whole window with the first camera.
        renderCtx.view = view;
        renderCtx.proj = proj;
        renderCtx.cameraPos = drawViews[0].camera.position;
        renderCtx.aspectRatio = m_renderer->aspectRatio();
        renderCtx.lightingGroup = m_lightingBuffer->group();
        renderCtx.viewIndex = 0;
        {
            // The tone map / upscale to the screen and what is drawn over it.
            const Renderer::GpuZone z(*m_renderer, gpuZoneId("post and overlay"));
            m_renderer->beginOverlayPass();
            for (const bool last : { false, true }) // the game's UI (overlayLast) over the 2D layer and every other overlay
                for (Module* m : m_initOrder)
                    if (m->overlayLast() == last) safeInvoke(m, "renderOverlay", [&] { m->renderOverlay(renderCtx); });
            const Renderer::GpuZone ui(*m_renderer, gpuZoneId("developer UI"));
            KHY_ENGINE_SECTION("developer UI");
            rhi::VulkanCommandList uiList(cmd);
            m_debugUi->render(uiList);
            if (m_startCover) { // the load screen's logo over everything, for the game's first frames, then its fade
                if (g_coverFading) {
                    const float p = std::chrono::duration<float>(std::chrono::steady_clock::now() - g_coverFadeFrom).count() / g_coverFadeFor;
                    // first half: the logo to black; second half: the black veil lifts off the game
                    if (p < 0.5f) m_startCover->setFadeOut(p * 2.0f);
                    else m_startCover->setReveal(std::clamp(1.0f - (p - 0.5f) * 2.0f, 0.0f, 1.0f));
                }
                m_startCover->update(std::min(dt, 1.0f / 30.0f)); // its moving part runs on, a slow frame a small step
                m_startCover->render(uiList);
            }
        }

        benchBeforeEnd = BenchClock::now();
        {
            static const uint32_t zone = Profiler::get().intern("engine: end frame (submit and present)");
            const EngineSection timed(zone, "end frame", nullptr); // the report times it itself (benchAfterEnd)
            m_renderer->endFrame();
        }
        benchAfterEnd = BenchClock::now();
        if (m_startCover) {
            // each covered frame: when it began (the updates before it: scripts' first tick) and how long drawing took
            const auto ms = [](auto a, auto b) { return int(std::chrono::duration<double, std::milli>(b - a).count()); };
            log::get("Application")->info("start cover: a frame began {} ms after the load screen and took {} ms to draw",
                                          ms(g_startCoverSince, benchBeforeBegin), ms(benchBeforeBegin, benchAfterEnd));
        }
        if (m_startCover) {
            const auto now = std::chrono::steady_clock::now();
            const auto msFrom = [&](auto a) { return int(std::chrono::duration<double, std::milli>(now - a).count()); };
            if (m_startCoverFrames > 0 && --m_startCoverFrames == 0) {
                // how long the logo stood over the game's first frames (its first update + those frames)
                log::get("Application")->info("start cover: the logo stayed over the game's first frame(s) for {} ms after the load screen{}",
                                              msFrom(g_startCoverSince), g_coverFadeFor > 0.0f ? ", now it fades" : "");
                g_coverFading = g_coverFadeFor > 0.0f;
                g_coverFadeFrom = now;
            }
            if (m_startCoverFrames <= 0 && (!g_coverFading || std::chrono::duration<float>(now - g_coverFadeFrom).count() >= g_coverFadeFor)) {
                if (g_coverFading) log::get("Application")->info("start cover: the logo faded into the game in {} ms", msFrom(g_coverFadeFrom));
                retire(std::move(m_startCover)); // its pictures may still be in a frame in flight: freed after it, with no wait for the GPU
                g_coverFading = false;
            }
        }
    }
    return { benchBeforeBegin, benchAfterBegin, benchBeforeEnd, benchAfterEnd, m_renderer->lastGpuFrameTimeMs() };
}

void Application::writeShadowMapDescriptor() {
    const auto tex = [](VkImageView view, VkSampler sampler) {
        return rhi::TextureRef{ rhi::VulkanCommandList::toHandle(view), rhi::VulkanCommandList::toHandle(sampler) };
    };
    const rhi::BindingWrite writes[2] = { { .binding = 0, .texture = tex(m_shadowMap->imageView(), m_shadowMap->sampler()) },
                                          { .binding = 1, .texture = tex(m_pointShadowMap->imageView(), m_pointShadowMap->sampler()) } };
    m_gpu->writeBindGroup(m_shadowMapGroup, *m_shadowMapLayout, writes);
}

namespace {

// The intro and the load screen show the logo as drawn: no bloom glowing round it, whatever the game's settings say
// (docs/BRANDING.md: never altered).
struct NoBloom {
    Renderer& renderer;
    const bool was;
    explicit NoBloom(Renderer& r) : renderer(r), was(r.bloom()) { renderer.setBloom(false); }
    ~NoBloom() { renderer.setBloom(was); }
    NoBloom(const NoBloom&) = delete;
    NoBloom& operator=(const NoBloom&) = delete;
};

} // namespace

void Application::playIntro() {
    if (dev::flag("KHY_SKIP_INTRO")) return;
    // The editor is a tool: it opens straight away (4.5 s of logo on every start, and again for each project opened
    // from the launcher, read as a slow or stuck start; the load screen still shows the logo while modules load).
    if (const char* ed = dev::env("KHY_EDITOR"); !m_introOn || (ed && *ed == '1')) return;
    std::unique_ptr<LogoIntro> intro;
    try {
        intro = std::make_unique<LogoIntro>(*this);
        markStart("logo made");
    } catch (const std::exception& e) {
        // A missing shader or a driver quirk must never stop the game itself.
        log::get("Intro")->error("intro skipped: {}", e.what());
        return;
    }
    // KHY_INTRO_AT=<seconds>: freeze the intro at that moment (screenshots).
    float freezeAt = -1.0f;
    if (const char* at = dev::env("KHY_INTRO_AT"); at && *at) freezeAt = static_cast<float>(khy::toDouble(at));

    // The intro's colours are final display colours: shown as they are.
    m_renderer->setPostParams(makePostParams(ToneMapper::None, 1.0f, ColorGrade{}));
    // How much of the moving part plays before the load starts: the rest moves on behind the load (drawLoadFrame), so
    // its time is no longer added to the start (CB PC n92: the 2.4 s pre-roll was the start's largest gap).
    // KHY_INTRO_PREROLL=<seconds> (0 to 2.4); the default 0.2 s gets the first frames up smoothly.
    float preroll = 0.2f;
    if (const char* v = dev::env("KHY_INTRO_PREROLL"); v && *v)
        preroll = std::clamp(static_cast<float>(khy::toDouble(v)), 0.0f, LogoIntro::kAnimated);
    auto last = std::chrono::high_resolution_clock::now();
    bool playing = true, skipped = false;
    try {
    while (playing) {
        if (!m_window.pollEvents([&](const SDL_Event& e) {
                m_intro.note(e);
                if (PressTracker::beginsPress(e)) skipped = true;
            }))
            break; // closed during the intro: run() sees the same close and ends
        auto now = std::chrono::high_resolution_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (skipped) intro->skip();
        if (freezeAt >= 0.0f) intro->setTime(std::min(freezeAt, LogoIntro::kDuration));
        // Up to the still part only: the game loads behind the rest (holdIntro).
        else playing = intro->update(dt) && intro->time() < preroll;
        // Drawn even on the last pass, so the finished logo stays on
        // screen while the modules below load.
        bool shown = false; // not in a minimised window
        const NoBloom plain(*m_renderer);
        if (m_renderer->beginFrame()) {
            m_renderer->beginRenderPass();
            m_renderer->beginOverlayPass(); // the logo at the screen's size, never the render scale's (LogoIntro)
            m_commandList->reset(m_renderer->currentCommandBuffer());
            intro->render(*m_commandList);
            m_renderer->endFrame();
            noteFirstPicture();
            shown = true;
        }
        if (const float limit = loopLimit(m_frameRateLimit, !shown); limit > 0.0f)
            std::this_thread::sleep_until(now + std::chrono::duration<double>(1.0 / static_cast<double>(limit)));
    }
    } catch (const std::exception& e) {
        // The window cannot show pictures (a session without a desktop, a lost device): say so, let the logo go
        // quietly and leave through the normal error exit. The logo's destructor must not throw on the way out.
        log::get("Intro")->error("the window cannot show pictures, stopping: {}", e.what());
        try {
            waitDeviceIdle(device().device());
        } catch (...) {
            log::get("Intro")->warn("the graphics device did not come to rest either");
        }
        throw;
    }
    waitDeviceIdle(device().device());
    // Its still part goes on as the load screen while the modules load (drawLoadFrame moves its clock on; holdIntro
    // shows what is left after). It used to play all 4.5 s first and load after, the two times added up.
    m_introHold = !skipped && freezeAt < 0.0f && intro->time() < LogoIntro::kDuration;
    if (!m_introHold) intro->skip();
    m_loadIntro = std::move(intro); // its last frame stays up as the load screen (startLoadScreen)
}

// After the load: the rest of the intro's moving part, if the load was quicker than it (a key skips it).
void Application::holdIntro() {
    if (!m_introHold) return;
    m_introHold = false;
    if (!m_loadIntro) return;
    bool skipped = false;
    // A load quicker than the logo's moving part: the logo fades out over a short time (game.json "intro": {"fadeOut"},
    // the editor's Game settings > Start), moving on meanwhile, instead of playing its 2.4 s to the end (CB PC 2026-12-07:
    // the load took 0.6-1.0 s, the logo ran on 1.2-1.6 s after it). KHY_INTRO_FINISH=0: cut at once; =1: played to the
    // end of its moving part, as before (for before/after numbers).
    const char* finish = dev::env("KHY_INTRO_FINISH");
    if (finish && *finish == '0') return;
    const bool playToEnd = finish && *finish == '1';
    const float leftAt = m_loadIntro->time();
    float fadeFor = kIntroFadeOut;
    if (const GameManifest manifest = currentProjectManifest({}); manifest.introFadeOut >= 0.0f) fadeFor = manifest.introFadeOut;
    if (!playToEnd && fadeFor <= 0.0f) return;
    if (!playToEnd) { // (also after a long load, the logo long finished: it fades into the game instead of a cut)
        // With the start cover on, the logo stays up over the game's first frames and fades once they are drawn
        // (renderFrame), so no black screen stands between the logo and the game while those frames are slow.
        int cover = kIntroCoverFrames;
        if (const GameManifest manifest = currentProjectManifest({}); manifest.introCoverFrames >= 0) cover = manifest.introCoverFrames;
        if (cover > 0) {
            g_coverFadeFor = fadeFor;
            log::get("Intro")->info("the logo stays up over the game's first {} frame(s), then fades in {:.0f} ms (game.json intro.fadeOut and "
                                    "intro.coverFrames; KHY_INTRO_FINISH=0 cuts it, =1 plays it to the end)", cover, fadeFor * 1000.0f);
            return;
        }
    }
    if (leftAt >= LogoIntro::kAnimated) return;
    const auto holdFrom = std::chrono::steady_clock::now();
    bool black = false; // the fade's last frame is drawn fully black: the game's first frame can take a moment, and a
                        // half-faded logo stood still on screen until then (cloud film 2026-12-07)
    for (;;) {
        const float held = std::chrono::duration<float>(std::chrono::steady_clock::now() - holdFrom).count();
        if (skipped || black || (playToEnd && m_loadIntro->time() >= LogoIntro::kAnimated)) break;
        bool open = m_window.pollEvents([&](const SDL_Event& e) {
            m_intro.note(e);
            if (PressTracker::beginsPress(e)) skipped = true;
        });
        if (!open) break;
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - m_loadLastDraw).count();
        if (dt < 1.0f / 60.0f) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        m_loadLastDraw = now;
        m_loadIntro->update(dt);
        m_loadIntro->setLoadBar(-1.0f, m_loadClock); // loaded: no bar over the logo
        const float faded = playToEnd ? 0.0f : std::min(1.0f, held / fadeFor);
        black = faded >= 1.0f;
        m_loadIntro->setFadeOut(faded);
        const NoBloom plain(*m_renderer);
        if (m_renderer->beginFrame()) {
            m_renderer->beginRenderPass();
            m_renderer->beginOverlayPass();
            m_commandList->reset(m_renderer->currentCommandBuffer());
            m_loadIntro->render(*m_commandList);
            m_renderer->endFrame();
        }
    }
    log::get("Intro")->info("the logo {} {:.0f} ms after the load (it was at {:.2f} s of its {:.1f} s moving part; game.json intro.fadeOut, "
                            "KHY_INTRO_FINISH=0 cuts it, =1 plays it to the end)",
                            playToEnd ? "played on" : "faded out", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - holdFrom).count(),
                            leftAt, LogoIntro::kAnimated);
}

// The load screen (task 217): the finished logo and a bar, redrawn between
// the modules' init() and from reportLoading(), so a long start never
// looks like a frozen window (Kees cancelled starts that only needed time).
void Application::startLoadScreen() {
    const char* env = dev::env("KHY_LOAD_SCREEN");
    const bool off = (env && std::string(env) == "0") || m_bench || m_glFrame;
    if (off) {
        if (m_loadIntro) {
            waitDeviceIdle(device().device());
            m_loadIntro.reset();
        }
        return;
    }
    if (!m_loadIntro) {
        try {
            m_loadIntro = std::make_unique<LogoIntro>(*this);
            m_loadIntro->skip(); // straight to the finished logo
        } catch (const std::exception& e) {
            log::get("Loading")->warn("no load screen: {}", e.what());
            return;
        }
        m_renderer->setPostParams(makePostParams(ToneMapper::None, 1.0f, ColorGrade{}));
    }
    m_loadIntro->update(0.0f);
    std::vector<std::string> names;
    names.reserve(m_initOrder.size());
    for (Module* m : m_initOrder) names.emplace_back(m->name());
    // How long each module took last time: the bar moves at an even pace.
    std::string title = m_window.title().empty() ? "game" : m_window.title();
    for (char& c : title)
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    if (const std::string dir = platform::userCacheDir(); !dir.empty())
        m_loadTimesPath = (std::filesystem::path(dir) / "khymera-engine" / "load-times" / (title + ".txt")).string();
    std::map<std::string, double> last;
    if (!m_loadTimesPath.empty())
        if (std::ifstream f(m_loadTimesPath); f) last = LoadProgress::load(std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()));
    m_loadProgress.begin(names, last);
    // The tips: the first module that brings some (the game's game.json, through ScriptModule), else the engine's.
    m_loadTips = LoadingTips{};
    m_loadTips.profile = m_uiProfile; // G417: a phone shows no keyboard tips
    for (Module* m : m_initOrder)
        if (m->loadingTips(m_loadTips)) break;
    m_loadClock = 0.0f;
    m_loadLastDraw = std::chrono::steady_clock::now();
    drawLoadFrame(true);
}

void Application::drawLoadFrame(bool force) {
    if (!m_loadIntro) return;
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - m_loadLastDraw).count();
    if (!force && dt < 1.0f / 60.0f) return;
    m_loadLastDraw = now;
    m_loadClock += std::min(dt, 0.1f);
    if (m_introHold) m_loadIntro->update(dt); // the intro runs on behind the load, at the real clock
    // The window answers (moving it, closing it: a close is kept and ends the game once loaded).
    m_window.pollEvents([this](const SDL_Event& e) { m_intro.note(e); });
    const float shown = m_loadProgress.shown(dt);
    m_loadIntro->setLoadBar(shown, m_loadClock);
    m_loadIntro->setLoadText(LoadingTips::stepWords(m_loadProgress.label(), m_loadProgress.saidWords()), LoadingTips::percent(shown),
                             m_loadTips);
    const NoBloom plain(*m_renderer);
    if (m_renderer->beginFrame()) {
        m_renderer->beginRenderPass();
        m_renderer->beginOverlayPass(); // the logo at the screen's size, never the render scale's (LogoIntro)
        m_commandList->reset(m_renderer->currentCommandBuffer());
        m_loadIntro->render(*m_commandList);
        m_renderer->endFrame();
        noteFirstPicture();
    }
}

void Application::endLoadScreen() {
    if (!m_loadIntro) return;
    // G324: KHY_LOAD_SCREEN_HOLD=<seconds> keeps the load screen up that long before the game starts (the last step's
    // words, its percent and the tips turning), so a proof picture can be taken of it from outside: on a fast PC it
    // is gone in well under a second. Up to 120 s; the window still answers.
    if (const char* hold = dev::env("KHY_LOAD_SCREEN_HOLD"); hold && *hold) {
        const double seconds = std::clamp(khy::toDouble(hold), 0.0, 120.0);
        log::get("Loading")->info("load screen: held {:.1f} s (KHY_LOAD_SCREEN_HOLD)", seconds);
        const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        while (std::chrono::steady_clock::now() < until) {
            drawLoadFrame(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }
    m_loadProgress.step(m_loadProgress.steps() ? m_loadProgress.steps() - 1 : 0);
    m_loadProgress.sub(1.0f);
    drawLoadFrame(true);
    holdIntro();
    if (!m_loadTimesPath.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(m_loadTimesPath).parent_path(), ec);
        if (std::ofstream f(m_loadTimesPath); f) f << LoadProgress::save(m_loadProgress.measured());
    }
    waitDeviceIdle(device().device());
    // Its last picture stays over the game's first frames (renderFrame); the load screen itself is over.
    int cover = kIntroCoverFrames;
    if (const GameManifest manifest = currentProjectManifest({}); manifest.introCoverFrames >= 0) cover = manifest.introCoverFrames;
    if (cover > 0) {
        m_loadIntro->setLoadBar(-1.0f, m_loadClock);
        m_startCover = std::move(m_loadIntro);
        m_startCoverFrames = cover;
        g_startCoverSince = std::chrono::steady_clock::now();
    }
    m_loadIntro.reset();
}

void Application::showLoadScreen(const std::string& what) {
    if (m_loadIntro) return;
    const char* env = dev::env("KHY_LOAD_SCREEN");
    if ((env && std::string(env) == "0") || m_bench || m_glFrame || !m_renderer) return;
    try {
        m_loadIntro = std::make_unique<LogoIntro>(*this);
        m_loadIntro->skip();
    } catch (const std::exception& e) {
        log::get("Loading")->warn("no load screen: {}", e.what());
        return;
    }
    m_loadMidGame = true;
    // The logo's colours are final (the next game frame puts the game's tone map back).
    m_renderer->setPostParams(makePostParams(ToneMapper::None, 1.0f, ColorGrade{}));
    m_loadIntro->update(0.0f);
    m_loadProgress.begin({ what }, {});
    m_loadTips = LoadingTips{};
    m_loadTips.profile = m_uiProfile; // G417: a phone shows no keyboard tips
    for (const auto& m : m_modules)
        if (m->loadingTips(m_loadTips)) break;
    m_loadClock = 0.0f;
    m_loadProgress.step(0);
    m_loadProgress.sub(0.0f, what);
    m_loadLastDraw = std::chrono::steady_clock::now();
    drawLoadFrame(true);
}

void Application::hideLoadScreen() {
    if (!m_loadIntro || !m_loadMidGame) return;
    m_loadProgress.sub(1.0f);
    drawLoadFrame(true);
    // The intro's buffers may still be read by the frames in flight: free them after those.
    m_renderer->retire(std::move(m_loadIntro));
    m_loadMidGame = false;
}

void Application::setScreenGi(bool on) {
    m_screenGiOn = on || m_screenGiEnv;
    // The scene's depth is kept only while something reads it.
    updateSceneDepthReadable();
    if (!m_screenGiOn && m_screenGi) m_screenGi->invalidate();
}

void Application::forgetRayDraws(DynamicMeshRenderer* mesh) {
    m_rayDraws.erase(std::remove_if(m_rayDraws.begin(), m_rayDraws.end(), [mesh](const RayDraw& d) { return d.mesh == mesh; }), m_rayDraws.end());
    auto drop = [&](std::unordered_map<const DynamicMeshRenderer*, MeshRay>& map) {
        if (auto it = map.find(mesh); it != map.end()) {
            if (m_rayScene) m_rayScene->remove(it->second.geometry);
            map.erase(it);
        }
    };
    for (auto& slot : m_meshTriangles) drop(slot);
}

void Application::addMeshesToRayScene(bool classic, rhi::CommandList& list, uint32_t frame) {
    VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    RayScene& scene = *m_rayScene;
    for (const RayDraw& d : m_rayDraws) {
        const DynamicMeshRenderer::RayView v = d.mesh->rayView(frame);
        if (v.indexCount < 3) continue;
        // KHY takes small meshes as they are (a floor, a prop, a tentacle: a box round
        // those would cover the floor it stands on) and stands a box in for big ones.
        if (!classic && v.indexCount / 3 > kKhyMeshTriangles) {
            // A box round the vertices in their average colour: one unit box, scaled (nothing to rebuild when they change).
            if (!m_meshBox) m_meshBox = scene.addBox(glm::vec3(1.0f));
            RayMaterial m;
            m.color = glm::vec4(v.color, 1.0f);
            m_rayMaterials.push_back(m);
            const glm::mat4 box = glm::translate(glm::mat4(1.0f), (v.hi + v.lo) * 0.5f) * glm::scale(glm::mat4(1.0f), glm::max((v.hi - v.lo) * 0.5f, glm::vec3(0.01f)));
            scene.add(*m_meshBox, d.model * box, static_cast<uint32_t>(m_rayMaterials.size() - 1));
            continue;
        }
        // Their triangles: this frame slot's buffers, all of them (the empty triangles past the mesh's end
        // included), refitted when the vertices or their number change, rebuilt only when a buffer is remade:
        // a rebuild waits for the GPU, a refit is recorded into the frame.
        if (!v.vertices) continue;
        MeshRay& r = m_meshTriangles[frame % 2][d.mesh];
        if (r.vertices != v.vertexBuffer || r.indices != v.indexBuffer) {
            if (r.vertices) scene.remove(r.geometry);
            if (scene.software() && v.cpuVertices && v.cpuIndices) {
                // The same buffers' contents on the CPU (the unused rest zero): software rays build from them, nothing waits.
                std::vector<glm::vec3> positions(v.vertexCapacity, glm::vec3(0.0f));
                for (size_t i = 0; i < v.cpuVertices->size() && i < positions.size(); ++i) positions[i] = (*v.cpuVertices)[i].position;
                std::vector<uint32_t> indices(v.indexCapacity, 0u);
                std::copy_n(v.cpuIndices->begin(), std::min(v.cpuIndices->size(), indices.size()), indices.begin());
                r.geometry = scene.addDynamic(v.vertices, sizeof(Vertex), v.vertexCapacity, v.indices, v.indexCapacity, &positions, &indices);
            } else {
                r.geometry = scene.addDynamic(v.vertices, sizeof(Vertex), v.vertexCapacity, v.indices, v.indexCapacity);
            }
            scene.setBounds(r.geometry, v.lo, v.hi);
            r.vertices = v.vertexBuffer;
            r.indices = v.indexBuffer;
            r.version = v.version;
        } else if (r.version != v.version) {
            scene.refit(cmd, r.geometry, v.vertices);
            scene.setBounds(r.geometry, v.lo, v.hi);
            r.version = v.version;
        }
        RayMaterial m;
        m.color = glm::vec4(1.0f); // the vertex colours carry it
        m.vertices = v.vertices;
        m.indices = v.indices;
        m.stride = sizeof(Vertex);
        m.normalOffset = offsetof(Vertex, normal);
        m.colorOffset = offsetof(Vertex, color);
        m_rayMaterials.push_back(m);
        scene.add(r.geometry, d.model, static_cast<uint32_t>(m_rayMaterials.size() - 1));
    }
    m_rayDraws.clear();
}

void Application::buildRayScene(rhi::CommandList& list, const glm::mat4& view, const SkyEnvironment* sky, ReflectionRays& rays) {
    VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    KHY_ENGINE_SECTION("ray scene build"); // also the capture's zone
    const Renderer::GpuZone gpu(*m_renderer, gpuZoneId("ray scene build"));
    if (!m_rayScene) m_rayScene = std::make_unique<RayScene>(m_renderer->device(), m_raysSoftware ? RayScene::Mode::Software : RayScene::Mode::Hardware);
    m_rayScene->clear();
    m_rayMaterials.clear();
    // Full meshes when either ray user is classic; stand-ins otherwise.
    // A ray-shadowed point light (Light::rayShadows) needs the real shapes too: its shadows are close up.
    const bool pointRays = m_shadowRays != ShadowRays::Off && !m_raysSoftware && m_lighting.rayShadowLight() >= 0; // ray query only
    // The path-traced reference view (task 68b) traces the real shapes too.
    const bool reference = pathtrace::on() && !m_raysSoftware;
    RaySceneContext context{ m_reflections == Reflections::Classic || m_shadowRays == ShadowRays::Classic || pointRays || reference, &list,
                             m_renderer->currentFrameIndex() };
    {
        KHY_PROFILE_SCOPE("ray scene: contributors");
        for (IRayContributor* c : findCapability<IRayContributor>()) c->addToRayScene(*m_rayScene, m_rayMaterials, context);
    }
    {
        KHY_PROFILE_SCOPE("ray scene: meshes");
        addMeshesToRayScene(context.classic, list, context.frame);
    }
    rays.viewToWorld = glm::inverse(view);
    const Light& sun = m_lighting.lights[0];
    if (sun.enabled && sun.isDirectional) {
        rays.sunDirection = -sun.direction;
        rays.sunColor = sun.color * sun.intensity;
    }
    // Software rays (ENG-F86): this frame's instances sorted by where they stand seen from the sun, round the camera.
    m_rayScene->setSunGrid(rays.sunDirection, glm::vec3(rays.viewToWorld[3]), m_shadowRaySettings.maxDistance);
    // Timed apart (task 126): the bottom levels built or refitted this frame, the top level's still part (built only
    // when it changed, khy/TopLevelSplit.h) and its moving part (every frame). The log names each new peak of instances.
    {
        KHY_PROFILE_SCOPE("ray scene: split");
        m_rayScene->split(m_rayMaterials);
    }
    {
        KHY_PROFILE_SCOPE("ray scene: bottom levels");
        const Renderer::GpuZone z(*m_renderer, gpuZoneId("ray bottom levels"));
        m_rayScene->buildBottomLevels(cmd);
    }
    {
        KHY_PROFILE_SCOPE("ray scene: top level, still part");
        const Renderer::GpuZone z(*m_renderer, gpuZoneId("ray top level still"));
        m_rayScene->buildStill(cmd, context.frame);
    }
    {
        KHY_PROFILE_SCOPE("ray scene: top level");
        const Renderer::GpuZone z(*m_renderer, gpuZoneId("ray top level"));
        m_rayScene->build(cmd, context.frame);
    }
    const RayScene::SplitCounts split = m_rayScene->splitCounts();
    Profiler& profiler = Profiler::get();
    static const uint32_t stillId = profiler.intern("rays: top level still"), movingId = profiler.intern("rays: top level moving"),
                          rebuiltId = profiler.intern("rays: still part built"), refitId = profiler.intern("rays: still part refitted");
    profiler.counter(stillId, split.still);
    profiler.counter(movingId, split.moving);
    profiler.counter(rebuiltId, split.stillBuilt ? 1 : 0);
    profiler.counter(refitId, split.stillRefitted ? 1 : 0);
    static size_t loggedInstances = 0; // the count last logged: each doubling is named once
    if (const size_t n = size_t(split.still) + m_rayScene->instanceCount(); n > 0 && (loggedInstances == 0 || n >= 2 * loggedInstances)) {
        log::get("Renderer")->info("ray scene: {} instances in the top level ({} still, {} moving)", n, split.still, m_rayScene->instanceCount());
        loggedInstances = n;
    }
    rays.scene = m_rayScene.get();
    rays.materials = &m_rayMaterials;
    rays.ambient = sky ? sky->ambientAverage : m_lighting.ambientColor;
    rays.classic = context.classic;
    rays.budget = context.classic ? ~0u : m_reflectionSettings.rayBudget; // classic: every smooth pixel
    rays.built = true;
}

const rhi::BindGroupLayout& Application::refractionRayLayout() {
    if (!m_refractionRays) m_refractionRays = std::make_unique<RefractionRays>(m_renderer->device());
    if (!m_refractionRayLayout) m_refractionRayLayout = rhi::VulkanBindGroupLayout::borrowed(m_refractionRays->setLayout());
    return *m_refractionRayLayout;
}

// The setters below are asked for by settings, games and scripts on every tier: without a Vulkan renderer (the OpenGL tier,
// m_renderer is null) they keep what was asked and do nothing.
int Application::beginShadowSplit(const ShadowRenderContext& ctx, const char* type) {
    if (!m_shadowSplit || !m_renderer || ctx.pointLight >= 0) return -1;
    char name[96];
    if (ctx.viewIndex == 0) std::snprintf(name, sizeof name, "shadow c%u %s", ctx.cascade, type);
    else std::snprintf(name, sizeof name, "shadow v%u c%u %s", ctx.viewIndex, ctx.cascade, type);
    auto [it, added] = m_shadowSplitIds.try_emplace(name, 0u);
    if (added) it->second = Profiler::get().intern(std::string("gpu: ") + name);
    return m_renderer->beginGpuZone(it->second);
}

int Application::beginSceneSplit(const char* prefix, const Module* m) {
    if (!m_shadowSplit || !m_renderer) return -1;
    return beginSceneSplitNamed(std::string(prefix) + m->name());
}

int Application::beginSceneSplitNamed(const std::string& name) {
    if (!m_shadowSplit || !m_renderer) return -1;
    auto [it, added] = m_shadowSplitIds.try_emplace(name, 0u);
    if (added) it->second = Profiler::get().intern("gpu: " + name);
    // KHY_SCENE_SPLIT_PASSES=1 (tile GPUs: a timestamp inside a render pass reads ~0, the work is done when the pass ends): the pass is
    // closed before the zone starts and again before it ends, so the zone holds the module's draws and the tile flush they cost.
    // Every split adds a colour and depth load and store, so only the ranking between modules means anything.
    if (m_sceneSplitPasses) m_renderer->pauseScenePass();
    const int zone = m_renderer->beginGpuZone(it->second);
    if (m_sceneSplitPasses) m_renderer->resumeScenePass(true);
    return zone;
}

void Application::endSceneSplit(int zone) {
    if (zone < 0 || !m_renderer) return;
    if (m_sceneSplitPasses) m_renderer->pauseScenePass();
    m_renderer->endGpuZone(zone);
    if (m_sceneSplitPasses) m_renderer->resumeScenePass(true);
}

void Application::endShadowSplit(int zone) {
    if (zone >= 0 && m_renderer) m_renderer->endGpuZone(zone);
}

void Application::setCmaa(bool on) {
    if (m_renderer) m_renderer->setCmaa(m_cmaaEnv ? *m_cmaaEnv : on);
}

void Application::setFxaa(bool on) {
    if (m_renderer) m_renderer->setFxaa(m_fxaaEnv ? *m_fxaaEnv : on);
}

void Application::setSmaa(bool on) {
    if (m_renderer) m_renderer->setSmaa(m_smaaEnv ? *m_smaaEnv : on);
}

void Application::setShadowRays(ShadowRays mode, bool software) {
    m_shadowRays = m_shadowRaysEnv ? *m_shadowRaysEnv : mode;
    if (!m_renderer) return;
    const VulkanDevice& device = m_renderer->device();
    const bool wanted = device.softwareRays() || ((m_shadowRaysSoftwareEnv ? *m_shadowRaysSoftwareEnv : software) && device.bufferAddresses());
    if (wanted != m_raysSoftware) {
        m_raysSoftware = wanted;
        resetRayScene();
    }
    updateSceneDepthReadable();
    if (m_shadowRays == ShadowRays::Off && m_shadowRayPass) m_shadowRayPass->invalidate();
}

void Application::resetRayScene() {
    // Ray query and software build different scenes: the next frame that traces makes the other kind.
    if (!m_rayScene && !m_shadowRayPass) return;
    // Frames in flight may still trace the old scene: it goes to the device's deferred list, a few frames on, instead of after a stop
    // of the GPU (task 123). Its destructor then has nothing to wait for.
    auto pass = std::make_shared<BackendPtr<ShadowRayPass>>(std::move(m_shadowRayPass));
    auto scene = std::make_shared<BackendPtr<RayScene>>(std::move(m_rayScene));
    m_renderer->device().deferDestroy([pass, scene] {
        if (*pass) (*pass)->gpuIsDone();
        if (*scene) (*scene)->gpuIsDone();
        pass->reset();
        scene->reset();
    });
    m_meshBox.reset();
    for (auto& slot : m_meshTriangles) slot.clear();
}

float Application::shadowRayMs() const { return m_shadowRayPass ? m_shadowRayPass->lastMs() : 0.0f; }

void Application::setShadowLodBias(int levels) {
    m_shadowLodBias = std::clamp(m_shadowLodBiasEnv ? *m_shadowLodBiasEnv : levels, 0, 2);
}

void Application::setShadowCacheFrames(int frames) {
    m_shadowCacheFrames = std::clamp(m_shadowCacheEnv ? *m_shadowCacheEnv : frames, 1, 8);
    if (m_shadowCacheFrames == 1) m_farCascade.valid = false;
}

void Application::setContactShadows(bool on) {
    m_contactShadowsOn = m_contactShadowsEnv ? *m_contactShadowsEnv : on;
    updateSceneDepthReadable();
    if (!m_contactShadowsOn && m_contactShadowPass) m_contactShadowPass->invalidate();
}

void Application::setLightProbes(LightProbeGrid grid) {
    joinLiveLightProbes();
    if (!m_renderer) {
        m_lightProbeGrid = std::move(grid);
        return;
    }
    if (m_lightProbeTextures) m_renderer->retire(std::move(m_lightProbeTextures)); // frames in flight may still read them
    m_lightProbeGrid = std::move(grid);
    m_lightProbeGrid.setUseVisibility(m_probeVisibility);
    if (!m_lightProbeGrid.empty()) m_lightProbeTextures = std::make_unique<LightProbeTextures>(m_renderer->device(), m_lightProbeGrid);
}

void Application::setUpscaler(const std::string& name, float sharpness) {
    const std::string& use = m_upscalerEnv.empty() ? name : m_upscalerEnv;
    const Renderer::Upscaler u = use == "bilinear" ? Renderer::Upscaler::Bilinear
                                 : use == "fsr1"   ? Renderer::Upscaler::Fsr1
                                 : use == "fsr2"   ? Renderer::Upscaler::Fsr2
                                 : use == "fsr3"   ? Renderer::Upscaler::Fsr3
                                                   : Renderer::Upscaler::Auto;
    if (!m_renderer) return;
    m_renderer->setUpscaler(u, std::clamp(sharpness, 0.0f, 2.0f));
    updateSceneDepthReadable(); // FSR 2 reads the depth
}

void Application::setFrameGeneration(bool on) {
    if (m_renderer) m_renderer->setFrameGeneration(m_frameGenEnv ? *m_frameGenEnv : on);
}

void Application::setBloom(bool on) {
    if (m_renderer) m_renderer->setBloom(m_bloomEnv ? *m_bloomEnv : on);
}

void Application::setTaa(bool on) {
    m_taaOn = m_taaEnv ? *m_taaEnv : on;
    if (m_renderer) m_renderer->setTaa(m_taaOn);
    updateSceneDepthReadable();
}

void Application::setDepthOfField(bool on) {
    m_dofOn = m_dofEnv ? *m_dofEnv : on;
    if (m_renderer) m_renderer->setDepthOfField(m_dofOn);
    updateSceneDepthReadable();
}

DofSettings& Application::depthOfFieldSettings() {
    static DofSettings unused; // no Vulkan renderer: changed, never read
    return m_renderer ? m_renderer->depthOfFieldSettings() : unused;
}

void Application::setMotionBlur(bool on) {
    m_motionBlurRequested = on;
    // "Reduce motion" (docs/ACCESSIBILITY.md) wins over the setting, not over a developer's KHY_MOTION_BLUR.
    m_motionBlurOn = m_motionBlurEnv ? *m_motionBlurEnv : (on && !Accessibility::get().reduceMotion());
    if (m_renderer) m_renderer->setMotionBlur(m_motionBlurOn);
    updateSceneDepthReadable();
}

MotionBlurSettings& Application::motionBlurSettings() {
    static MotionBlurSettings unused;
    return m_renderer ? m_renderer->motionBlurSettings() : unused;
}

void Application::setOcclusionCulling(bool on) {
    m_occlusionOn = m_occlusionEnv ? *m_occlusionEnv : on;
    if (m_renderer) m_renderer->setOcclusionCulling(m_occlusionOn);
    updateSceneDepthReadable();
}

void Application::prepareDecals() {
    if (m_renderer && !m_decalTextures) m_decalTextures = std::make_unique<DecalTextures>(m_renderer->device());
}

DecalId Application::placeDecal(const Decal& decal) {
    prepareDecals();
    if (!m_decalTextures) { // the OpenGL tier draws no decals
        static bool said = false;
        if (!said) log::get("Application")->info("decals need the Vulkan renderer: none are drawn on this one");
        said = true;
        return 0;
    }
    const int layer = m_decalTextures->layerOf(decal.texture);
    if (layer < 0) return 0;
    return m_decals.place(decal, m_now, static_cast<uint16_t>(layer));
}

void Application::updateSceneDepthReadable() {
    if (!m_renderer) return;
    m_renderer->setSceneDepthReadable(m_screenGiOn || m_reflections != Reflections::Off || m_taaOn || m_shadowRays != ShadowRays::Off || m_contactShadowsOn || m_renderer->fsr2Wanted() || m_dofOn ||
                                      m_motionBlurOn || m_occlusionOn || !m_depthWanted.empty());
}

void Application::setReflections(Reflections mode) {
    m_reflections = m_reflectionsEnv ? *m_reflectionsEnv : mode;
    // Khy and classic trace rays only where the device can; screen space works everywhere.
    updateSceneDepthReadable();
    if (m_reflections == Reflections::Off && m_reflectionPass) m_reflectionPass->invalidate();
}

EngineSettings Application::targetDefaultSettings() const {
    EngineSettings s = settingsForTarget(*m_target.target);
    if (!m_gameSettingsJson.empty()) {
        try {
            s = settingsFromJson(m_gameSettingsJson, s);
        } catch (const std::exception& e) {
            log::get("Application")->warn("game.json \"settings\" ignored: {}", e.what());
        }
    }
    return s;
}

void Application::setDynamicResolution(bool on) {
    m_dynamicResolution = on;
    if (!on && m_renderer) renderer().setRenderScale(m_budget.renderScale);
    m_dynResolution.reset();
}

// One frame of dynamic resolution: the GPU time of the frame the renderer has just reported, against the frame budget.
void Application::stepDynamicResolution() {
    double budgetMs = 0.0;
    if (m_effectiveLimit > 0.0f) {
        budgetMs = 1000.0 / static_cast<double>(m_effectiveLimit);
    } else if (renderer().vsync()) {
        if (++m_dynRefreshAge > 60) {
            m_dynRefreshAge = 0;
            const std::vector<Window::DisplayInfo> shown = m_window.displays();
            const int at = m_window.displayIndex();
            m_dynRefreshHz = at >= 0 && at < static_cast<int>(shown.size()) ? shown[static_cast<size_t>(at)].refreshRate : 0.0f;
        }
        budgetMs = 1000.0 / (m_dynRefreshHz > 20.0f ? static_cast<double>(m_dynRefreshHz) : 60.0);
    }
    if (budgetMs <= 0.0) { // uncapped: the real cost is what is measured, so the picture stays as it is
        if (renderer().renderScale() != m_budget.renderScale) renderer().setRenderScale(m_budget.renderScale);
        m_dynResolution.reset();
        return;
    }
    DynamicResolution::Settings s = m_dynResolution.settings();
    if (s.maxScale != m_budget.renderScale || s.minScale != std::min(0.6f, m_budget.renderScale)) {
        s.maxScale = m_budget.renderScale;
        s.minScale = std::min(0.6f, m_budget.renderScale);
        m_dynResolution.setSettings(s);
    }
    if (std::abs(m_dynResolution.budgetMs() - budgetMs) > 0.01) {
        m_dynResolution.setBudgetMs(budgetMs);
        m_dynResolution.reset();
    }
    const double gpuMs = Profiler::get().gpuFrameMs();
    if (gpuMs < 0.0) return;
    const float next = m_dynResolution.frame(gpuMs);
    if (std::abs(next - renderer().renderScale()) > 1e-3f) {
        renderer().setRenderScale(next);
        log::get("Application")->debug("dynamic resolution: {:.2f}x (GPU {:.1f} ms of {:.1f})", next, gpuMs, budgetMs);
    }
}

void Application::setResourceBudget(const ResourceBudget& budget) {
    m_budget = budget;
    // KHY_FULL_SPEED_IN_BACKGROUND=1 (developer builds; tools/check_game and
    // kkrun set it): no background cap. Tests and demos run in windows that
    // don't have the focus (on soucouyant Kees is using the desktop), and
    // at 15 fps they measured the cap, not the game. Players keep the cap.
    if (dev::flag("KHY_FULL_SPEED_IN_BACKGROUND")) m_budget.backgroundFrameRate = 0.0f;
    m_frameRateLimit = budget.frameRateLimit;
    if (m_renderer) {
        m_renderer->setRenderScale(budget.renderScale);
        m_renderer->setPixelBudget(budget.pixelBudgetMpx);
    }
    log::get("Governor")->info("budget: {} worker thread(s) ({} for a physics step), frame cap {}, background cap {}, render scale {:.2f}{}",
                               budget.workerThreads, budget.stepThreads, budget.frameRateLimit, m_budget.backgroundFrameRate, budget.renderScale,
                               budget.useEverything ? " (use everything)" : "");
}

rhi::RenderPassRef Application::scenePass() const {
    if (m_glFrame) return {}; // GL has no passes
    return { rhi::VulkanCommandList::toHandle(m_renderer->renderPass()) };
}

rhi::RenderPassRef Application::overlayPass() const {
    if (m_glFrame) return {};
    return { rhi::VulkanCommandList::toHandle(m_renderer->overlayRenderPass()) };
}

rhi::RenderPassRef Application::shadowPass() const {
    if (m_glFrame) return {};
    return { rhi::VulkanCommandList::toHandle(m_shadowMap->renderPass()) };
}

rhi::TextureRef Application::materialTexture(const std::string& path, bool linearData) {
    if (!m_glFrame) {
        const Texture* t = cachedTexture(path, linearData);
        return t ? rhi::VulkanGpuDevice::texture(*t) : rhi::TextureRef{};
    }
    const std::string key = (linearData ? "linear:" : "") + path;
    auto it = m_glTextures.find(key);
    if (it == m_glTextures.end()) {
        it = m_glTextures.emplace(key, loadDeviceTexture(*m_device, path, !linearData)).first;
        if (!it->second) log::get("Textures")->warn("texture '{}' failed to load; drawn without it", path);
    }
    return it->second ? it->second->ref() : rhi::TextureRef{};
}

rhi::TextureRef Application::whiteTexture() {
    return m_glFrame ? m_glWhite->ref() : rhi::VulkanGpuDevice::texture(*m_defaultWhiteTexture);
}

uint32_t Application::frameSlot() const { return m_renderer ? m_renderer->currentFrameIndex() : 0; }

void Application::retire(std::shared_ptr<void> resource) {
    if (m_renderer) m_renderer->retire(std::move(resource));
    // GL: the driver keeps what a queued draw still reads, so it goes now.
}

const rhi::BindGroupLayout& Application::lightingLayout() const {
    return m_glFrame ? m_glFrame->lightingLayout() : m_lightingBuffer->bindGroupLayout();
}

// The GL tier has no m_shadowMapLayout (startGlTier): dereferencing it there was a null reference, which a Debug
// build's checked unique_ptr aborts on at the first module's init (Windows GL Debug, ModelModule::init).
const rhi::BindGroupLayout& Application::shadowMapLayout() const {
    return m_glFrame ? m_glFrame->shadowLayout() : *m_shadowMapLayout;
}

rhi::BindGroup Application::textureSet(const std::string& path) {
    if (path.empty()) return {};
    if (auto it = m_textureCache.find(path); it != m_textureCache.end()) return it->second.set;
    CachedTexture entry;
    try {
        entry.texture = std::make_unique<Texture>(gpu(), path);
        // gpu(), not m_gpu: the GL tier has no Vulkan device (a textured breakable crashed the game there).
        const rhi::BindGroup group = gpu().createBindGroup(*m_materialTextureLayout);
        if (!group.handle) {
            log::get("Textures")->warn("no room for another texture's set; '{}' drawn untextured", path);
            entry = {};
        } else {
            const rhi::BindingWrite write{ .binding = 0, .texture = entry.texture->ref() };
            gpu().writeBindGroup(group, *m_materialTextureLayout, { &write, 1 });
            entry.set = group;
        }
    } catch (const std::exception& e) {
        log::get("Textures")->warn("texture '{}' failed to load ({}); drawn untextured", path, e.what());
        entry = {};
    }
    const rhi::BindGroup set = entry.set;
    m_textureCache[path] = std::move(entry);
    return set;
}

const Texture* Application::cachedTexture(const std::string& path, bool linearData) {
    if (!linearData) {
        if (!textureSet(path)) return nullptr;
        return m_textureCache[path].texture.get();
    }
    // Data maps share the cache under their own key and need no set.
    const std::string key = "linear:" + path;
    auto it = m_textureCache.find(key);
    if (it != m_textureCache.end()) return it->second.texture.get();
    CachedTexture entry;
    try {
        entry.texture = std::make_unique<Texture>(gpu(), path, Texture::LinearData{});
    } catch (const std::exception& e) {
        log::get("Textures")->warn("texture '{}' failed to load ({}); drawn without it", path, e.what());
    }
    const Texture* texture = entry.texture.get();
    m_textureCache[key] = std::move(entry);
    return texture;
}

void Application::feedTools() {
    if (m_dispatchingIn && m_debugUi) m_debugUi->processEvent(*m_dispatchingIn);
}

int Application::openWindow(const std::string& title, int width, int height, int display) {
    if (!m_renderer) { // the GL tier draws one window (and no split screen either)
        log::get("Application")->warn("openWindow '{}': extra windows need the Vulkan renderer", title);
        return 0;
    }
    const int id = m_window.openExtra(title, width, height, display);
    if (id == 0) return 0;
    if (!m_renderer->addWindowOutput(id)) {
        m_window.destroyExtra(id);
        return 0;
    }
    return id;
}

void Application::closeWindow(int id) {
    if (id <= 0 || !m_window.handleOf(id)) return;
    if (std::find(m_windowsToClose.begin(), m_windowsToClose.end(), id) != m_windowsToClose.end()) return;
    m_window.hideExtra(id);
    m_windowsToClose.push_back(id);
}

std::vector<int> Application::openWindows() const {
    std::vector<int> ids;
    for (int id : m_window.extraIds())
        if (std::find(m_windowsToClose.begin(), m_windowsToClose.end(), id) == m_windowsToClose.end()) ids.push_back(id);
    return ids;
}

glm::uvec2 Application::windowSize(int id) const {
    int w = 0, h = 0;
    m_window.framebufferSizeOf(id, w, h);
    return { static_cast<uint32_t>(std::max(w, 0)), static_cast<uint32_t>(std::max(h, 0)) };
}

uint64_t Application::windowFrames(int id) const { return m_renderer ? m_renderer->windowPresents(id) : 0; }

ViewRect Application::windowInMain(int id) const {
    if (id == 0) return ViewRect{};
    if (!m_renderer) return { 0.0f, 0.0f, 0.0f, 0.0f };
    const VulkanRenderer::Canvas c = m_renderer->canvas();
    for (size_t i = 1; i < c.ids.size() && i < c.layout.windows.size(); ++i) {
        if (c.ids[i] != id) continue;
        const PixelRect& part = c.layout.windows[i];
        const PixelRect& main = c.layout.windows[0];
        if (part.width == 0 || part.height == 0 || main.width == 0 || main.height == 0) break;
        return viewInCanvas(ViewRect{}, part, PixelSize{ main.width, main.height });
    }
    return { 0.0f, 0.0f, 0.0f, 0.0f };
}

ViewRect Application::viewInMain(const View& view) const {
    if (view.window == 0) return view.rect;
    const ViewRect w = windowInMain(view.window);
    return { w.x + view.rect.x * w.w, w.y + view.rect.y * w.h, view.rect.w * w.w, view.rect.h * w.h };
}

glm::uvec2 Application::frameSize() const {
    if (m_renderer) return { m_renderer->extent().width, m_renderer->extent().height };
    int w = 0, h = 0;
    m_window.getFramebufferSize(w, h);
    return { static_cast<uint32_t>(std::max(w, 0)), static_cast<uint32_t>(std::max(h, 0)) };
}

bool Application::toolsCaptureMouse() const { return m_debugUi && m_debugUi->wantsMouse(); }

bool Application::toolsWantText() const { return m_debugUi && m_debugUi->wantsText(); }
bool Application::toolsWantEscape() const { return m_debugUi && (m_debugUi->wantsText() || m_debugUi->hasPopup()); }

bool Application::panelsVisible() const { return m_debugUi->visible(); }

void Application::setPanelsVisible(bool visible) { m_debugUi->setVisible(visible); }

void Application::setFpsCounter(int mode) { m_debugUi->setFpsCounter(mode); }

std::vector<BenchmarkReport::KeyValue> Application::systemInfo() { return collectSystemInfo(m_renderer ? device().physicalDevice() : nullptr); }

bool Application::rayQuery() { return m_renderer && device().rayQuery(); }

MachineCaps Application::machineCaps() {
    MachineCaps c;
    c.vulkan = !glTier();
    if (m_renderer && c.vulkan) {
        c.rayQuery = device().rayQuery();
        c.softwareRays = device().bufferAddresses();
        c.shadingRate = device().shadingRateImage();
    } else if (!m_renderer) {
        c.rayQuery = c.softwareRays = c.shadingRate = true; // headless: nothing to check
    }
    c.cpuThreads = std::thread::hardware_concurrency();
    return c;
}

VulkanDevice& Application::device() { return m_renderer->device(); }

Renderer& Application::renderer() { return *m_renderer; }

ShadowMap& Application::shadowMap() { return *m_shadowMap; }

void Application::setLightProbesLive(bool on, const ProbeBakeSettings& settings, float keep, float budgetMs, bool instant) {
    if (!on) {
        if (m_liveProbes) removeFrameCompute(m_liveProbes.get());
        m_liveProbes.reset();
        return;
    }
    if (!m_renderer) return; // relit inside a Vulkan frame
    if (!m_liveProbes) m_liveProbes = std::make_unique<LiveLightProbes>();
    LiveLightProbes& live = *m_liveProbes;
    live.settings = settings;
    live.settings.visibility = m_probeVisibility;
    live.keep = std::clamp(keep, 0.0f, 0.99f);
    live.budgetMs = std::clamp(budgetMs, 0.1f, 16.0f);
    joinLiveLightProbes(); // a slice out on the worker: in before the mode changes
    live.instant = instant;
    if (!instant) {
        live.transfer.reset();
        live.pending.reset();
    }
    probeGeometry(live.scene, nullptr, true); // the bake's models, just gathered
    live.geometry = live.seenGeometry = probeSceneSignature(false);
    // The relit light goes to the GPU inside the frame, before anything samples it.
    addFrameCompute(&live, [this](const ComputeContext& ctx) {
        if (!m_liveProbes || !m_liveProbes->upload || !m_lightProbeTextures) return;
        VkCommandBuffer cmd = rhi::VulkanCommandList::vk(*ctx.list);
        m_lightProbeTextures->record(cmd, m_lightProbeGrid, m_renderer->currentFrameIndex());
        m_liveProbes->upload = false;
    });
}

// The GL tier (KHY_RENDERER=gl or gles, docs/plans/rhi.md R2): a GL context
// and khy/GlFrame instead of the Vulkan Renderer. What the constructor makes
// for Vulkan after this point (the lighting buffers, shadow maps, texture
// streaming, the developer UI) is not made; the layouts every lit pipeline
// names are.
// Vulkan or the GL tier, whichever the window was made for (docs/plans/rhi.md
// R4, khy/Window.h backend()). A device that won't start passes to the next
// API in the start order, unless KHY_RENDERER forced it. Automatic, a
// CPU-only Vulkan (lavapipe) weighs GL: on the GPU it draws far faster;
// on the CPU too, Vulkan stays (it has every feature). With the editor
// asked for, a CPU-only Vulkan stays as well: the editor draws only on
// Vulkan. True: Vulkan.
bool Application::startGpu() {
    auto logger = log::get("Application");
    bool weighingGl = false; // a CPU-only Vulkan was put down to try GL
    const char* ed = dev::env("KHY_EDITOR");
    const bool editor = ed && *ed == '1' && !isExportedGame();
    for (;;) {
        const GpuBackend backend = m_window.backend();
        std::string error;
        try {
            if (backend == GpuBackend::Vulkan) {
                m_renderer = std::make_unique<VulkanRenderer>(m_window);
                if (m_window.backendAuto() && !weighingGl && !editor && m_renderer->device().isSoftwareRasterizer()) {
                    m_renderer.reset();
                    weighingGl = true;
                    if (m_window.openNextBackend()) continue;
                    m_window.reopen(GpuBackend::Vulkan);
                    m_renderer = std::make_unique<VulkanRenderer>(m_window);
                }
            } else {
                startGlTier(backend == GpuBackend::Gles);
                if (weighingGl && isSoftwareGlRenderer(m_glFrame->device().caps().renderer)) {
                    m_window.noteBackend(std::string(gpuBackendName(backend)) + " draws on the CPU too (" + m_glFrame->device().caps().renderer +
                                         "): Vulkan has every feature");
                    stopGlTier();
                    if (!m_window.reopen(GpuBackend::Vulkan)) throw std::runtime_error("the Vulkan window would not open again");
                    m_renderer = std::make_unique<VulkanRenderer>(m_window);
                } else if (weighingGl) {
                    m_window.noteBackend("Vulkan draws on the CPU only; OpenGL on the GPU is faster");
                }
            }
            break;
        } catch (const std::exception& e) {
            error = e.what();
        }
        m_renderer.reset();
        stopGlTier();
        m_window.noteBackend(std::string(gpuBackendName(backend)) + " can't start: " + error);
        if (!m_window.backendForced() && m_window.openNextBackend()) continue;
        if (weighingGl && backend != GpuBackend::Vulkan) {
            // GL was only weighed against the CPU-only Vulkan, which did start: back to it.
            if (!m_window.reopen(GpuBackend::Vulkan)) throw std::runtime_error("the Vulkan window would not open again");
            m_renderer = std::make_unique<VulkanRenderer>(m_window);
            break;
        }
        throw std::runtime_error(std::string(gpuBackendName(backend)) + " can't start: " + error);
    }
    for (const std::string& note : m_window.backendNotes()) logger->warn("Renderer: {}", note);
    if (editor && m_glFrame) { // said on screen too: otherwise the editor's window just stays empty
        const std::string text = "The editor needs a graphics driver with Vulkan 1.3. This PC started with OpenGL, which plays games but "
                                 "can't show the editor. Update the graphics driver, or use a PC with a newer graphics card.";
        logger->error("{}", text);
        if (!dev::env("KHY_QUIT_AT_FRAME")) m_window.showError("Khymera Engine editor", text); // a test run has no one to click it
    }
    logger->info("Renderer: {} ({})", gpuBackendName(m_window.backend()),
                 m_window.backendSource() == "default" ? std::string("automatic") : m_window.backendSource());
    return !m_glFrame;
}

// gui::imageFile's texture (EditorTwoDUi's atlas): loaded once per path, a failed one kept as 0 so it is not read every frame.
uint64_t Application::guiImage(const std::string& path) {
    if (!m_renderer || !m_debugUi) return 0; // the GL tier shows no textures in panels
    if (const auto it = m_guiImages.find(path); it != m_guiImages.end()) return it->second.id;
    GuiImage image;
    try {
        // As the target wants it (DebugUi::targetIsSrgb): an sRGB texture for an sRGB swapchain, plain data for a UNORM one.
        image.texture = m_debugUi->targetIsSrgb() ? std::make_unique<Texture>(gpu(), path) : std::make_unique<Texture>(gpu(), path, Texture::LinearData{});
    } catch (const std::exception& e) {
        log::get("Application")->warn("image {} for a panel: {}", path, e.what());
    }
    if (image.texture) image.id = DebugUi::addTexture(image.texture->ref());
    return m_guiImages.emplace(path, std::move(image)).first->second.id;
}

uint64_t Application::guiPixels(const std::string& key, const uint8_t* rgba, int width, int height) {
    if (!m_renderer || !m_debugUi || !rgba || width <= 0 || height <= 0) return 0;
    std::vector<GuiImage>& images = m_guiPixels[key];
    GuiImage image;
    try {
        const auto w = uint32_t(width), h = uint32_t(height);
        image.texture = m_debugUi->targetIsSrgb() ? std::make_unique<Texture>(gpu(), rgba, w, h) : std::make_unique<Texture>(gpu(), rgba, w, h, Texture::LinearData{});
    } catch (const std::exception& e) {
        log::get("Application")->warn("pixels {} for a panel: {}", key, e.what());
        return images.empty() ? 0 : images.back().id;
    }
    image.id = DebugUi::addTexture(image.texture->ref());
    images.push_back(std::move(image));
    // Four kept: older than the frames the GPU can still be drawing (one new picture a frame at most).
    while (images.size() > 4) {
        DebugUi::removeTexture(images.front().id);
        images.erase(images.begin());
    }
    return images.back().id;
}

} // namespace khy
