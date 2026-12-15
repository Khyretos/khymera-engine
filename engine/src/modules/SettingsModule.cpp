// Credit: see khy/Smaa.h.
#include "khy/modules/SettingsModule.h"

#include "khy/Application.h"
#include "khy/Accessibility.h"
#include "khy/Capabilities.h"
#include "khy/CrashReporter.h"
#include "khy/DataFile.h"
#include "khy/GameManifest.h"
#include "khy/Log.h"
#include "khy/SettingsCatalog.h"
#include "khy/modules/InputModule.h"
#include "khy/TextureStreaming.h"

#include <cstdlib>
#include <filesystem>
#include <string>

namespace khy {

void SettingsModule::init(Application& app) {
    m_app = &app;
    m_baseAmbient = app.lighting().ambientColor;
    std::string error;
    m_settings = loadSettingsFile(m_path, &error, app.targetDefaultSettings());
    if (!error.empty()) log::get(name())->info("{}", error);
    else log::get(name())->info("loaded settings from '{}'", std::filesystem::absolute(datafile::saveTarget(m_path)).generic_string());
    m_saved = m_settings;
    // KHY_QUALITY=low|medium|high|ultra|phone: that quality preset for this run, whatever the file says (proof runs and A/B pictures with no
    // hands; the Settings > Graphics > Quality row picks the same). Not written back unless the player saves.
    if (const char* want = std::getenv("KHY_QUALITY"); want && *want) {
        static const char* const kNames[kQualityPresetCount] = { "low", "medium", "high", "ultra", "phone" };
        bool found = false;
        for (int k = 0; k < kQualityPresetCount; ++k)
            if (std::string(want) == kNames[k]) {
                applyQualityPreset(m_settings, static_cast<QualityPreset>(k));
                log::get(name())->info("KHY_QUALITY={}: the {} preset for this run", want, kNames[k]);
                found = true;
            }
        if (!found) log::get(name())->warn("KHY_QUALITY={}: not low, medium, high, ultra or phone; ignored", want);
    }
    apply();
    const auto& g = m_settings.graphics;
    if (g.waterFoam < 1.0f || g.waterShore < 1.0f)
        log::get(name())->info("water's edge: foam {:.2f}, wet banks and shallows {:.2f}", g.waterFoam, g.waterShore);
    if (g.waterFlow != 1.0f) log::get(name())->info("river flow speed {:.2f}x", g.waterFlow);
}

void SettingsModule::apply() {
    if (!m_app) return;
    m_settings.sanitize();
    const auto& g = m_settings.graphics;
    m_app->window().moveToDisplay(g.display); // the saved monitor, when it's plugged in (ENG-F46)
    m_app->window().applyMode(g.fullscreen, g.exclusiveFullscreen, g.windowWidth, g.windowHeight);
    if (!m_app->glTier()) m_app->renderer().setVSync(g.vsync);
    m_app->setResourceBudget(computeBudget(m_settings, usableCpuCount())); // sets the frame cap too
    m_app->camera().fovDegrees = g.fieldOfView;
    m_app->lighting().shadowsEnabled = g.shadows;
    // The Vulkan frame's passes; the GL tier has none of them (docs/plans/rhi.md R4 greys them out).
    if (!m_app->glTier()) {
        m_app->setScreenGi(g.globalIllumination);
        m_app->setReflections(reflectionsFromName(g.reflections, Reflections::Off));
        m_app->setVolumetricFog(g.volumetricFog);
        m_app->setSmaa(g.smaa);
        m_app->setFxaa(g.fxaa);
        m_app->setCmaa(g.cmaa);
        m_app->setTaa(g.taa);
        m_app->setBloom(g.bloom);
        m_app->setDepthOfField(g.depthOfField);
        m_app->setMotionBlur(g.motionBlur);
        m_app->setOcclusionCulling(g.occlusionCulling);
        m_app->setShadowRays(shadowRaysFromName(g.shadowRays, ShadowRays::Off), shadowRaysSoftwareFromName(g.shadowRays));
        m_app->setContactShadows(g.contactShadows);
        m_app->setShadowCacheFrames(g.shadowCacheFrames);
        m_app->setShadowLodBias(g.shadowLodBias);
        m_app->setHairShadowDetail(g.hairShadowDetail);
        m_app->setLightProbeVisibility(g.probeVisibility); // ENG-F01
        m_app->renderer().setShadingRatePlayer(g.shadingRate, g.shadingRateStrength); // ENG-F06
    }
    m_app->weatherQuality() = WeatherQuality{ g.weatherParticles, g.weatherSurfaces, g.weatherClouds };
    m_app->setGroundMistAmount(g.groundMist);
    m_app->setHeatHaze(g.heatHaze); // task 203: the shimmer over flames
    m_app->lighting().water = { g.waterFoam, g.waterShore, g.waterFlow, g.waterSpray }; // ENG-F87: the water's edge, how fast rivers run; task 140: spray
    m_app->setGlowLight(m_app->glowLightGame(), g.glowLight);   // glowing materials lighting the probes
    m_app->setInstantBounce(g.instantBounce);                   // ENG-F01: live probes relit in full every frame
    m_app->skyQuality() = SkyQuality{ g.skyTwinkle, g.cloudDetail, g.cloudShadows, g.cloudVolume, g.cloudGlow };
    m_app->virtualTextureQuality() = VirtualTextureQuality{ g.virtualTexturing, g.virtualTextureMb };
    if (!m_app->glTier()) {
        m_app->setUpscaler(g.upscaler, g.upscaleSharpness);
        m_app->setFrameGeneration(g.frameGeneration);
        m_app->textureStreamer().setEnabled(g.textureStreaming);
        m_app->textureStreamer().setDetail(g.textureDetail);
        m_app->textureStreamer().setMemoryBudget(static_cast<size_t>(g.textureMemoryMb) * 1024 * 1024);
    }
    if (auto* input = m_app->getModule<InputModule>()) {
        for (int p = 0; p < input->players(); ++p) input->haptics(p).setScale(m_settings.controls.vibration);
        input->setPlayerFeel(playerFeelFrom(m_settings)); // dead zone, trigger point, look speed and invert, for every game
    }
    if (!m_app->glTier()) m_app->shadowMap().setBaseTileResolution(static_cast<uint32_t>(g.shadowResolution));
    m_app->lighting().ambientColor = m_baseAmbient * g.brightness;
    m_app->setPanelsVisible(g.showDebugOverlay);
    m_app->setFpsCounter(g.fpsCounter);
    // G694: the catch-up cap and the step mode: the player's own cap, else the game's (game.json "physics"), else the
    // engine's 4 (khy/StepPlan.h, docs/TIMESTEP.md).
    {
        const GameManifest game = currentProjectManifest({}); // read again: the editor may have changed it
        const int cap = m_settings.gameplay.maxPhysicsStepsPerFrame > 0 ? m_settings.gameplay.maxPhysicsStepsPerFrame
                      : game.catchUpSteps > 0                         ? game.catchUpSteps
                                                                      : static_cast<int>(kDefaultCatchUpSteps);
        m_app->setMaxFixedStepsPerFrame(static_cast<uint32_t>(cap));
        m_app->setStepMode(game.stepMode == "variable" ? StepMode::Variable : StepMode::Fixed, game.maxStep);
    }
    applyTextAndAccessibility(m_settings);
    crash::setOptIn(m_settings.privacy.sendCrashReports);
    crash::sendPendingInBackground(crash::defaultFolder()); // only does anything with the player's yes and a game's uploader
    for (ISettingsListener* listener : m_app->findCapability<ISettingsListener>()) {
        listener->onSettingsChanged(m_settings);
    }
}

bool SettingsModule::save() {
    m_settings.sanitize();
    if (std::string why; settingsSaveBlocked(&why)) {
        log::get(name())->info("settings not saved to '{}': {}", m_path, why);
        return true;
    }
    if (!saveSettingsFile(m_settings, m_path)) {
        log::get(name())->error("could not write settings to '{}'", m_path);
        return false;
    }
    m_saved = m_settings;
    log::get(name())->info("saved settings to '{}'", m_path);
    return true;
}

void SettingsModule::revert() {
    m_settings = m_saved;
    apply();
}

void SettingsModule::resetToDefaults() {
    // "Defaults" means this device's defaults: a Steam Deck resets to
    // the Steam Deck preset, not to desktop settings.
    m_settings = m_app ? m_app->targetDefaultSettings() : EngineSettings{};
    apply();
}

} // namespace khy
