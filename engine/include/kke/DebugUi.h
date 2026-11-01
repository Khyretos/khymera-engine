#pragma once

#include <volk.h>
#include <SDL3/SDL.h>
#include "kke/UiProfile.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace kke {

class Window;
class VulkanDevice;

// Wraps Dear ImGui's SDL3 + Vulkan backends. Nothing outside this file
// touches an ImGui header — same rule as Window.h hiding SDL3, so ImGui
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

    // Forwards a raw SDL event into ImGui (mouse/keyboard/etc). Call this
    // from Window::pollEvents()'s callback so main.cpp never has to touch
    // an ImGui header itself.
    void processEvent(const SDL_Event& event);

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

    // Draws a main menu bar each frame before the dock space (the live
    // editor's). Empty: none.
    void setMenuBar(std::function<void()> draw) { m_menuBar = std::move(draw); }
    // The screen's dock space (0 until the first visible frame).
    unsigned dockSpaceId() const { return m_dockId; }
    // Applies a saved panel layout (imgui.ini text) before the next frame:
    // ImGui only takes one between frames.
    void loadLayout(std::string ini) { m_pendingLayout = std::move(ini); }
    bool visible() const { return m_visible; }

private:
    VulkanDevice* m_device = nullptr; // null on the GL tier
    VkDescriptorPool m_descriptorPool = VK_NULL_HANDLE;
    bool m_visible = true;
    std::function<void()> m_menuBar;
    unsigned m_dockId = 0;
    std::string m_pendingLayout;
};

} // namespace kke
