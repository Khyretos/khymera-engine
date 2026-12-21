// Credit: see khy/Smaa.h.
#include "khy/SettingsCatalog.h"
#include "khy/Parse.h"
#include "khy/HardwareTarget.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <utility>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace khy {

namespace {

constexpr const char* kTabNames[kSettingsTabCount] = { "Display", "Graphics", "Effects", "Sound", "Controls", "Accessibility", "Game" };

// The list is written as a run of calls: each starts a row in the tab and
// heading given by the last tab() / group().
class Builder {
public:
    std::vector<SettingInfo> out;

    void tab(SettingsTab t) { m_tab = t; }
    void group(std::string g) { m_group = std::move(g); }

    SettingInfo& toggle(std::string key, std::string label, std::string hint, std::function<bool*(EngineSettings&)> field) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Toggle);
        i.toggle = std::move(field);
        return i;
    }
    SettingInfo& slider(std::string key, std::string label, std::string hint, std::function<float*(EngineSettings&)> field, float min, float max,
                        float step, std::string format) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Slider);
        i.number = std::move(field);
        i.min = min;
        i.max = max;
        i.step = step;
        i.format = std::move(format);
        return i;
    }
    SettingInfo& sliderInt(std::string key, std::string label, std::string hint, std::function<int*(EngineSettings&)> field, int min, int max, int step,
                           std::string format) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Slider);
        i.whole = std::move(field);
        i.min = static_cast<float>(min);
        i.max = static_cast<float>(max);
        i.step = static_cast<float>(step);
        i.format = std::move(format);
        return i;
    }
    // A choice saved as one of `values` in a text field.
    SettingInfo& choice(std::string key, std::string label, std::string hint, const std::function<std::string*(EngineSettings&)>& field,
                        std::vector<std::string> values, std::vector<std::string> options) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Choice);
        i.values = std::move(values);
        i.options = std::move(options);
        i.getIndex = [field, names = i.values](const EngineSettings& s) {
            const std::string& v = *field(const_cast<EngineSettings&>(s));
            for (size_t k = 0; k < names.size(); ++k)
                if (names[k] == v) return static_cast<int>(k);
            return 0;
        };
        i.setIndex = [field, names = i.values](EngineSettings& s, int k) { *field(s) = names[static_cast<size_t>(std::clamp(k, 0, int(names.size()) - 1))]; };
        return i;
    }
    // A choice saved as one of `values` in a whole-number field (the nearest one shows).
    SettingInfo& choiceInt(std::string key, std::string label, std::string hint, const std::function<int*(EngineSettings&)>& field, const std::vector<int>& values,
                           std::vector<std::string> options) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Choice);
        for (int v : values) i.values.push_back(std::to_string(v));
        i.options = std::move(options);
        i.getIndex = [field, values](const EngineSettings& s) {
            const int v = *field(const_cast<EngineSettings&>(s));
            int best = 0;
            for (size_t k = 0; k < values.size(); ++k)
                if (std::abs(values[k] - v) < std::abs(values[static_cast<size_t>(best)] - v)) best = static_cast<int>(k);
            return best;
        };
        i.setIndex = [field, values](EngineSettings& s, int k) { *field(s) = values[static_cast<size_t>(std::clamp(k, 0, int(values.size()) - 1))]; };
        return i;
    }
    // A choice with its own reading and writing (window mode, the quality preset).
    SettingInfo& choiceBy(std::string key, std::string label, std::string hint, std::vector<std::string> values, std::vector<std::string> options,
                          std::function<int(const EngineSettings&)> get, std::function<void(EngineSettings&, int)> set) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Choice);
        i.values = std::move(values);
        i.options = std::move(options);
        i.getIndex = std::move(get);
        i.setIndex = std::move(set);
        return i;
    }
    // A choice the menu fills from the machine (monitors, resolutions, languages).
    SettingInfo& dynamicChoice(std::string key, std::string label, std::string hint, std::function<std::string(const EngineSettings&)> get,
                               std::function<bool(EngineSettings&, const std::string&)> set) {
        SettingInfo& i = start(std::move(key), std::move(label), std::move(hint), SettingInfo::Kind::Choice);
        i.dynamic = true;
        i.getText = std::move(get);
        i.setText = std::move(set);
        return i;
    }

private:
    SettingInfo& start(std::string key, std::string label, std::string hint, SettingInfo::Kind kind) {
        SettingInfo i;
        i.key = std::move(key);
        i.tab = m_tab;
        i.group = m_group;
        i.label = std::move(label);
        i.hint = std::move(hint);
        i.kind = kind;
        out.push_back(std::move(i));
        return out.back();
    }
    SettingsTab m_tab = SettingsTab::Display;
    std::string m_group;
};

#define KHY_FIELD(path) [](EngineSettings& s) { return &s.path; }

// The 0..1 "how much of it" sliders: weather, water, sky (0 = off).
SettingInfo& amount(Builder& b, std::string key, std::string label, std::string hint, std::function<float*(EngineSettings&)> field) {
    return b.slider(std::move(key), std::move(label), std::move(hint), std::move(field), 0.0f, 1.0f, 0.25f, "%.2fx");
}

std::vector<SettingInfo> build() {
    Builder b;
    using T = SettingsTab;

    // ------------------------------------------------------------ Display
    b.tab(T::Display);
    b.group("SCREEN");
    b.choiceBy("graphics.windowMode", "Window mode",
               "Borderless sits over the desktop and switches away at once; exclusive owns the monitor, with its own resolution.",
               { "windowed", "borderless", "exclusive" }, { "Windowed", "Full screen (borderless)", "Full screen (exclusive)" },
               [](const EngineSettings& s) { return !s.graphics.fullscreen ? 0 : s.graphics.exclusiveFullscreen ? 2 : 1; },
               [](EngineSettings& s, int k) {
                   s.graphics.fullscreen = k != 0;
                   s.graphics.exclusiveFullscreen = k == 2;
               })
        .display = true;
    b.dynamicChoice("graphics.resolution", "Resolution",
                    "The window's size, or the monitor's mode in exclusive full screen. Borderless always uses the desktop's.",
                    [](const EngineSettings& s) { return resolutionText(s.graphics.windowWidth, s.graphics.windowHeight); },
                    [](EngineSettings& s, const std::string& v) {
                        int w = 0, h = 0;
                        if (!parseResolution(v, w, h)) return false;
                        s.graphics.windowWidth = w;
                        s.graphics.windowHeight = h;
                        return true;
                    })
        .display = true;
    b.out.back().visible = [](const EngineSettings& s) { return !s.graphics.fullscreen || s.graphics.exclusiveFullscreen; };
    b.dynamicChoice("graphics.display", "Monitor", "Which screen the game shows on, when there is more than one.",
                    [](const EngineSettings& s) { return s.graphics.display; },
                    [](EngineSettings& s, const std::string& v) {
                        s.graphics.display = v;
                        return true;
                    })
        .display = true;
    b.choice("gameplay.localPlayers", "Local players",
             "Players on this computer share the window, or each gets a window of their own (on another screen when there is one).",
             KHY_FIELD(gameplay.localPlayers), { "split", "windows" }, { "Split screen", "Separate windows" })
        .vulkanOnly = true;
    b.toggle("graphics.vsync", "VSync", "Waits for the screen before showing a frame: no tearing, a little more input delay.", KHY_FIELD(graphics.vsync))
        .vulkanOnly = true;
    {
        std::vector<std::string> options, values;
        for (int cap : frameCapChoices()) {
            options.push_back(cap == 0 ? "Off" : std::to_string(cap) + " fps");
            values.push_back(std::to_string(cap));
        }
        b.choiceBy("graphics.frameRateLimit", "Frame cap", "The most frames a second the game draws: less heat, noise and battery.", std::move(values),
                   std::move(options), [](const EngineSettings& s) { return nearestFrameCap(s.graphics.frameRateLimit); },
                   [](EngineSettings& s, int k) {
                       const std::vector<int>& caps = frameCapChoices();
                       s.graphics.frameRateLimit = static_cast<float>(caps[static_cast<size_t>(std::clamp(k, 0, int(caps.size()) - 1))]);
                   });
    }
    b.slider("performance.backgroundFrameRate", "Frame rate in the background", "The cap while the game's window isn't in front (0 = no cap).",
             KHY_FIELD(performance.backgroundFrameRate), 0.0f, 60.0f, 5.0f, "%.0f fps");
    b.choiceInt("graphics.fpsCounter", "Frame rate on screen", "A big frame-rate number top left, green at 60 and up.", KHY_FIELD(graphics.fpsCounter),
                { 0, 1, 2 }, { "Off", "Frames a second", "With frame time" });
    b.group("PICTURE");
    b.slider("performance.renderScale", "Render scale",
             "Draws the 3D view with fewer pixels and the upscaler fills it back in: the biggest single speed-up.",
             KHY_FIELD(performance.renderScale), 0.4f, 1.0f, 0.05f, "%.2fx"); // PF9: the GL tier draws at it too
    b.slider("performance.pixelBudgetMpx", "Picture size limit",
             "The most pixels the 3D view gets, in millions, whatever the screen (0.93 is 720p; 0 = no limit). A phone starts at 720p.",
             KHY_FIELD(performance.pixelBudgetMpx), 0.0f, 4.0f, 0.05f, "%.2f Mpx"); // PF9: and keeps to it
    b.slider("performance.maxLivePieces", "Loose broken pieces",
             "The most loose broken bits at once; past it the oldest bit lying still turns to dust. Progress is the same. 0 = 600. Phone: 250.",
             KHY_FIELD(performance.maxLivePieces), 0.0f, 2000.0f, 50.0f, "%.0f");
    b.toggle("performance.dynamicResolution", "Keep the frame rate",
             "Fewer pixels while the graphics card falls behind (down to 0.6x), more again after. Needs vsync or a limit; restart.",
             KHY_FIELD(performance.dynamicResolution))
        .vulkanOnly = true;
    b.choice("graphics.upscaler", "Upscaler", "How a smaller picture is brought up to the screen's size. Automatic picks the best one that runs here.",
             KHY_FIELD(graphics.upscaler), { "auto", "fsr3", "fsr2", "fsr1", "bilinear" },
             { "Automatic", "FSR 3.1", "FSR 2", "FSR 1", "Plain (bilinear)" })
        .vulkanOnly = true;
    b.slider("graphics.upscaleSharpness", "Upscaler sharpening", "0 is the sharpest, 2 is no sharpening at all.", KHY_FIELD(graphics.upscaleSharpness),
             0.0f, 2.0f, 0.1f, "%.1f")
        .vulkanOnly = true;
    b.toggle("graphics.frameGeneration", "Frame generation", "Makes an extra frame between two drawn ones: smoother motion, a little more delay.",
             KHY_FIELD(graphics.frameGeneration))
        .vulkanOnly = true;
    b.slider("graphics.fieldOfView", "Field of view", "How wide the camera sees, up and down, in degrees.", KHY_FIELD(graphics.fieldOfView), 50.0f, 110.0f,
             5.0f, "%.0f");
    b.slider("graphics.brightness", "Brightness", "Lifts or lowers the light in the shadows.", KHY_FIELD(graphics.brightness), 0.25f, 2.0f, 0.05f,
             "%.2fx");
    b.slider("graphics.uiScale", "Menu and HUD size", "How big menus, text and the HUD are.", KHY_FIELD(graphics.uiScale), 0.75f, 1.75f, 0.05f, "%.2fx");
    b.choice("graphics.menuLayout", "Menu layout",
             "Full screen explains each setting beside it; the side panel keeps the game in view. Automatic: full on big screens, the panel on phones.",
             KHY_FIELD(graphics.menuLayout), { "auto", "side", "full" }, { "Automatic", "Side panel", "Full screen" });
    b.choice("graphics.renderer", "Renderer", "Which graphics API draws the game.", KHY_FIELD(graphics.renderer),
             { "auto", "vulkan", "gl", "gles" }, { "Automatic", "Vulkan", "OpenGL", "OpenGL ES" })
        .restart = true;

    // ------------------------------------------------------------ Graphics
    b.tab(T::Graphics);
    b.group("QUALITY");
    b.choiceBy("graphics.quality", "Quality",
               "Sets the costly graphics settings together. High is the default; change any one below and it shows Custom.",
               { "low", "medium", "high", "ultra", "phone", "custom" }, { "Low", "Medium", "High", "Ultra", "Phone-like", "Custom" },
               [](const EngineSettings& s) {
                   const int k = matchingQualityPreset(s);
                   return k < 0 ? kQualityPresetCount : k;
               },
               [](EngineSettings& s, int k) {
                   if (k >= 0 && k < kQualityPresetCount) applyQualityPreset(s, static_cast<QualityPreset>(k));
               });
    b.group("EDGES");
    b.choiceInt("graphics.msaa", "Multisampling", "Smooths the edges of shapes.", KHY_FIELD(graphics.msaa), { 1, 2, 4, 8 },
                { "Off", "2x", "4x", "8x" })
        .restart = true;
    b.choiceInt("graphics.anisotropy", "Texture filtering", "Sharper ground and walls seen at a slant. Costs a little on a phone, which starts at 2x. Restart.",
                KHY_FIELD(graphics.anisotropy), { 1, 2, 4, 8, 16 }, { "Off", "2x", "4x", "8x", "16x" })
        .restart = true;
    b.toggle("graphics.smaa", "Edge smoothing (SMAA)", "Smooths the edges multisampling misses, such as leaves and fences. Costs little.",
             KHY_FIELD(graphics.smaa))
        .vulkanOnly = true;
    b.toggle("graphics.fxaa", "Fast edge smoothing (FXAA)", "One cheap pass that smooths edges, softer than SMAA. For weak machines; SMAA wins if both are on.",
             KHY_FIELD(graphics.fxaa))
        .vulkanOnly = true;
    b.toggle("graphics.cmaa", "Edge-run smoothing (CMAA)", "Follows each edge and blends by the area a line through it covers: sharper than FXAA, cheaper than SMAA. SMAA wins if both are on.",
             KHY_FIELD(graphics.cmaa))
        .vulkanOnly = true;
    auto& hashedRow = b.toggle("graphics.hashedAlpha", "Hashed leaf edges",
                               "Cut-out leaves use a noise test that TAA or FSR 2 smooths into soft edges. Only with MSAA off and TAA or FSR 2 on; restart.",
                               KHY_FIELD(graphics.hashedAlpha));
    hashedRow.vulkanOnly = true;
    hashedRow.restart = true;
    auto& liteRow = b.toggle("graphics.liteShading", "Lite shading",
                             "Leaves the cloud and contact shadow lookups out of the shaders while those are off: same picture, less GPU time on a phone. Restart.",
                             KHY_FIELD(graphics.liteShading));
    liteRow.vulkanOnly = true;
    liteRow.restart = true;
    auto& decalRow = b.toggle("graphics.surfaceDecals", "Surface decals",
                              "Scorch marks and damage drawn on surfaces. Off with lite shading also drops them (and wet and snow) from the shaders. Restart.",
                              KHY_FIELD(graphics.surfaceDecals));
    decalRow.vulkanOnly = true;
    decalRow.restart = true;
    auto& lampRow = b.toggle("graphics.lampHighlights", "Lamp highlights",
                             "The glossy shine of lamps on surfaces. Off with lite shading leaves it out of the shaders: less GPU time. Restart.",
                             KHY_FIELD(graphics.lampHighlights));
    lampRow.vulkanOnly = true;
    lampRow.restart = true;
    auto& clusterLampRow = b.toggle("graphics.clusteredLamps", "Clustered lamps",
                                    "Lamps without shadows light only the parts of the view they reach (many street lamps cost less at night). Restart.",
                                    KHY_FIELD(graphics.clusteredLamps));
    clusterLampRow.vulkanOnly = true;
    clusterLampRow.restart = true;
    auto& leanRow = b.toggle("graphics.leanShading", "Lean surfaces",
                             "Leaves out normal maps and shine textures: a few percent less GPU time, flatter detail up close. With flat clouds, a simpler sky. Restart.",
                             KHY_FIELD(graphics.leanShading));
    leanRow.vulkanOnly = true;
    leanRow.restart = true;
    b.toggle("graphics.taa", "Temporal smoothing (TAA)", "The smoothest edges when standing still, a little softer while moving.", KHY_FIELD(graphics.taa))
        .vulkanOnly = true;
    b.group("SHADOWS");
    b.toggle("graphics.shadows", "Shadows", "The sun's shadows. Off is much faster and much flatter.", KHY_FIELD(graphics.shadows));
    b.choiceInt("graphics.shadowResolution", "Shadow detail", "Sharper shadow edges cost video memory and time.", KHY_FIELD(graphics.shadowResolution),
                { 1024, 2048 }, { "Normal", "High" })
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.shadows; };
    b.toggle("graphics.contactShadows", "Contact shadows", "Short, sharp shadows where things touch the ground.", KHY_FIELD(graphics.contactShadows))
        .vulkanOnly = true;
    b.toggle("graphics.contactHalfRate", "Contact shadows at half rate", "Half of the pixels each frame, the rest kept from the last one. A little faster.",
             KHY_FIELD(graphics.contactHalfRate))
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.contactShadows; };
    b.choiceInt("graphics.shadowCacheFrames", "Far shadow updates",
                "How often the farthest shadows are drawn again. Less often is faster; far shadows of moving things lag a little.",
                KHY_FIELD(graphics.shadowCacheFrames), { 1, 2, 4 }, { "Every frame", "Every 2nd frame", "Every 4th frame" })
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.shadows; };
    b.choiceInt("graphics.shadowLodBias", "Far shadow detail",
                "How detailed the things casting the farthest shadows are. Coarser is faster; the far shadow loses a little shape.",
                KHY_FIELD(graphics.shadowLodBias), { 0, 1, 2 }, { "Full", "A level coarser", "Two levels coarser" })
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.shadows; };
    b.choiceInt("graphics.hairShadowDetail", "Hair shadow detail",
                "How many hairs and how much of each cast the sun's shadow. Fast looks the same up close at a third of Full's cost.",
                KHY_FIELD(graphics.hairShadowDetail), { 0, 1, 2 }, { "Full", "Balanced", "Fast" })
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.shadows; };
    b.choice("graphics.shadowRays", "Ray-traced shadows",
             "Shadows traced for real: far away only (Khymera) or everywhere (classic). Software runs on any graphics card, slower.",
             KHY_FIELD(graphics.shadowRays), { "off", "khy", "classic", "khy_software", "classic_software" },
             { "Off", "Far away (Khymera)", "Everywhere", "Far away, software", "Everywhere, software" })
        .vulkanOnly = true;
    b.out.back().optionNeeds = { SettingNeed{}, SettingNeed{ SettingNeed::RayQuery, 0 }, SettingNeed{ SettingNeed::RayQuery, 0 }, SettingNeed{ SettingNeed::SoftwareRays, 0 }, SettingNeed{ SettingNeed::SoftwareRays, 0 } };
    b.group("LIGHT");
    b.toggle("graphics.globalIllumination", "Bounced light", "Light bouncing between nearby surfaces and soft shade in corners.",
             KHY_FIELD(graphics.globalIllumination))
        .vulkanOnly = true;
    b.choice("graphics.reflections", "Reflections", "Reflections on smooth surfaces: from the screen, with rays past its edge (Khymera), or all with rays.",
             KHY_FIELD(graphics.reflections), { "off", "screen", "khy", "classic" }, { "Off", "From the screen", "Screen and rays (Khymera)", "All rays" })
        .vulkanOnly = true;
    b.out.back().optionNeeds = { SettingNeed{}, SettingNeed{}, SettingNeed{ SettingNeed::RayQuery, 0 }, SettingNeed{ SettingNeed::RayQuery, 0 } };
    b.toggle("graphics.probeVisibility", "Keep light out of walls", "Stops light probes leaking light through walls. Costs a little time.",
             KHY_FIELD(graphics.probeVisibility))
        .vulkanOnly = true;
    b.slider("graphics.glowLight", "Light from glowing things", "How much glowing materials light what is around them.", KHY_FIELD(graphics.glowLight),
             0.0f, 1.0f, 0.25f, "%.2fx")
        .vulkanOnly = true;
    b.toggle("graphics.instantBounce", "Instant bounce light", "Bounced light follows a lamp or the sun at once (about 1 ms of CPU). Off: it catches up in a second or two.",
             KHY_FIELD(graphics.instantBounce))
        .vulkanOnly = true;
    b.choice("graphics.shadingRate", "Variable-rate shading", "Shades parts of the picture less finely where you won't notice. Faster.",
             KHY_FIELD(graphics.shadingRate), { "game", "off", "foveated", "adaptive", "both" },
             { "As the game sets it", "Off", "Sharp where you look", "Sharp where there is detail", "Both" })
        .vulkanOnly = true;
    b.out.back().optionNeeds = { SettingNeed{}, SettingNeed{}, SettingNeed{ SettingNeed::ShadingRate, 0 }, SettingNeed{ SettingNeed::ShadingRate, 0 }, SettingNeed{ SettingNeed::ShadingRate, 0 } };
    b.slider("graphics.shadingRateStrength", "Shading savings", "How much variable-rate shading saves: more is faster and coarser.",
             KHY_FIELD(graphics.shadingRateStrength), 0.0f, 2.0f, 0.25f, "%.2fx")
        .vulkanOnly = true;
    b.out.back().needs.gpu = SettingNeed::ShadingRate;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.shadingRate != "off"; };
    b.group("DETAIL");
    b.toggle("graphics.autoLod", "Simpler far models", "Small, far objects use simpler shapes. Much faster in big scenes.", KHY_FIELD(graphics.autoLod));
    b.slider("graphics.lodBias", "Detail distance", "More keeps the full shapes further away; less drops them sooner.", KHY_FIELD(graphics.lodBias), 0.25f,
             4.0f, 0.25f, "%.2fx");
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.autoLod; };
    b.choiceInt("graphics.lodBusyCopies", "Busy scenes", "In scenes with more objects than this, detail distance shrinks (to 1x at most) to keep the frame rate.",
                KHY_FIELD(graphics.lodBusyCopies), { 0, 2500, 5000, 10000, 20000, 50000 }, { "Off", "2 500", "5 000", "10 000", "20 000", "50 000" });
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.autoLod; };
    b.slider("graphics.lodFade", "Detail fade", "Seconds an object takes to blend into its simpler shape (0 = switch at once).", KHY_FIELD(graphics.lodFade),
             0.0f, 1.0f, 0.05f, "%.2f s");
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.autoLod; };
    b.toggle("graphics.impostors", "Picture cards far away", "Far models with a baked picture card draw as that card.", KHY_FIELD(graphics.impostors));
    b.toggle("graphics.occlusionCulling", "Skip hidden objects", "Objects behind others aren't drawn. Faster in towns and indoors.",
             KHY_FIELD(graphics.occlusionCulling))
        .vulkanOnly = true;
    b.group("TEXTURES");
    b.toggle("graphics.textureStreaming", "Stream textures", "Loads only the texture detail the screen needs. Off loads every texture whole.",
             KHY_FIELD(graphics.textureStreaming))
        .vulkanOnly = true;
    b.slider("graphics.textureDetail", "Texture detail", "Lower is blurrier and uses less video memory.", KHY_FIELD(graphics.textureDetail), 0.25f, 1.0f,
             0.25f, "%.2fx")
        .vulkanOnly = true;
    b.choiceInt("graphics.textureMemoryMb", "Texture memory", "The most video memory textures may use. Automatic fits the graphics card.",
                KHY_FIELD(graphics.textureMemoryMb), { 0, 512, 1024, 2048, 4096, 8192 }, { "Auto", "512 MB", "1024 MB", "2048 MB", "4096 MB", "8192 MB" })
        .vulkanOnly = true;
    b.toggle("graphics.virtualTexturing", "Virtual textures", "Ground baked into pages where a game uses it. Off blends the layers live.",
             KHY_FIELD(graphics.virtualTexturing))
        .vulkanOnly = true;
    b.choiceInt("graphics.virtualTextureMb", "Virtual texture cache", "Smaller is blurrier sooner and uses less video memory.",
                KHY_FIELD(graphics.virtualTextureMb), { 16, 32, 64, 128, 256 }, { "16 MB", "32 MB", "64 MB", "128 MB", "256 MB" })
        .vulkanOnly = true;
    b.out.back().visible = [](const EngineSettings& s) { return s.graphics.virtualTexturing; };
    b.group("COMPUTER");
    b.toggle("performance.useEverything", "Use the whole computer",
             "Off leaves room for other programs. On lets the game take every core and the full graphics card.", KHY_FIELD(performance.useEverything));
    b.choiceInt("performance.workerThreads", "Worker threads", "How many processor threads the game works on. Automatic leaves the rest for the computer.",
                KHY_FIELD(performance.workerThreads), { 0, 2, 4, 6, 8, 12, 16 }, { "Automatic", "2", "4", "6", "8", "12", "16" })
        .restart = true;
    b.out.back().optionNeeds = { SettingNeed{}, SettingNeed{ 0, 2 }, SettingNeed{ 0, 4 }, SettingNeed{ 0, 6 }, SettingNeed{ 0, 8 }, SettingNeed{ 0, 12 }, SettingNeed{ 0, 16 } };
    b.toggle("performance.stepBorrowsCore", "Physics borrows the free core",
             "While soft bodies step the game only waits, so they also use the core left for the computer. Automatic threads only. Restart.",
             KHY_FIELD(performance.stepBorrowsCore))
        .restart = true;

    // ------------------------------------------------------------ Effects
    b.tab(T::Effects);
    b.group("CAMERA");
    b.toggle("graphics.bloom", "Bloom", "Bright light glows into what is around it.", KHY_FIELD(graphics.bloom)).vulkanOnly = true;
    b.toggle("graphics.depthOfField", "Depth of field", "Blurs what is in front of and behind what the camera looks at.", KHY_FIELD(graphics.depthOfField))
        .vulkanOnly = true;
    b.toggle("graphics.motionBlur", "Motion blur", "Smears the picture when the camera moves fast.", KHY_FIELD(graphics.motionBlur)).vulkanOnly = true;
    b.toggle("graphics.volumetricFog", "Light in the air", "Fog lit for real: light shafts through trees and halos round lamps.",
             KHY_FIELD(graphics.volumetricFog))
        .vulkanOnly = true;
    b.group("WEATHER");
    amount(b, "graphics.weatherParticles", "Rain and snow", "How much falling rain and snow is drawn (0 = none).", KHY_FIELD(graphics.weatherParticles));
    amount(b, "graphics.weatherSurfaces", "Wet and snowy ground", "Puddles, wet shine and snow lying on the ground.", KHY_FIELD(graphics.weatherSurfaces));
    amount(b, "graphics.weatherClouds", "Clouds", "How many weather clouds are drawn.", KHY_FIELD(graphics.weatherClouds));
    amount(b, "graphics.groundMist", "Ground mist", "How thick the low mist that parts round you is drawn (0 = none).", KHY_FIELD(graphics.groundMist));
    amount(b, "graphics.heatHaze", "Heat haze", "How much the hot air over fire and torches shimmers (0 = none).", KHY_FIELD(graphics.heatHaze));
    b.group("WATER");
    amount(b, "graphics.waterFoam", "Shore foam", "Foam where water meets the land.", KHY_FIELD(graphics.waterFoam));
    amount(b, "graphics.waterShore", "Wet banks and shallows", "Darker wet banks and see-through shallows.", KHY_FIELD(graphics.waterShore));
    b.slider("graphics.waterFlow", "River flow speed", "How fast rivers run, times the game's own (0 = still).", KHY_FIELD(graphics.waterFlow), 0.0f, 2.0f,
             0.25f, "%.2fx");
    amount(b, "graphics.waterSpray", "Splash spray", "The drops a splash throws into the air (0 = none).", KHY_FIELD(graphics.waterSpray));
    b.group("SKY");
    amount(b, "graphics.skyTwinkle", "Twinkling and shooting stars", "Stars that twinkle and the odd shooting star at night.",
           KHY_FIELD(graphics.skyTwinkle));
    amount(b, "graphics.cloudDetail", "Cloud shape and light", "Finer cloud shapes and light through them.", KHY_FIELD(graphics.cloudDetail));
    amount(b, "graphics.cloudShadows", "Cloud shadows", "Clouds' shadows drifting over the ground.", KHY_FIELD(graphics.cloudShadows));
    amount(b, "graphics.cloudVolume", "3D clouds", "Clouds with real depth (0 = flat clouds, much faster).", KHY_FIELD(graphics.cloudVolume)).vulkanOnly = true;
    amount(b, "graphics.cloudGlow", "Sunset glow on clouds", "The warm light under the clouds at sunrise and sunset.", KHY_FIELD(graphics.cloudGlow));

    // ------------------------------------------------------------ Sound
    b.tab(T::Sound);
    b.group("VOLUME");
    b.sliderInt("audio.master", "Volume", "Everything the game plays.", KHY_FIELD(audio.master), 0, 100, 5, "%d%%");
    b.sliderInt("audio.music", "Music", "The music.", KHY_FIELD(audio.music), 0, 100, 5, "%d%%");
    b.sliderInt("audio.effects", "Effects", "Footsteps, hits, the world around you.", KHY_FIELD(audio.effects), 0, 100, 5, "%d%%");
    b.sliderInt("audio.voice", "Voices", "Speech and voice chat.", KHY_FIELD(audio.voice), 0, 100, 5, "%d%%");
    b.sliderInt("audio.ui", "Menus and alerts", "Menu clicks and alert sounds.", KHY_FIELD(audio.ui), 0, 100, 5, "%d%%");
    b.toggle("audio.muteWhenUnfocused", "Quiet when in the background", "No sound while another window is in front.", KHY_FIELD(audio.muteWhenUnfocused));

    // ------------------------------------------------------------ Controls
    b.tab(T::Controls);
    b.group("MOUSE");
    b.slider("controls.mouseSensitivity", "Look speed", "How fast the mouse turns the view.", KHY_FIELD(controls.mouseSensitivity), 0.1f, 3.0f, 0.1f, "%.1f");
    b.group("CONTROLLER");
    b.slider("controls.controllerLookSpeed", "Stick look speed", "How fast the right stick turns the view.", KHY_FIELD(controls.controllerLookSpeed), 0.1f,
             3.0f, 0.1f, "%.1f");
    b.slider("controls.stickDeadzone", "Stick dead zone", "How far a stick moves before it counts. Raise it if the view drifts (0 = the game's own).",
             KHY_FIELD(controls.stickDeadzone), 0.0f, 0.5f, 0.05f, "%.2f");
    b.slider("controls.triggerPoint", "Trigger press point", "How far a trigger goes down before it presses (0 = the game's own).",
             KHY_FIELD(controls.triggerPoint), 0.0f, 0.9f, 0.1f, "%.1f");
    b.choice("controls.gyroAim", "Gyro aim", "Turn the controller to turn the view, on controllers with a gyro (motion sensor).",
             KHY_FIELD(controls.gyroAim), { "off", "aim", "always" }, { "Off", "While aiming", "Always" });
    b.slider("controls.gyroSpeed", "Gyro speed", "How far the view turns when you turn the controller.", KHY_FIELD(controls.gyroSpeed), 0.1f, 3.0f,
             0.1f, "%.1f");
    b.out.back().visible = [](const EngineSettings& s) { return s.controls.gyroAim != "off"; };
    b.toggle("controls.controllerNotice", "Controller connected card",
             "Show a card at the bottom right naming a controller when it is plugged in or taken out.", KHY_FIELD(controls.controllerNotice));
    b.slider("controls.vibration", "Controller vibration", "How strongly the controller shakes (0 = off).", KHY_FIELD(controls.vibration), 0.0f, 1.5f,
             0.25f, "%.2fx");
    b.group("BOTH");
    b.choice("controls.crouchMode", "Crouch", "Press once to crouch and again to stand, or stay crouched only while the button is held.",
             KHY_FIELD(controls.crouchMode), { "toggle", "hold" }, { "Toggle", "Hold" });
    b.toggle("controls.invertY", "Invert up and down", "Pushing up looks down, like a plane's stick.", KHY_FIELD(controls.invertY));
    b.toggle("controls.invertX", "Invert left and right", "Pushing right turns the view left.", KHY_FIELD(controls.invertX));

    b.group("CROSSHAIR");
    b.choice("crosshair.style", "Crosshair", "The aim mark in the middle of the screen, in games that show one.", KHY_FIELD(crosshair.style),
             { "cross", "dot", "off" }, { "Cross", "Dot", "Off" });
    b.slider("crosshair.size", "Crosshair size", "How wide the crosshair is, in pixels.", KHY_FIELD(crosshair.size), 2.0f, 64.0f, 1.0f, "%.0f px");
    b.out.back().visible = [](const EngineSettings& s) { return s.crosshair.style != "off"; };
    b.slider("crosshair.thickness", "Crosshair thickness", "How thick the cross's lines are, in pixels.", KHY_FIELD(crosshair.thickness), 1.0f, 8.0f,
             1.0f, "%.0f px");
    b.out.back().visible = [](const EngineSettings& s) { return s.crosshair.style == "cross"; };

    // ------------------------------------------------------------ Accessibility
    b.tab(T::Accessibility);
    b.group("LANGUAGE");
    b.dynamicChoice("text.language", "Language", "The language of menus and subtitles. Automatic follows the computer's.",
                    [](const EngineSettings& s) { return s.text.language; },
                    [](EngineSettings& s, const std::string& v) {
                        if (v.empty()) return false;
                        s.text.language = v;
                        return true;
                    });
    b.toggle("text.subtitles", "Subtitles", "Words for speech and important sounds.", KHY_FIELD(text.subtitles));
    b.slider("text.subtitleSize", "Subtitle size", "How big the subtitles are.", KHY_FIELD(text.subtitleSize), 0.75f, 2.5f, 0.25f, "%.2fx");
    b.out.back().visible = [](const EngineSettings& s) { return s.text.subtitles; };
    b.slider("text.subtitleBackground", "Subtitle background", "How dark the box behind the subtitles is (0 = none).", KHY_FIELD(text.subtitleBackground),
             0.0f, 1.0f, 0.1f, "%.1f");
    b.out.back().visible = [](const EngineSettings& s) { return s.text.subtitles; };
    b.group("SEEING");
    b.choice("accessibility.colorBlind", "Colour-blind mode", "Shifts colours so the ones you mix up tell apart.", KHY_FIELD(accessibility.colorBlind),
             { "off", "protanopia", "deuteranopia", "tritanopia" }, { "Off", "Protanopia (red)", "Deuteranopia (green)", "Tritanopia (blue)" });
    b.slider("accessibility.colorBlindStrength", "Colour-blind strength", "How strongly the colours are shifted.",
             KHY_FIELD(accessibility.colorBlindStrength), 0.0f, 1.0f, 0.1f, "%.1f");
    b.out.back().visible = [](const EngineSettings& s) { return s.accessibility.colorBlind != "off"; };
    b.toggle("accessibility.highContrast", "High contrast", "Menus in white on black with thicker outlines.", KHY_FIELD(accessibility.highContrast));
    b.toggle("accessibility.reduceMotion", "Reduce motion", "No screen shake, motion blur or camera sway.", KHY_FIELD(accessibility.reduceMotion));
    b.toggle("accessibility.screenReader", "Screen reader", "Menus and notices are read out loud.", KHY_FIELD(accessibility.screenReader));
    b.group("PRIVACY");
    b.toggle("privacy.sendCrashReports", "Send crash reports", "When the game crashes, the report may be sent to its makers. Nothing else leaves.",
             KHY_FIELD(privacy.sendCrashReports));
    return std::move(b.out);
}

#undef KHY_FIELD

std::string numberText(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
    return buf;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Exactly a number, nothing after it.
bool parseNumber(const std::string& text, float& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

} // namespace

const char* settingsTabName(SettingsTab tab) {
    const int k = static_cast<int>(tab);
    return k >= 0 && k < kSettingsTabCount ? kTabNames[k] : "";
}

bool settingsTabFromName(std::string_view name, SettingsTab& out) {
    const std::string want = lower(name);
    for (int k = 0; k < kSettingsTabCount; ++k)
        if (lower(kTabNames[k]) == want) {
            out = static_cast<SettingsTab>(k);
            return true;
        }
    return false;
}

const std::vector<SettingInfo>& settingsCatalog() {
    static const std::vector<SettingInfo> list = build();
    return list;
}

namespace {
std::string needLockedBy(const SettingNeed& n, const MachineCaps& c) {
    if ((n.gpu & SettingNeed::RayQuery) && !c.rayQuery) return "Needs ray tracing hardware";
    if ((n.gpu & SettingNeed::SoftwareRays) && !c.softwareRays) return "Needs a newer graphics driver (buffer addresses)";
    if ((n.gpu & SettingNeed::ShadingRate) && !c.shadingRate) return "Needs variable-rate shading";
    if (n.cpuThreads > 0 && c.cpuThreads > 0 && c.cpuThreads < n.cpuThreads)
        return "More threads than this processor has";
    return {};
}
} // namespace

std::string settingLockedBy(const SettingInfo& info, const MachineCaps& caps) {
    if (info.vulkanOnly && !caps.vulkan) return "Vulkan only";
    if (std::string why = needLockedBy(info.needs, caps); !why.empty()) return why;
    // A choice none of whose options runs here is locked as a whole.
    if (!info.optionNeeds.empty()) {
        for (size_t k = 0; k < info.options.size(); ++k)
            if (settingOptionLockedBy(info, k, caps).empty()) return {};
        return settingOptionLockedBy(info, 0, caps);
    }
    return {};
}

std::string settingOptionLockedBy(const SettingInfo& info, size_t option, const MachineCaps& caps) {
    if (option >= info.optionNeeds.size()) return {};
    return needLockedBy(info.optionNeeds[option], caps);
}

std::string settingNeedText(const SettingNeed& n) {
    std::string out;
    auto add = [&out](const std::string& w) { out += (out.empty() ? "" : ", ") + w; };
    if (n.gpu & SettingNeed::RayQuery) add("ray tracing hardware (VK_KHR_ray_query)");
    if (n.gpu & SettingNeed::SoftwareRays) add("buffer device addresses (the compute ray tracer)");
    if (n.gpu & SettingNeed::ShadingRate) add("variable-rate shading (fragment shading rate)");
    if (n.cpuThreads > 0) add(std::to_string(n.cpuThreads) + " processor threads");
    return out;
}

const SettingInfo* findSetting(std::string_view key) {
    for (const SettingInfo& i : settingsCatalog())
        if (i.key == key) return &i;
    return nullptr;
}

bool desktopOnlySetting(std::string_view key) {
    return key == "graphics.windowMode" || key == "graphics.display" || key == "graphics.resolution" || key == "graphics.vsync" ||
           key == "gameplay.localPlayers"; // G640: a phone has one screen
}

std::string settingValue(const SettingInfo& info, const EngineSettings& s) {
    EngineSettings& m = const_cast<EngineSettings&>(s); // the field accessors only read here
    switch (info.kind) {
    case SettingInfo::Kind::Toggle: return *info.toggle(m) ? "true" : "false";
    case SettingInfo::Kind::Slider: return info.number ? numberText(*info.number(m)) : std::to_string(*info.whole(m));
    case SettingInfo::Kind::Choice:
        if (info.dynamic) return info.getText(s);
        {
            const int k = info.getIndex(s);
            return k >= 0 && static_cast<size_t>(k) < info.values.size() ? info.values[static_cast<size_t>(k)] : std::string();
        }
    }
    return {};
}

bool setSettingValue(const SettingInfo& info, EngineSettings& s, const std::string& value, std::string* why) {
    auto fail = [&](std::string message) {
        if (why) *why = std::move(message);
        return false;
    };
    switch (info.kind) {
    case SettingInfo::Kind::Toggle: {
        const std::string v = lower(value);
        if (v == "true" || v == "on" || v == "1") *info.toggle(s) = true;
        else if (v == "false" || v == "off" || v == "0") *info.toggle(s) = false;
        else return fail(info.key + " is on or off (true or false), not '" + value + "'");
        return true;
    }
    case SettingInfo::Kind::Slider: {
        float v = 0.0f;
        if (!parseNumber(value, v)) return fail(info.key + " takes a number, not '" + value + "'");
        v = std::clamp(v, info.min, info.max);
        if (info.number) *info.number(s) = v;
        else *info.whole(s) = static_cast<int>(std::lround(v));
        return true;
    }
    case SettingInfo::Kind::Choice: {
        if (info.dynamic) return info.setText(s, value) || fail(info.key + " can't be '" + value + "'");
        for (size_t k = 0; k < info.values.size(); ++k)
            if (info.values[k] == value || lower(info.values[k]) == lower(value)) {
                if (info.key == "graphics.quality" && info.values[k] == "custom") return true; // Custom is what hand changes give, not a preset
                info.setIndex(s, static_cast<int>(k));
                return true;
            }
        std::string list;
        for (const std::string& v : info.values) list += (list.empty() ? "" : ", ") + v;
        return fail(info.key + " is one of " + list + ", not '" + value + "'");
    }
    }
    return false;
}

namespace {
// The device profile presets keep to on a phone or tablet build (the android target's, as Phone-like reads it);
// nullptr on desktop builds.
const EngineSettings* phoneBuildProfile() {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    static const EngineSettings profile = settingsForTarget(*findHardwareTarget("android"));
    return &profile;
#else
    return nullptr;
#endif
}
// A picture-size limit: 0 is none, so the smaller limit of two is the smaller positive one.
constexpr float kLowRenderScale = 0.75f; // the Low preset's share of the picture a side

float tighterLimit(float a, float b) { return a <= 0.0f ? b : b <= 0.0f ? a : std::min(a, b); }
} // namespace

int qualityPresetNamed(const char* name) {
    static const char* const kNames[kQualityPresetCount] = { "low", "medium", "high", "ultra", "phone" };
    if (!name) return -1;
    for (int k = 0; k < kQualityPresetCount; ++k)
        if (std::string(name) == kNames[k]) return k;
    return -1;
}


void keepNoCostlierThan(EngineSettings& s, const EngineSettings& device) {
    auto& g = s.graphics;
    const auto& p = device.graphics;
    // Switches that cost when on: off when either has it off.
    for (auto [mine, theirs] : { std::pair{ &g.shadows, p.shadows }, std::pair{ &g.contactShadows, p.contactShadows },
                                 std::pair{ &g.instantBounce, p.instantBounce }, std::pair{ &g.globalIllumination, p.globalIllumination },
                                 std::pair{ &g.volumetricFog, p.volumetricFog }, std::pair{ &g.smaa, p.smaa }, std::pair{ &g.taa, p.taa },
                                 std::pair{ &g.bloom, p.bloom }, std::pair{ &g.depthOfField, p.depthOfField }, std::pair{ &g.motionBlur, p.motionBlur },
                                 std::pair{ &g.surfaceDecals, p.surfaceDecals }, std::pair{ &g.lampHighlights, p.lampHighlights },
                                 std::pair{ &g.probeVisibility, p.probeVisibility } })
        *mine = *mine && theirs;
    // Savers: on when either has them on.
    g.liteShading = g.liteShading || p.liteShading;
    g.leanShading = g.leanShading || p.leanShading;
    // Levels: the lower one.
    g.msaa = std::min(g.msaa, p.msaa);
    g.shadowResolution = std::min(g.shadowResolution, p.shadowResolution);
    g.anisotropy = std::min(g.anisotropy, p.anisotropy);
    g.hairShadowDetail = std::min(g.hairShadowDetail, p.hairShadowDetail);
    g.lodBias = std::min(g.lodBias, p.lodBias);
    g.textureDetail = std::min(g.textureDetail, p.textureDetail);
    for (auto [mine, theirs] : { std::pair{ &g.groundMist, p.groundMist }, std::pair{ &g.weatherSurfaces, p.weatherSurfaces },
                                 std::pair{ &g.cloudVolume, p.cloudVolume }, std::pair{ &g.cloudDetail, p.cloudDetail },
                                 std::pair{ &g.cloudShadows, p.cloudShadows } })
        *mine = std::min(*mine, theirs);
    if (g.shadowRays != "off" && p.shadowRays == "off") g.shadowRays = "off";
    if (g.reflections != "off" && p.reflections == "off") g.reflections = "off";
    if (p.upscaler != "auto") g.upscaler = p.upscaler; // the device's own (a phone: plain bilinear)
    s.performance.renderScale = std::min(s.performance.renderScale, device.performance.renderScale);
    s.performance.pixelBudgetMpx = tighterLimit(s.performance.pixelBudgetMpx, device.performance.pixelBudgetMpx);
    if (device.performance.maxLivePieces > 0.0f)
        s.performance.maxLivePieces = s.performance.maxLivePieces > 0.0f ? std::min(s.performance.maxLivePieces, device.performance.maxLivePieces)
                                                                         : device.performance.maxLivePieces;
}

void applyQualityPreset(EngineSettings& s, QualityPreset preset) { applyQualityPreset(s, preset, phoneBuildProfile()); }

void applyQualityPreset(EngineSettings& s, QualityPreset preset, const EngineSettings* device) {
    auto& g = s.graphics;
    const EngineSettings::Graphics d; // High: the engine's defaults
    g.shadows = true;
    g.shadowResolution = d.shadowResolution;
    g.msaa = d.msaa;
    g.smaa = true;
    g.taa = false;
    g.contactShadows = d.contactShadows;
    g.shadowCacheFrames = d.shadowCacheFrames;
    g.shadowLodBias = d.shadowLodBias;
    g.hairShadowDetail = d.hairShadowDetail;
    g.shadowRays = "off";
    g.globalIllumination = false;
    g.reflections = "off";
    g.volumetricFog = false;
    g.bloom = true;
    g.probeVisibility = d.probeVisibility;
    g.autoLod = true;
    g.lodBias = d.lodBias;
    g.impostors = true;
    g.textureDetail = d.textureDetail;
    g.cloudVolume = d.cloudVolume;
    g.cloudDetail = d.cloudDetail;
    g.instantBounce = d.instantBounce; // the settings the Phone-like preset moves (G494): every preset starts from the defaults
    g.liteShading = d.liteShading;
    g.leanShading = d.leanShading;
    g.groundMist = d.groundMist;
    g.lampHighlights = d.lampHighlights;
    g.surfaceDecals = d.surfaceDecals;
    g.weatherSurfaces = d.weatherSurfaces;
    g.cloudShadows = d.cloudShadows;
    const float budgetBefore = s.performance.pixelBudgetMpx; // Low keeps the device's picture cap (G849: Low drew 1080x2400 on a phone whose default is 720p)
    // Every preset keeps the device's picture-size limit (a phone: High from the menu cleared it, and a later Low kept the 0).
    s.performance.pixelBudgetMpx = device ? device->performance.pixelBudgetMpx : 0.0f;
    s.performance.maxLivePieces = 0.0f;
    s.performance.renderScale = 1.0f;
    switch (preset) {
    case QualityPreset::Low:
        g.shadowResolution = 1024;
        g.msaa = 1;
        g.contactShadows = false;
        g.hairShadowDetail = 2;
        g.bloom = false;
        g.probeVisibility = false;
        g.lodBias = 1.0f;
        g.textureDetail = 0.5f;
        g.cloudVolume = 0.0f; // flat clouds
        g.cloudDetail = 0.5f;
        s.performance.renderScale = kLowRenderScale;
        // G849 r5 (phone 89c8dd72c: default and Low both drew 647 x 1438): the renderer takes the smaller of the scale and
        // the picture limit, so under a device's limit the 0.75 counted for nothing. Low's limit is the device's own at
        // 0.75 a side (0.5625 of its pixels): the same share Low takes where no limit rules. From the device's limit,
        // never from the one before, so pressing Low twice gives the same settings (matchingQualityPreset).
        s.performance.pixelBudgetMpx = tighterLimit(budgetBefore, s.performance.pixelBudgetMpx);
        if (device && device->performance.pixelBudgetMpx > 0.0f)
            s.performance.pixelBudgetMpx = tighterLimit(s.performance.pixelBudgetMpx, device->performance.pixelBudgetMpx * kLowRenderScale * kLowRenderScale);
        break;
    case QualityPreset::Medium:
        g.shadowResolution = 1024;
        g.msaa = 2;
        g.lodBias = 1.5f;
        g.textureDetail = 0.75f;
        g.cloudVolume = 0.5f;
        g.cloudDetail = 0.75f;
        break;
    case QualityPreset::High:
        break;
    case QualityPreset::PhoneLike: {
        // The phone profile's costly settings, read from it so the two never drift apart; the window, the frame cap and the taste settings stay.
        const EngineSettings p = settingsForTarget(*findHardwareTarget("android"));
        const auto& pg = p.graphics;
        g.shadows = pg.shadows;
        g.shadowResolution = pg.shadowResolution;
        g.msaa = pg.msaa;
        g.smaa = pg.smaa;
        g.taa = pg.taa;
        g.contactShadows = pg.contactShadows;
        g.instantBounce = pg.instantBounce;
        g.globalIllumination = pg.globalIllumination;
        g.volumetricFog = pg.volumetricFog;
        g.bloom = pg.bloom;
        g.liteShading = pg.liteShading;
        g.leanShading = pg.leanShading;
        g.groundMist = pg.groundMist;
        g.lampHighlights = pg.lampHighlights;
        g.surfaceDecals = pg.surfaceDecals;
        g.weatherSurfaces = pg.weatherSurfaces;
        g.cloudVolume = pg.cloudVolume;
        g.cloudShadows = pg.cloudShadows;
        s.performance.pixelBudgetMpx = p.performance.pixelBudgetMpx;
        s.performance.maxLivePieces = p.performance.maxLivePieces;
        break;
    }
    case QualityPreset::Ultra:
        g.globalIllumination = true;
        g.reflections = "khy";
        g.volumetricFog = true;
        g.shadowRays = "khy";
        g.lodBias = 3.0f;
        break;
    }
    if (device && preset == QualityPreset::Low) keepNoCostlierThan(s, *device); // never costlier than the device's own profile
}

int matchingQualityPreset(const EngineSettings& s) {
    for (int k = 0; k < kQualityPresetCount; ++k) {
        EngineSettings p = s;
        applyQualityPreset(p, static_cast<QualityPreset>(k));
        if (p == s) return k;
    }
    return -1;
}

const std::vector<int>& frameCapChoices() {
    static const std::vector<int> caps{ 0, 30, 60, 75, 90, 120, 144, 165, 240 };
    return caps;
}

int nearestFrameCap(float fps) {
    const std::vector<int>& caps = frameCapChoices();
    int best = 0;
    for (size_t i = 0; i < caps.size(); ++i)
        if (std::abs(static_cast<float>(caps[i]) - fps) < std::abs(static_cast<float>(caps[static_cast<size_t>(best)]) - fps)) best = static_cast<int>(i);
    return best;
}

bool parseResolution(std::string_view text, int& width, int& height) {
    const std::string t = lower(text);
    if (t == "auto" || t.empty()) {
        width = height = 0;
        return true;
    }
    const size_t x = t.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= t.size()) return false;
    for (size_t i = 0; i < t.size(); ++i)
        if (i != x && !std::isdigit(static_cast<unsigned char>(t[i]))) return false;
    const int w = khy::toInt(t.substr(0, x).c_str());
    const int h = khy::toInt(t.substr(x + 1).c_str());
    if (w < 320 || h < 200 || w > 16384 || h > 16384) return false;
    width = w;
    height = h;
    return true;
}

std::string resolutionText(int width, int height) {
    if (width <= 0 || height <= 0) return "auto";
    return std::to_string(width) + "x" + std::to_string(height);
}

InputMap::PlayerFeel playerFeelFrom(const EngineSettings& s) {
    InputMap::PlayerFeel f;
    f.stickDeadzone = s.controls.stickDeadzone;
    f.triggerPoint = s.controls.triggerPoint;
    f.mouseLook = s.controls.mouseSensitivity;
    f.padLook = s.controls.controllerLookSpeed;
    f.invertX = s.controls.invertX;
    f.invertY = s.controls.invertY;
    f.gyroAim = s.controls.gyroAim == "always" ? InputMap::GyroAim::Always
                : s.controls.gyroAim == "aim"  ? InputMap::GyroAim::WhileAiming
                                               : InputMap::GyroAim::Off;
    f.gyroSpeed = s.controls.gyroSpeed;
    if (s.controls.crouchMode == "hold") f.holdToggles.push_back("crouch");
    return f;
}

} // namespace khy
