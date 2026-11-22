#include "kke/Application.h"
#include "kke/InputEvent.h"
#include "kke/rhi/VulkanViews.h"
#include "kke/Parse.h"
#include "kke/RuntimeFolder.h"
#include "kke/GlFrame.h"
#include "kke/Timers.h"
#include "kke/rhi/GlDevice.h"
#include "kke/Xr.h"
#include "kke/modules/XrModule.h"
#include "kke/InputDevices.h"
#include "TestHarness.h"
#include "kke/Random.h"
#include "SkyRenderer.h"
#include "BehindPass.h"
#include "ClusterLightPass.h"
#include "DecalTextures.h"
#include "ShadowRayPass.h"
#include "ContactShadowPass.h"
#include "LightProbeTextures.h"
#include "CloudNoiseTextures.h"
#include "CloudPass.h"
#include "kke/modules/EditorModule.h"
#include "modules/LiveLinkModule.h"
#include "kke/modules/DroneCameraModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/ThumbnailModule.h"
#include "kke/EditorWatch.h"
#include "kke/modules/RigidBodyModule.h"
#include "VolumetricFogPass.h"
#include "RefractionRays.h"
#include "ReflectionPass.h"
#include "ScreenGiPass.h"
#include "kke/Capabilities.h"
#include "kke/Accessibility.h"
#include "kke/CrashReporter.h"
#include "kke/server/CrashUploader.h"
#include "kke/AssetCatalog.h"
#include "kke/Localization.h"
#include "kke/Printf.h"
#include "kke/Profiler.h"
#include "QueueWait.h"
#include "kke/UploadQueue.h"
#include "kke/RayScene.h"
#include "kke/SphereImpostors.h"
#include "kke/Mood.h"
#include "kke/ProbeMeshScene.h"
#include "kke/ProbeTransfer.h"
#include "kke/Hash.h"
#include "kke/modules/ModelModule.h"
#include "kke/EngineSettings.h"
#include "LogoIntro.h"
#include "kke/DevTools.h"
#include "kke/BenchRecorder.h"
#include "kke/BenchmarkReport.h"
#include "kke/Picking.h"
#include "PipelineCache.h"
#include "kke/Platform.h"

#include <cstdlib>
#include "kke/Log.h"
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
#include <SDL3/SDL.h>

namespace kke {

std::optional<ToneMapper> parseToneMapper(const std::string& name) {
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (lower == "agx") return ToneMapper::AgX;
    if (lower == "aces") return ToneMapper::ACES;
    if (lower == "reinhard") return ToneMapper::Reinhard;
    if (lower == "none") return ToneMapper::None;
    return std::nullopt;
}

namespace {

// Shaders, fonts and game manifests are opened by relative path
// ("shaders/x.spv"), i.e. relative to the working directory. That holds
// when a game is started from its files' folder, but not from a desktop
// launcher, `./build/bin/games/kke_demo` in the repo root, or a program in
// a build tree's bin/<kind>/ folder, whose files are in bin/runtime/. When
// the working directory has no compiled shaders, switch to the folder that
// has them (kke/RuntimeFolder.h, docs/RELEASES.md). Returns what happened,
// for the log.
std::string enterRuntimeDirectory() {
    namespace fs = std::filesystem;
    std::error_code ec;
    platform::captureConsoleOutput();
    // Android: the files come out of the APK into private storage first.
    std::string note;
    if (const std::string bundled = platform::bundledFilesDir(&note); !bundled.empty()) {
        fs::current_path(fs::path(bundled), ec);
        if (ec) return note + "; could not switch to " + bundled + ": " + ec.message();
        return note;
    }
    if (hasCompiledShaders(".")) return {};
    const char* base = runtimeBasePath();
    if (!base) return std::string("no compiled shaders here and the executable's folder is unknown: ") + SDL_GetError();
    const fs::path dir(reinterpret_cast<const char8_t*>(base));
    if (!hasCompiledShaders(dir))
        return "no compiled shaders (shaders/*.spv) here, next to the executable or in a runtime/ folder beside it (" + std::string(base) + ")";
    if (const fs::path start = fs::current_path(ec); !ec) anchorRelativePathSettings(start);
    fs::current_path(dir, ec);
    if (ec) return "could not switch to the game's files in " + std::string(base) + ": " + ec.message();
    return "working directory set to the game's files in " + std::string(base);
}

// Filled before the logger exists (see the constructor), logged after.
std::string g_runtimeDirNote;

// Enters the runtime directory and hands the title on, so the window (the
// first member) is made after the working directory is fixed.
const std::string& enterRuntimeDirectoryThen(const std::string& title) {
    g_runtimeDirNote = enterRuntimeDirectory();
    return title;
}

} // namespace

// Defined before the constructor, which makes one: C++23 make_unique is
// constexpr, so it needs the whole type where it is called (task 117).
struct Application::ReplayRun {
    Replay recording;
    bool record = true;
    Replay playback;
    bool playing = false;
    // Verifying (KKE_REPLAY_VERIFY=verdict.json): play as fast as possible,
    // stop at the end or the first difference, write the verdict.
    bool verifying = false;
    std::string playbackPath, verdictPath;
    bool reachedEnd = false, quitPushed = false;
    ReplayCheck check; // playback: the recording's state checks and claims, compared

    bool claim(const std::string& key, const std::string& value) {
        if (!Replay::validClaimKey(key) || value.size() > Replay::kMaxClaimValue || value.find_first_of("\r\n") != std::string::npos) return false;
        if (record) {
            if (recording.claims.size() >= Replay::kMaxClaims) return false;
            recording.claims.push_back({ frame, key, value });
        }
        if (playing) check.claim(frame, key, value);
        return true;
    }
    uint64_t frame = 0;
    double time = 0.0; // seconds of recorded time steps so far (replay playback's clock)
    size_t nextCut = 0; // playback: the next recorded cut
    std::optional<ReplayDivergence> divergence;

    // Whether to drop the rest of this frame's catch-up after `tick`. Live,
    // the real clock decides (`slow`) and the choice is recorded; a replay
    // takes the recorded choice instead.
    bool cutAfter(uint64_t tick, bool slow) {
        bool cut = slow;
        if (playing) {
            const std::vector<uint64_t>& cuts = playback.cutTicks;
            while (nextCut < cuts.size() && cuts[nextCut] < tick) ++nextCut;
            cut = nextCut < cuts.size() && cuts[nextCut] == tick;
        }
        if (cut && record) recording.cutTicks.push_back(tick);
        return cut;
    }

    // Every Replay::kStateCheckTicks ticks: record each module's state hash,
    // and on playback compare it with the recording's.
    void checkState(uint64_t tick, const std::vector<Module*>& modules) {
        if (tick % Replay::kStateCheckTicks != 0 || (!record && !playing)) return;
        for (Module* m : modules) {
            const uint64_t h = m->stateHash();
            if (h == 0) continue;
            if (record) recording.checks.push_back({ tick, m->name(), h });
            if (!playing) continue;
            if (const ReplayCheck::Divergence* d = check.state(tick, m->name(), h)) {
                divergence = ReplayDivergence{ d->tick, d->module, d->recorded, d->replayed };
                log::get("Replay")->error("the replay differs from the recording at tick {} in {} (recorded {:016x}, now {:016x}): "
                                          "something read a clock, a random number or data the recording didn't have (docs/DETERMINISM.md)",
                                          d->tick, d->module, d->recorded, d->replayed);
            }
        }
    }

    // Data lines of the replay being played, per stream (indices into
    // playback.data), and how far each stream has been taken.
    std::map<std::string, std::vector<size_t>, std::less<>> dataIndex;
    std::map<std::string, size_t, std::less<>> dataNext;
    void indexData() {
        dataIndex.clear();
        dataNext.clear();
        for (size_t i = 0; i < playback.data.size(); ++i) dataIndex[playback.data[i].stream].push_back(i);
    }
    const Replay::DataLine* dueData(const std::string& stream) const {
        if (!playing) return nullptr;
        const auto it = dataIndex.find(stream);
        if (it == dataIndex.end()) return nullptr;
        const auto next = dataNext.find(stream);
        const size_t at = next == dataNext.end() ? 0 : next->second;
        if (at >= it->second.size()) return nullptr;
        const Replay::DataLine& d = playback.data[it->second[at]];
        return d.frame <= frame ? &d : nullptr;
    }
    void recordData(const std::string& stream, const std::string& line) {
        if (!record || !Replay::validClaimKey(stream) || line.find_first_of("\r\n") != std::string::npos) return;
        recording.data.push_back({ frame, stream, line });
    }

    void pushDue(SDL_Window* window) {
        if (!playing) return;
        const SDL_WindowID id = SDL_GetWindowID(window);
        for (harness::TapeEvent* t : playback.tape.due(frame)) {
            harness::pushTapeEvent(t->event, id);
        }
    }
};

namespace {

// The start, step by step (task 217b: the window took about 3 s). The clock
// starts with the program (static initialisation, before main), and the
// first picture on screen logs one line with each step's share.
// determinism: ok (timing for the log only)
const std::chrono::steady_clock::time_point g_programStart = std::chrono::steady_clock::now();
struct StartMark {
    const char* what;
    double ms;
};
std::vector<StartMark> g_startMarks;
bool g_firstPictureLogged = false;

double msSinceProgramStart() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_programStart).count(); }
void markStart(const char* what) {
    if (!g_firstPictureLogged) g_startMarks.push_back({ what, msSinceProgramStart() });
}
// Called after each presented frame of the start; logs once.
void noteFirstPicture() {
    if (g_firstPictureLogged) return;
    g_firstPictureLogged = true;
    const double at = msSinceProgramStart();
    std::string steps;
    double before = 0.0;
    for (const StartMark& m : g_startMarks) {
        steps += (steps.empty() ? "" : ", ") + std::string(m.what) + " " + std::to_string(static_cast<int>(m.ms - before + 0.5)) + " ms";
        before = m.ms;
    }
    steps += (steps.empty() ? "" : ", ") + std::string("first picture ") + std::to_string(static_cast<int>(at - before + 0.5)) + " ms";
    log::get("Application")->info("window shows its first picture {:.0f} ms after the program started ({})", at, steps);
}

} // namespace

Application::Application(const std::string& title, uint32_t width, uint32_t height, float fixedUpdateHz)
    // The working directory is fixed before the window (the first member)
    // exists, so every relative path the engine opens afterwards resolves.
    : m_window(enterRuntimeDirectoryThen(title), width, height), m_fixedDt(1.0f / fixedUpdateHz) {
    log::init(title);
    m_title = title;
    markStart("SDL and the window opened");
#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
    // Pads and sticks start on a worker while the GPU device and passes are
    // made below and the modules start (kke/InputDevices.h startEarly; ~450 ms
    // with several HID devices plugged in). Nothing waits for it: the pads
    // join on the first frame after it is done.
    InputDevices::startEarly();
#endif
    if (!g_runtimeDirNote.empty()) log::get("Application")->info("{}", g_runtimeDirNote);
    m_replay = std::make_unique<ReplayRun>();
    if (const char* replay = dev::env("KKE_REPLAY"); replay && *replay) { // developer builds: watch a saved session
        std::string error;
        if (!playReplay(replay, &error)) log::get("Replay")->error("KKE_REPLAY: {}", error);
    }
    // A game may ship its own tiers or tune the built-in ones
    // (targets.json / targets.yml next to the executable).
    {
        std::string error;
        if (int n = loadHardwareTargetsFile("targets.json", &error); n > 0)
            log::get("Application")->info("{} hardware target(s) from targets.json", n);
        if (!error.empty()) log::get("Application")->warn("{}", error);
    }
    // Words (docs/LOCALIZATION.md): the engine's own languages, then the
    // system's; the player's settings choose again once they load.
    {
        const char* exeDir = kke::runtimeBasePath();
        const std::string folder = findAssetFolder("assets/locales", { "KKE_LOCALES_DIR" }, exeDir ? exeDir : "");
        if (!folder.empty()) {
            std::string errors;
            const int n = Localization::get().loadFolder(folder, &errors);
            log::get("Application")->info("{} language(s) from {}", n, folder);
            if (!errors.empty()) log::get("Application")->warn("{}", errors);
        }
        if (const char* forced = dev::env("KKE_LANGUAGE"); forced && *forced) Localization::get().setLanguage(forced);
        else Localization::get().useSystemLanguage();
        log::get("Application")->info("language: {}", Localization::get().language());
    }
    // Crash reports (docs/CRASH_REPORTS.md): a file in the crash folder when the game dies; nothing is sent.
    {
        crash::Options crashOptions;
        crashOptions.folder = crash::defaultFolder();
        crashOptions.app = title;
        if (const char* off = dev::env("KKE_NO_CRASH_REPORTS"); !(off && *off == '1')) {
            if (crash::install(crashOptions)) log::get("Application")->info("crash reports go to {}", crashOptions.folder);
            crash::setContext("language", Localization::get().language());
            Localization::get().onChange([] { crash::setContext("language", Localization::get().language()); });
            // KKE_CRASH_SERVER=host:port (development builds): send to a kke_server with the crashes role, as a game that
            // calls crash::setUploader(server::crashServerUploader(...)) does. Still only with the player's yes.
            if (const char* server = dev::env("KKE_CRASH_SERVER"); server && *server)
                crash::setUploader(server::crashServerUploader(server, dev::env("KKE_CRASH_GAME") ? dev::env("KKE_CRASH_GAME") : "kke"));
        }
    }
    m_target = detectHardwareTarget();
    log::get("Application")->info("Hardware target: {} ({}); platform backend: {}", m_target.target->name, m_target.reason,
                                  platform::backendName());
    {
        const char* profile = dev::env("KKE_UI_PROFILE");
        m_uiProfile = uiProfileForTarget(m_target.target->name, profile ? profile : "");
        log::get("Application")->info("UI profile: {}", uiProfileName(m_uiProfile));
    }
    {
        EngineSettings defaults = targetDefaultSettings();
        if (const char* all = dev::env("KKE_USE_EVERYTHING"); all && *all == '1') defaults.performance.useEverything = true;
        setResourceBudget(computeBudget(defaults, usableCpuCount()));
    }
    // A VR headset (ENG-F20, kke/Xr.h): its runtime says what the Vulkan
    // device needs, so it starts before the device is made.
    std::unique_ptr<XrSession> headset;
    if (xr::wanted()) {
        std::string error;
        headset = XrSession::start(title, &error);
        if (!headset) log::get("XR")->warn("no headset: {}; the game runs flat", error);
    }
    if (!startGpu()) return; // the GL tier
    markStart("GPU device and renderer");
    m_gpu = std::make_unique<rhi::VulkanGpuDevice>(m_renderer->device());
    m_device = m_gpu.get();
    if (headset) addModule<XrModule>(std::move(headset));
    {
        // A CPU-only Vulkan device draws every pixel and triangle on the CPU:
        // the automatic target moves to software-gpu (kke/HardwareTarget.h),
        // and the budget with it.
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(m_renderer->device().physicalDevice(), &props);
        const TargetChoice refined = refineForSoftwareGpu(m_target, m_renderer->device().isSoftwareRasterizer(), props.deviceName);
        if (refined.target != m_target.target) {
            m_target = refined;
            log::get("Application")->info("Hardware target: {} ({})", m_target.target->name, m_target.reason);
            EngineSettings defaults = targetDefaultSettings();
            if (const char* all = dev::env("KKE_USE_EVERYTHING"); all && *all == '1') defaults.performance.useEverything = true;
            setResourceBudget(computeBudget(defaults, usableCpuCount()));
        }
    }
    m_renderer->setRenderScale(m_budget.renderScale);
    {
        // MSAA is baked into every scene pipeline, so it's chosen here,
        // before any module creates one: the saved setting (settings.json
        // next to the executable, as SettingsModule writes it), off on a
        // software rasteriser (min-spec), KKE_MSAA=n overrides both.
        EngineSettings saved = loadSettingsFile("settings.json", nullptr, targetDefaultSettings());
        saved.sanitize();
        int msaa = m_renderer->device().isSoftwareRasterizer() ? 1 : saved.graphics.msaa;
        if (const char* env = dev::env("KKE_MSAA"); env && *env) msaa = std::max(1, kke::toInt(env));
        m_renderer->setMsaaSamples(static_cast<uint32_t>(msaa));
        log::get("Application")->info("MSAA {}x{}", m_renderer->msaaSamples(),
                                      m_renderer->device().isSoftwareRasterizer() ? " (software rasteriser)" : "");
    }
    if (const char* env = dev::env("KKE_TONEMAP"); env && *env) {
        m_toneMapperOverride = parseToneMapper(env);
        if (!m_toneMapperOverride) log::get("Application")->warn("KKE_TONEMAP={} is not agx, aces, reinhard or none; ignored", env);
    }
    m_lightingBuffer = std::make_unique<LightingBuffer>(m_renderer->device());
    m_textureStreamer = std::make_unique<TextureStreamer>(*this);
    m_lightingBuffer->setTextureFeedback(m_textureStreamer->feedbackBuffer());
    addFrameCompute(m_textureStreamer.get(), [this](VkCommandBuffer cmd) { m_textureStreamer->frame(cmd); });
    // KKE_REFLECTIONS=off|screen|kke|classic: that, whatever the settings say.
    if (const char* env = dev::env("KKE_REFLECTIONS"); env && *env) {
        m_reflectionsEnv = reflectionsFromName(env, Reflections::Off);
        setReflections(*m_reflectionsEnv);
    }
    // KKE_REFRACTIONS=0: see-through surfaces don't bend what's behind them, whatever the reflections (benchmarks).
    if (const char* env = dev::env("KKE_REFRACTIONS"); env && *env) m_refractionsOff = std::string(env) == "0";
    // KKE_REFLECT_ROUGHNESS=1: every surface up to that roughness reflects (benchmarks: the most work).
    if (const char* env = dev::env("KKE_REFLECT_ROUGHNESS"); env && *env)
        m_reflectionSettings.maxRoughness = std::clamp(static_cast<float>(kke::toDouble(env)), 0.01f, 1.0f);
    // KKE_CLUSTERS=0: every lit pixel walks all the many lights (benchmarks: what clustering saves).
    if (const char* env = dev::env("KKE_CLUSTERS"); env && *env) m_clustersOff = env[0] == '0';
    // KKE_CLUSTER_GRID=32x18x32@5: the cells of the many lights and decals (across x down x deep, @ the first
    // slice's end in metres; kke::ClusterGrid, default 24x14x32@4), to compare what finer or coarser cells cost.
    if (const char* env = dev::env("KKE_CLUSTER_GRID"); env && *env) {
        if (const std::optional<ClusterGrid> g = parseClusterGrid(env)) m_clusterGrid = *g;
        else log::get("Application")->warn("KKE_CLUSTER_GRID={}: not like 24x14x32 or 24x14x32@4; the default cells stay", env);
    }
    // Software rays (ENG-F86) where there's no ray query, or KKE_SOFTWARE_RAYS=1.
    m_raysSoftware = m_renderer->device().softwareRays();
    // KKE_SHADOW_RAYS=off|kke|classic|kke_software|classic_software: that, whatever the settings say.
    if (const char* env = dev::env("KKE_SHADOW_RAYS"); env && *env) {
        m_shadowRaysEnv = shadowRaysFromName(env, ShadowRays::Off);
        m_shadowRaysSoftwareEnv = shadowRaysSoftwareFromName(env);
        setShadowRays(*m_shadowRaysEnv, *m_shadowRaysSoftwareEnv);
    }
    if (const char* env = dev::env("KKE_CONTACT_SHADOWS"); env && *env) {
        m_contactShadowsEnv = env[0] == '1';
        setContactShadows(*m_contactShadowsEnv);
    } else {
        updateSceneDepthReadable(); // on by default: the march reads the depth
    }
    if (const char* env = dev::env("KKE_LIGHT_PROBES"); env && *env) m_lightProbesOn = env[0] != '0';
    if (const char* env = dev::env("KKE_PROBE_VISIBILITY"); env && *env) { // probe visibility (ENG-F01): that, whatever the settings say
        m_probeVisibilityEnv = env[0] != '0';
        m_probeVisibility = *m_probeVisibilityEnv;
    }
    // Volumetric clouds marched by the sky at full resolution instead of the half-resolution cloud pass (to compare).
    if (const char* env = dev::env("KKE_CLOUDS_FULL_RES"); env && env[0] == '1') m_cloudsFullRes = true;
    if (const char* env = dev::env("KKE_UPSCALER"); env && *env) {
        m_upscalerEnv = env;
        setUpscaler(env, 0.2f);
    }
    // KKE_FRAME_GENERATION=0/1: FSR 3 frame generation off or on, whatever the settings say.
    if (const char* env = dev::env("KKE_FRAME_GENERATION"); env && *env) {
        m_frameGenEnv = env[0] == '1';
        setFrameGeneration(*m_frameGenEnv);
    }
    if (const char* env = dev::env("KKE_BLOOM"); env && *env) {
        m_bloomEnv = env[0] == '1';
        setBloom(*m_bloomEnv);
    }
    if (const char* env = dev::env("KKE_DOF"); env && *env) {
        m_dofEnv = env[0] == '1';
        setDepthOfField(*m_dofEnv);
    }
    if (const char* env = dev::env("KKE_OCCLUSION"); env && *env) {
        m_occlusionEnv = env[0] == '1';
        setOcclusionCulling(*m_occlusionEnv);
    }
    if (const char* env = dev::env("KKE_MOTION_BLUR"); env && *env) {
        m_motionBlurEnv = env[0] == '1';
        setMotionBlur(*m_motionBlurEnv);
    }
    if (const char* env = dev::env("KKE_DOF_FOCUS"); env && *env) depthOfFieldSettings().focusDistance = std::strtof(env, nullptr); // metres
    if (const char* env = dev::env("KKE_TAA"); env && *env) {
        m_taaEnv = env[0] == '1';
        setTaa(*m_taaEnv);
    }
    if (const char* env = dev::env("KKE_SMAA"); env && *env) {
        m_smaaEnv = env[0] == '1';
        setSmaa(*m_smaaEnv);
    }
    if (const char* env = dev::env("KKE_MIST_FOG_GRID"); env && (env[0] == '0' || env[0] == '1')) {
        m_groundMistFogGridEnv = env[0] - '0';
        m_groundMistFogGrid = env[0] == '1';
    }
    if (const char* env = dev::env("KKE_VOLUMETRIC_FOG"); env && env[0] == '1') {
        m_volumetricFogEnv = true;
        setVolumetricFog(true);
    }
    if (const char* env = dev::env("KKE_GI"); env && env[0] == '1') {
        m_screenGiEnv = true;
        setScreenGi(true);
    }
    // KKE_RAY_SELFTEST=1: trace a few rays through a small scene on the GPU and
    // check them (ENG-F02), so a driver's ray tracing is known good or not.
    if (const char* env = dev::env("KKE_RAY_SELFTEST"); env && env[0] == '1') {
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
    m_mood = std::make_unique<Mood>();
    if (const char* env = dev::env("KKE_MOOD"); env && *env) m_moodOverride = env;

    // Real shadow mapping — see kke::ShadowMap's own class comment for
    // the full scope. 2048 is ShadowMap's own default resolution,
    // passed explicitly here anyway so the choice is visible at the
    // call site, not buried in a default argument.
    m_shadowMap = std::make_unique<ShadowMap>(m_renderer->device(), 2048);
    m_pointShadowMap = std::make_unique<ShadowMap>(m_renderer->device(), ShadowMap::kPointTileResolution);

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
        m_shadowMapDescriptorSet = rhi::VulkanGpuDevice::set(m_gpu->createBindGroup(*m_shadowMapLayout));

        writeShadowMapDescriptor();
    }

    // The material albedo texture's own descriptor infrastructure (set
    // 2 in cube.frag) -- same pattern as the shadow map's own set just
    // above. A 1x1 opaque white pixel as the default: sampling it and
    // multiplying into a fragment's albedo (see cube.frag) is an exact
    // no-op, so every object drawn through this shader keeps rendering
    // exactly as it did before this feature existed, unless it's given
    // a real texture of its own (see kke::Texture, CubeModule).
    {
        const uint8_t whitePixel[4] = { 255, 255, 255, 255 };
        m_defaultWhiteTexture = std::make_unique<Texture>(m_renderer->device(), whitePixel, 1, 1);

        // Set 2 (cube.frag): one texture, made by the RHI device (R1d).
        const rhi::BindingLayout binding{ 0, rhi::BindingType::Texture, rhi::kFragment };
        m_materialTextureLayout = m_gpu->createBindGroupLayout({ &binding, 1 });
        const rhi::BindGroup group = m_gpu->createBindGroup(*m_materialTextureLayout);
        const rhi::BindingWrite write{ .binding = 0, .texture = rhi::VulkanGpuDevice::texture(*m_defaultWhiteTexture) };
        m_gpu->writeBindGroup(group, *m_materialTextureLayout, { &write, 1 });
        m_defaultTextureDescriptorSet = rhi::VulkanGpuDevice::set(group);
    }

    m_debugUi = std::make_unique<DebugUi>(m_window, m_renderer->device(), m_renderer->overlayRenderPass(),
                                           m_renderer->swapChainImageCount(), !m_renderer->outputEncodesSrgb());
    // Shipping builds start (and stay) with the developer panels hidden.
    m_debugUi->setVisible(dev::kEnabled);
    markStart("engine set-up");
}

namespace {

// Quitting must never hang (Kees, 2026-09-28: SUPER+Q left racing stuck
// after "FEMFX scene destroyed" until it was killed). Once the main loop
// has ended, a watchdog gives the teardown kQuitGrace seconds; past that it
// says on stderr which step never finished (the log is closed by then)
// and ends the process. The step names are string literals (a module's
// name() too), so the watchdog can read them while the main thread
// destroys things.
constexpr int kQuitGraceSeconds = 8;
// saveScreenshot()'s capture tags (the benchmark's are small numbers, the harness's have bit 62).
constexpr uint64_t kScreenshotTag = 1ull << 61;
std::atomic<const char*> g_quitStep{ nullptr };
std::atomic<const char*> g_quitModule{ nullptr };

void quitStep(const char* step, const char* module = nullptr) {
    g_quitModule.store(module);
    g_quitStep.store(step);
}

void startQuitWatchdog() {
    quitStep("finishing the last frame");
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(kQuitGraceSeconds));
        const char* step = g_quitStep.load();
        const char* module = g_quitModule.load();
        std::fprintf(stderr, "[kke][warning]: quitting took longer than %d s, stuck while %s%s%s; ending the process (please report this)\n",
                     kQuitGraceSeconds, step ? step : "?", module ? " " : "", module ? module : "");
        std::fflush(stderr);
        std::_Exit(0);
    }).detach();
}

} // namespace

Application::~Application() {
    InputDevices::finishEarly(); // run() never ran: the worker must not outlive the window
    if (!g_quitStep.load()) startQuitWatchdog(); // run() never ran, or threw
    quitStep("waiting for the GPU");
    // A real, validation-layer-confirmed bug this fixes: without this
    // wait, a module's shutdown() (called below) could destroy Vulkan
    // resources — buffers, pipelines — while the GPU was still
    // executing the last frame's command buffer that referenced them.
    // Renderer's own destructor already calls waitDeviceIdle(), but
    // that only runs *after* this whole destructor body finishes and
    // Application's members get torn down in reverse declaration
    // order — by then, every module's shutdown() has already run and
    // already destroyed things, too late for that wait to help.
    // Confirmed via real Vulkan validation errors during a live
    // kke_demo shutdown ("vkDestroyBuffer(): can't be called on
    // VkBuffer ... that is currently in use by VkCommandBuffer"),
    // found specifically because this session installed real
    // validation layers for the first time — this exact bug had
    // presumably always been there, just never visible before (it
    // never actually crashed, only mildly corrupted GPU-side state
    // that happened not to matter for a process about to exit anyway).
    if (m_renderer) {
        waitDeviceIdle(m_renderer->device().device());
    }

    // Shut down in reverse dependency order: a module that depends on
    // another should tear itself down first, while what it depends on is
    // still alive to be torn down safely after. Faulted modules are
    // skipped entirely — see safeInvoke()'s comment on why even
    // shutdown() isn't trusted once a module has already thrown.
    for (auto it = m_initOrder.rbegin(); it != m_initOrder.rend(); ++it) {
        if (m_faultedModules.count(*it)) continue;
        quitStep("shutting down", (*it)->name());
        safeInvoke(*it, "shutdown", [&] { (*it)->shutdown(); });
    }
    quitStep("freeing the engine's descriptor pools");
    // What modules retired to the renderer goes now: its own destructor runs
    // after m_gpu is gone (declared later), and a retired object may use it.
    if (m_renderer) m_renderer->releaseRetired();

    // The shadow map descriptor infrastructure created in the
    // constructor above -- destroyed here, after every module's own
    // shutdown() (which might reference m_shadowMapDescriptorSet via
    // RenderContext during its own teardown) but safely, since the
    // waitDeviceIdle() at the top of this destructor already
    // guarantees nothing is still using it on the GPU by this point.
    if (m_renderer) {
        m_shadowMapLayout.reset();
        removeFrameCompute(m_textureStreamer.get());
        m_textureStreamer.reset();
        m_textureCache.clear();
        m_materialTextureLayout.reset();
    }

    // All of the run, loading and later: an effect or weapon first seen
    // mid-game builds its pipeline then, the stutter the cache removes.
    {
        pipelinecache::save();
        const pipelinecache::Stats ps = pipelinecache::stats();
        log::get("PipelineCache")->info("{} pipelines built this run in {:.0f} ms", ps.built, ps.buildMs);
    }
    quitStep("flushing the log");
    log::shutdown(); // flush the async queue before the process exits

    // The modules' destructors (worker threads join here: physics, skinning,
    // networking, audio), one at a time so a stuck one is named; then the
    // members below (the renderer, then the window and SDL).
    for (auto& m : m_modules) {
        quitStep("destroying", m->name());
        m.reset();
    }
    m_modules.clear();
    quitStep("closing the renderer, the window and SDL");
}

// The one place a Module's own code can hand control back to the engine
// mid-lifecycle-call — and therefore the one place a bug in a module
// (an uncaught exception, or something that isn't even a C++ exception)
// shouldn't be allowed to take the whole engine down with it. A module
// that throws here is: logged clearly (module name, which lifecycle
// stage, the actual message) via the same spdlog-based logger every
// other module uses; recorded in m_brokenModuleInfos for
// DebugControlModule's "emergency window" to display; and added to
// m_faultedModules, meaning it is NEVER CALLED AGAIN for the rest of
// this session — not update(), not render(), not even shutdown() when
// the Application itself is torn down. That last part is a deliberate
// choice: a module that has already misbehaved once is not a module
// whose cleanup code should be trusted either. Everything ELSE keeps
// running exactly as if this one module didn't exist.
uint32_t Application::gpuZoneId(const char* pass) {
    auto [it, added] = m_gpuPassIds.try_emplace(pass, 0u);
    if (added) it->second = Profiler::get().intern(std::string("gpu: ") + pass);
    return it->second;
}

namespace {
// The module calls that record GPU commands into the frame.
bool isGpuStage(const char* stage) {
    // Not renderShadow: it runs once per cascade and per point face, and the "sun shadows" and
    // "point shadows" pass zones already time it.
    static constexpr const char* kStages[] = { "compute", "computeEveryFrame", "prepass", "render", "renderTranslucent", "renderOverlay" };
    for (const char* s : kStages)
        if (std::strcmp(s, stage) == 0) return true;
    return false;
}

// A short name for an SDL event type, for the benchmark's hitch causes:
// the family and the number ("joystick event 0x602").
std::string sdlEventKind(uint32_t type) {
    const char* family = type >= SDL_EVENT_USER                ? "user"
                         : type >= SDL_EVENT_CAMERA_DEVICE_ADDED ? "camera"
                         : type >= SDL_EVENT_PEN_PROXIMITY_IN   ? "pen"
                         : type >= SDL_EVENT_SENSOR_UPDATE      ? "sensor"
                         : type >= SDL_EVENT_AUDIO_DEVICE_ADDED ? "audio"
                         : type >= SDL_EVENT_DROP_FILE          ? "drop"
                         : type >= SDL_EVENT_CLIPBOARD_UPDATE   ? "clipboard"
                         : type >= SDL_EVENT_FINGER_DOWN        ? "touch"
                         : type >= SDL_EVENT_GAMEPAD_AXIS_MOTION ? "gamepad"
                         : type >= SDL_EVENT_JOYSTICK_AXIS_MOTION ? "joystick"
                         : type >= SDL_EVENT_MOUSE_MOTION       ? "mouse"
                         : type >= SDL_EVENT_KEY_DOWN           ? "keyboard"
                         : type >= SDL_EVENT_WINDOW_FIRST       ? "window"
                         : type >= SDL_EVENT_DISPLAY_FIRST      ? "display"
                                                                : "app";
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s event 0x%x", family, static_cast<unsigned>(type));
    return buf;
}

// The most GPU passes a frame hands to the benchmark report (the renderer times at most 384 zones).
constexpr size_t kMaxBenchGpuPasses = 64;

// Times an engine part of the frame that isn't a module call (the sky, the
// light probes, the ray scene, ...), the way safeInvoke times a module
// call: the Performance panel's table, a capture's zone and the benchmark
// report's `sections` (docs/PROFILING.md "Ranking"). Two clock reads.
// Use it only round work with no module calls inside, so no time is
// counted twice.
class EngineSection {
public:
    EngineSection(uint32_t zone, const char* name, BenchRecorder* bench)
        : m_zone(zone), m_name(name), m_bench(bench), m_start(std::chrono::steady_clock::now()) {}
    ~EngineSection() {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
        Profiler::get().addModuleTime(m_zone, ms);
        if (m_bench) m_bench->addSection(m_name, ms);
    }
    EngineSection(const EngineSection&) = delete;
    EngineSection& operator=(const EngineSection&) = delete;

private:
    uint32_t m_zone;
    const char* m_name;
    BenchRecorder* m_bench;
    std::chrono::steady_clock::time_point m_start;
};
} // namespace

// `name` is a string literal, interned once; shown as "engine: <name>".
#define KKE_ENGINE_SECTION(name)                                                                                                            \
    static const uint32_t KKE_PROFILE_CONCAT(kkeSectionId_, __LINE__) = ::kke::Profiler::get().intern("engine: " name);                \
    const EngineSection KKE_PROFILE_CONCAT(kkeSection_, __LINE__)(KKE_PROFILE_CONCAT(kkeSectionId_, __LINE__), name, m_bench.get())

void Application::safeInvoke(Module* m, const char* stage, const std::function<void()>& fn) {
    if (m_faultedModules.count(m)) return;
    // What this module makes now (particle pools, effect libraries) is listed under its name in the editor.
    const editor::watch::OwnerScope owner(dev::kEnabled ? m->name() : nullptr);
    const bool timed = m_bench && !m_benchModuleIndex.empty();
    // Every module call is timed, always: the Performance panel's per-module
    // table and a capture's zones come from this (kke/Profiler.h).
    const auto started = std::chrono::steady_clock::now();
    const size_t brokenBefore = m_brokenModuleInfos.size();
    Profiler& profiler = Profiler::get();
    const uint32_t zoneId = profiler.moduleZone(m->name(), stage);
    // The calls that record GPU commands are timed on the GPU too ("gpu: Water.render").
    int gpuZone = -1;
    if (m_renderer && isGpuStage(stage)) {
        auto [it, added] = m_gpuZoneIds.try_emplace(zoneId, 0u);
        if (added) it->second = profiler.intern("gpu: " + profiler.name(zoneId));
        gpuZone = m_renderer->beginGpuZone(it->second);
    }
    const bool countAllocs = alloc::tracking();
    const alloc::Counts allocsBefore = countAllocs ? alloc::thisThread() : alloc::Counts{};
    [[maybe_unused]] Profiler::TracyZone tracyZone{};
    if constexpr (Profiler::kTracy) tracyZone = profiler.tracyBegin(zoneId);

    try {
        fn();
    } catch (const EngineError& e) {
        // The rich path: a module threw something that already carries a
        // plain-language message, source, and (usually) a file/line —
        // see EngineError.h. Nothing to guess here; just record what it
        // told us.
        m_faultedModules.insert(m);
        BrokenModuleInfo info;
        info.moduleName = m->name();
        info.stage = stage;
        info.friendlyMessage = e.friendlyMessage();
        info.technicalMessage = e.what();
        info.source = e.source();
        info.file = e.file();
        info.line = e.line();
        m_brokenModuleInfos.push_back(info);

        auto logger = log::get(m->name());
        if (e.hasLocation()) {
            logger->error("disabled for the rest of this session after throwing during {}() at {}:{} — {}",
                           stage, e.file(), e.line(), e.friendlyMessage());
        } else {
            logger->error("disabled for the rest of this session after throwing during {}(): {}",
                           stage, e.friendlyMessage());
        }
    } catch (const std::exception& e) {
        // The plain path: whatever threw this had no way to tell us
        // anything beyond what(). friendlyMessage and technicalMessage
        // end up identical — there's no richer text to split them with —
        // and source is honestly Unknown rather than guessed at.
        m_faultedModules.insert(m);
        m_brokenModuleInfos.push_back({ m->name(), stage, e.what(), e.what(), ErrorSource::Unknown, "", 0 });
        log::get(m->name())->error("disabled for the rest of this session after throwing during {}(): {}", stage, e.what());
    } catch (...) {
        m_faultedModules.insert(m);
        const char* message = "threw something that isn't a std::exception — no message available";
        m_brokenModuleInfos.push_back({ m->name(), stage, message, message, ErrorSource::Unknown, "", 0 });
        log::get(m->name())->error("disabled for the rest of this session after throwing a non-standard exception during {}()", stage);
    }
    if constexpr (Profiler::kTracy) profiler.tracyEnd(tracyZone);
    if (gpuZone >= 0) m_renderer->endGpuZone(gpuZone);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    profiler.addModuleTime(zoneId, ms);
    if (countAllocs) {
        const alloc::Counts after = alloc::thisThread();
        if (after.count != allocsBefore.count) profiler.addModuleAllocations(zoneId, after.count - allocsBefore.count, after.bytes - allocsBefore.bytes);
    }
    if (timed) {
        if (auto it = m_benchModuleIndex.find(m); it != m_benchModuleIndex.end()) m_bench->addModule(it->second, stage, ms);
        if (m_brokenModuleInfos.size() > brokenBefore)
            m_bench->addEvent(std::string("module ") + m->name() + " disabled in " + std::string(stage) + "(): " + m_brokenModuleInfos.back().friendlyMessage);
    }
}

void Application::writeShadowMapDescriptor() {
    const auto tex = [](VkImageView view, VkSampler sampler) {
        return rhi::TextureRef{ rhi::VulkanCommandList::toHandle(view), rhi::VulkanCommandList::toHandle(sampler) };
    };
    const rhi::BindingWrite writes[2] = { { .binding = 0, .texture = tex(m_shadowMap->imageView(), m_shadowMap->sampler()) },
                                          { .binding = 1, .texture = tex(m_pointShadowMap->imageView(), m_pointShadowMap->sampler()) } };
    m_gpu->writeBindGroup(rhi::VulkanCommandList::group(m_shadowMapDescriptorSet), *m_shadowMapLayout, writes);
}

void Application::resolveInitOrder() {
    if (m_glFrame) {
        // The GL tier runs the modules that draw there, and those whose
        // required modules all stay; the rest are kept (the game may hold
        // them) but never started or called.
        std::string leftOut;
        for (bool changed = true; changed;) {
            changed = false;
            for (auto it = m_modules.begin(); it != m_modules.end();) {
                bool keep = (*it)->drawsOnGlTier();
                for (const auto& dep : (*it)->dependencies()) {
                    if (!keep || !dep.required) continue;
                    bool present = false;
                    for (const auto& other : m_modules) {
                        const Module& o = *other;
                        present = present || std::type_index(typeid(o)) == dep.type;
                    }
                    keep = present;
                }
                if (keep) {
                    ++it;
                    continue;
                }
                leftOut += (leftOut.empty() ? "" : ", ") + std::string((*it)->name());
                m_glLeftOut.push_back(std::move(*it));
                it = m_modules.erase(it);
                changed = true;
            }
        }
        if (!leftOut.empty()) log::get("Application")->info("GL tier: left out {}", leftOut);
    }
    m_moduleByType.clear();
    for (auto& m : m_modules) {
        // typeid(*m) resolves through the vtable to the concrete type, so
        // this map key is the module's real type regardless of how it's
        // stored (unique_ptr<Module>).
        const Module& module = *m; // named first: typeid of an expression with a call is flagged by clang
        m_moduleByType[std::type_index(typeid(module))] = m.get();
    }

    std::unordered_map<Module*, std::vector<Module*>> dependents; // dependency -> [modules that need it]
    std::unordered_map<Module*, int> inDegree;
    for (auto& m : m_modules) inDegree[m.get()] = 0;

    for (auto& m : m_modules) {
        for (const auto& dep : m->dependencies()) {
            auto it = m_moduleByType.find(dep.type);
            if (it == m_moduleByType.end()) {
                if (dep.required) {
                    throw std::runtime_error(
                        std::string("Module '") + m->name() + "' requires a module of type '" +
                        dep.type.name() + "'" +
                        (std::string(dep.reason).empty() ? "" : (std::string(" (") + dep.reason + ")")) +
                        ", but it wasn't added to the Application.");
                }
                continue; // optional and absent — fine, the module must handle getModule<T>()==nullptr itself
            }
            dependents[it->second].push_back(m.get());
            inDegree[m.get()]++;
        }
    }

    // Kahn's algorithm: dependencies before dependents.
    std::queue<Module*> ready;
    for (auto& m : m_modules) {
        if (inDegree[m.get()] == 0) ready.push(m.get());
    }

    m_initOrder.clear();
    while (!ready.empty()) {
        Module* n = ready.front();
        ready.pop();
        m_initOrder.push_back(n);
        for (Module* dependent : dependents[n]) {
            if (--inDegree[dependent] == 0) ready.push(dependent);
        }
    }

    if (m_initOrder.size() != m_modules.size()) {
        throw std::runtime_error("Circular module dependency detected — check dependencies() on your modules.");
    }
}

// What a press during the intro/load screen leaves for later (task 218-7): the press itself skips the intro, but
// its motion and release would reach the menu as the end of a press it never saw begin.
void Application::noteIntroEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_FINGER_DOWN) m_introFingers.push_back(static_cast<uint64_t>(e.tfinger.fingerID));
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) m_introMouse = true;
    else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) m_introKeys.push_back(e.key.key);
}

// True for those: dropped by the event loop. The release ends the bookkeeping.
bool Application::introLeftover(const SDL_Event& e) {
    if (m_introFingers.empty() && !m_introMouse && m_introKeys.empty()) return false;
    switch (e.type) {
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        const auto it = std::find(m_introFingers.begin(), m_introFingers.end(), static_cast<uint64_t>(e.tfinger.fingerID));
        if (it == m_introFingers.end()) return false;
        if (e.type != SDL_EVENT_FINGER_MOTION) m_introFingers.erase(it);
        return true;
    }
    case SDL_EVENT_MOUSE_MOTION: return m_introMouse && (e.motion.state != 0);
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (!m_introMouse) return false;
        m_introMouse = false;
        return true;
    case SDL_EVENT_KEY_UP: {
        const auto it = std::find(m_introKeys.begin(), m_introKeys.end(), e.key.key);
        if (it == m_introKeys.end()) return false;
        m_introKeys.erase(it);
        return true;
    }
    default: return false;
    }
}

void Application::playIntro() {
    if (dev::flag("KKE_SKIP_INTRO")) return;
    std::unique_ptr<LogoIntro> intro;
    try {
        intro = std::make_unique<LogoIntro>(*this);
        markStart("logo made");
    } catch (const std::exception& e) {
        // A missing shader or a driver quirk must never stop the game itself.
        log::get("Intro")->error("intro skipped: {}", e.what());
        return;
    }
    // KKE_INTRO_AT=<seconds>: freeze the intro at that moment (screenshots).
    float freezeAt = -1.0f;
    if (const char* at = dev::env("KKE_INTRO_AT"); at && *at) freezeAt = static_cast<float>(kke::toDouble(at));

    // The intro's colours are final display colours: shown as they are.
    m_renderer->setPostParams(makePostParams(ToneMapper::None, 1.0f, ColorGrade{}));
    auto last = std::chrono::high_resolution_clock::now();
    bool playing = true, skipped = false;
    while (playing) {
        if (!m_window.pollEvents([&](const SDL_Event& e) {
                noteIntroEvent(e);
                if ((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    e.type == SDL_EVENT_FINGER_DOWN)
                    skipped = true;
            }))
            break; // closed during the intro: run() sees the same close and ends
        auto now = std::chrono::high_resolution_clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (skipped) intro->skip();
        if (freezeAt >= 0.0f) intro->setTime(std::min(freezeAt, LogoIntro::kDuration));
        else playing = intro->update(dt);
        // Drawn even on the last pass, so the finished logo stays on
        // screen while the modules below load.
        if (m_renderer->beginFrame()) {
            m_renderer->beginRenderPass();
            m_commandList.reset(m_renderer->currentCommandBuffer());
            intro->render(m_commandList);
            m_renderer->endFrame();
            noteFirstPicture();
        }
        if (m_frameRateLimit > 0.0f)
            std::this_thread::sleep_until(now + std::chrono::duration<double>(1.0 / static_cast<double>(m_frameRateLimit)));
    }
    waitDeviceIdle(device().device());
    intro->skip();
    m_loadIntro = std::move(intro); // its last frame stays up as the load screen (startLoadScreen)
}

// The load screen (task 217): the finished logo and a bar, redrawn between
// the modules' init() and from reportLoading(), so a long start never
// looks like a frozen window (Kees cancelled starts that only needed time).
void Application::startLoadScreen() {
    const char* env = dev::env("KKE_LOAD_SCREEN");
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
    std::string title = SDL_GetWindowTitle(m_window.handle()) ? SDL_GetWindowTitle(m_window.handle()) : "game";
    for (char& c : title)
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    if (const std::string dir = platform::userCacheDir(); !dir.empty())
        m_loadTimesPath = (std::filesystem::path(dir) / "kk-engine" / "load-times" / (title + ".txt")).string();
    std::map<std::string, double> last;
    if (!m_loadTimesPath.empty())
        if (std::ifstream f(m_loadTimesPath); f) last = LoadProgress::load(std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()));
    m_loadProgress.begin(names, last);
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
    // The window answers (moving it, closing it: a close is kept and ends the game once loaded).
    m_window.pollEvents([this](const SDL_Event& e) { noteIntroEvent(e); });
    m_loadIntro->setLoadBar(m_loadProgress.shown(dt), m_loadClock);
    if (m_renderer->beginFrame()) {
        m_renderer->beginRenderPass();
        m_commandList.reset(m_renderer->currentCommandBuffer());
        m_loadIntro->render(m_commandList);
        m_renderer->endFrame();
        noteFirstPicture();
    }
}

void Application::reportLoading(float fraction, const std::string& what) {
    if (!m_loadIntro) return;
    m_loadProgress.sub(fraction, what);
    drawLoadFrame(false);
}

void Application::endLoadScreen() {
    if (!m_loadIntro) return;
    m_loadProgress.step(m_loadProgress.steps() ? m_loadProgress.steps() - 1 : 0);
    m_loadProgress.sub(1.0f);
    drawLoadFrame(true);
    if (!m_loadTimesPath.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(m_loadTimesPath).parent_path(), ec);
        if (std::ofstream f(m_loadTimesPath); f) f << LoadProgress::save(m_loadProgress.measured());
    }
    waitDeviceIdle(device().device());
    m_loadIntro.reset();
}

void Application::showLoadScreen(const std::string& what) {
    if (m_loadIntro) return;
    const char* env = dev::env("KKE_LOAD_SCREEN");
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

bool Application::setMood(const std::string& nameOrPath, std::string* error) {
    return loadMoodFor(nameOrPath, MoodAsker::Game, error);
}

bool Application::pickMood(const std::string& nameOrPath, std::string* error) {
    return loadMoodFor(nameOrPath, MoodAsker::Tool, error);
}

bool Application::loadMoodFor(const std::string& nameOrPath, MoodAsker from, std::string* error) {
    const std::string name = moodToLoad(nameOrPath, from, m_moodOverride);
    if (name.empty()) return true; // the game asked, KKE_MOOD wins (applied in run())
    std::string err;
    std::optional<Mood> mood = loadMood(name, &err);
    if (!mood) {
        log::get("Application")->warn("{}", err);
        if (error) *error = err;
        return false;
    }
    mood->applyTo(m_lighting);
    *m_mood = std::move(*mood);
    log::get("Application")->info("mood '{}' ({})", m_mood->name, m_mood->file.generic_string());
    return true;
}

void Application::setMoodValues(const Mood& mood) {
    *m_mood = mood;
    m_mood->applyTo(m_lighting);
}

struct Application::BenchShots {
    std::vector<BenchRecorder::ShotRequest> requests; // index = capture tag
    // The newest picture of each kind, in the order kinds first appeared.
    std::vector<std::pair<BenchRecorder::ShotRequest, Renderer::FrameCapture>> latest;
    void keep(uint64_t tag, Renderer::FrameCapture&& capture) {
        if (tag >= requests.size()) return;
        const BenchRecorder::ShotRequest& r = requests[tag];
        for (auto& [req, cap] : latest) {
            if (req.kind == r.kind) {
                // Captures arrive in request order, so this one is newer.
                req = r;
                cap = std::move(capture);
                return;
            }
        }
        latest.emplace_back(r, std::move(capture));
    }
};

struct Application::CloudNoiseJob {
    std::chrono::steady_clock::time_point asked;
    double madeMs = 0.0; // written by the worker before the future is ready
    std::future<CloudNoiseData> data;
};

struct Application::Harness {
    static constexpr uint64_t kTag = 1ull << 62; // capture tags that are ours, not the benchmark's
    std::optional<float> fixedDt;
    std::string recordPath;
    harness::InputTape tape;     // being recorded
    harness::InputTape playback; // being played
    bool recording = false, playing = false;
    std::vector<harness::ShotPlan> shots;
    size_t nextShot = 0;
    size_t handedShots = 0; // pictures given to the writer (the quit waits for these, not for the files: the same frame count every run)
    std::unique_ptr<harness::ShotWriter> writer; // KKE_SHOTS: packs the PNG files (KKE_SHOT_THREADS)
    // What the frame-rate readout shows in a recording, summed from frame kSettleFrames on for the closing log line.
    static constexpr uint64_t kSettleFrames = 120;
    double pendingSaving = 0.0; // spent on pictures since the loop last read its clock
    double loopSeconds = 0.0, savingSeconds = 0.0;
    uint64_t loopFrames = 0;
    uint64_t quitAt = 0;
    uint64_t frame = 0; // frames run so far (the one running now)

    static std::unique_ptr<Harness> fromEnvironment() {
        auto logger = log::get("TestHarness");
        auto h = std::make_unique<Harness>();
        bool any = false;
        if (const char* v = dev::env("KKE_FIXED_DT"); v && *v) {
            h->fixedDt = harness::parseFixedDt(v);
            if (const std::optional<float> dt = h->fixedDt) logger->info("fixed frame time {:.6f} s", *dt);
            else logger->error("KKE_FIXED_DT='{}': expected frames a second (60) or seconds (0.0166)", v);
            any = true;
        }
        if (const char* v = dev::env("KKE_INPUT_RECORD"); v && *v) {
            h->recordPath = v;
            h->recording = any = true;
            logger->info("recording input to {}", v);
        }
        if (const char* v = dev::env("KKE_INPUT_PLAYBACK"); v && *v) {
            std::string error;
            if (h->playback.load(v, &error)) {
                h->playing = true;
                logger->info("playing input from {}: {} event(s) up to frame {}", v, h->playback.events().size(), h->playback.lastFrame());
            } else {
                logger->error("KKE_INPUT_PLAYBACK: {}", error);
            }
            any = true;
        }
        if (const char* v = dev::env("KKE_SHOTS"); v && *v) {
            std::string error;
            const std::optional<std::string> spec = harness::shotSpecFrom(v, &error); // "@file": the list in a file (task 122e)
            if (auto plan = spec ? harness::parseShotPlan(*spec, &error) : std::nullopt) h->shots = std::move(*plan);
            else logger->error("KKE_SHOTS: {}", error);
            int threads = harness::ShotWriter::defaultThreads(std::thread::hardware_concurrency());
            if (const char* t = dev::env("KKE_SHOT_THREADS"); t && *t) threads = kke::toInt(t);
            h->writer = std::make_unique<harness::ShotWriter>(threads);
            any = true;
        }
        if (const char* v = dev::env("KKE_QUIT_AT_FRAME"); v && *v) {
            h->quitAt = std::strtoull(v, nullptr, 10);
            any = true;
        }
        return any ? std::move(h) : nullptr;
    }

    // Pushes this frame's recorded events into SDL's queue: the next poll reads them.
    void pushDue(SDL_Window* window) {
        if (!playing) return;
        const SDL_WindowID id = SDL_GetWindowID(window);
        for (harness::TapeEvent* t : playback.due(frame)) {
            harness::pushTapeEvent(t->event, id);
            // The real pointer follows the tape: code that asks SDL where the mouse is
            // (ImGui does every frame no button is held) then agrees with it. The
            // warp's own motion event is real input, dropped while the tape plays.
            if (t->event.type == SDL_EVENT_MOUSE_MOTION) SDL_WarpMouseInWindow(window, t->event.motion.x, t->event.motion.y);
        }
    }

    void save(Renderer::FrameCapture&& c) {
        const size_t index = static_cast<size_t>(c.tag & ~kTag);
        if (index >= shots.size() || !writer) return;
        writer->write({ shots[index].frame, shots[index].path, c.width, c.height, std::move(c.rgba), std::move(c.rgb16) });
        ++handedShots;
    }

    // One frame of the loop took `seconds`, `saving` of them for the recording's pictures.
    void count(double seconds) {
        const double saving = std::exchange(pendingSaving, 0.0);
        if (shots.empty() || frame < kSettleFrames) return;
        loopSeconds += seconds;
        savingSeconds += std::min(saving, seconds);
        ++loopFrames;
    }
};

bool Application::claimReplay(const std::string& key, const std::string& value) { return m_replay->claim(key, value); }

bool Application::playReplay(const std::string& path, std::string* error) {
    Replay r;
    if (!r.load(path, error)) return false;
    m_replay->playbackPath = path;
    if (!r.game.empty() && r.game != m_title) log::get("Replay")->warn("{} was recorded in '{}', this is '{}'", path, r.game, m_title);
    setSessionSeed(r.seed); // before the modules start: Lua and every Rng derive from it
    m_replay->playback = std::move(r);
    m_replay->check = ReplayCheck(m_replay->playback);
    m_replay->indexData();
    m_replay->playing = true;
    log::get("Replay")->info("playing {}: {} frame(s), {:.1f} s, seed {}", path, m_replay->playback.dts.size(), m_replay->playback.seconds(),
                             m_replay->playback.seed);
    return true;
}

bool Application::saveReplay(const std::string& path) const {
    Replay r = m_replay->recording;
    r.seed = sessionSeed();
    r.game = m_title;
    const bool ok = r.save(path);
    if (ok) log::get("Replay")->info("saved {}: {} frame(s), {:.1f} s", path, r.dts.size(), r.seconds());
    else log::get("Replay")->error("can't write {}", path);
    return ok;
}

std::string Application::replayText() const {
    Replay r = m_replay->recording;
    r.seed = sessionSeed();
    r.game = m_title;
    return r.serialize();
}

void Application::setRecordReplay(bool on) {
    m_replay->record = on;
    if (!on) {
        m_replay->recording.dts.clear();
        m_replay->recording.cutTicks.clear();
        m_replay->recording.checks.clear();
        m_replay->recording.claims.clear();
        m_replay->recording.data.clear();
        m_replay->recording.tape = harness::InputTape{};
    }
}

double Application::replayTime() const { return m_replay->time; }

bool Application::recordingReplayData() const { return m_replay->record; }

void Application::recordReplayData(const std::string& stream, const std::string& line) { m_replay->recordData(stream, line); }

bool Application::replayHasData(const std::string& stream) const {
    return m_replay->playing && m_replay->dataIndex.find(stream) != m_replay->dataIndex.end();
}

const std::string* Application::replayData(const std::string& stream) const {
    const Replay::DataLine* d = m_replay->dueData(stream);
    return d ? &d->text : nullptr;
}

void Application::takeReplayData(const std::string& stream) {
    const Replay::DataLine* d = m_replay->dueData(stream);
    if (!d) return;
    m_replay->recordData(stream, d->text);
    ++m_replay->dataNext[stream];
}

const Application::ReplayDivergence* Application::replayDivergence() const {
    const std::optional<ReplayDivergence>& divergence = m_replay->divergence;
    return divergence ? &*divergence : nullptr;
}

bool Application::replaying() const { return m_replay->playing; }

bool Application::inputTapePlaying() const { return m_replay->playing || (m_harness && m_harness->playing); }

bool Application::inputTapeRecording() const { return m_replay->record || (m_harness && m_harness->recording); }

void Application::recordInputEvent(const SDL_Event& e) {
    if (m_harness && m_harness->recording) m_harness->tape.record(m_harness->frame, e);
    if (m_replay->record) m_replay->recording.tape.record(m_replay->frame, e);
}

uint64_t Application::replayFrame() const { return m_replay->frame; }

void Application::startBenchmark(const BenchOptions& options) {
    m_bench = std::make_unique<BenchRecorder>(options);
    if (options.screenshots && m_renderer) {
        m_benchShots = std::make_unique<BenchShots>();
        m_renderer->enableCapture();
    } else if (options.screenshots) {
        log::get("Benchmark")->warn("benchmark: no screenshots on the GL tier (frame times only)");
    }
    log::get("Benchmark")->info("benchmark: {:.0f} s warm-up, then {:.0f} s measured{}", options.warmup, options.seconds,
                                options.uncapped ? ", uncapped (no vsync, no frame cap)" : "");
}

void Application::writeBenchmarkReport() {
    auto logger = log::get("Benchmark");
    const BenchOptions& o = m_bench->options();
    std::string name = o.name;
    if (name.empty()) {
        for (char c : m_title) name += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '_';
        name += "_" + timestampForFileName();
    }
    auto fromUtf8 = [](const std::string& u) { return std::filesystem::path(std::u8string(u.begin(), u.end())); };
    auto toUtf8 = [](const std::filesystem::path& p) {
        const std::u8string u = p.u8string();
        return std::string(u.begin(), u.end());
    };
    const std::filesystem::path dir = o.dir.empty() ? std::filesystem::path("benchmark") : fromUtf8(o.dir);
    std::vector<std::pair<std::string, std::string>> config;
    config.emplace_back("game", m_title);
    if (const char* item = SDL_getenv("KKE_BENCH_ITEM"); item && *item) config.emplace_back("suite_item", item);
    if (m_renderer) {
        const VkExtent2D extent = m_renderer->renderExtent();
        config.emplace_back("render_resolution", std::to_string(extent.width) + "x" + std::to_string(extent.height));
        config.emplace_back("render_scale", std::to_string(m_budget.renderScale).substr(0, 4));
        config.emplace_back("msaa", std::to_string(m_renderer->msaaSamples()));
        config.emplace_back("vsync", m_renderer->vsync() ? "on" : "off");
    } else if (m_glFrame) { // the GL tier: no Vulkan renderer, the window's size
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(m_window.handle(), &w, &h);
        const rhi::GlDevice::Caps& caps = m_glFrame->device().caps();
        config.emplace_back("renderer", "gl: " + caps.version + " on " + caps.renderer);
        config.emplace_back("render_resolution", std::to_string(w) + "x" + std::to_string(h));
    }
    config.emplace_back("frame_cap", m_frameRateLimit > 0.0f ? std::to_string(static_cast<int>(m_frameRateLimit)) : "none");
    config.emplace_back("worker_threads", std::to_string(m_budget.workerThreads));
    config.emplace_back("fixed_update_hz", std::to_string(static_cast<int>(std::lround(1.0f / m_fixedDt))));
    config.emplace_back("mood", m_mood->name.empty() ? "none" : m_mood->name);
    std::vector<std::string> broken;
    broken.reserve(m_brokenModuleInfos.size());
    for (const BrokenModuleInfo& b : m_brokenModuleInfos)
        broken.push_back(b.moduleName + " " + b.stage + "(): " + b.friendlyMessage +
                         (b.technicalMessage != b.friendlyMessage ? " [" + b.technicalMessage + "]" : ""));
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (m_benchShots && m_renderer) writeBenchmarkShots(dir, name);
    const nlohmann::json report = m_bench->toJson(collectSystemInfo(m_renderer ? device().physicalDevice() : nullptr), config, broken);

    const std::filesystem::path file = dir / (name + ".json");
    std::ofstream out(file, std::ios::binary);
    out << report.dump(1) << "\n";
    if (!out) {
        logger->error("benchmark: could not write {}", toUtf8(file));
        return;
    }
    const auto& sum = report["summary"];
    logger->info("benchmark: {} frames, {:.1f} fps avg, {:.1f} fps 1% low, {} hitch(es), verdict {}; report {}", sum["frames"].get<int>(),
                 sum["fps_avg"].get<double>(), sum["fps_1pct_low"].get<double>(), sum["hitches"]["count"].get<int>(),
                 sum["verdict"].get<std::string>(), toUtf8(std::filesystem::absolute(file, ec)));
}

// JPEG, quality 90: a phone's 3200x1440 PNG is ~5 MB, this ~1 MB.
void Application::writeBenchmarkShots(const std::filesystem::path& dir, const std::string& name) {
    auto logger = log::get("Benchmark");
    const std::filesystem::path shots = dir / "shots";
    std::error_code ec;
    std::filesystem::create_directories(shots, ec);
    // Pictures an earlier run under this name left behind.
    const std::string prefix = name + "_";
    for (const auto& e : std::filesystem::directory_iterator(shots, ec)) {
        const std::u8string f = e.path().filename().u8string();
        const std::string file(f.begin(), f.end());
        if (file.rfind(prefix, 0) == 0 && e.path().extension() == ".jpg") std::filesystem::remove(e.path(), ec);
    }
    if (!m_renderer->canCapture()) {
        logger->info("benchmark: no screenshots, this display's images can't be read back");
        return;
    }
    for (const auto& [req, cap] : m_benchShots->latest) {
        const std::string fileName = name + "_" + req.label + ".jpg";
        const std::filesystem::path file = shots / std::filesystem::path(std::u8string(fileName.begin(), fileName.end()));
        std::ofstream out(file, std::ios::binary);
        auto write = [](void* ctx, void* data, int size) { static_cast<std::ofstream*>(ctx)->write(static_cast<const char*>(data), size); };
        const int okEncode = stbi_write_jpg_to_func(write, &out, static_cast<int>(cap.width), static_cast<int>(cap.height), 4, cap.rgba.data(), 90);
        if (!okEncode || !out) {
            logger->error("benchmark: could not write screenshot {}", fileName);
            continue;
        }
        m_bench->shotSaved(req, "shots/" + fileName);
    }
    logger->info("benchmark: {} screenshot(s) in {}", m_benchShots->latest.size(), shots.generic_string());
}

void Application::run() {
    markStart("the game's modules made");
    // The live editor (ED2) in every game's developer build: F2 over the running game.
    if constexpr (dev::kEnabled) {
        bool have = false;
        for (const auto& m : m_modules) have = have || dynamic_cast<EditorModule*>(m.get()) != nullptr;
        if (!have) addModule<EditorModule>();
        // Pictures for the editor's asset browser (task 66): only when the editor opens at start (KKE_EDITOR=1, ./kke editor),
        // so a game run alone pays nothing for them, and only where models are drawn.
        if (const char* ed = dev::env("KKE_EDITOR"); ed && *ed == '1') {
            bool models = false, thumbs = false;
            for (const auto& m : m_modules) {
                models = models || dynamic_cast<ModelModule*>(m.get()) != nullptr;
                thumbs = thumbs || dynamic_cast<ThumbnailModule*>(m.get()) != nullptr;
            }
            if (models && !thumbs) addModule<ThumbnailModule>();
        }
        // The drone camera (task 217): F4 or Share flies a free camera in every game.
        bool drone = false;
        for (const auto& m : m_modules) drone = drone || dynamic_cast<DroneCameraModule*>(m.get()) != nullptr;
        if (!drone) addModule<DroneCameraModule>();
        // The live link (task 227): KKE_LIVE=1 lets ./kke live and AI agents talk to this run.
        if (dev::flag("KKE_LIVE")) addModule<LiveLinkModule>();
    }
    resolveInitOrder();
    // The profiler (kke/Profiler.h): this thread is "main"; a capture also
    // samples the GPU time and the memory once a frame; KKE_PROFILE=file or
    // file:frames starts one now (600 frames unless it says).
    Profiler::get().nameThisThread("main");
    {
        if (m_glFrame) {
            crash::setContext("gpu", m_glFrame->device().caps().renderer + " (" + m_glFrame->device().caps().version + ")");
        } else {
            VkPhysicalDeviceProperties gpu{};
            vkGetPhysicalDeviceProperties(device().physicalDevice(), &gpu);
            crash::setContext("gpu", gpu.deviceName);
        }
        crash::setContext("hardware tier", m_target.target->name);
        crash::setContext("backend", platform::backendName());
        std::string names;
        for (Module* m : m_initOrder) names += (names.empty() ? "" : ", ") + std::string(m->name());
        crash::setContext("modules", names);
    }
    if (!m_glFrame) Profiler::get().setCounterSource([this](Profiler& p) {
        const uint32_t gpu = p.intern("GPU frame ms"), rss = p.intern("Process memory MB"), vram = p.intern("GPU memory MB");
        if (const float g = m_renderer->lastGpuFrameTimeMs(); g >= 0.0f) p.counter(gpu, static_cast<double>(g));
        if (const double r = platform::residentMemoryMb(); r > 0.0) p.counter(rss, r);
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(device().physicalDevice(), &props);
        std::vector<VmaBudget> budgets(props.memoryHeapCount);
        vmaGetHeapBudgets(device().allocator(), budgets.data());
        double local = 0.0;
        for (uint32_t i = 0; i < props.memoryHeapCount; ++i)
            if (props.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local += static_cast<double>(budgets[i].statistics.allocationBytes);
        p.counter(vram, local / (1024.0 * 1024.0));
    });
    // Accessibility (docs/ACCESSIBILITY.md): the colour-blind correction goes
    // to the tone-map pass, and "reduce motion" turns motion blur off.
    // KKE_COLORBLIND=deuteranopia (or protanopia, tritanopia) forces a mode for a screenshot.
    auto applyAccessibility = [this] {
        const Accessibility::Options& o = Accessibility::get().options();
        std::string mode = o.colorBlind;
        float strength = o.colorBlindStrength;
        if (const char* forced = dev::env("KKE_COLORBLIND"); forced && *forced) {
            mode = forced;
            strength = 1.0f;
        }
        const auto rows = Accessibility::colorMatrixRows(mode, strength);
        m_colorRows = { rows[0], rows[1], rows[2] };
        if (!m_renderer) return; // the GL tier: read by its tone map, no motion blur
        m_renderer->setColorRows(m_colorRows);
        setMotionBlur(m_motionBlurRequested);
    };
    const char* crashTest = dev::env("KKE_TEST_CRASH");
    int crashTestFrames = 0;
    const int accessibilityListener = Accessibility::get().onChange(applyAccessibility);
    applyAccessibility();
    // KKE_PROFILE=file[:frames][@start]: a capture now, or from frame `start` (Profiler::parseEnvCapture).
    std::optional<Profiler::CaptureOptions> pendingCapture;
    uint64_t pendingCaptureFrame = 0;
    auto startEnvCapture = [](const Profiler::CaptureOptions& options) {
        std::string error;
        if (!Profiler::get().startCapture(options, &error)) log::get("Profiler")->warn("KKE_PROFILE: {}", error);
        else log::get("Profiler")->info("capturing {} frames to {}", options.frames, options.path);
    };
    if (const char* env = dev::env("KKE_PROFILE"); env && *env) {
        Profiler::CaptureOptions options;
        int startFrame = 0;
        if (!Profiler::parseEnvCapture(env, options, startFrame)) {
            log::get("Profiler")->warn("KKE_PROFILE: no file name in '{}'", env);
        } else if (startFrame > 0) {
            pendingCapture = options;
            pendingCaptureFrame = static_cast<uint64_t>(startFrame);
            log::get("Profiler")->info("will capture {} frames to {} from frame {}", options.frames, options.path, startFrame);
        } else {
            startEnvCapture(options);
        }
    }
    // A benchmark measures the game, not the logo.
    if (!m_bench)
        if (auto options = BenchRecorder::fromEnvironment()) startBenchmark(*options);
    if (m_introEnabled && !m_bench && !m_glFrame) playIntro();
    startLoadScreen();
    const auto loadStart = std::chrono::steady_clock::now();
    using BenchClock = std::chrono::steady_clock;
    auto msSince = [](BenchClock::time_point a, BenchClock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    std::vector<double> initMs;
    for (size_t step = 0; step < m_initOrder.size(); ++step) {
        Module* m = m_initOrder[step];
        m_loadProgress.step(step);
        drawLoadFrame(false);
        const auto initStart = BenchClock::now();
        // A module that throws during init() is disabled the same as any
        // other stage — see safeInvoke(). One real caveat worth stating:
        // if init() throws partway through creating GPU resources, this
        // module's own destructor (still called normally later, via
        // unique_ptr) inherits whatever half-built state it left behind.
        // Every module in this engine builds its GPU resources through
        // RAII wrappers (Buffer, Pipeline, etc.) specifically so a
        // partial init() still leaves safely-destructible state — but a
        // module that doesn't follow that pattern could still misbehave
        // on destruction. Fault isolation reduces this risk; it can't
        // eliminate it for code this engine doesn't control.
        safeInvoke(m, "init", [&] { m->init(*this); });
        initMs.push_back(msSince(initStart, BenchClock::now()));
        m_loadProgress.finished(step, initMs.back());
    }
    // Then afterInit(), once every module is there (a module that failed init() is skipped).
    for (size_t i = 0; i < m_initOrder.size(); ++i) {
        Module* m = m_initOrder[i];
        const auto afterStart = BenchClock::now();
        safeInvoke(m, "afterInit", [&] { m->afterInit(*this); });
        initMs[i] += msSince(afterStart, BenchClock::now());
        m_loadProgress.finished(i, initMs[i]);
        drawLoadFrame(false);
    }
    endLoadScreen();
    log::get("Loading")->info("started in {:.0f} ms (the modules' init and afterInit)", msSince(loadStart, BenchClock::now()));
    // KKE_REPLAY_VERIFY=verdict.json (with KKE_REPLAY): check the run instead
    // of watching it, as fast as the machine goes; the recorded time steps keep it exact.
    if (const char* verdict = dev::env("KKE_REPLAY_VERIFY"); verdict && *verdict && m_replay->playing) {
        m_replay->verifying = true;
        m_replay->verdictPath = verdict;
        setRecordReplay(false);
        ResourceBudget b = m_budget;
        b.frameRateLimit = 0.0f;
        b.backgroundFrameRate = 0.0f;
        setResourceBudget(b);
        if (m_renderer) m_renderer->setVSync(false);
        log::get("Replay")->info("verifying {}: {} frame(s), verdict to {}", m_replay->playbackPath, m_replay->playback.dts.size(), m_replay->verdictPath);
    }
    // What loading built, kept for the next start (docs/OPTIMIZATION.md #57).
    {
        pipelinecache::save();
        const pipelinecache::Stats ps = pipelinecache::stats();
        log::get("PipelineCache")->info("{} pipelines built in {:.0f} ms ({} KB cached from the last run)", ps.built, ps.buildMs,
                                        ps.loadedBytes / 1024);
        if (m_bench) {
            char line[128];
            std::snprintf(line, sizeof line, "pipelines %u built in %.0f ms, %zu KB from disk", ps.built, ps.buildMs, ps.loadedBytes / 1024);
            m_bench->addEvent(line);
        }
    }
    if (m_bench) {
        std::vector<std::string> names;
        for (Module* m : m_initOrder) {
            m_benchModuleIndex[m] = static_cast<int>(names.size());
            names.push_back(m->name());
        }
        m_bench->setModules(std::move(names), std::move(initMs));
        for (const BrokenModuleInfo& b : m_brokenModuleInfos) m_bench->addEvent("module " + b.moduleName + " disabled in " + b.stage + "()");
        if (m_bench->options().uncapped) {
            ResourceBudget b = m_budget;
            b.frameRateLimit = 0.0f;
            b.backgroundFrameRate = 0.0f;
            setResourceBudget(b);
            if (m_renderer) m_renderer->setVSync(false);
        }
    }
    // After init(): a game that picks its mood while starting up is overridden.
    if (!m_moodOverride.empty()) pickMood(m_moodOverride);
    // KKE_HIDE_UI=1: start with every module's panels hidden (clean
    // screenshots and recordings; modules that toggle panels, e.g. F1 in
    // the sandbox, can still show them).
    if (dev::flag("KKE_HIDE_UI"))
        for (Module* m : m_initOrder) m->setUiVisible(false);

    m_harness = Harness::fromEnvironment();
    if (m_harness) {
        if (!m_harness->shots.empty()) {
            if (m_renderer) {
                m_renderer->enableCapture();
                // .ppm shots keep a 10-bit swapchain's ten bits (task 133e: night videos without 8-bit steps).
                if (std::any_of(m_harness->shots.begin(), m_harness->shots.end(),
                                [](const harness::ShotPlan& p) { return harness::ShotWriter::deepPath(p.path); }))
                    m_renderer->enableDeepCapture();
            } else {
                m_glFrame->setSkyAsync(false); // the reflections in the first picture
            }
        }
        m_harness->pushDue(m_window.handle());
    }
    harness::setLiveInputBlocked(inputTapePlaying());
    m_replay->pushDue(m_window.handle());

    auto startTime = std::chrono::high_resolution_clock::now();
    auto lastFrameTime = startTime;
    float accumulator = 0.0f;
    uint64_t tickIndex = 0;
    double simTime = 0.0;
    auto tickContext = [&](float step) {
        simTime += static_cast<double>(step);
        return FixedUpdateContext{ step, tickIndex, simTime, tickSeed(sessionSeed(), tickIndex), static_cast<double>(m_now) };
    };

    const BenchClock::time_point benchLoopStart = BenchClock::now();
    BenchClock::time_point benchFrameStart{}, benchIdleEnd{}, benchLastRss{};
    bool benchCopyThisFrame = false;
    bool benchFrameOpen = false;
    // Task 159b: with a fixed time step the benchmark counts the game's seconds (BenchRecorder::beginFrame).
    double benchGameTime = 0.0;
    // The end of every frame, after either backend drew it: modules' frameEnd,
    // the frame-rate cap, the benchmark's stages, the replay and test harness.
    struct FrameEnd {
        std::chrono::high_resolution_clock::time_point now;
        uint32_t stepCap;
        BenchClock::time_point benchAfterUpdate, benchBeforeBegin, benchAfterBegin, benchBeforeEnd, benchAfterEnd;
        float gpuMs;
    };
    // Waits for the whole GPU queue (kke/QueueWait.h): those while loading don't count; in a running
    // frame each one is a stall on the CPU's clock. Each place is logged once (task 148).
    queuewait::take();
    std::vector<std::string> queueWaitPlacesLogged;
    std::vector<queuewait::Place> queueWaitsRunning; // after the first frame (which still makes things), for the line at the end
    std::vector<std::pair<uint64_t, uint64_t>> queueWaitFrames; // each running place's first and last frame
    static const uint32_t queueWaitZone = Profiler::get().intern("engine: GPU queue waits");
    auto foldQueueWaits = [&] {
        const std::vector<queuewait::Place> waits = queuewait::take();
        if (waits.empty()) return;
        double ms = 0.0;
        uint32_t count = 0;
        for (const queuewait::Place& w : waits) {
            ms += w.ms;
            count += w.count;
            if (m_replay->frame > 0) {
                auto run = std::find_if(queueWaitsRunning.begin(), queueWaitsRunning.end(), [&](const queuewait::Place& p) { return p.where == w.where; });
                if (run == queueWaitsRunning.end()) {
                    queueWaitsRunning.push_back(w);
                    queueWaitFrames.emplace_back(m_replay->frame, m_replay->frame);
                } else {
                    run->count += w.count;
                    run->ms += w.ms;
                    queueWaitFrames[static_cast<size_t>(run - queueWaitsRunning.begin())].second = m_replay->frame;
                }
            }
            if (std::find(queueWaitPlacesLogged.begin(), queueWaitPlacesLogged.end(), w.where) == queueWaitPlacesLogged.end()) {
                queueWaitPlacesLogged.push_back(w.where);
                log::get("Engine")->info("frame {} waited for the whole GPU queue at {} ({:.2f} ms): logged once per place", m_replay->frame, w.where, w.ms);
            }
        }
        Profiler::get().addModuleTime(queueWaitZone, ms);
        if (m_bench) {
            m_bench->addSection("GPU queue waits", ms);
            char line[160];
            std::snprintf(line, sizeof line, "waited for the whole GPU queue %u time(s), %.1f ms, first at %s", static_cast<unsigned>(count), ms,
                          waits.front().where.c_str());
            m_bench->addEvent(line);
        }
    };
    auto finishFrame = [&](const FrameEnd& f) {
        for (Module* m : m_initOrder) safeInvoke(m, "frameEnd", [&] { m->frameEnd(); });
        foldQueueWaits();
        // The staging buffers of the uploads the GPU has done (kke/UploadQueue.h, task 217b).
        if (!m_glFrame) device().uploads().collect();

        // In the background the governor's cap wins (a paused game in
        // another window shouldn't keep a core and the GPU busy).
        float limit = m_frameRateLimit;
        const SDL_WindowFlags flags = SDL_GetWindowFlags(m_window.handle());
        const bool background = !(flags & SDL_WINDOW_INPUT_FOCUS) || (flags & SDL_WINDOW_MINIMIZED);
        if (background && m_budget.backgroundFrameRate > 0.0f)
            limit = limit > 0.0f ? std::min(limit, m_budget.backgroundFrameRate) : m_budget.backgroundFrameRate;
        m_effectiveLimit = limit;
        if (limit > 0.0f) {
            auto frameEnd = lastFrameTime + std::chrono::duration<double>(1.0 / static_cast<double>(limit));
            std::this_thread::sleep_until(frameEnd);
        }
        if (m_bench) {
            benchIdleEnd = BenchClock::now();
            m_bench->addStage(BenchRecorder::GpuWait, msSince(f.benchBeforeBegin, f.benchAfterBegin));
            m_bench->addStage(BenchRecorder::Record, msSince(f.benchAfterUpdate, f.benchBeforeBegin) + msSince(f.benchAfterBegin, f.benchBeforeEnd));
            m_bench->addStage(BenchRecorder::Present, msSince(f.benchBeforeEnd, f.benchAfterEnd));
            m_bench->addStage(BenchRecorder::Idle, msSince(f.benchAfterEnd, benchIdleEnd));
            m_bench->setFrameInfo(static_cast<double>(f.gpuMs), static_cast<int>(m_fixedStepsLastFrame), static_cast<int>(f.stepCap));
        }
        Profiler::get().endFrame(std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - f.now).count());
        // GPU time per pass, as the timestamps that arrived this frame said (the report's gpu_passes).
        if (m_bench)
            for (const Profiler::ModuleStat& pass : Profiler::get().gpuStats(kMaxBenchGpuPasses))
                if (pass.lastMs > 0.0) m_bench->addGpuPass(pass.name, pass.lastMs);
        // KKE_TEST_CRASH=segv|abort|throw: dies on the 20th frame, to see what a crash report holds (docs/CRASH_REPORTS.md).
        if (crashTest && ++crashTestFrames == 20) {
            const std::string how = crashTest;
            if (how == "abort") std::abort();
            if (how == "throw") throw std::runtime_error("KKE_TEST_CRASH: a test exception nobody catches");
            *static_cast<volatile int*>(nullptr) = 1;
        }
        ++m_replay->frame;
        if (m_replay->playing && m_replay->frame >= m_replay->playback.dts.size() && m_replay->playback.tape.finished()) {
            m_replay->playing = false; // the player takes over
            m_replay->reachedEnd = true;
            m_replay->check.ended();
            log::get("Replay")->info("replay finished after {} frame(s)", m_replay->frame);
        }
        // Verifying: done at the end, or at the first difference (the rest can't count).
        if (m_replay->verifying && (m_replay->reachedEnd || m_replay->divergence) && !m_replay->quitPushed) {
            m_replay->quitPushed = true;
            SDL_Event quit;
            SDL_zero(quit);
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
        }
        harness::setLiveInputBlocked(inputTapePlaying()); // a replay or test tape plays: only its events count
        m_replay->pushDue(m_window.handle());
        if (m_harness) {
            ++m_harness->frame;
            m_harness->pushDue(m_window.handle());
            // Quit once the frame count is reached and the last screenshot has come back from the GPU.
            const bool shotsDone = m_harness->handedShots >= m_harness->shots.size() || m_harness->frame >= m_harness->quitAt + 10;
            if (m_harness->quitAt && m_harness->frame >= m_harness->quitAt && shotsDone) {
                SDL_Event quit;
                SDL_zero(quit);
                quit.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit);
                m_harness->quitAt = 0;
            }
        }
    };
    while (m_window.pollEvents([this](const SDL_Event& e) {
        if (m_harness && m_harness->recording) m_harness->tape.record(m_harness->frame, e);
        if (m_replay->record) m_replay->recording.tape.record(m_replay->frame, e);
        if (m_bench) {
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) m_bench->addEvent("window lost focus");
            else if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) m_bench->addEvent("window got focus back");
            else if (e.type == SDL_EVENT_WINDOW_MINIMIZED) m_bench->addEvent("window minimized");
            else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
                m_bench->addEvent("window resized to " + std::to_string(e.window.data1) + "x" + std::to_string(e.window.data2));
        }
        if (introLeftover(e)) return; // the end of the press that skipped the intro
        InputEvent in;
        const bool mapped = toInputEvent(e, in);
        m_dispatching = &e;
        if (mapped)
            for (const auto& [id, claim] : m_eventClaims)
                if (claim(in)) {
                    m_dispatching = nullptr;
                    return;
                }
        if (m_debugUi) m_debugUi->processEvent(e);
        if (mapped)
            for (Module* m : m_initOrder) safeInvoke(m, "onInput", [&] { m->onInput(in); });
        m_dispatching = nullptr;
    })) {
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrameTime).count();
        if (m_harness) m_harness->count(static_cast<double>(dt)); // before KKE_FIXED_DT replaces it
        float totalTime = std::chrono::duration<float>(now - startTime).count();
        if (m_harness && m_harness->fixedDt) { // repeatable runs: frame time from the frame count
            dt = *m_harness->fixedDt;
            totalTime = static_cast<float>(static_cast<double>(m_harness->frame) * static_cast<double>(dt));
        }
        if (m_replay->playing && m_replay->frame < m_replay->playback.dts.size()) { // a replay: the recorded time steps
            dt = m_replay->playback.dts[static_cast<size_t>(m_replay->frame)];
            totalTime = static_cast<float>(m_replay->time);
        }
        m_replay->time += static_cast<double>(dt);
        if (m_replay->record) m_replay->recording.dts.push_back(dt);
        m_now = totalTime;
        lastFrameTime = now;

        if (pendingCapture && m_replay->frame >= pendingCaptureFrame) {
            startEnvCapture(*pendingCapture);
            pendingCapture.reset();
        }
        // Benchmark: close the previous frame (its events were just
        // polled), open this one.
        const auto benchNow = BenchClock::now();
        if (m_bench) {
            if (benchFrameOpen) {
                m_bench->addStage(BenchRecorder::Events, msSince(benchIdleEnd, benchNow));
                const Window::PumpTimes& pump = m_window.pumpTimes();
                m_bench->setEventsParts({ pump.padsMs, pump.systemMs, pump.handlingMs,
                                          pump.events ? sdlEventKind(pump.slowestEventType) : std::string(), pump.slowestEventMs });
                double rss = 0.0;
                if (msSince(benchLastRss, benchNow) >= 250.0) {
                    rss = platform::residentMemoryMb();
                    benchLastRss = benchNow;
                }
                m_bench->endFrame(msSince(benchFrameStart, benchNow), rss);
                if (m_benchShots && m_renderer) {
                    for (BenchRecorder::ShotRequest& r : m_bench->takeShotRequests()) {
                        m_renderer->requestCapture(m_benchShots->requests.size());
                        m_benchShots->requests.push_back(std::move(r));
                        benchCopyThisFrame = true;
                    }
                }
                if (m_bench->done()) {
                    SDL_Event quit;
                    SDL_zero(quit);
                    quit.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&quit);
                }
            } else {
                m_bench->setLoadSeconds(std::chrono::duration<double>(benchNow - m_createdAt).count());
            }
            // KKE_FIXED_DT: every frame moves the game by the same step, so the warm-up and the measured
            // length count game seconds; a played run's clock is the wall's own (dt is the wall's step).
            const double gameStep = m_harness && m_harness->fixedDt ? static_cast<double>(dt) : 0.0;
            m_bench->beginFrame(std::chrono::duration<double>(benchNow - benchLoopStart).count(),
                                std::chrono::duration<double, std::milli>(std::chrono::system_clock::now().time_since_epoch()).count(),
                                benchGameTime, gameStep);
            benchGameTime += gameStep;
            benchFrameOpen = true;
            benchFrameStart = benchNow;
            // This frame copies a screenshot: not a measure of the game.
            if (benchCopyThisFrame) m_bench->excludeFrame();
            benchCopyThisFrame = false;
        }

        if (m_harness) {
            Harness& h = *m_harness;
            if (m_glFrame) { // read back at the end of this frame
                for (; h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame; ++h.nextShot) m_glShots.push_back(Harness::kTag | h.nextShot);
            } else {
                if (h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame && !m_renderer->canCapture())
                    log::get("TestHarness")->warn("this swapchain can't be read back: no screenshots");
                for (; h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame; ++h.nextShot)
                    if (m_renderer->canCapture()) m_renderer->requestCapture(Harness::kTag | h.nextShot);
            }
        }
        // saveScreenshot() (the live link): this frame is the picture.
        // The swapchain turns readable at the next rebuild (enableCapture): the request waits for it, a few frames at most.
        for (size_t i = 0; i < m_screenshotsWanted.size();) {
            ScreenshotRequest& r = m_screenshotsWanted[i];
            if (!m_glFrame && !m_renderer->canCapture()) {
                if (++r.waited < 30) {
                    ++i;
                    continue;
                }
                if (r.done) r.done(false, "this screen can't be read back (the surface doesn't allow copies)");
            } else {
                if (m_glFrame) m_glShots.push_back(r.tag);
                else m_renderer->requestCapture(r.tag);
                m_screenshotsTaken.push_back(std::move(r));
            }
            m_screenshotsWanted.erase(m_screenshotsWanted.begin() + static_cast<std::ptrdiff_t>(i));
        }

        // --- Pause/step: see Application.h for the full reasoning.
        // Rendering below always runs regardless of m_paused — only
        // simulation (fixedUpdate/update/compute) is gated here.
        bool advancingThisFrame = !m_paused || m_stepRequested;
        if (m_cameraSwapped) { // last frame drew from the editor's camera: gameplay gets its own back first
            m_camera = m_cameraUnderOverride;
            m_cameraSwapped = false;
        }
        joinLiveLightProbes(); // its rays read the physics world, which the steps below change
        {
            UpdateContext frameCtx{ dt, totalTime };
            for (Module* m : m_initOrder) safeInvoke(m, "frameStart", [&] { m->frameStart(frameCtx); });
        }

        uint32_t stepCap = m_maxFixedStepsPerFrame;
        if (!m_paused) {
            // Cap how much simulation time a single slow frame can inject
            // — otherwise a long stall (asset load, breakpoint) causes a
            // burst of catch-up fixed ticks that then takes even longer,
            // stalling further: the classic "spiral of death."
            // See setMaxFixedStepsPerFrame() for why this cap is small.
            accumulator = std::min(accumulator + dt, m_fixedDt * static_cast<float>(m_maxFixedStepsPerFrame));

            m_fixedStepsLastFrame = 0;
            while (accumulator >= m_fixedDt) {
                m_fixedStepsLastFrame++;
                tickIndex++;
                const auto tickStart = BenchClock::now();
                // setTimeScale(): as many ticks, each a shorter (or longer) step.
                const FixedUpdateContext fixedCtx = tickContext(m_fixedDt * m_timeScale);
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "fixedUpdate", [&] { m->fixedUpdate(fixedCtx); });
                }
                m_replay->checkState(tickIndex, m_initOrder);
                accumulator -= m_fixedDt;
                // A tick that took longer than the time it simulates can
                // never be caught up: a second one would only double this
                // frame's stall (cloth landing on a phone: two 90 ms ticks
                // in one frame). Run slow motion for this frame instead.
                // The clock decides only live; a replay repeats the recorded choice.
                const float tickCost = std::chrono::duration<float>(BenchClock::now() - tickStart).count();
                if (m_replay->cutAfter(tickIndex, tickCost > m_fixedDt && accumulator >= m_fixedDt)) {
                    accumulator = std::fmod(accumulator, m_fixedDt);
                    stepCap = m_fixedStepsLastFrame; // counts as falling behind
                    break;
                }
            }
        } else if (m_stepRequested) {
            // Single-step: exactly one fixed tick, ignoring whatever the
            // accumulator happens to hold — stepping should feel like
            // "advance by one deterministic tick," not "however much
            // wall-clock time happened to pass while paused."
            tickIndex++;
            const FixedUpdateContext fixedCtx = tickContext(m_fixedDt);
            for (Module* m : m_initOrder) {
                safeInvoke(m, "fixedUpdate", [&] { m->fixedUpdate(fixedCtx); });
            }
            m_replay->checkState(tickIndex, m_initOrder);
        }

        const auto benchAfterSimulate = BenchClock::now();
        if (advancingThisFrame) {
            // While stepping, dt itself is frozen (time isn't really
            // passing), so hand modules the fixed tick length instead of
            // a real wall-clock delta — a well-defined, reproducible
            // "one step" rather than an arbitrary tiny number.
            float effectiveDt = m_paused ? m_fixedDt : dt * m_timeScale;
            m_fixedAlpha = m_paused ? 1.0f : std::clamp(accumulator / m_fixedDt, 0.0f, 1.0f);
            UpdateContext updateCtx{ effectiveDt, totalTime, m_fixedAlpha };
            if (m_cameraDirected) m_camera = m_gameplayCamera; // last frame's cutscene shot was for that frame only
            for (Module* m : m_initOrder) {
                safeInvoke(m, "update", [&] { m->update(updateCtx); });
            }
            m_cameraDirected = false;
            if (m_cameraDirector) {
                m_gameplayCamera = m_camera;
                m_cameraDirected = m_cameraDirector(m_camera, effectiveDt);
            }
        }
        m_stepRequested = false; // consumed whether or not we were actually paused
        // The editor's free camera draws this frame (paused or not); gameplay's
        // camera is put back before the next frame's updates (setCameraOverride).
        if (m_cameraOverride && m_views.empty()) {
            m_cameraUnderOverride = m_camera;
            m_camera = *m_cameraOverride;
            m_cameraSwapped = true;
        }
        const auto benchAfterUpdate = BenchClock::now();
        if (m_bench) {
            m_bench->addStage(BenchRecorder::Simulate, msSince(benchNow, benchAfterSimulate));
            m_bench->addStage(BenchRecorder::Update, msSince(benchAfterSimulate, benchAfterUpdate));
        }

        if (m_glFrame) {
            const auto benchBeforeDraw = BenchClock::now();
            drawGlFrame(totalTime);
            const auto benchAfterDraw = BenchClock::now();
            finishFrame({ now, stepCap, benchAfterUpdate, benchBeforeDraw, benchBeforeDraw, benchBeforeDraw, benchAfterDraw, -1.0f });
            continue;
        }

        // The views drawn this frame: split screen / picture-in-picture
        // (views()), or camera() over the whole window.
        struct DrawView {
            Camera camera;
            ViewRect rect;
            glm::mat4 view, proj;
            float aspect;
            LightingBuffer* lighting;
        };
        std::array<DrawView, kMaxViews> drawViews;
        uint32_t viewCount = 0;
        // The editor's scene view (setGameArea), as the last UI frame left it.
        if (m_gameArea && m_gameArea->w >= 1.0f && m_gameArea->h >= 1.0f) {
            const ScreenRect& a = *m_gameArea;
            const int32_t x = static_cast<int32_t>(std::lround(a.x)), y = static_cast<int32_t>(std::lround(a.y));
            m_renderer->setDisplayRect(VkRect2D{ { std::max(0, x), std::max(0, y) },
                                                 { static_cast<uint32_t>(std::lround(a.w)), static_cast<uint32_t>(std::lround(a.h)) } });
        } else {
            m_renderer->setDisplayRect(std::nullopt);
        }
        const VkExtent2D sceneExtent = m_renderer->renderExtent();
        auto addView = [&](const Camera& c, const ViewRect& r) {
            DrawView& d = drawViews[viewCount];
            d.camera = c;
            d.rect = r;
            d.aspect = viewAspect(r, sceneExtent);
            d.view = glm::lookAt(c.position, c.target, c.up);
            d.proj = engineProjection(c.fovDegrees, d.aspect, c.nearPlane, c.farPlane); // Vulkan's flipped Y, tall screens
            if (viewCount == 0) {
                d.lighting = m_lightingBuffer.get();
            } else {
                while (m_viewLighting.size() < viewCount) {
                    m_viewLighting.push_back(std::make_unique<LightingBuffer>(m_renderer->device()));
                    m_viewLighting.back()->setTextureFeedback(m_textureStreamer->feedbackBuffer());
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
            if (eyeCount == 0 && viewCount < kMaxViews) addView(v.camera, v.rect);
        // FSR 2 (ENG-F14): one view, jittered in FSR 2's own pattern; it replaces TAA.
        const bool fsr2On = m_renderer->fsr2Wanted() && viewCount == 1;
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
        const bool taaOn = m_taaOn && viewCount == 1 && !fsr2On;
        if (taaOn)
            drawViews[0].proj = taaJitteredProjection(drawViews[0].proj, taaJitter(m_taaFrame++, m_taaSettings),
                                                      glm::vec2(static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height)));
        m_renderer->setTaa(taaOn);
        const glm::mat4& view = drawViews[0].view;
        const glm::mat4& proj = drawViews[0].proj;
        m_renderer->setTaaCamera(proj * view);
        m_renderer->setDofCamera(proj, dt);
        m_renderer->setOcclusionSingleView(viewCount == 1); // its depth map is the first view's

        // Cascaded shadow maps (kke::ShadowMap) from the key light (lights[0])
        // only. Each view's frustum, out to kShadowDistance, is cut into
        // ShadowMap::kCascades slices, nearest first, each drawn into its own
        // tile of the map, so near shadows are sharp and far ones still exist.
        // lightViewProjs[i] is view i's far cascade; the nearer ones are it
        // scaled and shifted (ShadowMap::cascadeScaleOffset), which is how the
        // shaders pick one. Every cascade is snapped to its own texels so
        // edges don't shimmer as the camera moves. Split screen: each view has
        // its own cascades, framed on its own camera.
        constexpr float kShadowDistance = 80.0f;
        if (m_shadowMap->setTiles(viewCount * ShadowMap::kCascades)) writeShadowMapDescriptor();
        std::array<glm::mat4, kMaxViews> lightViewProjs;
        std::array<std::array<glm::mat4, ShadowMap::kCascades>, kMaxViews> cascadeViewProjs;
        std::array<std::array<glm::vec4, ShadowMap::kCascades>, kMaxViews> cascadeScaleOffsets, cascadeTiles;
        const glm::vec3 lightDir = m_lighting.lights[0].direction;
        const uint32_t tileRes = m_shadowMap->tileResolution();
        for (uint32_t i = 0; i < viewCount; ++i) {
            const DrawView& d = drawViews[i];
            glm::vec3 forward = d.camera.target - d.camera.position;
            if (glm::dot(forward, forward) < 1e-12f) forward = glm::vec3(0.0f, 0.0f, -1.0f);
            const float tanHalfFovY = 1.0f / std::abs(d.proj[1][1]);
            const float aspect = std::abs(d.proj[1][1] / d.proj[0][0]);
            // The lens from the projection (it already handles tall screens).
            // A near plane at 0 would put every logarithmic split at 0.
            const float nearPlane = std::max(0.01f, d.camera.nearPlane);
            const auto spheres = ShadowMap::cascadeSpheres(d.camera.position, forward, tanHalfFovY, aspect, nearPlane,
                                                           std::min(d.camera.farPlane, kShadowDistance));
            const glm::vec4& far = spheres[ShadowMap::kCascades - 1];
            lightViewProjs[i] = ShadowMap::computeLightViewProj(lightDir, glm::vec3(far), far.w, tileRes);
            for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
                cascadeScaleOffsets[i][c] = c + 1 == ShadowMap::kCascades
                    ? glm::vec4(1.0f, 1.0f, 0.0f, 0.0f)
                    : ShadowMap::cascadeScaleOffset(lightViewProjs[i], lightDir, far.w, glm::vec3(spheres[c]), spheres[c].w, tileRes);
                cascadeViewProjs[i][c] = ShadowMap::cascadeViewProj(lightViewProjs[i], cascadeScaleOffsets[i][c]);
                cascadeTiles[i][c] = m_shadowMap->tileRect(i * ShadowMap::kCascades + c);
            }
        }
        const glm::mat4& lightViewProj = lightViewProjs[0];
        m_frameViews.count = viewCount;
        for (uint32_t i = 0; i < viewCount; ++i) {
            m_frameViews.viewProj[i] = drawViews[i].proj * drawViews[i].view;
            m_frameViews.proj[i] = drawViews[i].proj;
            m_frameViews.eye[i] = drawViews[i].camera.position;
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
        renderCtx.renderPass = m_renderer->renderPass();
        renderCtx.shadowMapDescriptorSet = m_shadowMapDescriptorSet;
        renderCtx.defaultMaterialTextureDescriptorSet = m_defaultTextureDescriptorSet;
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
            KKE_ENGINE_SECTION("sky prepare");
            skyEnv = &m_skyRenderer->prepare(m_lighting.sky, m_lighting.fog, m_lighting.ambientColor);
        }
        m_bakeSky = skyEnv ? skyEnv->ambient : SkySH::constant(m_lighting.ambientColor);
        {
            KKE_ENGINE_SECTION("light probes");
            autoBakeLightProbes(dt);
            stepLightProbeBake();
            stepLiveLightProbes(dt);
        }
        // Ground mist: after the modules pushed it this frame, before the lit shaders read it. It drifts with
        // the weather's wind unless the game set its own (setGroundMistWind).
        if (m_groundMist) {
            KKE_ENGINE_SECTION("ground mist");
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
        if (m_benchShots || m_harness || !m_screenshotsTaken.empty()) {
            // beginFrame() read back an earlier frame's screenshot: this
            // frame paid for the copy, so it isn't measured either.
            const auto handOver = BenchClock::now();
            std::vector<Renderer::FrameCapture> captures = m_renderer->takeCaptures();
            if (m_bench && !captures.empty()) m_bench->excludeFrame();
            for (Renderer::FrameCapture& c : captures) {
                if (c.tag & kScreenshotTag) finishScreenshot(std::move(c));
                else if (m_harness && (c.tag & Harness::kTag)) m_harness->save(std::move(c));
                else if (m_benchShots) m_benchShots->keep(c.tag, std::move(c));
            }
            // The frame-rate readout leaves the copy and the hand-over out (kke/FpsCounter.h): a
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
            if (m_skyRenderer) m_skyRenderer->recordUploads(m_renderer->currentCommandBuffer());
            // After beginFrame's fence wait: this frame slot's buffers are
            // free, while the other slot may still be drawing on the GPU.
            // Screen-space GI: last frame's result for the first view's shading
            // (one view only), its images sized for this frame first.
            const bool giOn = m_screenGiOn && viewCount == 1;
            if (giOn) {
                if (!m_screenGi) m_screenGi = std::make_unique<ScreenGiPass>(m_renderer->device());
                m_screenGi->prepare(sceneExtent);
            }
            const bool giReady = giOn && m_screenGi->ready();
            // Reflections the same way (ENG-F02).
            const bool reflOn = m_reflections != Reflections::Off && viewCount == 1;
            if (reflOn) {
                if (!m_reflectionPass) m_reflectionPass = std::make_unique<ReflectionPass>(m_renderer->device());
                m_reflectionPass->prepare(sceneExtent);
            }
            const bool reflReady = reflOn && m_reflectionPass->ready();
            // Refraction: this frame's scene before the see-through surfaces, copied mid-pass (ENG-F02 part 4).
            const bool refractOn = reflOn && !m_refractionsOff && !m_sceneCovered;
            // Task 203: the same copy for the heat haze over flames, without refraction (wantSceneBehind).
            const bool behindOn = refractOn || (!m_behindWanted.empty() && viewCount == 1 && !m_sceneCovered && !glTier() &&
                                                m_renderer->sceneDepthReadable());
            // Volumetric fog (ENG-F03): this frame's grid, lit after the shadow pass, read by this frame's shading.
            // The ground mist is drawn per pixel (lighting_ubo.glsl groundMistAlong), not in the grid, but the
            // misty air above it is the mood's fog with its light shafts: mist to draw turns the grid on too
            // (setGroundMistFogGrid(false) or KKE_MIST_FOG_GRID=0: the plain fog above it instead, cheaper).
            const bool mistOn = m_groundMist && m_groundMistAmount > 0.0f;
            const bool fogVolumeOn = (m_volumetricFogOn || (mistOn && m_groundMistFogGrid)) && viewCount == 1 && m_lighting.fog.enabled && !m_sceneCovered;
            bool cloudPassOn = false; // decided with the first view's lighting (volumetric clouds' noise ready)
            if (fogVolumeOn && !m_volumetricFog)
                m_volumetricFog = std::make_unique<VolumetricFogPass>(m_renderer->device(), m_lightingBuffer->descriptorSetLayout(),
                                                                      shadowMapSetLayout());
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
            const bool shadowRaysOn = m_shadowRays != ShadowRays::Off && viewCount == 1 && (hardwareRays || m_raysSoftware) && !m_sceneCovered;
            if (shadowRaysOn) {
                if (!m_shadowRayPass) m_shadowRayPass = std::make_unique<ShadowRayPass>(m_renderer->device(), m_raysSoftware);
                m_shadowRayPass->prepare(sceneExtent);
            }
            const bool shadowRaysReady = shadowRaysOn && m_shadowRayPass->ready();
            // Contact shadows (ENG-F16): last frame's march for this frame's shading, marched again after it.
            const Light& contactSun = m_lighting.lights[0];
            const bool contactOn = m_contactShadowsOn && viewCount == 1 && !m_sceneCovered && contactSun.enabled && contactSun.isDirectional &&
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
            const bool cullMany = viewCount == 1 && !m_clustersOff;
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
                std::unique_ptr<Buffer>& records = m_decalBuffers[frameSlot];
                if (!records)
                    records = std::make_unique<Buffer>(m_renderer->device(), DecalSet::kMax * sizeof(GpuDecal), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                       VMA_MEMORY_USAGE_CPU_TO_GPU);
                records->upload(m_decalRecords.data(), m_decalRecords.size() * sizeof(GpuDecal));
                std::vector<ClusterLightPass::GpuLight> spheres;
                spheres.reserve(m_decalSpheres.size());
                for (const glm::vec4& s : m_decalSpheres) spheres.push_back({ s, glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f) });
                m_decalCells->upload(frameSlot, spheres);
            }
            m_recordRays = shadowRaysOn || (reflOn && (m_reflections == Reflections::Kke || m_reflections == Reflections::Classic) &&
                                            hardwareRays);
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
                                                         viewCount > 1 || m_clustersOff);
                } else {
                    drawViews[i].lighting->setManyLights(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0, m_clusterGrid, glm::vec2(1.0f), false);
                }
                // Decals in the first view only for now: their cells are made for its camera.
                if (i == 0 && decalsOn && viewCount == 1)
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
                    cloudPassOn = viewCount == 1 && m_cloudNoise && !m_cloudsFullRes && !m_sceneCovered && m_lighting.sky.kind == Sky::Kind::Gradient &&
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
                // The living sky: twinkle and meteors run on the frame clock (fixed under KKE_FIXED_DT and in
                // replays), wrapped every hour so the shader's sines stay precise.
                drawViews[i].lighting->setSky(drawnSkyLife(m_lighting.life, m_skyQuality), std::fmod(m_now, 3600.0f));
                drawViews[i].lighting->setEnvironmentMap(m_skyRenderer ? m_skyRenderer->reflections() : nullptr,
                                                         m_skyRenderer ? m_skyRenderer->reflectionLevels() : 0);
                drawViews[i].lighting->update(m_lighting, drawViews[i].camera.position, lightViewProjs[i],
                                              drawViews[i].proj * drawViews[i].view, skyEnv,
                                              cascadeTiles[i].data(), cascadeScaleOffsets[i].data(),
                                              anyPointShadow ? pointViewProjs.data() : nullptr, pointTiles.data());
            }
            passSetup.reset();
            {
                KKE_ENGINE_SECTION("developer UI");
                const VkExtent2D extent = m_renderer->extent();
                m_debugUi->beginFrame(windowSafeRect(), static_cast<float>(extent.width), static_cast<float>(extent.height)); // the panels use the whole window
            }
            // Developer panels: compiled out of shipping builds (kke/DevTools.h).
            // The players' UI (UiModule's RmlUi menus and HUDs) runs here too
            // and stays in them: without it a shipping build had no menus at all.
            for (Module* m : m_initOrder) {
                if ((dev::kEnabled || m->playerUi()) && m->uiVisible()) safeInvoke(m, "renderUi", [&] { m->renderUi(); });
                if constexpr (dev::kEnabled) safeInvoke(m, "renderUiOverlay", [&] { m->renderUiOverlay(); });
            }

            VkCommandBuffer cmd = m_renderer->currentCommandBuffer();

            // compute() is gated by the same advancingThisFrame flag as
            // fixedUpdate/update: a compute-driven simulation (e.g.
            // ParticleModule) that ran unconditionally here would keep
            // visibly moving every frame even while "paused," defeating
            // the entire point of holding a frame steady for inspection.
            if (advancingThisFrame) {
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "compute", [&] { m->onCompute(ComputeContext{ cmd }); });
                }
            }
            // computeEveryFrame() runs paused or not, unless a menu covers the
            // scene (nothing is drawn then): see Module.h.
            if (!m_sceneCovered) {
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "computeEveryFrame", [&] { m->computeEveryFrame(cmd); });
                }
            }
            // The ground mist's drawn grid for this frame (kke::LightingBuffer::recordGroundMist), before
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
                for (const auto& step : m_frameCompute) step.second(cmd);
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
            shadowCtx.cmd = cmd;
            m_commandList.reset(cmd);
            shadowCtx.list = &m_commandList;
            shadowCtx.renderPass = m_shadowMap->renderPass();
            shadowCtx.lightViewProj = lightViewProj;
            shadowCtx.frameIndex = m_renderer->currentFrameIndex();
            // A full-screen opaque menu hides the 3D view (setSceneCovered):
            // the shadow pass and render() are skipped. The scene pass
            // still begins, so its clear and the overlay are unchanged;
            // prepass() still runs (thumbnails for that very menu are made
            // there) and scene-only prepass work checks sceneCovered.
            const bool drawScene = !m_sceneCovered;
            if (drawScene) {
                const int sunShadows = m_renderer->beginGpuZone(gpuZoneId("sun shadows"));
                m_shadowMap->beginRenderPass(cmd);
                for (uint32_t i = 0; i < viewCount; ++i) {
                    for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) {
                        const uint32_t tile = i * ShadowMap::kCascades + c;
                        m_shadowMap->beginTile(cmd, tile);
                        shadowCtx.lightViewProj = cascadeViewProjs[i][c];
                        shadowCtx.viewIndex = i;
                        shadowCtx.cascade = c;
                        shadowCtx.tile = tile;
                        for (Module* m : m_initOrder) {
                            safeInvoke(m, "renderShadow", [&] { m->renderShadow(shadowCtx); });
                        }
                    }
                }
                m_shadowMap->endRenderPass(cmd);
                m_renderer->endGpuZone(sunShadows);
                // The point map's pass runs every frame, even when no point light casts:
                // it clears the map and leaves it readable for the shaders.
                const int pointShadows = m_renderer->beginGpuZone(gpuZoneId("point shadows"));
                m_pointShadowMap->beginRenderPass(cmd);
                if (anyPointShadow) {
                    shadowCtx.renderPass = m_pointShadowMap->renderPass();
                    for (int l = 0; l < Lighting::kMaxLights; ++l) {
                        if (pointSlots[static_cast<size_t>(l)] < 0) continue;
                        for (uint32_t f = 0; f < ShadowMap::kPointFaces; ++f) {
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

            if (manyOn && viewCount == 1 && !m_clustersOff) {
                const Renderer::GpuZone z(*m_renderer, gpuZoneId("light clusters"));
                m_clusterLights->record(cmd, m_renderer->currentFrameIndex(), view, proj);
            }
            if (decalsOn && viewCount == 1) {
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
                m_volumetricFog->record(cmd, drawViews[0].lighting->descriptorSet(), m_shadowMapDescriptorSet, glm::inverse(proj * view));
            }
            PrepassContext prepassCtx{ cmd, view, proj, drawViews[0].camera.position, { sceneExtent.width, sceneExtent.height }, m_lightingBuffer->descriptorSet(),
                                       m_renderer->currentFrameIndex(), m_sceneCovered };
            for (Module* m : m_initOrder) {
                safeInvoke(m, "prepass", [&] { m->prepass(prepassCtx); });
            }

            ReflectionRays frameRays; // the frame's ray scene, once (buildRayScene), for refraction and reflections
            // Contact shadows march the solid scene's depth, taken before the
            // see-through draws: clear water writes its depth too, and its
            // ragged edge on a wall cast dark speckles there (task 147).
            const bool contactNow = contactOn && drawScene;
            m_renderer->beginRenderPass(refractOn || contactNow);
            renderCtx.cmd = cmd;
            renderCtx.list = &m_commandList;
            renderCtx.frameIndex = m_renderer->currentFrameIndex();
            for (uint32_t i = 0; drawScene && i < viewCount; ++i) {
                const DrawView& d = drawViews[i];
                renderCtx.view = d.view;
                renderCtx.proj = d.proj;
                renderCtx.cameraPos = d.camera.position;
                renderCtx.aspectRatio = d.aspect;
                renderCtx.lightingDescriptorSet = d.lighting->descriptorSet();
                renderCtx.viewIndex = i;
                // The first view's part was cleared with the pass; later
                // ones may sit over it (picture-in-picture).
                if (viewCount > 1) m_renderer->beginView(viewPixels(d.rect, sceneExtent), i > 0);
                if (m_skyRenderer && !m_renderer->seeThrough()) // passthrough: the real sky
                    m_skyRenderer->draw(*renderCtx.list, d.view, d.proj, rhi::VulkanCommandList::group(renderCtx.lightingDescriptorSet));
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "render", [&] { m->render(renderCtx); });
                }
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
                        buildRayScene(cmd, d.view, skyEnv, frameRays);
                        if (!m_refractionRays) m_refractionRays = std::make_unique<RefractionRays>(m_renderer->device());
                        renderCtx.refractionRays = m_refractionRays->update(m_renderer->currentFrameIndex(), *m_rayScene, m_rayMaterials,
                                                                            frameRays.viewToWorld, frameRays.sunDirection, frameRays.sunColor,
                                                                            frameRays.ambient, frameRays.classic);
                    }
                    m_renderer->resumeScenePass();
                }
                renderCtx.refraction = refractOn;
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "renderTranslucent", [&] { m->renderTranslucent(renderCtx); });
                }
                renderCtx.refraction = false;
                renderCtx.refractionRays = VK_NULL_HANDLE;
            }
            // GI from this frame's scene, for the next frame's shading.
            if (giOn && drawScene) {
                m_renderer->endScenePass();
                const Renderer::GpuZone z(*m_renderer, gpuZoneId("screen GI"));
                m_screenGi->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, m_screenGiSettings);
            } else if (m_screenGi) {
                m_screenGi->invalidate();
            }
            if (reflOn && drawScene) {
                m_renderer->endScenePass();
                // KKE ray tracing: this frame's stand-ins from every module that has them (built already when refraction traced).
                const bool traced = (m_reflections == Reflections::Kke || m_reflections == Reflections::Classic) && hardwareRays;
                if (traced && !frameRays.built) buildRayScene(cmd, view, skyEnv, frameRays);
                const Renderer::GpuZone z(*m_renderer, gpuZoneId("reflections"));
                m_reflectionPass->record(cmd, m_renderer->currentFrameIndex(), m_renderer->sceneImages(), view, proj, m_reflectionSettings,
                                         traced ? &frameRays : nullptr);
            } else if (m_reflectionPass) {
                m_reflectionPass->invalidate();
            }
            if (shadowRaysOn && drawScene) {
                m_renderer->endScenePass();
                if (!frameRays.built) buildRayScene(cmd, view, skyEnv, frameRays);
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
            if (!contactNow && m_contactShadowPass) m_contactShadowPass->invalidate(); // marched above, before the see-through draws
            // The overlay covers the whole window with the first camera.
            renderCtx.view = view;
            renderCtx.proj = proj;
            renderCtx.cameraPos = drawViews[0].camera.position;
            renderCtx.aspectRatio = m_renderer->aspectRatio();
            renderCtx.lightingDescriptorSet = m_lightingBuffer->descriptorSet();
            renderCtx.viewIndex = 0;
            {
                // The tone map / upscale to the screen and what is drawn over it.
                const Renderer::GpuZone z(*m_renderer, gpuZoneId("post and overlay"));
                m_renderer->beginOverlayPass();
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "renderOverlay", [&] { m->renderOverlay(renderCtx); });
                }
                const Renderer::GpuZone ui(*m_renderer, gpuZoneId("developer UI"));
                KKE_ENGINE_SECTION("developer UI");
                m_debugUi->render(cmd);
            }

            benchBeforeEnd = BenchClock::now();
            {
                static const uint32_t zone = Profiler::get().intern("engine: end frame (submit and present)");
                const EngineSection timed(zone, "end frame", nullptr); // the report times it itself (benchAfterEnd)
                m_renderer->endFrame();
            }
            benchAfterEnd = BenchClock::now();
        }

        finishFrame({ now, stepCap, benchAfterUpdate, benchBeforeBegin, benchAfterBegin, benchBeforeEnd, benchAfterEnd, m_renderer->lastGpuFrameTimeMs() });
    }
    Accessibility::get().removeOnChange(accessibilityListener);
    {
        // Whole-GPU waits while the game ran (kke/QueueWait.h): each one is a stall on the CPU's clock.
        uint32_t count = 0;
        double ms = 0.0;
        std::string places;
        for (size_t i = 0; i < queueWaitsRunning.size(); ++i) {
            const queuewait::Place& p = queueWaitsRunning[i];
            count += p.count;
            ms += p.ms;
            places += formatf("%s%s x%u (%.1f ms, frames %llu-%llu)", places.empty() ? "" : ", ", p.where.c_str(), p.count, p.ms,
                              static_cast<unsigned long long>(queueWaitFrames[i].first), static_cast<unsigned long long>(queueWaitFrames[i].second));
        }
        log::get("Engine")->info("GPU queue waits after the first frame: {} ({:.1f} ms){}{}; sky reflection maps swapped in without a wait: {}", count, ms,
                                 places.empty() ? "" : ": ", places, m_skyRenderer ? m_skyRenderer->quietSwaps() : size_t{ 0 });
    }
    if (m_harness) {
        auto logger = log::get("TestHarness");
        if (m_harness->recording) {
            if (m_harness->tape.save(m_harness->recordPath))
                logger->info("input tape {}: {} event(s) over {} frame(s)", m_harness->recordPath, m_harness->tape.events().size(), m_harness->frame);
            else
                logger->error("can't write input tape {}", m_harness->recordPath);
        }
        if (m_harness->writer) {
            Harness& h = *m_harness;
            h.writer->finish(); // the last files are still being packed
            const size_t saved = h.writer->saved();
            if (saved < h.shots.size()) logger->warn("{} of {} screenshot(s) not taken (the game quit first?)", h.shots.size() - saved, h.shots.size());
            // A recording (many pictures): what the frame-rate readout showed, as one line to hold against a benchmark.
            if (h.loopFrames > 0 && h.savingSeconds > 0.0 && h.loopSeconds > h.savingSeconds) {
                const double frames = static_cast<double>(h.loopFrames);
                const double game = (h.loopSeconds - h.savingSeconds) / frames, all = h.loopSeconds / frames;
                logger->info("recording: {} frame(s) after the first {}, {} picture(s), {} writer thread(s): {:.2f} ms a frame without frame saving ({:.0f} fps, what the readout shows), {:.2f} ms with it ({:.0f} fps)",
                             h.loopFrames, Harness::kSettleFrames, saved, h.writer->threads(), game * 1000.0, 1.0 / game, all * 1000.0, 1.0 / all);
            }
        }
    }
    if (Profiler::get().capturing()) {
        std::string error;
        if (Profiler::get().stopCapture(&error)) log::get("Profiler")->info("capture saved to {}\n{}", Profiler::get().lastCapturePath(), Profiler::get().lastCaptureSummary());
        else log::get("Profiler")->warn("capture not saved: {}", error);
    }
    joinLiveLightProbes(); // before the modules (and the physics world its rays read) shut down
    if (m_bench) writeBenchmarkReport();
    // Developer builds: KKE_REPLAY_SAVE=file keeps this session's replay, so a
    // script can record a run and play it back with KKE_REPLAY=file.
    if (const char* save = dev::env("KKE_REPLAY_SAVE"); save && *save) saveReplay(save);
    if (m_replay->verifying) {
        const ReplayCheck::Verdict v = m_replay->check.verdict(m_replay->frame);
        std::ofstream out(m_replay->verdictPath, std::ios::binary | std::ios::trunc);
        out << v.toJson(m_replay->playbackPath);
        if (!out) log::get("Replay")->error("can't write the verdict to {}", m_replay->verdictPath);
        std::string problems;
        for (const std::string& p : v.problems) problems += "\n  " + p;
        log::get("Replay")->info("verdict: {}{}", v.verified ? "verified" : "NOT verified:", problems);
    }
    if (const ReplayDivergence* d = replayDivergence())
        log::get("Replay")->error("replay result: differs from tick {} in {}", d->tick, d->module);
    else if (m_replay->check.compared() > 0)
        log::get("Replay")->info("replay result: {} of {} recorded state check(s) compared, all matched", m_replay->check.compared(),
                                 m_replay->playback.checks.size());
    startQuitWatchdog();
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

namespace {
constexpr uint32_t kKkeMeshTriangles = 20000; // KKE ray tracing: meshes up to this many triangles are traced as they are
} // namespace

void Application::addMeshesToRayScene(bool classic, VkCommandBuffer cmd, uint32_t frame) {
    RayScene& scene = *m_rayScene;
    for (const RayDraw& d : m_rayDraws) {
        const DynamicMeshRenderer::RayView v = d.mesh->rayView(frame);
        if (v.indexCount < 3) continue;
        // KKE takes small meshes as they are (a floor, a prop, a tentacle: a box round
        // those would cover the floor it stands on) and stands a box in for big ones.
        if (!classic && v.indexCount / 3 > kKkeMeshTriangles) {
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

void Application::buildRayScene(VkCommandBuffer cmd, const glm::mat4& view, const SkyEnvironment* sky, ReflectionRays& rays) {
    KKE_ENGINE_SECTION("ray scene build"); // also the capture's zone
    const Renderer::GpuZone gpu(*m_renderer, gpuZoneId("ray scene build"));
    if (!m_rayScene) m_rayScene = std::make_unique<RayScene>(m_renderer->device(), m_raysSoftware ? RayScene::Mode::Software : RayScene::Mode::Hardware);
    m_rayScene->clear();
    m_rayMaterials.clear();
    // Full meshes when either ray user is classic; stand-ins otherwise.
    // A ray-shadowed point light (Light::rayShadows) needs the real shapes too: its shadows are close up.
    const bool pointRays = m_shadowRays != ShadowRays::Off && !m_raysSoftware && m_lighting.rayShadowLight() >= 0; // ray query only
    RaySceneContext context{ m_reflections == Reflections::Classic || m_shadowRays == ShadowRays::Classic || pointRays, cmd,
                             m_renderer->currentFrameIndex() };
    {
        KKE_PROFILE_SCOPE("ray scene: contributors");
        for (IRayContributor* c : findCapability<IRayContributor>()) c->addToRayScene(*m_rayScene, m_rayMaterials, context);
    }
    {
        KKE_PROFILE_SCOPE("ray scene: meshes");
        addMeshesToRayScene(context.classic, cmd, context.frame);
    }
    rays.viewToWorld = glm::inverse(view);
    const Light& sun = m_lighting.lights[0];
    if (sun.enabled && sun.isDirectional) {
        rays.sunDirection = -sun.direction;
        rays.sunColor = sun.color * sun.intensity;
    }
    // Software rays (ENG-F86): this frame's instances sorted by where they stand seen from the sun, round the camera.
    m_rayScene->setSunGrid(rays.sunDirection, glm::vec3(rays.viewToWorld[3]), m_shadowRaySettings.maxDistance);
    {
        KKE_PROFILE_SCOPE("ray scene: top level");
        m_rayScene->build(cmd, context.frame);
    }
    rays.scene = m_rayScene.get();
    rays.materials = &m_rayMaterials;
    rays.ambient = sky ? sky->ambientAverage : m_lighting.ambientColor;
    rays.classic = context.classic;
    rays.budget = context.classic ? ~0u : m_reflectionSettings.rayBudget; // classic: every smooth pixel
    rays.built = true;
}

VkDescriptorSetLayout Application::refractionRayLayout() {
    if (!m_refractionRays) m_refractionRays = std::make_unique<RefractionRays>(m_renderer->device());
    return m_refractionRays->setLayout();
}

void Application::setSmaa(bool on) { m_renderer->setSmaa(m_smaaEnv ? *m_smaaEnv : on); }

void Application::setShadowRays(ShadowRays mode, bool software) {
    m_shadowRays = m_shadowRaysEnv ? *m_shadowRaysEnv : mode;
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
    waitDeviceIdle(m_renderer->device().device());
    m_shadowRayPass.reset();
    m_rayScene.reset();
    m_meshBox.reset();
    for (auto& slot : m_meshTriangles) slot.clear();
}

float Application::shadowRayMs() const { return m_shadowRayPass ? m_shadowRayPass->lastMs() : 0.0f; }

void Application::setContactShadows(bool on) {
    m_contactShadowsOn = m_contactShadowsEnv ? *m_contactShadowsEnv : on;
    updateSceneDepthReadable();
    if (!m_contactShadowsOn && m_contactShadowPass) m_contactShadowPass->invalidate();
}

struct Application::LightProbeBake {
    ProbeBakeSettings settings;
    ProbeScene scene;
    LightProbeGrid previous, current;
    int bounce = 0;
    size_t next = 0;
    size_t total = 0; // probes x bounces
};

bool Application::staticSceneBounds(glm::vec3& min, glm::vec3& max) const {
    auto* bodies = const_cast<Application*>(this)->getModule<RigidBodyModule>();
    if (!bodies) return false;
    std::vector<RigidWorld::BodyBox> boxes;
    bodies->world().bodiesInBox(glm::vec3(-5000.0f), glm::vec3(5000.0f), boxes);
    bool any = false;
    for (const RigidWorld::BodyBox& b : boxes) {
        if (b.motion != RigidWorld::Motion::Static) continue;
        // The box's corners in the world (its rotation applied to the half extents).
        const glm::mat3 r = glm::mat3_cast(b.rotation);
        const glm::vec3 e = glm::abs(r[0]) * b.halfExtents.x + glm::abs(r[1]) * b.halfExtents.y + glm::abs(r[2]) * b.halfExtents.z;
        if (e.x > 50.0f || e.z > 50.0f) continue; // a ground plane: not what the probes are for
        min = any ? glm::min(min, b.center - e) : b.center - e;
        max = any ? glm::max(max, b.center + e) : b.center + e;
        any = true;
    }
    return any;
}

// What the rays see: the level's own meshes in their colours (kke/ProbeMeshScene.h) and the static physics world
// (the collision of what has no model, with the colours scripts gave it). Whatever is nearer along a ray wins.
void Application::probeGeometry(ProbeScene& scene, size_t* triangles, bool reuse) {
    auto* bodies = getModule<RigidBodyModule>();
    auto* models = getModule<ModelModule>();
    auto meshes = std::make_shared<ProbeMeshScene>();
    if (reuse && m_probeMeshes) meshes->reuse(*m_probeMeshes);
    if (models)
        for (ModelModule::InstanceId id : models->instanceIds())
            if (models->instanceVisible(id))
                if (const ModelData* d = models->model(models->instanceModel(id))) meshes->add(*d, models->transform(id));
    meshes->build();
    if (triangles) *triangles = meshes->triangles();
    m_probeMeshes = meshes;
    scene.geometry = probeSceneSignature(false); // live probes measure their distances again when this changes
    // The static level only: what moves would bake into the light where it stood.
    const RigidWorld* world = bodies ? &bodies->world() : nullptr;
    auto albedo = std::make_shared<std::unordered_map<uint32_t, glm::vec3>>();
    for (const auto& source : m_probeAlbedoSources) source.second(*albedo);
    scene.trace = [world, albedo, meshes](const glm::vec3& o, const glm::vec3& d, float maxDistance) {
        ProbeHit p = meshes->trace(o, d, maxDistance);
        if (!world) return p;
        const float limit = p.hit ? p.distance + 0.05f : maxDistance; // a mesh and its own collider: the mesh's colour
        const RigidWorld::RayHit h = world->raycast(o, d, limit, [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; });
        if (!h.hit || (p.hit && h.distance >= p.distance - 0.05f)) return p;
        ProbeHit q;
        q.hit = true;
        q.distance = h.distance;
        q.normal = h.normal;
        if (auto it = albedo->find(h.body); it != albedo->end()) q.albedo = it->second;
        return q;
    };
}

// The light the rays bring back: every point light on now (the sun is lights[0], the mood's fill lights[1]), the sun and the sky.
void Application::probeLights(ProbeScene& scene) const {
    scene.lamps.clear();
    auto lamp = [&](const Light& l) {
        if (l.enabled && !l.isDirectional && l.intensity > 0.0f) scene.lamps.push_back({ l.position, l.color * l.intensity, l.range, l.inverseSquare });
    };
    for (const Light& l : m_lighting.lights) lamp(l);
    for (const Light& l : m_lighting.manyLights) lamp(l);
    const SkySH sky = m_bakeSky;
    scene.sky = [sky](const glm::vec3& d) { return sky.irradiance(d); };
    scene.emissive = glowLight();
    scene.toSun = glm::vec3(0.0f, 1.0f, 0.0f);
    scene.sun = glm::vec3(0.0f);
    const Light& sun = m_lighting.lights[0];
    if (sun.enabled && sun.isDirectional) {
        scene.toSun = -glm::normalize(sun.direction);
        scene.sun = sun.color * sun.intensity;
    }
}

GroundMist& Application::enableGroundMist(const GroundMistSettings& settings) {
    // For measuring and look checks (task 96c): KKE_MIST_STEPS (1..16) and KKE_MIST_DETAIL (1..4)
    // win over the game's drawing numbers.
    GroundMistSettings s = settings;
    if (const char* v = dev::env("KKE_MIST_STEPS"); v && *v) s.drawSteps = kke::toInt(v);
    if (const char* v = dev::env("KKE_MIST_DETAIL"); v && *v) s.drawDetail = static_cast<uint32_t>(std::max(kke::toInt(v), 1));
    if (m_groundMist) m_groundMist->configure(s);
    else m_groundMist = std::make_unique<GroundMist>(s);
    return *m_groundMist;
}

bool Application::bakeLightProbes(const ProbeBakeSettings& settings) {
    if (!getModule<RigidBodyModule>() && !getModule<ModelModule>()) return false;
    auto bake = std::make_unique<LightProbeBake>();
    bake->settings = settings;
    bake->settings.visibility = m_probeVisibility; // the bounces weigh probes as the shaders will
    size_t triangles = 0;
    probeGeometry(bake->scene, &triangles);
    probeLights(bake->scene);
    bake->current = LightProbeGrid::layout(settings);
    bake->total = bake->current.probes().size() * static_cast<size_t>(std::max(settings.bounces, 1));
    log::get("LightProbes")->info("baking {}x{}x{} light probes, {} rays, {} bounce(s); {} triangles of meshes ({} copies of models with {} "
                                  "triangles together), {} lamp(s)",
                                  bake->current.dims().x, bake->current.dims().y, bake->current.dims().z, settings.rays, std::max(settings.bounces, 1),
                                  triangles, m_probeMeshes ? m_probeMeshes->instances() : 0, m_probeMeshes ? m_probeMeshes->storedTriangles() : 0,
                                  bake->scene.lamps.size());
    m_lightProbeBake = std::move(bake);
    return true;
}

void Application::setLightProbeAutoBake(bool on, const ProbeBakeSettings& settings) {
    m_probeAuto = on;
    m_probeAutoSettings = settings;
    m_probeStillFor = 0.0f;
    m_probeSeenScene = m_probeBakedScene = probeSceneSignature();
}

// What the bake sees, as one number: every visible unskinned model's
// placement, the sun, the lamps, the static bodies. Cheap enough for twice
// a second.
uint64_t Application::probeSceneSignature(bool withLights) const {
    uint64_t h = hash64("kke.probes", 10);
    auto mix = [&h](const void* p, size_t n) { h = hash64(p, n, h); };
    if (auto* models = const_cast<Application*>(this)->getModule<ModelModule>()) {
        const uint64_t materials = models->materialVersion(); // a material set glowing (models.glow)
        mix(&materials, sizeof materials);
        for (ModelModule::InstanceId id : models->instanceIds()) {
            if (!models->instanceVisible(id)) continue;
            const ModelData* d = models->model(models->instanceModel(id));
            if (!d || std::all_of(d->meshes.begin(), d->meshes.end(), [](const ModelMesh& m) { return m.skinned; })) continue;
            const glm::mat4 t = models->transform(id);
            mix(&id, sizeof id);
            mix(&t, sizeof t);
        }
    }
    auto light = [&](const Light& l) {
        if (!l.enabled) return;
        mix(&l.isDirectional, sizeof l.isDirectional);
        mix(l.isDirectional ? &l.direction : &l.position, sizeof(glm::vec3));
        mix(&l.color, sizeof l.color);
        mix(&l.intensity, sizeof l.intensity);
        mix(&l.range, sizeof l.range);
    };
    if (withLights) {
        for (const Light& l : m_lighting.lights) light(l);
        for (const Light& l : m_lighting.manyLights) light(l);
    }
    if (auto* bodies = const_cast<Application*>(this)->getModule<RigidBodyModule>()) {
        const size_t n = bodies->world().bodyCount();
        mix(&n, sizeof n);
    }
    return h;
}

void Application::autoBakeLightProbes(float dt) {
    if (!m_probeAuto || m_lightProbeBake) return;
    if (!tickDown(m_probeLookIn, dt)) return;
    m_probeLookIn = 0.5f;
    const uint64_t now = probeSceneSignature();
    if (now != m_probeSeenScene) { // still changing: wait until it holds still
        m_probeSeenScene = now;
        m_probeStillFor = 0.0f;
        return;
    }
    m_probeStillFor += 0.5f;
    if (now == m_probeBakedScene || m_probeStillFor < 1.0f) return;
    log::get("LightProbes")->info("the scene changed: baking the light probes again");
    m_probeBakedScene = now;
    bakeLightProbes(m_probeAutoSettings);
}

void Application::setProbeAlbedoSource(const void* owner, ProbeAlbedoSource fill) {
    m_probeAlbedoSources.erase(std::remove_if(m_probeAlbedoSources.begin(), m_probeAlbedoSources.end(), [owner](const auto& s) { return s.first == owner; }),
                               m_probeAlbedoSources.end());
    if (fill) m_probeAlbedoSources.emplace_back(owner, std::move(fill));
}

float Application::lightProbeBakeProgress() const {
    if (!m_lightProbeBake) return -1.0f;
    const LightProbeBake& b = *m_lightProbeBake;
    const size_t done = static_cast<size_t>(b.bounce) * b.current.probes().size() + b.next;
    return b.total ? static_cast<float>(done) / static_cast<float>(b.total) : 1.0f;
}

void Application::stepLightProbeBake() {
    if (!m_lightProbeBake) return;
    LightProbeBake& b = *m_lightProbeBake;
    // A slice a frame: probes until about 4 ms have gone (a whole bounce in a screenshot test, so it is the same every run;
    // KKE_PROBES_TIMED=1 keeps play's slices under the harness too, for videos that show what a bake costs in play).
    static const bool timed = dev::flag("KKE_PROBES_TIMED");
    const bool allAtOnce = m_harness != nullptr && !timed;
    const Stopwatch watch;
    double pumpedAt = 0.0;
    while (b.next < b.current.probes().size() && (allAtOnce || watch.ms() < 4.0)) {
        // A whole bounce can take a minute: keep answering the desktop meanwhile (Hyprland and GNOME
        // ask "not responding?" after a few seconds). Events wait in SDL's queue for the next frame.
        if (allAtOnce && watch.ms() - pumpedAt > 100.0) {
            SDL_PumpEvents();
            pumpedAt = watch.ms();
        }
        const size_t n = allAtOnce ? 64 : 4;
        b.current.bakeRange(b.scene, b.settings, b.bounce, b.bounce > 0 ? &b.previous : nullptr, b.next, n);
        b.next = std::min(b.next + n, b.current.probes().size());
    }
    if (b.next < b.current.probes().size()) return;
    b.current.finishBounce();
    if (++b.bounce < std::max(b.settings.bounces, 1)) {
        b.previous = std::move(b.current);
        b.current = LightProbeGrid::layout(b.settings);
        b.next = 0;
        return;
    }
    log::get("LightProbes")->info("light probes baked ({} inside solids, filled from their neighbours)", b.current.invalidProbes());
    LightProbeGrid done = std::move(b.current);
    m_lightProbeBake.reset();
    setLightProbes(std::move(done));
}

struct Application::LiveLightProbes {
    ProbeBakeSettings settings;
    float keep = 0.85f, budgetMs = 2.0f;
    // Instant bounce: `transfer` relights the grid every frame; `pending` is built over frames
    // (first for the grid, then again once the level has moved), the old one used meanwhile.
    bool instant = false;
    std::unique_ptr<ProbeTransfer> transfer, pending;
    float instantMs = 0.0f;
    ProbeScene scene;
    uint64_t geometry = 0, seenGeometry = 0; // probeSceneSignature(false) at the last gather / the last look
    float lookIn = 0.0f, stillFor = 0.0f;
    size_t next = 0;
    uint64_t sweeps = 0;
    bool upload = false; // relit probes not on the GPU yet
    // Off the main thread (players' frames): a copy of the grid relit on a worker from a copy of the
    // scene, swapped in when done. Joined before the next frame's physics, which the rays read.
    struct Slice {
        LightProbeGrid grid;
        ProbeScene scene;
        size_t next = 0, done = 0;
        uint64_t sweeps = 0;
        std::atomic<bool> stop{false}; // the frame wants the world back: drop the probe being traced and go
        size_t fixed = 0; // under the harness: exactly this many probes, waited for in full (the same every run)
        float slowestProbeMs = 0.0f;
    };
    float slowestProbeMs = 0.0f; // the last slice's slowest probe (probes.info().probeMs)
    float joinWaitMs = 0.0f;     // how long the frame last waited for the worker to stop (probes.info().waitMs)
    std::unique_ptr<Slice> slice;
    std::future<void> job; // last: destroyed (waited for) before what it uses
};

void Application::joinLiveLightProbes() {
    if (!m_liveProbes || !m_liveProbes->job.valid()) return;
    LiveLightProbes& live = *m_liveProbes;
    // A ray's worth of waiting at most, never the whole slice or probe; a harness slice (a fixed count,
    // the same light every run) is waited for to its end.
    if (live.slice && live.slice->fixed == 0) live.slice->stop = true;
    const Stopwatch wait;
    live.job.get();
    live.joinWaitMs = static_cast<float>(wait.ms());
    std::unique_ptr<LiveLightProbes::Slice> slice = std::move(live.slice);
    if (slice) live.slowestProbeMs = slice->slowestProbeMs;
    // A new bake or a loaded grid while it ran: its light belongs to the old one.
    if (!slice || slice->grid.dims() != m_lightProbeGrid.dims() || slice->grid.min() != m_lightProbeGrid.min()) return;
    m_lightProbeGrid = std::move(slice->grid);
    m_lightProbeGrid.applyPendingDepth(); // distances measured again while the worker shared them
    live.next = slice->next;
    live.sweeps += slice->sweeps;
    if (slice->done > 0) live.upload = true;
}

void Application::prepareVolumetricClouds() {
    if (m_cloudNoise || m_cloudNoiseJob) return;
    m_cloudNoiseJob = std::make_unique<CloudNoiseJob>();
    m_cloudNoiseJob->asked = std::chrono::steady_clock::now();
    CloudNoiseJob* job = m_cloudNoiseJob.get();
    job->data = std::async(std::launch::async, [job] {
        const auto start = std::chrono::steady_clock::now();
        CloudNoiseData d = makeCloudNoiseData();
        job->madeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        return d;
    });
}

void Application::setInstantBounce(bool allowed) {
    if (allowed == m_instantBounceAllowed) return;
    joinLiveLightProbes();
    m_instantBounceAllowed = allowed;
}

bool Application::lightProbesInstant() const {
    return m_liveProbes && m_liveProbes->instant && m_instantBounceAllowed && m_liveProbes->transfer && m_liveProbes->transfer->matches(m_lightProbeGrid);
}
float Application::instantProbeMs() const { return lightProbesInstant() ? m_liveProbes->instantMs : 0.0f; }
size_t Application::instantProbePatches() const { return m_liveProbes && m_liveProbes->transfer ? m_liveProbes->transfer->patches() : 0; }
float Application::instantProbeBuild() const { return m_liveProbes && m_liveProbes->pending ? m_liveProbes->pending->buildProgress() : 1.0f; }

void Application::setLightProbesLive(bool on, const ProbeBakeSettings& settings, float keep, float budgetMs, bool instant) {
    if (!on) {
        if (m_liveProbes) removeFrameCompute(m_liveProbes.get());
        m_liveProbes.reset();
        return;
    }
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
    addFrameCompute(&live, [this](VkCommandBuffer cmd) {
        if (!m_liveProbes || !m_liveProbes->upload || !m_lightProbeTextures) return;
        m_lightProbeTextures->record(cmd, m_lightProbeGrid, m_renderer->currentFrameIndex());
        m_liveProbes->upload = false;
    });
}

uint64_t Application::liveProbeSweeps() const { return m_liveProbes ? m_liveProbes->sweeps : 0; }
float Application::liveProbeSlowestMs() const { return m_liveProbes ? m_liveProbes->slowestProbeMs : 0.0f; }
float Application::liveProbeWaitMs() const { return m_liveProbes ? m_liveProbes->joinWaitMs : 0.0f; }

void Application::stepLiveLightProbes(float dt) {
    if (!m_liveProbes || m_lightProbeBake || m_lightProbeGrid.empty()) return;
    LiveLightProbes& live = *m_liveProbes;
    // Models and static bodies: gathered again once they have moved and then held still half a second.
    if (tickDown(live.lookIn, dt)) {
        live.lookIn = 0.25f;
        const uint64_t now = probeSceneSignature(false);
        if (now != live.seenGeometry) {
            live.seenGeometry = now;
            live.stillFor = 0.0f;
        } else if (now != live.geometry) {
            live.stillFor += 0.25f;
            if (live.stillFor >= 0.5f) {
                probeGeometry(live.scene, nullptr, true); // only the copies' BVH is built again
                live.geometry = now;
            }
        }
    }
    probeLights(live.scene); // the sun, lamps and sky as they are this frame
    const size_t total = m_lightProbeGrid.probes().size();
    static const bool timed = dev::flag("KKE_PROBES_TIMED");
    const bool fixedCount = m_harness != nullptr && !timed;
    const size_t harnessSlice = LightProbeGrid::harnessSlice(total);
    if (live.instant && m_instantBounceAllowed && !live.job.valid()) {
        // Instant bounce: (re)built a slice a frame for this grid and the level as it is now, then
        // the whole grid relit from it every frame (the old one keeps relighting while a new one is built).
        const bool current = live.transfer && live.transfer->matches(m_lightProbeGrid) && live.transfer->geometry() == live.scene.geometry;
        if (!current && !live.pending) {
            live.pending = std::make_unique<ProbeTransfer>();
            live.pending->begin(m_lightProbeGrid, live.scene, live.settings);
        }
        if (live.pending) {
            if (fixedCount) {
                live.pending->buildMore(m_lightProbeGrid, live.scene, harnessSlice); // done in about kHarnessSweepFrames frames
            } else {
                const Stopwatch watch;
                while (live.pending->building() && watch.ms() < double(live.budgetMs)) live.pending->buildMore(m_lightProbeGrid, live.scene, 1);
            }
            if (!live.pending->building()) {
                live.transfer = std::move(live.pending);
                log::get("LightProbes")->info("instant bounce: {} patches, {} links, {:.1f} MB", live.transfer->patches(), live.transfer->links(),
                                              static_cast<double>(live.transfer->bytes()) / (1024.0 * 1024.0));
            }
        }
        if (live.transfer && live.transfer->matches(m_lightProbeGrid)) {
            const Stopwatch watch;
            live.transfer->update(m_lightProbeGrid, live.scene);
            live.instantMs = static_cast<float>(watch.ms());
            live.upload = true;
            return;
        }
        if (live.pending) return; // the first build: the grid keeps its baked light meanwhile
    }
    // A slice, on a worker that relights a copy while this thread draws the frame (the rays read the
    // physics world, so it is joined before the next physics step). In play: probes until the budget has
    // gone, up to four times the budget, and at the next frame's start it is told to stop after the probe
    // it is on, so a fast frame never waits for the whole slice. Under the test harness: a fixed count
    // (LightProbeGrid::harnessSlice, the grid once in about 30 frames), waited for to its end, so every run
    // lights the same and the frame pays only what the worker did not hide behind the drawing (task 159;
    // KKE_PROBES_TIMED=1 keeps the play budget there too).
    if (live.job.valid()) return; // still out (joined before the next physics step)
    auto slice = std::make_unique<LiveLightProbes::Slice>();
    slice->grid = m_lightProbeGrid;
    slice->scene = live.scene;
    slice->next = live.next;
    slice->fixed = fixedCount ? std::min(harnessSlice, total) : 0;
    LiveLightProbes::Slice* job = slice.get();
    live.slice = std::move(slice);
    const ProbeBakeSettings settings = live.settings;
    const float keep = live.keep, budget = live.budgetMs * 4.0f;
    live.job = std::async(std::launch::async, [job, settings, keep, budget, total] {
        const Stopwatch watch;
        const size_t want = job->fixed ? job->fixed : total;
        while (job->done < want && (job->fixed || (watch.ms() < static_cast<double>(budget) && !job->stop))) {
            const double start = watch.ms();
            const size_t n = job->grid.relightRange(job->scene, settings, job->next, 1, keep, job->fixed ? nullptr : &job->stop);
            if (n == 0) break; // stopped halfway through a probe: it keeps its old light
            job->slowestProbeMs = std::max(job->slowestProbeMs, static_cast<float>(watch.ms() - start));
            job->done += n;
            job->next += n;
            if (job->next >= total) {
                job->next = 0;
                ++job->sweeps;
            }
        }
    });
}

void Application::setLightProbeVisibility(bool on) {
    m_probeVisibility = m_probeVisibilityEnv ? *m_probeVisibilityEnv : on;
    joinLiveLightProbes();
    m_lightProbeGrid.setUseVisibility(m_probeVisibility);
    if (m_liveProbes) m_liveProbes->settings.visibility = m_probeVisibility;
}

void Application::setGlowLight(float gameScale, float playerScale) {
    m_glowLightGame = std::isfinite(gameScale) ? std::clamp(gameScale, 0.0f, 16.0f) : 1.0f;
    m_glowLightPlayer = std::isfinite(playerScale) ? std::clamp(playerScale, 0.0f, 1.0f) : 1.0f;
}

void Application::setLightProbes(LightProbeGrid grid) {
    joinLiveLightProbes();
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
    m_renderer->setUpscaler(u, std::clamp(sharpness, 0.0f, 2.0f));
    updateSceneDepthReadable(); // FSR 2 reads the depth
}

void Application::setFrameGeneration(bool on) { m_renderer->setFrameGeneration(m_frameGenEnv ? *m_frameGenEnv : on); }

void Application::setBloom(bool on) { m_renderer->setBloom(m_bloomEnv ? *m_bloomEnv : on); }

void Application::setTaa(bool on) {
    m_taaOn = m_taaEnv ? *m_taaEnv : on;
    m_renderer->setTaa(m_taaOn);
    updateSceneDepthReadable();
}

void Application::setDepthOfField(bool on) {
    m_dofOn = m_dofEnv ? *m_dofEnv : on;
    m_renderer->setDepthOfField(m_dofOn);
    updateSceneDepthReadable();
}

DofSettings& Application::depthOfFieldSettings() { return m_renderer->depthOfFieldSettings(); }

void Application::setMotionBlur(bool on) {
    m_motionBlurRequested = on;
    // "Reduce motion" (docs/ACCESSIBILITY.md) wins over the setting, not over a developer's KKE_MOTION_BLUR.
    m_motionBlurOn = m_motionBlurEnv ? *m_motionBlurEnv : (on && !Accessibility::get().reduceMotion());
    m_renderer->setMotionBlur(m_motionBlurOn);
    updateSceneDepthReadable();
}

MotionBlurSettings& Application::motionBlurSettings() { return m_renderer->motionBlurSettings(); }

void Application::setOcclusionCulling(bool on) {
    m_occlusionOn = m_occlusionEnv ? *m_occlusionEnv : on;
    m_renderer->setOcclusionCulling(m_occlusionOn);
    updateSceneDepthReadable();
}

void Application::prepareDecals() {
    if (!m_decalTextures) m_decalTextures = std::make_unique<DecalTextures>(m_renderer->device());
}

DecalId Application::placeDecal(const Decal& decal) {
    prepareDecals();
    const int layer = m_decalTextures->layerOf(decal.texture);
    if (layer < 0) return 0;
    return m_decals.place(decal, m_now, static_cast<uint16_t>(layer));
}

bool Application::removeDecal(DecalId id) { return m_decals.remove(id); }

void Application::clearDecals() { m_decals.clear(); }

void Application::addFrameCompute(const void* owner, std::function<void(VkCommandBuffer)> step) {
    m_frameCompute.emplace_back(owner, std::move(step));
}

void Application::removeFrameCompute(const void* owner) {
    m_frameCompute.erase(std::remove_if(m_frameCompute.begin(), m_frameCompute.end(), [owner](const auto& s) { return s.first == owner; }),
                         m_frameCompute.end());
}

void Application::wantSceneDepth(const void* owner, bool want) {
    const auto it = std::find(m_depthWanted.begin(), m_depthWanted.end(), owner);
    if (want && it == m_depthWanted.end()) m_depthWanted.push_back(owner);
    if (!want && it != m_depthWanted.end()) m_depthWanted.erase(it);
    updateSceneDepthReadable();
}

void Application::wantSceneBehind(const void* owner, bool want) {
    const auto it = std::find(m_behindWanted.begin(), m_behindWanted.end(), owner);
    if (want && it == m_behindWanted.end()) m_behindWanted.push_back(owner);
    if (!want && it != m_behindWanted.end()) m_behindWanted.erase(it);
    // The copy reads the scene's depth (each pixel's distance in its alpha).
    wantSceneDepth(&m_behindWanted, !m_behindWanted.empty());
}

void Application::updateSceneDepthReadable() {
    m_renderer->setSceneDepthReadable(m_screenGiOn || m_reflections != Reflections::Off || m_taaOn || m_shadowRays != ShadowRays::Off || m_contactShadowsOn || m_renderer->fsr2Wanted() || m_dofOn ||
                                      m_motionBlurOn || m_occlusionOn || !m_depthWanted.empty());
}

void Application::setReflections(Reflections mode) {
    m_reflections = m_reflectionsEnv ? *m_reflectionsEnv : mode;
    // Kke and classic trace rays only where the device can; screen space works everywhere.
    updateSceneDepthReadable();
    if (m_reflections == Reflections::Off && m_reflectionPass) m_reflectionPass->invalidate();
}

Reflections reflectionsFromName(const std::string& name, Reflections fallback) {
    if (name == "off") return Reflections::Off;
    if (name == "screen") return Reflections::Screen;
    if (name == "kke") return Reflections::Kke;
    if (name == "classic") return Reflections::Classic;
    return fallback;
}

void Application::setResourceBudget(const ResourceBudget& budget) {
    m_budget = budget;
    // KKE_FULL_SPEED_IN_BACKGROUND=1 (developer builds; tools/check_game and
    // kkrun set it): no background cap. Tests and demos run in windows that
    // don't have the focus (on soucouyant Kees is using the desktop), and
    // at 15 fps they measured the cap, not the game. Players keep the cap.
    if (dev::flag("KKE_FULL_SPEED_IN_BACKGROUND")) m_budget.backgroundFrameRate = 0.0f;
    m_frameRateLimit = budget.frameRateLimit;
    if (m_renderer) m_renderer->setRenderScale(budget.renderScale);
    log::get("Governor")->info("budget: {} worker thread(s), frame cap {}, background cap {}, render scale {:.2f}{}", budget.workerThreads,
                               budget.frameRateLimit, m_budget.backgroundFrameRate, budget.renderScale,
                               budget.useEverything ? " (use everything)" : "");
}

rhi::RenderPassRef Application::scenePass() const {
    if (m_glFrame) return {}; // GL has no passes
    return { rhi::VulkanCommandList::toHandle(m_renderer->renderPass()) };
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

VkDescriptorSet Application::textureSet(const std::string& path) {
    if (path.empty()) return VK_NULL_HANDLE;
    if (auto it = m_textureCache.find(path); it != m_textureCache.end()) return it->second.set;
    CachedTexture entry;
    try {
        entry.texture = std::make_unique<Texture>(m_renderer->device(), path);
        const rhi::BindGroup group = m_gpu->createBindGroup(*m_materialTextureLayout);
        if (!group.handle) {
            log::get("Textures")->warn("no room for another texture's set; '{}' drawn untextured", path);
            entry = {};
        } else {
            const rhi::BindingWrite write{ .binding = 0, .texture = rhi::VulkanGpuDevice::texture(*entry.texture) };
            m_gpu->writeBindGroup(group, *m_materialTextureLayout, { &write, 1 });
            entry.set = rhi::VulkanGpuDevice::set(group);
        }
    } catch (const std::exception& e) {
        log::get("Textures")->warn("texture '{}' failed to load ({}); drawn untextured", path, e.what());
        entry = {};
    }
    VkDescriptorSet set = entry.set;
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
        entry.texture = std::make_unique<Texture>(m_renderer->device(), path, Texture::LinearData{});
    } catch (const std::exception& e) {
        log::get("Textures")->warn("texture '{}' failed to load ({}); drawn without it", path, e.what());
    }
    const Texture* texture = entry.texture.get();
    m_textureCache[key] = std::move(entry);
    return texture;
}

int Application::addEventClaim(EventClaim claim) {
    m_eventClaims.emplace_back(m_nextEventClaim, std::move(claim));
    return m_nextEventClaim++;
}

void Application::feedInputDevices(InputDevices& devices) {
    if (m_dispatching) devices.handleEvent(*m_dispatching);
}

void Application::feedTools() {
    if (m_dispatching && m_debugUi) m_debugUi->processEvent(*m_dispatching);
}

void Application::removeEventClaim(int id) {
    std::erase_if(m_eventClaims, [id](const auto& c) { return c.first == id; });
}

glm::uvec2 Application::frameSize() const {
    if (m_renderer) return { m_renderer->extent().width, m_renderer->extent().height };
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(m_window.handle(), &w, &h);
    return { static_cast<uint32_t>(std::max(w, 0)), static_cast<uint32_t>(std::max(h, 0)) };
}

ScreenRect Application::uiSafeRect() const {
    if (m_gameArea && m_gameArea->w > 0.0f && m_gameArea->h > 0.0f) {
        // Inside the game's area (the editor's scene view): the profile's
        // margin around it; the system's insets are the window's, outside it.
        const ScreenRect& a = *m_gameArea;
        const float margin = std::round(uiMarginFraction(m_uiProfile) * std::min(a.w, a.h));
        const ScreenRect inner = safeScreenRect(a.w, a.h, ScreenRect{}, margin);
        return { a.x + inner.x, a.y + inner.y, inner.w, inner.h };
    }
    return windowSafeRect();
}

ScreenRect Application::windowSafeRect() const {
    const glm::uvec2 extent = frameSize();
    const float width = static_cast<float>(extent.x), height = static_cast<float>(extent.y);
    ScreenRect system;
    int windowW = 0, windowH = 0;
    SDL_Rect safe{};
    if (SDL_GetWindowSize(m_window.handle(), &windowW, &windowH) && windowW > 0 && windowH > 0 &&
        SDL_GetWindowSafeArea(m_window.handle(), &safe)) {
        // Window points -> the frame's pixels (the frame follows the window's shape).
        const float sx = width / static_cast<float>(windowW), sy = height / static_cast<float>(windowH);
        system = { static_cast<float>(safe.x) * sx, static_cast<float>(safe.y) * sy, static_cast<float>(safe.w) * sx,
                   static_cast<float>(safe.h) * sy };
    }
    const float margin = std::round(uiMarginFraction(m_uiProfile) * std::min(width, height));
    return safeScreenRect(width, height, system, margin);
}

// The GL tier (KKE_RENDERER=gl or gles, docs/plans/rhi.md R2): a GL context
// and kke/GlFrame instead of the Vulkan Renderer. What the constructor makes
// for Vulkan after this point (the lighting buffers, shadow maps, texture
// streaming, the developer UI) is not made; the layouts every lit pipeline
// names are.
// Vulkan or the GL tier, whichever the window was made for (docs/plans/rhi.md
// R4, kke/Window.h backend()). A device that won't start passes to the next
// API in the start order, unless KKE_RENDERER forced it. Automatic, a
// CPU-only Vulkan (lavapipe) weighs GL: on the GPU it draws far faster;
// on the CPU too, Vulkan stays (it has every feature). True: Vulkan.
bool Application::startGpu() {
    auto logger = log::get("Application");
    bool weighingGl = false; // a CPU-only Vulkan was put down to try GL
    for (;;) {
        const GpuBackend backend = m_window.backend();
        std::string error;
        try {
            if (backend == GpuBackend::Vulkan) {
                m_renderer = std::make_unique<Renderer>(m_window);
                if (m_window.backendAuto() && !weighingGl && m_renderer->device().isSoftwareRasterizer()) {
                    m_renderer.reset();
                    weighingGl = true;
                    if (m_window.openNextBackend()) continue;
                    m_window.reopen(GpuBackend::Vulkan);
                    m_renderer = std::make_unique<Renderer>(m_window);
                }
            } else {
                startGlTier(backend == GpuBackend::Gles);
                if (weighingGl && isSoftwareGlRenderer(m_glFrame->device().caps().renderer)) {
                    m_window.noteBackend(std::string(gpuBackendName(backend)) + " draws on the CPU too (" + m_glFrame->device().caps().renderer +
                                         "): Vulkan has every feature");
                    stopGlTier();
                    if (!m_window.reopen(GpuBackend::Vulkan)) throw std::runtime_error("the Vulkan window would not open again");
                    m_renderer = std::make_unique<Renderer>(m_window);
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
            m_renderer = std::make_unique<Renderer>(m_window);
            break;
        }
        throw std::runtime_error(std::string(gpuBackendName(backend)) + " can't start: " + error);
    }
    for (const std::string& note : m_window.backendNotes()) logger->warn("Renderer: {}", note);
    logger->info("Renderer: {} ({})", gpuBackendName(m_window.backend()),
                 m_window.backendSource() == "default" ? std::string("automatic") : m_window.backendSource());
    return !m_glFrame;
}

void Application::stopGlTier() {
    m_debugUi.reset();
    m_glDefaultMaterial = {};
    m_glWhite.reset();
    m_materialTextureLayout.reset();
    m_mood.reset();
    m_device = nullptr;
    m_glFrame.reset();
}

void Application::startGlTier(bool es) {
    m_glFrame = std::make_unique<GlFrame>(m_window.handle(), es);
    m_device = &m_glFrame->device();
    const rhi::GlDevice::Caps& caps = m_glFrame->device().caps();
    log::get("Application")->info("GL tier: {} on {}; modules that can't draw on it are left out", caps.version, caps.renderer);
    if (const char* env = dev::env("KKE_TONEMAP"); env && *env) {
        m_toneMapperOverride = parseToneMapper(env);
        if (!m_toneMapperOverride) log::get("Application")->warn("KKE_TONEMAP={} is not agx, aces, reinhard or none; ignored", env);
    }
    m_mood = std::make_unique<Mood>();
    if (const char* env = dev::env("KKE_MOOD"); env && *env) m_moodOverride = env;
    m_shadowMapLayout = nullptr; // set 1 is the frame's own
    const rhi::BindingLayout binding{ 0, rhi::BindingType::Texture, rhi::kFragment };
    m_materialTextureLayout = m_device->createBindGroupLayout({ &binding, 1 });
    const uint8_t white[4] = { 255, 255, 255, 255 };
    m_glWhite = m_device->createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA8Srgb, rhi::Wrap::Repeat, false, false }, white);
    m_glDefaultMaterial = m_device->createBindGroup(*m_materialTextureLayout);
    m_debugUi = std::make_unique<DebugUi>(m_window, DebugUi::Gl{ es });
    m_debugUi->setVisible(dev::kEnabled); // shipping builds: hidden, as on Vulkan
    const rhi::BindingWrite write{ .binding = 0, .texture = m_glWhite->ref() };
    m_device->writeBindGroup(m_glDefaultMaterial, *m_materialTextureLayout, { &write, 1 });
}

void Application::drawGlFrame(float time) {
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(m_window.handle(), &width, &height);
    if (width <= 0 || height <= 0) return; // minimised
    const Camera& c = m_camera;
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    const glm::mat4 view = glm::lookAt(c.position, c.target, c.up);
    const glm::mat4 proj = engineProjection(c.fovDegrees, aspect, c.nearPlane, c.farPlane);
    if (m_toneMapperOverride) m_lighting.toneMapper = *m_toneMapperOverride;

    // The key light's cascades, as the Vulkan frame makes them (one view).
    constexpr float kShadowDistance = 80.0f;
    const glm::vec3 lightDir = m_lighting.lights[0].direction;
    glm::vec3 forward = c.target - c.position;
    if (glm::dot(forward, forward) < 1e-12f) forward = glm::vec3(0.0f, 0.0f, -1.0f);
    const auto spheres = ShadowMap::cascadeSpheres(c.position, forward, 1.0f / std::abs(proj[1][1]), std::abs(proj[1][1] / proj[0][0]),
                                                   std::max(0.01f, c.nearPlane), std::min(c.farPlane, kShadowDistance));
    const glm::vec4& far = spheres[ShadowMap::kCascades - 1];
    const uint32_t tileRes = m_glFrame->tileResolution();
    const glm::mat4 lightViewProj = ShadowMap::computeLightViewProj(lightDir, glm::vec3(far), far.w, tileRes);
    std::array<glm::vec4, ShadowMap::kCascades> scaleOffsets;
    std::array<glm::mat4, ShadowMap::kCascades> cascades;
    for (uint32_t i = 0; i < ShadowMap::kCascades; ++i) {
        scaleOffsets[i] = i + 1 == ShadowMap::kCascades
            ? glm::vec4(1.0f, 1.0f, 0.0f, 0.0f)
            : ShadowMap::cascadeScaleOffset(lightViewProj, lightDir, far.w, glm::vec3(spheres[i]), spheres[i].w, tileRes);
        cascades[i] = ShadowMap::cascadeViewProj(lightViewProj, scaleOffsets[i]);
    }
    m_frameViews.count = 1;
    m_frameViews.viewProj[0] = proj * view;
    m_frameViews.proj[0] = proj;
    m_frameViews.eye[0] = c.position;
    m_frameViews.cascades[0] = cascades;

    // The UIs' frame (ImGui's panels, RmlUi's layout), as on Vulkan.
    m_debugUi->beginFrame(uiSafeRect(), static_cast<float>(width), static_cast<float>(height));
    for (Module* m : m_initOrder) {
        if (m->uiVisible()) safeInvoke(m, "renderUi", [&] { m->renderUi(); });
        if constexpr (dev::kEnabled) safeInvoke(m, "renderUiOverlay", [&] { m->renderUiOverlay(); }); // as on Vulkan
    }

    m_glFrame->prepareSky(m_lighting.sky, m_lighting.fog, m_lighting.ambientColor);
    m_glFrame->updateLighting(m_lighting, c.position, lightViewProj, proj * view, scaleOffsets.data(), time);

    if (m_lighting.shadowsEnabled) {
        ShadowRenderContext shadowCtx{};
        for (uint32_t i = 0; i < ShadowMap::kCascades; ++i) {
            rhi::CommandList& list = m_glFrame->beginShadow(i);
            shadowCtx.list = &list;
            shadowCtx.lightViewProj = cascades[i];
            shadowCtx.cascade = i;
            shadowCtx.tile = i;
            for (Module* m : m_initOrder) safeInvoke(m, "renderShadow", [&] { m->renderShadow(shadowCtx); });
        }
    }

    rhi::CommandList& list = m_glFrame->beginScene(static_cast<uint32_t>(width), static_cast<uint32_t>(height), view, proj);
    RenderContext renderCtx{};
    renderCtx.list = &list;
    // The sets as their GL bind groups (the context's handles are bit casts; modules turn them back with rhi::VulkanCommandList::group).
    renderCtx.lightingDescriptorSet = rhi::VulkanGpuDevice::set(m_glFrame->lightingGroup());
    renderCtx.shadowMapDescriptorSet = rhi::VulkanGpuDevice::set(m_glFrame->shadowGroup());
    renderCtx.defaultMaterialTextureDescriptorSet = rhi::VulkanGpuDevice::set(m_glDefaultMaterial);
    renderCtx.view = view;
    renderCtx.proj = proj;
    renderCtx.cameraPos = c.position;
    renderCtx.aspectRatio = aspect;
    for (Module* m : m_initOrder) safeInvoke(m, "render", [&] { m->render(renderCtx); });
    for (Module* m : m_initOrder) safeInvoke(m, "renderTranslucent", [&] { m->renderTranslucent(renderCtx); });

    RenderContext displayCtx = renderCtx;
    displayCtx.list = &m_glFrame->toneMap(makePostParams(m_lighting.toneMapper, m_lighting.exposure, m_lighting.grade), m_colorRows);
    for (Module* m : m_initOrder) safeInvoke(m, "renderOverDisplay", [&] { m->renderOverDisplay(displayCtx); });
    m_glFrame->present();
    // Over the window: the game's UI (renderOverlay: RmlUi's GL3 renderer), then the developer panels.
    rhi::GlDevice& gl = m_glFrame->device();
    gl.beginWindowOverlay(m_glFrame->windowWidth(), m_glFrame->windowHeight());
    for (Module* m : m_initOrder) safeInvoke(m, "renderOverlay", [&] { m->renderOverlay(renderCtx); });
    m_debugUi->renderGl();
    gl.restoreState();
    if (m_glShots.empty()) {
        m_glFrame->swap(nullptr);
        return;
    }
    // A screenshot: read the window back before the swap. The frame-rate readout leaves this out, as on Vulkan.
    const auto readBack = std::chrono::steady_clock::now(); // determinism: ok (times the read-back for the frame-rate readout)
    const std::vector<uint8_t> pixels = m_glFrame->device().readWindow(m_glFrame->windowWidth(), m_glFrame->windowHeight());
    for (uint64_t tag : m_glShots) {
        if (tag & kScreenshotTag) {
            Renderer::FrameCapture shot;
            shot.tag = tag;
            shot.width = m_glFrame->windowWidth();
            shot.height = m_glFrame->windowHeight();
            shot.rgba = pixels;
            finishScreenshot(std::move(shot));
            continue;
        }
        if (!m_harness || !(tag & Harness::kTag)) continue;
        Renderer::FrameCapture shot;
        shot.tag = tag;
        shot.width = m_glFrame->windowWidth();
        shot.height = m_glFrame->windowHeight();
        shot.rgba = pixels;
        m_harness->save(std::move(shot));
    }
    m_glShots.clear();
    const double saving = std::chrono::duration<double>(std::chrono::steady_clock::now() - readBack).count();
    m_debugUi->addFrameSaving(saving);
    if (m_harness) m_harness->pendingSaving += saving;
    m_glFrame->swap(nullptr);
}

bool Application::toolsCaptureMouse() const { return m_debugUi && m_debugUi->wantsMouse(); }
bool Application::toolsWantText() const { return m_debugUi && m_debugUi->wantsText(); }

bool Application::saveScreenshot(const std::string& path, std::function<void(bool ok, const std::string& error)> done) {
    if (!m_glFrame && !m_renderer) return false;
    if (!m_glFrame) m_renderer->enableCapture(); // readable from the next swapchain rebuild on
    m_screenshotsWanted.push_back({ kScreenshotTag | ++m_screenshotSerial, path, std::move(done) });
    return true;
}

void Application::finishScreenshot(Renderer::FrameCapture&& capture) {
    const auto it = std::find_if(m_screenshotsTaken.begin(), m_screenshotsTaken.end(), [&](const ScreenshotRequest& r) { return r.tag == capture.tag; });
    if (it == m_screenshotsTaken.end()) return;
    ScreenshotRequest r = std::move(*it);
    m_screenshotsTaken.erase(it);
    const int w = static_cast<int>(capture.width), h = static_cast<int>(capture.height);
    std::string error;
    std::error_code ec;
    const std::filesystem::path file(r.path);
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    if (w <= 0 || h <= 0 || capture.rgba.size() < static_cast<size_t>(w) * static_cast<size_t>(h) * 4) error = "the frame came back empty";
    else if (stbi_write_png(r.path.c_str(), w, h, 4, capture.rgba.data(), w * 4) == 0) error = "can't write " + r.path;
    if (error.empty()) log::get("Screenshot")->info("{} ({}x{})", r.path, w, h);
    else log::get("Screenshot")->error("{}", error);
    if (r.done) r.done(error.empty(), error);
}

} // namespace kke
