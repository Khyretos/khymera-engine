#include "kke/DebugUi.h"
#include "kke/DevTools.h"
#include "kke/EditorShell.h"
#include "kke/EditorUi.h"
#include "kke/Window.h"
#include "kke/VulkanDevice.h"
#include "kke/VulkanCheck.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_vulkan.h>

#include <array>

namespace kke {

namespace {

// ImGui's Vulkan backend needs its own function pointers when the app uses
// VK_NO_PROTOTYPES (volk). volk has already loaded vkGetInstanceProcAddr
// globally, so we just hand that straight to ImGui's loader.
PFN_vkVoidFunction imguiVulkanLoader(const char* functionName, void* userData) {
    VkInstance instance = *reinterpret_cast<VkInstance*>(userData);
    return vkGetInstanceProcAddr(instance, functionName);
}

} // namespace

namespace {

// Both backends: ImGui's context, docking, the scale and the palette.
void setupContext(Window& window, bool targetEncoded) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
#if defined(__ANDROID__)
    // A phone turns between portrait and landscape, and the panels are
    // placed for the screen they open on: a saved layout from the other
    // orientation would put them off screen or squeeze them.
    ImGui::GetIO().IniFilename = nullptr;
#endif
    ImGuiIO& io = ImGui::GetIO();
    // Dockable, tabbed panels (ED4): drag a panel's title onto another or
    // onto a screen edge. The layout is saved in imgui.ini next to the
    // game; named layouts are the editor's (EditorModule).
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    // The desktop's or phone's text scale (a phone reports its pixel
    // density: about 3 on a 1440p phone, where a 13 px font was a smudge).
    // Pixel density itself (Retina, Wayland scaling) ImGui's SDL backend
    // already handles through the framebuffer scale, so only the content
    // scale on top of it is applied: fonts rasterised at that size (crisp,
    // unlike FontGlobalScale) and every padding and spacing with them.
    const float density = SDL_GetWindowPixelDensity(window.handle());
    const float scale = density > 0.0f ? SDL_GetWindowDisplayScale(window.handle()) / density : 1.0f;
    // ImGui's style colors are sRGB values, but its Vulkan backend writes
    // them unconverted into this engine's sRGB swapchain, which encodes
    // them a second time — every panel looked washed out. Converting the
    // palette to linear once here fixes the look without touching the
    // backend. Colours passed per widget go through ui::colour(), which
    // converts the same way. A UNORM (10-bit) swapchain encodes nothing:
    // the raw colours are right.
    // The editor's settings pick the text font (Inter unless set otherwise).
    if constexpr (dev::kEnabled) {
        const editor::Prefs::TextFace face = editor::loadPrefs().textFace;
        ui::setTextFace(face == editor::Prefs::TextFace::NotoSans ? ui::TextFace::NotoSans
                        : face == editor::Prefs::TextFace::FiraCode ? ui::TextFace::FiraCode
                                                                     : ui::TextFace::Inter);
    }
    ui::setup(std::max(scale, 1.0f), !targetEncoded);
    for (ImVec4& c : ImGui::GetStyle().Colors) {
        if (targetEncoded) continue;
        auto toLinear = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        c = ImVec4(toLinear(c.x), toLinear(c.y), toLinear(c.z), c.w);
    }
}

} // namespace

DebugUi::DebugUi(Window& window, Gl gl) {
    setupContext(window, true); // the window's back buffer: colours as they are
    ImGui_ImplSDL3_InitForOpenGL(window.handle(), SDL_GL_GetCurrentContext());
    ImGui_ImplOpenGL3_Init(gl.es ? "#version 300 es" : "#version 330 core");
}

DebugUi::DebugUi(Window& window, VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount, bool targetEncoded)
    : m_device(&device) {
    std::array<VkDescriptorPoolSize, 1> poolSizes = {
        VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64 }
    };

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 64;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();

    VK_CHECK(vkCreateDescriptorPool(device.device(), &poolInfo, nullptr, &m_descriptorPool));

    setupContext(window, targetEncoded);

    VkInstance instance = device.instance();
    ImGui_ImplVulkan_LoadFunctions(imguiVulkanLoader, &instance);

    ImGui_ImplSDL3_InitForVulkan(window.handle());

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.Instance = device.instance();
    initInfo.PhysicalDevice = device.physicalDevice();
    initInfo.Device = device.device();
    initInfo.QueueFamily = device.queueFamilies().graphics.value();
    initInfo.Queue = device.graphicsQueue();
    initInfo.DescriptorPool = m_descriptorPool;
    initInfo.RenderPass = renderPass;
    initInfo.MinImageCount = imageCount;
    initInfo.ImageCount = imageCount;
    initInfo.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

    ImGui_ImplVulkan_Init(&initInfo);
}

DebugUi::~DebugUi() {
    if (m_device) ImGui_ImplVulkan_Shutdown();
    else ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    if (m_descriptorPool) {
        vkDestroyDescriptorPool(m_device->device(), m_descriptorPool, nullptr);
    }
}

void DebugUi::beginFrame(const ScreenRect& safe, float frameW, float frameH) {
    if (!m_pendingLayout.empty()) {
        ImGui::LoadIniSettingsFromMemory(m_pendingLayout.data(), m_pendingLayout.size());
        m_pendingLayout.clear();
    }
    if (m_device) ImGui_ImplVulkan_NewFrame();
    else ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    // The safe area as work-area insets, in ImGui's points. NewFrame() just
    // reset the insets being built, so this is the whole of this frame's
    // (a main menu bar then adds its height on top); applied at once too,
    // so windows placed this frame already see it.
    const ImGuiIO& io = ImGui::GetIO();
    if (frameW > 0.0f && frameH > 0.0f && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f) {
        const float sx = io.DisplaySize.x / frameW, sy = io.DisplaySize.y / frameH;
        auto* viewport = static_cast<ImGuiViewportP*>(ImGui::GetMainViewport());
        viewport->BuildWorkInsetMin = ImVec2(safe.x * sx, safe.y * sy);
        viewport->BuildWorkInsetMax = ImVec2((frameW - safe.x - safe.w) * sx, (frameH - safe.y - safe.h) * sy);
        viewport->WorkInsetMin = viewport->BuildWorkInsetMin;
        viewport->WorkInsetMax = viewport->BuildWorkInsetMax;
        viewport->UpdateWorkRect();
    }
    // The screen is one dock space whose middle stays the game: panels dock
    // to its edges and tab together, and the empty middle passes clicks
    // through to the game (ImGui's hit-test hole). Nothing docked: nothing drawn.
    // A main menu bar goes first so the dock space starts under it.
    if (m_visible && m_menuBar) {
        m_menuBar();
        // ImGui moves the work area below a menu bar only from the next
        // frame, and this function sets this frame's: apply it now.
        auto* viewport = static_cast<ImGuiViewportP*>(ImGui::GetMainViewport());
        viewport->WorkInsetMin = viewport->BuildWorkInsetMin;
        viewport->WorkInsetMax = viewport->BuildWorkInsetMax;
        viewport->UpdateWorkRect();
    }
    if (m_visible) m_dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
}

void DebugUi::processEvent(const SDL_Event& event) {
    ImGui_ImplSDL3_ProcessEvent(&event);
}

void DebugUi::render(VkCommandBuffer cmd) {
    ImGui::Render();
    if (m_visible) ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

void DebugUi::renderGl() {
    ImGui::Render();
    if (m_visible) ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void DebugUi::setVisible(bool visible) {
    // Shipping builds: the developer panels never show (kke/DevTools.h).
    if constexpr (!dev::kEnabled) visible = false;
    m_visible = visible;
    ImGuiIO& io = ImGui::GetIO();
    if (visible) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
}

} // namespace kke
