// Credit: see khy/Smaa.h.
#include "khy/EngineSettings.h"

#include "khy/DataFile.h"
#include "khy/Log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <stdexcept>

namespace khy {

namespace {

template <typename T>
void readIfPresent(const nlohmann::json& obj, const char* key, T& out) {
    auto it = obj.find(key);
    if (it == obj.end()) return;
    try {
        // Numbers in any spelling: YAML keeps "70.000000", "9e-1" or "-.5" as text (khy/DataFile.h, task 160).
        if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) out = datafile::as<T>(*it);
        else out = it->get<T>();
    } catch (const datafile::BadValue& e) {
        log::get("Settings")->warn("settings: '{}' {}; kept what it was", key, e.what());
    } catch (const nlohmann::json::exception& e) {
        // Wrong type for this key (e.g. "vsync": "yes"): keep the default
        // rather than failing the whole file, and say which key.
        log::get("Settings")->warn("settings: '{}' is {}, the wrong kind of value; kept what it was ({})", key, it->dump(), e.what());
    }
}

const nlohmann::json& section(const nlohmann::json& root, const char* name) {
    static const nlohmann::json empty = nlohmann::json::object();
    auto it = root.find(name);
    return (it != root.end() && it->is_object()) ? *it : empty;
}

} // namespace

void EngineSettings::sanitize() {
    graphics.frameRateLimit = std::clamp(graphics.frameRateLimit, 0.0f, 1000.0f);
    if (graphics.frameRateLimit > 0.0f && graphics.frameRateLimit < 15.0f) graphics.frameRateLimit = 15.0f;
    graphics.fieldOfView = std::clamp(graphics.fieldOfView, 30.0f, 120.0f);
    graphics.brightness = std::clamp(graphics.brightness, 0.0f, 3.0f);
    for (float* w : { &graphics.weatherParticles, &graphics.weatherSurfaces, &graphics.weatherClouds, &graphics.groundMist, &graphics.heatHaze, &graphics.waterFoam, &graphics.waterShore, &graphics.waterSpray, &graphics.glowLight, &graphics.skyTwinkle, &graphics.cloudDetail, &graphics.cloudShadows, &graphics.cloudVolume, &graphics.cloudGlow })
        *w = std::isfinite(*w) ? std::clamp(*w, 0.0f, 1.0f) : 1.0f;
    graphics.waterFlow = std::isfinite(graphics.waterFlow) ? std::clamp(graphics.waterFlow, 0.0f, 2.0f) : 1.0f;
    if (graphics.shadingRate != "game" && graphics.shadingRate != "off" && graphics.shadingRate != "foveated" && graphics.shadingRate != "adaptive" &&
        graphics.shadingRate != "both")
        graphics.shadingRate = "game";
    graphics.shadingRateStrength = std::isfinite(graphics.shadingRateStrength) ? std::clamp(graphics.shadingRateStrength, 0.0f, 2.0f) : 1.0f;
    if (graphics.upscaler != "auto" && graphics.upscaler != "fsr3" && graphics.upscaler != "fsr2" && graphics.upscaler != "fsr1" && graphics.upscaler != "bilinear") graphics.upscaler = "auto";
    graphics.upscaleSharpness = std::clamp(graphics.upscaleSharpness, 0.0f, 2.0f);
    if (graphics.renderer != "auto" && graphics.renderer != "vulkan" && graphics.renderer != "gl" && graphics.renderer != "gles") graphics.renderer = "auto";
    if (graphics.menuLayout != "auto" && graphics.menuLayout != "side" && graphics.menuLayout != "full") graphics.menuLayout = "auto";
    graphics.uiScale = std::clamp(graphics.uiScale, 0.5f, 2.5f);
    graphics.lodBias = std::clamp(graphics.lodBias, 0.25f, 4.0f);
    graphics.textureDetail = std::isfinite(graphics.textureDetail) ? std::clamp(graphics.textureDetail, 0.25f, 1.0f) : 1.0f;
    graphics.textureMemoryMb = std::clamp(graphics.textureMemoryMb, 0, 65536);
    graphics.lodBusyCopies = std::clamp(graphics.lodBusyCopies, 0, 10000000);
    graphics.virtualTextureMb = std::clamp(graphics.virtualTextureMb, 16, 512);
    graphics.shadowCacheFrames = std::clamp(graphics.shadowCacheFrames, 1, 8);
    graphics.shadowLodBias = std::clamp(graphics.shadowLodBias, 0, 2);
    graphics.hairShadowDetail = std::clamp(graphics.hairShadowDetail, 0, 2);
    graphics.lodFade = std::isfinite(graphics.lodFade) ? std::clamp(graphics.lodFade, 0.0f, 1.0f) : 0.0f;
    graphics.anisotropy = graphics.anisotropy >= 16 ? 16 : graphics.anisotropy >= 8 ? 8 : graphics.anisotropy >= 4 ? 4 : graphics.anisotropy >= 2 ? 2 : 1;
    graphics.msaa = graphics.msaa >= 8 ? 8 : graphics.msaa >= 4 ? 4 : graphics.msaa >= 2 ? 2 : 1;
    graphics.shadowResolution = graphics.shadowResolution >= 2048 ? 2048 : 1024;
    audio.master = std::clamp(audio.master, 0, 100);
    audio.music = std::clamp(audio.music, 0, 100);
    audio.effects = std::clamp(audio.effects, 0, 100);
    audio.voice = std::clamp(audio.voice, 0, 100);
    audio.ui = std::clamp(audio.ui, 0, 100);
    graphics.windowWidth = std::clamp(graphics.windowWidth, 0, 16384);
    graphics.windowHeight = std::clamp(graphics.windowHeight, 0, 16384);
    if (graphics.windowWidth == 0 || graphics.windowHeight == 0) graphics.windowWidth = graphics.windowHeight = 0; // both or neither
    else {
        graphics.windowWidth = std::max(graphics.windowWidth, 320);
        graphics.windowHeight = std::max(graphics.windowHeight, 200);
    }
    controls.controllerLookSpeed = std::isfinite(controls.controllerLookSpeed) ? std::clamp(controls.controllerLookSpeed, 0.1f, 5.0f) : 1.0f;
    controls.stickDeadzone = std::isfinite(controls.stickDeadzone) ? std::clamp(controls.stickDeadzone, 0.0f, 0.5f) : 0.0f;
    controls.triggerPoint = std::isfinite(controls.triggerPoint) ? std::clamp(controls.triggerPoint, 0.0f, 0.9f) : 0.0f;
    if (controls.gyroAim != "off" && controls.gyroAim != "aim" && controls.gyroAim != "always") controls.gyroAim = "off";
    if (controls.crouchMode != "toggle" && controls.crouchMode != "hold") controls.crouchMode = "toggle";
    controls.gyroSpeed = std::isfinite(controls.gyroSpeed) ? std::clamp(controls.gyroSpeed, 0.1f, 5.0f) : 1.0f;
    controls.mouseSensitivity = std::clamp(controls.mouseSensitivity, 0.1f, 5.0f);
    controls.vibration = std::clamp(controls.vibration, 0.0f, 1.5f);
    if (gameplay.difficulty != "easy" && gameplay.difficulty != "normal" && gameplay.difficulty != "hard") {
        gameplay.difficulty = "normal";
    }
    gameplay.maxPhysicsStepsPerFrame = std::clamp(gameplay.maxPhysicsStepsPerFrame, 0, 8);
    if (gameplay.localPlayers != "split" && gameplay.localPlayers != "windows") gameplay.localPlayers = "split";
    text.subtitleSize = std::clamp(text.subtitleSize, 0.75f, 2.5f);
    text.subtitleBackground = std::clamp(text.subtitleBackground, 0.0f, 1.0f);
    if (text.language.empty()) text.language = "auto";
    if (crosshair.style != "cross" && crosshair.style != "dot" && crosshair.style != "off") crosshair.style = "cross";
    crosshair.size = std::clamp(crosshair.size, 2.0f, 64.0f);
    crosshair.thickness = std::clamp(crosshair.thickness, 1.0f, 8.0f);
    if (accessibility.colorBlind != "off" && accessibility.colorBlind != "protanopia" && accessibility.colorBlind != "deuteranopia" &&
        accessibility.colorBlind != "tritanopia")
        accessibility.colorBlind = "off";
    accessibility.colorBlindStrength = std::clamp(accessibility.colorBlindStrength, 0.0f, 1.0f);
    graphics.fpsCounter = std::clamp(graphics.fpsCounter, 0, 2);
    performance.workerThreads = std::clamp(performance.workerThreads, 0, 256);
    performance.renderScale = std::clamp(performance.renderScale, 0.4f, 1.0f);
    performance.pixelBudgetMpx = std::clamp(performance.pixelBudgetMpx, 0.0f, 16.0f);
    performance.backgroundFrameRate = std::clamp(performance.backgroundFrameRate, 0.0f, 240.0f);
    performance.maxLivePieces = std::clamp(performance.maxLivePieces, 0.0f, 5000.0f);
    if (performance.maxLivePieces > 0.0f && performance.maxLivePieces < 50.0f) performance.maxLivePieces = 50.0f;
    if (performance.backgroundFrameRate > 0.0f && performance.backgroundFrameRate < 5.0f) performance.backgroundFrameRate = 5.0f;
}

bool EngineSettings::operator==(const EngineSettings& o) const {
    return graphics.fullscreen == o.graphics.fullscreen && graphics.exclusiveFullscreen == o.graphics.exclusiveFullscreen &&
           graphics.windowWidth == o.graphics.windowWidth && graphics.windowHeight == o.graphics.windowHeight &&
           audio.voice == o.audio.voice && audio.ui == o.audio.ui && controls.controllerLookSpeed == o.controls.controllerLookSpeed &&
           controls.invertX == o.controls.invertX && controls.stickDeadzone == o.controls.stickDeadzone && controls.triggerPoint == o.controls.triggerPoint &&
           controls.gyroAim == o.controls.gyroAim && controls.gyroSpeed == o.controls.gyroSpeed && controls.crouchMode == o.controls.crouchMode && controls.controllerNotice == o.controls.controllerNotice && graphics.display == o.graphics.display && graphics.vsync == o.graphics.vsync &&
           graphics.frameRateLimit == o.graphics.frameRateLimit && graphics.fieldOfView == o.graphics.fieldOfView &&
           graphics.shadows == o.graphics.shadows && graphics.shadowResolution == o.graphics.shadowResolution && graphics.msaa == o.graphics.msaa &&
           graphics.globalIllumination == o.graphics.globalIllumination && graphics.reflections == o.graphics.reflections &&
           graphics.volumetricFog == o.graphics.volumetricFog && graphics.lampHighlights == o.graphics.lampHighlights && graphics.clusteredLamps == o.graphics.clusteredLamps && graphics.leanShading == o.graphics.leanShading && graphics.anisotropy == o.graphics.anisotropy && graphics.hairShadowDetail == o.graphics.hairShadowDetail && graphics.smaa == o.graphics.smaa && graphics.fxaa == o.graphics.fxaa && graphics.cmaa == o.graphics.cmaa && graphics.hashedAlpha == o.graphics.hashedAlpha && graphics.liteShading == o.graphics.liteShading && graphics.surfaceDecals == o.graphics.surfaceDecals && graphics.taa == o.graphics.taa && graphics.bloom == o.graphics.bloom && graphics.depthOfField == o.graphics.depthOfField && graphics.motionBlur == o.graphics.motionBlur && graphics.occlusionCulling == o.graphics.occlusionCulling && graphics.autoLod == o.graphics.autoLod && graphics.lodBias == o.graphics.lodBias && graphics.lodBusyCopies == o.graphics.lodBusyCopies && graphics.lodFade == o.graphics.lodFade && graphics.textureStreaming == o.graphics.textureStreaming && graphics.textureDetail == o.graphics.textureDetail && graphics.textureMemoryMb == o.graphics.textureMemoryMb && graphics.virtualTexturing == o.graphics.virtualTexturing && graphics.virtualTextureMb == o.graphics.virtualTextureMb && graphics.impostors == o.graphics.impostors && graphics.shadowRays == o.graphics.shadowRays && graphics.contactShadows == o.graphics.contactShadows && graphics.contactHalfRate == o.graphics.contactHalfRate && graphics.shadowCacheFrames == o.graphics.shadowCacheFrames && graphics.shadowLodBias == o.graphics.shadowLodBias && graphics.probeVisibility == o.graphics.probeVisibility && graphics.instantBounce == o.graphics.instantBounce && graphics.glowLight == o.graphics.glowLight && graphics.upscaler == o.graphics.upscaler && graphics.upscaleSharpness == o.graphics.upscaleSharpness && graphics.frameGeneration == o.graphics.frameGeneration && graphics.brightness == o.graphics.brightness &&
           graphics.weatherParticles == o.graphics.weatherParticles && graphics.weatherSurfaces == o.graphics.weatherSurfaces &&
           graphics.weatherClouds == o.graphics.weatherClouds && graphics.groundMist == o.graphics.groundMist && graphics.heatHaze == o.graphics.heatHaze && graphics.waterFoam == o.graphics.waterFoam && graphics.waterShore == o.graphics.waterShore && graphics.waterFlow == o.graphics.waterFlow && graphics.waterSpray == o.graphics.waterSpray &&
           graphics.skyTwinkle == o.graphics.skyTwinkle && graphics.cloudDetail == o.graphics.cloudDetail && graphics.cloudShadows == o.graphics.cloudShadows && graphics.cloudVolume == o.graphics.cloudVolume && graphics.cloudGlow == o.graphics.cloudGlow &&
           graphics.shadingRate == o.graphics.shadingRate && graphics.shadingRateStrength == o.graphics.shadingRateStrength &&
           graphics.renderer == o.graphics.renderer && graphics.uiScale == o.graphics.uiScale && graphics.menuLayout == o.graphics.menuLayout && graphics.showDebugOverlay == o.graphics.showDebugOverlay && graphics.fpsCounter == o.graphics.fpsCounter &&
           audio.master == o.audio.master && audio.music == o.audio.music && audio.effects == o.audio.effects &&
           audio.muteWhenUnfocused == o.audio.muteWhenUnfocused &&
           controls.mouseSensitivity == o.controls.mouseSensitivity && controls.invertY == o.controls.invertY && controls.vibration == o.controls.vibration &&
           controls.keyBindings == o.controls.keyBindings &&
           gameplay.difficulty == o.gameplay.difficulty &&
           gameplay.maxPhysicsStepsPerFrame == o.gameplay.maxPhysicsStepsPerFrame &&
           gameplay.showDamageNumbers == o.gameplay.showDamageNumbers && gameplay.localPlayers == o.gameplay.localPlayers &&
           text.language == o.text.language && text.subtitles == o.text.subtitles && text.subtitleSize == o.text.subtitleSize &&
           text.subtitleBackground == o.text.subtitleBackground && crosshair.style == o.crosshair.style &&
           crosshair.size == o.crosshair.size && crosshair.thickness == o.crosshair.thickness && accessibility.colorBlind == o.accessibility.colorBlind &&
           accessibility.colorBlindStrength == o.accessibility.colorBlindStrength && accessibility.highContrast == o.accessibility.highContrast &&
           accessibility.reduceMotion == o.accessibility.reduceMotion && accessibility.screenReader == o.accessibility.screenReader &&
           privacy.sendCrashReports == o.privacy.sendCrashReports &&
           performance.useEverything == o.performance.useEverything && performance.workerThreads == o.performance.workerThreads &&
           performance.stepBorrowsCore == o.performance.stepBorrowsCore &&
           performance.renderScale == o.performance.renderScale && performance.dynamicResolution == o.performance.dynamicResolution &&
           performance.backgroundFrameRate == o.performance.backgroundFrameRate && performance.pixelBudgetMpx == o.performance.pixelBudgetMpx && performance.maxLivePieces == o.performance.maxLivePieces && custom == o.custom;
}

std::string settingsToJson(const EngineSettings& s) {
    nlohmann::json j;
    j["version"] = 1;
    if (!s.profile.empty()) {
        j["profile"] = s.profile;
        j["profileRevision"] = s.profileRevision;
    }
    j["graphics"] = {
        {"fullscreen", s.graphics.fullscreen}, {"exclusiveFullscreen", s.graphics.exclusiveFullscreen},
        {"windowWidth", s.graphics.windowWidth}, {"windowHeight", s.graphics.windowHeight}, {"display", s.graphics.display}, {"vsync", s.graphics.vsync},
        {"frameRateLimit", s.graphics.frameRateLimit}, {"fieldOfView", s.graphics.fieldOfView},
        {"hairShadowDetail", s.graphics.hairShadowDetail}, {"autoLod", s.graphics.autoLod}, {"lodBias", s.graphics.lodBias}, {"lodBusyCopies", s.graphics.lodBusyCopies}, {"lodFade", s.graphics.lodFade}, {"textureStreaming", s.graphics.textureStreaming}, {"textureDetail", s.graphics.textureDetail}, {"textureMemoryMb", s.graphics.textureMemoryMb}, {"virtualTexturing", s.graphics.virtualTexturing}, {"virtualTextureMb", s.graphics.virtualTextureMb}, {"impostors", s.graphics.impostors}, {"shadows", s.graphics.shadows}, {"shadowResolution", s.graphics.shadowResolution}, {"msaa", s.graphics.msaa}, {"globalIllumination", s.graphics.globalIllumination}, {"reflections", s.graphics.reflections}, {"volumetricFog", s.graphics.volumetricFog}, {"smaa", s.graphics.smaa}, {"fxaa", s.graphics.fxaa}, {"cmaa", s.graphics.cmaa}, {"hashedAlpha", s.graphics.hashedAlpha}, {"liteShading", s.graphics.liteShading}, {"surfaceDecals", s.graphics.surfaceDecals}, {"lampHighlights", s.graphics.lampHighlights}, {"clusteredLamps", s.graphics.clusteredLamps}, {"leanShading", s.graphics.leanShading}, {"anisotropy", s.graphics.anisotropy}, {"taa", s.graphics.taa}, {"bloom", s.graphics.bloom}, {"depthOfField", s.graphics.depthOfField}, {"motionBlur", s.graphics.motionBlur}, {"occlusionCulling", s.graphics.occlusionCulling}, {"shadowRays", s.graphics.shadowRays}, {"contactShadows", s.graphics.contactShadows}, {"contactHalfRate", s.graphics.contactHalfRate}, {"shadowCacheFrames", s.graphics.shadowCacheFrames}, {"shadowLodBias", s.graphics.shadowLodBias}, {"probeVisibility", s.graphics.probeVisibility}, {"instantBounce", s.graphics.instantBounce}, {"glowLight", s.graphics.glowLight}, {"upscaler", s.graphics.upscaler}, {"upscaleSharpness", s.graphics.upscaleSharpness}, {"frameGeneration", s.graphics.frameGeneration}, {"brightness", s.graphics.brightness},
        {"weatherParticles", s.graphics.weatherParticles}, {"weatherSurfaces", s.graphics.weatherSurfaces}, {"weatherClouds", s.graphics.weatherClouds}, {"groundMist", s.graphics.groundMist}, {"heatHaze", s.graphics.heatHaze},
        {"waterFoam", s.graphics.waterFoam}, {"waterShore", s.graphics.waterShore}, {"waterFlow", s.graphics.waterFlow}, {"waterSpray", s.graphics.waterSpray},
        {"skyTwinkle", s.graphics.skyTwinkle}, {"cloudDetail", s.graphics.cloudDetail}, {"cloudShadows", s.graphics.cloudShadows}, {"cloudVolume", s.graphics.cloudVolume}, {"cloudGlow", s.graphics.cloudGlow},
        {"shadingRate", s.graphics.shadingRate}, {"shadingRateStrength", s.graphics.shadingRateStrength},
        {"renderer", s.graphics.renderer}, {"uiScale", s.graphics.uiScale}, {"menuLayout", s.graphics.menuLayout}, {"showDebugOverlay", s.graphics.showDebugOverlay}, {"fpsCounter", s.graphics.fpsCounter},
    };
    j["audio"] = {
        {"master", s.audio.master}, {"music", s.audio.music}, {"effects", s.audio.effects}, {"voice", s.audio.voice}, {"ui", s.audio.ui},
        {"muteWhenUnfocused", s.audio.muteWhenUnfocused},
    };
    j["controls"] = {
        {"mouseSensitivity", s.controls.mouseSensitivity}, {"invertY", s.controls.invertY}, {"vibration", s.controls.vibration},
        {"controllerLookSpeed", s.controls.controllerLookSpeed}, {"invertX", s.controls.invertX},
        {"stickDeadzone", s.controls.stickDeadzone}, {"triggerPoint", s.controls.triggerPoint},
        {"gyroAim", s.controls.gyroAim}, {"gyroSpeed", s.controls.gyroSpeed}, {"crouchMode", s.controls.crouchMode},
        {"controllerNotice", s.controls.controllerNotice},
        {"keyBindings", s.controls.keyBindings},
    };
    j["gameplay"] = {
        {"difficulty", s.gameplay.difficulty}, {"catchUpSteps", s.gameplay.maxPhysicsStepsPerFrame},
        {"showDamageNumbers", s.gameplay.showDamageNumbers}, {"localPlayers", s.gameplay.localPlayers},
    };
    j["text"] = {
        {"language", s.text.language}, {"subtitles", s.text.subtitles}, {"subtitleSize", s.text.subtitleSize},
        {"subtitleBackground", s.text.subtitleBackground},
    };
    j["crosshair"] = { {"style", s.crosshair.style}, {"size", s.crosshair.size}, {"thickness", s.crosshair.thickness} };
    j["accessibility"] = {
        {"colorBlind", s.accessibility.colorBlind}, {"colorBlindStrength", s.accessibility.colorBlindStrength},
        {"highContrast", s.accessibility.highContrast}, {"reduceMotion", s.accessibility.reduceMotion},
        {"screenReader", s.accessibility.screenReader},
    };
    j["privacy"] = { {"sendCrashReports", s.privacy.sendCrashReports} };
    j["performance"] = {
        {"useEverything", s.performance.useEverything}, {"workerThreads", s.performance.workerThreads},
        {"stepBorrowsCore", s.performance.stepBorrowsCore},
        {"renderScale", s.performance.renderScale}, {"pixelBudgetMpx", s.performance.pixelBudgetMpx}, {"dynamicResolution", s.performance.dynamicResolution}, {"backgroundFrameRate", s.performance.backgroundFrameRate}, {"maxLivePieces", s.performance.maxLivePieces},
    };
    j["custom"] = s.custom;
    return j.dump(2);
}

namespace {
// What a profile started on in an older revision. A saved value that still equals it was never chosen by hand (the file writes every
// setting down), so it moves to the new profile's value; any other value is the player's and stays.
struct ProfileMove {
    const char* profile;
    int before; // the revision these were the defaults of
    const char* section;
    const char* key;
    nlohmann::json was;
};
const ProfileMove kProfileMoves[] = {
    { "android", 1, "performance", "renderScale", 0.7 },  { "android", 1, "graphics", "upscaler", "auto" },
    { "ios", 1, "performance", "renderScale", 0.75 },     { "ios", 1, "graphics", "upscaler", "auto" },
    // Revision 3 (Kees 8 Dec 18:27: 30 fps is the least a phone should reach, not the cap): the phone's frame cap starts at 60.
    { "android", 2, "graphics", "frameRateLimit", 30 },   { "ios", 2, "graphics", "frameRateLimit", 30 },
    // Revision 4 (G462): lean surfaces start on in the phone profiles, and in the integrated GPU one (its revision 2).
    { "android", 3, "graphics", "leanShading", false },   { "ios", 3, "graphics", "leanShading", false },
    { "integrated-gpu", 1, "graphics", "leanShading", false },
    // Revision 5 (G450): the phone keeps at most 250 loose broken bits.
    { "android", 4, "performance", "maxLivePieces", 0.0 },   { "ios", 4, "performance", "maxLivePieces", 0.0 },
    // Revision 6 (G461): the phone filters textures at 2x, not 8x.
    { "android", 5, "graphics", "anisotropy", 8 },           { "ios", 5, "graphics", "anisotropy", 8 },
    // Revision 7 (G804): a phone test build (developer tools in) shows the frame rate; a file that still has it off as written moves
    // to the build's default (on in a test build, off in a release build, so a release build moves nothing).
    { "android", 6, "graphics", "fpsCounter", 0 },           { "ios", 6, "graphics", "fpsCounter", 0 },
    // G420 (Kees 20 Dec: any gain counts when the picture holds; phone 4.6% less GPU time, 0.2% picture diff): clustered lamps start
    // on in every profile (phones revision 8, integrated GPU 3, the others 2). A file that still has them off as written moves on.
    { "android", 7, "graphics", "clusteredLamps", false },   { "ios", 7, "graphics", "clusteredLamps", false },
    { "integrated-gpu", 2, "graphics", "clusteredLamps", false },
    { "desktop", 1, "graphics", "clusteredLamps", false },   { "desktop-low", 1, "graphics", "clusteredLamps", false },
    { "software-gpu", 1, "graphics", "clusteredLamps", false }, { "steam-deck", 1, "graphics", "clusteredLamps", false },
    { "handheld-pc", 1, "graphics", "clusteredLamps", false },  { "web", 1, "graphics", "clusteredLamps", false },
};

bool sameValue(const nlohmann::json& a, const nlohmann::json& b) {
    if (a.is_number() && b.is_number()) return std::abs(a.get<double>() - b.get<double>()) < 1e-4;
    return a == b;
}

void migrateSaved(nlohmann::json& j, const EngineSettings& defaults) {
    if (defaults.profile.empty()) return;
    const int saved = j.contains("profileRevision") && j["profileRevision"].is_number_integer() ? j["profileRevision"].get<int>() : 1;
    if (saved >= defaults.profileRevision) return;
    nlohmann::json now;
    try {
        now = nlohmann::json::parse(settingsToJson(defaults));
    } catch (const std::exception&) {
        return;
    }
    for (const ProfileMove& m : kProfileMoves) {
        if (defaults.profile != m.profile || saved > m.before) continue;
        if (!j.contains(m.section) || !j[m.section].is_object() || !j[m.section].contains(m.key) || !now.contains(m.section)) continue;
        if (sameValue(j[m.section][m.key], m.was) && now[m.section].contains(m.key)) j[m.section][m.key] = now[m.section][m.key];
    }
}
} // namespace

EngineSettings settingsFromJson(const std::string& text, const EngineSettings& defaults) {
    std::string why;
    nlohmann::json j;
    if (!datafile::parseAny(text, j, &why)) throw std::runtime_error("settings: invalid JSON or YAML: " + why);
    if (!j.is_object()) throw std::runtime_error("settings: top level must be an object");

    migrateSaved(j, defaults);
    EngineSettings s = defaults;
    const auto& g = section(j, "graphics");
    readIfPresent(g, "fullscreen", s.graphics.fullscreen);
    readIfPresent(g, "exclusiveFullscreen", s.graphics.exclusiveFullscreen);
    readIfPresent(g, "windowWidth", s.graphics.windowWidth);
    readIfPresent(g, "windowHeight", s.graphics.windowHeight);
    readIfPresent(g, "display", s.graphics.display);
    readIfPresent(g, "vsync", s.graphics.vsync);
    readIfPresent(g, "frameRateLimit", s.graphics.frameRateLimit);
    readIfPresent(g, "fieldOfView", s.graphics.fieldOfView);
    readIfPresent(g, "shadows", s.graphics.shadows);
    readIfPresent(g, "shadowResolution", s.graphics.shadowResolution);
    readIfPresent(g, "msaa", s.graphics.msaa);
    readIfPresent(g, "anisotropy", s.graphics.anisotropy);
    readIfPresent(g, "globalIllumination", s.graphics.globalIllumination);
    readIfPresent(g, "reflections", s.graphics.reflections);
    readIfPresent(g, "volumetricFog", s.graphics.volumetricFog);
    readIfPresent(g, "smaa", s.graphics.smaa);
    readIfPresent(g, "fxaa", s.graphics.fxaa);
    readIfPresent(g, "cmaa", s.graphics.cmaa);
    readIfPresent(g, "hashedAlpha", s.graphics.hashedAlpha);
    readIfPresent(g, "liteShading", s.graphics.liteShading);
    readIfPresent(g, "surfaceDecals", s.graphics.surfaceDecals);
    readIfPresent(g, "lampHighlights", s.graphics.lampHighlights);
    readIfPresent(g, "clusteredLamps", s.graphics.clusteredLamps);
    readIfPresent(g, "leanShading", s.graphics.leanShading);
    readIfPresent(g, "taa", s.graphics.taa);
    readIfPresent(g, "bloom", s.graphics.bloom);
    readIfPresent(g, "depthOfField", s.graphics.depthOfField);
    readIfPresent(g, "motionBlur", s.graphics.motionBlur);
    readIfPresent(g, "occlusionCulling", s.graphics.occlusionCulling);
    readIfPresent(g, "autoLod", s.graphics.autoLod);
    readIfPresent(g, "lodBias", s.graphics.lodBias);
    readIfPresent(g, "lodBusyCopies", s.graphics.lodBusyCopies);
    readIfPresent(g, "textureStreaming", s.graphics.textureStreaming);
    readIfPresent(g, "textureDetail", s.graphics.textureDetail);
    readIfPresent(g, "textureMemoryMb", s.graphics.textureMemoryMb);
    readIfPresent(g, "virtualTexturing", s.graphics.virtualTexturing);
    readIfPresent(g, "virtualTextureMb", s.graphics.virtualTextureMb);
    readIfPresent(g, "lodFade", s.graphics.lodFade);
    readIfPresent(g, "impostors", s.graphics.impostors);
    readIfPresent(g, "shadowRays", s.graphics.shadowRays);
    readIfPresent(g, "contactShadows", s.graphics.contactShadows);
    readIfPresent(g, "contactHalfRate", s.graphics.contactHalfRate);
    readIfPresent(g, "shadowCacheFrames", s.graphics.shadowCacheFrames);
    readIfPresent(g, "shadowLodBias", s.graphics.shadowLodBias);
    readIfPresent(g, "hairShadowDetail", s.graphics.hairShadowDetail);
    readIfPresent(g, "probeVisibility", s.graphics.probeVisibility);
    readIfPresent(g, "instantBounce", s.graphics.instantBounce);
    readIfPresent(g, "glowLight", s.graphics.glowLight);
    readIfPresent(g, "upscaler", s.graphics.upscaler);
    readIfPresent(g, "upscaleSharpness", s.graphics.upscaleSharpness);
    readIfPresent(g, "frameGeneration", s.graphics.frameGeneration);
    readIfPresent(g, "brightness", s.graphics.brightness);
    readIfPresent(g, "weatherParticles", s.graphics.weatherParticles);
    readIfPresent(g, "weatherSurfaces", s.graphics.weatherSurfaces);
    readIfPresent(g, "weatherClouds", s.graphics.weatherClouds);
    readIfPresent(g, "groundMist", s.graphics.groundMist);
    readIfPresent(g, "heatHaze", s.graphics.heatHaze);
    readIfPresent(g, "waterFoam", s.graphics.waterFoam);
    readIfPresent(g, "waterShore", s.graphics.waterShore);
    readIfPresent(g, "waterFlow", s.graphics.waterFlow);
    readIfPresent(g, "waterSpray", s.graphics.waterSpray);
    readIfPresent(g, "skyTwinkle", s.graphics.skyTwinkle);
    readIfPresent(g, "cloudDetail", s.graphics.cloudDetail);
    readIfPresent(g, "cloudShadows", s.graphics.cloudShadows);
    readIfPresent(g, "cloudVolume", s.graphics.cloudVolume);
    readIfPresent(g, "shadingRate", s.graphics.shadingRate);
    readIfPresent(g, "shadingRateStrength", s.graphics.shadingRateStrength);
    readIfPresent(g, "cloudGlow", s.graphics.cloudGlow);
    readIfPresent(g, "renderer", s.graphics.renderer);
    readIfPresent(g, "uiScale", s.graphics.uiScale);
    readIfPresent(g, "menuLayout", s.graphics.menuLayout);
    readIfPresent(g, "showDebugOverlay", s.graphics.showDebugOverlay);
    readIfPresent(g, "fpsCounter", s.graphics.fpsCounter);
    const auto& a = section(j, "audio");
    readIfPresent(a, "master", s.audio.master);
    readIfPresent(a, "music", s.audio.music);
    readIfPresent(a, "effects", s.audio.effects);
    readIfPresent(a, "voice", s.audio.voice);
    readIfPresent(a, "ui", s.audio.ui);
    readIfPresent(a, "muteWhenUnfocused", s.audio.muteWhenUnfocused);
    const auto& c = section(j, "controls");
    readIfPresent(c, "mouseSensitivity", s.controls.mouseSensitivity);
    readIfPresent(c, "invertY", s.controls.invertY);
    readIfPresent(c, "vibration", s.controls.vibration);
    readIfPresent(c, "controllerLookSpeed", s.controls.controllerLookSpeed);
    readIfPresent(c, "invertX", s.controls.invertX);
    readIfPresent(c, "stickDeadzone", s.controls.stickDeadzone);
    readIfPresent(c, "triggerPoint", s.controls.triggerPoint);
    readIfPresent(c, "gyroAim", s.controls.gyroAim);
    readIfPresent(c, "gyroSpeed", s.controls.gyroSpeed);
    readIfPresent(c, "crouchMode", s.controls.crouchMode);
    readIfPresent(c, "controllerNotice", s.controls.controllerNotice);
    // Merge, don't replace: a binding added in a newer build keeps its
    // default when an older file doesn't mention it.
    std::map<std::string, std::string> bindings;
    readIfPresent(c, "keyBindings", bindings);
    for (auto& [action, key] : bindings) s.controls.keyBindings[action] = key;
    const auto& gp = section(j, "gameplay");
    readIfPresent(gp, "difficulty", s.gameplay.difficulty);
    // G694: the old key was always written as 2 (the old default): only another number there was a choice.
    {
        int old = 0;
        readIfPresent(gp, "maxPhysicsStepsPerFrame", old);
        if (old != 2) s.gameplay.maxPhysicsStepsPerFrame = old;
    }
    readIfPresent(gp, "catchUpSteps", s.gameplay.maxPhysicsStepsPerFrame);
    readIfPresent(gp, "showDamageNumbers", s.gameplay.showDamageNumbers);
    readIfPresent(gp, "localPlayers", s.gameplay.localPlayers);
    const auto& tx = section(j, "text");
    readIfPresent(tx, "language", s.text.language);
    readIfPresent(tx, "subtitles", s.text.subtitles);
    readIfPresent(tx, "subtitleSize", s.text.subtitleSize);
    readIfPresent(tx, "subtitleBackground", s.text.subtitleBackground);
    const auto& ch = section(j, "crosshair");
    readIfPresent(ch, "style", s.crosshair.style);
    readIfPresent(ch, "size", s.crosshair.size);
    readIfPresent(ch, "thickness", s.crosshair.thickness);
    const auto& ac = section(j, "accessibility");
    readIfPresent(ac, "colorBlind", s.accessibility.colorBlind);
    readIfPresent(ac, "colorBlindStrength", s.accessibility.colorBlindStrength);
    readIfPresent(ac, "highContrast", s.accessibility.highContrast);
    readIfPresent(ac, "reduceMotion", s.accessibility.reduceMotion);
    readIfPresent(ac, "screenReader", s.accessibility.screenReader);
    readIfPresent(section(j, "privacy"), "sendCrashReports", s.privacy.sendCrashReports);
    const auto& pf = section(j, "performance");
    readIfPresent(pf, "useEverything", s.performance.useEverything);
    readIfPresent(pf, "workerThreads", s.performance.workerThreads);
    readIfPresent(pf, "stepBorrowsCore", s.performance.stepBorrowsCore);
    readIfPresent(pf, "renderScale", s.performance.renderScale);
    readIfPresent(pf, "pixelBudgetMpx", s.performance.pixelBudgetMpx);
    readIfPresent(pf, "dynamicResolution", s.performance.dynamicResolution);
    readIfPresent(pf, "backgroundFrameRate", s.performance.backgroundFrameRate);
    readIfPresent(pf, "maxLivePieces", s.performance.maxLivePieces);
    readIfPresent(j, "custom", s.custom);
    s.sanitize();
    return s;
}

EngineSettings loadSettingsFile(const std::string& path, std::string* errorOut, const EngineSettings& defaults) {
    std::string text;
    std::filesystem::path used;
    if (!datafile::readText(path, text, nullptr, &used)) {
        if (errorOut) *errorOut = "no settings file at '" + path + "' (using defaults)";
        return defaults;
    }
    try {
        return settingsFromJson(text, defaults);
    } catch (const std::exception& e) {
        if (errorOut) *errorOut = used.generic_string() + ": " + e.what();
        return defaults;
    }
}

bool settingsSaveBlocked(std::string* why) {
    auto set = [](const char* name) {
        const char* v = std::getenv(name);
        return v && *v && *v != '0';
    };
    if (set("KHY_SETTINGS_SAVE")) return false;
    for (const char* name : { "KHY_SETTINGS_READONLY", "KHY_QUIT_AT_FRAME", "KHY_SHOTS" })
        if (set(name)) {
            if (why) *why = std::string("an automated run (") + name + "; KHY_SETTINGS_SAVE=1 saves anyway)";
            return true;
        }
    return false;
}

bool saveSettingsFile(const EngineSettings& settings, const std::string& path) {
    const std::filesystem::path target = datafile::saveTarget(path); // settings.yml stays YAML
    std::ofstream out(target, std::ios::trunc);
    if (!out) return false;
    out << datafile::forFile(settingsToJson(settings) + '\n', target);
    return static_cast<bool>(out);
}

uint32_t liteShadingBits(const EngineSettings::Graphics& g) {
    // Lean surfaces (2048) and the lean sky (4096) stand on their own. G495: the lean sky skips the sky shader's cloud march, so
    // with 3D clouds on it wiped them out (2.0% of the picture, 13% of pixels at Ultra, walk_demo); with flat clouds it costs
    // 0.5%. It comes with lean surfaces only while the clouds are flat (cloudVolume 0, every phone preset).
    uint32_t bits = g.leanShading ? (2048u | (g.cloudVolume <= 0.0f ? 4096u : 0u)) : 0u;
    if (!g.liteShading) return bits;
    if (g.cloudShadows <= 0.0f) bits |= 2u;
    if (!g.contactShadows && g.shadowRays == "off") bits |= 4u;
    if (!g.surfaceDecals && g.weatherSurfaces <= 0.0f) bits |= 8u;
    if (g.groundMist <= 0.0f) bits |= 256u;
    if (!g.volumetricFog) bits |= 512u;
    if (!g.lampHighlights) bits |= 1024u;
    return bits;
}

} // namespace khy
