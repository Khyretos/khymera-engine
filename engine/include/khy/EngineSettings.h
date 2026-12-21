#pragma once
// Credit: see khy/Smaa.h.

#include <cstdint>
#include <map>
#include <string>

namespace khy {

// Player-facing settings, as plain data: what a Settings menu edits and
// what gets saved to disk. Deliberately knows nothing about Vulkan, SDL
// or modules — khy::SettingsModule is what applies these to a running
// Application. Keeping the data separate means the JSON round-trip is
// unit-testable (tests/test_engine_settings.cpp) and a game can add its
// own fields in `custom` without touching the engine.
struct EngineSettings {
    // The window and the picture: size, fullscreen, quality and the costly effects.
    struct Graphics {
        bool fullscreen = false;
        // Full screen that owns the monitor (its own resolution and refresh rate) instead of a borderless window
        // over the desktop. Only read while fullscreen is on.
        bool exclusiveFullscreen = false;
        // The window's size in windowed mode, or the monitor's mode in exclusive full screen; 0 = as the game
        // opened it (windowed) or the desktop's own (full screen). Borderless full screen is always the desktop's.
        int windowWidth = 0;
        int windowHeight = 0;
        std::string display; // the monitor's name (Window::displays); "" = wherever the desktop opens it (ENG-F46)
        bool vsync = true;
        float frameRateLimit = 0.0f;   // 0 = unlimited
        float fieldOfView = 60.0f;     // vertical, degrees
        bool shadows = true;
        // Texels across each shadow cascade's tile: 1024 or 2048 (4 tiles per view).
        int shadowResolution = 2048;
        // Multisample anti-aliasing for the 3D view: 1 (off), 2, 4 or 8.
        // Read at startup (takes effect on restart); software rasterisers
        // (the min-spec reference) always run at 1.
        int msaa = 4;
        // Anisotropic filtering of the surface textures (1 = off, 2, 4, 8, 16): sharper ground and walls seen at a slant. A phone starts at 2 (G461); restart.
        int anisotropy = 8;
        // Screen-space global illumination (Application::setScreenGi): light
        // bounced between nearby surfaces and soft shadow in corners.
        bool globalIllumination = false;
        // Reflections on smooth surfaces (khy/Reflections.h): "off", "screen",
        // "khy" (screen, then rays through stand-ins) or "classic" (full rays).
        std::string reflections = "off";
        // Volumetric fog (Application::setVolumetricFog): the height fog lit
        // for real, with light shafts in the sun's shadow and halos round lamps.
        bool volumetricFog = false;
        // Morphological anti-aliasing over MSAA (Renderer::setSmaa): edges in
        // shading and alpha tests that MSAA can't smooth. One frame, no ghosting.
        // On by default (Kees, 2026-10-18); TAA comes as an option beside it.
        bool smaa = true;
        // Fast approximate anti-aliasing (Application::setFxaa, PF10): one cheap pass, softer than SMAA, for weak
        // machines. Off by default; SMAA wins when both are on.
        bool fxaa = false;
        // Morphological edge smoothing (Application::setCmaa, PF10): follows each edge run and blends by the area a
        // line through it covers; sharper than FXAA, cheaper than SMAA. Off by default; SMAA wins when both are on.
        bool cmaa = false;
        // Hashed alpha testing for cut-out leaves (PF10): a noise threshold in place of the plain test when MSAA is off;
        // only looks right with TAA or FSR 2. Needs a restart. Off by default.
        bool hashedAlpha = false;
        // Lite shading (phones): the surface shaders are built without the cloud-shadow and contact/ray-shadow lookups
        // while those features are off, which saves GPU time on a tile GPU even though the lookups would answer "lit".
        // Baked into the pipelines, so it needs a restart. On in the Android and iOS profiles (liteShadingBits).
        bool liteShading = false;
        // Decals (scorch marks, damage) and weather on surfaces (wet, snow, puddles) drawn by the surface shaders. With lite shading
        // on and both off (this and weatherSurfaces 0) the shaders are built without them: a big saving on a phone's tile GPU.
        // Needs a restart. On by default; off in the Android and iOS profiles.
        bool surfaceDecals = true;
        // Point lights (a game's lamps) light with their glow on the surface but without the glossy highlight (a diffuse term only): with
        // lite shading on and this off the shaders are built without the GGX highlight for point lights (BUILD n115: 4 ms of 65 at night on
        // KD's phone, the picture the same). Needs a restart. On by default; off in the Android and iOS profiles.
        bool lampHighlights = true;
        // G420 forward+ lamps: a script's lamps without shadows go to the clustered lights (each pixel walks only the lamps that can
        // reach its cell of the view) instead of the 16 key slots every lit pixel walks. Meant for many street lamps at night on phones.
        // The lamps then light no ground mist halos (the mist walks the key lights only). On by default since the phone A/B (G420, 20 Dec:
        // 4.6% less GPU time, 0.2% picture diff); off turns it off. Vulkan only (the GL tier has no clusters). Needs a restart (lamps already placed keep their slot).
        bool clusteredLamps = true;
        // Lean surfaces (G462): the model shader is built without the normal map, the specular anti-aliasing and the metal and roughness
        // texture reads (the material's own numbers stand in): BUILD measured 3% of the GPU time in Kreative Destruction, 4% in Chaos Buddies and
        // 7% in the biomes on the phone, the picture the same at phone size. Stone and cloth lose their fine relief up close. Needs a restart.
        // Off by default; on in the Android, iOS and integrated GPU profiles.
        bool leanShading = false;
        // Temporal anti-aliasing (Application::setTaa), an option over the clean
        // image: smoother still when standing still, a little softer in motion.
        bool taa = false;
        // Bloom (Renderer::setBloom): bright light bleeding into what is around it.
        bool bloom = true;
        // Depth of field (Renderer::setDepthOfField): a lens's blur in front of and behind the focus.
        bool depthOfField = false;
        // Motion blur (Renderer::setMotionBlur): the camera's movement smears the image.
        bool motionBlur = false;
        // Occlusion culling (Renderer::setOcclusionCulling): models hidden behind others aren't drawn.
        bool occlusionCulling = false;
        // Automatic levels of detail for models (khy::ModelModule, docs/LOD.md): simpler meshes for small, far objects.
        // lodBias > 1 keeps detail to greater distances, < 1 drops it sooner. lodFade: seconds an object takes to
        // cross-fade from one level to the next (0..1). 0, the default, switches at once: levels change at about a pixel of
        // error, so the switch doesn't show, and the cross-fade's screen-door dither (docs/LOD.md) stays an option (TD-19).
        bool autoLod = true;
        float lodBias = 2.0f; // task 194: full detail out to twice the distance by default (was 1.0)
        // Task 194b: in a scene with more model copies than this, the detail distance shrinks with the square root of
        // the count (copies at full detail grow with the distance squared), down to 1.0 at most: a town of 51k
        // copies keeps its frame rate, a dungeon keeps lodBias. 0 = off (always lodBias). khy::busySceneLodBias.
        int lodBusyCopies = 10000;
        float lodFade = 0.0f;
        // Texture streaming (khy/TextureStreaming.h, docs/ASSETS.md): models' textures load only the mips the
        // screen needs. textureDetail scales the resolution asked for (0.25..1; 0.5 = half as sharp, a quarter
        // of the memory). textureMemoryMb: what streamed textures may hold (0 = what the GPU's budget allows).
        bool textureStreaming = true;
        float textureDetail = 1.0f;
        int textureMemoryMb = 0;
        // Virtual texturing (ENG-F09, khy/VirtualTexture.h), where a game uses it (terrain.look{virtual = true}):
        // off draws the old way; virtualTextureMb is the page cache (smaller: blurrier sooner, less video memory).
        bool virtualTexturing = true;
        int virtualTextureMb = 64;
        // Impostors (docs/LOD.md): far rigid models with a baked card (khy_impostor) draw as that card.
        bool impostors = true;
        // Ray-traced sun shadows (khy/ShadowRays.h): "off", "khy" (only past
        // the shadow map's reach) or "classic" (every pixel).
        std::string shadowRays = "off";
        // Contact shadows (khy/ContactShadows.h): short sun shadows where things touch.
        bool contactShadows = true;
        // Contact shadows marched for half the pixels a frame (PF10, ContactShadowSettings::halfRate): a little faster.
        bool contactHalfRate = true;
        // Cached far shadow cascade (PF8): the farthest sun-shadow cascade is drawn again every this many frames (and
        // whenever the sun turns or the camera moves far), the nearer ones every frame. 1 = every frame (off); 2..8.
        // Far shadows of moving things lag by up to that many frames. 4 by default: on the PC it took biomes' sun
        // shadows from 7.40 to 4.23 ms, the picture within 0.06% of every frame.
        int shadowCacheFrames = 4;
        // PF6: the far sun cascades (the two farthest) draw their casters this many detail levels coarser than the camera's:
        // 0 = the camera's levels, 1, 2 (default). On the PC (biomes with art) the sun shadows went 3.29 -> 2.23 -> 1.75 ms.
        int shadowLodBias = 2;
        // Hair shadow detail (PF6, HairRenderer::shadowLod): 0 Full (every strand and point of every hair in every
        // cascade), 1 Balanced (strands thinner than a shadow texel or overlapping deeper than 4 layers thinned out,
        // segments shorter than a texel joined), 2 Fast (half that density, segments two texels long; the default: PC n106
        // cloth_hair 4.68 / 3.24 / 1.43 ms, no difference seen in the close-up compare).
        int hairShadowDetail = 2;
        // Light probes (ENG-F01): probe visibility keeps their light from leaking through walls (a
        // little GPU time where a game uses probes); glowLight: how much glowing materials light
        // the rooms around them, 0 (off) .. 1 (as the game made them).
        bool probeVisibility = true;
        float glowLight = 1.0f;
        // Instant bounce (khy/ProbeTransfer.h): where a game asks for it, live probes relight in
        // full every frame (about a millisecond of CPU) instead of a slice a frame; off, they fall
        // back to the slices (light follows a change in a second or two).
        bool instantBounce = true;
        // How a scene drawn below render scale 1 reaches the screen (ENG-F14):
        // "auto" (FSR 3.1 where it runs, else FSR 2, else FSR 1), "fsr3", "fsr2", "fsr1" or "bilinear";
        // sharpness 0 (most) to 2 (none).
        std::string upscaler = "auto";
        float upscaleSharpness = 0.2f;
        // FSR 3 frame generation (ENG-F14): a picture between every two frames while FSR 3.1 upscales.
        bool frameGeneration = false;
        float brightness = 1.0f;       // multiplies ambient light
        // Weather (ENG-F81), each 0 (off) .. 1 (all): rain and snow on screen, wet and snowy ground, clouds.
        float weatherParticles = 1.0f;
        float weatherSurfaces = 1.0f;
        float weatherClouds = 1.0f;
        float groundMist = 1.0f; // 0..1: how thick ground mist is drawn (khy/GroundMist.h); 0 = none
        // Task 203: 0..1, the shimmer of hot air over flames (khy::ParticleEffects::FlameLook::haze); 0 = none.
        float heatHaze = 1.0f;
        // Water's edge (ENG-F87), each 0 (off) .. 1 (all): foam along shores and in river bends,
        // and wet banks and shallows by rivers and lakes (khy::Lighting::water).
        float waterFoam = 1.0f;
        float waterShore = 1.0f;
        float waterFlow = 1.0f; // how fast rivers run, times the game's (0 = still .. 2 = twice)
        float waterSpray = 1.0f; // 0..1: how much of a splash's flying spray is drawn (khy::FluidSprayRenderer, task 140); 0 = none
        // A living sky, each 0 (off) .. 1 (all): twinkling and shooting stars (0 for players bothered
        // by flicker), clouds that change shape and catch the light, and their shadows on the ground.
        float skyTwinkle = 1.0f;
        float cloudDetail = 1.0f;
        float cloudShadows = 1.0f;
        float cloudVolume = 1.0f; // 3D clouds (where a game uses them): fewer steps, 0 = flat
        // Variable-rate shading (ENG-F06, khy/ShadingRate.h): fewer fragment shader runs where they
        // can't be seen. "game" (what the game asks for, often off), "off", "foveated" (full rate where
        // you look, coarser to the edges), "adaptive" (coarser where the picture is flat) or "both".
        // Strength 0..2 scales how much is saved (1 = as the game set it; 0 = off).
        std::string shadingRate = "game";
        float shadingRateStrength = 1.0f;
        float cloudGlow = 1.0f;   // the warm sunset light under the clouds, 0 = none
        // Which GPU API the game starts with, after a restart (docs/plans/rhi.md R4, khy/GlFrame.h):
        // "auto" (Vulkan where it starts, else OpenGL, else OpenGL ES), "vulkan", "gl" or "gles".
        std::string renderer = "auto";
        float uiScale = 1.0f;          // see UiModule::setUiScale()
        // The Settings menu's layout: "auto" (full screen on big landscape screens, the side panel on
        // phones and narrow windows), "side" (always the panel) or "full" (always full screen).
        std::string menuLayout = "auto";
        bool showDebugOverlay = false; // the ImGui developer panels (F1 in the showcase)
        // The frame rate, big, top left (khy/FpsCounter.h): 0 off, 1 frames a second, 2 also the
        // frame time and the slowest frame of the last two seconds. KHY_FPS overrides it.
        int fpsCounter = 0;
    } graphics;

    // The audio settings: the volumes.
    struct Audio {
        // Percent. AudioModule applies them (AudioModule::applyVolumes).
        int master = 80;
        int music = 60;
        int effects = 80;
        int voice = 100; // speech and voice chat (SoundCategory::Voice)
        int ui = 80;     // menu clicks and alerts (SoundCategory::Ui, Alert)
        bool muteWhenUnfocused = true;
    } audio;

    // The control settings: mouse speed, inverted Y and so on.
    struct Controls {
        float mouseSensitivity = 1.0f;
        bool invertY = false;
        float vibration = 1.0f; // controller haptics strength (ENG-F48): 0 = off, up to 1.5
        // The player's feel on top of every game's bindings (InputMap::setPlayerFeel): how fast a stick turns
        // the view (the "look.rate" action), left and right turned around, the stick's dead zone (0 = the
        // game's own; worn sticks drift) and how far a trigger goes down before it counts (0 = the game's own).
        float controllerLookSpeed = 1.0f;
        bool invertX = false;
        float stickDeadzone = 0.0f;
        float triggerPoint = 0.0f;
        // Gyro aim (G544): a controller's gyro turns the view as the controller turns, as a stick would ("look.rate"),
        // "off" (the default), "aim" (only while the aim action is held) or "always". gyroSpeed: how far the view
        // turns for a turn of the controller (1 = 120 degrees a second of controller is a full stick push).
        std::string gyroAim = "off";
        float gyroSpeed = 1.0f;
        // Crouch (229a, Kees 2026-11-24): "toggle" (the default: one press crouches, the next stands) or
        // "hold" (crouched while the button is held). InputMap::PlayerFeel::holdToggles.
        std::string crouchMode = "toggle";
        // The card at the bottom right that names a controller when it is plugged in or taken out
        // (khy::ControllerNotice, GameShellModule): on by default, off hides it.
        bool controllerNotice = true;
        // action name -> SDL key name (SDL_GetKeyName / SDL_GetKeyFromName)
        std::map<std::string, std::string> keyBindings = {
            {"move_forward", "W"}, {"move_back", "S"}, {"move_left", "A"}, {"move_right", "D"},
            {"jump", "Space"}, {"interact", "E"}, {"inventory", "I"}, {"pause", "Escape"},
        };
    } controls;

    // The gameplay settings: difficulty and so on.
    struct Gameplay {
        std::string difficulty = "normal"; // "easy" | "normal" | "hard"
        // Application::setMaxFixedStepsPerFrame(), saved as "catchUpSteps". 0: the game's own (game.json "physics":
        // {"catchUpSteps"}, else the engine's 4; G694). The old key "maxPhysicsStepsPerFrame" was always saved as 2, the
        // old default, so a 2 there is read as "not chosen".
        int maxPhysicsStepsPerFrame = 0;
        bool showDamageNumbers = true;
        // Several players on one computer (games/template/animation/LocalPlayers.h): "split" one window shared,
        // "windows" each player after the first in an OS window of their own (G640; on the next screen when there is
        // one). KHY_OPTION_LOCAL_WINDOWS=1 is "windows" for one run.
        std::string localPlayers = "split";
    } gameplay;

    // The resource governor's inputs (khy/ResourceGovernor.h): by default
    // the engine takes what it needs and leaves the rest of the machine
    // alone; "use everything" lifts that.
    struct Performance {
        bool useEverything = false;
        int workerThreads = 0;            // 0 = governor decides; takes effect on restart
        // Row 182: a physics step the main thread only waits for (FEMFX) also takes the core the governor leaves free
        // (ResourceBudget::stepThreads). Only with workerThreads 0; takes effect on restart.
        bool stepBorrowsCore = true;
        float renderScale = 1.0f;         // 0.4..1: fewer pixels for the 3D view
        float pixelBudgetMpx = 0.0f;      // 0 = none; else the 3D view has at most this many megapixels (0.93 = 1280x720) whatever the panel
        bool dynamicResolution = false;   // keep the frame rate: fewer pixels while the GPU runs long, up to renderScale again after (khy/DynamicResolution.h); takes effect on restart
        float backgroundFrameRate = 15.0f; // cap while unfocused (0 = no cap)
        // G450: the most loose single pieces (broken bits) all breakables may have at once. 0 = the engine default (RigidBreakables
        // maxDebris, 600). Over it a bit at rest goes (dust): out of view and small first, never one 1 m long (G1029, debrisKeepSize);
        // money and house % count chunks, so play is the same. A phone starts at 250.
        float maxLivePieces = 0.0f;
    } performance;

    // Language and captions (docs/LOCALIZATION.md, docs/ACCESSIBILITY.md).
    struct Text {
        std::string language = "auto"; // "auto" = the system's language, else a code from khy::Localization ("nl", "pt-BR")
        bool subtitles = true;         // captions for speech and sounds (khy::Subtitles)
        float subtitleSize = 1.0f;     // 0.75..2.5, times the UI scale
        float subtitleBackground = 0.6f; // 0..1: how dark the box behind the words is
    } text;

    // The aim mark in the middle of the screen, for games that show one
    // (UiModule::setCrosshair, Lua ui.crosshair). Kees 2026-11-24: its
    // width in pixels and whether it is a cross or a dot are the player's.
    struct Crosshair {
        std::string style = "cross"; // "cross" | "dot" | "off"
        float size = 14.0f;          // pixels across (a cross's arms end to end, a dot's width), 2..64
        float thickness = 2.0f;      // pixels: how thick a cross's lines are, 1..8
    } crosshair;

    // What lets more people play (docs/ACCESSIBILITY.md). Each is a switch the
    // game and the engine read; none changes the rules of a game.
    struct Accessibility {
        std::string colorBlind = "off"; // "off" | "protanopia" | "deuteranopia" | "tritanopia": colours shifted so they tell apart
        float colorBlindStrength = 1.0f; // 0..1
        bool highContrast = false;       // UI: white on black, thicker outlines
        bool reduceMotion = false;       // no screen shake, no motion blur, no camera sway
        bool screenReader = false;       // menus and notices are spoken (khy::Accessibility)
    } accessibility;

    // What may leave the machine (docs/CRASH_REPORTS.md). Nothing does unless the player says so.
    struct Privacy {
        bool sendCrashReports = false; // crash reports are always written to disk; this lets a game's uploader send them
    } privacy;

    // Game-specific extras, saved and loaded untouched.
    std::map<std::string, std::string> custom;
    // Which device profile these settings started from, and its revision (khy/HardwareTarget.h). A saved file from an older revision has its
    // values that still equal that revision's old defaults moved to the new ones; what the player chose by hand stays.  Not part of operator== (it says where the values came from, not what they are).
    std::string profile;
    int profileRevision = 1;

    // Clamps every numeric field into its valid range and fixes unknown
    // enum-like strings. Called after loading, and by menus after edits,
    // so a hand-edited or old settings file can never put the engine in
    // a broken state (e.g. a 0 FOV or a 50x UI scale).
    void sanitize();

    bool operator==(const EngineSettings& other) const;
    bool operator!=(const EngineSettings& other) const { return !(*this == other); }
};

// JSON <-> settings. Loading is forgiving on purpose: missing keys keep
// their defaults and unknown keys are ignored, so settings files from an
// older or newer build still load. Only unparseable JSON is an error.
// `defaults` is what a missing key falls back to: plain EngineSettings{}
// or the hardware target's preset (khy/HardwareTarget.h), so a Steam Deck
// starts on Steam Deck settings and the player's saved choices still win.
std::string settingsToJson(const EngineSettings& settings);
EngineSettings settingsFromJson(const std::string& json, const EngineSettings& defaults = EngineSettings{}); // throws std::runtime_error on invalid JSON

// File helpers. loadSettingsFile returns defaults (and never throws) if
// the file is missing or unreadable — a first run has no file yet.
EngineSettings loadSettingsFile(const std::string& path, std::string* errorOut = nullptr,
                                const EngineSettings& defaults = EngineSettings{});
[[nodiscard]] bool saveSettingsFile(const EngineSettings& settings, const std::string& path); // false when it can't write (a .yml path stays YAML)
// G858: true when this run must not write the player's settings file: an automated run (KHY_QUIT_AT_FRAME, KHY_SHOTS or
// KHY_SETTINGS_READONLY=1 set), unless KHY_SETTINGS_SAVE=1. A proof run on a software GPU (llvmpipe) saved its lowered
// settings (shadows off, render scale 0.75) next to the build when a script called settings.set, and later proof runs from
// that folder loaded them and lost their shadows. `why` names the switch.
bool settingsSaveBlocked(std::string* why = nullptr);

// The lighting parts the surface shaders are built without under graphics.liteShading: 2 = cloud shadows (while graphics.cloudShadows
// is 0), 8 = decals and weather, 256 = ground mist (while groundMist is 0), 512 = the volumetric fog grid (while volumetricFog is off) on surfaces (while surfaceDecals is off and weatherSurfaces 0), 4 = contact and ray shadow lookups (while contact shadows and ray shadows are both off). 1024 = the point lights' glossy highlight (while lampHighlights is off). 2048 = lean surfaces and 4096 = the lean sky (while leanShading is on; with or without liteShading; the lean sky only while cloudVolume is 0, G495). The rest are 0 when liteShading is off.
uint32_t liteShadingBits(const EngineSettings::Graphics& g);

} // namespace khy
