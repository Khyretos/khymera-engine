#pragma once

#include "khy/ButtonPrompts.h"
#include "khy/Platform.h"
#include "khy/InputEvent.h"
#include "khy/Haptics.h"
#include "khy/InputDevices.h"
#include "khy/InputSanity.h"
#include "khy/InputKeys.h"
#include "khy/InputMap.h"
#include "khy/Module.h"
#include "khy/TouchControls.h"
#include "khy/TouchGestures.h"
#include "khy/VirtualPad.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>


namespace khy {

class Application;

// Owns the input devices and one InputMap per local player (split screen:
// each player's map listens to the devices assigned to them). Polls and
// evaluates in frameStart, so bindings work while the game is paused.
//
// Games define their actions and default bindings in init(), then call
// commitDefaults(): that stores them as the defaults ("Reset") and loads
// the user's saved bindings from the input file over them.
//
// Built-in "ui" context actions (ui.up/down/left/right/accept/back/
// prev/next) drive RmlUi navigation from a controller (UiModule reads
// them); remap them like any other action. See docs/INPUT.md.
class InputModule : public Module {
public:
    // Reads and saves the players' bindings in `path` (the game folder's input.json); `players` 1..8.
    explicit InputModule(std::string path = "input.json", int players = 1);
    ~InputModule() override;
    // The module's name in logs and the editor: "Input".
    const char* name() const override { return "Input"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; the GL tier keeps it
    // Opens the devices, claims touch events before every module and picks the start-up prompt style.
    void init(Application& app) override;
    // Each frame: virtual devices and scripts, replays, haptics, touch controls and gestures, then every player's actions.
    void frameStart(const UpdateContext& ctx) override;
    // Ends the devices' frame (InputDevices::endFrame).
    void frameEnd() override;
    // Passes events to the devices and the action maps; a click in the view or a controller takes back a freed mouse.
    void onInput(const InputEvent& event) override;
    // Removes the touch claim, unplugs the virtual devices and closes the devices.
    void shutdown() override;

    // The devices.
    InputDevices& devices() { return m_devices; }
    // The gamepads plugged in now, in the order they were found (0 is the first). For code that needs a raw stick or the pad
    // itself (a pad as a pointer); actions and bindings (map()) are the usual way.
    int padCount() const;
    float padAxisValue(PadAxis axis, int pad = 0) const; // -1..1 (triggers 0..1); 0 if there is no such pad
    // The pad's name as the system gives it ("Xbox Wireless Controller"); "" if there is no such pad.
    std::string padName(int pad = 0) const;
    // Player `player`'s actions and bindings (0 is player 1).
    InputMap& map(int player = 0) { return *m_maps[static_cast<size_t>(player)]; }
    // Haptics (ENG-F48, khy/Haptics.h): what player `p`'s controllers feel.
    // Mixed and sent every frame to the pads the player uses (the assigned
    // ones; with one player and none assigned, every connected pad).
    HapticMixer& haptics(int player = 0);
    // The last mix sent to player `p` (tests, debug panels).
    HapticMix hapticOutput(int player = 0) const;
    // How many players have their own bindings.
    int players() const { return static_cast<int>(m_maps.size()); }
    // 1..8 players; a new one starts with player 1's actions and bindings.
    void setPlayers(int count);
    // The player's feel from Settings > Controls (InputMap::PlayerFeel) on every player's map, and on
    // players added later.
    void setPlayerFeel(const InputMap::PlayerFeel& feel);
    // Split screen: which devices player `p` listens to (empty = all).
    void assignDevices(int player, std::vector<uint32_t> devices);

    // Button prompts (khy/ButtonPrompts.h): which glyphs player `p` should
    // see, following the device they touched last (a key or the mouse:
    // keyboard; a pad button or a stick pushed past half: that pad's make;
    // a finger on the screen: touch). Starts as touch on phones, as the
    // Deck on a Steam Deck, else keyboard. promptSerial() changes whenever
    // any player's style does. KHY_PROMPT_STYLE=xbox|playstation|switch|
    // steamdeck|steamcontroller|keyboard|touch forces one (developer
    // builds; games can offer the same as a setting with forcePromptStyle).
    PromptStyle promptStyle(int player = 0) const;

    // The mouse back on screen in any game (task 208, docs/INPUT.md "Free
    // the mouse"): the "cursor.free" action (F6, rebindable) lets go of a
    // game's grabbed mouse so menus, panels and the editor are reachable;
    // the mouse then neither turns the camera nor shoots. F6 again, a click
    // in the game view (not on a menu), a controller's button or the game
    // grabbing the mouse itself takes it back. The click that takes it back
    // is not a shot.
    bool cursorFree() const { return m_cursorFree; }
    // The on-screen keyboard has the pads (a controller types a name): pad buttons and sticks reach no action until it lets go.
    void setPadsTyping(bool on) { m_padsTyping = on; }
    // True while a pad types on the on-screen keyboard.
    bool padsTyping() const { return m_padsTyping; }
    // Frees the mouse (true) or gives it back to the game (false), as F6 does.
    void setCursorFree(bool free);
    static constexpr const char* kCursorFree = "cursor.free";
    // A number that changes when the button prompts change.
    uint32_t promptSerial() const { return m_promptSerial; }
    // Forces a prompt style, or lets it follow the device with none.
    void forcePromptStyle(std::optional<PromptStyle> style);
    // The button prompts, to change.
    ButtonPrompts& prompts() { return m_prompts; }
    // The button prompts.
    const ButtonPrompts& prompts() const { return m_prompts; }
    // The style of one device (for "press A to join" under a pad that
    // was just plugged in, before it belongs to anyone).
    static PromptStyle promptStyleFor(const InputDevices::Device& d);
    // Markup for an action as player `p` sees it right now (see
    // ButtonPrompts::rml / format).
    std::string promptRml(const std::string& action, const std::string& label = {}, int player = 0) const;
    // Plain text with the actions' keys or buttons filled in (ButtonPrompts::format).
    std::string promptText(const std::string& text, int player = 0) const;

    // On-screen buttons (touch-style prompts, ButtonPrompts::touchButton):
    // the finder says which button, if any, is under a point of the window
    // (0..1 each way). UiModule sets it. A finger (or the left mouse
    // button) pressed on one holds its action down until it lifts, and the
    // press doesn't also reach the game as a click.
    using ScreenButtonFinder = std::function<bool(float nx, float ny, int& player, std::string& action)>;
    // Sets what finds an on-screen button.
    void setScreenButtonFinder(ScreenButtonFinder finder) { m_screenButtonAt = std::move(finder); }

    // On-screen touch controls (khy/TouchControls.h, docs/TOUCH.md): a
    // stick, a look drag, buttons and a pause button for player 1, on by
    // default in every game. They take fingers while the "game" context
    // is on and nothing hides them, and show once a finger touched the
    // screen (from the start on phones). The layout is guessed from the
    // game's actions; setTouchLayout() steers the guess, or set your own
    // with touch().setDefaults(). Players' edits are saved in the input
    // file.
    TouchControls& touch() { return m_touch; }
    // The touch controls, to read.
    const TouchControls& touch() const { return m_touch; }
    // Steers the guessed layout of the touch controls (khy/TouchControls.h TouchLayoutOptions).
    void setTouchLayout(const TouchLayoutOptions& options);
    // G267: a game with a bar along the bottom gives where its top edge is (screen pixels, 0 = none shown); the bottom touch controls
    // stand above it with TouchLayoutOptions::keepClearMarginDp to spare, whatever the screen and the bar's height. Logged as
    // "touch keep-clear: bar top .. px, controls bottom .. px, margin .. px: PASS|FAIL" when it changes.
    void setTouchKeepClear(std::function<float()> barTopPx) { m_touchBarTop = std::move(barTopPx); }
    // Something that has the screen (a lobby, a menu) hides the controls
    // while `hides` says so.
    void addTouchHider(std::function<bool()> hides) { m_touchHiders.push_back(std::move(hides)); }
    // Taking fingers now (also while editing).
    bool touchEnabled() const;
    // Drawn now: enabled, and the player plays with fingers (or editing).
    bool touchShown() const;
    // Fingers on the screen now (every finger, whoever takes it): the first number of the readout that shows a phone's own
    // multitouch limit (218-6a).
    int touchDownCount() const { return static_cast<int>(m_touchIds.size()); }
    // The most fingers seen at once since the start: the second number of that readout.
    int touchMostSeen() const { return m_touchMost; }
    // Whether the readout is shown over the game (KHY_TOUCH_COUNT=1 or KHY_TOUCH_TRACE=1 is set).
    static bool touchCountShown();
    // Whether to log this press and who took it (the finger, SDL's mouse copy, the UI element under it): always with
    // KHY_TOUCH_TRACE=1, and on Android for the first 80 presses of a run, so a phone's logcat (tag khy) shows why a
    // tap went nowhere. Each true answer counts one press.
    static bool traceTouch();
    // The first finger (the one SDL also turns into the mouse) is on the
    // controls: code reading the mouse state directly should ignore it.
    bool touchHasMouse() const { return m_touchMouse; }
    // Taps, holds and swipes (ENG-F47, khy/TouchGestures.h): what fingers did
    // this frame on the game (not on the UI or the touch controls), and
    // actions bound to them: bindGesture("swipe_up", "jump") presses jump
    // for one frame per swipe (and the touch prompts show the swipe).
    const std::vector<TouchGesture>& gestures() const { return m_gestureEvents; }
    // Binds a gesture by name ("tap", "swipe_up", ...; khy/TouchGestures.h) to an action; false for an unknown name or an empty action.
    [[nodiscard]] bool bindGesture(const std::string& gesture, const std::string& action);
    // Takes every gesture off the action.
    void unbindGestures(const std::string& action);
    // What turns fingers into gestures, to tune (khy/TouchGestures.h).
    GestureRecognizer& gestureRecognizer() { return m_gestures; }
    // Editing the layout: drag to move; the overlay's bar does the rest.
    // Leaving saves the input file.
    void editTouch(bool editing);
    // Whether a point (0..1 of the window) is on a player screen's own
    // control (a menu button, a tappable prompt): the touch controls leave
    // it alone there. UiModule sets it.
    using UiHitTest = std::function<bool(float nx, float ny)>;
    // Sets what tells whether the pointer is over the interface.
    void setUiHitTest(UiHitTest test) { m_uiHit = std::move(test); }
    // The touch controls (stick, buttons, look) take no finger that lands below this height (0..1 of the window, -1: none): an
    // on-screen keyboard there gets its fingers, not the stick (VirtualInputModule).
    void setTouchControlsAbove(float y) { m_touchBelow = y; } // touches below y (0..1 of the window) go to the on-screen keyboard

    // The bindings now are the defaults (Reset goes back to them), then the
    // player's file is loaded over them. Safe to call again after more
    // actions are defined: actions committed before keep their defaults.
    void commitDefaults();
    // Writes every player's bindings, the devices and the touch layout to path(); false when the file can't be written.
    bool save() const;
    // Reads path() over the defaults; false when there is no file or it can't be read (the defaults stay).
    [[nodiscard]] bool load();
    // The input file.
    const std::string& path() const { return m_path; }

    // Convenience for defaults: bind(action, source, trigger).
    static Binding bind(const std::string& action, InputSource s, Trigger t = Trigger::Press);
    static InputSource key(int scancode) { return { SourceKind::Key, 0, scancode, 0 }; } // a khy::Key number (SDL's scancodes)
    // A mouse button by number (a khy::MouseButton number).
    static InputSource mouse(int button) { return { SourceKind::MouseButton, 0, button, 0 }; }
    // The engine's own names (khy/InputKeys.h): what games use, so a game never includes SDL (task 158-20).
    static InputSource key(Key k) { return { SourceKind::Key, 0, static_cast<int32_t>(k), 0 }; }
    // A mouse button.
    static InputSource mouse(MouseButton b) { return { SourceKind::MouseButton, 0, static_cast<int32_t>(b), 0 }; }
    // A controller button.
    static InputSource pad(PadButton b) { return { SourceKind::GamepadButton, 0, static_cast<int32_t>(b), 0 }; }
    // A stick or trigger axis; half +1 or -1 uses one direction only.
    static InputSource padAxis(PadAxis a, int8_t half = 0) { return { SourceKind::GamepadAxis, 0, static_cast<int32_t>(a), half }; }
    static InputSource pad(int button) { return { SourceKind::GamepadButton, 0, button, 0 }; } // a khy::PadButton number
    static InputSource padAxis(int axis, int8_t half = 0) { return { SourceKind::GamepadAxis, 0, axis, half }; } // a khy::PadAxis number

    // The usual third/first-person character actions and their default
    // bindings (keyboard+mouse and gamepad): move, look (mouse), look.rate
    // (stick/gyro, 1 = full speed), jump, sprint, walk, crouch, fire, aim,
    // interact, camera.toggle, camera.zoom. Games add their own on top.
    static void defineCharacterActions(InputMap& m);
    // Left-handed layout: every keyboard binding moves to its mirror image
    // across the keyboard (W->O, A->;, D->K, Q->P, LShift->RShift, 1->0),
    // with left/right axis directions swapped back so "left" stays left.
    // Mouse and controller bindings are untouched.
    static void mirrorKeyboard(InputMap& m);
    // The key across the keyboard from this one (W gives O); any other key gives itself.
    static int mirrorScancode(int scancode);

    // How long a scripted button tap holds the button (s). Short on purpose: interact on pad Y is a Tap (under 0.35 s), and a
    // slow frame (a scene loading) lengthens the hold by one frame.
    static constexpr double kScriptTapSeconds = 0.1;

    // Virtual devices (SDL virtual joysticks) for testing without
    // hardware: KHY_VIRTUAL_INPUT=hosas,pad attaches two identical flight
    // sticks and a gamepad with gyro (pad,pad,pad: three gamepads, for
    // local multiplayer); KHY_VIRTUAL_INPUT_ANIMATE=1 moves them;
    // KHY_VIRTUAL_INPUT_LATE=<s>:<spec> plugs <spec> in <s> seconds in
    // (hot-plugging: "controller connected" prompts);
    // KHY_VIRTUAL_PAD_SCRIPT="3:back,3.6:dpad_down,4:leftx=1,5:leftx=0"
    // plays presses on the first virtual pad, or pad<N>.<control> on the N-th (<seconds>:<button> taps it
    // for 0.1 s, <seconds>:<button>*<hold> holds it that long;
    // <seconds>:<axis>=<value> sets leftx, lefty, rightx,
    // righty, lt or rt until
    // the next change): driving a game's menus and controls headless.
    // KHY_VIRTUAL_TOUCH_SCRIPT="3:down 1 0.15 0.8,3.5:move 1 0.15 0.6,
    // 5:up 1,6:tap 0.95 0.08" plays fingers (0..1 of the window) as SDL
    // finger events: the touch controls headless (docs/TOUCH.md).
    // Used by CI and screenshots. Developer builds only: shipping
    // builds ignore these variables (khy/DevTools.h).
    void attachVirtualDevices(const std::string& spec);

    // Every local key, mouse button, pad button and pad stick, judged for
    // input no human makes: rapid-fire mods, macros, scripted sticks
    // (khy/InputSanity.h, docs/ANTI_CHEAT.md). Findings are logged at info
    // level (evidence, not an engine fault); games read them here (or set
    // sanity().onFinding) to send them to their server or show them to
    // moderators. Never acts alone.
    InputSanity& sanity() { return m_sanity; }
    // The control ids it reports: kind in the top 4 bits (1 key, 2 mouse
    // button, 3 pad button, 4 pad axis), then the pad (low 12 bits of its
    // id) and the SDL scancode / button / axis in the low 8 or 16 bits.
    static uint32_t sanityControl(const InputEvent& event);

private:
    // Defines the menu actions (ui.up, ui.accept, ...) on a map, controller-only by default.
    void defineUiActions(InputMap& m);
    // KHY_VIRTUAL_DEVICES animation: moves the virtual pads' sticks and triggers in circles.
    void animateVirtualDevices(float t);
    // Plays KHY_VIRTUAL_PAD_SCRIPT's steps that are due on the first virtual pad, and lets go of scripted taps.
    void playPadScript(double now);
    // One scripted pad step: when, which button or axis, the value and how long a tap holds.
    // (pad: which virtual gamepad, from 0; "pad3.a" is 2)
    struct PadStep { double at = 0.0; int button = -1, axis = -1; float value = 0.0f, hold = float(kScriptTapSeconds); int pad = 0; };
    bool m_padScriptWarned = false;
    std::vector<PadStep> m_padScript; // KHY_VIRTUAL_PAD_SCRIPT, in time order
    // A scripted tap: the button of that pad to let go at time at.
    struct PadRelease { double at = 0.0; int button = 0, pad = 0; };
    std::vector<PadRelease> m_padReleases; // scripted taps still to let go
    // KHY_VIRTUAL_TOUCH_SCRIPT: fingers pushed as SDL events.
    struct TouchStep { double at = 0.0; khy::EventType type = khy::EventType::None; uint64_t finger = 0; glm::vec2 pos{ 0.0f }; };
    std::vector<TouchStep> m_touchScript;
    std::unordered_map<uint64_t, glm::vec2> m_scriptFingers;
    // Pushes KHY_VIRTUAL_TOUCH_SCRIPT's finger events that are due.
    void playTouchScript(double now);
    // One attached virtual device (a pad or another kind) and its index.
    struct Virtual { std::unique_ptr<VirtualPad> device; bool pad = false; int index = 0; };
    std::vector<Virtual> m_virtual;
    bool m_animateVirtual = false;
    double m_lateAt = 0.0;
    std::string m_lateSpec;

    // A real input from a device: sets the prompt style of the players it belongs to.
    void notePromptDevice(uint32_t deviceRef, bool keyboardOrMouse, PromptStyle style);
    // Sets a player's prompt style and bumps the prompt serial when it changed.
    void setPromptStyle(int player, PromptStyle style);
    ButtonPrompts m_prompts;
    std::vector<PromptStyle> m_promptStyles;
    std::optional<PromptStyle> m_forcedStyle;
    uint32_t m_promptSerial = 0;
    bool m_promptTouched = false; // a real input has set the style (else the start-up guess may change)

    // Returns true when the event pressed or released an on-screen button
    // (and so is not the game's).
    bool screenButtonEvent(const InputEvent& event);
    // An on-screen button held now: whose it is and its action.
    struct HeldScreenButton { int player = 0; std::string action; };
    ScreenButtonFinder m_screenButtonAt;
    std::unordered_map<uint64_t, HeldScreenButton> m_fingerButtons;
    std::optional<HeldScreenButton> m_mouseButton; // the left button held on one
    bool m_touchMouseOnButton = false;             // a finger's emulated click, swallowed

    // Touch controls: claims fingers before every module (Application::addEventClaim).
    bool claimTouch(const InputEvent& event);
    // Whether the touch controls take this event (a finger or the touch mouse on a control).
    bool claimTouchControls(const InputEvent& event);
    // Feeds a finger event to the gesture recognizer.
    void feedGesture(const InputEvent& event);
    GestureRecognizer m_gestures;
    std::vector<TouchGesture> m_gestureEvents;               // this frame's
    std::vector<std::pair<TouchGesture::Kind, std::string>> m_gestureBindings;
    std::vector<std::string> m_gesturePressed;               // released next frame
    // Each frame: lets go of last frame's gesture presses, presses this frame's, and updates the touch controls.
    void updateTouch(double now);
    Application* m_app = nullptr;
    int m_claimId = 0;
    TouchControls m_touch;
    TouchLayoutOptions m_touchOptions;
    std::function<float()> m_touchBarTop;
    float m_clearLogged = -1.0f;
    std::vector<std::function<bool()>> m_touchHiders;
    UiHitTest m_uiHit;
    float m_touchBelow = -1.0f; // see setTouchControlsAbove
    bool m_cursorFree = false;      // setCursorFree
    bool m_cursorWasGrabbed = false; // the game had the mouse when it was freed: given back after
    bool m_padsTyping = false;      // setPadsTyping
    bool m_mouseMasked = false;     // mouse buttons and motion reach no action (free, or the click that ended it is still down)
    std::string m_touchSaved;        // the player's layout as loaded, JSON (re-read when actions arrive late)
    size_t m_touchActions = 0;       // player 1's action count the defaults were guessed from
    bool m_touchMouse = false;       // the touch-emulated mouse pressed on the controls
    bool m_touchWasEnabled = false;
    double m_touchApplied = -1.0;

    // Sends each player's haptics mix to their pad: changes at once, a steady rumble refreshed before it runs out, a stop once.
    void sendHaptics(float dt);
    // One player's haptics: the mixer and what was last sent (and when).
    struct PlayerHaptics {
        HapticMixer mixer;
        HapticMix sent;
        uint64_t sentAtMs = 0; // platform::ticksMs
    };
    std::vector<PlayerHaptics> m_haptics;
    std::vector<uint32_t> m_rumbleReported;
    std::vector<uint64_t> m_touchIds; // every finger down now (218-6a)
    int m_touchMost = 0; // the most fingers at once so far
    std::vector<uint64_t> m_lookFingers; // fingers on free screen (the look drag's): gestures as well // pads whose first rumble (sent or refused) is in the log

    std::string m_path;
    bool m_userLoaded = false; // the player's file was loaded: the bindings are partly theirs
    InputDevices m_devices;
    std::vector<std::unique_ptr<InputMap>> m_maps;
    double m_now = 0.0;
    InputSanity m_sanity;
};

} // namespace khy
