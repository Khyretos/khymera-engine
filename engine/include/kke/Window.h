#pragma once

#include <volk.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <string>
#include <vector>
#include <functional>
#include <cstdint>

namespace kke {

class Window {
public:
    using EventCallback = std::function<void(const SDL_Event&)>;

    // Per-frame mouse state. Deltas are "since the last pollEvents() call",
    // not since button-down — accumulate them yourself (see
    // OrbitCameraModule) if you need total drag distance.
    struct MouseState {
        float deltaX = 0.0f;
        float deltaY = 0.0f;
        float scrollDelta = 0.0f;
        bool leftButtonDown = false;
        bool rightButtonDown = false;
        bool middleButtonDown = false;
        // Cursor position in window points (multiply by pixelsPerPoint()
        // for framebuffer pixels, e.g. for picking).
        float x = 0.0f;
        float y = 0.0f;
    };

    Window(const std::string& title, uint32_t width, uint32_t height);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Required instance extensions for creating a surface on this platform.
    std::vector<const char*> getRequiredInstanceExtensions() const;

    VkSurfaceKHR createSurface(VkInstance instance) const;

    // The Vulkan library this window loaded itself (kke/VulkanLibrary.h:
    // MoltenVK from a Mac bundle, or KKE_VULKAN_LIBRARY), empty when the
    // system's loader is used; VulkanDevice then starts volk from its
    // vkGetInstanceProcAddr instead of volk's own search.
    const std::string& vulkanLibrary() const { return m_vulkanLibrary; }
    PFN_vkGetInstanceProcAddr vulkanGetInstanceProcAddr() const;
    // Candidates that failed, for the log (the window opens before it).
    const std::vector<std::string>& vulkanLibraryNotes() const { return m_vulkanLibraryNotes; }

    // Pumps SDL events. Returns false once the user has requested to quit.
    // If set, onEvent is invoked with every raw SDL_Event before this class
    // interprets it — lets callers (e.g. a debug UI) see events without
    // Window needing to know they exist.
    bool pollEvents(const EventCallback& onEvent = nullptr);

    void getFramebufferSize(int& width, int& height) const;
    bool wasResized() const { return m_resized; }
    void clearResizedFlag() { m_resized = false; }

    // Valid for the frame between this pollEvents() call and the next.
    const MouseState& mouseState() const { return m_mouseState; }

    SDL_Window* handle() const { return m_window; }
    // Framebuffer pixels per SDL window coordinate. SDL3 reports mouse
    // positions in window coordinates, which differ from pixels on a
    // scaled desktop (Wayland/KDE/GNOME fractional scaling, macOS
    // Retina). Multiply event coordinates by this to get the pixel
    // position the renderer (and RmlUi) actually lays out in.
    float pixelsPerPoint() const;
    // Borderless fullscreen on the current display (SDL3's "desktop"
    // mode). The resulting resize recreates the swapchain as usual.
    void setFullscreen(bool fullscreen);
    // Esc closes the window by default — handy for tech demos, wrong for
    // any game with menus (Esc means "back"). Games turn this off.
    void setQuitOnEscape(bool quit) { m_quitOnEscape = quit; }
    // Ends the run loop after this frame, as closing the window would
    // (a demo's scripted tour finishing, a Quit button).
    void requestClose() { m_shouldClose = true; }
    bool isFullscreen() const;
    // Monitors (ENG-F46). Names are made unique (" (2)" on a second
    // identical one), so a saved name finds the same screen next time.
    struct DisplayInfo {
        uint32_t id = 0;   // SDL's, valid while it's plugged in
        std::string name;
        int x = 0, y = 0, width = 0, height = 0; // desktop bounds, in points
        float refreshRate = 0.0f;                // Hz, 0 when unknown
        float scale = 1.0f;                      // the desktop's content scale (1.5 = 150%)
        bool primary = false;
    };
    std::vector<DisplayInfo> displays() const;
    // Index in displays() of the monitor the window is on (most of it); -1 when unknown.
    int displayIndex() const;
    // Moves the window to that monitor, centred (full screen stays full
    // screen, on the new one). False for an index that isn't there.
    bool moveToDisplay(int index);
    // The same by name ("" or a name not plugged in: stays where it is).
    bool moveToDisplay(const std::string& name);
    // Window/taskbar icon from PNG bytes. Every window starts with the
    // engine's own (the Kreative Kompas logo); games may replace it.
    // False where the platform has no per-window icon.
    bool setIconFromPng(const unsigned char* png, size_t size);

private:
    void loadVulkanLibrary();

    SDL_Window* m_window = nullptr;
    std::string m_vulkanLibrary;
    std::vector<std::string> m_vulkanLibraryNotes;
    bool m_shouldClose = false;
    bool m_quitOnEscape = true;
    bool m_resized = false;
    MouseState m_mouseState;
};

} // namespace kke
