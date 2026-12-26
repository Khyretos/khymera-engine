// Credit: see khy/ToneMap.h.
#include "khy/GameManifest.h"
#include "DrawSkip.h"
#include "khy/Application.h"
#include "khy/CrashGuard.h"
#include "khy/QuitWatchdog.h"
#include "khy/ModelPrefetch.h"
#include "khy/TexturePrefetch.h"
#include "ApplicationParts.h"
#include "CoverageFlush.h"
#include "khy/HotModule.h"
#include "DebugUi.h"
#include "QueueWaits.h"
#include "khy/Gui.h"
#include "khy/Text.h"
#include "khy/InputEvent.h"
// The Vulkan backend: Application still drives its frame (docs/BACKENDS.md, render).
#include "khy/TextureStreaming.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"
#include "khy/GlFrame.h"
#include "khy/Timers.h"
#include "khy/rhi/GlDevice.h"
#include "khy/modules/XrModule.h"
#include "khy/InputDevices.h"
#include "backends/sdl/TestHarness.h"
#include "khy/Random.h"
#include "SkyRenderer.h"
#include "khy/modules/EditorModule.h"
#include "khy/modules/InputModule.h"
#include "modules/LiveLinkModule.h"
#include "live/LiveServer.h"
#include "khy/modules/DevConsoleModule.h"
#include "khy/modules/DroneCameraModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/EditorWatch.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/Capabilities.h"
#include "khy/Accessibility.h"
#include "khy/CrashReporter.h"
#include "khy/server/CrashUploader.h"
#include "khy/AssetCatalog.h"
#include "khy/Localization.h"
#include "khy/Printf.h"
#include "khy/Profiler.h"
#include "khy/SphereImpostors.h"
#include "khy/Mood.h"
#include "khy/ProbeMeshScene.h"
#include "khy/ProbeTransfer.h"
#include "khy/Hash.h"
#include "khy/modules/ModelModule.h"
#include "khy/EngineSettings.h"
#include "LogoIntro.h"
#include "khy/DevTools.h"
#include "khy/SpawnGuard.h"
#include "khy/BuildCommit.h"
#include "khy/BenchRecorder.h"
#include "khy/BenchmarkReport.h"
#include "khy/Picking.h"
#include "khy/Platform.h"

#include <cstdlib>
#include "khy/Log.h"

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

namespace khy {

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
// launcher, `./build/bin/games/khy_demo` in the repo root, or a program in
// a build tree's bin/<kind>/ folder, whose files are in bin/runtime/. When
// the working directory has no compiled shaders, switch to the folder that
// has them (khy/RuntimeFolder.h, docs/RELEASES.md). Returns what happened,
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
    // First, also when the shaders are already here (a web build starts in its files): relative path settings, the isolation of
    // an exported game, and the project a packed game of scripts is (runtime/project, RuntimeFolder.cpp).
    if (const fs::path start = fs::current_path(ec); !ec) anchorRelativePathSettings(start);
    if (hasCompiledShaders(".")) return {};
    const char* base = runtimeBasePath();
    if (!base) return std::string("no compiled shaders here and the executable's folder is unknown");
    const fs::path dir(reinterpret_cast<const char8_t*>(base));
    if (!hasCompiledShaders(dir))
        return "no compiled shaders (shaders/*.spv) here, next to the executable or in a runtime/ folder beside it (" + std::string(base) + ")";
    fs::current_path(dir, ec);
    if (ec) return "could not switch to the game's files in " + std::string(base) + ": " + ec.message();
    return "working directory set to the game's files in " + std::string(base);
}

// Filled before the logger exists (see the constructor), logged after.
std::string g_runtimeDirNote;

// Enters the runtime directory and hands the title on, so the window (the
// first member) is made after the working directory is fixed.
std::string g_displayName; // what the window and the log call this run

std::string enterRuntimeDirectoryThen(const std::string& title) {
    g_runtimeDirNote = enterRuntimeDirectory();
    g_displayName = title;
    // A game of scripts opened or packed runs in another game's program ("Starter Game"): the window and the log say the
    // project's own name (its game.json title).
    if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project)
        if (const GameManifest manifest = currentProjectManifest(project); !manifest.title.empty()) g_displayName = manifest.title;
    return g_displayName;
}

} // namespace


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

std::chrono::steady_clock::time_point g_loadEndedAt{}; // when the load screen ended (the game frames under the start cover are timed from it)
double msSinceProgramStart() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_programStart).count(); }
} // namespace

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
        steps += (steps.empty() ? "" : ", ") + std::string(m.what) + " " + std::to_string(std::lround(m.ms - before)) + " ms";
        before = m.ms;
    }
    steps += (steps.empty() ? "" : ", ") + std::string("first picture ") + std::to_string(std::lround(at - before)) + " ms";
    log::get("Application")->info("window shows its first picture {:.0f} ms after the program started ({})", at, steps);
}

Application::Application(const std::string& title, uint32_t width, uint32_t height, float fixedUpdateHz)
    // The working directory is fixed before the window (the first member)
    // exists, so every relative path the engine opens afterwards resolves.
    : m_window(enterRuntimeDirectoryThen(title), width, height), m_fixedDt(1.0f / fixedUpdateHz) {
    log::init(g_displayName);
    installCoverageFlush();
    // The live link listens before anything heavy starts (the GPU, the modules), so a test that started this program can ping it
    // and read how far it got, instead of waiting on a program that is only slow.
    if constexpr (dev::kEnabled) // compiled out of shipping builds (tools/ci/check_no_dev_tools.py)
        if (dev::flag("KHY_LIVE") && !isExportedGame()) LiveLinkModule::startEarly();
    m_title = title;
    markStart("the window library and the window opened");
#if defined(__linux__) && !defined(__ANDROID__)
    // Pads and sticks start on a worker while the GPU device and passes are
    // made below and the modules start (khy/InputDevices.h startEarly; ~450 ms
    // with several HID devices plugged in). Nothing waits for it: the pads
    // join on the first frame after it is done.
    InputDevices::startEarly();
#endif
    if (!g_runtimeDirNote.empty()) log::get("Application")->info("{}", g_runtimeDirNote);
    m_replay = std::make_unique<ReplayRun>();
    if (const char* replay = dev::env("KHY_REPLAY"); replay && *replay) { // developer builds: watch a saved session
        std::string error;
        if (!playReplay(replay, &error)) log::get("Replay")->error("KHY_REPLAY: {}", error);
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
        const char* exeDir = khy::runtimeBasePath();
        const std::string folder = findAssetFolder("assets/locales", { "KHY_LOCALES_DIR" }, exeDir ? exeDir : "");
        if (!folder.empty()) {
            std::string errors;
            const int n = Localization::get().loadFolder(folder, &errors);
            log::get("Application")->info("{} language(s) from {}", n, folder);
            if (!errors.empty()) log::get("Application")->warn("{}", errors);
        }
        if (const char* forced = dev::env("KHY_LANGUAGE"); forced && *forced) Localization::get().setLanguage(forced);
        else Localization::get().useSystemLanguage();
        log::get("Application")->info("language: {}", Localization::get().language());
    }
    // Fail-safe (docs/SAFE_START.md): a reset asked for, or the third bad start in a row, moves the saved settings aside before anything
    // loads them, so a setting that crashes the game can never lock the player out.
    {
        const std::filesystem::path dir = std::filesystem::current_path();
        const crashguard::StartResult start = crashguard::onStart(dir, crashguard::resetAsked(dir));
        if (!start.message.empty()) {
            m_safeStartNotice = start.message;
            log::get("Application")->warn("{}", start.message);
        }
    }
    // Crash reports (docs/CRASH_REPORTS.md): a file in the crash folder when the game dies; nothing is sent.
    {
        crash::Options crashOptions;
        crashOptions.folder = crash::defaultFolder();
        crashOptions.app = title;
        if (const char* off = dev::env("KHY_NO_CRASH_REPORTS"); !(off && *off == '1')) {
            if (crash::install(crashOptions)) log::get("Application")->info("crash reports go to {}", crashOptions.folder);
            crash::setContext("language", Localization::get().language());
            Localization::get().onChange([] { crash::setContext("language", Localization::get().language()); });
            // KHY_CRASH_SERVER=host:port (development builds): send to a khy_server with the crashes role, as a game that
            // calls crash::setUploader(server::crashServerUploader(...)) does. Still only with the player's yes.
            if (const char* server = dev::env("KHY_CRASH_SERVER"); server && *server)
                crash::setUploader(server::crashServerUploader(server, dev::env("KHY_CRASH_GAME") ? dev::env("KHY_CRASH_GAME") : "khy"));
        }
    }
    m_target = detectHardwareTarget();
    log::get("Application")->info("Hardware target: {} ({}); platform backend: {}", m_target.target->name, m_target.reason,
                                  platform::backendName());
    // A settings.json next to the run (saved by an earlier run) can turn shadows or the render scale off: say so on the stamp.
    setBuildStampNote("target " + m_target.target->name + (std::filesystem::exists("settings.json") ? ", settings: saved file" : ""));
    {
        const char* profile = dev::env("KHY_UI_PROFILE");
        m_uiProfile = uiProfileForTarget(m_target.target->name, profile ? profile : "");
        log::get("Application")->info("UI profile: {}", uiProfileName(m_uiProfile));
    }
    {
        EngineSettings defaults = targetDefaultSettings();
        if (const char* all = dev::env("KHY_USE_EVERYTHING"); all && *all == '1') defaults.performance.useEverything = true;
        setResourceBudget(computeBudget(defaults, usableCpuCount()));
    }
    if (!startVulkan(title)) return; // the GL tier
    if (const char* env = dev::env("KHY_TONEMAP"); env && *env) {
        m_toneMapperOverride = parseToneMapper(env);
        if (!m_toneMapperOverride) log::get("Application")->warn("KHY_TONEMAP={} is not agx, aces, reinhard or none; ignored", env);
    }
    // KHY_REFLECTIONS=off|screen|khy|classic: that, whatever the settings say.
    if (const char* env = dev::env("KHY_REFLECTIONS"); env && *env) {
        m_reflectionsEnv = reflectionsFromName(env, Reflections::Off);
        setReflections(*m_reflectionsEnv);
    }
    // KHY_REFRACTIONS=0: see-through surfaces don't bend what's behind them, whatever the reflections (benchmarks).
    if (const char* env = dev::env("KHY_REFRACTIONS"); env && *env) m_refractionsOff = std::string(env) == "0";
    // KHY_REFLECT_ROUGHNESS=1: every surface up to that roughness reflects (benchmarks: the most work).
    if (const char* env = dev::env("KHY_REFLECT_ROUGHNESS"); env && *env)
        m_reflectionSettings.maxRoughness = std::clamp(static_cast<float>(khy::toDouble(env)), 0.01f, 1.0f);
    // KHY_CLUSTERS=0: every lit pixel walks all the many lights (benchmarks: what clustering saves).
    if (const char* env = dev::env("KHY_CLUSTERS"); env && *env) m_clustersOff = env[0] == '0';
    // KHY_CLUSTER_GRID=32x18x32@5: the cells of the many lights and decals (across x down x deep, @ the first
    // slice's end in metres; khy::ClusterGrid, default 24x14x32@4), to compare what finer or coarser cells cost.
    if (const char* env = dev::env("KHY_CLUSTER_GRID"); env && *env) {
        if (const std::optional<ClusterGrid> g = parseClusterGrid(env)) m_clusterGrid = *g;
        else log::get("Application")->warn("KHY_CLUSTER_GRID={}: not like 24x14x32 or 24x14x32@4; the default cells stay", env);
    }
    // KHY_SHADOW_RAYS=off|khy|classic|khy_software|classic_software: that, whatever the settings say.
    if (const char* env = dev::env("KHY_SHADOW_RAYS"); env && *env) {
        m_shadowRaysEnv = shadowRaysFromName(env, ShadowRays::Off);
        m_shadowRaysSoftwareEnv = shadowRaysSoftwareFromName(env);
        setShadowRays(*m_shadowRaysEnv, *m_shadowRaysSoftwareEnv);
    }
    if (const char* env = dev::env("KHY_SHADOW_LOD_BIAS"); env && *env) {
        m_shadowLodBiasEnv = std::clamp(khy::toInt(env), 0, 2);
        setShadowLodBias(*m_shadowLodBiasEnv);
    }
    // KHY_SHADOW_CACHE=n: the far sun-shadow cascade drawn every n frames (PF8; 1 = every frame), whatever the settings say.
    if (const char* env = dev::env("KHY_SHADOW_CACHE"); env && *env) {
        m_shadowCacheEnv = std::clamp(khy::toInt(env), 1, 8);
        setShadowCacheFrames(*m_shadowCacheEnv);
    }
    // KHY_CONTACT_STEPS=n (PF10, A/B on weak GPUs): samples of each contact-shadow march (default 16; the phone's pass took 4.5 ms).
    if (const char* env = dev::env("KHY_CONTACT_HALF"); env && *env) {
        m_contactShadowSettings.halfRate = env[0] == '1';
        m_contactHalfEnv = true;
    }
    if (const char* env = dev::env("KHY_CONTACT_STEPS"); env && *env) m_contactShadowSettings.steps = std::clamp(khy::toInt(env), 2, 64);
    if (const char* env = dev::env("KHY_CONTACT_SHADOWS"); env && *env) {
        m_contactShadowsEnv = env[0] == '1';
        setContactShadows(*m_contactShadowsEnv);
    } else {
        updateSceneDepthReadable(); // on by default: the march reads the depth
    }
    if (const char* env = dev::env("KHY_LIGHT_PROBES"); env && *env) m_lightProbesOn = env[0] != '0';
    if (const char* env = dev::env("KHY_PROBE_VISIBILITY"); env && *env) { // probe visibility (ENG-F01): that, whatever the settings say
        m_probeVisibilityEnv = env[0] != '0';
        m_probeVisibility = *m_probeVisibilityEnv;
    }
    // Volumetric clouds marched by the sky at full resolution instead of the half-resolution cloud pass (to compare).
    if (const char* env = dev::env("KHY_CLOUDS_FULL_RES"); env && env[0] == '1') m_cloudsFullRes = true;
    if (const char* env = dev::env("KHY_UPSCALER"); env && *env) {
        m_upscalerEnv = env;
        setUpscaler(env, 0.2f);
    }
    // KHY_FRAME_GENERATION=0/1: FSR 3 frame generation off or on, whatever the settings say.
    if (const char* env = dev::env("KHY_FRAME_GENERATION"); env && *env) {
        m_frameGenEnv = env[0] == '1';
        setFrameGeneration(*m_frameGenEnv);
    }
    if (const char* env = dev::env("KHY_BLOOM"); env && *env) {
        m_bloomEnv = env[0] == '1';
        setBloom(*m_bloomEnv);
    }
    if (const char* env = dev::env("KHY_DOF"); env && *env) {
        m_dofEnv = env[0] == '1';
        setDepthOfField(*m_dofEnv);
    }
    if (const char* env = dev::env("KHY_OCCLUSION"); env && *env) {
        m_occlusionEnv = env[0] == '1';
        setOcclusionCulling(*m_occlusionEnv);
    }
    if (const char* env = dev::env("KHY_MOTION_BLUR"); env && *env) {
        m_motionBlurEnv = env[0] == '1';
        setMotionBlur(*m_motionBlurEnv);
    }
    if (const char* env = dev::env("KHY_DOF_FOCUS"); env && *env) depthOfFieldSettings().focusDistance = std::strtof(env, nullptr); // metres
    if (const char* env = dev::env("KHY_TAA"); env && *env) {
        m_taaEnv = env[0] == '1';
        setTaa(*m_taaEnv);
    }
    if (const char* env = dev::env("KHY_SHADOW_SPLIT"); env && *env) m_shadowSplit = env[0] == '1';
    if (const char* env = dev::env("KHY_SCENE_SPLIT_PASSES"); env && *env) m_sceneSplitPasses = env[0] == '1';
    if (const char* env = dev::env("KHY_CMAA"); env && *env) {
        m_cmaaEnv = env[0] == '1';
        setCmaa(*m_cmaaEnv);
    }
    if (const char* env = dev::env("KHY_FXAA"); env && *env) {
        m_fxaaEnv = env[0] == '1';
        setFxaa(*m_fxaaEnv);
    }
    if (const char* env = dev::env("KHY_SMAA"); env && *env) {
        m_smaaEnv = env[0] == '1';
        setSmaa(*m_smaaEnv);
    }
    if (const char* env = dev::env("KHY_MIST_FOG_GRID"); env && (env[0] == '0' || env[0] == '1')) {
        m_groundMistFogGridEnv = env[0] - '0';
        m_groundMistFogGrid = env[0] == '1';
    }
    if (const char* env = dev::env("KHY_VOLUMETRIC_FOG"); env && env[0] == '1') {
        m_volumetricFogEnv = true;
        setVolumetricFog(true);
    }
    if (const char* env = dev::env("KHY_GI"); env && (env[0] == '1' || env[0] == '2' || env[0] == '3')) {
        m_screenGiEnv = true;
        setScreenGi(true);
        m_screenGiSettings.shadeOnly = env[0] == '2'; // KHY_GI=2: shade only (fast), AO-B
        if (env[0] == '3') { // KHY_GI=3: the noisy few-sample pass (AO-C), used while TAA or FSR 2 is on
            // The settings stay the clean ones (the KHY_GI=1 picture, used when no temporal filter is on); the noisy pass takes its
            // own few samples when it runs (KHY_GI_NOISY_SLICES / KHY_GI_NOISY_STEPS, 2 and 4).
            m_screenGiSettings.noisy = true;
        }
    }
    if (const char* env = dev::env("KHY_GI_NOISY_SLICES"); env && *env) m_screenGiNoisySlices = std::clamp(khy::toInt(env), 1, 16);
    if (const char* env = dev::env("KHY_GI_NOISY_STEPS"); env && *env) m_screenGiNoisySteps = std::clamp(khy::toInt(env), 1, 32);
    m_mood = std::make_unique<Mood>();
    if (const char* env = dev::env("KHY_MOOD"); env && *env) m_moodOverride = env;

    startVulkanResources();
    markStart("engine set-up");
}

namespace {

// Quitting must never hang (Kees, 2026-09-28: SUPER+Q left racing stuck
// after "FEMFX scene destroyed" until it was killed). Once the main loop
// has ended, a watchdog gives the teardown QuitClock::kGraceSeconds; past that it
// says on stderr which step never finished (the log is closed by then)
// and ends the process. The step names are string literals (a module's
// name() too), so the watchdog can read them while the main thread
// destroys things.
// The grace and the film rule: khy/QuitWatchdog.h (QuitClock). While a KHY_VIDEO_RECORD film is being finished
// (g_filmFinishing) the clock waits: ending the process then left a 0-byte film (G239, row 30).
std::atomic<bool> g_filmFinishing{ false };
std::atomic<const char*> g_quitStep{ nullptr };
std::atomic<const char*> g_quitModule{ nullptr };

void quitStep(const char* step, const char* module = nullptr) {
    g_quitModule.store(module);
    g_quitStep.store(step);
}

// A line every few seconds that the main loop is still going: its frame, frames a second, paused or not, and the window
// events since the last line. On Android every 10 s (a phone's logcat, tag khy, then tells a stuck loop from a paused
// menu that a tap doesn't reach); elsewhere with KHY_HEARTBEAT=<seconds>.
std::atomic<uint64_t> g_heartbeatEvents{ 0 };

void heartbeat(bool paused) {
    static const double every = [] {
        if (const char* v = dev::env("KHY_HEARTBEAT"); v && *v) return std::max(0.0, khy::toDouble(v));
#if defined(__ANDROID__)
        return 10.0;
#else
        return 0.0;
#endif
    }();
    if (every <= 0.0) return;
    using Clock = std::chrono::steady_clock;
    static Clock::time_point last = Clock::now();
    static uint64_t frame = 0, frameAtLast = 0;
    ++frame;
    const double seconds = std::chrono::duration<double>(Clock::now() - last).count();
    if (seconds < every) return;
    log::get("Engine")->info("heartbeat: frame {}, {:.1f} frames a second, {}, {} window events since the last", frame,
                             static_cast<double>(frame - frameAtLast) / seconds, paused ? "paused" : "running", g_heartbeatEvents.exchange(0));
    last = Clock::now();
    frameAtLast = frame;
}

void startQuitWatchdog() {
    quitStep("finishing the last frame");
    std::thread([] {
        QuitClock clock;
        constexpr double kTick = 0.25;
        while (!clock.tick(kTick, g_filmFinishing.load())) std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const char* step = g_quitStep.load();
        const char* module = g_quitModule.load();
        std::fprintf(stderr, "[khy][warning]: quitting took longer than %d s, stuck while %s%s%s; ending the process (please report this)\n",
                     static_cast<int>(clock.teardownSeconds()), step ? step : "?", module ? " " : "", module ? module : "");
        std::fflush(stderr);
        std::_Exit(0);
    }).detach();
}

} // namespace

DeviceInfo Application::deviceInfo() const {
    DeviceInfo i;
    const platform::DeviceHints hints = platform::deviceHints();
    i.gpu = m_gpuName;
    i.targetName = m_target.target ? m_target.target->name : std::string();
    i.targetLabel = m_target.target ? m_target.target->displayName : std::string();
    i.cores = hints.logicalCores;
    i.ramMb = hints.systemRamMb;
    return i;
}

Application::~Application() {
    crashguard::markStable(std::filesystem::current_path()); // reached by a normal exit: the next start is a normal one
    if (m_videoRec) { // quitting while recording: the file is written with what was recorded
        // The quit watchdog (started at the end of run()) waits while the film is finished (khy/QuitWatchdog.h).
        const char* was = g_quitStep.load();
        quitStep("finishing the film (KHY_VIDEO_RECORD)");
        g_filmFinishing.store(true);
        std::string why;
        if (!stopVideoRecording(&why)) log::get("Video")->error("recording at quit: {}", why);
        g_filmFinishing.store(false);
        g_quitStep.store(was);
    }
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
    // khy_demo shutdown ("vkDestroyBuffer(): can't be called on
    // VkBuffer ... that is currently in use by VkCommandBuffer"),
    // found specifically because this session installed real
    // validation layers for the first time — this exact bug had
    // presumably always been there, just never visible before (it
    // never actually crashed, only mildly corrupted GPU-side state
    // that happened not to matter for a process about to exit anyway).
    if (m_renderer) {
        gpu().waitIdle();
    }
    // The load screen's logo holds GPU objects: it goes now, while the device and the modules it reaches through gpu()
    // are all still there. Left to the member teardown, it ran after them when run() threw (a window that cannot present,
    // the Windows ssh session of BUG-096) and its destructor read freed memory.
    m_loadIntro.reset();
    m_startCover.reset();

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
    if (m_renderer) renderer().releaseRetired();

    // The shadow map descriptor infrastructure created in the
    // constructor above -- destroyed here, after every module's own
    // shutdown() (which might reference m_shadowMapGroup via
    // RenderContext during its own teardown) but safely, since the
    // waitDeviceIdle() at the top of this destructor already
    // guarantees nothing is still using it on the GPU by this point.
    for (auto& [path, image] : m_guiImages) DebugUi::removeTexture(image.id); // the panels' side first, then the textures
    m_guiImages.clear();
    for (auto& [key, images] : m_guiPixels)
        for (GuiImage& image : images) DebugUi::removeTexture(image.id);
    m_guiPixels.clear();
    gui::setImageProvider({});
    gui::setPixelsProvider({});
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
        if (m_device) gpu().savePipelineCache();
        const rhi::Device::PipelineStats ps = m_device ? gpu().pipelineStats() : rhi::Device::PipelineStats{};
        log::get("PipelineCache")->info("{} pipelines built this run in {:.0f} ms", ps.built, ps.buildMs);
    }
    quitStep("flushing the log");
    if (!log::shutdownWithin(2000)) { // flush the async queue before the process exits, but never wait for it for ever
        // The logger's thread is stuck in a write to stdout that nobody reads (a pipe left unread): what is left to do is
        // end the process; the engine, the GPU and every module are already shut down by now.
        std::fprintf(stderr, "[khy][warning]: the log could not be flushed within 2 s (is the program's output being read?); ending the process\n");
        std::fflush(stderr);
        std::_Exit(0);
    }

    // The modules' destructors (worker threads join here: physics, skinning,
    // networking, audio), one at a time so a stuck one is named; then the
    // members below (the renderer, then the window and the window library).
    for (auto& m : m_modules) {
        quitStep("destroying", m->name());
        m.reset();
    }
    m_modules.clear();
    quitStep("closing the renderer, the window and the window library");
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

// The most GPU passes a frame hands to the benchmark report (the renderer times at most 384 zones).
constexpr size_t kMaxBenchGpuPasses = 64;
} // namespace


void Application::safeInvoke(Module* m, const char* stage, const std::function<void()>& fn) {
    if (m_faultedModules.count(m)) return;
    // What this module makes now (particle pools, effect libraries) is listed under its name in the editor.
    const editor::watch::OwnerScope owner(dev::kEnabled ? m->name() : nullptr);
    const bool timed = m_bench && !m_benchModuleIndex.empty();
    // Every module call is timed, always: the Performance panel's per-module
    // table and a capture's zones come from this (khy/Profiler.h).
    const auto started = std::chrono::steady_clock::now();
    const size_t brokenBefore = m_brokenModuleInfos.size();
    Profiler& profiler = Profiler::get();
    const uint32_t zoneId = profiler.moduleZone(m->name(), stage);
    // The calls that record GPU commands are timed on the GPU too ("gpu: Water.render").
    int gpuZone = -1;
    if (m_renderer && isGpuStage(stage)) {
        auto [it, added] = m_gpuZoneIds.try_emplace(zoneId, 0u);
        if (added) it->second = profiler.intern("gpu: " + profiler.name(zoneId));
        gpuZone = renderer().beginGpuZone(it->second);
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
    if (m_faultedModules.count(m)) {
        try {
            m->switchedOff();
        } catch (const std::exception& e) {
            log::get(m->name())->error("and it could not keep its work: {}", e.what());
        } catch (...) {
            log::get(m->name())->error("and it could not keep its work");
        }
    }
    if constexpr (Profiler::kTracy) profiler.tracyEnd(tracyZone);
    if (gpuZone >= 0) renderer().endGpuZone(gpuZone);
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

void Application::resolveInitOrder() {
    // KHY_HOT_MODULES=a.so;b.so: game code to rebuild while the game runs (khy/HotModule.h, docs/HOT_RELOAD.md).
    if (std::none_of(m_modules.begin(), m_modules.end(), [](const auto& m) { const auto* h = dynamic_cast<const HotModuleHost*>(m.get()); return h && h->fromEnvironment(); }))
        for (const std::string& lib : hotModulesFromEnvironment()) m_modules.push_back(std::make_unique<HotModuleHost>(lib, true));
    if (m_glFrame) {
        // The GL tier runs the modules that draw there, and those whose
        // required modules all stay; the rest are kept (the game may hold
        // them) but never started or called. The log says what each one
        // takes with it (task 205: a clear line, not a silent gap).
        std::string leftOut;
        for (bool changed = true; changed;) {
            changed = false;
            for (auto it = m_modules.begin(); it != m_modules.end();) {
                bool keep = (*it)->drawsOnGlTier();
                std::string why = keep ? std::string() : std::string((*it)->glTierLoss());
                for (const auto& dep : (*it)->dependencies()) {
                    if (!keep || !dep.required) continue;
                    bool present = false;
                    for (const auto& other : m_modules) {
                        const Module& o = *other;
                        present = present || std::type_index(typeid(o)) == dep.type;
                    }
                    keep = present;
                    if (keep) continue;
                    why = "needs ";
                    for (const auto& gone : m_glLeftOut) {
                        const Module& g = *gone;
                        if (std::type_index(typeid(g)) == dep.type) why += g.name();
                    }
                    if (why == "needs ") why += "a module that is not there";
                }
                if (keep) {
                    ++it;
                    continue;
                }
                leftOut += (leftOut.empty() ? "" : ", ") + std::string((*it)->name()) + (why.empty() ? std::string() : " (" + why + ")");
                m_glLeftOut.push_back(std::move(*it));
                it = m_modules.erase(it);
                changed = true;
            }
        }
        if (!leftOut.empty()) log::get("Application")->info("GL tier: left out {}; they need the Vulkan renderer", leftOut);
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

void Application::reportLoading(float fraction, const std::string& what) {
    if (!m_loadIntro) return;
    m_loadProgress.sub(fraction, what);
    drawLoadFrame(false);
}

bool Application::setMood(const std::string& nameOrPath, std::string* error) {
    return loadMoodFor(nameOrPath, MoodAsker::Game, error);
}

void Application::clearMood() {
    if (!m_moodOverride.empty()) return; // KHY_MOOD stands in for every mood the game asks for (docs/MOODS.md)
    const Lighting plain;
    m_lighting.sky = plain.sky;
    m_lighting.fog = plain.fog;
    m_lighting.grade = plain.grade;
    m_lighting.lut = nullptr;
    m_lighting.exposure = 1.0f;
    // A plain white sun from above and to the side, and a soft even light under it: shapes show their sides in Play as
    // they do in the editor (Kees 2026-11-25: "Play is flat grey"), with no sky, fog or colour look.
    m_lighting.lights[0] = plain.lights[0];
    m_lighting.lights[0].color = glm::vec3(1.0f);
    m_lighting.lights[0].intensity = 0.85f;
    m_lighting.plainSun = true;
    m_lighting.lights[1].enabled = false;
    m_lighting.ambientColor = glm::vec3(0.35f);
    *m_mood = Mood{};
    log::get("Application")->info("no mood: a plain white sun and an even light (game.json \"mood\": \"none\")");
}

bool Application::pickMood(const std::string& nameOrPath, std::string* error) {
    return loadMoodFor(nameOrPath, MoodAsker::Tool, error);
}

bool Application::loadMoodFor(const std::string& nameOrPath, MoodAsker from, std::string* error) {
    const std::string name = moodToLoad(nameOrPath, from, m_moodOverride);
    if (name.empty()) return true; // the game asked, KHY_MOOD wins (applied in run())
    std::string err;
    std::optional<Mood> mood = loadMood(name, &err);
    if (!mood) {
        log::get("Application")->warn("{}", err);
        if (error) *error = err;
        return false;
    }
    mood->applyTo(m_lighting);
    m_lighting.plainSun = false; // the mood's own sun from now on
    *m_mood = std::move(*mood);
    log::get("Application")->info("mood '{}' ({})", m_mood->name, m_mood->file.generic_string());
    return true;
}

void Application::setMoodValues(const Mood& mood) {
    *m_mood = mood;
    m_mood->applyTo(m_lighting);
    m_lighting.plainSun = false;
}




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
        renderer().enableCapture();
    } else if (options.screenshots) {
        log::get("Benchmark")->warn("benchmark: no screenshots on the GL tier (frame times only)");
    }
    log::get("Benchmark")->info("benchmark: {:.0f} s warm-up, then {:.0f} s measured{}", options.warmup, options.seconds,
                                options.uncapped ? ", uncapped (no vsync, no frame cap)" : "");
}

bool Application::startMeasure(const BenchOptions& options, bool quitWhenDone, MeasureDoneFn done) {
    if (m_bench) return false;
    startBenchmark(options);
    m_benchQuit = false; // finishMeasure writes the report and calls `done` first, then quits if asked
    m_benchQuitAfter = quitWhenDone;
    m_benchDone = std::move(done);
    if (m_benchStarted) prepareBenchmark(std::vector<double>(m_initOrder.size(), 0.0));
    return true;
}

void Application::prepareBenchmark(std::vector<double> initMs) {
    std::vector<std::string> names;
    m_benchModuleIndex.clear();
    for (Module* m : m_initOrder) {
        m_benchModuleIndex[m] = static_cast<int>(names.size());
        names.push_back(m->name());
    }
    initMs.resize(names.size(), 0.0);
    m_bench->setModules(std::move(names), std::move(initMs));
    for (const BrokenModuleInfo& b : m_brokenModuleInfos) m_bench->addEvent("module " + b.moduleName + " disabled in " + b.stage + "()");
    if (m_bench->options().uncapped) {
        m_benchBudgetBefore = m_budget;
        m_benchVsyncBefore = m_renderer && renderer().vsync();
        ResourceBudget b = m_budget;
        b.frameRateLimit = 0.0f;
        b.backgroundFrameRate = 0.0f;
        setResourceBudget(b);
        if (m_renderer) renderer().setVSync(false);
    }
}

void Application::finishMeasure() {
    std::string summary;
    const std::string path = writeBenchmarkReport(&summary);
    if (m_benchBudgetBefore) {
        setResourceBudget(*m_benchBudgetBefore);
        if (m_renderer) renderer().setVSync(m_benchVsyncBefore);
        m_benchBudgetBefore.reset();
    }
    m_bench.reset();
    m_benchShots.reset();
    m_benchModuleIndex.clear();
    m_benchQuit = true;
    if (MeasureDoneFn done = std::move(m_benchDone)) done(path, summary);
    m_benchDone = nullptr;
    if (m_benchQuitAfter) m_window.postQuit();
    m_benchQuitAfter = false;
}

std::string Application::writeBenchmarkReport(std::string* summary) {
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
    if (const char* item = dev::env("KHY_BENCH_ITEM"); item && *item) config.emplace_back("suite_item", item);
    if (m_renderer) {
        const glm::uvec2 extent = renderer().renderSize();
        config.emplace_back("render_resolution", std::to_string(extent.x) + "x" + std::to_string(extent.y));
        config.emplace_back("render_scale", khy::floatText(double(m_budget.renderScale)).substr(0, 4));
        config.emplace_back("msaa", std::to_string(renderer().msaaSamples()));
        config.emplace_back("vsync", renderer().vsync() ? "on" : "off");
    } else if (m_glFrame) { // the GL tier: no Vulkan renderer, the window's size
        int w = 0, h = 0;
        m_window.getFramebufferSize(w, h);
        const rhi::GlDevice::Caps& caps = m_glFrame->device().caps();
        config.emplace_back("renderer", "gl: " + caps.version + " on " + caps.renderer);
        config.emplace_back("render_resolution", std::to_string(w) + "x" + std::to_string(h));
    }
    config.emplace_back("frame_cap", m_frameRateLimit > 0.0f ? std::to_string(static_cast<int>(m_frameRateLimit)) : "none");
    config.emplace_back("worker_threads", std::to_string(m_budget.workerThreads));
    config.emplace_back("step_threads", std::to_string(m_budget.stepThreads));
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
    const nlohmann::json report = m_bench->toJson(systemInfo(), config, broken);

    const std::filesystem::path file = dir / (name + ".json");
    std::ofstream out(file, std::ios::binary);
    out << report.dump(1) << "\n";
    if (!out) {
        logger->error("benchmark: could not write {}", toUtf8(file));
        return {};
    }
    if (summary) *summary = BenchRecorder::summaryLine(report);
    const auto& sum = report["summary"];
    logger->info("benchmark: {} frames, {:.1f} fps avg, {:.1f} fps 1% low, {} hitch(es), verdict {}; report {}", sum["frames"].get<int>(),
                 sum["fps_avg"].get<double>(), sum["fps_1pct_low"].get<double>(), sum["hitches"]["count"].get<int>(),
                 sum["verdict"].get<std::string>(), toUtf8(std::filesystem::absolute(file, ec)));
    // The same run against the 60 fps budget, in words a person comparing PCs reads (row 33).
    if (const std::string budget = BenchRecorder::budgetLine(report); !budget.empty()) logger->info("benchmark: {}", budget);
    return toUtf8(std::filesystem::absolute(file, ec));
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
    if (!renderer().canCapture()) {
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
    {
        // G650: which build this is, and what the play-games stamp next to it says (khy/BuildCommit.h).
        const BuildStamp& b = buildStamp();
        // The program file itself (G653: a capture of Kreative Destruction or Chaos Buddies must come from play-games, where
        // the paid art is; tools/ci/check_capture_log.py reads this line).
        std::error_code pe;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", pe);
        log::get("Application")->info("program: {}", pe ? std::string(runtimeBasePath()) : self.string());
        if (b.file.empty()) log::get("Application")->info("{} (no build-stamp.txt next to the program)", b.line());
        else if (b.mismatch) log::get("Application")->error("{} - build-stamp {} names another commit", b.line(), b.file);
        else log::get("Application")->info("{}, as build-stamp says ({})", b.line(), b.file);
    }
    // The live editor (ED2) in every game's developer build: F2 over the running game.
    if constexpr (dev::kEnabled) {
        bool have = false;
        for (const auto& m : m_modules) have = have || dynamic_cast<EditorModule*>(m.get()) != nullptr;
        // An exported game has no editor, no live link and no free drone camera, whatever keys or settings it is given
        // (docs/EXPORT.md): they are developer tools.
        if (isExportedGame()) log::get("Application")->info("the editor is not available in an exported game (F2 and KHY_EDITOR do nothing)");
        if (!have && !isExportedGame()) addModule<EditorModule>();
        // Pictures for the editor's asset browser (task 66): only when the editor opens at start (KHY_EDITOR=1, ./khy editor),
        // so a game run alone pays nothing for them, and only where models are drawn.
        if (const char* ed = dev::env("KHY_EDITOR"); ed && *ed == '1') {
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
        if (!drone && !isExportedGame()) addModule<DroneCameraModule>();
        // The developer console (Kees 6 Dec): ~ over every game, commands from the engine and the game's scripts.
        bool console = false;
        for (const auto& m : m_modules) console = console || dynamic_cast<DevConsoleModule*>(m.get()) != nullptr;
        // In an export only for a proof build that asks (KHY_DEV_CONSOLE=1, khy/RuntimeFolder.h devConsoleAllowed): phone proof
        // runs need KHY_SCENARIO, which the console runs. Never in a public or store export.
        if (!console && devConsoleAllowed()) addModule<DevConsoleModule>();
        if (isExportedGame()) {
            if (devConsoleAllowed()) log::get("Application")->info("developer console on in this proof build (KHY_DEV_CONSOLE=1): KHY_SCENARIO runs");
            else if (isProofExport()) log::get("Application")->info("developer console off in this proof build: KHY_DEV_CONSOLE=1 turns it on (KHY_SCENARIO needs it)");
            else log::get("Application")->info("the developer console is not available in an exported game (KHY_SCENARIO does nothing)");
        }
        // The live link (task 227): KHY_LIVE=1 lets ./khy live and AI agents talk to this run.
        if (dev::flag("KHY_LIVE") && !isExportedGame()) addModule<LiveLinkModule>();
    }
    resolveInitOrder();
    // The profiler (khy/Profiler.h): this thread is "main"; a capture also
    // samples the GPU time and the memory once a frame; KHY_PROFILE=file or
    // file:frames starts one now (600 frames unless it says).
    Profiler::get().nameThisThread("main");
    {
        if (m_glFrame) {
            crash::setContext("gpu", m_glFrame->device().caps().renderer + " (" + m_glFrame->device().caps().version + ")");
        } else {
            crash::setContext("gpu", gpu().name());
        }
        crash::setContext("hardware tier", m_target.target->name);
        crash::setContext("backend", platform::backendName());
        std::string names;
        for (Module* m : m_initOrder) names += (names.empty() ? "" : ", ") + std::string(m->name());
        crash::setContext("modules", names);
    }
    if (!m_glFrame) Profiler::get().setCounterSource([this](Profiler& p) {
        const uint32_t gpuMs = p.intern("GPU frame ms"), rss = p.intern("Process memory MB"), vram = p.intern("GPU memory MB");
        if (const float g = renderer().lastGpuFrameTimeMs(); g >= 0.0f) p.counter(gpuMs, static_cast<double>(g));
        if (const double r = platform::residentMemoryMb(); r > 0.0) p.counter(rss, r);
        p.counter(vram, gpu().usedMemoryMb());
    });
    // Accessibility (docs/ACCESSIBILITY.md): the colour-blind correction goes
    // to the tone-map pass, and "reduce motion" turns motion blur off.
    // KHY_COLORBLIND=deuteranopia (or protanopia, tritanopia) forces a mode for a screenshot.
    auto applyAccessibility = [this] {
        const Accessibility::Options& o = Accessibility::get().options();
        std::string mode = o.colorBlind;
        float strength = o.colorBlindStrength;
        if (const char* forced = dev::env("KHY_COLORBLIND"); forced && *forced) {
            mode = forced;
            strength = 1.0f;
        }
        const auto rows = Accessibility::colorMatrixRows(mode, strength);
        m_colorRows = { rows[0], rows[1], rows[2] };
        if (!m_renderer) return; // the GL tier: read by its tone map, no motion blur
        renderer().setColorRows(m_colorRows);
        setMotionBlur(m_motionBlurRequested);
    };
    const char* crashTest = dev::env("KHY_TEST_CRASH");
    int crashTestFrames = 0;
    const int accessibilityListener = Accessibility::get().onChange(applyAccessibility);
    applyAccessibility();
    // KHY_PROFILE=file[:frames][@start]: a capture now, or from frame `start` (Profiler::parseEnvCapture).
    std::optional<Profiler::CaptureOptions> pendingCapture;
    uint64_t pendingCaptureFrame = 0;
    auto startEnvCapture = [](const Profiler::CaptureOptions& options) {
        std::string error;
        if (!Profiler::get().startCapture(options, &error)) log::get("Profiler")->warn("KHY_PROFILE: {}", error);
        else log::get("Profiler")->info("capturing {} frames to {}", options.frames, options.path);
    };
    if (const char* env = dev::env("KHY_PROFILE"); env && *env) {
        Profiler::CaptureOptions options;
        int startFrame = 0;
        if (!Profiler::parseEnvCapture(env, options, startFrame)) {
            log::get("Profiler")->warn("KHY_PROFILE: no file name in '{}'", env);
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
    // The models the last start loaded: read and parsed on workers from now, behind the logo (khy/ModelPrefetch.h).
    const std::string prefetchList = modelprefetch::listFile(m_title);
    modelprefetch::start(prefetchList);
    // and their textures, decoded the same way (khy/TexturePrefetch.h)
    const std::string texturePrefetchList = texprefetch::listFile(m_title);
    texprefetch::start(texturePrefetchList);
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
        live::setStage(m->name()); // what a ping says while this module starts up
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
    const auto endStart = BenchClock::now();
    endLoadScreen();
    g_loadEndedAt = BenchClock::now();
    {
        // Where the start went, slowest first, so a log from any machine names what to cut (CB PC: 2.2 s "modules").
        std::vector<size_t> order(m_initOrder.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return initMs[a] > initMs[b]; });
        double sum = 0;
        for (double ms : initMs) sum += ms;
        std::string top;
        for (size_t k = 0; k < std::min<size_t>(6, order.size()); ++k)
            top += fmt::format("{}{} {:.0f}", k ? ", " : "", m_initOrder[order[k]]->name(), initMs[order[k]]);
        const double total = msSince(loadStart, BenchClock::now());
        const double endMs = msSince(endStart, BenchClock::now());
        log::get("Loading")->info("started in {:.0f} ms (the modules' init and afterInit): modules {:.0f} ms (slowest: {}), "
                                  "the load screen's last picture and the logo's end {:.0f} ms, the rest (load frames) {:.0f} ms",
                                  total, sum, top, endMs, std::max(0.0, total - sum - endMs));
    }
    bool prefetchDone = false; // (below, in the loop)
    // KHY_REPLAY_VERIFY=verdict.json (with KHY_REPLAY): check the run instead
    // of watching it, as fast as the machine goes; the recorded time steps keep it exact.
    if (const char* verdict = dev::env("KHY_REPLAY_VERIFY"); verdict && *verdict && m_replay->playing) {
        m_replay->verifying = true;
        m_replay->verdictPath = verdict;
        setRecordReplay(false);
        ResourceBudget b = m_budget;
        b.frameRateLimit = 0.0f;
        b.backgroundFrameRate = 0.0f;
        setResourceBudget(b);
        if (m_renderer) renderer().setVSync(false);
        log::get("Replay")->info("verifying {}: {} frame(s), verdict to {}", m_replay->playbackPath, m_replay->playback.dts.size(), m_replay->verdictPath);
    }
    // What loading built, kept for the next start (docs/OPTIMIZATION.md #57).
    {
        if (m_device) gpu().savePipelineCache();
        const rhi::Device::PipelineStats ps = m_device ? gpu().pipelineStats() : rhi::Device::PipelineStats{};
        log::get("PipelineCache")->info("{} pipelines built in {:.0f} ms ({} KB cached from the last run)", ps.built, ps.buildMs,
                                        ps.loadedBytes / 1024);
        if (m_bench) {
            char line[128];
            std::snprintf(line, sizeof line, "pipelines %u built in %.0f ms, %zu KB from disk", ps.built, ps.buildMs, ps.loadedBytes / 1024);
            m_bench->addEvent(line);
        }
    }
    if (m_bench) {
        prepareBenchmark(std::move(initMs));
        m_benchBudgetBefore.reset(); // KHY_BENCHMARK ends the game: nothing to give back
    }
    m_benchStarted = true;
    // After init(): a game that picks its mood while starting up is overridden.
    if (!m_moodOverride.empty()) pickMood(m_moodOverride);
    // KHY_HIDE_UI=1: start with every module's panels hidden (clean
    // screenshots and recordings; modules that toggle panels, e.g. F1 in
    // the sandbox, can still show them).
    if (dev::flag("KHY_HIDE_UI"))
        for (Module* m : m_initOrder) m->setUiVisible(false);

    m_harness = Harness::fromEnvironment();
    if (m_harness) {
        if (!m_harness->shots.empty()) {
            if (m_renderer) {
                renderer().enableCapture();
                // .ppm shots keep a 10-bit swapchain's ten bits (task 133e: night videos without 8-bit steps).
                if (std::any_of(m_harness->shots.begin(), m_harness->shots.end(),
                                [](const harness::ShotPlan& p) { return harness::ShotWriter::deepPath(p.path); }))
                    renderer().enableDeepCapture();
            } else {
                m_glFrame->setSkyAsync(false); // the reflections in the first picture
            }
            // A recording (KHY_SHOTS) shows the frame-rate readout in its video: with vsync on, the readout counted the wait for the
            // display and read 63 fps where the benchmark measures 168 (task 15k). Recordings run without vsync and without the frame
            // cap, as the replay check does; the game's time is the fixed step anyway, so nothing runs faster than it should.
            ResourceBudget b = m_budget;
            b.frameRateLimit = 0.0f;
            b.backgroundFrameRate = 0.0f;
            setResourceBudget(b);
            if (m_renderer) renderer().setVSync(false);
            log::get("TestHarness")->info("recording: no vsync and no frame cap, so the readout shows the game's own frame rate");
        }
        m_harness->pushDue(m_window);
    }
    harness::setLiveInputBlocked(inputTapePlaying());
    m_replay->pushDue(m_window);

    // KHY_VIDEO_RECORD=<file.webm>: record from the first frame (./khy record; _SECONDS stops it, _FPS, _QUALITY, _SPEED).
    if (const char* rec = dev::env("KHY_VIDEO_RECORD"); rec && *rec) {
        auto num = [](const char* name, int fallback) {
            const char* v = dev::env(name);
            return v && *v ? khy::toInt(v) : fallback;
        };
        std::string why;
        if (startVideoRecording(rec, num("KHY_VIDEO_RECORD_FPS", 30), num("KHY_VIDEO_RECORD_QUALITY", 30), num("KHY_VIDEO_RECORD_SPEED", 8), &why)) {
            if (const char* s = dev::env("KHY_VIDEO_RECORD_SECONDS"); s && *s) m_videoRec->stopAt = khy::toDouble(s);
        }
    }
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
    bool benchFinish = false; // a startMeasure run's time is up: its report after this frame's bench block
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
    // Waits for the whole GPU queue (khy/QueueWait.h): those while loading don't count; in a running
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
        if (m_dynamicResolution && m_renderer && !m_glFrame) stepDynamicResolution();
        foldQueueWaits();
        // The staging buffers of the uploads the GPU has done (khy/UploadQueue.h, task 217b).
        if (!m_glFrame) gpu().collectUploads();

        // In the background the governor's cap wins (a paused game in
        // another window shouldn't keep a core and the GPU busy).
        float limit = m_frameRateLimit;
        const bool background = m_window.background() && !m_keepFullSpeed;
        if (background && m_budget.backgroundFrameRate > 0.0f)
            limit = limit > 0.0f ? std::min(limit, m_budget.backgroundFrameRate) : m_budget.backgroundFrameRate;
        limit = loopLimit(limit, m_nothingShown); // a minimised window: no display to wait for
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
        // KHY_TEST_CRASH=segv|abort|throw: dies on the 20th frame, to see what a crash report holds (docs/CRASH_REPORTS.md).
        if (crashTest && ++crashTestFrames == 20) {
            const std::string how = crashTest;
            if (how == "abort") std::abort();
            if (how == "throw") throw std::runtime_error("KHY_TEST_CRASH: a test exception nobody catches");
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
            m_window.postQuit();
        }
        harness::setLiveInputBlocked(inputTapePlaying()); // a replay or test tape plays: only its events count
        m_replay->pushDue(m_window);
        if (m_harness) {
            ++m_harness->frame;
            m_harness->pushDue(m_window);
            // Quit once the frame count is reached and the last screenshot has come back from the GPU.
            const bool shotsDone = m_harness->handedShots >= m_harness->shots.size() || m_harness->frame >= m_harness->quitAt + 10;
            if (m_harness->quitAt && m_harness->frame >= m_harness->quitAt && shotsDone) {
                m_window.postQuit();
                m_harness->quitAt = 0;
            }
        }
    };
    while (m_window.pollEvents([this](const SDL_Event& e) {
        ++g_heartbeatEvents;
        if (m_harness && m_harness->recording) m_harness->tape.record(m_harness->frame, e);
        if (m_replay->record) m_replay->recording.tape.record(m_replay->frame, e);
        if (m_bench) {
            if (const std::string note = rawEventBenchNote(e); !note.empty()) m_bench->addEvent(note);
        }
        if (m_intro.leftover(e)) return; // the end of the press that skipped the intro
        InputEvent in;
        bool mapped = toInputEvent(e, in);
        in.window = m_window.windowOf(e); // G640: 0 the main window, else an extra window's id
        // WindowClosed is an extra window's close button: modules hear it, then it closes (after the pump, below) and the
        // run goes on. The main window's close is the Quit it always was.
        if (mapped && in.type == EventType::WindowClosed && in.window == 0) mapped = false;
        // A controller, keyboard or mouse coming or going has no InputEvent (a game never hears it), so no module passes
        // it on: the input devices take it here. Without this a pad plugged in after the start was never opened.
        if (!mapped)
            if (auto* input = getModule<InputModule>()) input->devices().handleEvent(e);
        m_dispatching = &e;
        m_dispatchingIn = mapped ? &in : nullptr;
        if (mapped)
            for (const auto& [id, claim] : m_eventClaims)
                if (claim(in)) {
                    m_dispatching = nullptr;
                    m_dispatchingIn = nullptr;
                    return;
                }
        if (m_debugUi && mapped && in.window == 0) m_debugUi->processEvent(in); // the panels are the main window's
        if (mapped) {
            const bool playerInput = in.type == EventType::KeyDown || in.type == EventType::KeyUp || in.type == EventType::TextInput ||
                                     in.type == EventType::TextEditing || in.type == EventType::MouseMove || in.type == EventType::MouseDown ||
                                     in.type == EventType::MouseUp || in.type == EventType::MouseWheel || in.type == EventType::PadButtonDown ||
                                     in.type == EventType::PadButtonUp || in.type == EventType::PadAxisMove || in.type == EventType::TouchDown ||
                                     in.type == EventType::TouchUp || in.type == EventType::TouchMove ||
                                     in.type == EventType::JoystickButtonDown || in.type == EventType::JoystickButtonUp;
            for (Module* m : m_initOrder)
                if (!m_gameInputBlocked || !playerInput || m->hearsInputWhileEditing()) safeInvoke(m, "onInput", [&] { m->onInput(in); });
        }
        m_dispatching = nullptr;
        m_dispatchingIn = nullptr;
    })) {
        for (int id : m_window.takeCloseRequests()) closeWindow(id); // G640: after modules heard WindowClosed
        // The start's models are noted for the next start's prefetch until the first match is built (a lobby builds
        // its field a few seconds in): 20 s after the load, the list is written and what nobody asked for dropped.
        if (!prefetchDone && std::chrono::steady_clock::now() - loadStart > std::chrono::seconds(20)) {
            prefetchDone = true;
            modelprefetch::finishStart(prefetchList);
            texprefetch::finishStart(texturePrefetchList);
        }
        auto now = std::chrono::high_resolution_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrameTime).count();
        if (!m_runStable && (m_runSeconds += double(dt)) >= crashguard::kStableSeconds) { // a run this long was a good one
            m_runStable = true;
            crashguard::markStable(std::filesystem::current_path());
        }
        if (m_harness) m_harness->count(static_cast<double>(dt)); // before KHY_FIXED_DT replaces it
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
                                          pump.events ? rawEventKind(pump.slowestEventType) : std::string(), pump.slowestEventMs, pump.padLockMs });
                double rss = 0.0;
                if (msSince(benchLastRss, benchNow) >= 250.0) {
                    rss = platform::residentMemoryMb();
                    benchLastRss = benchNow;
                }
                m_bench->endFrame(msSince(benchFrameStart, benchNow), rss);
                if (m_benchShots && m_renderer) {
                    for (BenchRecorder::ShotRequest& r : m_bench->takeShotRequests()) {
                        renderer().requestCapture(m_benchShots->requests.size());
                        m_benchShots->requests.push_back(std::move(r));
                        benchCopyThisFrame = true;
                    }
                }
                if (m_bench->done()) {
                    if (m_benchQuit) m_window.postQuit();
                    else benchFinish = true;
                }
            } else {
                m_bench->setLoadSeconds(std::chrono::duration<double>(benchNow - m_createdAt).count());
            }
            // KHY_FIXED_DT: every frame moves the game by the same step, so the warm-up and the measured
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
        if (benchFinish) {
            benchFinish = false;
            benchFrameOpen = false;
            finishMeasure();
        }

        if (m_harness) {
            Harness& h = *m_harness;
            if (m_glFrame) { // read back at the end of this frame
                for (; h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame; ++h.nextShot) m_glShots.push_back(Harness::kTag | h.nextShot);
            } else {
                if (h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame && !renderer().canCapture())
                    log::get("TestHarness")->warn("this swapchain can't be read back: no screenshots");
                for (; h.nextShot < h.shots.size() && h.shots[h.nextShot].frame <= h.frame; ++h.nextShot)
                    if (renderer().canCapture()) renderer().requestCapture(Harness::kTag | h.nextShot);
            }
        }
        if (m_videoRec) videoRecordTick(dt); // startVideoRecording(): a picture each 1/fps of game time
        // saveScreenshot() (the live link): this frame is the picture.
        // The swapchain turns readable at the next rebuild (enableCapture): the request waits for it, a few frames at most.
        for (size_t i = 0; i < m_screenshotsWanted.size();) {
            ScreenshotRequest& r = m_screenshotsWanted[i];
            if (!m_glFrame && !renderer().canCapture()) {
                if (++r.waited < 30) {
                    ++i;
                    continue;
                }
                if (r.done) r.done(false, "this screen can't be read back (the surface doesn't allow copies)");
            } else {
                if (m_glFrame) m_glShots.push_back(r.tag);
                else renderer().requestCapture(r.tag);
                m_screenshotsTaken.push_back(std::move(r));
            }
            m_screenshotsWanted.erase(m_screenshotsWanted.begin() + static_cast<std::ptrdiff_t>(i));
        }

        // --- Pause/step: see Application.h for the full reasoning.
        // Rendering below always runs regardless of m_paused — only
        // simulation (fixedUpdate/update/compute) is gated here.
        bool advancingThisFrame = !m_paused || m_stepRequested;
        heartbeat(m_paused);
        if (m_cameraSwapped) { // last frame drew from the editor's camera: gameplay gets its own back first
            m_camera = m_cameraUnderOverride;
            m_cameraSwapped = false;
        }
        joinLiveLightProbes(); // its rays read the physics world, which the steps below change
        {
            UpdateContext frameCtx{ dt, totalTime };
            live::noteFrame(live::frameNow() + 1);
            for (Module* m : m_initOrder) {
                live::setStage(m->name()); // a long frame says whose frameStart it is in
                safeInvoke(m, "frameStart", [&] { m->frameStart(frameCtx); });
            }
            live::setStage("running");
        }

        uint32_t stepCap = m_maxFixedStepsPerFrame;
        if (!m_paused) {
            // Cap how much simulation time a single slow frame can inject
            // — otherwise a long stall (asset load, breakpoint) causes a
            // burst of catch-up ticks that then takes even longer,
            // stalling further: the classic "spiral of death."
            // See setMaxFixedStepsPerFrame() for why this cap is small, khy/StepPlan.h for the two modes (G694).
            const StepPlan plan = planSteps(m_stepMode, accumulator, dt, m_fixedDt, m_maxFixedStepsPerFrame, m_maxStep);
            const bool variable = m_stepMode == StepMode::Variable;
            accumulator = variable ? 0.0f : plan.accumulator;
            m_fixedStepsLastFrame = 0;
            const auto simStart = BenchClock::now();
            for (uint32_t t = 0; variable ? t < plan.ticks : accumulator >= m_fixedDt; ++t) {
                m_fixedStepsLastFrame++;
                tickIndex++;
                const auto tickStart = BenchClock::now();
                // setTimeScale(): as many ticks, each a shorter (or longer) step.
                const FixedUpdateContext fixedCtx = tickContext(plan.tickDt * m_timeScale);
                for (Module* m : m_initOrder) {
                    safeInvoke(m, "fixedUpdate", [&] { m->fixedUpdate(fixedCtx); });
                }
                m_replay->checkState(tickIndex, m_initOrder);
                if (!variable) accumulator -= m_fixedDt;
                // A tick that took longer than the time it simulates can
                // never be caught up: a second one would only double this
                // frame's stall (cloth landing on a phone: two 90 ms ticks
                // in one frame). Run slow motion for this frame instead.
                // The clock decides only live; a replay repeats the recorded choice.
                const float tickCost = std::chrono::duration<float>(BenchClock::now() - tickStart).count();
                const bool more = variable ? t + 1 < plan.ticks : accumulator >= m_fixedDt;
                if (m_replay->cutAfter(tickIndex, tickCost > plan.tickDt && more)) {
                    if (!variable) accumulator = std::fmod(accumulator, m_fixedDt);
                    stepCap = m_fixedStepsLastFrame; // counts as falling behind
                    break;
                }
            }
            // KHY_TIME_REPORT=1 (or a proof run): every 5 s of wall time, game time against it and what the ticks cost (G694).
            static const bool timeReport = [] {
                const char* e = dev::env("KHY_TIME_REPORT");
                return e && *e ? *e == '1' : dev::proofRun();
            }();
            if (timeReport) {
                static double wall = 0.0, game = 0.0, tickMs = 0.0;
                static uint64_t frames = 0, ticks = 0, cappedFrames = 0;
                wall += static_cast<double>(dt);
                game += static_cast<double>(plan.tickDt) * m_fixedStepsLastFrame * double(m_timeScale);
                tickMs += std::chrono::duration<double, std::milli>(BenchClock::now() - simStart).count();
                ++frames;
                ticks += m_fixedStepsLastFrame;
                if (plan.dropped > 0.0f || stepCap < m_maxFixedStepsPerFrame) ++cappedFrames;
                if (wall >= 5.0) {
                    log::get("Application")->info("time: game {:.2f} s in {:.2f} s wall = {:.2f}x at {:.1f} fps; {} mode, catch-up {} ({:.2f} ticks a frame, "
                             "{} frames short); ticks {:.2f} ms a frame",
                             game, wall, game / wall, double(frames) / wall, variable ? "variable" : "fixed", m_maxFixedStepsPerFrame,
                             double(ticks) / double(frames), cappedFrames, tickMs / double(frames));
                    wall = game = tickMs = 0.0;
                    frames = ticks = cappedFrames = 0;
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
            // variable ticks end on the frame's own time: nothing to blend between
            m_fixedAlpha = m_paused || m_stepMode == StepMode::Variable ? 1.0f : std::clamp(accumulator / m_fixedDt, 0.0f, 1.0f);
            UpdateContext updateCtx{ effectiveDt, totalTime, m_fixedAlpha };
            if (m_cameraDirected) m_camera = m_gameplayCamera; // last frame's cutscene shot was for that frame only
            // The see-through circles are this frame's: a player whose camera rig stopped (a menu, a crane, another
            // view) sets none, so no old circle is left cutting a hole in the world.
            m_lighting.cutouts = {};
            // The game's first two frames sit under the start cover (black on screen): name what their updates cost
            // (CB load6: 1.2 s black between the logo and the menu on a software GPU).
            static int coveredUpdates = 0;
            const bool timeUpdates = coveredUpdates < 2;
            std::vector<std::pair<double, const char*>> updateMs;
            for (Module* m : m_initOrder) {
                const auto upStart = BenchClock::now();
                safeInvoke(m, "update", [&] { m->update(updateCtx); });
                if (timeUpdates) updateMs.emplace_back(msSince(upStart, BenchClock::now()), m->name());
            }
            if (timeUpdates) {
                ++coveredUpdates;
                std::sort(updateMs.begin(), updateMs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                double sum = 0;
                for (const auto& u : updateMs) sum += u.first;
                std::string top;
                for (size_t k = 0; k < std::min<size_t>(4, updateMs.size()); ++k) top += fmt::format("{}{} {:.0f}", k ? ", " : "", updateMs[k].second, updateMs[k].first);
                log::get("Loading")->info("game frame {}: updates {:.0f} ms (slowest: {}), {:.0f} ms after the load screen ended", coveredUpdates, sum, top,
                                          msSince(g_loadEndedAt, BenchClock::now()));
            }
            driftMoodClouds(*m_mood, m_lighting.weather, effectiveDt); // a mood's own clouds, while no weather runs
            m_cameraDirected = false;
            if (m_cameraDirector) {
                m_gameplayCamera = m_camera;
                m_cameraDirected = m_cameraDirector(m_camera, effectiveDt);
            }
            m_lastShownCamera = m_camera; // before the editor's free camera below: the game's own view
        }
        m_stepRequested = false; // consumed whether or not we were actually paused
        // The editor's free camera draws this frame (paused or not); gameplay's
        // camera is put back before the next frame's updates (setCameraOverride).
        if (m_cameraOverride && (m_views.empty() || m_overrideWithViews)) {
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

        const VulkanFrameTimes drawn = drawVulkanFrame(dt, advancingThisFrame);
        finishFrame({ now, stepCap, benchAfterUpdate, drawn.beforeBegin, drawn.afterBegin, drawn.beforeEnd, drawn.afterEnd, drawn.gpuMs });
    }
    if (!prefetchDone) { // a run shorter than 20 s still keeps its lists
        modelprefetch::finishStart(prefetchList);
        texprefetch::finishStart(texturePrefetchList);
    }
    Accessibility::get().removeOnChange(accessibilityListener);
    {
        // Whole-GPU waits while the game ran (khy/QueueWait.h): each one is a stall on the CPU's clock.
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
    // Developer builds: KHY_REPLAY_SAVE=file keeps this session's replay, so a
    // script can record a run and play it back with KHY_REPLAY=file.
    if (const char* save = dev::env("KHY_REPLAY_SAVE"); save && *save) saveReplay(save);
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
    // The spawn guard's verdict (khy/SpawnGuard.h): a test run with a bad spawn ends with exit code 3.
    if (spawnguard::enabled()) {
        const std::vector<std::string>& bad = spawnguard::failures();
        if (bad.empty()) log::get("SpawnGuard")->info("spawn guard: {} spawn(s) checked, every one had ground under it and room", spawnguard::checked());
        else {
            std::string list;
            for (const std::string& b : bad) list += "\n  " + b;
            log::get("SpawnGuard")->error("spawn guard: {} of {} spawn(s) bad, the run fails (exit 3):{}", bad.size(), spawnguard::checked(), list);
        }
    }
    startQuitWatchdog();
}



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

// What the rays see: the level's own meshes in their colours (khy/ProbeMeshScene.h) and the static physics world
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
        if (l.enabled && !l.isDirectional && l.intensity > 0.0f) scene.lamps.push_back({ l.position, l.color * l.intensity, l.range, l.inverseSquare, l.spotCone() });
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
    // For measuring and look checks (task 96c): KHY_MIST_STEPS (1..16) and KHY_MIST_DETAIL (1..4)
    // win over the game's drawing numbers.
    GroundMistSettings s = settings;
    if (const char* v = dev::env("KHY_MIST_STEPS"); v && *v) s.drawSteps = khy::toInt(v);
    if (const char* v = dev::env("KHY_MIST_DETAIL"); v && *v) s.drawDetail = static_cast<uint32_t>(std::max(khy::toInt(v), 1));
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
    uint64_t h = hash64("khy.probes", 10);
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
    // KHY_PROBES_TIMED=1 keeps play's slices under the harness too, for videos that show what a bake costs in play).
    static const bool timed = dev::flag("KHY_PROBES_TIMED");
    const bool allAtOnce = m_harness != nullptr && !timed;
    const Stopwatch watch;
    double pumpedAt = 0.0;
    while (b.next < b.current.probes().size() && (allAtOnce || watch.ms() < 4.0)) {
        // A whole bounce can take a minute: keep answering the desktop meanwhile (Hyprland and GNOME
        // ask "not responding?" after a few seconds). Events wait in the window's queue for the next frame.
        if (allAtOnce && watch.ms() - pumpedAt > 100.0) {
            m_window.pumpEvents();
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
    if (m_glFrame) {
        // Task 205: the GL tier has no cloud pass (its noise is compute-made and marched in compute), so the noise
        // would be made for nothing; the flat cloud layer stays. Said once.
        if (!m_glCloudsSaid) log::get("Application")->info("volumetric clouds need the Vulkan renderer: the GL tier draws the flat cloud layer");
        m_glCloudsSaid = true;
        return;
    }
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
    static const bool timed = dev::flag("KHY_PROBES_TIMED");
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
    // KHY_PROBES_TIMED=1 keeps the play budget there too).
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

bool Application::removeDecal(DecalId id) { return m_decals.remove(id); }

void Application::clearDecals() { m_decals.clear(); }

void Application::addFrameCompute(const void* owner, std::function<void(const ComputeContext&)> step) {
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
    // G460: on a phone the scene pass is never paused for the behind copy (heat haze, a flame's soft base): on a tile GPU the pause writes the
    // whole picture and depth out and loads them back. The wish is refused there (sceneBehindWanted() stays false, the flames draw without the
    // haze); KHY_BEHIND_PAUSE=1 allows it again, to time what it costs.
    if (want && m_target.target && (m_target.target->name == "android" || m_target.target->name == "ios")) {
        const char* env = std::getenv("KHY_BEHIND_PAUSE");
        if (!(env && env[0] == '1')) return;
    }
    const auto it = std::find(m_behindWanted.begin(), m_behindWanted.end(), owner);
    if (want && it == m_behindWanted.end()) m_behindWanted.push_back(owner);
    if (!want && it != m_behindWanted.end()) m_behindWanted.erase(it);
    // The copy reads the scene's depth (each pixel's distance in its alpha).
    wantSceneDepth(&m_behindWanted, !m_behindWanted.empty());
}

Reflections reflectionsFromName(const std::string& name, Reflections fallback) {
    if (name == "off") return Reflections::Off;
    if (name == "screen") return Reflections::Screen;
    if (name == "khy") return Reflections::Khy;
    if (name == "classic") return Reflections::Classic;
    return fallback;
}

int Application::addEventClaim(EventClaim claim) {
    m_eventClaims.emplace_back(m_nextEventClaim, std::move(claim));
    return m_nextEventClaim++;
}

void Application::feedInputDevices(InputDevices& devices) {
    if (m_dispatching) devices.handleEvent(*m_dispatching);
}

void Application::removeEventClaim(int id) {
    std::erase_if(m_eventClaims, [id](const auto& c) { return c.first == id; });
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
    m_window.size(windowW, windowH);
    int safeX = 0, safeY = 0, safeW = 0, safeH = 0;
    if (windowW > 0 && windowH > 0 && m_window.safeArea(safeX, safeY, safeW, safeH)) {
        // Window points -> the frame's pixels (the frame follows the window's shape).
        const float sx = width / static_cast<float>(windowW), sy = height / static_cast<float>(windowH);
        system = { static_cast<float>(safeX) * sx, static_cast<float>(safeY) * sy, static_cast<float>(safeW) * sx,
                   static_cast<float>(safeH) * sy };
    }
    const float margin = std::round(uiMarginFraction(m_uiProfile) * std::min(width, height));
    return safeScreenRect(width, height, system, margin);
}

void Application::stopGlTier() {
    m_debugUi.reset();
    m_glDefaultMaterial = {};
    m_glWhite.reset();
    m_textureCache.clear(); // textures go while the GL context is still there
    m_glTextures.clear();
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
    if (const char* env = dev::env("KHY_TONEMAP"); env && *env) {
        m_toneMapperOverride = parseToneMapper(env);
        if (!m_toneMapperOverride) log::get("Application")->warn("KHY_TONEMAP={} is not agx, aces, reinhard or none; ignored", env);
    }
    m_mood = std::make_unique<Mood>();
    if (const char* env = dev::env("KHY_MOOD"); env && *env) m_moodOverride = env;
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
    m_window.surfaceSize(width, height);
    // A minimised window isn't drawn, except for a screenshot or a video, and those wait too while the window has no size
    // (Windows): the copy to it crashes in Intel's driver there, also in the first frame after the restore (HD 4600).
    m_nothingShown = skipDrawing(m_window.minimized(), !m_glShots.empty(), static_cast<uint32_t>(std::max(width, 0)),
                                 static_cast<uint32_t>(std::max(height, 0)));
    if (m_nothingShown) return;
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
    // G610 r6 (CB on the Windows HD 4600, GL: 9.9 fps at 720p, shadow passes 14-18 ms of CPU): the far cascade kept from the
    // frame it was drawn, as the Vulkan frame does (PF8, shadowCacheFrames, KHY_SHADOW_CACHE=1: every frame), until it is
    // that many frames old, the sun turns or the camera moves past a tenth of its reach. The nearer cascades are placed in
    // the kept light matrix and drawn as usual; the far tile is left in the atlas.
    const bool keepFar = m_shadowCacheFrames > 1 && m_lighting.shadowsEnabled && m_farCascade.valid && m_farCascade.views == 1 &&
                         m_farCascade.age + 1 < static_cast<uint32_t>(m_shadowCacheFrames) && glm::dot(lightDir, m_farCascade.lightDir) > 0.99999f &&
                         glm::length(glm::vec3(far) - glm::vec3(m_farCascade.sphere[0])) <= 0.1f * m_farCascade.sphere[0].w &&
                         std::abs(far.w - m_farCascade.sphere[0].w) <= 0.05f * m_farCascade.sphere[0].w;
    if (keepFar) {
        ++m_farCascade.age;
    } else {
        m_farCascade.age = 0;
        m_farCascade.views = 1;
        m_farCascade.lightDir = lightDir;
        m_farCascade.sphere[0] = far;
        m_farCascade.lightViewProj[0] = ShadowMap::computeLightViewProj(lightDir, glm::vec3(far), far.w, tileRes);
        m_farCascade.valid = m_shadowCacheFrames > 1 && m_lighting.shadowsEnabled;
    }
    const glm::mat4 lightViewProj = m_farCascade.lightViewProj[0];
    const float farRadius = m_farCascade.sphere[0].w;
    std::array<glm::vec4, ShadowMap::kCascades> scaleOffsets;
    std::array<glm::mat4, ShadowMap::kCascades> cascades;
    for (uint32_t i = 0; i < ShadowMap::kCascades; ++i) {
        scaleOffsets[i] = i + 1 == ShadowMap::kCascades
            ? glm::vec4(1.0f, 1.0f, 0.0f, 0.0f)
            : ShadowMap::cascadeScaleOffset(lightViewProj, lightDir, farRadius, glm::vec3(spheres[i]), spheres[i].w, tileRes);
        cascades[i] = ShadowMap::cascadeViewProj(lightViewProj, scaleOffsets[i]);
    }
    m_frameViews.count = 1;
    m_frameViews.viewProj[0] = proj * view;
    m_frameViews.proj[0] = proj;
    m_frameViews.eye[0] = c.position;
    m_frameViews.cutout[0] = -1; // one view: the nearest player's cutout
    m_frameViews.cascades[0] = cascades;
    // G640 r2 (Windows HD 4600, GL, 23ff9c932: two players' HUDs in their halves over ONE full-width world view): the GL
    // frame drew only the main camera, never views(). Split screen now draws each main-window view into its part of the
    // picture, as Vulkan does (its own camera, aspect, sky and lighting block; viewIndex/viewCount set). The shadow
    // cascades stay the main camera's (one shadow atlas a frame on this tier) [a gap: far shadows round player 2 are coarser].
    struct GlView {
        Camera camera;
        ViewRect rect;
        int cutout = -1;
    };
    std::array<GlView, kMaxViews> glViews{};
    uint32_t glViewCount = 0;
    if (!m_eyeViews)
        for (const View& v : m_views)
            if (v.window == 0 && glViewCount < kMaxViews) glViews[glViewCount++] = { v.camera, v.rect, v.cutout };
    if (glViewCount < 2) glViewCount = 0; // one view (or none): the main camera over the whole picture, as before

    // The UIs' frame (ImGui's panels, RmlUi's layout), as on Vulkan.
    m_debugUi->beginFrame(uiSafeRect(), static_cast<float>(width), static_cast<float>(height));
    for (Module* m : m_initOrder) {
        if (m->uiVisible()) safeInvoke(m, "renderUi", [&] { m->renderUi(); });
        if constexpr (dev::kEnabled) safeInvoke(m, "renderUiOverlay", [&] { m->renderUiOverlay(); }); // as on Vulkan
    }

    m_glFrame->prepareSky(m_lighting.sky, m_lighting.fog, m_lighting.ambientColor);
    // G911: the sky as drawn (the game's SkyLife times the player's sky settings), as Vulkan's LightingBuffer::setSky gets it.
    m_glFrame->updateLighting(m_lighting, c.position, lightViewProj, proj * view, scaleOffsets.data(), time, drawnSkyLife(m_lighting.life, m_skyQuality));

    // PF9: the scene is drawn at the render scale and the picture-size limit (the same scaleForPixelBudget as Vulkan's effectiveScale)
    // and the present blit stretches it to the window; the Low preset's 0.75 never reached the GL renderer (Windows HD 4600: Low and
    // High both 54.4 ms, the same picture). The UI and the screenshots stay at the window's size.
    const float glScale = scaleForPixelBudget(m_budget.renderScale, m_budget.pixelBudgetMpx, static_cast<float>(width), static_cast<float>(height));
    const uint32_t sceneW = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(width) * glScale)));
    const uint32_t sceneH = std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(height) * glScale)));
    // As on Vulkan, before any pass of the scene: what a module builds for render() (a liquid's particles).
    PrepassContext prepassCtx{};
    prepassCtx.list = &m_glFrame->device().commandList();
    prepassCtx.view = view;
    prepassCtx.proj = proj;
    prepassCtx.cameraPos = c.position;
    prepassCtx.extent = { sceneW, sceneH };
    prepassCtx.lightingGroup = m_glFrame->lightingGroup();
    prepassCtx.sceneCovered = m_sceneCovered;
    for (Module* m : m_initOrder) safeInvoke(m, "prepass", [&] { m->prepass(prepassCtx); });

    if (m_lighting.shadowsEnabled) {
        ShadowRenderContext shadowCtx{};
        for (uint32_t i = 0; i < ShadowMap::kCascades; ++i) {
            if (keepFar && i + 1 == ShadowMap::kCascades) continue; // kept (G610 r6)
            rhi::CommandList& list = m_glFrame->beginShadow(i, keepFar);
            shadowCtx.list = &list;
            shadowCtx.lightViewProj = cascades[i];
            shadowCtx.cascade = i;
            shadowCtx.tile = i;
            for (Module* m : m_initOrder) safeInvoke(m, "renderShadow", [&] { m->renderShadow(shadowCtx); });
        }
    }

    const glm::vec3 clearScene = sceneClearColor(kDefaultClearSrgb, makePostParams(m_lighting.toneMapper, m_lighting.exposure, m_lighting.grade));
    rhi::CommandList& list = m_glFrame->beginScene(sceneW, sceneH, view, proj, clearScene);
    RenderContext renderCtx{};
    renderCtx.list = &list;
    // The sets as their GL bind groups (the context's handles are bit casts; modules turn them back with rhi::VulkanCommandList::group).
    renderCtx.lightingGroup = m_glFrame->lightingGroup();
    renderCtx.shadowMapGroup = m_glFrame->shadowGroup();
    renderCtx.defaultMaterialGroup = m_glDefaultMaterial;
    renderCtx.view = view;
    renderCtx.proj = proj;
    renderCtx.cameraPos = c.position;
    renderCtx.aspectRatio = aspect;
    if (glViewCount == 0) {
        for (Module* m : m_initOrder) safeInvoke(m, "render", [&] { m->render(renderCtx); });
        for (Module* m : m_initOrder) safeInvoke(m, "renderTranslucent", [&] { m->renderTranslucent(renderCtx); });
    } else {
        const PixelSize extent{ sceneW, sceneH };
        m_frameViews.count = glViewCount;
        for (uint32_t i = 0; i < glViewCount; ++i) {
            const GlView& gv = glViews[i];
            const Camera& vc = gv.camera;
            const PixelRect px = viewPixels(gv.rect, extent);
            if (px.width == 0 || px.height == 0) continue;
            const float vAspect = viewAspect(gv.rect, extent);
            const glm::mat4 vView = glm::lookAt(vc.position, vc.target, vc.up);
            const glm::mat4 vProj = engineProjection(vc.fovDegrees, vAspect, vc.nearPlane, vc.farPlane);
            m_frameViews.viewProj[i] = vProj * vView;
            m_frameViews.proj[i] = vProj;
            m_frameViews.eye[i] = vc.position;
            m_frameViews.cutout[i] = gv.cutout;
            m_frameViews.cascades[i] = cascades;
            // This view's camera in the lighting block (fog, specular, the sky): GL runs the uploads and the draws in order.
            m_glFrame->updateLighting(m_lighting, vc.position, lightViewProj, vProj * vView, scaleOffsets.data(), time,
                                      drawnSkyLife(m_lighting.life, m_skyQuality));
            list.setViewport(static_cast<float>(px.x), static_cast<float>(px.y), static_cast<float>(px.width), static_cast<float>(px.height));
            list.setScissor(px.x, px.y, px.width, px.height);
            m_glFrame->drawSky(list, vView, vProj);
            RenderContext v = renderCtx;
            v.view = vView;
            v.proj = vProj;
            v.cameraPos = vc.position;
            v.aspectRatio = vAspect;
            v.viewIndex = i;
            v.viewCount = glViewCount;
            for (Module* m : m_initOrder) safeInvoke(m, "render", [&] { m->render(v); });
            for (Module* m : m_initOrder) safeInvoke(m, "renderTranslucent", [&] { m->renderTranslucent(v); });
        }
        // Back to the whole picture and the main camera's block for what draws over it.
        list.setViewport(0, 0, static_cast<float>(sceneW), static_cast<float>(sceneH));
        list.setScissor(0, 0, sceneW, sceneH);
        m_glFrame->updateLighting(m_lighting, c.position, lightViewProj, proj * view, scaleOffsets.data(), time, drawnSkyLife(m_lighting.life, m_skyQuality));
        static bool said = false;
        if (!said) {
            said = true;
            log::get("Engine")->info("split screen on the GL tier: {} views drawn, each its own camera (G640 r2)", glViewCount);
        }
    }

    RenderContext displayCtx = renderCtx;
    displayCtx.list = &m_glFrame->toneMap(makePostParams(m_lighting.toneMapper, m_lighting.exposure, m_lighting.grade), m_colorRows);
    for (Module* m : m_initOrder) safeInvoke(m, "renderOverDisplay", [&] { m->renderOverDisplay(displayCtx); });
    m_glFrame->present();
    // Over the window: the game's UI (renderOverlay: RmlUi's GL3 renderer), then the developer panels.
    rhi::GlDevice& gl = m_glFrame->device();
    gl.beginWindowOverlay(m_glFrame->windowWidth(), m_glFrame->windowHeight());
    for (const bool last : { false, true }) // the game's UI (overlayLast) over everything else
        for (Module* m : m_initOrder)
            if (m->overlayLast() == last) safeInvoke(m, "renderOverlay", [&] { m->renderOverlay(renderCtx); });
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

bool Application::saveScreenshot(const std::string& path, std::function<void(bool ok, const std::string& error)> done) {
    if (!m_glFrame && !m_renderer) return false;
    if (!m_glFrame) renderer().enableCapture(); // readable from the next swapchain rebuild on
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

void Application::setGameInputBlocked(bool blocked) {
    if (blocked == m_gameInputBlocked) return;
    m_gameInputBlocked = blocked;
    if (!blocked) return;
    // What the game held (a key down as the editor took over) is let go, so the player does not keep walking.
    if (auto* input = getModule<InputModule>())
        for (int p = 0; p < input->players(); ++p) input->map(p).resetStates();
}

} // namespace khy
