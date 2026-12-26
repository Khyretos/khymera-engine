#pragma once
// Credit: see khy/Smaa.h.

#include "VulkanDevice.h"
#include "SwapChain.h"
#include "Buffer.h"
#include "khy/Renderer.h"
#include "khy/DepthOfField.h"
#include "khy/FrameRetireQueue.h"
#include "khy/MotionBlur.h"
#include "khy/Occlusion.h"
#include "khy/ShadingRate.h"
#include "khy/ToneMap.h"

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

namespace khy {

class Window;
class Pipeline;

// The image the overlay (UI) draws into this frame, and how to draw into it
// again after leaving its pass: khy::RmlVulkanRenderInterface's UI layers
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
class FxaaPass;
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
class VulkanRenderer final : public Renderer {
public:
    explicit VulkanRenderer(Window& window);
    ~VulkanRenderer() override;

    glm::uvec2 size() const override { const VkExtent2D e = extent(); return { e.width, e.height }; }
    glm::uvec2 renderSize() const override { const VkExtent2D e = renderExtent(); return { e.width, e.height }; }
    glm::uvec2 displaySize() const override { const VkExtent2D e = displayExtent(); return { e.width, e.height }; }
    const DepthMap* occlusionMap() override;
    bool shadingRateAvailable() const override { return m_device->shadingRateImage(); }
    bool fsr2Wanted() const override;
    bool useFsr3() const override;
    glm::vec2 fsr2Jitter(uint32_t frame) const override;
    void setColorLut(std::shared_ptr<const ColorLut> lut) override;
    std::optional<PixelRect> displayRect() const override;
    // The same rect in Vulkan's words.
    std::optional<VkRect2D> displayRectVk() const;
    std::optional<VkRect2D> presentRectVk() const; // the tone map's and overlay's rect this frame (setPresentRect, G784)
    void setMsaaSamples(uint32_t samples) override;
    int beginGpuZone(uint32_t profilerId) override;
    void endGpuZone(int zone) override;
    void setVSync(bool vsync) override;
    bool vsync() const override;
    void enableCapture() override;
    bool canCapture() const override;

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
    // `again`: another pause follows in this frame (KHY_SCENE_SPLIT_PASSES), so the resumed pass stores its colour and
    // depth too; otherwise a depth nobody reads after the pass is dropped at its end, as before.
    void resumeScenePass(bool again = false);
    struct SceneImages {
        VkImageView color = VK_NULL_HANDLE; // single-sample HDR (kSceneColorFormat)
        VkImageView depth = VK_NULL_HANDLE; // depth aspect only; null unless sceneDepthReadable()
        VkExtent2D extent{};
        uint32_t depthSamples = 1;          // multisampled with MSAA: read sample 0 (sampler2DMS)
        VkImage colorImage = VK_NULL_HANDLE; // the image `color` views (also a storage image: PathTracePass writes it)
    };
    // This frame's scene images (between beginFrame and endFrame).
    SceneImages sceneImages() const;
    // The last finished frame's depth (ENG-F11: GPU particles bounce off it),
    // in DEPTH_STENCIL_READ_ONLY, with the viewProj it was drawn with; a null
    // view when there is none (the depth isn't kept, the first frame).
    SceneDepth lastFrameDepth() const override;

    // A full-rate shading-rate image for offscreen framebuffers of passes
    // made with createSceneCompatiblePass (they have the attachment too, so
    // every scene pipeline works in them): add it as the last attachment.
    // Null when there is no shading-rate image.
    VkImageView flatShadingRateView();
    // Size of the 3D image: displayExtent() times the render scale.
    VkExtent2D renderExtent() const;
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
    bool outputEncodesSrgb() const override { return m_swapChain->encodesSrgb(); }
    // The image the overlay draws into this frame (call between beginFrame
    // and endFrame).
    OverlayTarget overlayTarget() const;
    // The same for an extra window while its overlay draws (setWindowOverlay, G640): its swapchain image this frame.
    // Empty (no image) for a window that is not open or holds no image this frame.
    OverlayTarget windowOverlayTarget(int windowId) const;

    // A new render pass laid out like the scene pass (same formats, sample
    // count, resolve and subpass dependency), so every scene pipeline works
    // in it; its single-sample colour ends in colorFinalLayout. For
    // offscreen views of the scene (thumbnails). Caller destroys it.
    // `kind`: Split keeps the colour and depth (stored) for a Resume pass,
    // which loads them instead of clearing; ResumeKeep loads and keeps them, for a pause after it.
    enum class PassKind : uint8_t { Whole, Split, Resume, ResumeKeep };
    VkRenderPass createSceneCompatiblePass(VkImageLayout colorFinalLayout, PassKind kind = PassKind::Whole);
    VkExtent2D extent() const { return m_swapChain->extent(); }
    bool hasStencil() const { return m_swapChain->hasStencil(); }
    // The scene pass's attachment formats: an offscreen pass with the same
    // ones (and the same subpass dependency) can use every scene pipeline.
    // The colour holds scene light; khy::toneMapCpu() turns it into display
    // colour on the CPU, as the tone-map pass does on the GPU.
    static constexpr VkFormat kSceneColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    // The colour format of the image.
    VkFormat colorFormat() const { return kSceneColorFormat; }
    // The depth format.
    VkFormat depthFormat() const { return m_swapChain->depthFormat(); }
    // How many images the swap chain has.
    uint32_t swapChainImageCount() const { return static_cast<uint32_t>(m_swapChain->imageCount()); }

    // The Vulkan device.
    VulkanDevice& device() { return *m_device; }



    // Inside the scene pass: clear color and depth of one part of the
    // image only (a picture-in-picture view drawn over another) and
    // point the viewport and scissor at it.
    void beginView(const VkRect2D& rect, bool clear);

    // VR (khy/modules/XrModule.h): with a size set, the frame is no longer
    // drawn at the window's size. The 3D scene and its tone map go into an
    // image of `extent` (both eyes side by side, at the headset's own
    // resolution), the overlay (HUDs, menus, panels) into a transparent
    // window-sized image of its own, and the window shows both: the eyes
    // fitted in, the overlay on top. {0, 0} goes back to the window.
    void setHeadsetOutput(VkExtent2D extent);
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
    // panel out here (khy/modules/XrModule.h). One at a time; an empty
    // function removes it.
    using FrameTap = std::function<void(VkCommandBuffer cmd, const TapImages& images)>;
    // Sets a function that gets each finished frame.
    void setFrameTap(FrameTap tap) { m_frameTap = std::move(tap); }

    // G640: more OS windows (Window::openExtra) shown from this device, each with a swapchain of its own. While one
    // is open the frame is a canvas (khy/Viewports.h windowCanvas): the views of every window are drawn into one
    // scene image, the windows side by side, and each window shows its own part through the tone map; the main
    // window keeps its overlay (UI, panels). False, with the reason logged, when this GPU cannot show that window.
    bool addWindowOutput(int windowId);
    // Stops drawing into that window and frees its swapchain and surface (one wait for the GPU). Unknown ids: nothing.
    void removeWindowOutput(int windowId);
    // The windows a frame is drawn for: their ids (0, the main window, first, then the extra ones in the order they
    // were added) and where each sits in the canvas. A minimised window has a part of size 0.
    struct Canvas {
        std::vector<int> ids;
        WindowCanvas layout;
    };
    // The canvas this frame (or the next one, between frames), from the swapchains' sizes.
    Canvas canvas() const;
    // True while frames draw into more than the main window.
    bool canvasActive() const;
    // Frames shown in a window so far (0: the main window): the two-window proof's frame rate per window.
    uint64_t windowPresents(int windowId) const;
    // What draws over an extra window's picture (a player's own HUD, CB): called in that window's own pass, after
    // its part of the picture, with the viewport on the whole window. Only called when that window's colour and depth
    // formats are the main window's, so pipelines made for overlayRenderPass() draw in it.
    using WindowOverlay = std::function<void(int windowId, VkCommandBuffer cmd, VkExtent2D extent)>;
    // Sets it (an empty function: none).
    void setWindowOverlay(WindowOverlay overlay) { m_windowOverlay = std::move(overlay); }

private:
    std::unique_ptr<Fsr2Pass> m_fsr2;
    bool m_fsr2Failed = false;
    bool m_fsr3Failed = false; // then FSR 2
    bool m_fsr3Ran = false;
    glm::mat4 m_fsr2PrevViewProj{1.0f};
    bool m_fsr2HavePrev = false;
    bool m_fsr2Ran = false; // this frame's scene is already at display size

    void createSyncObjects();
    void createCommandBuffers();
    void createQueryPools();
    // Makes the swapchain again, or keeps the old one and tries again next frame while the window has no size (minimised).
    void recreateSwapChain();
    // True when this frame has nothing to draw into (src/DrawSkip.h): the main window is minimised.
    bool nothingToDrawInto() const;
    // A frame that isn't drawn still finishes what earlier ones left: captures, and resources waiting to be destroyed.
    void finishEarlierFrames();
    VkSemaphore renderFinished(uint32_t image);
    // The scale in use: the requested one, lowered so the picture stays within the pixel budget (never below the clamp).
    float effectiveScale() const;
    bool scaled() const { return effectiveScale() < 1.0f; }
    bool autoMayBeTemporal() const;
    void createScenePass();
    // The tone-map pass: its pipeline (against the swapchain's pass,
    // remade when the swapchain's format changes), sampler and one
    // descriptor set per frame in flight.
    void createPostPass();
    void destroyPostPass();
    void drawPostPass(VkCommandBuffer cmd);
    void ensureSceneTarget(uint32_t frame);
    void destroySceneTarget(uint32_t frame, bool later = false); // later: hand it to the device's deferred list (a resize)

    Window& m_window;
    std::unique_ptr<VulkanDevice> m_device;
    std::unique_ptr<SmaaPass> m_smaa; // made the first time SMAA is on
    std::unique_ptr<FxaaPass> m_fxaa; // made the first time FXAA is on (PF10)
    std::unique_ptr<BloomPass> m_bloom; // made the first time bloom is on
    std::unique_ptr<ColorLutTexture> m_lutTexture, m_identityLut; // the LUT on the GPU; a 2^3 identity bound while there is none
    VkImageView m_bloomSource = VK_NULL_HANDLE; // this frame's bloom (GENERAL), or none
    std::unique_ptr<TaaPass> m_taa; // made the first time TAA is on
    std::unique_ptr<DofPass> m_dof; // made the first time depth of field is on
    std::unique_ptr<MotionBlurPass> m_motionBlur; // made the first time motion blur is on
    bool m_motionBlurHavePrev = false;
    glm::mat4 m_motionBlurPrevViewProj{1.0f}; // last frame's camera, for the motion
    std::unique_ptr<DepthMapPass> m_depthMap; // made the first time occlusion culling is on
    std::unique_ptr<ShadingRatePass> m_shadingRatePass; // made with the first scene target, when the GPU has it (ENG-F06)
    ShadingRatePass& shadingRatePass();
    void recordShadingRate(VkCommandBuffer cmd);
    // Task 148d (Kees 2026-11-15: "vrs can stay on as a default, I barely see the difference"): adaptive at the
    // default strength unless the game asks otherwise (render.shadingRate) or the player picks another mode
    // (graphics.shadingRate "off", "foveated", "both"). The night street gained 2.7-3.4 ms of GPU.
    std::array<VkRect2D, 4> m_viewRects{}, m_lastViewRects{}; // beginView() this frame and last (foveated: a centre per view)
    uint32_t m_viewRectCount = 0, m_lastViewRectCount = 0;
    int m_lastColorFrame = -1; // the frame in flight whose finished scene colour the adaptive rates read
    const DepthMap* m_occlusionRead = nullptr; // this frame's, once read
    bool m_occlusionReadThisFrame = false;
    int m_lastDepthFrame = -1;                // the frame in flight whose depth lastFrameDepth() gives
    uint32_t m_lastDepthSamples = 1;
    bool m_taaHavePrev = false;
    glm::mat4 m_taaPrevViewProj{1.0f};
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

    // Frames recorded so far (successful beginFrame() calls).
    bool m_recreatePending = false;
    bool m_frameGivenUp = false; // beginFrame() came back empty-handed: the next one waits for every slot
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
    bool m_frameGenWasActive = false, m_frameGenLogged = false;
    std::unique_ptr<class Fsr3FrameGen> m_frameGen;
    GenImage m_genImages[kMaxFramesInFlight];
    VkSemaphore m_genAvailable[kMaxFramesInFlight] = {};
    uint32_t m_genImageIndex = 0;
    bool m_genAcquired = false; // this frame: a second swapchain image holds the generated picture
    uint64_t m_frameGenId = 0;
    double m_lastPresentMs = 0.0, m_presentIntervalMs = 0.0;
    void ensureGenImage(GenImage& g, VkExtent2D extent, VkFormat format);
    void destroyFrameGen();
    void recordFrameGeneration(VkCommandBuffer cmd);
    void pacePresent(); // between the generated picture's present and this frame's
    void recordCapture(VkCommandBuffer cmd);
    void collectCapture(uint32_t frame);

    // The 3D pass draws into an HDR image per frame in flight (smaller at
    // a render scale below 1), which the tone-map pass reads in
    // beginOverlayPass(). Created on first use.
    bool m_inScenePass = false;
    bool m_overlayOpen = false; // beginOverlayPass() opened the swapchain's pass this frame
    VkRenderPass m_scenePass = VK_NULL_HANDLE;
    VkRenderPass m_scenePassSplit = VK_NULL_HANDLE, m_scenePassResume = VK_NULL_HANDLE; // pauseScenePass()
    VkRenderPass m_scenePassResumeKeep = VK_NULL_HANDLE; // resumeScenePass(true)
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
    // The tone map's pipeline for a pass of this colour format (the main window's, or an extra window's).
    Pipeline& postPipelineFor(VkRenderPass pass, VkFormat format, std::unique_ptr<Pipeline>& slot, VkFormat& slotFormat);
    // The tone map's draw with this frame's set (written by drawPostPass) into the pass that is open.
    void drawPostTriangle(VkCommandBuffer cmd, Pipeline& pipeline, bool encodesSrgb);

    // addWindowOutput's windows (G640).
    struct WindowOutput {
        int id = 0;
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        std::unique_ptr<SwapChain> swapChain;
        std::vector<VkSemaphore> renderFinished; // per swapchain image
        std::array<VkSemaphore, kMaxFramesInFlight> imageAvailable{};
        uint32_t imageIndex = 0;
        bool acquired = false; // this frame holds one of its images
        bool recreate = false;
        uint64_t presents = 0;
        std::unique_ptr<Pipeline> postPipeline; // the tone map against its pass
        VkFormat postFormat = VK_FORMAT_UNDEFINED;
    };
    std::vector<std::unique_ptr<WindowOutput>> m_windowOutputs;
    uint64_t m_mainPresents = 0;
    WindowOverlay m_windowOverlay;
    bool m_canvasNoted = false; // the log said once why the canvas is off (a headset output)
    void acquireWindowOutputs();
    void drawWindowOutputs(VkCommandBuffer cmd);
    void presentWindowOutputs();
    void recreateWindowOutput(WindowOutput& w);
    VkSemaphore windowRenderFinished(WindowOutput& w, uint32_t image);
    void destroyWindowOutput(WindowOutput& w); // the device is idle and its deferred list empty
    VkSampler m_postSampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_postSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_postPool = VK_NULL_HANDLE;
    VkDescriptorSet m_postSets[kMaxFramesInFlight] = {};
};

} // namespace khy
