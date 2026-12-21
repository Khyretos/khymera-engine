#include "DebugUi.h"
#include "khy/BuildCommit.h"
#include "ImGuiRenderer.h"
#include "khy/UiProbe.h"
#include "khy/Parse.h"
#include "khy/DevTools.h"
#include "khy/EditorShell.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"
#include "khy/Window.h"
#include "khy/Gui.h"
#include "khy/Texture.h"
#include "khy/UserData.h"
#include "khy/InputEvent.h"
#include "khy/Platform.h"
#include "ImGuiTypes.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>
#include <backends/imgui_impl_opengl3.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <array>
#include <chrono>

namespace khy {


namespace {

std::string g_layoutFile; // the layout file ImGui saves to (io.IniFilename points into it); empty: none

// A phone or tablet build: the frame-rate readout is the small overlay there (DebugUi::drawFps).
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
constexpr bool kPhoneBuild = true;
#else
constexpr bool kPhoneBuild = false;
#endif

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
    // onto a screen edge. The layout is saved in this user's settings folder
    // (editor::layoutPath; it was imgui.ini next to the program, shared by
    // everyone and not writable in an install); named layouts are the
    // editor's (EditorModule).
#if !defined(__ANDROID__)
    {
        std::string& layoutFile = g_layoutFile; // ImGui keeps the pointer for the context's life
        const std::string folder = userDataFolder("editor");
        const std::filesystem::path path = editor::layoutPath(folder.empty() ? std::filesystem::path() : std::filesystem::path(folder),
                                                              std::filesystem::path("imgui.ini"));
        if (!path.empty()) {
            layoutFile = path.string();
            io.IniFilename = layoutFile.c_str();
        }
    }
#endif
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
        // And the theme; KHY_EDITOR_THEME=<id> picks one for this run only
        // (pictures of every theme without touching the settings).
        const char* forced = dev::env("KHY_EDITOR_THEME");
        ui::setTheme(ui::themeFromId(forced && *forced ? std::string_view(forced) : std::string_view(editor::loadPrefs().theme)));
        // The icon theme and the density the same way (KHY_EDITOR_ICONS, KHY_EDITOR_DENSITY). A picture run
        // (KHY_SHOTS) starts with white icons: every proof picture uses Monochrome (Kees 2026-11-23).
        const editor::Prefs prefs = editor::loadPrefs();
        const char* icons = dev::env("KHY_EDITOR_ICONS");
        const char* shots = dev::env("KHY_SHOTS");
        ui::setIconTheme(icons && *icons ? ui::iconThemeFromId(icons)
                         : shots && *shots ? ui::IconTheme::Monochrome
                                           : ui::iconThemeFromId(prefs.iconTheme));
        // Icon colours of the user's own (prefs.json iconColours); a picture run keeps the theme's own.
        if (!(shots && *shots)) {
            std::vector<std::string> problems;
            ui::setIconOverrides(editor::iconOverridesFrom(prefs, &problems));
            for (const std::string& p : problems) log::get("Editor")->warn("prefs.json {}", p);
        }
        const char* density = dev::env("KHY_EDITOR_DENSITY");
        ui::setDensity(ui::densityFromId(density && *density ? std::string_view(density) : std::string_view(prefs.density)));
        // KHY_EDITOR_ZOOM=1.5 for one run (pictures of big text).
        const char* zoom = dev::env("KHY_EDITOR_ZOOM");
        ui::setTextZoom(zoom && *zoom ? std::strtof(zoom, nullptr) : prefs.textZoom);
    }
    ui::setup(std::max(scale, 1.0f), !targetEncoded); // converts the style's colours too
}

// The tool UI's window side, on the engine's own window and input: what ImGui's platform backends do for a window
// library, done through khy::Window, khy::InputEvent and khy::platform, so the library behind them can change.
std::string g_clipboard; // ImGui keeps the pointer until the next ask
ImGuiPlatformImeData g_ime; // where the field being typed in is (ImGui says so when it changes)

void setupPlatform() {
    ImGuiIO& io = ImGui::GetIO();
    io.BackendPlatformName = "khy";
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

namespace {

DebugUi::Renderer* g_renderer = nullptr; // the one DebugUi's (addTexture is static)

// gui::texture's: engine textures (by their view) as the renderer's ids, and the ids forgotten but maybe still in a
// frame in flight, freed a few frames later.
std::unordered_map<uint64_t, gui::TextureId> g_textures;
struct Retired {
    gui::TextureId id;
    uint64_t frame;
};
std::vector<Retired> g_retired;
uint64_t g_frame = 0;
constexpr uint64_t kRetireFrames = 4; // more than the frames in flight

void freeRetired(bool all) {
    std::erase_if(g_retired, [&](const Retired& r) {
        if (!all && g_frame < r.frame + kRetireFrames) return false;
        if (g_renderer) g_renderer->removeTexture(r.id);
        return true;
    });
}

// ImGui's GL3 backend, over the window's back buffer.
struct GlRenderer final : DebugUi::Renderer {
    explicit GlRenderer(bool es) { ImGui_ImplOpenGL3_Init(es ? "#version 300 es" : "#version 330 core"); }
    ~GlRenderer() override { ImGui_ImplOpenGL3_Shutdown(); }
    void newFrame() override { ImGui_ImplOpenGL3_NewFrame(); }
    void draw(ImDrawData* data, rhi::CommandList*) override { ImGui_ImplOpenGL3_RenderDrawData(data); }
    // ImGui's GL3 backend draws a GL texture name: the GL device's view is one (rhi/GlDevice.cpp).
    uint64_t addTexture(const rhi::TextureRef& texture) override { return texture.view; }
};

} // namespace

DebugUi::DebugUi(Window& window, Gl gl)
    : DebugUi(window, true, [es = gl.es] { return std::make_unique<GlRenderer>(es); }) {} // the back buffer: colours as they are

DebugUi::DebugUi(Window& window, bool targetEncoded, const std::function<std::unique_ptr<Renderer>()>& make) {
    m_linear = !targetEncoded;
    if (const char* v = dev::env("KHY_FPS"); v && *v) m_fpsEnv = static_cast<int>(FpsCounter::modeFrom(khy::toInt(v)));
    if (m_fpsEnv >= 0) m_fpsMode = m_fpsEnv;
    m_fpsSmall = kPhoneBuild;
    if (const char* v = dev::env("KHY_FPS_SMALL"); v && *v) m_fpsSmall = khy::toInt(v) != 0;
    if (const char* v = dev::env("KHY_FPS_CORNER"); v && *v) {
        const std::string c = v;
        if (c == "tl" || c == "tr" || c == "bl" || c == "br") m_fpsSmallCorner = c;
    }
    m_window = &window;
    setupContext(window, targetEncoded);
    setupPlatform();
    m_renderer = make();
    g_renderer = m_renderer.get();
}

DebugUi::~DebugUi() {
    if (g_renderer == m_renderer.get()) {
        freeRetired(true);
        for (const auto& [view, id] : g_textures) g_renderer->removeTexture(id);
        g_textures.clear();
        g_renderer = nullptr;
    }
    m_renderer.reset();
    if (m_textInputOn && m_window) m_window->setTextInput(false);
    if (m_window) m_window->setCursorShape(CursorShape::Arrow);
    ImGui::DestroyContext();
}

void DebugUi::holdLayoutSave(bool hold) {
    if (!ImGui::GetCurrentContext() || g_layoutFile.empty()) return;
    ImGui::GetIO().IniFilename = hold ? nullptr : g_layoutFile.c_str();
}

void DebugUi::beginFrame(const ScreenRect& safe, float frameW, float frameH) {
    if (!m_pendingLayout.empty()) {
        ImGui::LoadIniSettingsFromMemory(m_pendingLayout.data(), m_pendingLayout.size());
        m_pendingLayout.clear();
    }
    ++g_frame;
    freeRetired(false);
    m_renderer->newFrame();
    newPlatformFrame(); // reads the clock: io.DeltaTime is the time since the last call
    m_savingFrame = static_cast<float>(std::exchange(m_savingPending, 0.0));
    ImGui::NewFrame();
    // Escape closes the open dropdown, menu or right-click menu (editor usability log 19 Dec row 36: Esc left a Kind list
    // open). ImGui does it only with keyboard navigation on, which the editor leaves off. Not a modal ask ("Save
    // changes?"): its own buttons answer it. The key is spent on the popup, so nothing else takes it this frame.
    // The whole chain at once, down to the first modal ask (tester 19 Dec on 5f6dd2289: in File > Open Scene > a level,
    // Esc closed only the last submenu and the mouse, still over its parent row, opened it again at once, so the menu
    // seemed to stay; the next click then landed on "Analyze Project").
    if (m_visible) {
        ImGuiContext& g = *ImGui::GetCurrentContext();
        if (!g.OpenPopupStack.empty() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            int level = g.OpenPopupStack.Size;
            while (level > 0) {
                const ImGuiPopupData& p = g.OpenPopupStack[level - 1];
                if (p.Window && (p.Window->Flags & ImGuiWindowFlags_Modal)) break;
                --level;
            }
            if (level < g.OpenPopupStack.Size) {
                ImGui::ClosePopupToLevel(level, true);
                ImGui::SetKeyOwner(ImGuiKey_Escape, ImGui::GetID("##escapeClosedAPopup"), ImGuiInputFlags_LockThisFrame);
            }
        }
    }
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
    if (m_visible) {
        // The gaps between docked panels show the darkest background, so the
        // panels read as islands (docs/editor-ui-guidelines.md rule 9).
        // The splitter in a gap draws the border colour over that background (ImGui passes Border as the
        // splitter's rest colour): none at rest, so the gap is empty, and the resize-grip hover and drag colours
        // when the mouse finds it (VS Code's sash).
        // Not by the dock space's own background: with a panel in the middle (the Scene view) ImGui fills the middle too,
        // over the game. The editor paints the gaps itself round the game's picture (EditorModule::paintGaps).
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::colour(ui::Colour::Night, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ui::colour(ui::Colour::Night, 0.0f));
        m_dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(),
                                                ImGuiDockNodeFlags_PassthruCentralNode); // the middle holds the Scene view panel, and others as tabs beside it
        ImGui::PopStyleColor(2);
    }
}

uint64_t DebugUi::addTexture(const rhi::TextureRef& texture) { return g_renderer ? g_renderer->addTexture(texture) : 0; }

void DebugUi::removeTexture(uint64_t texture) {
    if (texture && g_renderer) g_renderer->removeTexture(texture);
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
    // Hidden panels get no typing (PC check 2026-12-01: walking a game's lobby with Tab and WASD filled the hidden Lua
    // console line, still submitted every frame, and Enter ran it): only key releases, so nothing stays held.
    case EventType::TextInput:
        if (m_visible) io.AddInputCharactersUTF8(e.text.c_str());
        break;
    case EventType::KeyDown:
    case EventType::KeyUp:
        if (!m_visible && e.type == EventType::KeyDown) break;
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
    const bool over = w.mouseOver() || uiprobe::active(); // a UI test owns the pointer (khy/UiProbe.h)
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

void DebugUi::render(rhi::CommandList& list) { draw(&list); }

void DebugUi::renderGl() { draw(nullptr); }

void DebugUi::draw(rhi::CommandList* list) {
    drawFps();
    drawBuildStamp();
    ImGui::Render();
    uiprobe::harvestText(); // a no-op unless a UI test is listening (khy/UiProbe.h)
    if (m_visible) {
        m_renderer->draw(ImGui::GetDrawData(), list);
        return;
    }
    // Hidden panels: only the foreground list, where the frame-rate readout and the overlays a game asked for
    // (KHY_INTERACT_DEBUG's outlines, ui::overlay) are; empty, nothing is drawn.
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
    m_renderer->draw(&only, list);
}

void DebugUi::setFpsCounter(int mode) {
    m_fpsMode = m_fpsEnv >= 0 ? m_fpsEnv : static_cast<int>(FpsCounter::modeFrom(mode));
    // Said at the start and on every change, so a proof run's log shows the readout's state and why (G804).
    if (m_fpsMode != m_fpsLogged)
        log::get("Fps")->info("{}", fpsReadoutLine(m_fpsMode, m_fpsEnv, mode, kPhoneBuild, dev::kEnabled, m_fpsSmall));
    m_fpsLogged = m_fpsMode;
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
    if (m_fpsSmall && m_fpsCornerX < 0.0f) {
        drawFpsSmall(colour);
        return;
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
    // In the window's own corner, a small margin in (Kees 2026-12-08, phone: "at least a 5-pixel margin", it sat ~100 px
    // down under the safe area's top inset and the box's own padding): screen cutouts sit at the top's middle, so the
    // corner is clear; the safe area only keeps it off a rounded corner's curve (the larger of the two margins).
    const float margin = std::max(5.0f, std::round(bigSize * 0.08f));
    const ImVec2 corner(std::max(vp->Pos.x + margin, std::min(vp->WorkPos.x, vp->Pos.x + margin * 3.0f)), vp->Pos.y + margin);
    const ImVec2 at = m_fpsCornerX >= 0.0f ? ImVec2(m_fpsCornerX + pad, m_fpsCornerY + pad) : corner;
    ImDrawList* dl = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    dl->AddRectFilled(at, ImVec2(at.x + w + pad * 2.0f, at.y + h + pad * 1.4f), lin(0.04f, 0.05f, 0.08f, 0.72f), pad);
    m_fpsBottom = io.DisplaySize.y > 0.0f ? (at.y + h + pad * 1.4f) / io.DisplaySize.y : 0.0f;
    const ImVec2 p(at.x + pad, at.y + pad * 0.7f);
    dl->AddText(big, bigSize, p, colour, number.c_str());
    // "FPS" on the number's baseline.
    dl->AddText(small, smallSize, ImVec2(p.x + n.x + gap, p.y + (big->GetFontBaked(bigSize)->Ascent - small->GetFontBaked(smallSize)->Ascent)), lin(0.85f, 0.88f, 0.93f, 1.0f), "FPS");
    if (!detail.empty()) dl->AddText(text, textSize, ImVec2(p.x, p.y + n.y), lin(0.80f, 0.84f, 0.90f, 1.0f), detail.c_str());
}

// The phone's readout (Kees 14 Dec 15:16: "an overlay on top of the normal UI ... a lot smaller ... not bigger than the
// camera cutout ... no background, just the FPS ... small in a corner, and don't move the UI"): "60 FPS" in the text font,
// in its band's colour, no box, in the strip outside the safe area at the top: beside the camera cutout, where no game
// HUD or touch control is (khy::fpsOverlaySpot, G804 r3: CB's map and KD's money card hold the top left, the pause
// button the top right, the sticks and buttons the bottom corners). KHY_FPS_CORNER=tl|tr|bl|br puts it in a corner
// instead, for a check. A one-pixel dark edge under the letters keeps them readable on a bright sky; that is the
// letters' own edge, not a background. Nothing makes room for it: fpsBoxBottom() is 0, so the game's HUD and menus stay
// where they are, pixel for pixel. The frame time and the slowest frame are left out on screen; mode 2 shows the number
// only (the logs and reports have the rest).
void DebugUi::drawFpsSmall(unsigned colour) {
    m_fpsBottom = 0.0f;
    ImFont* text = gui::imFont(ui::font(ui::Font::Ui));
    const std::string label = (m_fps.fps() > 0.0f ? m_fps.fpsText() : std::string("--")) + " FPS";
    const ImVec2 full = text->CalcTextSizeA(text->LegacySize, 1e9f, 0.0f, label.c_str());
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float size = text->LegacySize;
    ImVec2 at;
    if (m_fpsSmallCorner.empty() && !m_fpsGameCorner.empty()) {
        // the game's corner (setFpsSmallCorner): its margin from the screen's own edges, insets or not
        const float margin = std::round(m_fpsGameMargin * std::min(vp->Size.x, vp->Size.y));
        const bool right = m_fpsGameCorner[1] == 'r', bottom = m_fpsGameCorner[0] == 'b';
        at = ImVec2(std::round(right ? vp->Pos.x + vp->Size.x - margin - full.x : vp->Pos.x + margin),
                    std::round(bottom ? vp->Pos.y + vp->Size.y - margin - full.y : vp->Pos.y + margin));
    } else if (m_fpsSmallCorner.empty()) {
        // In the viewport's own points, the work rect being the safe area (beginFrame).
        const FpsSpot spot = fpsOverlaySpot(vp->Size.x, vp->Size.y, vp->WorkPos.x - vp->Pos.x, vp->WorkPos.y - vp->Pos.y, vp->WorkSize.x,
                                            vp->WorkSize.y, full.x, full.y);
        size *= spot.scale;
        at = ImVec2(vp->Pos.x + spot.x, vp->Pos.y + spot.y);
    } else {
        const float margin = std::max(4.0f, std::round(size * 0.25f));
        const bool right = m_fpsSmallCorner[1] == 'r', bottom = m_fpsSmallCorner[0] == 'b';
        // Kept off a rounded screen corner's curve as the big readout is (the safe area's inset, at most 3 margins).
        const float inX = std::max(margin, std::min(right ? vp->Pos.x + vp->Size.x - (vp->WorkPos.x + vp->WorkSize.x) : vp->WorkPos.x - vp->Pos.x,
                                                    margin * 3.0f));
        at = ImVec2(std::round(right ? vp->Pos.x + vp->Size.x - inX - full.x : vp->Pos.x + inX),
                    std::round(bottom ? vp->Pos.y + vp->Size.y - margin - full.y : vp->Pos.y + margin));
    }
    ImDrawList* dl = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    dl->AddText(text, size, ImVec2(at.x + 1.0f, at.y + 1.0f), khy::ui::rgba(0, 0, 0, 200), label.c_str());
    dl->AddText(text, size, at, colour, label.c_str());
}

// G650: "build <commit>" at the bottom right of every frame of a filmed or test run (khy/BuildCommit.h), so a film or a
// picture says which code made it; red when the play-games stamp names another commit.
void DebugUi::drawBuildStamp() {
    if (!buildStampOnScreen()) return;
    if (buildStampShownInUi(ImGui::GetFrameCount())) return; // G747: the editor's status bar shows it, in its own place
    const BuildStamp& b = buildStamp();
    const std::string& note = buildStampNote();
    const std::string text = b.line() + (note.empty() ? std::string() : " | " + note);
    ImFont* font = gui::imFont(ui::font(ui::Font::Ui));
    const float size = font->LegacySize;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float pad = std::round(size * 0.3f), margin = std::max(5.0f, std::round(size * 0.3f));
    // G798 (CB phone 45d549a92): the touch controls drawn now (TouchOverlay): the line stands clear of them. With any,
    // a line wider than half the screen puts its note on a second line, so it fits beside the controls, not across them.
    const std::vector<BuildStampBox> avoid = buildStampAvoid();
    std::vector<std::string> lines{ text };
    ImVec2 t = font->CalcTextSizeA(size, 1e9f, 0.0f, text.c_str());
    if (!avoid.empty() && !note.empty() && t.x + pad * 2.0f + margin > vp->Size.x * 0.5f) {
        lines = { b.line(), note };
        const ImVec2 a = font->CalcTextSizeA(size, 1e9f, 0.0f, lines[0].c_str()), n = font->CalcTextSizeA(size, 1e9f, 0.0f, lines[1].c_str());
        t = ImVec2(std::max(a.x, n.x), a.y + n.y);
    }
    const float lineH = lines.size() > 1 ? t.y / static_cast<float>(lines.size()) : t.y;
    const float w = t.x + pad * 2.0f, h = t.y + pad * 2.0f;
    // G683: over whatever covers the bottom now (the on-screen keyboard), not on its Esc key
    const float covered = vp->Size.y * buildStampBottomCovered();
    ImVec2 at(vp->Pos.x + vp->Size.x - w - margin, vp->Pos.y + vp->Size.y - covered - h - margin);
    // Up over every control box the line's box crosses, the highest last (a few passes: moving up may meet another).
    for (int pass = 0; pass < 8; ++pass) {
        bool moved = false;
        for (const BuildStampBox& c : avoid) {
            const float x0 = vp->Pos.x + c.x0 * vp->Size.x, x1 = vp->Pos.x + c.x1 * vp->Size.x;
            const float y0 = vp->Pos.y + c.y0 * vp->Size.y, y1 = vp->Pos.y + c.y1 * vp->Size.y;
            if (at.x < x1 && at.x + w > x0 && at.y < y1 && at.y + h > y0) {
                at.y = y0 - h - margin;
                moved = true;
            }
        }
        if (!moved) break;
    }
    at.y = std::max(at.y, vp->Pos.y + margin);
    auto lin = [this](float r, float g, float bl, float a) {
        auto f = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        return m_linear ? ImGui::ColorConvertFloat4ToU32(ImVec4(f(r), f(g), f(bl), a)) : ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, bl, a));
    };
    ImDrawList* dl = ImGui::GetForegroundDrawList(ImGui::GetMainViewport());
    dl->AddRectFilled(at, ImVec2(at.x + w, at.y + h), b.mismatch ? lin(0.55f, 0.05f, 0.05f, 0.85f) : lin(0.04f, 0.05f, 0.08f, 0.6f), pad);
    for (size_t i = 0; i < lines.size(); ++i) {
        // each line to the right edge of the box, as the one line was
        const float lw = lines.size() > 1 ? font->CalcTextSizeA(size, 1e9f, 0.0f, lines[i].c_str()).x : t.x;
        dl->AddText(font, size, ImVec2(at.x + pad + t.x - lw, at.y + pad + lineH * static_cast<float>(i)), lin(0.92f, 0.94f, 0.97f, 1.0f), lines[i].c_str());
    }
}

// The panels are hidden but the readout isn't: draw ImGui's foreground list alone.

void DebugUi::setVisible(bool visible) {
    // Shipping builds: the developer panels never show (khy/DevTools.h).
    if constexpr (!dev::kEnabled) visible = false;
    // An exported game shows them only when its game.json opted in (khy/RuntimeFolder.h debugToolsAllowed).
    if (visible && !debugToolsAllowed()) {
        static bool said = false;
        if (!said) {
            said = true;
            log::get("Application")->info("the developer panels are not available in this exported game (it did not opt in)");
        }
        visible = false;
    }
    m_visible = visible;
    ImGuiIO& io = ImGui::GetIO();
    if (visible) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
}

bool DebugUi::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }
bool DebugUi::wantsText() const { return ImGui::GetIO().WantTextInput; }
bool DebugUi::hasPopup() const { return ImGui::GetCurrentContext() && ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel); }

namespace gui {

TextureId texture(const rhi::Texture& texture) {
    if (!g_renderer) return 0;
    const rhi::TextureRef ref = texture.ref();
    if (auto it = g_textures.find(ref.view); it != g_textures.end()) return it->second;
    const TextureId id = g_renderer->addTexture(ref);
    if (id) g_textures.emplace(ref.view, id);
    return id;
}

TextureId texture(const Texture& texture) { return gui::texture(texture.gpu()); }

void forgetTexture(const rhi::Texture& texture) {
    auto it = g_textures.find(texture.ref().view);
    if (it == g_textures.end()) return;
    g_retired.push_back({ it->second, g_frame }); // the last frames may still draw it
    g_textures.erase(it);
}

void forgetTexture(const Texture& texture) { forgetTexture(texture.gpu()); }

} // namespace gui

} // namespace khy
