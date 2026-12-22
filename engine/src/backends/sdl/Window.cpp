#include "khy/Window.h"
#include "khy/Parse.h"
#include "khy/InputKeys.h"
#include "khy/InputEvent.h"

#include "PadReader.h"
#include "khy/GlFrame.h"
#include "khy/DevTools.h"
#include "khy/EngineSettings.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/StallSampler.h"
#include "khy/VulkanLibrary.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>

// The web (docs/WEB.md): a browser draws only when the page hands control
// back, so the game's loop waits for the next animation frame here, once a
// frame. Asyncify (build-setup/cmake/web.cmake) saves the C++ stack while it waits, so
// Application::run keeps its plain while loop and every local in it. The
// browser paces requestAnimationFrame to the display, which is the vsync.
// It also times each frame's own work (from the wait's end to the next
// wait), the part a game controls, into Module.khyFrames for the page's
// frame-time readout (index.html?stats, docs/WEB.md).
EM_ASYNC_JS(void, khy_web_wait_frame, (), {
    const now = performance.now();
    const f = Module.khyFrames || (Module.khyFrames = { work: [], interval: [], resumed: 0 });
    if (f.resumed) {
        f.work.push(now - f.resumed);
        if (f.work.length > 240) f.work.shift();
    }
    const shown = await new Promise(resolve => requestAnimationFrame(resolve));
    if (f.shown) {
        f.interval.push(shown - f.shown);
        if (f.interval.length > 240) f.interval.shift();
    }
    f.shown = shown;
    f.resumed = performance.now();
});
#endif

namespace khy {

// assets/branding/generated/app-128.png, embedded by engine/CMakeLists.txt.
extern const unsigned char kEngineIconPng[];
extern const std::size_t kEngineIconPngSize;

namespace {

// Which ways a phone or tablet screen may turn (only Android and iOS read
// the hint). A game follows the phone as it is turned, respecting the
// phone's rotation lock: people, children most of all, turn their phones
// all the time, and every layout works both ways. KHY_ORIENTATION=landscape
// or =portrait holds one way (the benchmark app runs every demo both ways).
const char* orientationHint() {
    const char* env = std::getenv("KHY_ORIENTATION");
    const std::string_view choice = env ? env : "";
    if (choice == "portrait") return "Portrait PortraitUpsideDown";
    if (choice == "landscape") return "LandscapeLeft LandscapeRight";
    return "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown";
}

} // namespace

WindowPin windowPinFrom(const char* text) {
    if (!text) return {};
    std::string_view rest = text;
    const std::optional<int> w = takeNumber<int>(rest);
    if (!w || !takeChar(rest, 'x')) return {};
    const std::optional<int> h = takeNumber<int>(rest);
    if (!h || !rest.empty()) return {}; // anything after the size ("1280x720x2") is a typo, not 1280 x 720
    if (*w < 64 || *h < 64 || *w > 16384 || *h > 16384) return {};
    return { *w, *h };
}

WindowPin windowPinFromArguments(const std::vector<std::string>& args) {
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--size") return i + 1 < args.size() ? windowPinFrom(args[i + 1].c_str()) : WindowPin{};
        if (a.rfind("--size=", 0) == 0) return windowPinFrom(a.c_str() + 7);
    }
    return {};
}

std::vector<std::string> processArguments() {
    std::vector<std::string> out;
#ifdef __linux__
    if (FILE* f = std::fopen("/proc/self/cmdline", "rb")) {
        std::string all;
        char buf[512];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n);
        std::fclose(f);
        size_t start = 0;
        while (start < all.size()) {
            const size_t end = all.find('\0', start);
            out.push_back(all.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (!out.empty()) out.erase(out.begin());
    }
#endif
    return out;
}

WindowPin defaultWindowSize(int gameWidth, int gameHeight, int screenWidth, int screenHeight) {
    if (gameWidth <= 0 || gameHeight <= 0 || screenWidth <= 0 || screenHeight <= 0) return {};
    const double fit = 0.8 * std::min(double(screenWidth) / gameWidth, double(screenHeight) / gameHeight);
    const double scale = std::clamp(fit, 0.5, 2.0);
    const int w = std::max(64, int(gameWidth * scale) & ~1);
    const int h = std::max(64, int(gameHeight * scale) & ~1);
    return { w, h };
}

WindowPin editorWindowSize(int screenWidth, int screenHeight) {
    const bool known = screenWidth > 0 && screenHeight > 0;
    return { known ? std::min(1920, screenWidth) : 1920, known ? std::min(1080, screenHeight) : 1080 };
}

WindowMode windowModeFor(const WindowPin& pin, const WindowMode& asked) {
    if (!pin.pinned()) return asked;
    return { false, false, pin.width, pin.height };
}

std::string windowModeText(const WindowMode& mode) {
    const bool sized = mode.width > 0 && mode.height > 0;
    const std::string size = sized ? std::to_string(mode.width) + " x " + std::to_string(mode.height) : std::string();
    if (!mode.fullscreen) return sized ? "window " + size : std::string("window at the game's own size");
    const char* kind = mode.exclusive ? "exclusive full screen" : "full screen";
    return sized ? std::string(kind) + " " + size : std::string(kind) + " at the desktop size";
}

Window::Window(const std::string& title, uint32_t width, uint32_t height) {
    SDL_SetHint(SDL_HINT_ORIENTATIONS, orientationHint());
    // Closing the window comes as SDL_EVENT_WINDOW_CLOSE_REQUESTED only, so setCloseGuard can keep it open.
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    // Tests and demos (KHY_FULL_SPEED_IN_BACKGROUND, see Application): a
    // window without the focus still hears its (virtual) pads.
    if (dev::flag("KHY_FULL_SPEED_IN_BACKGROUND")) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // pollEvents() reads the pads itself, timed apart from the window system.
    SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0");
    // Android's back button is the game's (a menu page back, the pause menu in play; GameShellModule), not the
    // system's, which put the whole app away (phone n109: back didn't close Settings).
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    // The click that brings the window to the front also acts (editor usability log 19 Dec, rows 1, 37, 46: "the first
    // click often only shows the tooltip and does nothing; a second click works"). SDL drops it by default: on X11 a
    // click within 10 ms of the window getting the focus, on Windows the click that activates the window. Going back
    // and forth between the editor and another app (a browser, the docs, Claude) made every first click a dead one.
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    // The web: the game waits for the browser in one place only, pollEvents (khy_web_wait_frame above): SDL must not pause
    // inside SDL_GL_SwapWindow or SDL_Delay too (SDL3's Emscripten_GLES_SwapWindow calls emscripten_sleep). Those
    // calls come from functions Asyncify doesn't rewrite (web_asyncify.json), and a second one before the first has
    // unwound aborts the page with "invalid state: 1", as games that draw loading frames while they start did.
    // https://emscripten.org/docs/porting/asyncify.html (ASYNCIFY_ONLY)

#ifdef __EMSCRIPTEN__
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
#endif
    // KHY_WINDOW opens the window at the pinned size instead of the game's own (WindowPin).
    m_pin = windowPinFrom(std::getenv("KHY_WINDOW"));
    if (const WindowPin flag = windowPinFromArguments(processArguments()); flag.pinned()) m_pin = flag; // --size wins
    if (m_pin.pinned()) {
        width = static_cast<uint32_t>(m_pin.width);
        height = static_cast<uint32_t>(m_pin.height);
    }
    // Who the program is, before SDL_Init: on Wayland the compositor takes the
    // taskbar icon and name from the desktop entry whose name matches this
    // identifier (com.kreativekompas.khy.desktop, which `./khy install-icon`
    // writes, docs/EDITOR.md "The icon"). Wayland ignores SDL_SetWindowIcon
    // without xdg-toplevel-icon, so without the entry the icon is SDL's
    // default. A game that set its own identifier, or SDL_APP_ID, keeps it.
    if (!SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING))
        SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING, kAppIdentifier);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    m_title = title;
    // Nothing pins the size: open at the game's size scaled to the screen
    // (defaultWindowSize), not always at the size the game was written for.
    // A size saved in settings.json is applied afterwards and wins.
    // The editor opens at 1920 x 1080 (less on a smaller screen) whatever the game's own size (Kees 2026-11-27); a size
    // saved in settings.json still wins.
    const char* editor = std::getenv("KHY_EDITOR");
    if (!m_pin.pinned() && editor && std::string(editor) == "1") {
        SDL_Rect area{};
        const SDL_DisplayID display = SDL_GetPrimaryDisplay();
        if (!display || !SDL_GetDisplayUsableBounds(display, &area)) area = SDL_Rect{};
        const WindowPin size = editorWindowSize(area.w, area.h);
        width = static_cast<uint32_t>(size.width);
        height = static_cast<uint32_t>(size.height);
    } else if (!m_pin.pinned()) {
        SDL_Rect area{};
        const SDL_DisplayID display = SDL_GetPrimaryDisplay();
        if (display && SDL_GetDisplayUsableBounds(display, &area)) {
            const WindowPin fit = defaultWindowSize(static_cast<int>(width), static_cast<int>(height), area.w, area.h);
            if (fit.pinned()) {
                width = static_cast<uint32_t>(fit.width);
                height = static_cast<uint32_t>(fit.height);
            }
        }
    }
    m_width = width;
    m_height = height;
    // Vulkan, or the GL tier (khy/GlFrame.h) in a GL window: KHY_RENDERER,
    // else the player's choice in settings.json (next to the executable:
    // the runtime directory is entered before the window), else automatic.
    const GpuStart start = gpuStartChoice(loadSettingsFile("settings.json", nullptr, EngineSettings{}).graphics.renderer);
    m_backendsLeft = gpuBackendsToTry(start);
    m_backendSource = start.source;
    m_backendForced = start.forced;
    m_backendAuto = start.choice == GpuChoice::Auto;
    if (!openNextBackend()) {
        std::string why;
        for (const std::string& n : m_backendNotes) why += (why.empty() ? "" : "; ") + n;
        throw std::runtime_error("SDL_CreateWindow failed: " + why);
    }
}

void Window::showError(const std::string& title, const std::string& text) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), text.c_str(), m_window);
}

bool Window::openNextBackend() {
    while (!m_backendsLeft.empty()) {
        const GpuBackend next = m_backendsLeft.front();
        m_backendsLeft.erase(m_backendsLeft.begin());
        if (open(next)) return true;
    }
    return false;
}

namespace {
SDL_HitTestResult SDLCALL titleBarHit(SDL_Window*, const SDL_Point* at, void* height) {
    const int top = *static_cast<const int*>(height);
    return top > 0 && at && at->y >= 0 && at->y < top ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}
} // namespace

bool Window::open(GpuBackend backend) {
    if (m_window) {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
    if (!m_vulkanLibrary.empty()) {
        SDL_Vulkan_UnloadLibrary();
        m_vulkanLibrary.clear();
    }
    SDL_WindowFlags api = SDL_WINDOW_VULKAN;
    if (backend == GpuBackend::Vulkan) {
        loadVulkanLibrary();
    } else {
        prepareGlWindow(backend);
        api = SDL_WINDOW_OPENGL;
    }
    // A pinned size (KHY_WINDOW) makes a window the player can't resize: a fixed size is also
    // what tiling desktops (Hyprland, Sway, i3) read as "float me at this size" instead of
    // stretching the window over the whole screen, so the run really renders at that size.
    const SDL_WindowFlags resizable = m_pin.pinned() ? SDL_WindowFlags{ 0 } : SDL_WINDOW_RESIZABLE;
    m_window = SDL_CreateWindow(m_title.c_str(), static_cast<int>(m_width), static_cast<int>(m_height),
                                api | resizable | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!m_window) {
        m_backendNotes.push_back(std::string("no ") + gpuBackendName(backend) + " window: " + SDL_GetError());
        return false;
    }
    m_backend = backend;
    // The editor's top bar moves the window (setTitleBarDrag). Wayland starts a compositor move, so a floating window follows.
    if (!SDL_SetWindowHitTest(m_window, titleBarHit, &m_titleDrag))
        log::get("Window")->info("no window dragging from the title bar here ({})", SDL_GetError());
    setIconFromPng(kEngineIconPng, kEngineIconPngSize);
    return true;
}

void Window::loadVulkanLibrary() {
    // Before the window: SDL loads Vulkan when a Vulkan window is made, and
    // takes the library loaded here instead of searching (P3). The log is
    // not up yet: VulkanDevice reports what happened.
    const char* base = SDL_GetBasePath();
    const char* override = dev::env("KHY_VULKAN_LIBRARY");
    for (const std::string& path : vulkanLibraryCandidates(base ? base : "", override ? override : "", vulkanLibraryPlatform())) {
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())), ec)) {
            if (override) m_vulkanLibraryNotes.push_back("KHY_VULKAN_LIBRARY: no file " + path + "; using the system's Vulkan");
            continue;
        }
        if (SDL_Vulkan_LoadLibrary(path.c_str())) {
            m_vulkanLibrary = path;
            return;
        }
        m_vulkanLibraryNotes.push_back("could not load Vulkan from " + path + ": " + SDL_GetError());
    }
}

bool Window::setIconFromPng(const unsigned char* png, size_t size) { return setIconFromPngOn(m_window, png, size); }

bool Window::setIconFromPngOn(SDL_Window* window, const unsigned char* png, size_t size) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(png, static_cast<int>(size), &w, &h, &channels, 4);
    if (!pixels) return false;
    SDL_Surface* surface = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
    // Some platforms (Wayland without the xdg-toplevel-icon protocol,
    // macOS, which takes the icon from the app bundle) have no per-window
    // icon; SDL reports that as a failure, which is harmless here.
    const bool ok = surface && SDL_SetWindowIcon(window, surface);
    if (surface) SDL_DestroySurface(surface);
    stbi_image_free(pixels);
    return ok;
}

namespace {
SDL_Cursor* g_cursors[size_t(CursorShape::Hidden)] = {}; // made the first time each is shown
CursorShape g_cursorShown = CursorShape::Arrow;
bool g_cursorSet = false;
} // namespace

Window::~Window() {
    for (SDL_Cursor*& c : g_cursors)
        if (c) {
            SDL_DestroyCursor(c);
            c = nullptr;
        }
    g_cursorSet = false;
    for (Extra& e : m_extras) SDL_DestroyWindow(e.window);
    m_extras.clear();
    if (m_window) {
        SDL_DestroyWindow(m_window);
    }
    SDL_Quit();
}

bool Window::pollEvents(const EventCallback& onEvent) {
#ifdef __EMSCRIPTEN__
    khy_web_wait_frame();
#endif
    // Deltas are per-frame — reset them here, then accumulate below as
    // events for this frame come in.
    m_mouseState.deltaX = 0.0f;
    m_mouseState.deltaY = 0.0f;
    m_mouseState.scrollDelta = 0.0f;

    // One pump, in timed parts (PumpTimes), then the events it queued.
    // SDL_PollEvent would pump on its own; SDL_PeepEvents doesn't, so the
    // parts are measured once each. The joysticks are read here and not
    // inside SDL_PumpEvents (SDL_HINT_AUTO_UPDATE_JOYSTICKS is off, see the
    // constructor), so a slow pad shows as "pads", not as the window.
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    m_pumpTimes = {};
    const Clock::time_point t0 = Clock::now();
    // The pad thread holds SDL's joystick lock while it reads the pads, and the pump takes it for
    // hotplug: take it here first, timed, so that wait is not counted as the window system (PF6d).
    double lockMs = 0.0;
    if (SDL_WasInit(SDL_INIT_JOYSTICK) && PadReader::get().threaded()) {
        SDL_LockJoysticks();
        SDL_UnlockJoysticks();
        lockMs = ms(t0, Clock::now());
    }
    const Clock::time_point tPump = Clock::now();
    // The pad thread updates SDL's joysticks itself while it runs (khy/PadReader.h).
    if (SDL_WasInit(SDL_INIT_JOYSTICK) && !PadReader::get().threaded()) SDL_UpdateJoysticks();
    const Clock::time_point t1 = Clock::now();
    {
        // Off by default: with a limit set, a slow pump gets stack samples that name the part (PF6d).
        StallSampler::Scope watch("SDL_PumpEvents");
        SDL_PumpEvents();
    }
    const Clock::time_point t2 = Clock::now();
    m_pumpTimes.padsMs = ms(tPump, t1);
    m_pumpTimes.padLockMs = lockMs;
    m_pumpTimes.systemMs = ms(t1, t2);
    // Only what is queued now: an event a handler pushes waits for the next
    // frame, as with SDL_PollEvent.
    const int queued = SDL_PeepEvents(nullptr, 0, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
    SDL_Event event;
    Clock::time_point before = t2;
    for (int n = 0; n < queued && SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1; ++n) {
        if (onEvent) onEvent(event);

        switch (event.type) {
            case SDL_EVENT_QUIT:
                m_shouldClose = true;
                break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                // The main window only: a popped-out editor panel's own window closing is not the program closing.
                if (m_window && event.window.windowID == SDL_GetWindowID(m_window) && !(m_closeGuard && m_closeGuard())) m_shouldClose = true;
                // An extra window (openExtra, G640): the game hears it (takeCloseRequests), the run goes on.
                if (const int extra = windowOf(event);
                    extra != 0 && std::find(m_closeRequests.begin(), m_closeRequests.end(), extra) == m_closeRequests.end())
                    m_closeRequests.push_back(extra);
                break;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_MAXIMIZED:
            case SDL_EVENT_WINDOW_RESTORED:
                if (Extra* extra = findExtra(windowOf(event))) extra->resized = true; // its own swapchain, not this window's
                else m_resized = true;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE && m_quitOnEscape) {
                    m_shouldClose = true;
                }
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                // A button let go outside the window (or a browser's frame) sends nothing: none stays held.
                m_mouseState.leftButtonDown = m_mouseState.rightButtonDown = m_mouseState.middleButtonDown = false;
                // Alt-tab: the mouse goes free at once, for the desktop (Hyprland kept it locked to the game's window); the
                // game gets it back on a click inside the window, never by itself (Kees 2026-12-09).
                if (m_window && event.window.windowID == SDL_GetWindowID(m_window)) {
                    m_unfocused = true;
                    if (SDL_GetWindowRelativeMouseMode(m_window)) {
                        m_regrabOnClick = true;
                        SDL_SetWindowRelativeMouseMode(m_window, false);
                    }
                    SDL_SetWindowMouseGrab(m_window, false);
                }
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                if (m_window && event.window.windowID == SDL_GetWindowID(m_window)) m_unfocused = false; // (no grab until a click)
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (!fromMain(event)) break; // an extra window's mouse is in its InputEvents only (G640)
                m_mouseState.deltaX += event.motion.xrel;
                m_mouseState.deltaY += event.motion.yrel;
                m_mouseState.x = event.motion.x;
                m_mouseState.y = event.motion.y;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (!fromMain(event)) break;
                m_mouseState.scrollDelta += event.wheel.y;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                if (!fromMain(event)) break;
                bool down = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                // Back in the window after alt-tab: the click takes the mouse back for the game (if it still wants it).
                if (down && m_regrabOnClick && !m_unfocused && m_window) {
                    m_regrabOnClick = false;
                    SDL_SetWindowRelativeMouseMode(m_window, true);
                }
                if (event.button.button == SDL_BUTTON_LEFT) m_mouseState.leftButtonDown = down;
                if (event.button.button == SDL_BUTTON_RIGHT) m_mouseState.rightButtonDown = down;
                if (event.button.button == SDL_BUTTON_MIDDLE) m_mouseState.middleButtonDown = down;
                m_mouseState.x = event.button.x;
                m_mouseState.y = event.button.y;
                break;
            }
            default:
                break;
        }
        const Clock::time_point after = Clock::now();
        if (const double e = ms(before, after); e > m_pumpTimes.slowestEventMs) {
            m_pumpTimes.slowestEventMs = e;
            m_pumpTimes.slowestEventType = event.type;
        }
        before = after;
        ++m_pumpTimes.events;
    }
    m_pumpTimes.handlingMs = ms(t2, before);
    // The size itself, every pump: a maximize whose resize event never arrives (Kees 2026-11-29: the window frame went
    // to the whole screen, the picture stayed 1920 x 1080; full screen worked) still gets a swapchain of the new size.
    if (m_window) {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(m_window, &w, &h);
        if ((w != m_seenWidth || h != m_seenHeight) && m_seenWidth > 0) m_resized = true;
        m_seenWidth = w;
        m_seenHeight = h;
    }
    for (Extra& extra : m_extras) { // the same for the extra windows (G640)
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(extra.window, &w, &h);
        if ((w != extra.seenWidth || h != extra.seenHeight) && extra.seenWidth > 0) extra.resized = true;
        extra.seenWidth = w;
        extra.seenHeight = h;
    }
    return !m_shouldClose;
}

void Window::getFramebufferSize(int& width, int& height) const {
    SDL_GetWindowSizeInPixels(m_window, &width, &height);
}

void Window::surfaceSize(int& width, int& height) const {
    width = height = 0;
    // SDL keeps giving the size from before the window was minimised, so the system is asked too.
    if (m_window && platform::windowHasArea(nativeWindow())) getFramebufferSize(width, height);
}

void Window::setFullscreen(bool fullscreen) {
    if (m_pin.pinned()) return; // KHY_WINDOW: the run keeps its pinned size
    SDL_SetWindowFullscreen(m_window, fullscreen);
}

std::vector<Window::DisplayInfo> Window::displays() const {
    std::vector<DisplayInfo> out;
    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    if (!ids) return out;
    const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    for (int i = 0; i < count; ++i) {
        DisplayInfo d;
        d.id = ids[i];
        const char* name = SDL_GetDisplayName(ids[i]);
        d.name = name && *name ? name : "Display " + std::to_string(i + 1);
        int same = 0;
        for (const DisplayInfo& o : out)
            if (o.name == d.name || o.name.rfind(d.name + " (", 0) == 0) ++same;
        if (same > 0) d.name += " (" + std::to_string(same + 1) + ")";
        SDL_Rect r{};
        if (SDL_GetDisplayBounds(ids[i], &r)) {
            d.x = r.x;
            d.y = r.y;
            d.width = r.w;
            d.height = r.h;
        }
        if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(ids[i])) d.refreshRate = mode->refresh_rate;
        const float scale = SDL_GetDisplayContentScale(ids[i]);
        d.scale = scale > 0.0f ? scale : 1.0f;
        d.primary = ids[i] == primary;
        out.push_back(std::move(d));
    }
    SDL_free(ids);
    return out;
}

int Window::displayIndex() const {
    const SDL_DisplayID current = SDL_GetDisplayForWindow(m_window);
    const std::vector<DisplayInfo> list = displays();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].id == current) return static_cast<int>(i);
    return -1;
}

bool Window::moveToDisplay(int index) {
    const std::vector<DisplayInfo> list = displays();
    if (index < 0 || static_cast<size_t>(index) >= list.size()) return false;
    if (displayIndex() == index) return true;
    const bool full = isFullscreen();
    if (full) SDL_SetWindowFullscreen(m_window, false);
    const SDL_DisplayID id = list[static_cast<size_t>(index)].id;
    SDL_SetWindowPosition(m_window, static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(id)), static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(id)));
    SDL_SyncWindow(m_window);
    if (full) SDL_SetWindowFullscreen(m_window, true);
    m_resized = true;
    return true;
}

const Window::Extra* Window::findExtra(int id) const {
    for (const Extra& e : m_extras)
        if (e.id == id) return &e;
    return nullptr;
}

Window::Extra* Window::findExtra(int id) {
    for (Extra& e : m_extras)
        if (e.id == id) return &e;
    return nullptr;
}

int Window::openExtra(const std::string& title, int width, int height, int display) {
    if (!m_window) return 0;
    const SDL_WindowFlags api = m_backend == GpuBackend::Vulkan ? SDL_WINDOW_VULKAN : SDL_WINDOW_OPENGL;
    SDL_Window* w = SDL_CreateWindow(title.c_str(), std::max(1, width), std::max(1, height), api | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!w) {
        log::get("Window")->warn("no extra window '{}': {}", title, SDL_GetError());
        return 0;
    }
    const std::vector<DisplayInfo> list = displays();
    int index = display;
    if (index < 0 || static_cast<size_t>(index) >= list.size()) {
        const int own = displayIndex();
        index = list.size() > 1 && own >= 0 ? (own + 1) % static_cast<int>(list.size()) : own; // the next screen, if there is one
    }
    if (index >= 0 && static_cast<size_t>(index) < list.size()) {
        const SDL_DisplayID id = list[static_cast<size_t>(index)].id;
        SDL_SetWindowPosition(w, static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(id)), static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(id)));
        // On this window's own screen (one screen): side by side with it, both inside the screen (G640 r3: r2 put it
        // 315 px right of the main window, over 75% of it and past the screen's edge). Too wide for both: the main
        // window and this one each get half the screen (a KHY_WINDOW-pinned main window keeps its size and this one
        // gets what is left beside it). A full screen main window is left alone.
        SDL_Rect area{};
        int mx = 0, my = 0, mw = 0, mh = 0;
        if (index == displayIndex() && !isFullscreen() && SDL_GetDisplayUsableBounds(id, &area) && SDL_GetWindowPosition(m_window, &mx, &my)
            && SDL_GetWindowSize(m_window, &mw, &mh) && mw > 0 && mh > 0) {
            constexpr int kGap = 8, kNarrowest = 320;
            int ww = std::max(1, width), wh = std::max(1, height);
            if (mw + kGap + ww > area.w) {
                if (!m_pin.pinned()) {
                    const int half = std::max(kNarrowest, (area.w - kGap) / 2);
                    mh = std::max(1, mh * half / mw);
                    mw = half;
                    SDL_SetWindowSize(m_window, mw, mh);
                }
                const int room = std::max(kNarrowest, area.w - mw - kGap);
                wh = std::max(1, wh * room / ww);
                ww = room;
                SDL_SetWindowSize(w, ww, wh);
            }
            // both as one row, centred on the screen (the main window keeps its height on screen when it fits)
            const int row = mw + kGap + ww;
            mx = area.x + std::max(0, (area.w - row) / 2);
            int top = 0, left = 0, bottom = 0, right = 0; // the title bar stays on the screen too
            if (!SDL_GetWindowBordersSize(m_window, &top, &left, &bottom, &right)) top = 0;
            my = std::clamp(my, area.y + top, std::max(area.y + top, area.y + area.h - std::max(mh, wh)));
            const int ex = std::max(area.x, std::min(mx + mw + kGap, area.x + area.w - ww));
            const int step = 48 * static_cast<int>(m_extras.size()); // a 3rd or 4th player's window steps down a little
            const int ey = std::clamp(my + step, area.y + top, std::max(area.y + top, area.y + area.h - wh));
            SDL_SetWindowPosition(m_window, mx, my);
            SDL_SetWindowPosition(w, ex, ey);
            log::get("Window")->info("extra window beside the main one on one screen: main {} x {} at {}, {}; extra {} x {} at {}, {} (G640 r3)",
                                     mw, mh, mx, my, ww, wh, ex, ey);
            width = ww;
            height = wh;
        }
    }
    Extra e;
    e.id = m_nextExtraId++;
    e.window = w;
    m_extras.push_back(e);
    setIconFromPngOn(w, kEngineIconPng, kEngineIconPngSize);
    log::get("Window")->info("extra window {} '{}' open, {} x {} points, on display {}", e.id, title, width, height, index);
    return e.id;
}

void Window::hideExtra(int id) {
    if (Extra* e = findExtra(id)) SDL_HideWindow(e->window);
}

void Window::destroyExtra(int id) {
    for (auto it = m_extras.begin(); it != m_extras.end(); ++it) {
        if (it->id != id) continue;
        SDL_DestroyWindow(it->window);
        m_extras.erase(it);
        m_closeRequests.erase(std::remove(m_closeRequests.begin(), m_closeRequests.end(), id), m_closeRequests.end());
        return;
    }
}

std::vector<int> Window::extraIds() const {
    std::vector<int> ids;
    ids.reserve(m_extras.size());
    for (const Extra& e : m_extras) ids.push_back(e.id);
    return ids;
}

SDL_Window* Window::handleOf(int id) const {
    if (id == 0) return m_window;
    const Extra* e = findExtra(id);
    return e ? e->window : nullptr;
}

void Window::framebufferSizeOf(int id, int& width, int& height) const {
    width = height = 0;
    if (SDL_Window* w = handleOf(id)) SDL_GetWindowSizeInPixels(w, &width, &height);
}

bool Window::resizedOf(int id) const {
    if (id == 0) return m_resized;
    const Extra* e = findExtra(id);
    return e && e->resized;
}

void Window::clearResizedOf(int id) {
    if (id == 0) m_resized = false;
    else if (Extra* e = findExtra(id)) e->resized = false;
}

bool Window::minimizedOf(int id) const {
    SDL_Window* w = handleOf(id);
    return !w || (SDL_GetWindowFlags(w) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
}

int Window::windowOf(const SDL_Event& event) const {
    if (m_extras.empty()) return 0;
    SDL_Window* w = SDL_GetWindowFromEvent(&event);
    if (!w || w == m_window) return 0;
    for (const Extra& e : m_extras)
        if (e.window == w) return e.id;
    return 0;
}

std::vector<int> Window::takeCloseRequests() {
    std::vector<int> out;
    out.swap(m_closeRequests);
    return out;
}

bool Window::moveToDisplay(const std::string& name) {
    if (name.empty()) return false;
    const std::vector<DisplayInfo> list = displays();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == name) return moveToDisplay(static_cast<int>(i));
    return false;
}

std::vector<Window::Resolution> Window::resolutions() const {
    std::vector<Resolution> out;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(m_window);
    int count = 0;
    SDL_DisplayMode** modes = display ? SDL_GetFullscreenDisplayModes(display, &count) : nullptr;
    if (!modes) return out;
    for (int i = 0; i < count; ++i) {
        const Resolution r{ modes[i]->w, modes[i]->h };
        if (r.width > 0 && r.height > 0 && std::find(out.begin(), out.end(), r) == out.end()) out.push_back(r);
    }
    SDL_free(modes);
    std::sort(out.begin(), out.end(), [](const Resolution& a, const Resolution& b) { return a.width != b.width ? a.width > b.width : a.height > b.height; });
    return out;
}

void Window::applyMode(bool fullscreen, bool exclusive, int width, int height) {
    const WindowMode asked{ fullscreen, fullscreen && exclusive, width, height };
    const WindowMode use = windowModeFor(m_pin, asked);
    if (use != asked && !m_pinNoted) {
        m_pinNoted = true;
        log::get("Window")->info("KHY_WINDOW pins the window at {} x {}; the saved {} is kept for later runs", m_pin.width, m_pin.height,
                                 windowModeText(asked));
    }
    fullscreen = use.fullscreen;
    exclusive = use.exclusive;
    width = use.width;
    height = use.height;
    const AppliedMode want{ true, fullscreen, fullscreen && exclusive, width, height };
    if (want == m_appliedMode) return;
    const bool first = !m_appliedMode.set;
    m_appliedMode = want;
    if (!fullscreen) {
        // The first call (from the saved settings at start) leaves the size the game opened with alone at 0 x 0.
        if (isFullscreen()) SDL_SetWindowFullscreen(m_window, false);
        if (width > 0 && height > 0) {
            SDL_SetWindowSize(m_window, width, height);
            if (!first) SDL_SetWindowPosition(m_window, static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(SDL_GetDisplayForWindow(m_window))),
                                              static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(SDL_GetDisplayForWindow(m_window))));
        }
    } else if (!exclusive) {
        SDL_SetWindowFullscreenMode(m_window, nullptr); // borderless: the desktop's mode
        SDL_SetWindowFullscreen(m_window, true);
    } else {
        const SDL_DisplayID display = SDL_GetDisplayForWindow(m_window);
        const SDL_DisplayMode* desktop = display ? SDL_GetDesktopDisplayMode(display) : nullptr;
        SDL_DisplayMode mode{};
        const int w = width > 0 ? width : desktop ? desktop->w : 0;
        const int h = height > 0 ? height : desktop ? desktop->h : 0;
        if (display && w > 0 && SDL_GetClosestFullscreenDisplayMode(display, w, h, 0.0f, true, &mode)) SDL_SetWindowFullscreenMode(m_window, &mode);
        else SDL_SetWindowFullscreenMode(m_window, nullptr);
        SDL_SetWindowFullscreen(m_window, true);
    }
    SDL_SyncWindow(m_window);
    m_resized = true;
}

bool Window::isFullscreen() const {
    return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN) != 0;
}

float Window::pixelsPerPoint() const {
    int w = 0, h = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(m_window, &w, &h);
    SDL_GetWindowSizeInPixels(m_window, &pw, &ph);
    return (w > 0 && pw > 0) ? static_cast<float>(pw) / static_cast<float>(w) : 1.0f;
}

void Window::setTextInputArea(int x, int y, int width, int height) {
    if (!m_window) return;
    const SDL_Rect area{ x, y, width, height };
    SDL_SetTextInputArea(m_window, &area, 0);
}

bool Window::background() const {
    const SDL_WindowFlags flags = SDL_GetWindowFlags(m_window);
    return !(flags & SDL_WINDOW_INPUT_FOCUS) || (flags & SDL_WINDOW_MINIMIZED);
}

bool Window::safeArea(int& x, int& y, int& width, int& height) const {
    SDL_Rect safe{};
    if (!m_window || !SDL_GetWindowSafeArea(m_window, &safe)) return false;
    x = safe.x;
    y = safe.y;
    width = safe.w;
    height = safe.h;
    return true;
}

void Window::pumpEvents() const { SDL_PumpEvents(); }

void Window::postQuit() const {
    SDL_Event quit;
    SDL_zero(quit);
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

bool Window::keyHeld(Key key) const {
    int count = 0;
    const bool* state = SDL_GetKeyboardState(&count);
    const int index = static_cast<int>(key);
    if (std::find(m_injectedHeld.begin(), m_injectedHeld.end(), index) != m_injectedHeld.end()) return true;
    return state && index > 0 && index < count && state[index];
}

void Window::mousePosition(float& x, float& y) const {
    x = y = 0.0f;
    SDL_GetMouseState(&x, &y);
}

bool Window::anyMouseButtonDown() const { return SDL_GetMouseState(nullptr, nullptr) != 0; }

void Window::openFileDialog(const std::vector<FileFilter>& filters, bool multiple, std::function<void(const std::vector<std::string>&)> done) {
    struct Request {
        std::vector<FileFilter> filters;
        std::vector<SDL_DialogFileFilter> sdl;
        std::function<void(const std::vector<std::string>&)> done;
    };
    auto* request = new Request{ filters, {}, std::move(done) }; // freed when the dialog answers
    for (const FileFilter& f : request->filters) request->sdl.push_back({ f.name.c_str(), f.extensions.c_str() });
    SDL_ShowOpenFileDialog(
        [](void* user, const char* const* files, int) {
            std::unique_ptr<Request> r(static_cast<Request*>(user));
            std::vector<std::string> paths;
            // A cancelled window answers with no list, or (zenity) with one empty name: either way no files (b58 sweep:
            // a cancel opened the Import window with an empty row).
            for (; files && *files; ++files)
                if (**files) paths.emplace_back(*files);
            if (r->done) r->done(paths);
        },
        request, m_window, request->sdl.data(), static_cast<int>(request->sdl.size()), nullptr, multiple);
}

void Window::openFolderDialog(const std::string& start, std::function<void(const std::string&)> done) {
    // KHY_PICK_FOLDER=<path> (developer builds, tests and pictures on a machine with no folder dialog): answer at once.
    if constexpr (dev::kEnabled)
        if (const char* f = dev::env("KHY_PICK_FOLDER"); f && *f) {
            if (done) done(f);
            return;
        }
    auto* request = new std::function<void(const std::string&)>(std::move(done)); // freed when the dialog answers
    SDL_ShowOpenFolderDialog(
        [](void* user, const char* const* folders, int) {
            std::unique_ptr<std::function<void(const std::string&)>> r(static_cast<std::function<void(const std::string&)>*>(user));
            if (*r) (*r)(folders && *folders ? std::string(*folders) : std::string());
        },
        request, m_window, start.empty() ? nullptr : start.c_str(), false);
}

} // namespace khy

namespace khy {

void Window::size(int& width, int& height) const {
    width = height = 0;
    if (m_window) SDL_GetWindowSize(m_window, &width, &height);
}

void Window::setMouseCaptured(bool captured) {
    if (!m_window) return;
    // Away (alt-tabbed) or back but not clicked in yet: the capture waits for the click (see the event pump); a game that
    // grabs every frame no longer pulls the mouse back from the desktop.
    if (captured && (m_unfocused || m_regrabOnClick)) {
        m_regrabOnClick = true;
        return;
    }
    if (!captured) m_regrabOnClick = false;
    SDL_SetWindowRelativeMouseMode(m_window, captured);
}

bool Window::mouseCaptured() const { return m_window && SDL_GetWindowRelativeMouseMode(m_window); }

uint16_t Window::heldMods() const {
    const SDL_Keymod m = SDL_GetModState();
    uint16_t r = 0;
    if (m & SDL_KMOD_SHIFT) r |= static_cast<uint16_t>(Mod::Shift);
    if (m & SDL_KMOD_CTRL) r |= static_cast<uint16_t>(Mod::Ctrl);
    if (m & SDL_KMOD_ALT) r |= static_cast<uint16_t>(Mod::Alt);
    if (m & SDL_KMOD_GUI) r |= static_cast<uint16_t>(Mod::Super);
    if (m & SDL_KMOD_CAPS) r |= static_cast<uint16_t>(Mod::CapsLock);
    if (m & SDL_KMOD_NUM) r |= static_cast<uint16_t>(Mod::NumLock);
    return r;
}

void Window::warpMouse(float x, float y) {
    if (m_window) SDL_WarpMouseInWindow(m_window, x, y);
}

void Window::injectMouseButton(MouseButton button, bool down) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.timestamp = SDL_GetTicksNS();
    e.button.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    e.button.which = 0; // not SDL_TOUCH_MOUSEID: the tools treat it as a mouse
    e.button.button = static_cast<Uint8>(button);
    e.button.down = down;
    e.button.clicks = 1;
    e.button.x = m_mouseState.x;
    e.button.y = m_mouseState.y;
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected mouse button lost: {}", SDL_GetError());
}

void Window::injectMouseMove(float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.timestamp = SDL_GetTicksNS();
    e.motion.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    e.motion.which = 0;
    e.motion.x = x;
    e.motion.y = y;
    e.motion.xrel = x - m_mouseState.x;
    e.motion.yrel = y - m_mouseState.y;
    if (m_mouseState.leftButtonDown) e.motion.state |= SDL_BUTTON_LMASK;
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected mouse move lost: {}", SDL_GetError());
}

void Window::injectMouseWheel(float dx, float dy) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.timestamp = SDL_GetTicksNS();
    e.wheel.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    e.wheel.x = dx;
    e.wheel.y = dy;
    e.wheel.mouse_x = m_mouseState.x;
    e.wheel.mouse_y = m_mouseState.y;
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected mouse wheel lost: {}", SDL_GetError());
}

void Window::injectPadButton(PadButton button, bool down) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.timestamp = SDL_GetTicksNS();
    e.gbutton.button = static_cast<Uint8>(button); // khy::PadButton has SDL's numbers
    e.gbutton.down = down;
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected pad button lost: {}", SDL_GetError());
}

void Window::injectPadAxis(PadAxis axis, float value) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    e.gaxis.timestamp = SDL_GetTicksNS();
    e.gaxis.axis = static_cast<Uint8>(axis);
    e.gaxis.value = static_cast<Sint16>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected pad axis lost: {}", SDL_GetError());
}

void Window::injectKey(Key key, bool down) {
    {
        const SDL_Scancode sc = static_cast<SDL_Scancode>(key);
        const uint16_t bit = sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL ? SDL_KMOD_CTRL
                             : sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT ? SDL_KMOD_SHIFT
                             : sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT ? SDL_KMOD_ALT : 0;
        if (down) m_injectedMods |= bit;
        else m_injectedMods = uint16_t(m_injectedMods & ~bit);
    }
    SDL_Event e;
    SDL_zero(e);
    e.key.mod = static_cast<SDL_Keymod>(m_injectedMods);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.timestamp = SDL_GetTicksNS();
    e.key.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    e.key.scancode = static_cast<SDL_Scancode>(key); // khy::Key has SDL's numbers
    e.key.key = SDL_GetKeyFromScancode(e.key.scancode, SDL_KMOD_NONE, false);
    e.key.down = down;
    // Held for keyHeld too: a game that reads the keyboard's state (walking, holding a button) sees an injected key as a real
    // one (live link "key", play tests).
    std::erase(m_injectedHeld, static_cast<int>(key));
    if (down) m_injectedHeld.push_back(static_cast<int>(key));
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected key lost: {}", SDL_GetError());
}

void Window::injectFileDrop(const std::string& path) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_DROP_FILE;
    e.drop.timestamp = SDL_GetTicksNS();
    e.drop.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    e.drop.x = m_mouseState.x; // let go where the pointer is, as a real drop (an injected pointer too: SDL never sees it)
    e.drop.y = m_mouseState.y;
    m_injectedText.push_back(path); // SDL queues the pointer: kept here as the injected text is
    if (m_injectedText.size() > 32) m_injectedText.pop_front();
    e.drop.data = m_injectedText.back().c_str();
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected file drop lost: {}", SDL_GetError());
}

void Window::injectText(const std::string& text) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.timestamp = SDL_GetTicksNS();
    e.text.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    // SDL queues the pointer, so the text stays here until a few more were injected (a frame's worth is plenty).
    m_injectedText.push_back(text);
    if (m_injectedText.size() > 32) m_injectedText.pop_front();
    e.text.text = m_injectedText.back().c_str();
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected text lost: {}", SDL_GetError());
}

void Window::injectTouch(EventType type, uint64_t finger, float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.type = type == EventType::TouchDown ? SDL_EVENT_FINGER_DOWN : type == EventType::TouchUp ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION;
    e.tfinger.timestamp = SDL_GetTicksNS();
    e.tfinger.touchID = 1;
    e.tfinger.fingerID = finger;
    e.tfinger.x = x;
    e.tfinger.y = y;
    e.tfinger.pressure = type == EventType::TouchUp ? 0.0f : 1.0f;
    e.tfinger.windowID = m_window ? SDL_GetWindowID(m_window) : 0;
    if (!SDL_PushEvent(&e)) log::get("Window")->warn("injected touch lost: {}", SDL_GetError());
}

bool Window::mouseOver() const { return m_window && SDL_GetMouseFocus() == m_window; }

void Window::setCursorShape(CursorShape shape) {
    if (g_cursorSet && shape == g_cursorShown) return;
    g_cursorSet = true;
    g_cursorShown = shape;
    if (shape == CursorShape::Hidden) {
        SDL_HideCursor();
        return;
    }
    static constexpr SDL_SystemCursor kSystem[] = { SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_MOVE, SDL_SYSTEM_CURSOR_NS_RESIZE,
                                                    SDL_SYSTEM_CURSOR_EW_RESIZE, SDL_SYSTEM_CURSOR_NESW_RESIZE, SDL_SYSTEM_CURSOR_NWSE_RESIZE,
                                                    SDL_SYSTEM_CURSOR_POINTER, SDL_SYSTEM_CURSOR_WAIT, SDL_SYSTEM_CURSOR_PROGRESS,
                                                    SDL_SYSTEM_CURSOR_NOT_ALLOWED };
    static_assert(std::size(kSystem) == size_t(CursorShape::Hidden));
    SDL_Cursor*& c = g_cursors[size_t(shape)];
    if (!c) c = SDL_CreateSystemCursor(kSystem[size_t(shape)]);
    if (c) SDL_SetCursor(c);
    if (!mouseCaptured()) SDL_ShowCursor(); // mouse look keeps it hidden
}

void Window::holdMouse(bool hold) {
    if (m_window) SDL_CaptureMouse(hold);
}

float Window::textScale() const {
    if (!m_window) return 1.0f;
    const float density = SDL_GetWindowPixelDensity(m_window);
    return density > 0.0f ? SDL_GetWindowDisplayScale(m_window) / density : 1.0f;
}

bool Window::hasFocus() const { return m_window && (SDL_GetWindowFlags(m_window) & SDL_WINDOW_INPUT_FOCUS) != 0; }

void* Window::nativeWindow() const {
    if (!m_window) return nullptr;
#if defined(_WIN32)
    return SDL_GetPointerProperty(SDL_GetWindowProperties(m_window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__APPLE__)
    return SDL_GetPointerProperty(SDL_GetWindowProperties(m_window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#else
    return nullptr;
#endif
}

Window::Frame Window::frame() const {
    Frame f;
    if (!m_window) return f;
    SDL_GetWindowPosition(m_window, &f.x, &f.y);
    SDL_GetWindowSizeInPixels(m_window, &f.width, &f.height);
    SDL_GetWindowBordersSize(m_window, &f.top, &f.left, &f.bottom, &f.right);
    return f;
}

bool Window::minimized() const { return m_window && (SDL_GetWindowFlags(m_window) & SDL_WINDOW_MINIMIZED) != 0; }

void Window::minimize() {
    if (m_window) SDL_MinimizeWindow(m_window);
}

void Window::toggleMaximize() {
    if (!m_window) return;
    // A size pinned for the run (KHY_WINDOW, --size) made a window that cannot grow: the desktop maximized its frame while
    // the picture stayed at the pinned size (Kees 2026-11-29, an ultrawide). Pressing Maximize asks for the whole screen,
    // so the pin lets go for the rest of the run.
    if (m_pin.pinned()) {
        log::get("Window")->info("Maximize: the window was pinned at {} x {} (KHY_WINDOW); it can be resized from now on", m_pin.width, m_pin.height);
        m_pin = WindowPin{};
        SDL_SetWindowResizable(m_window, true);
    }
    if (SDL_GetWindowFlags(m_window) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(m_window);
    else SDL_MaximizeWindow(m_window);
}

bool Window::textInputActive() const { return m_window && SDL_TextInputActive(m_window); }

void* Window::glProcAddress(const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }

void Window::setTextInput(bool on) {
    if (!m_window) return;
    if (on) SDL_StartTextInput(m_window);
    else SDL_StopTextInput(m_window);
}

void Window::setTitle(const std::string& title) {
    m_title = title;
    if (m_window) SDL_SetWindowTitle(m_window, m_title.c_str());
}

} // namespace khy
