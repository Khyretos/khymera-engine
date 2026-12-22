#pragma once

#include "khy/InputEvent.h"


#include <deque>
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include <utility>

union SDL_Event;   // the engine's own side only: a game never sees these
struct SDL_Window;

namespace khy {

enum class GpuBackend : uint8_t; // khy/GlFrame.h

// KHY_WINDOW=WIDTHxHEIGHT pins the window's size for a run: benchmarks,
// videos and screenshots, or a phone's shape on a PC (KHY_WINDOW=720x1600).
// A pinned size wins over everything that would change it later: the
// size, full screen and monitor mode saved in settings.json (what a player
// picked last time stays saved, it's only not used for this run) and a
// game's own setFullscreen. 0 x 0 = not pinned.
struct WindowPin {
    int width = 0, height = 0;
    // True when KHY_WINDOW pins the size.
    bool pinned() const { return width > 0 && height > 0; }
};
// "1280x720" -> 1280 x 720. Unset, unreadable or under 64 a side: not pinned.
WindowPin windowPinFrom(const char* text);
// `--size 1280x720` (or `--size=1280x720`) on the command line pins the size
// exactly like KHY_WINDOW; the flag wins when both are given. Anything
// that is not a size after --size: not pinned.
WindowPin windowPinFromArguments(const std::vector<std::string>& args);
// The arguments this program was started with, without the program name
// (Linux: /proc/self/cmdline, Windows: the command line). Empty when the
// platform does not say.
std::vector<std::string> processArguments();
// The size a window opens at when nothing pins it and the settings have no
// size yet: the game's own size (its aspect ratio) scaled to 80% of what the
// screen offers, never above 2x or below 0.5x the game's size, even numbers,
// so a 4K screen gets a window that is not tiny and a small screen one that
// fits. Unknown screen (0 x 0): the game's own size.
WindowPin defaultWindowSize(int gameWidth, int gameHeight, int screenWidth, int screenHeight);
// The size the editor opens at (KHY_EDITOR=1) when nothing pins it, whatever the game's own size (Kees 2026-11-27,
// G124): 1920 x 1080, less on a screen that offers less. Unknown screen (0 x 0): 1920 x 1080.
WindowPin editorWindowSize(int screenWidth, int screenHeight);
// The mode the window takes when a game asks for this one: the ask itself,
// or windowed at the pinned size while a size is pinned.
struct WindowMode {
    bool fullscreen = false, exclusive = false;
    int width = 0, height = 0;
    bool operator==(const WindowMode&) const = default;
};
// The mode to open with: the pinned size when there is one, else the one asked for.
WindowMode windowModeFor(const WindowPin& pin, const WindowMode& asked);
// The saved mode in words, for the log line that says KHY_WINDOW passed over
// it: "full screen at the desktop size" (full screen saves no size),
// "exclusive full screen 2560 x 1440", "window 1600 x 900".
std::string windowModeText(const WindowMode& mode);

// The engine's programs' identifier for the desktop (SDL app metadata, the
// Wayland app_id, the X11 window class): the desktop entry
// com.kreativekompas.khy.desktop gives them the Kreative Kompas icon.
inline constexpr const char* kAppIdentifier = "com.kreativekompas.khy";

// The mouse pointer's look over the window (Window::setCursorShape): the tool UI's resize arrows, the text bar over a field.
enum class CursorShape : uint8_t { Arrow, Text, Move, ResizeUpDown, ResizeLeftRight, ResizeUpRight, ResizeUpLeft, Hand, Wait, Busy, NotAllowed, Hidden };

// The game window: events, mouse state, size, displays and the surface to draw on.
class Window {
public:
    // Called with every SDL event pollEvents() takes (the engine's own side).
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

    // Opens the window for the first GPU API in the start order that gets one (see backend()).
    Window(const std::string& title, uint32_t width, uint32_t height);
    ~Window(); // frees the cursors, closes the extra and main windows, quits SDL

    Window(const Window&) = delete;            // one window object per window
    Window& operator=(const Window&) = delete;

    // The Vulkan library this window loaded itself (khy/VulkanLibrary.h:
    // MoltenVK from a Mac bundle, or KHY_VULKAN_LIBRARY), empty when the
    // system's loader is used; VulkanDevice then starts volk from its
    // vkGetInstanceProcAddr instead of volk's own search.
    const std::string& vulkanLibrary() const { return m_vulkanLibrary; }
    // Candidates that failed, for the log (the window opens before it).
    const std::vector<std::string>& vulkanLibraryNotes() const { return m_vulkanLibraryNotes; }

    // The GPU API this window was made for (docs/plans/rhi.md R4): the first
    // in the start order (khy/GlFrame.h gpuStartChoice: KHY_RENDERER, else
    // settings.json's graphics.renderer) whose window opens.
    GpuBackend backend() const { return m_backend; }
    // Where the choice came from ("KHY_RENDERER", "settings", "default") and whether it was forced.
    const std::string& backendSource() const { return m_backendSource; }
    bool backendForced() const { return m_backendForced; } // KHY_RENDERER or settings asked for it outright
    // The device for backend() would not start: makes the window again for
    // the next API in the start order. False when there is none left.
    [[nodiscard]] bool openNextBackend();
    // Automatic (no choice made): Application may weigh a CPU-only Vulkan against GL on the GPU.
    bool backendAuto() const { return m_backendAuto; }
    // Makes the window again for `backend` (back to Vulkan after that GL weighing).
    bool reopen(GpuBackend backend) { return open(backend); }
    // APIs that were passed over, and why, for the log (the window opens before it).
    const std::vector<std::string>& backendNotes() const { return m_backendNotes; }
    void noteBackend(std::string note) { m_backendNotes.push_back(std::move(note)); } // adds one to that list
    // A box with one OK button over the window, for what the player must know before anything can be drawn in it.
    void showError(const std::string& title, const std::string& text);

    // Pumps SDL events. Returns false once the user has requested to quit.
    // If set, onEvent is invoked with every raw SDL_Event before this class
    // interprets it — lets callers (e.g. a debug UI) see events without
    // Window needing to know they exist.
    bool pollEvents(const EventCallback& onEvent = nullptr);

    // Where the last pollEvents() spent its time (the benchmark's "events"
    // stage, split; docs/PROFILING.md "Events stage"). pads: SDL reading
    // every joystick and gamepad and looking for new ones; system: the
    // window system, D-Bus and udev (SDL_PumpEvents); handling: onEvent and
    // this class for every event, with the slowest single event.
    struct PumpTimes {
        double padsMs = 0.0, systemMs = 0.0, handlingMs = 0.0;
        double slowestEventMs = 0.0;
        uint32_t slowestEventType = 0; // an SDL_EventType
        int events = 0;
        // Waiting for SDL's joystick lock before the pump: the pad thread holds it while it reads
        // the pads, and the pump takes it for hotplug. A part of its own, so a slow "system" is
        // known not to be that wait (PF6d). 0 without the pad thread.
        double padLockMs = 0.0;
    };
    // How long the last event pump took.
    const PumpTimes& pumpTimes() const { return m_pumpTimes; }

    // The size of the drawing area, in pixels.
    void getFramebufferSize(int& width, int& height) const;
    // The size that can really be drawn into now, in pixels: 0 x 0 on Windows while the window is minimised and until its
    // restore is done, when getFramebufferSize() still gives the old size.
    void surfaceSize(int& width, int& height) const;
    // True when the window changed size since the flag was cleared.
    bool wasResized() const { return m_resized; }
    // Clears the resized flag.
    void clearResizedFlag() { m_resized = false; }

    // Valid for the frame between this pollEvents() call and the next.
    const MouseState& mouseState() const { return m_mouseState; }

    // The SDL window (engine internal).
    SDL_Window* handle() const { return m_window; }
    // Framebuffer pixels per SDL window coordinate. SDL3 reports mouse
    // positions in window coordinates, which differ from pixels on a
    // scaled desktop (Wayland/KDE/GNOME fractional scaling, macOS
    // Retina). Multiply event coordinates by this to get the pixel
    // position the renderer (and RmlUi) actually lays out in.
    float pixelsPerPoint() const;
    // Borderless fullscreen on the current display (SDL3's "desktop"
    // mode). The resulting resize recreates the swapchain as usual.
    // Ignored while KHY_WINDOW pins the size (pin()).
    void setFullscreen(bool fullscreen);
    // The size KHY_WINDOW pinned for this run (not pinned() when unset).
    const WindowPin& pin() const { return m_pin; }
    // Esc closes the window by default — handy for tech demos, wrong for
    // any game with menus (Esc means "back"). Games turn this off.
    void setQuitOnEscape(bool quit) { m_quitOnEscape = quit; }
    // Ends the run loop after this frame, as closing the window would
    // (a demo's scripted tour finishing, a Quit button).
    void requestClose() { m_shouldClose = true; }
    // Learned from (idea only, no code copied): Godot's "Handling quit requests", https://docs.godotengine.org/en/stable/tutorials/inputs/handling_quit_requests.html
    // Asked when the user closes the window (the desktop's close button, Alt+F4, the compositor's close): true keeps
    // it open, as the editor does to ask about unsaved changes first (Godot and Unity ask the same). requestClose,
    // postQuit and a terminal's Ctrl+C are not asked.
    void setCloseGuard(std::function<bool()> guard) { m_closeGuard = std::move(guard); }
    // The title it was made with (the game's name), or the one setTitle gave it.
    const std::string& title() const { return m_title; }
    // A new title for the window (a Lua project run by the starter game's program shows its own name, not "Starter Game").
    void setTitle(const std::string& title);
    // The window's size in points, the same space the mouse is in (0, 0 when there is none).
    void size(int& width, int& height) const;
    // Mouse captured: the cursor hides and stays put, and MouseMove keeps giving dx, dy (mouse look). Every game: the window
    // lets the mouse go when it loses focus (alt-tab), and a capture asked for while away or since comes back only with a
    // click inside the window (mouseCaptured() is false until then).
    void setMouseCaptured(bool captured);
    bool mouseCaptured() const; // the capture is on now
    // Which modifier keys are held now (khy::Mod flags).
    uint16_t heldMods() const;
    // The GL tier: a GL function's address in the window's context (null when it has none).
    static void* glProcAddress(const char* name);
    // The player is typing into a text field (khy::EventType::TextInput arrives).
    bool textInputActive() const;
    void setTextInput(bool on); // starts or stops text input (a phone shows or hides its keyboard)
    // Where the text field being typed into sits (window points), so the system's input method puts its popup beside it.
    void setTextInputArea(int x, int y, int width, int height);
    // True while that key is held (the keyboard's own state, as of the last pollEvents()).
    bool keyHeld(Key key) const;
    // True while the window has no focus or is minimised (the frame cap for the background applies).
    bool background() const;
    // The part of the window the system keeps clear of notches and rounded corners, in window points; false when the
    // system does not say.
    bool safeArea(int& x, int& y, int& width, int& height) const;
    // Lets the window system answer now (a long job on the main thread); events stay queued for the next pollEvents().
    void pumpEvents() const;
    // Asks for the same close as the window's own close button, through the event queue.
    void postQuit() const;
    // The mouse: its position in window points, and whether any button is down.
    void mousePosition(float& x, float& y) const;
    bool anyMouseButtonDown() const; // the real mouse's buttons, asked now
    // The mouse pointer is over this window (not over another program's).
    bool mouseOver() const;
    // The pointer's look; set every frame or only on a change, either is cheap.
    void setCursorShape(CursorShape shape);
    // While held, the window keeps hearing the mouse when it leaves (a panel edge dragged past the window's border).
    void holdMouse(bool hold);
    // The desktop's text scale on top of the pixel density (1.5 on a 150 % desktop that does not scale pixels; a phone's
    // reading size): what tool panels multiply their font size by.
    float textScale() const;
    // The window is minimised (nothing to draw).
    bool minimized() const;
    // A title bar's buttons, for a window drawn without one (the editor on Hyprland).
    void minimize();
    void toggleMaximize(); // a pinned size (KHY_WINDOW) lets go for the rest of the run
    // A press in the top `height` window points moves the window (a title bar drawn by the program); 0: none. Set it
    // each frame the pointer is on an empty part of that bar, as the system asks when the button goes down.
    void setTitleBarDrag(int height) { m_titleDrag = height; }
    // The window has the keyboard.
    bool hasFocus() const;
    // The system's own handle for the window, for code that talks to the system beside the engine (the screen reader bridge):
    // the HWND on Windows, the NSWindow on macOS, null on other systems.
    void* nativeWindow() const;
    // Where the window is on the desktop: its inside's corner (desktop coordinates), its inside's size in pixels, and how thick
    // the system's frame is on each side (0 when the system does not say).
    struct Frame {
        int x = 0, y = 0, width = 0, height = 0;
        int top = 0, left = 0, bottom = 0, right = 0;
    };
    // The window's place, size and frame now.
    Frame frame() const;
    // The system's "open file" dialog, which answers on another thread: `done` gets the chosen paths (none when cancelled).
    struct FileFilter {
        std::string name;        // "Models"
        std::string extensions;  // "fbx;glb;obj"
    };
    // The system's open-file dialog; `done` gets the chosen paths (empty when cancelled), on the main thread.
    void openFileDialog(const std::vector<FileFilter>& filters, bool multiple, std::function<void(const std::vector<std::string>&)> done);
    // The system's pick-a-folder dialog, starting in `start`; `done` gets the folder ("" when cancelled).
    void openFolderDialog(const std::string& start, std::function<void(const std::string&)> done);
    // Make the engine hear something the player didn't do, for pad-as-mouse, replays and on-screen buttons. It arrives like the real
    // thing (onInput, the UI, the tools), one frame later. Points are window points.
    void warpMouse(float x, float y);
    void injectMouseButton(MouseButton button, bool down); // a press or release at the pointer
    // The pointer moves to (x, y) window points without touching the real one (UI tests: tools/editor/uitest).
    void injectMouseMove(float x, float y);
    void injectMouseWheel(float dx, float dy); // a wheel turn, in SDL's wheel steps
    void injectKey(Key key, bool down);        // a key press or release; held modifiers count in heldMods() and keyHeld()
    // A controller's button or stick (-1..1, triggers 0..1), as a pad sends them: pad play tests and the live link without a pad.
    void injectPadButton(PadButton button, bool down);
    // A pad stick or trigger moved to `value`, as injectPadButton does for a button.
    void injectPadAxis(PadAxis axis, float value);
    // Typed text, as the keyboard's text input sends it (a text field takes it when it has the focus).
    void injectText(const std::string& text);
    // A file dropped on the window from the file manager (the editor's import; the live link's ui_input {"drop": path}).
    void injectFileDrop(const std::string& path);
    // type: TouchDown, TouchUp or TouchMove; x, y 0..1 of the window.
    void injectTouch(EventType type, uint64_t finger, float x, float y);
    bool isFullscreen() const; // the window is full screen now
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
    // The screens that are connected.
    std::vector<DisplayInfo> displays() const;
    // Index in displays() of the monitor the window is on (most of it); -1 when unknown.
    int displayIndex() const;
    // Moves the window to that monitor, centred (full screen stays full
    // screen, on the new one). False for an index that isn't there.
    bool moveToDisplay(int index);
    // The same by name ("" or a name not plugged in: stays where it is).
    bool moveToDisplay(const std::string& name);
    // The sizes the window's monitor can run in exclusive full screen, unique, biggest first
    // (Settings > Display > Resolution).
    struct Resolution {
        int width = 0, height = 0;
        bool operator==(const Resolution&) const = default;
    };
    // The sizes the screen can show.
    std::vector<Resolution> resolutions() const;
    // Windowed, borderless full screen (exclusive false) or exclusive full screen at width x height
    // (the closest mode the monitor has; 0 x 0 = its desktop mode). Windowed at 0 x 0 keeps the size.
    // Does nothing when that is what was set last, so a menu can call it on every change.
    // While KHY_WINDOW pins the size the window stays windowed at that size (windowModeFor).
    void applyMode(bool fullscreen, bool exclusive, int width, int height);
    // Window/taskbar icon from PNG bytes. Every window starts with the
    // engine's own (the Khymera icon); games may replace it.
    // False where the platform has no per-window icon.
    bool setIconFromPng(const unsigned char* png, size_t size);

    // More OS windows beside this one, from the same program (G640: a local player's own window, on a screen of its
    // own). Application::openWindow opens them and gives each its swapchain; this class only keeps the windows. Ids
    // count from 1 (0 is this window) and are never reused in a run.
    // Opens one, `width` x `height` points, centred on display `display` (an index in displays(); -1: the screen
    // after this window's, else this window's own). Returns its id, or 0 when the system would not open it.
    int openExtra(const std::string& title, int width, int height, int display = -1);
    // Destroys it (Application::closeWindow calls this once the GPU no longer draws in it). An unknown id does nothing.
    void destroyExtra(int id);
    // Hides it at once, before destroyExtra (the GPU may still finish a frame in it).
    void hideExtra(int id);
    // The extra windows open now, oldest first.
    std::vector<int> extraIds() const;
    // The SDL window of one (engine internal), null for an unknown id; 0 gives this window's.
    SDL_Window* handleOf(int id) const;
    // A window's drawing area in pixels; 0 is this window (getFramebufferSize). 0 x 0 for an unknown id.
    void framebufferSizeOf(int id, int& width, int& height) const;
    // True when the window changed size since the flag was cleared; 0 is this window (wasResized).
    bool resizedOf(int id) const;
    // Clears that flag; 0 is this window (clearResizedFlag).
    void clearResizedOf(int id);
    // True while that window is minimised or hidden (nothing to draw in it); 0 is this window (minimized).
    bool minimizedOf(int id) const;
    // Which window an event happened in: an extra window's id, else 0 (this window, no window, or one this class
    // does not know).
    int windowOf(const SDL_Event& event) const;
    // The extra windows the player asked to close (their close button, Alt+F4) since the last call, oldest first.
    // Closing one never ends the run; Application turns each into an EventType::WindowClosed event and closes it.
    std::vector<int> takeCloseRequests();

private:
    void loadVulkanLibrary(); // the Vulkan loader, before a Vulkan window (KHY_VULKAN_LIBRARY overrides)
    [[nodiscard]] bool open(GpuBackend backend); // makes the SDL window for that API; false (and a backend note) when it fails

    int m_titleDrag = 0; // setTitleBarDrag
    SDL_Window* m_window = nullptr;
    // The mode applyMode() last set, so the same one asked again changes nothing.
    struct AppliedMode {
        bool set = false, fullscreen = false, exclusive = false;
        int width = 0, height = 0;
        bool operator==(const AppliedMode&) const = default;
    } m_appliedMode;
    WindowPin m_pin;
    bool m_pinNoted = false; // the log says once that a saved mode was passed over
    std::string m_title;
    uint32_t m_width = 0, m_height = 0;
    GpuBackend m_backend{};
    std::vector<GpuBackend> m_backendsLeft;
    std::string m_backendSource;
    bool m_backendForced = false;
    bool m_backendAuto = false;
    std::vector<std::string> m_backendNotes;
    uint16_t m_injectedMods = 0; // SDL_Keymod bits of the modifier keys injectKey holds down (SDL does not track pushed events)
    std::deque<std::string> m_injectedText; // the text of queued injectText events (SDL keeps the pointer, not a copy)
    std::vector<int> m_injectedHeld;        // keys injectKey holds down: keyHeld counts them (SDL's keyboard state never sees them)
    std::string m_vulkanLibrary;
    std::vector<std::string> m_vulkanLibraryNotes;
    bool m_shouldClose = false;
    bool m_quitOnEscape = true;
    // Alt-tab (Kees 2026-12-09: "when I alt tab from the game, it should release the mouse"): the window let go of the mouse
    // when it lost focus; a capture asked for meanwhile waits for a click back in the window (m_regrabOnClick).
    bool m_unfocused = false;
    bool m_regrabOnClick = false;
    std::function<bool()> m_closeGuard;
    bool m_resized = false;
    int m_seenWidth = 0, m_seenHeight = 0; // the size in pixels the last pump saw (a resize its event never said)
    MouseState m_mouseState;
    PumpTimes m_pumpTimes;
    // openExtra's windows (G640), oldest first.
    struct Extra {
        int id = 0;
        SDL_Window* window = nullptr;
        bool resized = false;
        int seenWidth = 0, seenHeight = 0; // the size in pixels the last pump saw
    };
    std::vector<Extra> m_extras;
    int m_nextExtraId = 1;
    std::vector<int> m_closeRequests; // takeCloseRequests
    // setIconFromPng for any of the windows (an extra one gets the engine's icon too).
    static bool setIconFromPngOn(SDL_Window* window, const unsigned char* png, size_t size);
    // The extra window with that id, or null.
    const Extra* findExtra(int id) const;
    // The same, to change it.
    Extra* findExtra(int id);
    // The event is the main window's (or no window's): what MouseState and the resize flag follow.
    bool fromMain(const SDL_Event& event) const { return windowOf(event) == 0; }
};

} // namespace khy
