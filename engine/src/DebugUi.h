#pragma once

#include "khy/FpsCounter.h"

#include "khy/UiProfile.h"
#include "khy/rhi/CommandList.h"
#include "khy/rhi/Device.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace khy {

class Window;
struct InputEvent;

// Runs Dear ImGui on the engine's window and input (khy::Window, khy::InputEvent) and draws it with a renderer for the
// GPU in use (engine/src/backends/imgui/DebugUi.cpp; the GL one there, the Vulkan one in backends/imgui/vulkan/). It
// never sees the window library or the graphics API itself: Application makes it with makeDebugUi
// (backends/imgui/vulkan/DebugUiVulkan.h) or the Gl constructor. Panels draw
// through khy/Gui.h; nothing outside the backend folder touches an ImGui header — same rule as Window.h hiding SDL3, so ImGui
// stays swappable/removable as its own lego piece.
class DebugUi {
public:
    // How the panels reach the GPU (backends/imgui/ImGuiRenderer.h). `make` runs once ImGui is set up.
    // targetEncoded: the target is UNORM (10-bit) or the GL back buffer, so ImGui's sRGB colours are written as they are
    // instead of converted to linear first.
    struct Renderer;
    DebugUi(Window& window, bool targetEncoded, const std::function<std::unique_ptr<Renderer>()>& make);
    // The GL tier (khy/GlFrame.h): ImGui's GL3 backend, drawn over the
    // window's back buffer (its colours written as they are).
    struct Gl {
        bool es = false;
    };
    DebugUi(Window& window, Gl gl);
    ~DebugUi();

    DebugUi(const DebugUi&) = delete;
    DebugUi& operator=(const DebugUi&) = delete;

    // True when the panels' target encodes to sRGB itself (an sRGB swapchain): a picture shown in a panel is then an sRGB
    // texture (sampled as linear, encoded again on the way out). False for a UNORM (10-bit) target or the GL back buffer:
    // there the picture's stored values must reach the screen as they are, so it is uploaded as plain (UNORM) data.
    // Kees 2026-11-24 on the PC's 10-bit screen: the logo came out too deep (decoded twice).
    bool targetIsSrgb() const { return m_linear; }

    // Call once per frame before building any ImGui:: UI calls.
    // `safe` = the part of the `frameW` x `frameH` pixel frame the panels
    // keep to (Application::uiSafeRect): it becomes ImGui's work area, so
    // docked, placed and menu-bar windows stay clear of notches and bars.
    void beginFrame(const ScreenRect& safe, float frameW, float frameH);

    // Hands an input event to the tool UI (keys, typed text, the mouse, window focus). Application calls it for every
    // event from Window::pollEvents(), so main.cpp never touches an ImGui header itself.
    void processEvent(const InputEvent& event);

    // Records the panels into `list`. Must be called inside the pass the renderer was made for (the overlay pass), before
    // it ends.
    void render(rhi::CommandList& list);
    // The GL tier: draws into the bound framebuffer (the window's).
    void renderGl();

    // Hidden: ImGui still runs its frame (modules' renderUi() calls stay
    // valid) but nothing is drawn and it ignores the mouse, so it can't
    // block clicks meant for the game or RmlUi.
    void setVisible(bool visible);

    // A picture on the GPU (in the shader-read layout) as a texture the tool UI draws (gui::image): the id to draw it by
    // (0 when the renderer can't). Give it back with removeTexture before the texture goes.
    static uint64_t addTexture(const rhi::TextureRef& texture);
    static void removeTexture(uint64_t texture);

    // Draws a main menu bar each frame before the dock space (the live
    // editor's). Empty: none.
    void setMenuBar(std::function<void()> draw) { m_menuBar = std::move(draw); }
    // The screen's dock space (0 until the first visible frame).
    unsigned dockSpaceId() const { return m_dockId; }
    // Applies a saved panel layout (imgui.ini text) before the next frame:
    // ImGui only takes one between frames.
    void loadLayout(std::string ini) { m_pendingLayout = std::move(ini); }
    // While held, ImGui keeps the panel layout to itself instead of writing it to the layout file (G927: a layout squeezed
    // into a window 32 x 36 for a moment was saved, and the next start opened with it). Released: saved as usual.
    void holdLayoutSave(bool hold);
    bool visible() const { return m_visible; }
    // A panel is under the mouse or being dragged: the game leaves the click alone.
    bool wantsMouse() const;
    bool wantsText() const;
    bool hasPopup() const; // a popup or menu is open (Escape closes it)

    // The frame-rate readout (khy/FpsCounter.h): 0 off, 1 the number, 2 with the
    // frame time and the slowest frame. Drawn top left over everything, also
    // while the panels are hidden and in shipping builds. KHY_FPS=0/1/2 wins
    // over what the settings say. A phone build draws it as a small overlay instead: the number alone, no box, in the
    // strip outside the safe area beside the camera cutout, taking no room (drawFpsSmall; KHY_FPS_SMALL=0/1, KHY_FPS_CORNER=tl|tr|bl|br for a PC check).
    void setFpsCounter(int mode);
    // G650: the build's commit over every frame of a filmed or test run (khy/BuildCommit.h buildStampOnScreen).
    void drawBuildStamp();
    int fpsCounter() const { return m_fpsMode; }
    const FpsCounter& fps() const { return m_fps; }
    // Seconds the frame loop spent saving pictures for a recording (KHY_SHOTS): the readout
    // leaves them out of the frame they fell in, so a video shows the game's own frame rate.
    void addFrameSaving(double seconds) { m_savingPending += seconds; }
    // Where the readout's box ends, as a fraction of the window's height (0 when it's off):
    // what a panel in the top left corner keeps under (DemoPanelModule).
    // The small overlay (phones, KHY_FPS_SMALL=1) takes no room: 0.
    float fpsBoxBottom() const { return m_fpsMode > 0 && !m_fpsSmall ? m_fpsBottom : 0.0f; }
    // The readout's top-left corner in pixels (the live editor puts it in its scene view,
    // where the game is drawn); a negative x puts it back in the window's corner.
    void setFpsCorner(float x, float y) {
        m_fpsCornerX = x;
        m_fpsCornerY = y;
    }
    // The phone's small readout in a screen corner ("tl", "tr", "bl" or "br") `margin` in from both its edges (a share of
    // the screen's short side; ui.fpsCorner, CB's phone HUD: 10 dp, Kees 2026-12-15 10:53). "": the strip beside the
    // camera cutout again. KHY_FPS_CORNER still wins.
    void setFpsSmallCorner(const std::string& corner, float margin) {
        m_fpsGameCorner = corner;
        m_fpsGameMargin = margin;
    }
    // The corner setFpsSmallCorner gave, "" for none.
    const std::string& fpsSmallCorner() const { return m_fpsGameCorner; }

private:
    void drawFps();
    void drawFpsSmall(unsigned colour); // the phone's overlay: the number in a corner, no box, takes no room
    void draw(rhi::CommandList* list); // the GL tier: no list
    void newPlatformFrame(); // the window's size, the clock, the mouse leaving, the pointer's look, text input
    Window* m_window = nullptr;
    double m_lastTime = 0.0;          // seconds on a steady clock at the last frame (0: none yet)
    int m_buttonsDown = 0;            // ImGui mouse buttons held (bit per button)
    bool m_mouseWasOver = false;
    bool m_textInputOn = false;       // this UI started the window's text input (a field is being typed in)
    std::unique_ptr<Renderer> m_renderer;
    bool m_visible = true;
    bool m_linear = true;     // ImGui colours converted to linear (see DebugUi.cpp)
    FpsCounter m_fps;
    int m_fpsMode = 0;
    int m_fpsEnv = -1;        // KHY_FPS, -1 when unset
    int m_fpsLogged = -1;     // the mode the log last named (fpsReadoutLine), -1: none yet
    float m_fpsBottom = 0.0f;
    bool m_fpsSmall = false;            // the small overlay: phone builds, KHY_FPS_SMALL=0/1 overrides
    std::string m_fpsSmallCorner;       // KHY_FPS_CORNER=tl|tr|bl|br; empty: the strip beside the cutout (fpsOverlaySpot)
    float m_fpsCornerX = -1.0f, m_fpsCornerY = 0.0f; // setFpsCorner
    std::string m_fpsGameCorner;                     // setFpsSmallCorner
    float m_fpsGameMargin = 0.0f;                    // setFpsSmallCorner, a share of the short side
    double m_savingPending = 0.0; // added since ImGui last read its clock
    float m_savingFrame = 0.0f;   // the part inside this frame's io.DeltaTime
    std::function<void()> m_menuBar;
    unsigned m_dockId = 0;
    std::string m_pendingLayout;
};

} // namespace khy
