#pragma once

#include "kke/FpsCounter.h"

#include "kke/UiProfile.h"
#include "kke/rhi/NativeHandles.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace kke {

class Window;
class VulkanDevice;
struct InputEvent;

// Runs Dear ImGui on the engine's window and input (kke::Window, kke::InputEvent) and draws it with its Vulkan or GL
// renderer (engine/src/backends/imgui/DebugUi.cpp). It never sees the window library itself. Panels draw
// through kke/Gui.h; nothing outside the backend folder touches an ImGui header — same rule as Window.h hiding SDL3, so ImGui
// stays swappable/removable as its own lego piece.
class DebugUi {
public:
    // targetEncoded: the swapchain is UNORM (10-bit), so ImGui's sRGB colours
    // are written as they are instead of converted to linear first.
    DebugUi(Window& window, VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount, bool targetEncoded = false);
    // The GL tier (kke/GlFrame.h): ImGui's GL3 backend, drawn over the
    // window's back buffer (its colours written as they are).
    struct Gl {
        bool es = false;
    };
    DebugUi(Window& window, Gl gl);
    ~DebugUi();

    DebugUi(const DebugUi&) = delete;
    DebugUi& operator=(const DebugUi&) = delete;

    // Call once per frame before building any ImGui:: UI calls.
    // `safe` = the part of the `frameW` x `frameH` pixel frame the panels
    // keep to (Application::uiSafeRect): it becomes ImGui's work area, so
    // docked, placed and menu-bar windows stay clear of notches and bars.
    void beginFrame(const ScreenRect& safe, float frameW, float frameH);

    // Hands an input event to the tool UI (keys, typed text, the mouse, window focus). Application calls it for every
    // event from Window::pollEvents(), so main.cpp never touches an ImGui header itself.
    void processEvent(const InputEvent& event);

    // Records ImGui's draw data into cmd. Must be called while a render
    // pass compatible with the one passed to the constructor is active,
    // and before vkCmdEndRenderPass.
    void render(VkCommandBuffer cmd);
    // The GL tier: draws into the bound framebuffer (the window's).
    void renderGl();

    // Hidden: ImGui still runs its frame (modules' renderUi() calls stay
    // valid) but nothing is drawn and it ignores the mouse, so it can't
    // block clicks meant for the game or RmlUi.
    void setVisible(bool visible);

    // A picture on the GPU (in the shader-read layout) as a texture the tool UI draws (gui::image): the id to draw it by.
    // Give it back with removeTexture before the view goes.
    static uint64_t addTexture(VkImageView view);
    static void removeTexture(uint64_t texture);

    // Draws a main menu bar each frame before the dock space (the live
    // editor's). Empty: none.
    void setMenuBar(std::function<void()> draw) { m_menuBar = std::move(draw); }
    // The screen's dock space (0 until the first visible frame).
    unsigned dockSpaceId() const { return m_dockId; }
    // Applies a saved panel layout (imgui.ini text) before the next frame:
    // ImGui only takes one between frames.
    void loadLayout(std::string ini) { m_pendingLayout = std::move(ini); }
    bool visible() const { return m_visible; }
    // A panel is under the mouse or being dragged: the game leaves the click alone.
    bool wantsMouse() const;
    bool wantsText() const;

    // The frame-rate readout (kke/FpsCounter.h): 0 off, 1 the number, 2 with the
    // frame time and the slowest frame. Drawn top left over everything, also
    // while the panels are hidden and in shipping builds. KKE_FPS=0/1/2 wins
    // over what the settings say.
    void setFpsCounter(int mode);
    int fpsCounter() const { return m_fpsMode; }
    const FpsCounter& fps() const { return m_fps; }
    // Seconds the frame loop spent saving pictures for a recording (KKE_SHOTS): the readout
    // leaves them out of the frame they fell in, so a video shows the game's own frame rate.
    void addFrameSaving(double seconds) { m_savingPending += seconds; }
    // Where the readout's box ends, as a fraction of the window's height (0 when it's off):
    // what a panel in the top left corner keeps under (DemoPanelModule).
    float fpsBoxBottom() const { return m_fpsMode > 0 ? m_fpsBottom : 0.0f; }
    // The readout's top-left corner in pixels (the live editor puts it in its scene view,
    // where the game is drawn); a negative x puts it back in the window's corner.
    void setFpsCorner(float x, float y) {
        m_fpsCornerX = x;
        m_fpsCornerY = y;
    }

private:
    void drawFps();
    void renderForegroundOnly(VkCommandBuffer cmd);
    void newPlatformFrame(); // the window's size, the clock, the mouse leaving, the pointer's look, text input
    Window* m_window = nullptr;
    VulkanDevice* m_device = nullptr; // null on the GL tier
    double m_lastTime = 0.0;          // seconds on a steady clock at the last frame (0: none yet)
    int m_buttonsDown = 0;            // ImGui mouse buttons held (bit per button)
    bool m_mouseWasOver = false;
    bool m_textInputOn = false;       // this UI started the window's text input (a field is being typed in)
    VkDescriptorPool m_descriptorPool{};
    bool m_visible = true;
    bool m_linear = true;     // ImGui colours converted to linear (see DebugUi.cpp)
    FpsCounter m_fps;
    int m_fpsMode = 0;
    int m_fpsEnv = -1;        // KKE_FPS, -1 when unset
    float m_fpsBottom = 0.0f;
    float m_fpsCornerX = -1.0f, m_fpsCornerY = 0.0f; // setFpsCorner
    double m_savingPending = 0.0; // added since ImGui last read its clock
    float m_savingFrame = 0.0f;   // the part inside this frame's io.DeltaTime
    std::function<void()> m_menuBar;
    unsigned m_dockId = 0;
    std::string m_pendingLayout;
};

} // namespace kke
