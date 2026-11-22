#pragma once

#include "kke/VulkanDevice.h"
#include "kke/SwapChain.h"
#include "kke/Buffer.h"
#include "kke/DepthOfField.h"
#include "kke/FrameRetireQueue.h"
#include "kke/MotionBlur.h"
#include "kke/Occlusion.h"
#include "kke/ShadingRate.h"
#include "kke/ToneMap.h"

#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <optional>
#include <vector>

namespace kke {

class Window;
class Pipeline;

// The image the overlay (UI) draws into this frame, and how to draw into it
// again after leaving its pass: kke::RmlVulkanRenderInterface's UI layers
// switch to their own images and back (ENG-G09).
struct OverlayTarget {
    VkImage image = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    // Keeps the colour, clears depth and stencil; the image must be in
    // COLOR_ATTACHMENT_OPTIMAL when it begins, and ends in PRESENT_SRC.
    VkRenderPass resumePass = VK_NULL_HANDLE;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D extent{};
    // Usable as a copy source (after enableCapture()).
    bool readable = false;
};

// Owns the frame lifecycle only — acquire, record, submit, present, plus
// GPU timing. It does NOT own any Pipeline or Mesh: those are "modules'"
// business (see Module.h / Application.h). This is deliberate — a renderer
// that owns one hardcoded pipeline can't host a grid pipeline, a particle
// pipeline, and a cube pipeline all drawing into the same frame.
//
// Frame shape:
//   if (renderer.beginFrame()) {              // acquire + start recording
//       // ... optional compute dispatches + barriers here, pre-render-pass
//       renderer.beginRenderPass();            // clears color+depth, sets viewport/scissor
//       // ... bind pipelines, push constants, draw calls here
//       renderer.endFrame();                   // ends render pass, submits, presents
//   }
class SmaaPass;
class TaaPass;
class Fsr2Pass;
class BloomPass;
class DofPass;
class MotionBlurPass;
class DepthMapPass;
class ShadingRatePass;
class ColorLutTexture;
struct ColorLut;

// Draws the frame: the scene, the effects and the UI, on the GPU.
class Renderer {
public:
    explicit Renderer(Window& window);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Returns false if the frame was skipped (e.g. swapchain out of date).
    // On success, the command buffer is recording but no render pass is
    // active yet — this is where compute dispatches belong.
    bool beginFrame();

    // Begins the swapchain's render pass (color+depth clear) and sets a
    // full-viewport/scissor. Call after beginFrame(), before any draws.
    // `split`: the pass keeps its colour and depth, for pauseScenePass().
    void beginRenderPass(bool split = false);

    // Switches to full-resolution drawing for what goes on top of the 3D
    // image (UI, debug overlay): ends the HDR scene pass and opens the
    // swapchain's pass with the tone map as its first draw, one full-screen
    // triangle that reads the scene image (filtering it up at a render
    // scale below 1) and writes display colour (ENG-G17). Called again in
    // the same frame it only resets the viewport.
    void beginOverlayPass();

    // Ends the render pass, submits, and presents.
    void endFrame();

    // The scene's depth kept for passes after the 3D one to read (ENG-F01,
    // global illumination): stored and sampleable when on, thrown away when
    // off (the default: no bandwidth spent). Takes effect on the next frame.
    void setSceneDepthReadable(bool readable);
    bool sceneDepthReadable() const { return m_depthReadable; }
    // Ends the 3D pass early, so work can read this frame's scene before the
    // overlay pass opens (beginOverlayPass() ends it if nobody did). After
    // it, sceneImages() are readable: the colour in SHADER_READ_ONLY, the
    // depth (when readable) in DEPTH_STENCIL_READ_ONLY, both written and
    // visible to compute and fragment shaders.
    void endScenePass();
    // Refraction (ENG-F02 part 4), after beginRenderPass(true): ends the 3D
    // pass as endScenePass() does, so a pass can read what is drawn so far,
    // then resumeScenePass() opens one that goes on drawing over the same
    // colour and depth (its pipelines are the scene pass's).
    void pauseScenePass();
    void resumeScenePass();
    struct SceneImages {
        VkImageView color = VK_NULL_HANDLE; // single-sample HDR (kSceneColorFormat)
        VkImageView depth = VK_NULL_HANDLE; // depth aspect only; null unless sceneDepthReadable()
        VkExtent2D extent{};
        uint32_t depthSamples = 1;          // multisampled with MSAA: read sample 0 (sampler2DMS)
    };
    // This frame's scene images (between beginFrame and endFrame).
    SceneImages sceneImages() const;
    // The last finished frame's depth (ENG-F11: GPU particles bounce off it),
    // in DEPTH_STENCIL_READ_ONLY, with the viewProj it was drawn with; a null
    // view when there is none (the depth isn't kept, the first frame).
    struct LastFrameDepth {
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D extent{};
        uint32_t samples = 1;
        glm::mat4 viewProj{1.0f};
    };
    // The depth of the last frame, for effects that need it.
    LastFrameDepth lastFrameDepth() const;

    // 3D resolution relative to the window (resource governor, 1.6).
    // Clamped to 0.5..1. Takes effect on the next frame.
    void setRenderScale(float scale);
    // Morphological anti-aliasing over the scene before the tone map (ENG-F05,
    // kke/Smaa.h): edges MSAA can't reach (shading, alpha tests, a render
    // scale below 1). One frame, no history. Off by default.
    void setSmaa(bool on) { m_smaaOn = on; }
    bool smaa() const { return m_smaaOn; }
    // Temporal anti-aliasing, an option over the clean image (ENG-F05 part 2,
    // kke/Taa.h): needs the scene's depth readable (setSceneDepthReadable)
    // and each frame the (jittered) viewProj it was drawn with
    // (setTaaCamera). Off by default.
    void setTaa(bool on) { m_taaOn = on; }
    bool taa() const { return m_taaOn; }
    void setTaaCamera(const glm::mat4& viewProj) { m_taaViewProj = viewProj; }
    // Bloom (ENG-F10, kke/Bloom.h): bright light bleeding into what is around
    // it, mixed in before the tone map. On by default (graphics setting "bloom").
    void setBloom(bool on) { m_bloomOn = on; }
    // A colour LUT after the tone map (ENG-F10, kke/ColorLut.h); null = none.
    // A new one is uploaded once (the call waits for the GPU).
    void setColorLut(std::shared_ptr<const ColorLut> lut);
    bool bloom() const { return m_bloomOn; }
    // Depth of field (ENG-F10 part 3, kke/DepthOfField.h): a lens's blur in
    // front of and behind the focus, after anti-aliasing and before bloom.
    // Needs the scene's depth readable and each frame the projection and the
    // seconds since the last frame (setDofCamera). Off by default.
    void setDepthOfField(bool on) { m_dofOn = on; }
    bool depthOfField() const { return m_dofOn; }
    DofSettings& depthOfFieldSettings() { return m_dofSettings; }
    void setDofCamera(const glm::mat4& proj, float dt) {
        m_dofProj = proj;
        m_dofDt = dt;
    }
    // Motion blur from the camera's movement (ENG-F10 part 4, kke/MotionBlur.h),
    // after depth of field and before bloom. Needs the scene's depth readable
    // and each frame's viewProj (setTaaCamera) and projection (setDofCamera).
    // Off by default.
    void setMotionBlur(bool on) { m_motionBlurOn = on; }
    bool motionBlur() const { return m_motionBlurOn; }
    MotionBlurSettings& motionBlurSettings() { return m_motionBlurSettings; }
    // Occlusion culling (ENG-F13, kke/Occlusion.h): after each frame's 3D
    // pass, a small map of its farthest depth goes to the CPU. occlusionMap()
    // gives the one from two frames ago (between beginFrame and endFrame), or
    // null: off, split screen (setOcclusionSingleView(false)), none yet.
    // Needs the scene's depth readable and the camera (setTaaCamera). Off by
    // default.
    void setOcclusionCulling(bool on) { m_occlusionOn = on; }
    bool occlusionCulling() const { return m_occlusionOn; }
    void setOcclusionSingleView(bool single) { m_occlusionSingleView = single; }
    const DepthMap* occlusionMap();
    float renderScale() const { return m_renderScale; }
    // Variable-rate shading (ENG-F06, kke/ShadingRate.h): the 3D pass shades
    // coarser where it won't be seen. Available when the GPU has a
    // shading-rate image (and KKE_VRS isn't 0). The game's request (Lua
    // render.shadingRate) and the player's setting (graphics.shadingRate,
    // shadingRateStrength) combine as effectiveShadingRate says; takes
    // effect on the next frame. Adaptive by default (task 148d); a game turns it off with render.shadingRate.
    bool shadingRateAvailable() const { return m_device->shadingRateImage(); }
    void setShadingRate(const ShadingRateParams& game) { m_shadingRateGame = game; }
    const ShadingRateParams& shadingRateRequest() const { return m_shadingRateGame; }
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
        VkExtent2D tiles{}, texel{};
        std::vector<uint8_t> rates;          // row major, kke::shadingrate encoding
    };
    // Turns on recording of the shading-rate statistics.
    void setShadingRateStats(bool keep) { m_shadingRateKeepStats = keep; }
    void setShadingRateStatsForPanel(bool keep) { m_shadingRatePanelStats = keep; } // the Performance panel's, apart from the game's
    const ShadingRateStats& shadingRateStats() const { return m_shadingRateStats; }
    // The shading tiles drawn over the picture by the Performance panel's
    // module (dev builds), even with the panel hidden: Lua
    // shading.rate{tiles=true}, the panel's checkbox, or KKE_VRS_TILES=1 at start.
    void setShadingRateTiles(bool show) { m_shadingRateTiles = show; }
    bool shadingRateTiles() const { return m_shadingRateTiles; }
    // A full-rate shading-rate image for offscreen framebuffers of passes
    // made with createSceneCompatiblePass (they have the attachment too, so
    // every scene pipeline works in them): add it as the last attachment.
    // Null when there is no shading-rate image.
    VkImageView flatShadingRateView();
    // How a scene drawn below render scale 1 is brought up to the screen
    // (ENG-F14): Auto (the default: FSR 3.1 where it runs, else FSR 2, else
    // FSR 1), FSR 3.1 or FSR 2 (temporal, AMD FidelityFX), FSR 1-style
    // (edge-adaptive, sharpened, one pass) or plain bilinear. Sharpness in
    // stops: 0 the most, 2 none (0.2 default).
    enum class Upscaler : uint8_t { Bilinear, Fsr1, Fsr2, Auto, Fsr3 };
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
    bool fsr2Wanted() const;
    bool useFsr3() const;
    glm::vec2 fsr2Jitter(uint32_t frame) const;
    struct Fsr2Camera {
        glm::mat4 jitteredViewProj{1.0f}, viewProj{1.0f};
        glm::vec2 jitterPixels{0.0f};
        float nearPlane = 0.1f, farPlane = 100.0f, fovYRadians = 0.8f, frameMs = 16.7f;
    };
    // Gives the FSR2 upscaler this frame's camera.
    void setFsr2Camera(const Fsr2Camera& camera) { m_fsr2Camera = camera; m_fsr2CameraSet = true; }
    // Objects that move by themselves draw their own motion into FSR 2's
    // motion vectors (over the camera's), inside a render pass on that image
    // with the scene's depth (read-only, LESS_OR_EQUAL). ModelModule sets it.
    struct ObjectMotionPass {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkRenderPass renderPass = VK_NULL_HANDLE; // one RG16F colour attachment and the scene's depth
        VkExtent2D extent{};
        uint32_t frameSlot = 0;
        glm::mat4 jitteredViewProj{1.0f}, previousViewProj{1.0f};
        glm::vec2 jitterNdc{0.0f};
    };
    // Sets the function that writes each object's motion for the upscaler.
    void setObjectMotionWriter(std::function<void(const ObjectMotionPass&)> writer) { m_objectMotion = std::move(writer); }
    // More writers after that one (kke::BigCrowdModule's people), each under its owner's key; an empty
    // function removes it.
    void setExtraObjectMotionWriter(const void* owner, std::function<void(const ObjectMotionPass&)> writer);
    // What actually upscaled the last frame (FSR 2 can fall back): for logs and the debug panel.
    Upscaler upscaledWith() const { return m_upscaledWith; }
    // Size of the 3D image: displayExtent() times the render scale.
    VkExtent2D renderExtent() const;
    // The part of the window the 3D picture goes into (the live editor's
    // scene view between its panels): the scene renders at that size (times
    // the render scale), every screen-space pass with it, and the tone map
    // draws it there; what is drawn over the scene (renderOverlay) gets that
    // viewport too, UI that wants the window sets its own. nullopt (the
    // default) = the whole window. Clamped to the window; ignored with a
    // headset or frame generation (they need the whole image).
    void setDisplayRect(std::optional<VkRect2D> rect) { m_displayRectWanted = rect; }
    // The rect in use this frame (nullopt: the whole window).
    std::optional<VkRect2D> displayRect() const;
    // The 3D picture's size on screen: the display rect's, else the window's.
    VkExtent2D displayExtent() const;

    // The GPU command buffer being recorded.
    VkCommandBuffer currentCommandBuffer() const { return m_commandBuffers[m_currentFrame]; }
    // The pass render() draws in: create scene pipelines against this one.
    // Its colour is kSceneColorFormat (scene light, before tone mapping),
    // multisampled when MSAA is on.
    VkRenderPass renderPass() const { return m_scenePass; }
    // The pass renderOverlay() draws in (always single-sampled, full
    // resolution): UI pipelines (RmlUi, ImGui) are created against this.
    VkRenderPass overlayRenderPass() const { return m_swapChain->renderPass(); }
    // False on a UNORM (10-bit) swapchain: what draws in the overlay pass
    // writes sRGB-encoded colour itself (UI, ImGui, the tone-map pass).
    bool outputEncodesSrgb() const { return m_swapChain->encodesSrgb(); }
    // The image the overlay draws into this frame (call between beginFrame
    // and endFrame).
    OverlayTarget overlayTarget() const;

    // Multisample anti-aliasing for the 3D pass: 1 (off), 2, 4 or 8,
    // clamped to what the device supports. Must be set before any scene
    // pipeline is created (pipelines bake the sample count in), so it
    // takes effect on restart. The MSAA image is resolved into a single-
    // sample one each frame, then the overlay draws on top as usual.
    // No temporal filtering, no dithering (docs/RENDERING_PRINCIPLES.md).
    void setMsaaSamples(uint32_t samples);
    uint32_t msaaSamples() const { return m_msaa; }
    // A new render pass laid out like the scene pass (same formats, sample
    // count, resolve and subpass dependency), so every scene pipeline works
    // in it; its single-sample colour ends in colorFinalLayout. For
    // offscreen views of the scene (thumbnails). Caller destroys it.
    // `kind`: Split keeps the colour and depth (stored) for a Resume pass,
    // which loads them instead of clearing.
    enum class PassKind : uint8_t { Whole, Split, Resume };
    VkRenderPass createSceneCompatiblePass(VkImageLayout colorFinalLayout, PassKind kind = PassKind::Whole);
    VkExtent2D extent() const { return m_swapChain->extent(); }
    // The window's drawing size in pixels, as plain numbers (width, height): what a game asks for.
    glm::uvec2 size() const { const VkExtent2D e = extent(); return { e.width, e.height }; }
    // The size the scene is drawn at before upscaling (smaller than size() when FSR or the render scale is on).
    glm::uvec2 renderSize() const { const VkExtent2D e = renderExtent(); return { e.width, e.height }; }
    bool hasStencil() const { return m_swapChain->hasStencil(); }
    // The scene pass's attachment formats: an offscreen pass with the same
    // ones (and the same subpass dependency) can use every scene pipeline.
    // The colour holds scene light; kke::toneMapCpu() turns it into display
    // colour on the CPU, as the tone-map pass does on the GPU.
    static constexpr VkFormat kSceneColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    // The colour format of the image.
    VkFormat colorFormat() const { return kSceneColorFormat; }
    // The depth format.
    VkFormat depthFormat() const { return m_swapChain->depthFormat(); }
    // Width over height.
    float aspectRatio() const {
        const VkExtent2D e = displayExtent();
        return e.height > 0 ? static_cast<float>(e.width) / static_cast<float>(e.height) : 1.0f;
    }
    // How many images the swap chain has.
    uint32_t swapChainImageCount() const { return static_cast<uint32_t>(m_swapChain->imageCount()); }

    // The Vulkan device.
    VulkanDevice& device() { return *m_device; }

    // GPU time (in milliseconds) the *previous completed* frame's render
    // pass took, measured via Vulkan timestamp queries. -1 until the first
    // frame has fully round-tripped.
    float lastGpuFrameTimeMs() const { return m_lastGpuFrameTimeMs; }

    // GPU time per pass (docs/PROFILING.md "GPU time per pass"): timestamps
    // round a stretch of this frame's commands, named by a Profiler id
    // ("gpu: Water.render"). Read back when the frame slot comes round again
    // (a few frames late) into Profiler::addGpuTime and, in a capture, the
    // "GPU" track. Zones may nest. -1 (and a no-op end) outside a frame, past
    // kMaxGpuZones in one frame, or when the GPU has no timestamps.
    static constexpr uint32_t kMaxGpuZones = 384; // a zone per GPU-stage call of each module, plus the engine passes
    // Starts a timed GPU zone; returns its id.
    int beginGpuZone(uint32_t profilerId);
    // Ends a timed GPU zone.
    void endGpuZone(int zone);
    // Times a GPU zone for as long as it exists.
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

    // Frames the CPU may be ahead of the GPU. Anything a module writes
    // from the CPU every frame (a dynamic vertex buffer, say) needs this
    // many copies, indexed by currentFrameIndex(): by the time
    // beginFrame() returns, the GPU is guaranteed done with that index's
    // previous use, but not with the other one.
    static constexpr int kMaxFramesInFlight = 2;
    // The number of the frame being recorded, to pick per-frame resources.
    uint32_t currentFrameIndex() const { return m_currentFrame; }
    // Keeps a GPU resource alive until every frame that may reference it
    // has finished on the GPU, then drops it. Use when an object that owns
    // buffers is removed mid-game (a fracture piece, a despawned model):
    //   renderer.retire(std::move(myBuffer));   // any unique_ptr/shared_ptr
    template <class T>
    void retire(std::unique_ptr<T> resource) { m_retired.retire(m_recordedFrames, std::shared_ptr<T>(std::move(resource))); }
    void retire(std::shared_ptr<void> resource) { m_retired.retire(m_recordedFrames, std::move(resource)); }
    // Frees everything retired now (the GPU must be idle). Application calls
    // it at shutdown while the GPU device wrapper and the modules a retired
    // object may reach (a HairRenderer releases bind groups) still exist.
    void releaseRetired() { m_retired.releaseAll(); }
    // Changes present mode; the swapchain is rebuilt at the start of the
    // next beginFrame() (never mid-frame, while a command buffer that
    // references the old one is being recorded).
    void setVSync(bool vsync);
    // Background colour, sRGB-authored: the scene is cleared to the light
    // that the current tone map shows as this colour. Default: near-black blue.
    void setClearColor(const glm::vec3& srgb);
    // The tone map, exposure and look the next frames are shown with
    // (kke::makePostParams); the Application sets them from its Lighting
    // every frame. Default: AgX at exposure 1, no look.
    void setPostParams(const PostParams& params);
    // The colour-blind correction (kke::Accessibility::colorMatrixRows): three rows, w of the first = 1 when on.
    void setColorRows(const std::array<glm::vec4, 3>& rows) { m_colorRows = rows; }
    const PostParams& postParams() const { return m_post; }
    // Inside the scene pass: clear color and depth of one part of the
    // image only (a picture-in-picture view drawn over another) and
    // point the viewport and scissor at it.
    void beginView(const VkRect2D& rect, bool clear);
    bool vsync() const;

    // Screenshots of what the player sees (3D and UI), for the benchmark's
    // best/worst-moment pictures. enableCapture() makes the swapchain
    // readable (rebuilt at the next beginFrame()); canCapture() says
    // whether it worked (the surface allows it, an 8- or 10-bit RGBA/BGRA format).
    // requestCapture() copies the next frame endFrame() presents; the
    // pixels arrive once the GPU has finished it, a frame or two later,
    // through takeCaptures(). Each copy costs a transfer on the GPU and a
    // memcpy of the image on the CPU, nothing else.
    struct FrameCapture {
        uint64_t tag = 0; // what requestCapture() was given
        uint32_t width = 0, height = 0;
        std::vector<uint8_t> rgba; // width * height * 4, top row first, alpha 255
        std::vector<uint16_t> rgb16; // with enableDeepCapture on a 10-bit swapchain: width * height * 3, 0..65535
    };
    // Starts keeping captures of frames.
    void enableCapture();
    // Captures also keep all ten bits of a 10-bit swapchain (FrameCapture::rgb16; KKE_SHOTS to .ppm files).
    void enableDeepCapture() { m_deepCapture = true; }
    bool canCapture() const;
    void requestCapture(uint64_t tag);
    // The seconds beginFrame() spent copying finished captures out of GPU memory since the
    // last call (0 when none arrived): the frame-rate readout leaves them out (kke/FpsCounter.h).
    double takeCaptureSeconds() { return std::exchange(m_captureSeconds, 0.0); }
    // VR (kke/modules/XrModule.h): with a size set, the frame is no longer
    // drawn at the window's size. The 3D scene and its tone map go into an
    // image of `extent` (both eyes side by side, at the headset's own
    // resolution), the overlay (HUDs, menus, panels) into a transparent
    // window-sized image of its own, and the window shows both: the eyes
    // fitted in, the overlay on top. {0, 0} goes back to the window.
    void setHeadsetOutput(VkExtent2D extent);
    // VR passthrough (XrModule::setPassthrough): the background is cleared
    // to black, no sky is drawn, and the tone-mapped image gets alpha 0
    // wherever nothing lit was drawn (premultiplied), so the headset shows
    // the real world there. The window shows it black.
    void setSeeThrough(bool on) { m_seeThrough = on; }
    bool seeThrough() const { return m_seeThrough; }
    bool headsetOutput() const { return m_headsetExtent.width > 0; }
    // FSR 3 frame generation (ENG-F14, Fsr3FrameGen; docs/RENDERING_PRINCIPLES.md
    // "Frame generation"): while FSR 3.1 upscales, each frame also makes a
    // picture halfway between the last frame and this one and shows it first,
    // so twice the frames reach the screen. The HUD is drawn over both (the
    // frame is tone-mapped and its overlay drawn into images of their own, as
    // for a headset, then put together twice). Off by default; nothing
    // happens without FSR 3.1 (render scale below 1), with a headset or with
    // fewer than three swapchain images.
    void setFrameGeneration(bool on) { m_frameGenWanted = on; }
    bool frameGeneration() const { return m_frameGenWanted; }
    bool frameGenerationRan() const { return m_frameGenActive; } // this frame
    uint64_t generatedFrames() const { return m_generatedFrames; }
    // What setFrameTap's function gets. Every image is in PRESENT_SRC_KHR
    // and must be left there. Without a headset output, `image` is the
    // window's (enableCapture() makes it readable) and `overlay` is null.
    struct TapImages {
        VkImage image = VK_NULL_HANDLE; // the tone-mapped frame (with a headset output: the eyes, no overlay)
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkExtent2D extent{};
        VkImage overlay = VK_NULL_HANDLE; // the overlay alone on transparent, premultiplied alpha
        VkExtent2D overlayExtent{};
    };
    // Called by endFrame() after the frame's last pass and before the
    // command buffer ends: a VR headset copies its eyes and its overlay
    // panel out here (kke/modules/XrModule.h). One at a time; an empty
    // function removes it.
    using FrameTap = std::function<void(VkCommandBuffer cmd, const TapImages& images)>;
    // Sets a function that gets each finished frame.
    void setFrameTap(FrameTap tap) { m_frameTap = std::move(tap); }
    // Hands over the frames captured so far.
    std::vector<FrameCapture> takeCaptures();

private:
    glm::vec3 m_clearSrgb{0.152f, 0.152f, 0.248f}; // linear 0.02, 0.02, 0.05
    glm::vec3 m_clearScene{0.0f}; // sceneClearColor(m_clearSrgb, m_post)
    PostParams m_post;
    Upscaler m_upscaler = Upscaler::Auto;
    Upscaler m_upscaledWith = Upscaler::Bilinear;
    std::unique_ptr<Fsr2Pass> m_fsr2;
    bool m_fsr2Failed = false;
    bool m_fsr3Failed = false; // then FSR 2
    bool m_fsr3Ran = false;
    Fsr2Camera m_fsr2Camera;
    bool m_fsr2CameraSet = false;
    glm::mat4 m_fsr2PrevViewProj{1.0f};
    bool m_fsr2HavePrev = false;
    bool m_fsr2Ran = false; // this frame's scene is already at display size
    std::function<void(const ObjectMotionPass&)> m_objectMotion;
    std::vector<std::pair<const void*, std::function<void(const ObjectMotionPass&)>>> m_extraObjectMotion;
    float m_upscaleSharpness = 0.2f;
    std::array<glm::vec4, 3> m_colorRows{ glm::vec4(1, 0, 0, 0), glm::vec4(0, 1, 0, 0), glm::vec4(0, 0, 1, 0) };

    void createSyncObjects();
    void createCommandBuffers();
    void createQueryPools();
    void recreateSwapChain();
    VkSemaphore renderFinished(uint32_t image);
    bool scaled() const { return m_renderScale < 1.0f; }
    void createScenePass();
    // The tone-map pass: its pipeline (against the swapchain's pass,
    // remade when the swapchain's format changes), sampler and one
    // descriptor set per frame in flight.
    void createPostPass();
    void destroyPostPass();
    void drawPostPass(VkCommandBuffer cmd);
    void ensureSceneTarget(uint32_t frame);
    void destroySceneTarget(uint32_t frame);

    Window& m_window;
    std::unique_ptr<VulkanDevice> m_device;
    std::unique_ptr<SmaaPass> m_smaa; // made the first time SMAA is on
    bool m_smaaOn = false;
    std::unique_ptr<BloomPass> m_bloom; // made the first time bloom is on
    std::shared_ptr<const ColorLut> m_lut;
    std::unique_ptr<ColorLutTexture> m_lutTexture, m_identityLut; // the LUT on the GPU; a 2^3 identity bound while there is none
    bool m_bloomOn = true;
    VkImageView m_bloomSource = VK_NULL_HANDLE; // this frame's bloom (GENERAL), or none
    std::unique_ptr<TaaPass> m_taa; // made the first time TAA is on
    std::unique_ptr<DofPass> m_dof; // made the first time depth of field is on
    bool m_dofOn = false;
    DofSettings m_dofSettings;
    glm::mat4 m_dofProj{1.0f};
    float m_dofDt = 0.0f;
    std::unique_ptr<MotionBlurPass> m_motionBlur; // made the first time motion blur is on
    bool m_motionBlurOn = false, m_motionBlurHavePrev = false;
    MotionBlurSettings m_motionBlurSettings;
    glm::mat4 m_motionBlurPrevViewProj{1.0f}; // last frame's camera, for the motion
    std::unique_ptr<DepthMapPass> m_depthMap; // made the first time occlusion culling is on
    std::unique_ptr<ShadingRatePass> m_shadingRatePass; // made with the first scene target, when the GPU has it (ENG-F06)
    ShadingRatePass& shadingRatePass();
    void recordShadingRate(VkCommandBuffer cmd);
    // Task 148d (Kees 2026-11-15: "vrs can stay on as a default, I barely see the difference"): adaptive at the
    // default strength unless the game asks otherwise (render.shadingRate) or the player picks another mode
    // (graphics.shadingRate "off", "foveated", "both"). The night street gained 2.7-3.4 ms of GPU.
    ShadingRateParams m_shadingRateGame{ ShadingRateMode::Adaptive, 0.5f, glm::vec2(0.5f) };
    std::string m_shadingRatePlayerMode = "game";
    float m_shadingRatePlayerStrength = 1.0f;
    bool m_shadingRateKeepStats = false, m_shadingRatePanelStats = false;
    bool m_shadingRateTiles = [] {
        const char* env = std::getenv("KKE_VRS_TILES");
        return env && *env && *env != '0';
    }();
    ShadingRateStats m_shadingRateStats;
    std::array<VkRect2D, 4> m_viewRects{}, m_lastViewRects{}; // beginView() this frame and last (foveated: a centre per view)
    uint32_t m_viewRectCount = 0, m_lastViewRectCount = 0;
    int m_lastColorFrame = -1; // the frame in flight whose finished scene colour the adaptive rates read
    bool m_occlusionOn = false, m_occlusionSingleView = true;
    const DepthMap* m_occlusionRead = nullptr; // this frame's, once read
    bool m_occlusionReadThisFrame = false;
    int m_lastDepthFrame = -1;                // the frame in flight whose depth lastFrameDepth() gives
    uint32_t m_lastDepthSamples = 1;
    bool m_taaOn = false, m_taaHavePrev = false;
    glm::mat4 m_taaViewProj{1.0f}, m_taaPrevViewProj{1.0f};
    VkImageView m_postSource = VK_NULL_HANDLE; // what the tone map reads this frame (the scene, or SMAA's or TAA's result)
    VkImageLayout m_postSourceLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    std::unique_ptr<SwapChain> m_swapChain;

    std::vector<VkCommandBuffer> m_commandBuffers;
    std::vector<VkSemaphore> m_imageAvailable;
    std::vector<VkSemaphore> m_renderFinished; // per swapchain image (renderFinished())
    std::vector<VkFence> m_inFlightFences;
    std::vector<VkQueryPool> m_timestampPools; // 2 timestamps per frame-in-flight: [0]=start, [1]=end
    std::vector<bool> m_timestampPoolHasData;
    // GPU zones: queries 2 + 2i (begin) and 3 + 2i (end) of the frame's pool.
    std::vector<std::vector<uint32_t>> m_gpuZoneIds; // per frame slot, the zones' profiler ids
    std::vector<double> m_submitUs;                  // per frame slot, Profiler time at submit
    bool m_recording = false;                        // between beginFrame() and endFrame()
    void collectGpuZones(uint32_t slot);

    uint32_t m_currentFrame = 0;
    // Frames recorded so far (successful beginFrame() calls).
    uint64_t m_recordedFrames = 0;
    FrameRetireQueue m_retired;
    bool m_recreatePending = false;
    uint32_t m_currentImageIndex = 0;

    // Screenshots (requestCapture): one readback buffer per frame slot.
    struct CaptureSlot {
        std::unique_ptr<Buffer> buffer;
        VkDeviceSize size = 0;
        VkExtent2D extent{};
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint64_t tag = 0;
        bool pending = false;
    };
    std::array<CaptureSlot, kMaxFramesInFlight> m_captureSlots;
    std::vector<uint64_t> m_captureRequests;
    FrameTap m_frameTap;
    // setHeadsetOutput(): per frame slot, the eyes' image and the overlay's,
    // each with its own depth, drawn with the swapchain's passes.
    struct OutputTarget {
        VkExtent2D extent{};
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkImage color = VK_NULL_HANDLE, depth = VK_NULL_HANDLE;
        VmaAllocation colorAlloc = VK_NULL_HANDLE, depthAlloc = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE, depthView = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
    };
    VkExtent2D m_headsetExtent{};
    bool m_seeThrough = false;
    OutputTarget m_eyeTargets[kMaxFramesInFlight], m_overlayTargets[kMaxFramesInFlight];
    std::unique_ptr<Pipeline> m_mirrorPipeline;
    VkFormat m_mirrorFormat = VK_FORMAT_UNDEFINED;
    VkDescriptorSetLayout m_mirrorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_mirrorPool = VK_NULL_HANDLE;
    // The eyes or picture and its overlay, the generated picture and its overlay (a set isn't rewritten while bound).
    VkDescriptorSet m_mirrorSets[kMaxFramesInFlight][4] = {};
    void ensureOutputTarget(OutputTarget& t, VkExtent2D extent);
    void destroyOutputTarget(OutputTarget& t);
    void destroyHeadsetOutput();
    void beginHeadsetOverlay(VkCommandBuffer cmd);
    void drawHeadsetMirror(VkCommandBuffer cmd);
    // The tone-mapped picture's size when it isn't drawn into the window directly.
    VkExtent2D offscreenExtent() const;
    void ensureMirror();
    // `picture` fitted into `framebuffer` (a swapchain image), this frame's overlay over it.
    // pictureSet 0 uses overlay set 1, 2 uses 3.
    void drawMirror(VkCommandBuffer cmd, VkFramebuffer framebuffer, uint32_t pictureSet, VkImageView picture, VkImageLayout layout,
                    VkExtent2D pictureExtent);
    // Frame generation (setFrameGeneration): RendererFrameGen.cpp.
    struct GenImage {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D extent{};
        VkFormat format = VK_FORMAT_UNDEFINED;
        bool fresh = true; // still UNDEFINED
    };
    bool m_frameGenWanted = false, m_frameGenActive = false, m_frameGenWasActive = false, m_frameGenLogged = false;
    std::unique_ptr<class Fsr3FrameGen> m_frameGen;
    GenImage m_genImages[kMaxFramesInFlight];
    VkSemaphore m_genAvailable[kMaxFramesInFlight] = {};
    uint32_t m_genImageIndex = 0;
    bool m_genAcquired = false; // this frame: a second swapchain image holds the generated picture
    uint64_t m_frameGenId = 0, m_generatedFrames = 0;
    double m_lastPresentMs = 0.0, m_presentIntervalMs = 0.0;
    void ensureGenImage(GenImage& g, VkExtent2D extent, VkFormat format);
    void destroyFrameGen();
    void recordFrameGeneration(VkCommandBuffer cmd);
    void pacePresent(); // between the generated picture's present and this frame's
    std::vector<FrameCapture> m_captured;
    double m_captureSeconds = 0.0;
    bool m_deepCapture = false;
    void recordCapture(VkCommandBuffer cmd);
    void collectCapture(uint32_t frame);
    float m_lastGpuFrameTimeMs = -1.0f;

    // The 3D pass draws into an HDR image per frame in flight (smaller at
    // a render scale below 1), which the tone-map pass reads in
    // beginOverlayPass(). Created on first use.
    float m_renderScale = 1.0f;
    std::optional<VkRect2D> m_displayRectWanted;
    uint32_t m_msaa = 1;
    bool m_inScenePass = false;
    bool m_depthReadable = false;
    bool m_overlayOpen = false; // beginOverlayPass() opened the swapchain's pass this frame
    VkRenderPass m_scenePass = VK_NULL_HANDLE;
    VkRenderPass m_scenePassSplit = VK_NULL_HANDLE, m_scenePassResume = VK_NULL_HANDLE; // pauseScenePass()
    VkFormat m_scenePassFormats[2] = {};
    uint32_t m_scenePassSamples = 0;
    bool m_scenePassDepthStored = false;
    struct SceneTarget {
        VkExtent2D extent{};
        // color: single-sample, read by the tone-map pass. msaaColor: only with
        // MSAA, resolved into color at the end of the pass.
        VkImage color = VK_NULL_HANDLE, depth = VK_NULL_HANDLE, msaaColor = VK_NULL_HANDLE;
        VmaAllocation colorAlloc = VK_NULL_HANDLE, depthAlloc = VK_NULL_HANDLE, msaaColorAlloc = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE, depthView = VK_NULL_HANDLE, msaaColorView = VK_NULL_HANDLE;
        VkImageView depthSampleView = VK_NULL_HANDLE; // depth aspect only, when the depth is readable
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
    };
    SceneTarget m_sceneTargets[kMaxFramesInFlight];

    std::unique_ptr<Pipeline> m_postPipeline;
    VkFormat m_postFormat = VK_FORMAT_UNDEFINED;
    VkSampler m_postSampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_postSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_postPool = VK_NULL_HANDLE;
    VkDescriptorSet m_postSets[kMaxFramesInFlight] = {};
};

} // namespace kke
