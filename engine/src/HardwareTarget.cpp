// Credit: see khy/Smaa.h.
#include "khy/HardwareTarget.h"

#include "khy/DataFile.h"
#include "khy/DevTools.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <stdexcept>

#ifndef KHY_DEFAULT_TARGET
#define KHY_DEFAULT_TARGET ""
#endif

namespace khy {

namespace {

// The built-in tiers. Numbers are starting points chosen from the
// device's screen and GPU class, not measurements; khy_bench's hardware
// profiles (tools/benchmarks/docker/compose.yml) are where they get checked.
std::vector<HardwareTarget> builtinTargets() {
    return {
        { "desktop", "Desktop PC", "Engine defaults: any Windows, Linux or macOS PC with a real GPU.", 60.0f, "{}", 2 },
        { "desktop-low", "Low-end PC",
          "Old laptops, integrated graphics, 2 cores or less than 6 GB of RAM (what the program may use: a taskset or a container limit counts): no MSAA, shadows, bloom or contact shadows "
          "(1024 shadow tiles if turned on), 60% render scale upscaled (dynamic resolution keeps the frame rate), a 768 MB texture budget, closer LOD, 60 fps cap.", 60.0f,
          R"({ "graphics": { "msaa": 1, "shadowResolution": 1024, "shadows": false, "bloom": false, "contactShadows": false, "frameRateLimit": 60,
                              "textureMemoryMb": 768, "textureDetail": 0.75, "virtualTextureMb": 32, "lodBias": 1.0 },
               "performance": { "renderScale": 0.6, "dynamicResolution": true } })", 2 },
        { "software-gpu", "PC without a Vulkan GPU",
          "The only Vulkan device is the CPU (Mesa lavapipe: a graphics chip without a Vulkan driver, such as Intel HD 4000-series on Windows): "
          "no MSAA, SMAA, bloom or shadows, 75% render scale (the UI stays sharp), no fps cap. Measured on 4 cores: racing 11.6 -> 16.4 fps.", 30.0f,
          R"({ "graphics": { "msaa": 1, "smaa": false, "bloom": false, "shadowResolution": 1024, "shadows": false, "frameRateLimit": 0 },
               "performance": { "renderScale": 0.75 } })", 2 },
        { "integrated-gpu", "PC with integrated graphics",
          "A PC whose graphics chip shares the CPU's memory (Intel UHD, Iris or HD, an AMD APU): the phone's recommendations, because it is slow for the same reason, "
          "every pixel costs. The 3D view is drawn at 720p (0.93 Mpx) and brought up, no MSAA, lite shading, no contact shadows, bounced light, volumetric fog, bloom, depth of field or "
          "motion blur, 1024 shadow tiles, no clouds or ground mist, closer LOD, 60 fps cap.", 60.0f,
          R"({ "graphics": { "msaa": 1, "shadowResolution": 1024, "contactShadows": false, "instantBounce": false, "globalIllumination": false, "volumetricFog": false,
                              "taa": false, "bloom": false, "depthOfField": false, "motionBlur": false, "smaa": false, "liteShading": true, "leanShading": true, "groundMist": 0,
                              "cloudVolume": 0, "cloudShadows": 0, "frameRateLimit": 60, "lodBias": 1.0 },
               "performance": { "renderScale": 1.0, "pixelBudgetMpx": 0.93 } })", 3 },
        { "steam-deck", "Steam Deck",
          "Valve Steam Deck (LCD and OLED): fullscreen at the 1280x800 panel, 2x MSAA, 1024 shadow tiles, 60 fps cap, UI 25% larger for a 7-inch screen.", 60.0f,
          R"({ "graphics": { "fullscreen": true, "vsync": true, "msaa": 2, "shadowResolution": 1024, "frameRateLimit": 60, "uiScale": 1.25 },
               "performance": { "renderScale": 1.0, "backgroundFrameRate": 10 } })", 2 },
        { "handheld-pc", "PC handheld",
          "ROG Ally, Legion Go, MSI Claw and similar: 1080p+ panels on a laptop-class iGPU, so 75% render scale, 1024 shadow tiles and a 60 fps cap.", 60.0f,
          R"({ "graphics": { "fullscreen": true, "vsync": true, "msaa": 2, "shadowResolution": 1024, "frameRateLimit": 60, "uiScale": 1.25 },
               "performance": { "renderScale": 0.75, "backgroundFrameRate": 10 } })", 2 },
        { "android", "Android phone/tablet",
          "Vulkan phones and tablets (the mobile profile, baseline: Adreno 730): the 3D view drawn at 720p (0.93 Mpx, whatever the panel; Unreal's Android default is the same) and brought up with a plain bilinear upscale, no shadows (1024 shadow tiles if turned on), no contact shadows, bounced light, volumetric fog, bloom, depth of field or motion blur, 60 fps cap (30 is the least a phone should reach, not the goal; lower it in Settings to save heat and battery), UI 50% larger.", 60.0f,
          R"({ "graphics": { "fullscreen": true, "vsync": true, "msaa": 2, "shadowResolution": 1024, "shadows": false, "contactShadows": false, "instantBounce": false, "globalIllumination": false, "volumetricFog": false, "taa": false, "bloom": false, "depthOfField": false, "motionBlur": false, "smaa": false, "liteShading": true, "leanShading": true, "anisotropy": 2, "groundMist": 0, "lampHighlights": false, "surfaceDecals": false, "weatherSurfaces": 0, "cloudVolume": 0, "cloudShadows": 0, "upscaler": "bilinear", "frameRateLimit": 60, "uiScale": 1.5 },
               "performance": { "renderScale": 1.0, "pixelBudgetMpx": 0.93, "maxLivePieces": 250 } })", 8 },
        { "ios", "iPhone/iPad",
          "iOS and iPadOS through MoltenVK: same tier as Android: 3D view at 720p (0.93 Mpx), bilinear upscale, 60 fps cap.", 60.0f,
          R"({ "graphics": { "fullscreen": true, "vsync": true, "msaa": 2, "shadowResolution": 1024, "shadows": false, "contactShadows": false, "instantBounce": false, "globalIllumination": false, "volumetricFog": false, "taa": false, "bloom": false, "depthOfField": false, "motionBlur": false, "smaa": false, "liteShading": true, "leanShading": true, "anisotropy": 2, "groundMist": 0, "lampHighlights": false, "surfaceDecals": false, "weatherSurfaces": 0, "cloudVolume": 0, "cloudShadows": 0, "upscaler": "bilinear", "frameRateLimit": 60, "uiScale": 1.5 },
               "performance": { "renderScale": 1.0, "pixelBudgetMpx": 0.93, "maxLivePieces": 250 } })", 8 },
        { "web", "Web browser",
          "The web export (docs/WEB.md): WebGL2 through the GL tier, on whatever GPU the browser was given, often a laptop's: "
          "1024 shadow tiles, no fps cap (the browser paces frames to the display).", 60.0f,
          R"({ "graphics": { "msaa": 1, "shadowResolution": 1024, "frameRateLimit": 0 },
               "performance": { "renderScale": 1.0 } })", 2 },
    };
}

std::mutex g_mutex;

// A deque, so the pointers findHardwareTarget() hands out stay valid when
// a target is added later.
std::deque<HardwareTarget>& registry() {
    static std::deque<HardwareTarget> targets = [] {
        std::vector<HardwareTarget> v = builtinTargets();
        return std::deque<HardwareTarget>(v.begin(), v.end());
    }();
    return targets;
}

bool contains(const std::string& haystack, const char* needle) { return haystack.find(needle) != std::string::npos; }

} // namespace

std::vector<HardwareTarget> hardwareTargets() {
    std::lock_guard lock(g_mutex);
    return { registry().begin(), registry().end() };
}

const HardwareTarget* findHardwareTarget(const std::string& name) {
    std::lock_guard lock(g_mutex);
    for (const HardwareTarget& t : registry())
        if (t.name == name) return &t;
    return nullptr;
}

void registerHardwareTarget(const HardwareTarget& target) {
    std::lock_guard lock(g_mutex);
    auto& targets = registry();
    auto it = std::find_if(targets.begin(), targets.end(), [&](const HardwareTarget& t) { return t.name == target.name; });
    if (it != targets.end()) *it = target;
    else targets.push_back(target);
}

int loadHardwareTargetsFile(const std::string& path, std::string* error) {
    nlohmann::json j;
    bool exists = false;
    if (!datafile::loadPath(path, j, error, &exists)) return 0;
    const auto list = j.is_object() ? j.find("targets") : j.end();
    if (list == j.end() || !list->is_array()) {
        if (error) *error = path + ": expected { \"targets\": [ ... ] }";
        return 0;
    }
    int added = 0;
    for (const auto& entry : *list) {
        if (!entry.is_object() || !entry.contains("name") || !entry["name"].is_string()) {
            if (error) *error = path + ": every target needs a \"name\"";
            continue;
        }
        HardwareTarget t;
        t.name = entry["name"].get<std::string>();
        if (const HardwareTarget* existing = findHardwareTarget(t.name)) t = *existing; // extend a built-in
        t.displayName = datafile::text(entry, "displayName", t.displayName.empty() ? t.name : t.displayName);
        t.description = datafile::text(entry, "description", t.description);
        try {
            t.targetFps = datafile::number<float>(entry, "targetFps", t.targetFps); // any spelling: YAML keeps 30.0 as text
        } catch (const datafile::BadValue& bad) {
            if (error) *error = datafile::describe(bad, j, path); // "file:line: /targets/0/targetFps: ..."
            continue;
        }
        if (auto s = entry.find("settings"); s != entry.end() && s->is_object()) t.settings = s->dump();
        registerHardwareTarget(t);
        ++added;
    }
    return added;
}

bool phoneTestBuildShowsFps(const HardwareTarget& target) {
    return dev::kEnabled && (target.name == "android" || target.name == "ios") && target.settings.find("\"fpsCounter\"") == std::string::npos;
}

EngineSettings settingsForTarget(const HardwareTarget& target) {
    EngineSettings s;
    if (!target.settings.empty()) {
        try {
            s = settingsFromJson(target.settings);
        } catch (const std::exception&) {
            // A broken override must not stop the game from starting; the
            // tests keep the built-in ones valid.
            s = EngineSettings{};
        }
    }
    // Phone test builds show the frame rate (Kees 14 Dec 15:13: "always show the FPS on the phones ... I don't know if it's
    // actually running on 30 or 60"): on a phone or tablet, in a build with the developer tools (KD, CB and the demos as
    // BUILD makes them for the phone), the readout starts on. A release build (KHY_SHIPPING) starts it off; Settings >
    // "Frame rate on screen" turns it off or on in both, and a game's targets.json that names fpsCounter wins.
    if (phoneTestBuildShowsFps(target)) s.graphics.fpsCounter = 1;
    s.profile = target.name;
    s.profileRevision = target.revision;
    return s;
}

TargetChoice chooseHardwareTarget(const platform::DeviceHints& h, const std::string& requested, const std::string& buildDefault) {
    auto pick = [](const char* name, std::string reason) { return TargetChoice{ findHardwareTarget(name), std::move(reason) }; };
    if (!requested.empty()) {
        if (const HardwareTarget* t = findHardwareTarget(requested)) return { t, "KHY_TARGET=" + requested, true };
    }
    if (!buildDefault.empty()) {
        if (const HardwareTarget* t = findHardwareTarget(buildDefault)) return { t, "built with KHY_DEFAULT_TARGET=" + buildDefault, true };
    }
    if (h.os == "Android") return pick("android", "Android");
    if (h.os == "iOS" || h.os == "iPadOS") return pick("ios", h.os);
    if (h.os == "Emscripten") return pick("web", "a web browser");
    if ((h.vendor == "Valve" && (h.productName == "Jupiter" || h.productName == "Galileo")) || h.steamDeckMode)
        return pick("steam-deck", h.steamDeckMode ? "Steam Game Mode (SteamDeck=1)" : "DMI product " + h.productName);
    if (contains(h.productName, "ROG Ally") || contains(h.productName, "Claw") ||
        (contains(h.vendor, "LENOVO") && contains(h.productName, "83E1")))
        return pick("handheld-pc", "DMI product " + h.productName);
    if ((h.logicalCores > 0 && h.logicalCores <= 2) || (h.systemRamMb > 0 && h.systemRamMb < 6 * 1024))
        return pick("desktop-low", std::to_string(h.logicalCores) + " cores, " + std::to_string(h.systemRamMb) + " MB RAM");
    return pick("desktop", "no specific device recognised");
}

TargetChoice refineForSoftwareGpu(const TargetChoice& choice, bool softwareRasterizer, const std::string& deviceName) {
    if (!softwareRasterizer || choice.asked || (choice.target->name != "desktop" && choice.target->name != "desktop-low")) return choice;
    return { findHardwareTarget("software-gpu"), "the only Vulkan device is a CPU: " + deviceName, false };
}

TargetChoice refineForIntegratedGpu(const TargetChoice& choice, bool integrated, const std::string& deviceName) {
    if (choice.asked || (choice.target->name != "desktop" && choice.target->name != "desktop-low")) return choice;
    // Vulkan reports a phone's and an APU's chip as "integrated" too, but those targets (android, steam-deck, handheld-pc) were chosen above.
    const bool named = contains(deviceName, "Intel") || contains(deviceName, "UHD") || contains(deviceName, "Iris") || contains(deviceName, "HD Graphics");
    if (!integrated && !named) return choice;
    return { findHardwareTarget("integrated-gpu"), "the graphics chip shares the CPU's memory: " + deviceName, false };
}

TargetChoice detectHardwareTarget() {
    const char* env = std::getenv("KHY_TARGET");
    TargetChoice c = chooseHardwareTarget(platform::deviceHints(), env ? env : "", KHY_DEFAULT_TARGET);
    if (env && *env && !findHardwareTarget(env)) c.reason += " (KHY_TARGET=" + std::string(env) + " is not a known target)";
    return c;
}

} // namespace khy
