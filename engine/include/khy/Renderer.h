#pragma once
// Credit: see khy/Smaa.h.

#include "khy/DepthOfField.h"
#include "khy/FrameRetireQueue.h"
#include "khy/MotionBlur.h"
#include "khy/Occlusion.h"
#include "khy/ShadingRate.h"
#include "khy/ToneMap.h"
#include "khy/Viewports.h"

#include "khy/rhi/CommandList.h"
#include "khy/rhi/Device.h"
#include "khy/rhi/GraphicsPipeline.h"

#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

struct ColorLut;


// Draws the frame: the scene, the effects and the UI, on the GPU. This is the
// engine's side of it, in plain numbers and settings: what a game and the
// engine's systems ask for. Each graphics backend implements it
// (engine/src/backends/render/vulkan/VulkanRenderer.h is the Vulkan one, the
// default; docs/BACKENDS.md "Render").
class Renderer {
public:
    virtual ~Renderer() = default;

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // How many frames the CPU records ahead of the GPU: per-frame GPU data
    // a module writes needs this many copies (RenderContext::frameIndex).
    static constexpr int kMaxFramesInFlight = 2;
    // Which of the kMaxFramesInFlight slots this frame uses.
    uint32_t currentFrameIndex() const { return m_currentFrame; }

    // The window's drawing size in pixels: what a game asks for.
    virtual glm::uvec2 size() const = 0;
    // The size the scene is drawn at before upscaling (smaller than size() when FSR or the render scale is on).
    virtual glm::uvec2 renderSize() const = 0;
    // The 3D picture's size on screen: the display rect's, else the window's.
    virtual glm::uvec2 displaySize() const = 0;
    // Width over height of the 3D picture on screen.
    float aspectRatio() const {
        const glm::uvec2 e = displaySize();
        return e.y > 0 ? static_cast<float>(e.x) / static_cast<float>(e.y) : 1.0f;
    }

    // The scene's depth kept for passes after the 3D one to read (ENG-F01,
    // global illumination): stored and sampleable when on, thrown away when
    // off (the default: no bandwidth spent). Takes effect on the next frame.
    void setSceneDepthReadable(bool readable) { m_depthReadable = readable; }
    // True when the scene's depth is kept for later passes.
    bool sceneDepthReadable() const { return m_depthReadable; }

    // 3D resolution relative to the window (resource governor, 1.6).
    // Clamped to 0.5..1. Takes effect on the next frame.
    void setRenderScale(float scale);
    // The 3D resolution relative to the window, 0.5..1.
    float renderScale() const { return m_renderScale; }
    // A cap on the 3D picture in megapixels (0 = none): the scale is lowered until the picture has at most that many pixels, whatever the
    // panel. 0.93 is 1280x720, the mobile baseline (performance.pixelBudgetMpx).
    void setPixelBudget(float megapixels) { m_pixelBudgetMpx = std::max(0.0f, megapixels); }
    // The cap on the 3D picture in megapixels (0 = none).
    float pixelBudget() const { return m_pixelBudgetMpx; }
    // Morphological anti-aliasing over the scene before the tone map (ENG-F05,
    // khy/Smaa.h): edges MSAA can't reach (shading, alpha tests, a render
    // scale below 1). One frame, no history. Off by default.
    void setSmaa(bool on) { m_smaaOn = on; }
    // True when SMAA is on.
    bool smaa() const { return m_smaaOn; }
    // PF10: fast approximate anti-aliasing (one cheap pass, softer than SMAA), an option beside SMAA; SMAA wins when both are on.
    void setFxaa(bool on) { m_fxaaOn = on; }
    // True when FXAA smooths edges (setFxaa).
    bool fxaa() const { return m_fxaaOn; }
    // PF10: morphological edge smoothing (CMAA-style), beside SMAA and FXAA; wins over FXAA when both are on.
    void setCmaa(bool on) { m_cmaaOn = on; }
    // True when CMAA smooths edges (setCmaa).
    bool cmaa() const { return m_cmaaOn; }
    // Temporal anti-aliasing, an option over the clean image (ENG-F05 part 2,
    // khy/Taa.h): needs the scene's depth readable (setSceneDepthReadable)
    // and each frame the (jittered) viewProj it was drawn with
    // (setTaaCamera). Off by default.
    void setTaa(bool on) { m_taaOn = on; }
    // True when TAA is on.
    bool taa() const { return m_taaOn; }
    // This frame's (jittered) view-projection, for TAA, motion blur and occlusion culling.
    void setTaaCamera(const glm::mat4& viewProj) { m_taaViewProj = viewProj; }
    // Bloom (ENG-F10, khy/Bloom.h): bright light bleeding into what is around
    // it, mixed in before the tone map. On by default (graphics setting "bloom").
    void setBloom(bool on) { m_bloomOn = on; }
    // True when bloom is on.
    bool bloom() const { return m_bloomOn; }
    // A colour LUT after the tone map (ENG-F10, khy/ColorLut.h); null = none.
    // A new one is uploaded once (the call waits for the GPU).
    virtual void setColorLut(std::shared_ptr<const ColorLut> lut) = 0;
    // Depth of field (ENG-F10 part 3, khy/DepthOfField.h): a lens's blur in
    // front of and behind the focus, after anti-aliasing and before bloom.
    // Needs the scene's depth readable and each frame the projection and the
    // seconds since the last frame (setDofCamera). Off by default.
    void setDepthOfField(bool on) { m_dofOn = on; }
    // True when depth of field is on.
    bool depthOfField() const { return m_dofOn; }
    // The lens settings depth of field uses (khy/DepthOfField.h), to change in place.
    DofSettings& depthOfFieldSettings() { return m_dofSettings; }
    // This frame's projection and the seconds since the last frame, for depth of field and motion blur.
    void setDofCamera(const glm::mat4& proj, float dt) {
        m_dofProj = proj;
        m_dofDt = dt;
    }
    // Motion blur from the camera's movement (ENG-F10 part 4, khy/MotionBlur.h),
    // after depth of field and before bloom. Needs the scene's depth readable
    // and each frame's viewProj (setTaaCamera) and projection (setDofCamera).
    // Off by default.
    void setMotionBlur(bool on) { m_motionBlurOn = on; }
    // True when motion blur is on.
    bool motionBlur() const { return m_motionBlurOn; }
    // Motion blur's settings (khy/MotionBlur.h), to change in place.
    MotionBlurSettings& motionBlurSettings() { return m_motionBlurSettings; }
    // Occlusion culling (ENG-F13, khy/Occlusion.h): after each frame's 3D
    // pass, a small map of its farthest depth goes to the CPU. occlusionMap()
    // gives the one from two frames ago (between beginFrame and endFrame), or
    // null: off, split screen (setOcclusionSingleView(false)), none yet.
    // Needs the scene's depth readable and the camera (setTaaCamera). Off by
    // default.
    void setOcclusionCulling(bool on) { m_occlusionOn = on; }
    // True when occlusion culling is on.
    bool occlusionCulling() const { return m_occlusionOn; }
    // False while the screen is split (several views): occlusionMap() then gives null.
    void setOcclusionSingleView(bool single) { m_occlusionSingleView = single; }
    // The depth map from two frames ago, or null; see above.
    virtual const DepthMap* occlusionMap() = 0;
    // The last frame's scene depth, for effects that collide with what was drawn (particles):
    // the texture to bind (texture.view 0: none this frame), its size and samples, and the
    // view-projection it was drawn with.
    struct SceneDepth {
        rhi::TextureRef texture{};
        glm::uvec2 size{ 0 };
        uint32_t samples = 1;
        glm::mat4 viewProj{ 1.0f };
    };
    // The last frame's scene depth (texture.view 0: none this frame).
    virtual SceneDepth lastFrameDepth() const = 0;

    // Variable-rate shading (ENG-F06, khy/ShadingRate.h): the 3D pass shades
    // coarser where it won't be seen. Available when the GPU has a
    // shading-rate image (and KHY_VRS isn't 0). The game's request (Lua
    // render.shadingRate) and the player's setting (graphics.shadingRate,
    // shadingRateStrength) combine as effectiveShadingRate says; takes
    // effect on the next frame. Adaptive by default (task 148d); a game turns it off with render.shadingRate.
    virtual bool shadingRateAvailable() const = 0;
    // The game's shading-rate request (Lua render.shadingRate).
    void setShadingRate(const ShadingRateParams& game) { m_shadingRateGame = game; }
    // The game's request as setShadingRate gave it (shadingRate() is what is used).
    const ShadingRateParams& shadingRateRequest() const { return m_shadingRateGame; }
    // The player's setting (graphics.shadingRate mode and shadingRateStrength).
    void setShadingRatePlayer(const std::string& mode, float strength) {
        m_shadingRatePlayerMode = mode;
        m_shadingRatePlayerStrength = strength;
    }
    // What the next frame uses (Off when unavailable).
    ShadingRateParams shadingRate() const;
    // What the rates of a recent frame came to (two frames late): keep them
    // with setShadingRateStats(true) (a small copy per frame), read them
    // with shadingRateStats(). valid = false while off or not kept.
    struct ShadingRateStats {
        bool valid = false;
        float shaded = 1.0f;                 // share of fragment-shader work left (1 = every pixel shaded)
        float full = 1.0f, half = 0.0f, quarter = 0.0f; // share of tiles at 1x1, up to 2x2, coarser
        glm::uvec2 tiles{0}, texel{0};       // tiles across and down; pixels per tile
        std::vector<uint8_t> rates;          // row major, khy::shadingrate encoding
    };
    // Turns on recording of the shading-rate statistics.
    void setShadingRateStats(bool keep) { m_shadingRateKeepStats = keep; }
    void setShadingRateStatsForPanel(bool keep) { m_shadingRatePanelStats = keep; } // the Performance panel's, apart from the game's
    // The kept statistics (valid false while off or not kept).
    const ShadingRateStats& shadingRateStats() const { return m_shadingRateStats; }
    // The shading tiles drawn over the picture by the Performance panel's
    // module (dev builds), even with the panel hidden: Lua
    // shading.rate{tiles=true}, the panel's checkbox, or KHY_VRS_TILES=1 at start.
    void setShadingRateTiles(bool show) { m_shadingRateTiles = show; }
    // True while the shading tiles are drawn over the picture.
    bool shadingRateTiles() const { return m_shadingRateTiles; }

    // How a scene drawn below render scale 1 is brought up to the screen
    // (ENG-F14): Auto (the default: FSR 3.1 where it runs, else FSR 2, else
    // FSR 1), FSR 3.1 or FSR 2 (temporal, AMD FidelityFX), FSR 1-style
    // (edge-adaptive, sharpened, one pass) or plain bilinear. Sharpness in
    // stops: 0 the most, 2 none (0.2 default).
    enum class Upscaler : uint8_t { Bilinear, Fsr1, Fsr2, Auto, Fsr3 };
    // Picks the upscaler and its sharpness (stops: 0 the most, 2 none).
    void setUpscaler(Upscaler u, float sharpness) {
        m_upscaler = u;
        m_upscaleSharpness = sharpness;
    }
    // Which upscaler is in use.
    Upscaler upscaler() const { return m_upscaler; }
    // A temporal upscaler (FSR 3.1 or 2) this frame: wanted (the setting, a
    // render scale below 1, no MSAA, a build with it, and it hasn't failed
    // here). The application then jitters the camera with fsr2Jitter() and
    // hands both cameras over. useFsr3(): 3.1 rather than 2.
    virtual bool fsr2Wanted() const = 0;
    // With fsr2Wanted(): FSR 3.1 rather than FSR 2.
    virtual bool useFsr3() const = 0;
    // The camera jitter for this frame number, for the temporal upscaler.
    virtual glm::vec2 fsr2Jitter(uint32_t frame) const = 0;
    // What the FSR2 upscaler needs of the camera each frame.
    struct Fsr2Camera {
        glm::mat4 jitteredViewProj{1.0f}, viewProj{1.0f};
        glm::vec2 jitterPixels{0.0f};
        float nearPlane = 0.1f, farPlane = 100.0f, fovYRadians = 0.8f, frameMs = 16.7f;
    };
    // Gives the FSR2 upscaler this frame's camera.
    void setFsr2Camera(const Fsr2Camera& camera) { m_fsr2Camera = camera; m_fsr2CameraSet = true; }
    // What actually upscaled the last frame (FSR 2 can fall back): for logs and the debug panel.
    Upscaler upscaledWith() const { return m_upscaledWith; }

    // The part of the window the 3D picture goes into (the live editor's
    // scene view between its panels): the scene renders at that size (times
    // the render scale), every screen-space pass with it, and the tone map
    // draws it there; what is drawn over the scene (renderOverlay) gets that
    // viewport too, UI that wants the window sets its own. nullopt (the
    // default) = the whole window. Clamped to the window; ignored with a
    // headset or frame generation (they need the whole image).
    void setDisplayRect(std::optional<PixelRect> rect) {
        m_displayRectWanted = rect;
        m_presentRectSet = false;
    }
    // Where this frame's finished picture is put when the game's area moved after setDisplayRect (G784: the editor lays its
    // panels out in its UI, after the scene's size was fixed for the frame). The scene keeps the size it was set up with
    // and is stretched into this rect for one frame, instead of leaving part of the new area black. setDisplayRect clears it.
    void setPresentRect(std::optional<PixelRect> rect) {
        m_presentRectWanted = rect;
        m_presentRectSet = true;
    }
    // The rect in use this frame (nullopt: the whole window).
    [[nodiscard]] virtual std::optional<PixelRect> displayRect() const = 0;

    // Multisample anti-aliasing for the 3D pass: 1 (off), 2, 4 or 8,
    // clamped to what the device supports. Must be set before any scene
    // pipeline is created (pipelines bake the sample count in), so it
    // takes effect on restart. No temporal filtering, no dithering
    // (docs/RENDERING_PRINCIPLES.md).
    virtual void setMsaaSamples(uint32_t samples) = 0;
    // The MSAA samples in use: 1, 2, 4 or 8.
    uint32_t msaaSamples() const { return m_msaa; }

    // The last frame's GPU time in milliseconds (-1 until known).
    float lastGpuFrameTimeMs() const { return m_lastGpuFrameTimeMs; }
    // GPU timing zones (the profiler's GPU lane): one per module stage.
    static constexpr uint32_t kMaxGpuZones = 1024; // a zone per GPU-stage call of each module, plus the engine passes
    // Starts timing a GPU zone under that profiler id; returns the zone for endGpuZone (GpuZone below does both).
    virtual int beginGpuZone(uint32_t profilerId) = 0;
    // Ends the zone beginGpuZone returned.
    virtual void endGpuZone(int zone) = 0;
    // Times what is recorded while it lives.
    class GpuZone {
    public:
        GpuZone(Renderer& r, uint32_t profilerId) : m_r(r), m_zone(r.beginGpuZone(profilerId)) {}
        ~GpuZone() { m_r.endGpuZone(m_zone); }
        GpuZone(const GpuZone&) = delete;
        GpuZone& operator=(const GpuZone&) = delete;

    private:
        Renderer& m_r;
        int m_zone;
    };

    // Objects that move by themselves draw their own motion into the
    // upscaler's motion vectors (over the camera's), inside a render pass on
    // that image with the scene's depth (read-only, LESS_OR_EQUAL). ModelModule sets it.
    struct ObjectMotionPass {
        rhi::CommandList* list = nullptr;
        rhi::RenderPassRef pass{}; // one RG16F colour attachment and the scene's depth
        glm::uvec2 size{0};
        uint32_t frameSlot = 0;
        glm::mat4 jitteredViewProj{1.0f}, previousViewProj{1.0f};
        glm::vec2 jitterNdc{0.0f};
    };
    // Sets the function that writes each object's motion for the upscaler.
    void setObjectMotionWriter(std::function<void(const ObjectMotionPass&)> writer) { m_objectMotion = std::move(writer); }
    // More writers after that one (khy::BigCrowdModule's people), each under its owner's key; an empty
    // function removes it.
    void setExtraObjectMotionWriter(const void* owner, std::function<void(const ObjectMotionPass&)> writer);

    // Keeps a GPU resource alive until every frame that may still use it is
    // done, then frees it (FrameRetireQueue):
    //   renderer.retire(std::move(myBuffer));   // any unique_ptr/shared_ptr
    template <class T>
    // Takes ownership of a unique_ptr resource and frees it when no frame uses it.
    void retire(std::unique_ptr<T> resource) { m_retired.retire(m_recordedFrames, std::shared_ptr<T>(std::move(resource))); }
    // The same for a shared resource.
    void retire(std::shared_ptr<void> resource) { m_retired.retire(m_recordedFrames, std::move(resource)); }
    // Frees everything retired now (the GPU must be idle). Application calls
    // it at shutdown while the GPU device wrapper and the modules a retired
    // resource may reference are still alive.
    void releaseRetired() { m_retired.releaseAll(); }

    // Waits for the display's refresh (on) or shows frames as soon as they
    // are done (off). Takes effect on the next frame.
    virtual void setVSync(bool vsync) = 0;
    // True when frames wait for the display's refresh.
    virtual bool vsync() const = 0;
    // The colour behind everything, in sRGB.
    void setClearColor(const glm::vec3& srgb);
    // The tone map, exposure and grading (khy/ToneMap.h), and the colour rows after it.
    void setPostParams(const PostParams& params);
    // The colour-blind correction after the tone map (docs/ACCESSIBILITY.md): each row's xyz makes one output channel from rgb; row 0's w = 1 turns it on.
    void setColorRows(const std::array<glm::vec4, 3>& rows) { m_colorRows = rows; }
    // The tone map, exposure and grading setPostParams gave.
    const PostParams& postParams() const { return m_post; }

    // A finished frame read back to the CPU (screenshots, recordings, tests).
    struct FrameCapture {
        uint64_t tag = 0; // what requestCapture() was given
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> rgba; // width * height * 4, top row first, alpha 255
        std::vector<uint16_t> rgb16; // with enableDeepCapture on a 10-bit swapchain: width * height * 3, 0..65535
    };
    // Makes the window's image readable (once, before requestCapture()).
    virtual void enableCapture() = 0;
    // Keeps the 16-bit picture of a 10-bit swapchain too (FrameCapture::rgb16).
    void enableDeepCapture() { m_deepCapture = true; }
    // True once enableCapture() made the window's image readable.
    virtual bool canCapture() const = 0;
    // True when the screen image encodes sRGB itself (an sRGB swapchain); false: shaders write sRGB-encoded values (UNORM, 10-bit).
    virtual bool outputEncodesSrgb() const = 0;
    // Reads this frame back; it comes out of takeCaptures() a frame or two later.
    void requestCapture(uint64_t tag) { m_captureRequests.push_back(tag); }
    // The frames read back so far, oldest first; empties the list.
    std::vector<FrameCapture> takeCaptures() { return std::exchange(m_captured, {}); }
    // Seconds spent reading frames back since the last call.
    double takeCaptureSeconds() { return std::exchange(m_captureSeconds, 0.0); }

    // A headset's picture (khy/Xr.h): both eyes side by side; the window shows a mirror.
    void setSeeThrough(bool on) { m_seeThrough = on; }
    // True when the headset shows the room behind the picture (passthrough).
    bool seeThrough() const { return m_seeThrough; }
    // True when the picture goes to a headset.
    bool headsetOutput() const { return m_headsetSize.x > 0; }
    // FSR 3 frame generation (ENG-F14): a picture made between every two drawn ones.
    void setFrameGeneration(bool on) { m_frameGenWanted = on; }
    // True when frame generation is wanted (frameGenerationRan: it ran).
    bool frameGeneration() const { return m_frameGenWanted; }
    bool frameGenerationRan() const { return m_frameGenActive; } // this frame
    // How many frames frame generation has made so far.
    uint64_t generatedFrames() const { return m_generatedFrames; }

protected:
    Renderer() = default;
    // sceneClearColor(m_clearSrgb, m_post), after either changed.
    void updateSceneClear();

    glm::vec3 m_clearSrgb = kDefaultClearSrgb;
    glm::vec3 m_clearScene{0.0f}; // sceneClearColor(m_clearSrgb, m_post)
    PostParams m_post;
    std::array<glm::vec4, 3> m_colorRows{ glm::vec4(1, 0, 0, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 1, 0) };
    Upscaler m_upscaler = Upscaler::Auto;
    Upscaler m_upscaledWith = Upscaler::Bilinear;
    float m_upscaleSharpness = 0.2f;
    Fsr2Camera m_fsr2Camera;
    bool m_fsr2CameraSet = false;
    bool m_smaaOn = false;
    bool m_fxaaOn = false;
    bool m_cmaaOn = false;
    bool m_bloomOn = true;
    std::shared_ptr<const ColorLut> m_lut;
    bool m_dofOn = false;
    DofSettings m_dofSettings;
    glm::mat4 m_dofProj{1.0f};
    float m_dofDt = 0.0f;
    bool m_motionBlurOn = false;
    MotionBlurSettings m_motionBlurSettings;
    bool m_taaOn = false;
    glm::mat4 m_taaViewProj{1.0f};
    bool m_occlusionOn = false, m_occlusionSingleView = true;
    ShadingRateParams m_shadingRateGame{ ShadingRateMode::Adaptive, 0.5f, glm::vec2(0.5f) };
    std::string m_shadingRatePlayerMode = "game";
    float m_shadingRatePlayerStrength = 1.0f;
    bool m_shadingRateKeepStats = false, m_shadingRatePanelStats = false;
    bool m_shadingRateTiles = [] {
        const char* env = std::getenv("KHY_VRS_TILES");
        return env && *env && *env != '0';
    }();
    ShadingRateStats m_shadingRateStats;
    float m_renderScale = 1.0f;
    float m_pixelBudgetMpx = 0.0f;
    std::optional<PixelRect> m_displayRectWanted;
    std::optional<PixelRect> m_presentRectWanted; // setPresentRect, used while m_presentRectSet
    bool m_presentRectSet = false;
    uint32_t m_msaa = 1;
    bool m_depthReadable = false;
    float m_lastGpuFrameTimeMs = -1.0f;
    uint32_t m_currentFrame = 0;
    uint64_t m_recordedFrames = 0;
    FrameRetireQueue m_retired;
    std::function<void(const ObjectMotionPass&)> m_objectMotion;
    std::vector<std::pair<const void*, std::function<void(const ObjectMotionPass&)>>> m_extraObjectMotion;
    std::vector<uint64_t> m_captureRequests;
    std::vector<FrameCapture> m_captured;
    double m_captureSeconds = 0.0;
    bool m_deepCapture = false;
    glm::uvec2 m_headsetSize{0};
    bool m_seeThrough = false;
    bool m_frameGenWanted = false, m_frameGenActive = false;
    uint64_t m_generatedFrames = 0;
};

} // namespace khy
