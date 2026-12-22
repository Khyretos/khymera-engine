#pragma once
// Credit: see khy/LightProbes.h.

#include "khy/StepPlan.h"
#include "khy/DynamicResolution.h"
#include "khy/RawEvent.h"
#include "khy/Window.h"
#include "khy/InputEvent.h"
#include "khy/Renderer.h"
#include "khy/Module.h"
#include "khy/EngineError.h"
#include "khy/Sky.h"
#include "khy/ToneMap.h"
#include "khy/BenchmarkReport.h"
#include "khy/Viewports.h"
#include "khy/ResourceGovernor.h"
#include "khy/HardwareTarget.h"
#include "khy/DeviceProfile.h"
#include "khy/UiProfile.h"
#include "khy/Reflections.h"
#include "khy/ColorLut.h"
#include "khy/Decals.h"
#include "khy/rhi/Device.h"
#include "khy/VirtualTextureSettings.h"
#include "khy/GroundMist.h"
#include "khy/VolumetricFog.h"
#include "khy/Taa.h"
#include "khy/ShadowRays.h"
#include "khy/ContactShadows.h"

// The application: it owns the window, renderer, modules and the main loop.
// A game makes an Application, adds its modules, and calls run().
#include "khy/LightProbes.h"
#include "khy/LightPortals.h"
#include "khy/ClusteredLights.h"
#include "khy/SpotLight.h"
#include "khy/RayMaterial.h"
#include "khy/ScreenGi.h"
#include "khy/ShadowMap.h"
#include "khy/HairCards.h"
#include "khy/Texture.h"
#include "khy/LoadProgress.h"
#include "khy/LoadingTips.h"

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <array>
#include <bit>
#include <chrono>

#include "khy/BackendPtr.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace khy {
struct MachineCaps; // khy/SettingsCatalog.h

class InputDevices;

class LogoIntro;

class BenchRecorder;
struct BenchOptions;
class SkyRenderer;
class VulkanRenderer;
class VulkanShadowMap;
class LightingBuffer;
class VulkanDevice;
class DebugUi;
class RayScene;
class TextureStreamer;
class Buffer;
namespace rhi { class VulkanGpuDevice; class VulkanCommandList; }
class GlFrame;
class ScreenGiPass;
class ReflectionPass;
class PathTracePass;
class BehindPass;
class ClusterLightPass;
class DecalTextures;
class ShadowRayPass;
class ContactShadowPass;
class LightProbeTextures;
class CloudNoiseTextures;
class CloudPass;
class VolumetricFogPass;
class RefractionRays;
struct ReflectionRays;
struct SkyEnvironment;
class DynamicMeshRenderer;
struct Mood;
// Who asks for a mood: the game or a tool (khy/Mood.h); a tool's pick wins over KHY_MOOD (khy::moodToLoad).
enum class MoodAsker : unsigned char;

// A basic orbit-style camera. Not a module itself — nearly every module
// wants to read the camera, so it lives on Application directly rather
// than behind another lookup.
struct Camera {
    glm::vec3 position{2.0f, 2.0f, 2.5f};
    glm::vec3 target{0.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float fovDegrees = 45.0f;
    float nearPlane = 0.1f;
    float farPlane = 100.0f;
};

// One light — either directional (uses `direction`, ignores `position`)
// or a point light (uses `position`; `direction` too when it is a spot,
// spotOuter > 0). Kept as one
// struct with a type flag rather than two separate types: the GPU-side
// UBO this feeds needs a fixed-layout array either way, and a shared
// CPU-side struct keeps LightingBuffer's upload code simple (see
// LightingBuffer.h/.cpp — Renderer owns one, updated once per frame
// from whatever's in Application::lighting() when render() runs).
struct Light {
    bool enabled = false;
    bool isDirectional = true;
    glm::vec3 direction{0.0f, -1.0f, 0.0f}; // the way the light goes: a directional light's, a spot's axis
    glm::vec3 position{0.0f};               // meaningful only if !isDirectional
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
    // Point lights and spots: cast shadows (ENG-G04, ShadowMap::pointFaceViewProj) out to shadowRange metres from
    // the light. Six extra shadow passes for a point light, only the faces its cone reaches for a spot (G837 step 2,
    // shadowFaces), so it is off unless a game turns it on.
    bool castsShadows = false;

    float shadowRange = 20.0f;
    // Point lights that cast shadows (task 133c): ray-traced shadows instead of the map where the
    // shadow rays trace (Application::setShadowRays not off, a GPU with ray query): sharp, exact
    // and from everything in the scene, a hand-held torch's above all. The first such light only
    // (Lighting::rayShadowLight); rays stop rayShadowNear metres short of it, so the lamp's own
    // body (a torch's head, a lantern's frame) doesn't shade its light.
    bool rayShadows = false;
    float rayShadowNear = 0.3f;
    // Whether this light draws point shadows.
    bool castsPointShadow() const { return enabled && !isDirectional && castsShadows; }

    // Point lights only: how far the light reaches in metres; 0 = everywhere (no falloff, as before ranges existed), otherwise it fades smoothly to nothing at range (falloffAt).
    float range = 0.0f;

    // Point lights only (task 133c round 2): the light also thins out with the square of the
    // distance, as real light does, 1 / (1 + d^2): full at the light, a half at 1 m, a tenth at 3 m,
    // under 3% at 6 m (times the range's fade). Off, a lamp lights everything in its range almost
    // evenly (the look every game had before): fine for a street lamp's pool, wrong for a torch in
    // the dark, which must light the wall beside you and leave the far end black.
    bool inverseSquare = false;

    // Point lights only (task 133i): a box the light stays inside, a room's. clipHalf > 0 (half its
    // size along its own x, y, z) turns it on; clipCentre is its middle, clipYaw (radians) turns it
    // about +y as glm::rotate does (its +z goes to (sin, cos)). A shop's or a flat's light without
    // shadows otherwise shines through the walls: an open shop lit the closed one next door at 60%
    // of its own brightness, and the flats over it. A light with point shadows is stopped by the walls
    // themselves; the box is for the many shadowless ones. Costs the many-light loop one test, only
    // for pixels the light already reaches.
    glm::vec3 clipCentre{ 0.0f };
    glm::vec3 clipHalf{ 0.0f };
    float clipYaw = 0.0f;
    // True when the light has a clip box (all three half-sizes above 0).
    bool clipped() const { return clipHalf.x > 0.0f && clipHalf.y > 0.0f && clipHalf.z > 0.0f; }
    // Is `at` inside the clip box (always, without one)? The shaders mirror it (pbr_common.glsl).
    bool insideClip(const glm::vec3& at) const {
        if (!clipped()) return true;
        const glm::vec3 d = at - clipCentre;
        const float c = std::cos(clipYaw), s = std::sin(clipYaw);
        const float lx = d.x * c - d.z * s, lz = d.x * s + d.z * c; // into the box's frame (the inverse turn)
        return std::fabs(lx) <= clipHalf.x && std::fabs(d.y) <= clipHalf.y && std::fabs(lz) <= clipHalf.z;
    }
    // How far from the light the box's farthest corner is: the light reaches no farther (what the
    // clustered lights list it by). Without a box, range.
    float clippedReach() const {
        const float r = range > 0.0f ? range : 1e30f;
        if (!clipped()) return range;
        const glm::vec3 d = position - clipCentre;
        const float c = std::cos(clipYaw), s = std::sin(clipYaw);
        const glm::vec3 local(std::fabs(d.x * c - d.z * s), std::fabs(d.y), std::fabs(d.x * s + d.z * c));
        return std::min(r, glm::length(local + clipHalf));
    }

    // The share of this light that reaches at: 1 for a directional light, else lampFalloff (the
    // range's fade, times the inverse square when that is on); the shaders mirror it (lightFalloff in
    // engine/shaders/lighting_ubo.glsl), the light probes too (LightProbes.cpp, ProbeTransfer.cpp).
    float falloffAt(const glm::vec3& at) const {
        if (isDirectional) return 1.0f;
        if (!insideClip(at)) return 0.0f;
        const float d = glm::length(at - position);
        const float share = lampFalloff(d, range, inverseSquare); // khy/LightProbes.h
        return isSpot() && d > 1e-6f ? share * spotShare(spotCone(), (at - position) / d) : share;
    }

    // Spot lights (G837, khy/SpotLight.h): a point light that shines only in a cone round `direction`
    // (straight down by default). spotOuter > 0 makes it a spot: full light within spotInner degrees of
    // the axis, fading to none at spotOuter (both from the axis, up to kSpotMaxDegrees). The range, the
    // inverse square and the clip box still apply on top. 0: a point light, as before.
    float spotInner = 0.0f;
    float spotOuter = 0.0f;
    // A point light with a cone.
    bool isSpot() const { return !isDirectional && spotOuter > 0.0f; }
    // The cone as the shaders take it (khy::spotCone; LightingUBO spotCones, a many light's cone): (0, 0, 0, 1) for
    // a light that is no spot, which lets its light through everywhere.
    glm::vec4 spotCone() const { return isSpot() ? khy::spotCone(direction, spotInner, spotOuter) : glm::vec4(0.0f, 0.0f, 0.0f, 1.0f); }
    // G837 step 2: the faces of its shadow cube that are drawn (ShadowMap::spotFaces): all six for a point light, the
    // ones its cone reaches for a spot.
    uint32_t shadowFaces() const { return isSpot() ? ShadowMap::spotFaces(direction, spotOuter) : ShadowMap::kAllPointFaces; }
};

// Same reasoning as Camera just above: nearly every module that draws
// real geometry wants to read the current lights, so this lives on
// Application directly rather than behind a getModule<>() lookup.
// kMaxLights is a real, fixed limit (not "as many as you want") because
// the GPU-side UBO this feeds has a fixed-size array — see
// LightingBuffer.h for how that's laid out. 16 since ENG-G07: every lit pixel loops over all of them, skipping lights that are off and point lights out of their range (Light::range), and each costs 48 bytes of the UBO.
// khy::ToneMapper (how scene light becomes displayable colour) is in
// khy/ToneMap.h.

// "agx", "aces", "reinhard" or "none" (any case); nullopt for anything else. Used by
// the KHY_TONEMAP override, which forces one curve over whatever the game
// picked, to compare them.
[[nodiscard]] std::optional<ToneMapper> parseToneMapper(const std::string& name);

// All the lights of a frame: the key lights with shadows, the sun, sky, fog and weather.
struct Lighting {
    static constexpr int kMaxLights = 16;
    std::array<Light, kMaxLights> lights;
    // A see-through circle round a player (Kees 2026-11-25 23:21: "the camera should never move on its own ... make
    // the wall invisible or draw a circle around the player to mask that"): every surface between the camera and
    // `point` (the player's middle) inside a cone `radius` m wide at the player is cut away, a soft dithered edge
    // round it (shaders/camera_cutout.glsl: models, rubble, boxes). radius 0: none. One per player; a view uses
    // the one nearest its camera (split screen). A game sets it in update() each frame, e.g. khy::PlayerModule;
    // Application clears them before the modules' update, so a player who stops setting one leaves no hole behind.
    struct CameraCutout {
        glm::vec3 point{ 0.0f }; // the player's middle
        float radius = 0.0f;     // m wide at the player; 0: none
        // Kees 2026-11-26: "if the wall suddenly occupies 100% of the screen, you need to restore 80% of the visibility":
        // a wide circle round the player, this share of the screen, clears walls and roofs too (from the shins up;
        // characters are never cut). The rest of the wall, at the screen's edges, says the camera is in a wall. 0: only `radius`.
        float screenShare = 0.0f;
        // Kees 2026-11-26 12:24: the rest of that wall, outside the circle, "50% transparent": how see-through it is
        // there (0 = solid, 1 = gone). Only what is on the see-through's layers and between the camera and the player.
        float outside = 0.0f;
        // (Last, so a {point, radius, share, outside} brace list fills the fields above.) Which layers it may cut (khy/Layers.h; ModelModule::layers of each copy): all by default. A game puts its walls
        // on a "Walls" layer and sets this to physics.layer("Walls"), so floors and props in the way stay drawn.
        uint32_t layers = ~0u;
        // How see-through what is in the way gets inside the circle (0 solid .. 1 gone, the old cut). Kees 2026-12-06:
        // "semi-transparent, where you can see the character and the object still a little bit": the camera fade uses 0.75.
        float inner = 1.0f;
        // At the circle's rim, inner at its middle (Kees 2026-12-06 n89, G339: "about 95% see-through" round the character,
        // "about 80%" for the rest of the faded area): eased from the middle out. Below 0: inner all the way across.
        float edge = -1.0f;
    };
    std::array<CameraCutout, 4> cutouts{}; // one per player
    // The cutout a view uses (G614): `own` (its player's, View::cutout) when that one is set, else the one nearest the
    // view's camera at `eye`; -1 when none is set. Split screen: each view cuts away the walls in front of its own player.
    int viewCutout(const glm::vec3& eye, int own = -1) const;
    // The camera fade (Kees 2026-12-06, G117: "everything that is in the ray area that is not the player or an opponent
    // gets semi-transparent ... no not nothing of the little square thingy"): model copies in the way are blended whole
    // at CameraCutout::inner (ModelModule::updateCameraFade, eased in and out) instead of a share of pixels or samples,
    // and nothing is ever cut in a pattern. khy::showThroughWalls sets it from CameraRig::Settings::seeThroughBlend.
    bool seeThroughBlend = false;
    // Toon light (Kees 2026-11-29, Kreative Destruction: "a little bit cel-shaded or cartoony, a little bit flatter"):
    // each light's direct light on a surface (its angle to the light times its shadow) in `bands` flat steps instead
    // of a smooth ramp, as cel shading does; the sky's light stays soft. Per kind of draw: terrain, boxes and
    // breakables (cube.frag), models and the rest. bands under 2: off (the default). Lua shading.toon.
    struct Toon {
        int bands = 0;            // 2..16 steps of light; 0 = off
        float softness = 0.15f;   // 0 = hard band edges .. 1 = blended
        uint32_t kinds = 7u;      // 1 terrain, 2 boxes and breakables, 4 models and everything else
        float strength = 1.0f;    // 0 = the smooth light .. 1 = fully banded
    };
    Toon toon;
    // Which collision layers the see-through may hide (Kees 2026-11-26: "the wall is on layer 5, so everything that is in
    // between the camera and the character and is layer 5 could have the mask applied"): bits as physics.layer gives
    // them (game.json "collisionLayers"). 0: nothing is hidden. A draw on one of these layers is marked
    // (kSeeThroughMark); every other draw, and every character, is never hidden. khy::showThroughWalls sets it.
    uint32_t seeThroughLayers = 0;
    // The see-through is a gameplay effect: the editor sets this while its own free camera draws the scene, and
    // khy::showThroughWalls then hides nothing (the toolbar's "See-through" switch turns it on there too).
    bool cutoutsPaused = false;
    // Added to a lit mesh draw's metallic (DynamicMeshRenderer::draw) to mark it as one the see-through may hide;
    // cube.frag and glow.frag take it off again. Metallic itself is 0..1.
    static constexpr float kSeeThroughMark = 2.0f;
    // Added (on top of kSeeThroughMark, if that too) to a textured mesh draw's metallic to say its picture's alpha cuts holes:
    // cube.frag discards a texel under 0.5 and takes the mark off (G873: a woken tree's leaf cards, ModelMaterial::alphaTest).
    // Only on a draw with a picture (cube.frag): glow.frag knows only kSeeThroughMark.
    static constexpr float kAlphaCutMark = 4.0f;
    // Only what is really in the way (Kees 2026-11-26 18:57: "a raycast to the character ... anything that is in between
    // and is in the layer that you can hide, you hide ... and you don't hide anything else"). While seeThroughMetOnly, a
    // script body or breakable on a see-through layer is hidden only when it is listed here: the bodies (RigidWorld ids)
    // and breakables (ScriptBreakables ids) that the rays from the camera to the player's head met this frame (a game's
    // camera fills them, e.g. Chaos Buddies' PlayerModule). Model copies still go by their layer alone.
    bool seeThroughMetOnly = false;
    std::vector<uint32_t> seeThroughBodies;
    std::vector<uint32_t> seeThroughObjects;
    // How long (s) a script body takes to fade in once met, and back out once no longer met (player.cameraFade's 7th,
    // G433c: Kees 2026-12-08 "navigate through the house at a normal pace ... without seeing things just randomly
    // disappear"). 0: at once, as before. A body spawned with a fadeGroup fades with every body of its group: one of them
    // met, all of them fade (a storey above you as a whole, its bed with it, never part of it).
    float seeThroughEase = 0.0f;
    // Whether a script body the camera fade has faded (more than half way) still casts its shadow (player.cameraFadeShadows;
    // coordinator 2026-12-09 for the houses: faded storeys stop casting, so the rooms under a faded roof are not dim).
    bool seeThroughShadows = true;
    // Fade groups (physics.box fadeGroup) the game fades whether the rays meet them or not (player.cameraFadeGroups):
    // a house's storeys above the walker and its roof, which fill the top of the view from close by without being
    // between the camera and the walker (PC n134: a dark slab over the top half of the view at the front door).
    std::vector<uint32_t> seeThroughGroups;
    // Items in the way (player.cameraFadeItems, Kees 2026-12-09: "the items in front of the character ... 75%
    // see-through, so you can almost see through them, but you can still see their outlines"): a model copy that is
    // not a character, not held and not on seeThroughLayers, between the camera and the player, fades whole to
    // seeThroughItemAmount (0 solid .. 1 gone). 0: items stay solid (as before).
    float seeThroughItemAmount = 0.0f;

    // Many lights (ENG-F08, khy/ClusteredLights.h): point lights past the 16
    // key ones, without shadows, each lit pixel touched only by those near it
    // (clustered on the GPU). Up to kMaxManyLights; a light with range 0 gets
    // kDefaultManyRange. Script lights spill over here when the key slots are full.
    static constexpr size_t kMaxManyLights = 1024;
    static constexpr float kDefaultManyRange = 10.0f;
    std::vector<Light> manyLights;
    // A light by slot: 0..15 the key lights, 16 and up the many lights (ScriptLights hands out both).
    Light& at(int slot) { return slot < kMaxLights ? lights[static_cast<size_t>(slot)] : manyLights[static_cast<size_t>(slot - kMaxLights)]; }
    // Point shadow slots: -1 means no slot, otherwise the index (0..3) of the point-shadow map this light draws into.
    // Slots are assigned in light order to the first ShadowMap::kMaxPointShadows lights that cast shadows and have shadows enabled.
    std::array<int, kMaxLights> pointShadowSlots() const {
        std::array<int, kMaxLights> slots{};
        int next = 0;
        for (int i = 0; i < kMaxLights; ++i) {
            if (shadowsEnabled && lights[static_cast<size_t>(i)].castsPointShadow() && next < static_cast<int>(ShadowMap::kMaxPointShadows)) {
                slots[static_cast<size_t>(i)] = next++;
            } else {
                slots[static_cast<size_t>(i)] = -1;
            }
        }
        return slots;
    }
    // G837 step 2: the lamp shadow faces drawn a frame (each a shadow pass over the casters near it): six for each point
    // light that has a slot, the ones its cone reaches for a spot (Light::shadowFaces).
    int shadowFacesDrawn() const {
        const std::array<int, kMaxLights> slots = pointShadowSlots();
        int faces = 0;
        for (int i = 0; i < kMaxLights; ++i)
            if (slots[static_cast<size_t>(i)] >= 0) faces += std::popcount(lights[static_cast<size_t>(i)].shadowFaces());
        return faces;
    }
    // The key light whose shadows are ray-traced (Light::rayShadows): the first enabled point light
    // that casts shadows with rayShadows set, while shadows are on; -1 for none.
    int rayShadowLight() const {
        if (!shadowsEnabled) return -1;
        for (int i = 0; i < kMaxLights; ++i) {
            const Light& l = lights[static_cast<size_t>(i)];
            if (l.castsPointShadow() && l.rayShadows) return i;
        }
        return -1;
    }
    glm::vec3 ambientColor{0.15f, 0.15f, 0.15f}; // flat fill light so unlit faces read as dim, not pure black
    // Light 0's shadow map is still rendered either way (so toggling is
    // instant), but lit shaders ignore it when this is false.
    bool shadowsEnabled = true;
    ToneMapper toneMapper = ToneMapper::AgX;
    // A colour LUT applied after the tone map (ENG-F10, khy/ColorLut.h); null = none. A mood sets it.
    std::shared_ptr<const ColorLut> lut;
    // Multiplies scene light before tone mapping: > 1 brightens, < 1 darkens.
    float exposure = 1.0f;
    // The sky, the air and the colour look (khy/Sky.h). All off by default;
    // a khy::Mood (Mood.h) sets them together. With a sky that lights the
    // scene, it replaces ambientColor as the fill light.
    Sky sky;
    NightSky night; // stars and moon (khy::DayNight sets it)
    WeatherLook weather; // wet and snowy surfaces, clouds (khy::ScriptWeather sets it)
    // How much of the water's edge is drawn (the player's graphics.waterFoam and
    // graphics.waterShore, SettingsModule sets them): foam along shores and in
    // bends, and the wet banks and shallows by rivers and lakes. 0 = none, 1 = all.
    // flow (graphics.waterFlow): how fast rivers run and their ripples travel, times
    // what the game set (water.river flow); 0 = still water, 2 = twice as fast.
    // spray (graphics.waterSpray, task 140): how much of a splash's flying spray
    // khy::FluidSprayRenderer draws; 0 = none, 1 = all.
    struct WaterLook {
        float foam = 1.0f;
        float shore = 1.0f;
        float flow = 1.0f;
        float spray = 1.0f;
    } water;
    SkyLife life;        // how alive the sky is: twinkling stars, clouds that change shape (Lua sky.*)
    // Light portals (ENG-F17, khy/LightPortals.h): windows that let the sky
    // into rooms; inside a portal's room box the sky's ambient comes only
    // through them. The first LightPortals::kMax are used.
    LightPortals portals;
    Fog fog;
    ColorGrade grade;
    // "mood": "none" (the Blank kit, Application::clearMood): lights[0] is a plain white sun that only gives shapes their
    // shading, so Play does not look flat (Kees 2026-11-25). It is no thing of the scene: the editor's tree shows no Sun
    // row for it (like Godot's preview sun, which stands in until a scene has a light of its own). A mood clears it.
    bool plainSun = false;

    Lighting() {
        // A sensible default so a demo that never touches lighting at
        // all still looks like the single-light version this replaced,
        // not suddenly pitch black — matches this project's own
        // "verify no regression" discipline rather than assuming a
        // silent behavior change is fine.
        lights[0].enabled = true;
        lights[0].isDirectional = true;
        lights[0].direction = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.3f));
        lights[0].color = glm::vec3(1.0f, 0.98f, 0.92f);
        lights[0].intensity = 1.0f;
    }
};

// Recorded when a module throws during any lifecycle call — see
// Application::run()'s per-module try/catch and "Debugging" in the
// docs/HISTORY.md for the full reasoning. Kept in call order, oldest first.
//
// friendlyMessage and technicalMessage are ALWAYS both populated,
// regardless of what was actually thrown: a module that throws a plain
// std::exception gets its what() text copied into both (the only text
// available), while a module that throws khy::EngineError (see
// EngineError.h) gets the real plain-language/technical split, plus
// source/file/line when known. DebugControlModule's Emergency Log shows
// friendlyMessage prominently and technicalMessage as a secondary
// detail — designed so a non-programmer gets something actionable
// without the technical text being hidden from someone who wants it.
struct BrokenModuleInfo {
    std::string moduleName;
    std::string stage;             // which lifecycle method threw, e.g. "update", "render"
    std::string friendlyMessage;   // plain language — the thing to show a scripter first
    std::string technicalMessage;  // e.what() — always available, shown as a secondary detail
    ErrorSource source = ErrorSource::Unknown;
    std::string file;              // empty if unknown
    int line = 0;                  // 0 if unknown
};

// Owns the window, renderer, and debug UI; resolves module dependency
// order; drives the Module lifecycle (including a fixed-timestep tick for
// deterministic simulation); runs the main loop.
//
// Cross-module communication has two tiers, deliberately kept separate:
//
//   - getModule<T>()      — "give me the one Concrete module of type T,
//                            if it exists." Use when a module genuinely
//                            needs a specific other module and would be
//                            broken without it (declare it via
//                            dependencies() too, so init order is right
//                            and a missing required one fails loudly).
//
//   - findCapability<T>() — "give me every module that implements
//                            interface T, whatever they are." Use for
//                            loose, optional cross-talk — the "recognize
//                            each other if both present, fine alone if
//                            not" case (see khy/Capabilities.h).
//


// See docs/HISTORY.md's "Cross-module communication" section for the worked
// networking/destruction example.
class Application {
public:
    Application(const std::string& title, uint32_t width, uint32_t height, float fixedUpdateHz = 60.0f);
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Makes a module, adds it to the application and returns it.
    template <typename T, typename... Args>
    T& addModule(Args&&... args) {
        auto module = std::make_unique<T>(std::forward<Args>(args)...);
        T& ref = *module;
        m_modules.push_back(std::move(module));
        return ref;
    }

    // Typed lookup by concrete module type. Returns nullptr if that
    // module wasn't added to this Application — always check.
    template <typename T>
    T* getModule() {
        auto it = m_moduleByType.find(std::type_index(typeid(T)));
        if (it == m_moduleByType.end()) return nullptr;
        return dynamic_cast<T*>(it->second);
    }

    // Every module (whatever its concrete type) that implements interface
    // Capability. Safe to call with zero results — that's the "this
    // module isn't present, so nobody asks for my state" case working as
    // intended, not an error.
    template <typename Capability>
    std::vector<Capability*> findCapability() {
        std::vector<Capability*> result;
        for (auto& m : m_modules) {
            if (auto* c = dynamic_cast<Capability*>(m.get())) {
                result.push_back(c);
            }
        }
        return result;
    }

    // Runs the game: starts the modules and loops until the window closes.
    void run();
    // The logo intro before the modules load (on by default). Tools such as the editor turn it off: they open at once.
    void setIntro(bool on) { m_introOn = on; }

    // The Khymera Engine intro (khy::LogoIntro) that run() plays before
    // any module's init(). On by default; KHY_SKIP_INTRO=1 skips it for
    // one run whatever this says.
    void setIntroEnabled(bool enabled) { m_introEnabled = enabled; }
    // Seconds the logo fades out over after a load quicker than its moving part (game.json "intro": {"fadeOut"} overrides).
    static constexpr float kIntroFadeOut = 0.3f;
    // Game frames the load screen's last picture stays over after the load (game.json "intro": {"coverFrames"} overrides).
    static constexpr int kIntroCoverFrames = 2;
    // Whether run() plays the logo intro before the modules load.
    bool introEnabled() const { return m_introEnabled; }

    // The load screen (task 217): while the modules' init() runs, the
    // finished logo stays on screen with a progress bar under it, redrawn
    // between modules and whenever a module says how far it is, so the
    // window never looks frozen. A slow init() calls this now and then
    // (every few milliseconds of work is plenty; it draws at most 60 times
    // a second): `fraction` of its own work, 0..1, and what it is doing.
    // Outside the start (or with KHY_LOAD_SCREEN=0, a benchmark, the GL
    // tier) it does nothing, so it is safe to call from anywhere on the
    // main thread. Work after the start belongs on a worker thread with
    // its results handed over a little each frame (the crowd demo's town).
    void reportLoading(float fraction, const std::string& what = {});
    // True while the load screen (logo and progress bar) is on screen.
    [[nodiscard]] bool loadScreenShown() const { return m_loadIntro != nullptr; }
    // The same load screen in the middle of a game (task 217b), for main-thread
    // work that can't be split up and takes long enough to look like a freeze
    // (the crowd demo's island raised again on Tab): the logo and the bar come
    // up at once, reportLoading() moves the bar, hideLoadScreen() goes back to
    // the game. Call both outside a module's render (update, a key, a panel).
    // Does nothing while one is shown already, and where reportLoading doesn't.
    void showLoadScreen(const std::string& what);
    // Takes down the mid-game load screen that showLoadScreen put up and goes back to the game.
    void hideLoadScreen();

    // The window.
    Window& window() { return m_window; }
    // The renderer.
    Renderer& renderer();
    // The Vulkan device (the Vulkan backend's own code only).
    VulkanDevice& device();
    // The renderer as the Vulkan backend (its own code only; null on the GL tier).
    VulkanRenderer& vulkanRenderer() { return *m_renderer; }
    // The RHI device: GPU buffers for drawing (docs/plans/rhi.md, R1c).
    rhi::Device& gpu() { return *m_device; }
    // The GL tier (KHY_RENDERER=gl or gles, khy/GlFrame.h): no Renderer, no Vulkan device;
    // only modules that draw there (Module::drawsOnGlTier) run.
    bool glTier() const { return m_glFrame != nullptr; }
    // The window's picture in pixels (the swapchain's on Vulkan).
    glm::uvec2 frameSize() const;
    // Either backend: a texture from the shared cache ({} when it doesn't
    // load), the 1x1 white one, the frame slot this frame records into, and
    // a resource to free once no frame in flight reads it (now on GL).
    rhi::TextureRef materialTexture(const std::string& path, bool linearData);
    // The shared 1x1 white texture (either backend), for a material with no picture.
    rhi::TextureRef whiteTexture();
    // The frame-in-flight slot this frame records into (per-frame buffers use it as an index).
    uint32_t frameSlot() const;
    // Frees a GPU resource once no frame in flight still reads it (at once on GL).
    void retire(std::shared_ptr<void> resource);
    // The same for a uniquely owned resource.
    template <typename T> void retire(std::unique_ptr<T> resource) { retire(std::shared_ptr<void>(std::shared_ptr<T>(std::move(resource)))); }
    // The same on Vulkan, for buffers the Vulkan-only passes also use.
    rhi::VulkanGpuDevice& vulkanGpu() { return *m_gpu; }
    // The camera gameplay moves and the frame is drawn from (see setCameraOverride for the editor's).
    Camera& camera() { return m_camera; }
    // The camera the last frame was drawn from: a script's held or directed shot (camera.hold, camera.path) when one ran,
    // else camera(). During updates camera() is gameplay's own; what the player saw is this one (the camera fade's rays).
    const Camera& lastShownCamera() const { return m_lastShownCamera; }
    // What this frame draws, set before compute() / computeEveryFrame(): each
    // view's camera and its shadow cascades' light matrices, so GPU work
    // recorded there can cull for exactly those (ModelModule's GPU culling).
    struct FrameViews {
        uint32_t count = 0;
        std::array<glm::mat4, kMaxViews> viewProj{}, proj{};
        std::array<glm::vec3, kMaxViews> eye{};
        std::array<int, kMaxViews> cutout = { -1, -1, -1, -1 }; // each view's View::cutout (-1: nearest its camera)
        std::array<std::array<glm::mat4, ShadowMap::kCascades>, kMaxViews> cascades{};
    };
    // The cameras of this frame, for each view.
    const FrameViews& frameViews() const { return m_frameViews; }
    // A late camera pass (cutscenes, khy/CameraDirector.h): runs after
    // every module's update with the camera gameplay made this frame and
    // the frame's dt; returns true when it changed it. The change lasts
    // one frame: camera() is gameplay's again before the next updates,
    // so the player's camera code never sees the cutscene's. One at a
    // time; an empty function removes it.
    using CameraDirectorFn = std::function<bool(Camera&, float)>;
    // Sets the late camera pass (a cutscene camera); an empty function removes it.
    void setCameraDirector(CameraDirectorFn fn) { m_cameraDirector = std::move(fn); }
    // The editor's free camera (docs/EDITOR.md "The scene view"): while set,
    // the frame is drawn from it instead of what gameplay put in camera(),
    // paused or running. Gameplay never sees it: from after the updates until
    // the next frame's frameStart camera() is this camera (so UI drawn over
    // the scene matches it), and gameCamera() is gameplay's. One view only:
    // split screen (views()) and a headset ignore it.
    void setCameraOverride(std::optional<Camera> camera) { m_cameraOverride = camera; }
    // The editor's own views (its multi-view panes): while on, the free camera still stands in for camera() with views()
    // filled, so picking and the handles work in the main view (views()[0]); the editor fills views() itself.
    void setCameraOverrideWithViews(bool on) { m_overrideWithViews = on; }
    // True while the editor's free camera draws the frame instead of gameplay's.
    bool cameraOverridden() const { return m_cameraSwapped; }
    // Gameplay's camera, even while the editor's free camera draws the frame.
    Camera& gameCamera() { return m_cameraSwapped ? m_cameraUnderOverride : m_camera; }
    // Split screen / picture-in-picture (docs/ACTION_PLAN.md 1.3): each view
    // is a camera drawn into its part of the window (khy/Viewports.h for
    // the usual layouts), in order, so a picture-in-picture goes last.
    // Empty (the default) = one view of camera() over the whole window.
    // Only the first kMaxViews are drawn. Screen-space effects that need
    // a prepass (FluidSurface) follow the first view only.
    struct View {
        Camera camera;
        ViewRect rect;
        // Whose camera cutout this view uses (G614): the Lighting::cutouts index of its player (a player's
        // PlayerModule::inputPlayer). -1: the one nearest its camera (a view of no player: picture-in-picture).
        int cutout = -1;
        // Which window it is drawn in (G640): 0 the main one, else an id openWindow gave. `rect` is a part of that
        // window. A view of a window that is not open is not drawn.
        int window = 0;
    };
    // The views drawn this frame (one, or more for split screen).
    std::vector<View>& views() { return m_views; }
    // More OS windows from this one game (G640: a local player's own window, on a screen of its own when there are
    // more). Each gets its own swapchain; the views of all windows are drawn in one frame (View::window) and every
    // window is shown at the game's frame rate. Returns the window's id (1 and up), or 0 when it can't open: the GL
    // tier, a VR headset, a GPU that can't show a window there (the reason is logged); the game then stays on split
    // screen. `display` is an index in window().displays(); -1: the screen after the main window's (the same one
    // when there is only one). Only the main window has the engine's own UI (menus, panels); an extra window shows its
    // views and what VulkanRenderer::setWindowOverlay draws over them. InputEvent::window says where an event came from.
    int openWindow(const std::string& title, int width, int height, int display = -1);
    // Closes one, before the next frame is drawn (it hides at once). The main window (0) is not closed this way: use
    // window().requestClose(). When the player closes an extra window, modules hear EventType::WindowClosed first and
    // the window closes the same way; the run goes on.
    void closeWindow(int id);
    // The extra windows open now, oldest first (not the main one).
    std::vector<int> openWindows() const;
    // A window's drawing area in pixels (0: the main window); 0 x 0 for one that is not open.
    glm::uvec2 windowSize(int id) const;
    // Frames shown in a window so far (0: the main window): its frame rate, counted over time.
    uint64_t windowFrames(int id) const;
    // Where window `id` sits beside the main window, in fractions of the main window: 0 is 0, 0, 1, 1; an extra
    // window starts at x 1 or more (the windows sit side by side, khy/Viewports.h windowCanvas). The engine's UI is
    // drawn over every extra window from there (G640), so a HUD panel placed at this rect shows in that window.
    // 0, 0, 0, 0 for a window that is not open or is minimised.
    ViewRect windowInMain(int id) const;
    // A view's rect (a part of its own window) in the same fractions of the main window: what camera.toScreen and a
    // HUD place things by.
    ViewRect viewInMain(const View& view) const;
    // A VR headset (khy/modules/XrModule.h) draws one view per eye from
    // its own poses: each eye's exact view and projection (asymmetric),
    // where in the image it goes, and a camera for what needs one (shadow
    // cascades, the eye's position for lighting). The function gets the
    // player's camera after this frame's updates (the headset adds the
    // head's movement to it) and returns how many it filled, at most
    // kMaxViews; 0 = draw views() or camera() as usual. While it returns
    // eyes they replace views(). One at a time; an empty function removes it.
    struct EyeView {
        Camera camera;
        ViewRect rect;
        glm::mat4 view{1.0f};
        glm::mat4 proj{1.0f}; // Vulkan's flipped Y, like engineProjection
    };
    using EyeViewsFn = std::function<uint32_t(const Camera& player, EyeView* eyes, uint32_t maxEyes)>;
    // Sets the function that makes the eye views (for VR); empty for the normal one.
    void setEyeViews(EyeViewsFn fn) { m_eyeViews = std::move(fn); }
    // The lighting: lights, sky, fog and weather.
    Lighting& lighting() { return m_lighting; }
    // The modules in the order they started (dependencies first); empty before run().
    const std::vector<Module*>& modules() const { return m_initOrder; }
    // A mood (khy/Mood.h): sky, sun, fill light, fog, look and exposure
    // from one data file in assets/moods ("golden_hour", "night", ...) or
    // the game's own moods/ folder, or a path. False (logged, and with
    // `error`) when it can't be found or read; the lighting is unchanged.
    // KHY_MOOD=<name> replaces whatever the game picks, to try moods
    // on any game without editing it: setMood then keeps KHY_MOOD's mood
    // (true, nothing changes).
    bool setMood(const std::string& nameOrPath, std::string* error = nullptr);
    // No mood at all (game.json "mood": "none", the Blank kit): no sky, fill, fog or colour look; a plain white sun
    // (Lighting::plainSun, no scene item) and a soft even light shade what is placed. KHY_MOOD, when set, still wins.
    void clearMood();
    // A tool's pick (the editor: its Lighting panel, KHY_EDITOR_LOOK, undo):
    // like setMood, but it switches even with KHY_MOOD set, since it is the
    // person's own choice (khy::moodToLoad has the rule).
    bool pickMood(const std::string& nameOrPath, std::string* error = nullptr);
    // The mood last set (name empty before any), e.g. for AudioModule's ambience.
    const Mood& mood() const { return *m_mood; }
    // Replaces the mood's values and puts them into the lighting at once (the
    // live editor's look edits; the file is written only by saveMoodChanges).
    void setMoodValues(const Mood& mood);
    // The GPU buffer the lit shaders read the lights, sky and fog from.
    LightingBuffer& lightingBuffer() { return *m_lightingBuffer; }
    // Set 0 of every lit pipeline, on either backend.
    const rhi::BindGroupLayout& lightingLayout() const;
    // Screen-space global illumination (ENG-F01, khy/ScreenGi.h): light
    // bounced off what is on screen and shadow in corners and under things,
    // one frame late. Off by default (a compute pass, and the depth kept);
    // the graphics setting "globalIllumination" or KHY_GI=1 turn it on. With
    // one view only (split screen draws without it).
    void setScreenGi(bool on);
    // Whether screen-space global illumination is on.
    bool screenGi() const { return m_screenGiOn; }
    // Screen-space GI's numbers (slices, steps, radius, thickness), changed in place.
    ScreenGiSettings& screenGiSettings() { return m_screenGiSettings; }
    // Reflections on smooth surfaces (ENG-F02, khy/Reflections.h).
    // Khy and Classic fall back to Screen without ray query
    // (VulkanDevice::rayQuery). The graphics setting "reflections" or
    // KHY_REFLECTIONS=off|screen|khy|classic choose it. One view only.
    void setReflections(Reflections mode);
    // Meshes drawn this frame that rays should see (ENG-F02): while
    // ray-traced reflections are on, khy::DynamicMeshRenderer::draw records
    // itself here and the frame's ray scene takes it in (classic: its
    // triangles; KHY: a box round them). A renderer going away forgets itself.
    [[nodiscard]] bool recordingRays() const { return m_recordRays; }
    // Adds a mesh drawn this frame to what rays see (DynamicMeshRenderer::draw calls it while recordingRays()).
    void recordRayDraw(DynamicMeshRenderer* mesh, const glm::mat4& model) { m_rayDraws.push_back({ mesh, model }); }
    // Drops a mesh renderer from the ray scene (it is going away).
    void forgetRayDraws(DynamicMeshRenderer* mesh);
    // The reflection mode in use (off, screen, khy or classic).
    Reflections reflections() const { return m_reflections; }
    // Volumetric fog (ENG-F03, khy/VolumetricFog.h): the height fog (Lighting::fog)
    // lit with the sun's shadow and the point lights, in a grid over the view.
    // Off by default; the graphics setting "volumetricFog" or KHY_VOLUMETRIC_FOG=1
    // turn it on. One view only, and only while the fog is on.
    void setVolumetricFog(bool on) { m_volumetricFogOn = on || m_volumetricFogEnv; }
    // Ground mist that parts round things (khy/GroundMist.h; Lua `mist.*`):
    // a game turns it on with its numbers, pushes it each frame
    // (groundMist()->push) and the engine steps it, keeps it centred on the
    // camera (or on setGroundMistFocus's point), lets it drift with the
    // weather's wind, and the lit shaders draw it per pixel (it also turns
    // the fog grid on, for the misty air above it). It needs the Vulkan
    // renderer; split screen draws it in every view.
    // The player's "Ground mist" setting (graphics.groundMist, 0..1) scales
    // how thick it is drawn, never the map a game reads.
    GroundMist& enableGroundMist(const GroundMistSettings& settings = {});
    // Turns the ground mist off and frees it.
    void disableGroundMist() { m_groundMist.reset(); }
    // The ground mist to push or read each frame; null while it is off.
    GroundMist* groundMist() { return m_groundMist.get(); }
    // Centres the ground mist on this point instead of the camera (clearGroundMistFocus goes back).
    void setGroundMistFocus(const glm::vec3& focus) {
        m_groundMistFocus = focus;
        m_groundMistFocusSet = true;
    }
    // Goes back to centring the ground mist on the camera.
    void clearGroundMistFocus() { m_groundMistFocusSet = false; }
    // The wind the mist drifts with (m/s along x and z); without one, the weather's (Lighting::weather.wind).
    void setGroundMistWind(const glm::vec2& wind) {
        m_groundMistWind = wind;
        m_groundMistWindSet = true;
    }
    // Goes back to the weather's wind for the ground mist.
    void clearGroundMistWind() { m_groundMistWindSet = false; }
    // Sets how thick the ground mist is drawn, 0 to 1.
    void setGroundMistAmount(float amount) { m_groundMistAmount = glm::clamp(amount, 0.0f, 1.0f); }
    // How thick the ground mist is drawn, 0 to 1.
    float groundMistAmount() const { return m_groundMistAmount; }
    // Milliseconds the last frame's mist step took on the CPU (0 without mist).
    float groundMistMs() const { return m_groundMistMs; }
    // Mist to draw also turns the volumetric fog grid on, for the light shafts in the misty air above
    // it (on by default). Off: the mood's plain fog above the mist, which costs the GPU less.
    // KHY_MIST_FOG_GRID=0 or 1 wins over it.
    void setGroundMistFogGrid(bool on) { m_groundMistFogGrid = m_groundMistFogGridEnv >= 0 ? m_groundMistFogGridEnv == 1 : on; }
    // Whether the ground mist also turns on the volumetric fog grid above it.
    bool groundMistFogGrid() const { return m_groundMistFogGrid; }
    // Morphological anti-aliasing (ENG-F05, Renderer::setSmaa): the graphics
    // setting "smaa"; KHY_SMAA=1 or 0 wins over it.
    void setSmaa(bool on);
    // PF10: fast approximate anti-aliasing, an option beside SMAA (one cheap pass, softer): the graphics setting
    // "fxaa"; KHY_FXAA=1 or 0 wins over it. Ignored while SMAA is on.
    void setFxaa(bool on);
    // PF10: morphological edge smoothing (CMAA-style, one compute pass): the graphics setting "cmaa"; KHY_CMAA=1 or 0
    // wins over it. Ignored while SMAA is on; wins over FXAA when both are on.
    void setCmaa(bool on);
    // Temporal anti-aliasing (ENG-F05 part 2, khy/Taa.h), an option over the
    // clean image: the graphics setting "taa"; KHY_TAA=1 or 0 wins over it.
    // One view only (split screen draws without it).
    void setTaa(bool on);
    // Bloom (ENG-F10, Renderer::setBloom): the graphics setting "bloom"; KHY_BLOOM=1 or 0 wins over it.
    // FSR 3 frame generation (ENG-F14, Renderer::setFrameGeneration): the setting "frameGeneration" or
    // KHY_FRAME_GENERATION=0/1. Needs FSR 3.1 upscaling (render scale below 1).
    void setFrameGeneration(bool on);
    // Turns bloom (glow round bright parts) on or off; KHY_BLOOM=1 or 0 wins over it.
    void setBloom(bool on);
    // Depth of field (ENG-F10 part 3, khy/DepthOfField.h): the graphics setting "depthOfField"; KHY_DOF=1 or 0
    // wins over it. Its focus, aperture and blur: depthOfFieldSettings() (focusDistance 0 = auto focus).
    void setDepthOfField(bool on);
    // Depth of field's focus distance (0 = auto), aperture and blur, changed in place.
    DofSettings& depthOfFieldSettings();
    // Motion blur from the camera's movement (ENG-F10 part 4, khy/MotionBlur.h): the graphics setting "motionBlur";
    // KHY_MOTION_BLUR=1 or 0 wins over it.
    void setMotionBlur(bool on);
    // Motion blur's numbers (shutter, longest streak, samples), changed in place.
    MotionBlurSettings& motionBlurSettings();
    // Occlusion culling (ENG-F13, khy/Occlusion.h): the graphics setting "occlusionCulling" (off: worth it in dense
    // scenes, where many models hide behind others); KHY_OCCLUSION=1 or 0 wins over it.
    void setOcclusionCulling(bool on);
    // Work an engine part (not a module) records each frame before the 3D
    // pass, paused or not (ENG-F11: khy::ParticleEffects steps its GPU
    // particles); `owner` removes it again.
    void addFrameCompute(const void* owner, std::function<void(const ComputeContext&)> step);
    // Removes the per-frame GPU work `owner` added with addFrameCompute.
    void removeFrameCompute(const void* owner);
    // Decals (ENG-F12, khy/Decals.h): scorch marks, splats, cracks, holes,
    // puddles and footprints laid onto whatever lit surface is in their box.
    // placeDecal returns 0 when its texture is neither a built-in nor
    // assets/decals/<name>.png. At most DecalSet::kMax; the oldest goes.
    DecalId placeDecal(const Decal& decal);
    // The decal textures are made by the first placeDecal (~0.1 s, a hitch
    // on the first bullet hole); a game that will place them calls this
    // while it loads instead.
    void prepareDecals();
    // Removes one decal; false when it is gone already.
    bool removeDecal(DecalId id);
    // Removes every decal.
    void clearDecals();
    // How many decals are placed now.
    size_t decalCount() const { return m_decals.count(); }
    // Asks for the scene's depth to be kept for the next frame (ENG-F11: GPU
    // particles bounce off it); `owner` gives the wish back with false.
    void wantSceneDepth(const void* owner, bool want);
    // Task 203: asks for this frame's scene before the see-through surfaces (khy::BehindPass) even with
    // refraction off: the heat haze over flames bends it (khy::ParticleEffects::FlameLook::haze). One view
    // only; it alone does not turn on refraction (lighting.behind.x stays 0, .w is 1). `owner` gives
    // the wish back with false. Costs one full-screen copy while anyone wants it.
    void wantSceneBehind(const void* owner, bool want);
    // True while anyone asked for the scene behind see-through surfaces (wantSceneBehind).
    bool sceneBehindWanted() const { return !m_behindWanted.empty(); }
    // Task 203: the player's "Heat haze" setting (graphics.heatHaze, 0..1): x every flame's haze.
    void setHeatHaze(float amount) { m_heatHaze = std::isfinite(amount) ? std::clamp(amount, 0.0f, 1.0f) : 1.0f; }
    // The player's heat-haze setting, 0..1.
    float heatHaze() const { return m_heatHaze; }
    // Ray-traced sun shadows (ENG-F07, khy/ShadowRays.h): Khy traces only
    // past the shadow map's reach, Classic every pixel; ray-query devices,
    // one view. The graphics setting "shadowRays" or KHY_SHADOW_RAYS.
    // `software`: through the compute BVH tracer (ENG-F86) even where the
    // GPU has ray query (to compare them). Without ray query it always is.
    // Software rays trace sun shadows only: reflections and refraction
    // aren't traced while they're on.
    void setShadowRays(ShadowRays mode, bool software = false);
    // The ray-traced sun shadow mode in use (off, khy or classic).
    ShadowRays shadowRays() const { return m_shadowRays; }
    // True when rays go through the compute tracer instead of hardware ray query.
    bool softwareRays() const { return m_raysSoftware; }
    // KHY_SHADOW_RAY_TIMING=1's last average, ms (0 before the first 120 traced frames).
    float shadowRayMs() const;
    // Ray-traced shadow numbers (where khy rays start, reach), changed in place.
    ShadowRaySettings& shadowRaySettings() { return m_shadowRaySettings; }
    // Contact shadows (ENG-F16, khy/ContactShadows.h): short sun shadows from
    // the frame's depth where things touch; any GPU, one view. On by default:
    // the graphics setting "contactShadows" or KHY_CONTACT_SHADOWS=0/1.
    void setContactShadows(bool on);
    // Cached far shadow cascade (PF8): the farthest sun-shadow cascade is drawn every `frames` frames (1 = every frame),
    // and at once when the sun turns, the camera moves past a tenth of its reach, or the views change. The graphics
    // setting "shadowCacheFrames" or KHY_SHADOW_CACHE=n.
    void setShadowCacheFrames(int frames);
    // PF6: the far sun cascades' casters this many levels of detail coarser (0..2; the cascade before them one less), the graphics setting "shadowLodBias" or
    // KHY_SHADOW_LOD_BIAS=n.
    void setShadowLodBias(int levels);
    // How many shadow cascade detail levels are dropped (setShadowLodBias).
    int shadowLodBias() const { return m_shadowLodBias; }
    // Hair shadow detail (PF6, HairRenderer::shadowLod): 0 Full, 1 Balanced, 2 Fast (default). The graphics
    // setting "hairShadowDetail".
    void setHairShadowDetail(int detail) { m_hairShadowDetail = detail < 0 ? 0 : (detail > 2 ? 2 : detail); }
    // Hair in the sun's shadow: 0 none, 1 guide strands only, 2 every hair (setHairShadowDetail).
    int hairShadowDetail() const { return m_hairShadowDetail; }
    // G895: how every hair in this app is drawn far away (strands, then cards, then a shell). Each HairRenderer follows it
    // unless its own HairRenderer::setDrawLod was called; the editor's Hair panel "Far away (all hair)" sets it.
    void setHairDrawLod(const HairDrawLod& lod) {
        m_hairDrawLod = lod;
        ++m_hairDrawLodVersion;
    }
    // The app-wide far-away hair settings (setHairDrawLod).
    const HairDrawLod& hairDrawLod() const { return m_hairDrawLod; }
    // Counts setHairDrawLod calls, so a HairRenderer sees a change with one compare.
    uint64_t hairDrawLodVersion() const { return m_hairDrawLodVersion; }
    // What hair drew into the sun cascades (HairRenderer::drawShadow): strands and segments, and the segments every
    // strand and point would have been. The last frame's, for the editor's Hair panel and tests.
    struct HairShadowCount {
        uint64_t strands = 0, segments = 0, fullSegments = 0;
    };
    // The last frame's count (whole once the sun shadow pass ends).
    const HairShadowCount& hairShadowLastFrame() const { return m_hairShadowLast; }
    // Adds one cascade's hair to this frame's count (HairRenderer::drawShadow).
    void countHairShadow(uint64_t strands, uint64_t segments, uint64_t fullSegments) {
        m_hairShadowNow.strands += strands;
        m_hairShadowNow.segments += segments;
        m_hairShadowNow.fullSegments += fullSegments;
    }
    // Sun-shadow cascades drawn last frame (the far one skipped while cached), for the benchmark and tests.
    uint32_t shadowCascadesDrawn() const { return m_shadowCascadesDrawn; }
    // KHY_SHADOW_SPLIT=1 (profiling): a GPU zone round one kind of shadow caster ("hair", "mesh") in the cascade or face
    // being drawn, "gpu: shadow c<cascade> <type>". beginShadowSplit returns -1 (nothing timed) when the switch is off;
    // pass what it returned to endShadowSplit.
    int beginShadowSplit(const ShadowRenderContext& ctx, const char* type);
    // Ends the GPU timing zone beginShadowSplit opened.
    void endSceneSplit(int zone);
    int beginSceneSplitNamed(const std::string& zone); // the same for a part inside a module ("scene Scripts: terrain"); -1 when the switch is off
    int beginSceneSplit(const char* prefix, const Module* m); // same switch: "gpu: scene <module>" round a module's main-pass draw (endShadowSplit ends it)
    // Ends the GPU timing zone beginSceneSplit opened.
    void endShadowSplit(int zone);
    // Light probes (ENG-F15, khy/LightProbes.h): the light from all around
    // baked into a box of points, used in place of the sky's ambient inside
    // it (rooms lose the sky's blue, sunlit walls bounce their colour).
    // bakeLightProbes traces through the static collision of the
    // RigidBodies module, a few milliseconds a frame (the old probes stay
    // until it is done); setLightProbes uses a baked or loaded grid (an
    // empty one: none). KHY_LIGHT_PROBES=0 hides them.
    bool bakeLightProbes(const ProbeBakeSettings& settings);
    // Bakes again by itself, with these settings, once what the probes see
    // (models placed, the sun, lamps, static bodies) has changed and then
    // held still for a second. Off: bake only when asked.
    void setLightProbeAutoBake(bool on, const ProbeBakeSettings& settings = {});
    // Whether light probes bake again by themselves after the scene changes.
    bool lightProbeAutoBake() const { return m_probeAuto; }
    // Uses this baked or loaded probe grid (an empty grid: no probes).
    void setLightProbes(LightProbeGrid grid);
    // The probe grid in use (empty when none).
    const LightProbeGrid& lightProbes() const { return m_lightProbeGrid; }
    // Live light probes (ENG-F01, docs/RENDERING_PRINCIPLES.md "Live light
    // probes"): the grid keeps relighting itself, a slice of probes a frame
    // (about `budgetMs` of one core; a fixed count under the test harness),
    // each moving a step towards the light it sees now (`keep` of the old
    // light stays: 0.85 settles in about 15 sweeps), with the bounce from the
    // grid itself. The sun, lamps and sky are read every frame; models and
    // static bodies are gathered again when they have moved and held still
    // half a second. A sun going down, a lamp switched on, a door opened:
    // the light off screen follows in a second or two. Needs a grid (bake or
    // load one); settings as the bake's (rays, albedo; the box is the grid's).
    //
    // instant (docs/RENDERING_PRINCIPLES.md "Instant bounce", khy/ProbeTransfer.h): the whole grid
    // relit every frame from what its rays saw once (built over the first frames, `budgetMs` a
    // frame, and again once the level has moved and held still): a light change shows in the
    // next frame. The player's setting "instantBounce" off falls back to the slices.
    void setLightProbesLive(bool on, const ProbeBakeSettings& settings = {}, float keep = 0.85f, float budgetMs = 2.0f, bool instant = false);
    // The player's "Instant bounce light" setting (graphics.instantBounce): whether a game's instant probes may run.
    void setInstantBounce(bool allowed);
    // The player's Instant bounce light setting: whether instant probes may run.
    bool instantBounceAllowed() const { return m_instantBounceAllowed; }
    // Instant bounce running now (asked for, allowed, and built for this grid).
    bool lightProbesInstant() const;
    // probes.info(): the last full relight (ms of the main thread), surface patches, how far a (re)build is (0..1, 1 = none).
    float instantProbeMs() const;
    // Surface patches the instant probes relight from.
    size_t instantProbePatches() const;
    // How far the instant probes' (re)build is, 0..1 (1 = done or none).
    float instantProbeBuild() const;
    // Lit shaders use the probes (true, the default; KHY_LIGHT_PROBES=0 starts with false) or the sky's
    // ambient as if there were none: to compare the two on one scene. The probes stay baked.
    void setLightProbesShown(bool on) { m_lightProbesOn = on; }
    // Probe visibility (ENG-F01, DDGI's depth test; docs/RENDERING_PRINCIPLES.md "Probe visibility"):
    // on, each probe's light reaches only what its rays could see, so it no longer leaks through
    // walls (bakes and live bounces weigh probes the same way). The graphics setting
    // "probeVisibility", Lua probes.visibility(on); KHY_PROBE_VISIBILITY=0/1 overrides both.
    void setLightProbeVisibility(bool on);
    // Whether each probe lights only what its rays could see (no light through walls).
    bool lightProbeVisibility() const { return m_probeVisibility; }
    // How much glowing materials (ModelMaterial::emissive) light the probes: the game's scale (Lua
    // probes.glow(scale)) times the player's (the graphics setting "glowLight", 0..1). 0: glow lights nothing.
    void setGlowLight(float gameScale, float playerScale);
    // How much glowing materials light the probes: the game's scale times the player's.
    float glowLight() const { return m_glowLightGame * m_glowLightPlayer; }
    // The game's glow-light scale (Lua probes.glow).
    float glowLightGame() const { return m_glowLightGame; }
    // The player's glow-light setting, 0..1.
    float glowLightPlayer() const { return m_glowLightPlayer; }
    // Volumetric clouds (SkyLife::cloudVolume): starts making their noise on a worker thread
    // (about half a second of CPU), so it is ready when the first frame wants them. Lua's
    // sky.cloudVolume(> 0) calls it while the script loads; harmless to call again. Until the
    // noise is ready the flat cloud layer stands in (under KHY_FIXED_DT the first frame waits
    // for it instead, so pictures repeat). On the GL tier, which has no cloud pass, it makes
    // nothing and says so once (task 205).
    void prepareVolumetricClouds();
    // Whether lit shaders use the probes (false: the sky's ambient, for comparing).
    bool lightProbesShown() const { return m_lightProbesOn; }
    // True while live light probes keep relighting the grid.
    bool lightProbesLive() const { return m_liveProbes != nullptr; }
    // Full sweeps of the grid since live probes came on (0 when off).
    uint64_t liveProbeSweeps() const;
    // The live probes' worker: its last slice's slowest probe, and how long the frame last waited for it to stop (ms).
    float liveProbeSlowestMs() const;
    // How long the frame last waited for the live-probe worker to stop, ms.
    float liveProbeWaitMs() const;
    // 0..1 while a bake runs, -1 when none is.
    float lightProbeBakeProgress() const;
    // The static scene's box, for a bake without one: what the level's
    // static bodies cover, without ground planes wider than 100 m.
    bool staticSceneBounds(glm::vec3& min, glm::vec3& max) const;
    // What colour the bodies a module made are, so a bake bounces it (a red
    // wall lights its surroundings red; others reflect ProbeBakeSettings::albedo).
    // Asked once when a bake starts; `fill(map)` adds body id -> albedo. An
    // empty function removes the owner's source.
    using ProbeAlbedoSource = std::function<void(std::unordered_map<uint32_t, glm::vec3>&)>;
    // Tells a light bake what colour the bodies of `owner` are; an empty function removes it.
    void setProbeAlbedoSource(const void* owner, ProbeAlbedoSource fill);
    // Replays (ENG-F54, docs/DETERMINISM.md "Replays"). Every session is
    // recorded (its seed, each frame's time step and the input; a few
    // hundred KB an hour) unless turned off; saveReplay writes it. A replay
    // plays from the start of a run: call playReplay before run() (or set
    // KHY_REPLAY=file in developer builds); the game then runs the recorded
    // frames with the recorded input, and the player takes over at the end.
    bool playReplay(const std::string& path, std::string* error = nullptr);
    // Writes the session recorded so far to a replay file; false when it can't.
    bool saveReplay(const std::string& path) const;
    // The session recorded so far, as a replay file's text (what
    // saveReplay writes): to send to a verified board (khy/server/RunSender.h).
    std::string replayText() const;
    // Turns recording this session for a replay on or off (on by default).
    void setRecordReplay(bool on);
    // True while a replay plays.
    bool replaying() const;
    // An input tape (a replay, or KHY_INPUT_PLAYBACK) is playing / one is
    // being recorded; recordInputEvent adds input that isn't an SDL event
    // (pad changes, ENG-F54) to what is being recorded, at this frame.
    bool inputTapePlaying() const;
    // True while an input tape is being recorded.
    bool inputTapeRecording() const;
    // Adds input that is not an SDL event (pad changes) to what is being recorded, at this frame.
    void recordInputEvent(const SDL_Event& e);
    uint64_t replayFrame() const; // frames run so far this session
    // Seconds since the start, this frame: real time live, the recorded time
    // in a replay (docs/DETERMINISM.md). For effects that only need to look
    // alive (a camera shake, a blinking hint), use it instead of a clock.
    float frameTime() const { return m_now; }
    // The same in double precision, for a clock a session keeps for hours
    // (NetModule's): the sum of the frames' time steps so far.
    double replayTime() const;
    // Data a module needs to play a session again that isn't input
    // (docs/DETERMINISM.md "Online games"): NetModule records what arrived
    // over the network, so a replay of an online game plays back without
    // the other players. `stream` is a key like a claim's ("net").
    //   recordingReplayData()      a replay is being recorded
    //   recordReplayData(s, line)  adds a line (no line breaks) at this frame
    //   replayHasData(s)           the replay being played has lines of s
    //   replayData(s)              its next line made on this frame or
    //                              before, or nullptr (none due yet, or none left)
    //   takeReplayData(s)          moves past it (and records it again
    //                              when this session is recorded too)
    [[nodiscard]] bool recordingReplayData() const;
    // Adds a line (no line breaks) to stream `stream` of the replay at this frame.
    void recordReplayData(const std::string& stream, const std::string& line);
    // True when the replay being played has lines of `stream`.
    bool replayHasData(const std::string& stream) const;
    // The replay's next line of `stream` due on this frame or before, or nullptr.
    const std::string* replayData(const std::string& stream) const;
    // Moves past the line replayData returned (recording it again if this session is recorded).
    void takeReplayData(const std::string& stream);
    // Where a replay being played first came out different from the
    // recording (a module's stateHash at a check tick), or null while it
    // matches. Logged once as an error when it happens.
    struct ReplayDivergence {
        uint64_t tick = 0;
        std::string module;
        uint64_t recorded = 0, replayed = 0;
    };
    // Where a replay stopped matching the recording, or null when it has not.
    const ReplayDivergence* replayDivergence() const;
    // The run's result, for verifying it later (docs/DETERMINISM.md
    // "Verifying a run"): "score" "1234", "lap" "61.402". Recorded into the
    // replay. When a replay is verified, the game must make the same claim at
    // the same frame, or the claim is rejected. Lua: replay.claim(key,
    // value). false for a bad key (1-32 of a-z 0-9 _ - .), a value longer
    // than Replay::kMaxClaimValue or with a line break, or too many claims.
    bool claimReplay(const std::string& key, const std::string& value);
    // ENG-F14: "fsr1" (default) or "bilinear" below render scale 1, sharpness
    // 0 (most) to 2 (none). KHY_UPSCALER=fsr1|bilinear wins.
    void setUpscaler(const std::string& name, float sharpness);
    // Whether contact shadows are on.
    bool contactShadows() const { return m_contactShadowsOn; }
    // The player's weather settings (ENG-F81): how much rain, snow, wet ground and cloud is drawn.
    WeatherQuality& weatherQuality() { return m_weatherQuality; }
    // Texture streaming (ENG-F61): models' textures load their small mips first and the
    // rest as the screen wants them (khy/TextureStreaming.h).
    TextureStreamer& textureStreamer() { return *m_textureStreamer; }
    // The player's sky settings: star twinkle, cloud detail, cloud shadows (khy/Sky.h SkyQuality).
    SkyQuality& skyQuality() { return m_skyQuality; }
    // The player's virtual texturing settings (ENG-F09, khy/VirtualTexture.h): on or off, and the page cache's size.
    VirtualTextureQuality& virtualTextureQuality() { return m_virtualTextureQuality; }
    // Contact shadow numbers (length, steps, thickness, reach), changed in place.
    ContactShadowSettings& contactShadowSettings() { return m_contactShadowSettings; }
    // Contact shadows marched for half the pixels a frame (PF10): the graphics setting "contactHalfRate"; KHY_CONTACT_HALF=0 or 1 wins over it.
    void setContactHalfRate(bool on) { if (!m_contactHalfEnv) m_contactShadowSettings.halfRate = on; }
    // Temporal anti-aliasing numbers (history blend, clip spread), changed in place.
    TaaSettings& taaSettings() { return m_taaSettings; }
    // Whether volumetric fog is on.
    bool volumetricFog() const { return m_volumetricFogOn; }
    // Volumetric fog numbers (the grid's near and far distance), changed in place.
    VolumetricFogSettings& volumetricFogSettings() { return m_volumetricFogSettings; }
    // Set 3's layout for see-through surfaces that trace refracted rays
    // (RenderContext::refractionRays); made on first use, ray-query devices only.
    const rhi::BindGroupLayout& refractionRayLayout();
    // Reflection numbers (roughest surface reflected, reach, steps), changed in place.
    ReflectionSettings& reflectionSettings() { return m_reflectionSettings; }
    // The shadow map sampler's descriptor SET LAYOUT (not the set
    // itself -- that's bound automatically via RenderContext, see
    // Module.h) -- needed by any module drawing through cube.frag at
    // pipeline-creation time, since that pipeline's layout must
    // declare a compatible set 1 whether or not that module's own
    // geometry casts a shadow.
    // On the GL tier it is the GL frame's own set 1 (Vulkan's is never made there).
    const rhi::BindGroupLayout& shadowMapLayout() const;
    // The passes a module's pipelines draw in, as the RHI names them (docs/plans/rhi.md R2):
    // the scene (lit geometry) and the shadow map's.
    rhi::RenderPassRef scenePass() const;
    // The shadow map's pass, for pipelines that draw into it.
    rhi::RenderPassRef shadowPass() const;
    // The pass the UI and 2D overlays draw in (the screen image); empty on the GL tier.
    rhi::RenderPassRef overlayPass() const;
    // The ShadowMap instance itself — needed by real shadow-casting
    // modules (see CubeModule) at pipeline-creation time, to get its
    // render pass (shadowMap().renderPass()) for their own shadow
    // pipeline.
    ShadowMap& shadowMap();
    // Set 2's own layout -- needed by any module drawing through
    // cube.frag at pipeline-creation time, same reasoning as
    // shadowMapSetLayout() above.
    const rhi::BindGroupLayout& materialTextureLayout() const { return *m_materialTextureLayout; }
    // The default (1x1 white) texture's own descriptor set -- what
    // every object without a real texture of its own binds. Modules
    // with a real texture (see CubeModule) create and bind their own
    // separate descriptor set using the same materialTextureSetLayout()
    // instead of this one.
    rhi::BindGroup defaultTextureGroup() const { return m_defaultTextureGroup; }
    // The bind group that gives lit pipelines the shadow map.
    rhi::BindGroup shadowMapGroup() const { return m_shadowMapGroup; }
    // The engine-wide image cache: loads an image file once (decode + mip
    // chain) and returns a descriptor set for materialTextureSetLayout().
    // Every module asking for the same path shares one GPU copy — a Synty
    // atlas is 2048x2048 (21 MB with mips), and loading it per module both
    // doubled memory and cost ~200 ms per extra load. {0} if the
    // file can't be loaded (logged once).
    rhi::BindGroup textureSet(const std::string& path);
    // The same cache's Texture, for modules that build their own
    // descriptor sets (khy::ModelModule's material maps); nullptr when
    // the file can't be loaded. linearData: a data map (normals,
    // roughness), cached apart from the colour copy (Texture::LinearData).
    const Texture* cachedTexture(const std::string& path, bool linearData = false);
    // The 1x1 white texture behind defaultTextureDescriptorSet().
    const Texture& defaultWhiteTexture() const { return *m_defaultWhiteTexture; }

    // --- Debug pause/step ---
    // Freezes simulation (fixedUpdate/update stop advancing) while still
    // rendering every frame, so the same, stable frame keeps presenting
    // for as long as you like — the point being to give an external
    // capture tool (RenderDoc, a Vulkan profiling layer, or just staring
    // at validation-layer output) a frame that isn't changing out from
    // under you. Rendering itself is never paused: a frozen frame still
    // needs to actually get drawn and presented to be inspectable at all.
    // Set every frame by UI modules (RmlUi's UiModule) while the mouse is
    // over, or dragging, one of their elements — so gameplay/camera
    // modules don't also react to a click meant for a button. ImGui has
    // its own equivalent (gui::wantCaptureMouse()); check both.
    void setUiCapturesMouse(bool captured) { m_uiCapturesMouse = captured; }

    // 0 = unlimited. Sleeps at the end of each frame to hold this rate —
    // saves power/heat on laptops and handhelds; combine with VSync off.
    void setFrameRateLimit(float fps) { m_frameRateLimit = fps; }
    // true: no background cap while the window isn't in front (the editor while its assistant measures the game).
    void setKeepFullSpeed(bool keep) { m_keepFullSpeed = keep; }
    // The frame rate cap, 0 = unlimited.
    float frameRateLimit() const { return m_frameRateLimit; }

    // Set while a full-screen, fully opaque UI (pause menu, marketplace,
    // settings) hides the whole 3D view: the shadow pass, prepass() and
    // render() are skipped, so the frame costs only the clear and the
    // overlay/UI. Simulation (update, fixedUpdate, compute) keeps running.
    // Anything partly see-through must leave this off.
    // docs/RENDERING_PRINCIPLES.md §9, issue #40.
    void setSceneCovered(bool covered) { m_sceneCovered = covered; }
    // True while a fully opaque UI covers the 3D view, so its passes are skipped (setSceneCovered).
    bool sceneCovered() const { return m_sceneCovered; }

    // The resource governor's budget (khy/ResourceGovernor.h). Starts
    // governed from default settings (KHY_USE_EVERYTHING=1 lifts it);
    // SettingsModule replaces it from the player's settings. Modules read
    // workerThreads when they start; the frame caps apply every frame,
    // with backgroundFrameRate while the window is unfocused or minimized.
    void setResourceBudget(const ResourceBudget& budget);
    // The worker threads and frame caps in use.
    const ResourceBudget& resourceBudget() const { return m_budget; }
    // The cap the last frame actually used (0 = none).
    float effectiveFrameRateLimit() const { return m_effectiveLimit; }
    // Dynamic resolution (khy/DynamicResolution.h, task 148b): the 3D view is drawn with fewer pixels while the GPU frame
    // runs longer than the frame budget and with more again when there is room, between 0.6 and the render scale of the
    // budget. The budget is the frame limit, or the refresh interval of the window's monitor with vsync on; with neither
    // (uncapped, as the benchmarks run) nothing changes. Off by default; the player's "Keep the frame rate" setting and
    // KHY_DYNRES=1 (0 forces off) turn it on at start, a game can ask for it here.
    // The profiler's "gpu: <pass>" zone for a name (made on first use): a module splits its own GPU time with
    // `Renderer::GpuZone zone(renderer(), app.gpuZoneId("models: depth prepass"))`; it shows in the benchmark report's gpu_passes.
    uint32_t gpuZoneId(const char* pass);
    void setDynamicResolution(bool on); // turns Keep the frame rate on or off
    bool dynamicResolution() const { return m_dynamicResolution; } // Keep the frame rate (dynamic resolution) is on

    // The hardware target this device runs as (khy/HardwareTarget.h),
    // chosen once at startup: KHY_TARGET, the build's KHY_DEFAULT_TARGET,
    // or the recognised device. Its settings are the defaults a missing
    // settings.json key falls back to.
    const HardwareTarget& hardwareTarget() const { return *m_target.target; }
    // The default settings for this machine's hardware target, with the game's own game.json "settings" over them.
    EngineSettings targetDefaultSettings() const;
    // What this machine is (khy/DeviceProfile.h): the GPU name (known once Vulkan is up), cores and RAM, and the hardware target's name.
    DeviceInfo deviceInfo() const;
    // A sentence for the player when this start was a reset or a crash-loop safe start (khy/CrashGuard.h); "" on a normal start.
    // The shell shows it once at the top of the title screen and the log has it.
    const std::string& safeStartNotice() const { return m_safeStartNotice; }

    // What kind of screen the menus are made for (khy/UiProfile.h): phone,
    // desktop or console, from the hardware target or KHY_UI_PROFILE.
    UiProfile uiProfile() const { return m_uiProfile; }
    // Lays the menus out for another kind of screen from now on (the editor's UI tab previews a phone or a TV with it):
    // the body classes and the safe margin follow on the next frame.
    void setUiProfile(UiProfile profile) { m_uiProfile = profile; }
    // The part of the drawn frame (renderer extent, pixels) that menus and
    // HUDs keep to: the system's safe area (notch, rounded corners, status
    // and navigation bars) plus the profile's standard margin. RmlUi and
    // the ImGui panels both lay out inside it, so nothing is cut off at
    // the screen's edges.
    // With a game area (setGameArea), the same inside that area.
    ScreenRect uiSafeRect() const;
    // The part of the window the game is shown in, in the frame's pixels:
    // the live editor sets it to its scene view, between its panels. The 3D
    // picture renders there at that size (Renderer::setDisplayRect, from the
    // next frame) and the game's menus and HUDs keep inside it (uiSafeRect).
    // nullopt (the default) = the whole window. The GL tier still draws the
    // whole window. Mouse positions the game reads stay window positions:
    // gameArea() turns them into the picture's.
    void setGameArea(std::optional<ScreenRect> area) { m_gameArea = area; }
    // Where in the window the game's picture goes; nullopt = the whole window.
    const std::optional<ScreenRect>& gameArea() const { return m_gameArea; }

    // Events some module must see before every other one: on-screen touch
    // controls take the fingers on them, so a thumb on the stick is not
    // also a click or a camera drag in the game. `claim` returns true for
    // an event it has handled; then no module (and not the developer UI)
    // sees it. Returns an id for removeEventClaim().
    using EventClaim = std::function<bool(const InputEvent&)>;
    // Lets a module claim input events before every other module; returns an id for removeEventClaim.
    int addEventClaim(EventClaim claim);
    // Takes a claim away.
    void removeEventClaim(int id);
    // From inside a claim: hands the event being claimed to the developer UI (ImGui) as well, for a claim that takes the event
    // but whose tools still need to see it (the editor's handles read the mouse through it).
    void feedTools();
    // From inside onInput: lets `devices` (the list of keyboards, mice and pads, khy/InputDevices.h) see the event being handled.
    void feedInputDevices(InputDevices& devices);

    // The ImGui developer overlay (Performance, Physics, Camera panels...): engine side only.
    DebugUi& debugUi() { return *m_debugUi; }
    // The developer panels (F1) shown or hidden, for games: the same switch as debugUi().setVisible.
    bool panelsVisible() const;
    // Shows or hides the developer panels (the same switch as F1).
    void setPanelsVisible(bool visible);
    // The frame-rate box: 0 off, 1 frames a second, 2 with the frame time.
    void setFpsCounter(int mode);
    // This machine for a report: OS, CPU, RAM and the GPU drawing (collectSystemInfo).
    std::vector<BenchmarkReport::KeyValue> systemInfo();
    // True when the GPU traces rays in hardware (ray query).
    bool rayQuery();
    // What this computer can run, for the settings menu (G149: rows and choices it lacks are greyed out with why).
    // Without a renderer (headless) nothing is checked but the CPU.
    MachineCaps machineCaps();
    // True when the mouse is over a panel or menu, so the game should ignore clicks.
    bool uiCapturesMouse() const { return m_uiCapturesMouse; }
    // The developer panels (the debug UI) want the mouse: a game does not take a click they are using.
    bool toolsCaptureMouse() const;
    // A tool text field has the keyboard (the search box of a panel): skip hotkeys while it does.
    bool toolsWantText() const;
    // The editor or a tool panel has a popup, menu or text field open: Escape closes that, so the game leaves it alone
    // (the pause menu opened under the editor's "name your game" box).
    bool toolsWantEscape() const;
    // Saves the next frame the window shows as a PNG at `path` (the live link and other tools, task 227):
    // `done` runs on the main thread once the file is written (ok) or could not be (the reason).
    // The first one makes the swapchain readable (a rebuild, a frame or two later). False, and `done` not called,
    // when there is no renderer.
    bool saveScreenshot(const std::string& path, std::function<void(bool ok, const std::string& error)> done = {});
    // Records what the window shows, with the game's sound, to an AV1 WebM at `path` (a trailer, a cutscene) until
    // stopVideoRecording() (or the program ends): one picture each 1/fps of game time, so with KHY_FIXED_DT=fps every
    // frame is one picture and a slow PC still makes a smooth film. Lua video.record, ./khy record and KHY_VIDEO_RECORD
    // use it. False with why when it can't (no recording in this build, one already going, no renderer).
    bool startVideoRecording(const std::string& path, int fps = 30, int quality = 30, int speed = 8, std::string* error = nullptr);
    // Ends the recording and writes the file (the encoding left takes a moment). False with why.
    bool stopVideoRecording(std::string* error = nullptr);
    // True while recording; seconds recorded so far in *seconds when given.
    bool videoRecording(double* seconds = nullptr) const;
    // Makes the recording going now stop by itself after `seconds` of game time from its start.
    void setVideoRecordingLength(double seconds);

    // True while the game is paused.
    bool isPaused() const { return m_paused; }
    // While blocked, the game's modules hear no key, mouse, pad or touch event (only the editor's own modules and its panels do),
    // and what the game's actions held is let go: the editor edits, the game is left alone, as Unity's and Godot's editors only
    // give the game input in Play with its view focused (G142). The editor blocks it while open in Edit (not Ctrl+G, not F5).
    void setGameInputBlocked(bool blocked);
    // True while the editor edits: the game hears no input (G142).
    bool gameInputBlocked() const { return m_gameInputBlocked; }
    // Pauses or unpauses the simulation.
    void setPaused(bool paused) { m_paused = paused; }
    // Advances the simulation by exactly one fixed tick + one update()
    // call, then re-freezes — for stepping through frames one at a time
    // while paused. A no-op if not currently paused.
    void stepOneFrame() { if (m_paused) m_stepRequested = true; }
    // Slow motion (below 1) or fast forward (above 1): game time runs at
    // this times wall-clock time. There are as many fixed ticks per
    // second as ever, each one a step of fixedDt x scale (so slow motion
    // stays smooth, and a shorter step is only more stable; keep fast
    // forward modest), and update() gets dt x scale. Real time for a
    // camera or UI: dt / timeScale(). A replay of a hit in slow motion
    // shows FEMFX squash that lasts a few ms (games/tennis).
    void setTimeScale(float scale) { m_timeScale = scale > 0.0f ? scale : 1.0f; }
    // Game time per real second (1 normal, below 1 slow motion).
    float timeScale() const { return m_timeScale; }

    // The most fixedUpdate() ticks a single rendered frame may run to
    // catch up with wall-clock time. When the simulation can't keep up
    // (a big fracture event, a slow machine) the leftover time is
    // dropped: the world briefly runs in slow motion, but the frame rate
    // stays usable. The old cap was 8, which turned one expensive tick
    // into eight per frame — measured at 0.4 FPS in the physics bench (then physics_demo) — and
    // made the overload worse instead of absorbing it. 1 = never catch
    // up (pure slow-motion under load); 0 is treated as 1. A tick that
    // itself costs more wall time than it simulates is never followed by
    // a catch-up tick in the same frame, whatever this cap says.
    // G694: the default is 4 (real speed down to 15 fps; it was 2, which ran every game at half speed at 15 fps).
    // Per game: game.json "physics": {"catchUpSteps": 4}; per player: settings.json gameplay.catchUpSteps.
    void setMaxFixedStepsPerFrame(uint32_t steps) { m_maxFixedStepsPerFrame = steps ? steps : 1; }
    // Fixed ticks (the default: the same result every time) or the frame's own time in ticks of at most maxStep s
    // (khy/StepPlan.h, docs/TIMESTEP.md). game.json "physics": {"stepMode": "variable", "maxStep": 0.033}.
    void setStepMode(StepMode mode, float maxStep = kDefaultMaxStep) {
        m_stepMode = mode;
        m_maxStep = std::clamp(maxStep, 0.001f, 0.25f);
    }
    // Fixed (the default) or variable ticks (setStepMode).
    StepMode stepMode() const { return m_stepMode; }
    // The longest variable tick, seconds (setStepMode).
    float maxStep() const { return m_maxStep; }
    // The most fixed ticks one frame runs to catch up.
    uint32_t maxFixedStepsPerFrame() const { return m_maxFixedStepsPerFrame; }
    // Fixed ticks actually run during the most recent frame — so a stats
    // panel can show when the simulation is falling behind.
    uint32_t fixedStepsLastFrame() const { return m_fixedStepsLastFrame; }
    // UpdateContext::alpha of the current frame, for code that draws
    // outside update() (render, renderShadow).
    float fixedAlpha() const { return m_fixedAlpha; }

    // --- Per-module error isolation ---
    // See run()'s per-module try/catch: a module that throws during any
    // lifecycle call gets recorded here and is never called again for
    // the rest of this session (not even shutdown() — see run()'s
    // comment on that tradeoff). Everything else keeps running.
    const std::vector<BrokenModuleInfo>& brokenModules() const { return m_brokenModuleInfos; }

    // --- Benchmark (khy/BenchRecorder.h, docs/BENCHMARKS.md) ---
    // Started by KHY_BENCHMARK=<seconds> (tools/khy_benchmark sets it), or
    // by calling startBenchmark() before run() (a launcher without
    // environment variables, e.g. Android). The game runs as usual; run()
    // records every frame, writes the report and ends when the time is up.
    void startBenchmark(const BenchOptions& options);
    // The running benchmark, nullptr when there is none. A game may call
    // benchmark()->addEvent("wave 3") so hitches carry what it was doing.
    BenchRecorder* benchmark() { return m_bench.get(); }
    // Told when a startMeasure run is written: the report's path ("" if not written) and its summary line.
    using MeasureDoneFn = std::function<void(const std::string& reportPath, const std::string& summary)>;
    // A measured run started while the game plays (the console's "scenario run", khy/DevConsole.h): records like
    // the benchmark from the next frame (warm-up included), writes its report when the time is up and calls `done`
    // with the report's path and a one-line summary (frame, physics and GPU ms). The game keeps running unless
    // `quitWhenDone`; an uncapped run gives the frame cap and vsync back afterwards. False while a run records.
    bool startMeasure(const BenchOptions& options, bool quitWhenDone, MeasureDoneFn done);
    // True while a benchmark or measured run records.
    bool measuring() const { return m_bench != nullptr; }

private:
    // The safe area of the whole window, whatever the game area (the developer panels use it).
    ScreenRect windowSafeRect() const;
    std::vector<std::pair<int, EventClaim>> m_eventClaims;
    const SDL_Event* m_dispatching = nullptr; // the event the claims are looking at (feedInputDevices)
    const InputEvent* m_dispatchingIn = nullptr; // the same as the engine's event, when it maps to one (feedTools)
    int m_nextEventClaim = 1;
    // Sorts the modules so each starts after the ones it depends on.
    void resolveInitOrder();
    [[nodiscard]] bool startGpu();           // the constructor's choice of API: true for Vulkan (docs/plans/rhi.md R4)
    void startGlTier(bool es); // the constructor's GL branch (khy/GlFrame.h)
    void stopGlTier();         // undoes it, for the next API when GL won't start
    // Draws one frame on the GL tier.
    void drawGlFrame(float time);
    // The Vulkan renderer's frame (backends/render/vulkan/ApplicationVulkan.cpp):
    // the views, shadows, lighting and every module's draws; the times the benchmark reads.
    struct VulkanFrameTimes {
        std::chrono::steady_clock::time_point beforeBegin, afterBegin, beforeEnd, afterEnd;
        float gpuMs = 0.0f;
    };
    // Draws one frame on Vulkan and returns where its time went.
    VulkanFrameTimes drawVulkanFrame(float dt, bool advancingThisFrame);
    [[nodiscard]] bool startVulkan(const std::string& title); // the constructor's Vulkan half; false on the GL tier
    void startVulkanResources();               // shadow maps, default material, developer UI
    // Points the shadow map's descriptor set at its image (again after
    // ShadowMap::setTiles recreated it).
    void writeShadowMapDescriptor();
    // Plays the logo intro before the modules start.
    void playIntro();
    bool m_introOn = true; // setIntro
    // Puts up the load screen (logo and bar) while the modules start.
    void startLoadScreen();
    // Draws one load-screen frame; force draws even inside the 60-a-second cap.
    void drawLoadFrame(bool force);
    // Takes the start-up load screen down.
    void endLoadScreen();
    std::unique_ptr<LogoIntro> m_loadIntro; // the intro's last frame, kept as the load screen
    // The load screen's last picture drawn over the game's first frames (game.json intro.coverFrames): a room built and
    // a body posed in the first update are drawn a frame later, so frame 1 showed a bare sky and a T-pose under the
    // menu, for about a second on a slow GPU (CB software-GPU film 2026-12-07).
    std::unique_ptr<LogoIntro> m_startCover;
    int m_startCoverFrames = 0;
    // The intro's still part (from LogoIntro::kAnimated) runs on while the modules load: the load screen's clock moves
    // it on, and holdIntro() shows what is left of it after the load (Kees 2026-12-06: "load like a PlayStation game").
    bool m_introHold = false;
    // Keeps the start logo up while the game loads; it fades once the first frames are drawn.
    void holdIntro();
    // A tap that began during the intro or the load screen (it skipped the intro): the rest of that touch, mouse
    // click or key press must not reach the game (task 218-7: it left the menu stuck).
    PressTracker m_intro;
    bool m_loadMidGame = false; // showLoadScreen's, not the start's
    LoadProgress m_loadProgress;
    LoadingTips m_loadTips; // the load screen's tips (a module's, else the engine's)
    std::chrono::steady_clock::time_point m_loadLastDraw{};
    float m_loadClock = 0.0f;
    std::string m_loadTimesPath;
    // Writes the benchmark run's report (KHY_BENCHMARK); its path ("" when it could not be written) and, in
    // `summary`, BenchRecorder::summaryLine of it.
    std::string writeBenchmarkReport(std::string* summary = nullptr);
    // After init() (or mid-game for startMeasure): the module names for the per-module times, and an uncapped
    // run's cap and vsync off (the old ones kept for finishMeasure).
    void prepareBenchmark(std::vector<double> initMs);
    // A startMeasure run whose time is up: report, `done`, the cap and vsync back, the recorder gone.
    void finishMeasure();
    bool m_benchQuit = true;          // a run ends the game when done (KHY_BENCHMARK); startMeasure may say no
    bool m_benchQuitAfter = false;    // a startMeasure run that quits once its report is written (KHY_SCENARIO)
    bool m_benchStarted = false;      // run() got past init(): startMeasure prepares at once
    MeasureDoneFn m_benchDone;
    std::optional<ResourceBudget> m_benchBudgetBefore; // an uncapped startMeasure run's budget before
    bool m_benchVsyncBefore = false;
    // Runs one module call, logging which module and stage failed if it throws.
    void safeInvoke(Module* m, const char* stage, const std::function<void()>& fn);
    std::unordered_map<uint32_t, uint32_t> m_gpuZoneIds; // a module call's profiler id -> its "gpu: " zone id
    std::unordered_map<const char*, uint32_t> m_gpuPassIds; // an engine pass (a literal) -> its "gpu: " zone id

    Window m_window;
    BackendPtr<VulkanRenderer> m_renderer; // created after window, needs it for the surface
    std::unique_ptr<GlFrame> m_glFrame;   // instead of m_renderer on the GL tier
    rhi::Device* m_device = nullptr;      // gpu(): m_gpu, or m_glFrame's device
    // A saveScreenshot() request: its path, what to call when done, and frames waited.
    struct ScreenshotRequest {
        uint64_t tag = 0;
        std::string path;
        std::function<void(bool, const std::string&)> done;
        int waited = 0; // frames waited for the swapchain to turn readable
    };
    std::vector<ScreenshotRequest> m_screenshotsWanted, m_screenshotsTaken; // saveScreenshot(): asked for, then requested from the renderer
    uint64_t m_screenshotSerial = 0;
    // Writes a captured frame to the screenshot that asked for it.
    void finishScreenshot(Renderer::FrameCapture&& capture);
    // startVideoRecording(): its state (ApplicationVideo.cpp), asking for a picture when the game clock reaches the next
    // one, and handing captured pictures to the encoder.
    struct VideoRecording;
    std::unique_ptr<VideoRecording> m_videoRec; // set while recording
    // Each frame: asks the renderer for a picture when the game clock reaches the next one; stops at the set length.
    void videoRecordTick(float dt);
    // A captured picture to the encoder (made at the first picture's size).
    void finishVideoFrame(Renderer::FrameCapture&& capture);
    std::vector<uint64_t> m_glShots;      // the test harness's screenshots this frame (GL tier)
    std::unordered_map<std::string, std::unique_ptr<rhi::Texture>> m_glTextures; // materialTexture() on GL ("linear:" keys for data maps)
    std::unique_ptr<rhi::Texture> m_glWhite;
    rhi::BindGroup m_glDefaultMaterial{}; // set 3's white texture on GL
    std::array<glm::vec4, 3> m_colorRows{ glm::vec4(1, 0, 0, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 1, 0) }; // colour-blind correction
    std::unique_ptr<DebugUi> m_debugUi;
    FrameViews m_frameViews;
    Camera m_camera;
    CameraDirectorFn m_cameraDirector;
    Camera m_gameplayCamera; // m_camera before the director changed it
    std::optional<Camera> m_cameraOverride; // setCameraOverride
    bool m_overrideWithViews = false;       // setCameraOverrideWithViews
    Camera m_cameraUnderOverride;           // gameplay's camera while the override draws
    bool m_cameraSwapped = false;
    bool m_cameraDirected = false;
    Camera m_lastShownCamera; // lastShownCamera: m_camera after the director, before the editor's override
    Lighting m_lighting;
    std::optional<ToneMapper> m_toneMapperOverride; // KHY_TONEMAP
    BackendPtr<LightingBuffer> m_lightingBuffer;
    BackendPtr<ScreenGiPass> m_screenGi; // made the first time GI is on
    bool m_screenGiOn = false, m_screenGiEnv = false; // KHY_GI=1 keeps it on whatever the settings say
    ScreenGiSettings m_screenGiSettings;
    // AO-C: the noisy pass's samples (only while TAA or FSR 2 is on; otherwise the clean m_screenGiSettings run as they are).
    int m_screenGiNoisySlices = 2, m_screenGiNoisySteps = 4;
    int m_screenGiNoisyShown = -1; // last logged: 1 noisy, 0 clean fallback (logged on each change)
    BackendPtr<ReflectionPass> m_reflectionPass; // made the first time reflections are on
    BackendPtr<PathTracePass> m_pathTracePass;   // the path-traced reference view (task 68b), made the first time it is on
    Reflections m_reflections = Reflections::Off;
    std::optional<Reflections> m_reflectionsEnv; // KHY_REFLECTIONS
    // Refraction (ENG-F02 part 4): on with reflections (one view), unless
    // KHY_REFRACTIONS=0. The scene before the see-through surfaces.
    BackendPtr<BehindPass> m_behindPass;
    BackendPtr<VolumetricFogPass> m_volumetricFog; // made the first time volumetric fog is on
    VolumetricFogSettings m_volumetricFogSettings;
    bool m_volumetricFogOn = false, m_volumetricFogEnv = false; // KHY_VOLUMETRIC_FOG=1 keeps it on
    std::unique_ptr<GroundMist> m_groundMist; // made by enableGroundMist
    glm::vec3 m_groundMistFocus{0.0f};
    bool m_groundMistFocusSet = false;
    glm::vec2 m_groundMistWind{0.0f};
    bool m_groundMistWindSet = false;
    float m_groundMistAmount = 1.0f; // the player's setting
    float m_groundMistMs = 0.0f;
    bool m_groundMistFogGrid = true;
    int m_groundMistFogGridEnv = -1; // KHY_MIST_FOG_GRID: -1 unset, 0 off, 1 on
    std::optional<bool> m_cmaaEnv;                              // KHY_CMAA
    std::optional<bool> m_fxaaEnv;                              // KHY_FXAA
    std::optional<bool> m_smaaEnv;                              // KHY_SMAA
    std::optional<bool> m_taaEnv;                               // KHY_TAA
    std::optional<bool> m_dofEnv;                               // KHY_DOF
    bool m_dofOn = false;
    std::optional<bool> m_motionBlurEnv;                        // KHY_MOTION_BLUR
    bool m_motionBlurOn = false;
    bool m_motionBlurRequested = false; // what the settings asked; "reduce motion" can hold it off
    std::optional<bool> m_occlusionEnv; // KHY_OCCLUSION
    bool m_occlusionOn = false;
    std::vector<std::pair<const void*, std::function<void(const ComputeContext&)>>> m_frameCompute;
    std::vector<const void*> m_depthWanted;
    std::vector<const void*> m_behindWanted; // task 203: wantSceneBehind
    float m_heatHaze = 1.0f;
    std::optional<bool> m_bloomEnv;                             // KHY_BLOOM
    std::optional<bool> m_frameGenEnv; // KHY_FRAME_GENERATION
    BackendPtr<ShadowRayPass> m_shadowRayPass; // made the first time shadow rays are on
    BackendPtr<ContactShadowPass> m_contactShadowPass; // made the first frame contact shadows are on
    // Runs a few milliseconds of a light probe bake.
    void stepLightProbeBake();
    LightProbeGrid m_lightProbeGrid;
    BackendPtr<LightProbeTextures> m_lightProbeTextures;
    BackendPtr<CloudNoiseTextures> m_cloudNoise; // uploaded once its noise is made (prepareVolumetricClouds)
    struct CloudNoiseJob;
    std::unique_ptr<CloudNoiseJob> m_cloudNoiseJob;
    BackendPtr<CloudPass> m_cloudPass; // volumetric clouds at half resolution, blended over frames
    glm::mat4 m_cloudPrevViewProj{ 1.0f };
    bool m_cloudsFullRes = false; // KHY_CLOUDS_FULL_RES=1: the sky marches them per pixel
    struct LightProbeBake;
    std::unique_ptr<LightProbeBake> m_lightProbeBake;
    struct LiveLightProbes;
    std::unique_ptr<LiveLightProbes> m_liveProbes;
    // Relights one slice of the live light probes.
    void stepLiveLightProbes(float dt);
    void joinLiveLightProbes(); // the worker's relit probes, if it ran (before physics steps, at quit)
    // reuse: the models of the last gather (their BVHs and colours) serve again (live probes'
    // re-gathers after things moved); a new bake gathers afresh.
    void probeGeometry(ProbeScene& scene, size_t* triangles = nullptr, bool reuse = false);
    std::shared_ptr<class ProbeMeshScene> m_probeMeshes; // the last gather's
    // Adds the sun, lamps and sky to what the probes see.
    void probeLights(ProbeScene& scene) const;
    SkySH m_bakeSky; // the sky's ambient this frame, for bakes
    std::vector<std::pair<const void*, ProbeAlbedoSource>> m_probeAlbedoSources;
    bool m_lightProbesOn = true;
    bool m_probeVisibility = true;
    bool m_instantBounceAllowed = true;
    std::optional<bool> m_probeVisibilityEnv; // KHY_PROBE_VISIBILITY
    float m_glowLightGame = 1.0f, m_glowLightPlayer = 1.0f;
    bool m_probeAuto = false;
    ProbeBakeSettings m_probeAutoSettings;
    uint64_t m_probeBakedScene = 0;  // the scene's signature when the last bake started
    uint64_t m_probeSeenScene = 0;   // and at the last look
    float m_probeLookIn = 0.0f, m_probeStillFor = 0.0f;
    // A number that changes when what the probes see changes (models, bodies, lights).
    uint64_t probeSceneSignature(bool withLights = true) const;
    // Starts a bake once the scene has changed and held still (setLightProbeAutoBake).
    void autoBakeLightProbes(float dt);
    bool m_contactShadowsOn = true;
    WeatherQuality m_weatherQuality;
    SkyQuality m_skyQuality;
    VirtualTextureQuality m_virtualTextureQuality;
    std::optional<bool> m_contactShadowsEnv; // KHY_CONTACT_SHADOWS
    // KHY_CONTACT_HALF was set: it wins over the setting.
    bool m_contactHalfEnv = false;
    // PF8: the far cascade as last drawn, per view (its light matrix, the sphere it covered, the sun's direction).
    struct FarCascade {
        std::array<glm::mat4, kMaxViews> lightViewProj{};
        std::array<glm::vec4, kMaxViews> sphere{};
        glm::vec3 lightDir{ 0.0f };
        uint32_t views = 0, age = 0;
        bool valid = false;
    } m_farCascade;
    int m_shadowCacheFrames = 4; // EngineSettings' default
    int m_shadowLodBias = 2;     // EngineSettings' default
    std::optional<int> m_shadowLodBiasEnv; // KHY_SHADOW_LOD_BIAS wins over the setting
    int m_hairShadowDetail = 2;  // EngineSettings' default
    // G895: setHairDrawLod's settings.
    HairDrawLod m_hairDrawLod;
    // Counts setHairDrawLod calls (hairDrawLodVersion).
    uint64_t m_hairDrawLodVersion = 0;
    HairShadowCount m_hairShadowNow, m_hairShadowLast;
    std::optional<int> m_shadowCacheEnv; // KHY_SHADOW_CACHE
    uint32_t m_shadowCascadesDrawn = 0;
    std::unordered_map<std::string, uint32_t> m_shadowSplitIds; // "shadow c1 Models" -> its "gpu: " zone id
    bool m_sceneSplitPasses = false; // KHY_SCENE_SPLIT_PASSES=1 with KHY_SHADOW_SPLIT=1: the scene pass closed around each module's zone (tile GPUs)
    bool m_shadowSplit = false; // KHY_SHADOW_SPLIT=1: a GPU zone per module and cascade in the sun shadow pass
    std::string m_upscalerEnv;               // KHY_UPSCALER
    ContactShadowSettings m_contactShadowSettings;
    BackendPtr<ClusterLightPass> m_clusterLights; // made the first time there are many lights (ENG-F08)
    // Decals (ENG-F12): every one placed, their textures, their per-cell lists and per frame their records.
    DecalSet m_decals;
    BackendPtr<DecalTextures> m_decalTextures; // made by the first placeDecal (or prepareDecals)
    BackendPtr<ClusterLightPass> m_decalCells;
    BackendPtr<Buffer> m_decalBuffers[Renderer::kMaxFramesInFlight];
    std::vector<GpuDecal> m_decalRecords;
    std::vector<glm::vec4> m_decalSpheres;
    float m_now = 0.0f; // seconds since the start, this frame (decals fade by it)
    BackendPtr<rhi::VulkanCommandList> m_commandList; // the frame's command buffer as the RHI sees it (RenderContext::list)
    BackendPtr<rhi::VulkanGpuDevice> m_gpu; // gpu(), made with the renderer
    bool m_clustersOff = false;                         // KHY_CLUSTERS=0
    ClusterGrid m_clusterGrid;                          // KHY_CLUSTER_GRID (many lights and decals share it)
    ShadowRays m_shadowRays = ShadowRays::Off;
    std::optional<ShadowRays> m_shadowRaysEnv; // KHY_SHADOW_RAYS
    std::optional<bool> m_shadowRaysSoftwareEnv;  // KHY_SHADOW_RAYS=khy_software / classic_software
    bool m_raysSoftware = false;                  // RayScene and ShadowRayPass are the software kind (ENG-F86)
    // Throws the ray scene away so it is rebuilt (after a mode change).
    void resetRayScene();
    ShadowRaySettings m_shadowRaySettings;
    bool m_taaOn = false;
    TaaSettings m_taaSettings;
    uint32_t m_taaFrame = 0; // which sub-pixel offset this frame draws with
    void updateSceneDepthReadable(); // kept when GI, reflections or TAA read it
    std::unique_ptr<rhi::BindGroupLayout> m_refractionRayLayout; // m_refractionRays' layout, borrowed
    BackendPtr<RefractionRays> m_refractionRays; // made the first time refraction traces rays
    // This frame's khy::RayScene from what is drawn (KHY and classic ray tracing), into rays; once a frame.
    void buildRayScene(rhi::CommandList& list, const glm::mat4& view, const SkyEnvironment* sky, ReflectionRays& rays);
    bool m_refractionsOff = false;
    ReflectionSettings m_reflectionSettings;
    BackendPtr<RayScene> m_rayScene;    // KHY ray tracing's stand-ins, made the first time they're traced
    std::vector<RayMaterial> m_rayMaterials; // how each instance looks to a ray, this frame
    bool m_recordRays = false;
    // One mesh drawn this frame that rays should see, and where.
    struct RayDraw { DynamicMeshRenderer* mesh; glm::mat4 model; };
    std::vector<RayDraw> m_rayDraws; // this frame's (recordRayDraw)
    // Their geometry: KHY a box per mesh (by its upload version), classic per mesh and frame slot.
    struct MeshRay { uint32_t geometry = 0; uint64_t version = 0; const void* vertices = nullptr; const void* indices = nullptr; };
    std::optional<uint32_t> m_meshBox; // one unit box in the ray scene, scaled to each big mesh
    std::unordered_map<const DynamicMeshRenderer*, MeshRay> m_meshTriangles[2];
    // Puts this frame's recorded meshes into the ray scene (triangles for classic, boxes for khy).
    void addMeshesToRayScene(bool classic, rhi::CommandList& list, uint32_t frame);
    std::vector<View> m_views;
    std::vector<int> m_windowsToClose; // closeWindow: removed before the next frame draws (drawVulkanFrame)
    std::optional<ScreenRect> m_gameArea;
    EyeViewsFn m_eyeViews;
    // Views after the first: each its own lighting block (camera position
    // and view-projection differ per view).
    std::vector<BackendPtr<LightingBuffer>> m_viewLighting;
    // Draws m_lighting.sky; made the first time a sky is switched on.
    std::unique_ptr<SkyRenderer> m_skyRenderer;
    std::unique_ptr<Mood> m_mood;
    std::string m_moodOverride; // KHY_MOOD
    // setMood (the game) and pickMood (a tool): khy::moodToLoad decides.
    [[nodiscard]] bool loadMoodFor(const std::string& nameOrPath, MoodAsker from, std::string* error);
    // Real shadow mapping infrastructure -- see khy::ShadowMap's own
    // class comment for the full scope (single directional light, one
    // shadow-casting pass, no PCF/soft shadows yet). The descriptor set
    // layout/pool/set here are for the shadow map *sampler* specifically
    // (set 1 in cube.frag) -- a separate, small piece of Vulkan state
    // from ShadowMap's own render pass/framebuffer, owned here rather
    // than inside ShadowMap itself because every pipeline that shares
    // cube.frag (CubeModule, PhysicsModule, DestructionModule) needs
    // this same layout at pipeline-creation time, before any of them
    // necessarily has a live ShadowMap reference yet.
    BackendPtr<VulkanShadowMap> m_shadowMap;
    // Point-light shadows: six faces per shadow-casting point light (ShadowMap::pointFaceViewProj).
    BackendPtr<VulkanShadowMap> m_pointShadowMap;
    std::unique_ptr<rhi::BindGroupLayout> m_shadowMapLayout; // set 1, made by m_gpu (R1g)
    rhi::BindGroup m_shadowMapGroup{};

    // The material albedo texture's own descriptor infrastructure (set
    // 2 in cube.frag) -- same reasoning, same pattern, as the shadow
    // map's own set above. m_defaultWhiteTexture/m_defaultTextureDescriptorSet
    // are what every object sharing cube.frag binds unless it has a
    // real texture of its own (see khy::Texture's own class comment,
    // and CubeModule for the first real, non-default consumer).
    std::unique_ptr<Texture> m_defaultWhiteTexture;
    std::unique_ptr<rhi::BindGroupLayout> m_materialTextureLayout; // made by m_gpu (R1d)
    rhi::BindGroup m_defaultTextureGroup{};
    // A loaded material texture and its bind group, kept by path.
    struct CachedTexture { std::unique_ptr<Texture> texture; rhi::BindGroup set{}; };
    std::unordered_map<std::string, CachedTexture> m_textureCache;
    // Image files shown in editor panels (gui::imageFile): the texture and its id in the panels' backend, by path.
    struct GuiImage { std::unique_ptr<Texture> texture; uint64_t id = 0; };
    std::unordered_map<std::string, GuiImage> m_guiImages;
    uint64_t guiImage(const std::string& path); // 0: not readable, or no panel textures on this tier
    // Pictures made of pixels shown in panels (gui::imagePixels: a video's frames), by key: the newest last; the few
    // before it stay alive while the GPU may still draw them.
    std::unordered_map<std::string, std::vector<GuiImage>> m_guiPixels;
    uint64_t guiPixels(const std::string& key, const uint8_t* rgba, int width, int height); // 0: no panel textures on this tier
    std::unique_ptr<TextureStreamer> m_textureStreamer;
    float m_fixedDt;
    uint32_t m_maxFixedStepsPerFrame = kDefaultCatchUpSteps; // G694: 2 ran every game at half speed at 15 fps
    StepMode m_stepMode = StepMode::Fixed;
    float m_maxStep = kDefaultMaxStep;
    uint32_t m_fixedStepsLastFrame = 0;
    float m_fixedAlpha = 1.0f;

    std::vector<std::unique_ptr<Module>> m_modules;
    std::vector<std::unique_ptr<Module>> m_glLeftOut; // the GL tier: modules that draw only with Vulkan, never started
    bool m_glCloudsSaid = false; // the GL tier said once that it has no volumetric clouds (prepareVolumetricClouds)
    std::vector<Module*> m_initOrder; // m_modules reordered so dependencies come first
    std::unordered_map<std::type_index, Module*> m_moduleByType;

    bool m_paused = false;
    bool m_gameInputBlocked = false; // setGameInputBlocked(): the editor is editing, the game hears no player input
    float m_timeScale = 1.0f; // setTimeScale()
    bool m_introEnabled = true;
    bool m_uiCapturesMouse = false;
    bool m_keepFullSpeed = false;
    float m_frameRateLimit = 0.0f;
    bool m_sceneCovered = false;
    ResourceBudget m_budget;
    TargetChoice m_target;
    std::string m_gpuName;          // Vulkan's device name, set when the device is picked
    std::string m_safeStartNotice;  // see safeStartNotice()
    double m_runSeconds = 0.0;      // seconds this run has lasted; at CrashGuard's kStableSeconds the start counts as good
    bool m_runStable = false;
    UiProfile m_uiProfile = UiProfile::Desktop;
    float m_effectiveLimit = 0.0f;
    bool m_nothingShown = false; // this frame drew nothing: the window is minimised (src/DrawSkip.h)
    std::string m_gameSettingsJson;   // the game.json "settings" overlay (GameManifest::settingsJson), read at startup
    bool m_dynamicResolution = false;
    DynamicResolution m_dynResolution;
    float m_dynRefreshHz = 0.0f;       // the window's monitor, read again every second or so
    int m_dynRefreshAge = 1 << 20;
    void stepDynamicResolution(); // once a frame: picks the next render scale from the last frames' GPU time
    bool m_stepRequested = false;

    std::unordered_set<Module*> m_faultedModules; // see safeInvoke() — never called again once here
    std::vector<BrokenModuleInfo> m_brokenModuleInfos;
    std::string m_title;
    std::chrono::steady_clock::time_point m_createdAt = std::chrono::steady_clock::now();
    std::unique_ptr<BenchRecorder> m_bench;
    std::unordered_map<const Module*, int> m_benchModuleIndex; // filled once init() is done
    // The benchmark's screenshots: requests waiting for their frame, and
    // the newest picture of each kind (written with the report).
    struct BenchShots;
    std::unique_ptr<BenchShots> m_benchShots;
    // The test harness (engine/src/backends/sdl/TestHarness.h): fixed frame time, input tape,
    // screenshots at chosen frames. Null unless a KHY_ switch asks for it.
    struct Harness;
    std::unique_ptr<Harness> m_harness;
    // Replays (ENG-F54): this session's recording, and one being played.
    struct ReplayRun;
    std::unique_ptr<ReplayRun> m_replay;
    // Saves the benchmark's pictures next to its report.
    void writeBenchmarkShots(const std::filesystem::path& dir, const std::string& name);
};

// A GPU zone round a kind of shadow caster while it is in scope (Application::beginShadowSplit; nothing unless KHY_SHADOW_SPLIT=1).
class ShadowSplit {
public:
    ShadowSplit(Application& app, const ShadowRenderContext& ctx, const char* type) : m_app(app), m_zone(app.beginShadowSplit(ctx, type)) {}
    ~ShadowSplit() { m_app.endShadowSplit(m_zone); }
    ShadowSplit(const ShadowSplit&) = delete;
    ShadowSplit& operator=(const ShadowSplit&) = delete;

private:
    Application& m_app;
    int m_zone;
};

} // namespace khy
