#include "DebugUi.h"
#include "kke/Parse.h"
#include <volk.h>
#include "kke/DevTools.h"
#include "kke/EditorShell.h"
#include "kke/EditorUi.h"
#include "kke/Window.h"
#include "kke/InputEvent.h"
#include "kke/Platform.h"
#include "VulkanDevice.h"
#include "VulkanCheck.h"
#include "ImGuiTypes.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_vulkan.h>

#include <array>
#include <chrono>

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
    // Pixel density itself (Retina, Wayland scaling) is the framebuffer
    // scale (newPlatformFrame), so only the content
    // scale on top of it is applied: fonts rasterised at that size (crisp,
    // unlike FontGlobalScale) and every padding and spacing with them.
    const float scale = window.textScale();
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
        // And the theme; KKE_EDITOR_THEME=<id> picks one for this run only
        // (pictures of every theme without touching the settings).
        const char* forced = dev::env("KKE_EDITOR_THEME");
        ui::setTheme(ui::themeFromId(forced && *forced ? std::string_view(forced) : std::string_view(editor::loadPrefs().theme)));
    }
    ui::setup(std::max(scale, 1.0f), !targetEncoded); // converts the style's colours too
}

// The tool UI's window side, on the engine's own window and input: what ImGui's platform backends do for a window
// library, done through kke::Window, kke::InputEvent and kke::platform, so the library behind them can change.
std::string g_clipboard; // ImGui keeps the pointer until the next ask
ImGuiPlatformImeData g_ime; // where the field being typed in is (ImGui says so when it changes)

void setupPlatform() {
    ImGuiIO& io = ImGui::GetIO();
    io.BackendPlatformName = "kke";
    io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    pio.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
        g_clipboard = platform::clipboardText();
        return g_clipboard.c_str();
    };
    pio.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) { platform::setClipboardText(text ? text : ""); };
    pio.Platform_SetImeDataFn = [](ImGuiContext*, ImGuiViewport*, ImGuiPlatformImeData* data) {
        if (data) g_ime = *data;
    };
    g_ime = ImGuiPlatformImeData();
    pio.Platform_OpenInShellFn = [](ImGuiContext*, const char* path) { return path && platform::openUrl(path); };
}

int imguiMouseButton(MouseButton b) {
    switch (b) {
    case MouseButton::Left: return ImGuiMouseButton_Left;
    case MouseButton::Right: return ImGuiMouseButton_Right;
    case MouseButton::Middle: return ImGuiMouseButton_Middle;
    case MouseButton::X1: return 3;
    case MouseButton::X2: return 4;
    }
    return -1;
}

CursorShape shapeOf(ImGuiMouseCursor c) {
    switch (c) {
    case ImGuiMouseCursor_None: return CursorShape::Hidden;
    case ImGuiMouseCursor_TextInput: return CursorShape::Text;
    case ImGuiMouseCursor_ResizeAll: return CursorShape::Move;
    case ImGuiMouseCursor_ResizeNS: return CursorShape::ResizeUpDown;
    case ImGuiMouseCursor_ResizeEW: return CursorShape::ResizeLeftRight;
    case ImGuiMouseCursor_ResizeNESW: return CursorShape::ResizeUpRight;
    case ImGuiMouseCursor_ResizeNWSE: return CursorShape::ResizeUpLeft;
    case ImGuiMouseCursor_Hand: return CursorShape::Hand;
    case ImGuiMouseCursor_Wait: return CursorShape::Wait;
    case ImGuiMouseCursor_Progress: return CursorShape::Busy;
    case ImGuiMouseCursor_NotAllowed: return CursorShape::NotAllowed;
    default: return CursorShape::Arrow;
    }
}

void addMods(ImGuiIO& io, uint16_t mods) {
    io.AddKeyEvent(ImGuiMod_Ctrl, (mods & Mod::Ctrl) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (mods & Mod::Shift) != 0);
    io.AddKeyEvent(ImGuiMod_Alt, (mods & Mod::Alt) != 0);
    io.AddKeyEvent(ImGuiMod_Super, (mods & Mod::Super) != 0);
}

} // namespace

DebugUi::DebugUi(Window& window, Gl gl) {
    m_linear = false;
    if (const char* v = dev::env("KKE_FPS"); v && *v) m_fpsEnv = static_cast<int>(FpsCounter::modeFrom(kke::toInt(v)));
    if (m_fpsEnv >= 0) m_fpsMode = m_fpsEnv;
    m_window = &window;
    setupContext(window, true); // the window's back buffer: colours as they are
    setupPlatform();
    ImGui_ImplOpenGL3_Init(gl.es ? "#version 300 es" : "#version 330 core");
}

DebugUi::DebugUi(Window& window, VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount, bool targetEncoded)
    : m_device(&device) {
    // ImGui's Vulkan backend (1.92.8+) binds an image and a sampler apart:
    // one sampled-image set per texture (its font atlas pages, and every
    // ImGui_ImplVulkan_AddTexture) and two sampler sets (linear, nearest).
    constexpr uint32_t kImages = 64;
    static_assert(kImages >= IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE);
    std::array<VkDescriptorPoolSize, 2> poolSizes = {
        VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kImages },
        VkDescriptorPoolSize{ VK_DESCRIPTOR_TYPE_SAMPLER, IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE }
    };

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = kImages + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();

    VK_CHECK(vkCreateDescriptorPool(device.device(), &poolInfo, nullptr, &m_descriptorPool));

    m_linear = !targetEncoded;
    if (const char* v = dev::env("KKE_FPS"); v && *v) m_fpsEnv = static_cast<int>(FpsCounter::modeFrom(kke::toInt(v)));
    if (m_fpsEnv >= 0) m_fpsMode = m_fpsEnv;
    setupContext(window, targetEncoded);

    VkInstance instance = device.instance();
    ImGui_ImplVulkan_LoadFunctions(VulkanDevice::kApiVersion, imguiVulkanLoader, reinterpret_cast<void*>(&instance));

    m_window = &window;
    setupPlatform();

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion = VulkanDevice::kApiVersion;
    initInfo.Instance = device.instance();
    initInfo.PhysicalDevice = device.physicalDevice();
    initInfo.Device = device.device();
    initInfo.QueueFamily = device.queueFamilies().graphicsFamily();
    initInfo.Queue = device.graphicsQueue();
    initInfo.DescriptorPool = m_descriptorPool;
    initInfo.PipelineInfoMain.RenderPass = renderPass;
    initInfo.MinImageCount = imageCount;
    initInfo.ImageCount = imageCount;
    initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;

    ImGui_ImplVulkan_Init(&initInfo);
}

DebugUi::~DebugUi() {
    if (m_device) ImGui_ImplVulkan_Shutdown();
    else ImGui_ImplOpenGL3_Shutdown();
    if (m_textInputOn && m_window) m_window->setTextInput(false);
    if (m_window) m_window->setCursorShape(CursorShape::Arrow);
    ImGui::DestroyContext();

    if (m_device && m_descriptorPool) { // only the Vulkan backend has a pool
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
    newPlatformFrame(); // reads the clock: io.DeltaTime is the time since the last call
    m_savingFrame = static_cast<float>(std::exchange(m_savingPending, 0.0));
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
    if (m_visible) m_dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(),
                                                             ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode); // the middle stays the game
}

uint64_t DebugUi::addTexture(VkImageView view) {
    return reinterpret_cast<uint64_t>(ImGui_ImplVulkan_AddTexture(view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
}

void DebugUi::removeTexture(uint64_t texture) {
    if (texture) ImGui_ImplVulkan_RemoveTexture(reinterpret_cast<VkDescriptorSet>(texture));
}

void DebugUi::processEvent(const InputEvent& e) {
    ImGuiIO& io = ImGui::GetIO();
    switch (e.type) {
    case EventType::MouseMove:
        io.AddMouseSourceEvent(e.fromTouch ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
        io.AddMousePosEvent(e.x, e.y);
        break;
    case EventType::MouseWheel:
        io.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
        io.AddMouseWheelEvent(-e.dx, e.dy); // ImGui's x points the other way
        break;
    case EventType::MouseDown:
    case EventType::MouseUp: {
        const int b = imguiMouseButton(e.button);
        if (b < 0) break;
        const bool down = e.type == EventType::MouseDown;
        io.AddMouseSourceEvent(e.fromTouch ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
        io.AddMouseButtonEvent(b, down);
        m_buttonsDown = down ? (m_buttonsDown | (1 << b)) : (m_buttonsDown & ~(1 << b));
        break;
    }
    case EventType::TextInput: io.AddInputCharactersUTF8(e.text.c_str()); break;
    case EventType::KeyDown:
    case EventType::KeyUp:
        addMods(io, e.mods);
        io.AddKeyEvent(gui::imguiKey(e.key), e.type == EventType::KeyDown);
        break;
    case EventType::WindowFocusGained: io.AddFocusEvent(true); break;
    case EventType::WindowFocusLost: io.AddFocusEvent(false); break;
    default: break;
    }
}

void DebugUi::newPlatformFrame() {
    ImGuiIO& io = ImGui::GetIO();
    Window& w = *m_window;
    // The window's size in points (the mouse's units) and the pixels per point; a minimised window has none.
    int pw = 0, ph = 0, fw = 0, fh = 0;
    w.size(pw, ph);
    w.getFramebufferSize(fw, fh);
    if (w.minimized()) pw = ph = 0;
    io.DisplaySize = ImVec2(float(pw), float(ph));
    io.DisplayFramebufferScale = ImVec2(pw > 0 ? float(fw) / float(pw) : 1.0f, ph > 0 ? float(fh) / float(ph) : 1.0f);
    // The clock.
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    io.DeltaTime = m_lastTime > 0.0 && now > m_lastTime ? float(now - m_lastTime) : 1.0f / 60.0f;
    m_lastTime = now;
    // The mouse left the window: no widget stays hovered (while a button is held a drag goes on outside).
    const bool over = w.mouseOver();
    if (m_mouseWasOver && !over && m_buttonsDown == 0) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    m_mouseWasOver = over;
    w.holdMouse(m_buttonsDown != 0 && !w.mouseCaptured()); // a dragged panel edge follows the mouse past the border
    // The pointer's look (resize arrows over a panel edge, the text bar over a field).
    if (m_visible && !w.mouseCaptured()) w.setCursorShape(shapeOf(ImGui::GetMouseCursor()));
    // Typing: the window's text input (and a phone's keyboard) is on while a field has the keyboard, next to the field.
    const ImGuiPlatformImeData& ime = g_ime;
    const bool want = ime.WantTextInput || ime.WantVisible;
    if (want) {
        if (ime.WantVisible) w.setTextInputArea(int(ime.InputPos.x), int(ime.InputPos.y), 1, int(ime.InputLineHeight));
        if (!w.textInputActive()) w.setTextInput(true);
        m_textInputOn = true;
    } else if (m_textInputOn) {
        w.setTextInput(false);
        m_textInputOn = false;
    }
}

void DebugUi::render(VkCommandBuffer cmd) {
    drawFps();
    ImGui::Render();
    if (m_visible) ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
    else if (m_fpsMode > 0) renderForegroundOnly(cmd);
}

void DebugUi::renderGl() {
    drawFps();
    ImGui::Render();
    if (m_visible) ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    else if (m_fpsMode > 0) renderForegroundOnly(VK_NULL_HANDLE);
}

void DebugUi::setFpsCounter(int mode) {
    m_fpsMode = m_fpsEnv >= 0 ? m_fpsEnv : static_cast<int>(FpsCounter::modeFrom(mode));
}

// The frame-rate readout: a big number and "FPS", green / amber / red, on a dark
// rounded box at the top left of the safe area, on ImGui's foreground list (over
// every panel). The colour band is the number's: 60 and up, 30 and up, under.
void DebugUi::drawFps() {
    const ImGuiIO& io = ImGui::GetIO();
    m_fps.frame(io.DeltaTime, m_savingFrame);
    if (m_fpsMode <= 0) return;
    auto lin = [this](float r, float g, float b, float a) {
        auto f = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        return m_linear ? ImGui::ColorConvertFloat4ToU32(ImVec4(f(r), f(g), f(b), a)) : ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a));
    };
    ImU32 colour;
    switch (FpsCounter::band(m_fps.fps())) {
    case FpsCounter::Band::Good: colour = lin(0.29f, 0.87f, 0.50f, 1.0f); break; // green
    case FpsCounter::Band::Fair: colour = lin(0.98f, 0.75f, 0.14f, 1.0f); break; // amber
    default: colour = lin(0.97f, 0.44f, 0.44f, 1.0f); break;                      // red
    }
    ImFont* big = gui::imFont(ui::font(ui::Font::Big));
    ImFont* small = gui::imFont(ui::font(ui::Font::Heading));
    ImFont* text = gui::imFont(ui::font(ui::Font::Ui));
    const std::string number = m_fps.fps() > 0.0f ? m_fps.fpsText() : "--";
    // Each font at the size it was loaded for (ImGui 1.92+ fonts have no size of their own).
    const float bigSize = big->LegacySize, smallSize = small->LegacySize, textSize = text->LegacySize;
    const ImVec2 n = big->CalcTextSizeA(bigSize, 1e9f, 0.0f, number.c_str());
    const ImVec2 u = small->CalcTextSizeA(smallSize, 1e9f, 0.0f, "FPS");
    const float pad = std::round(bigSize * 0.22f), gap = std::round(bigSize * 0.15f);
    float w = n.x + gap + u.x, h = n.y;
    std::string detail;
    ImVec2 d(0.0f, 0.0f);
    if (m_fps.fps() > 0.0f && (m_fpsMode >= 2 || m_fps.saving())) {
        // While a video records, the second line also says what the number leaves out.
        if (m_fpsMode >= 2) detail = m_fps.detailText();
        if (m_fps.saving()) detail += (detail.empty() ? "" : "\n") + m_fps.noteText();
        d = text->CalcTextSizeA(textSize, 1e9f, 0.0f, detail.c_str());
        w = std::max(w, d.x);
        h += d.y;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 at = m_fpsCornerX >= 0.0f ? ImVec2(m_fpsCornerX + pad, m_fpsCornerY + pad) : ImVec2(vp->WorkPos.x + pad, vp->WorkPos.y + pad);
    ImDrawList* dl = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    dl->AddRectFilled(at, ImVec2(at.x + w + pad * 2.0f, at.y + h + pad * 1.4f), lin(0.04f, 0.05f, 0.08f, 0.72f), pad);
    m_fpsBottom = io.DisplaySize.y > 0.0f ? (at.y + h + pad * 1.4f) / io.DisplaySize.y : 0.0f;
    const ImVec2 p(at.x + pad, at.y + pad * 0.7f);
    dl->AddText(big, bigSize, p, colour, number.c_str());
    // "FPS" on the number's baseline.
    dl->AddText(small, smallSize, ImVec2(p.x + n.x + gap, p.y + (big->GetFontBaked(bigSize)->Ascent - small->GetFontBaked(smallSize)->Ascent)), lin(0.85f, 0.88f, 0.93f, 1.0f), "FPS");
    if (!detail.empty()) dl->AddText(text, textSize, ImVec2(p.x, p.y + n.y), lin(0.80f, 0.84f, 0.90f, 1.0f), detail.c_str());
}

// The panels are hidden but the readout isn't: draw ImGui's foreground list alone.
void DebugUi::renderForegroundOnly(VkCommandBuffer cmd) {
    ImDrawData* all = ImGui::GetDrawData();
    ImDrawList* fg = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    if (!all || !fg || fg->CmdBuffer.empty() || fg->VtxBuffer.Size == 0) return;
    ImDrawData only;
    only.Valid = true;
    only.CmdLists.push_back(fg);
    only.TotalVtxCount = fg->VtxBuffer.Size;
    only.TotalIdxCount = fg->IdxBuffer.Size;
    only.DisplayPos = all->DisplayPos;
    only.DisplaySize = all->DisplaySize;
    only.FramebufferScale = all->FramebufferScale;
    only.OwnerViewport = all->OwnerViewport;
    // The backend creates and updates the font texture from this list (ImGui 1.92+):
    // without it the readout's glyphs, loaded as they are first drawn, never reach the GPU.
    only.Textures = all->Textures;
    if (m_device) ImGui_ImplVulkan_RenderDrawData(&only, cmd);
    else ImGui_ImplOpenGL3_RenderDrawData(&only);
}

void DebugUi::setVisible(bool visible) {
    // Shipping builds: the developer panels never show (kke/DevTools.h).
    if constexpr (!dev::kEnabled) visible = false;
    m_visible = visible;
    ImGuiIO& io = ImGui::GetIO();
    if (visible) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
}

bool DebugUi::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }
bool DebugUi::wantsText() const { return ImGui::GetIO().WantTextInput; }

} // namespace kke
