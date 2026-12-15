#pragma once

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <utility>

namespace khy {

// Action-based input, modelled on Escape from Tarkov's binding screen:
// games ask for *actions* ("jump", "lean.left", "move"), never for keys,
// and every action can be bound to any number of *sources* (a key, a mouse
// button, the wheel, mouse motion, a gamepad button, half of a stick axis,
// a hat direction, a HOTAS button, a gyro axis, ...) with:
//   - a trigger: Press, Release, Hold, Tap, DoubleTap, Continuous, Toggle,
//     so one key can do different things when tapped, held or
//     double-tapped (Tarkov's "Q tap = lean, Q hold = hold lean");
//   - modifiers: other sources that must be held (Ctrl+E, LB+A, a HOSAS
//     shift button), and a binding with more modifiers wins over one with
//     fewer on the same source (Ctrl+E suppresses E);
//   - analog shaping: deadzone, response curve, invert, scale, and the
//     threshold at which an analog source counts as pressed.
// Anything maps to anything: an axis half can press a button action, keys
// can drive an axis (W = +1, S = -1), mouse motion and gyro are axes.
//
// Pure logic: it reads source values through InputState (InputDevices in
// the engine, a fake in tests), so every rule here is unit-tested.
// See docs/INPUT.md.

// Where an input comes from: a key, a mouse button, a wheel, a pad button, a pad axis ...
enum class SourceKind : uint8_t {
    None,
    Key,            // code = SDL_Scancode (physical position; names come from the layout)
    MouseButton,    // code = SDL button index (1 left, 2 middle, 3 right, 4/5 side, ...)
    MouseWheel,     // code 0 = vertical, 1 = horizontal; per-frame notches
    MouseMotion,    // code 0 = x, 1 = y; per-frame pixels
    GamepadButton,  // code = SDL_GamepadButton (paddles, QAM/misc included)
    GamepadAxis,    // code = SDL_GamepadAxis; sticks -1..1, triggers 0..1
    JoyButton,      // raw joystick button index (HOTAS, wheels, pedals, any device)
    JoyAxis,        // raw joystick axis index, -1..1
    JoyHat,         // code = hat * 4 + direction (0 up, 1 right, 2 down, 3 left)
    Gyro,           // code 0..2 = pitch/yaw/roll rate, degrees per second
    Accel,          // code 0..2, m/s^2
    TouchX,         // code = touchpad * 8 + finger; 0..1 (value 0 when not touching)
    TouchY,
};

// One input: its kind, the device, the key or button number, and which half of an axis.
struct InputSource {
    SourceKind kind = SourceKind::None;
    uint32_t device = 0;   // 0 = any device of this kind; else InputDevices' stable device ref
    int32_t code = 0;
    int8_t half = 0;       // axes: 0 = full range, +1 = positive half only, -1 = negative half only (reported positive)

    // True when it names something.
    bool valid() const { return kind != SourceKind::None; }
    bool operator==(const InputSource& o) const { return kind == o.kind && device == o.device && code == o.code && half == o.half; }
    bool operator!=(const InputSource& o) const { return !(*this == o); }
    // True for mouse movement and the like (changes, not positions).
    bool isRelative() const { return kind == SourceKind::MouseMotion || kind == SourceKind::MouseWheel; }
    // True when it gives a range of values (a stick, a trigger).
    bool isAnalog() const;
};

// Current value of any source. Buttons 0/1, axes -1..1, relative sources
// per-frame deltas. `allowed` (may be null = everything) restricts "any
// device" sources to one player's devices in split screen.
class InputState {
public:
    virtual ~InputState() = default;
    // Reads the current value of an input from the devices.
    virtual float value(const InputSource& source, const std::vector<uint32_t>* allowed) const = 0;
};

// The kind of an action: a switch, an axis, a stick.
enum class ActionType : uint8_t { Button, Axis1D, Axis2D };

// When an action fires: on press, release, hold, tap, double tap.
enum class Trigger : uint8_t {
    Press,       // fires on the down edge; held while down
    Release,     // fires on the up edge
    Hold,        // fires once held for holdTime; held from then until release
    Tap,         // fires on release if it was shorter than tapTime (waits for a double tap if one is bound)
    DoubleTap,   // fires on the second press within doubleTapWindow
    Continuous,  // held (and analog value) the whole time the source is active
    Toggle,      // each press flips the action on/off
};

// A binding: an action and the inputs that trigger it, with modifiers.
struct Binding {
    std::string action;
    InputSource source;
    InputSource sourceY;                  // Axis2D from a stick: source = X, sourceY = Y, radial deadzone
    std::vector<InputSource> modifiers;   // all must be held
    Trigger trigger = Trigger::Press;
    int component = 0;                    // Axis2D fed by a single source: 0 = x, 1 = y
    float scale = 1.0f;                   // W -> move.y +1, S -> move.y -1; mouse/gyro sensitivity
    float deadzone = 0.0f;                // analog: values below this are 0 (rest rescaled to 0..1)
    float curve = 1.0f;                   // analog: value^curve (keeps the sign); >1 = finer near centre
    bool invert = false;
    float threshold = 0.5f;               // analog -> pressed
    float holdTime = 0.35f;
    float tapTime = 0.25f;
    float doubleTapWindow = 0.3f;
};

// An action's definition: its id, label, group, kind and trigger.
struct ActionDef {
    std::string id;           // "move", "jump", "ui.accept"
    std::string label;        // shown in the bindings screen
    std::string category{};   // groups in the bindings screen ("Movement", "Combat", "Menus")
    std::string context = "game";
    ActionType type = ActionType::Button;
    bool clamp = true;        // clamp the summed value to -1..1 (length 1 for 2D); off for mouse look
};

// What an action is doing: held, pressed or released this update, and its value.
struct ActionState {
    bool held = false;        // active now
    bool pressed = false;     // became active (or fired) this update
    bool released = false;    // stopped being active this update
    float value = 0.0f;       // Button: 0/1; Axis1D: summed value
    glm::vec2 value2{0.0f};   // Axis2D
    // Axis2D before the player's look speed and invert (Settings > Controls): a direction to point with, such as a
    // ring menu's pick (CB 2026-12-10: the pick ran upside down with the look inverted), not a camera turn
    glm::vec2 raw2{0.0f};
    // How far the deepest controller trigger / axis bound to it is pushed now, 0..1, whatever the action's type
    // and its other bindings: a game that wants "let go of the trigger" reads this, not `held`, which stays on
    // while any binding (a mouse button too) reads as down (CB 9 Dec: R2 hold-to-throw).
    float padDepth = 0.0f;
    double heldFor = 0.0;     // seconds active
    // pressed / released seen since the last endTick(): what a fixed-rate tick reads (InputMap::pressedInTick), so a press that
    // came and went between two ticks is still there for the next one, and one press is read by one tick only (G63).
    bool pressedSinceTick = false;
    bool releasedSinceTick = false;
};

// The actions and bindings of a game, and what the player is doing with them.
class InputMap {
// Declares an action.
public:
    void defineAction(const ActionDef& def);
    // Every action.
    const std::vector<ActionDef>& actions() const { return m_actions; }
    // One action by id, or null.
    const ActionDef* action(std::string_view id) const;

    // Bindings. Indices are stable until a removal.
    size_t addBinding(const Binding& b);
    // Removes one binding (later indices move down one).
    void removeBinding(size_t index);
    // Removes every binding of `action`.
    void clearBindings(const std::string& action);
    // Every binding, in order.
    const std::vector<Binding>& bindings() const { return m_bindings; }
    // One binding, to change in place.
    Binding& binding(size_t index) { return m_bindings[index]; }
    // The indices of `action`'s bindings.
    std::vector<size_t> bindingsFor(const std::string& action) const;
    // Other bindings (same context) that use the same source + modifiers +
    // trigger: shown as conflicts in the bindings screen.
    std::vector<size_t> conflicts(size_t index) const;

    // Turns a group of actions on or off (a menu takes over the controls).
    void setContextEnabled(const std::string& context, bool enabled);
    // True when a group of actions is on.
    bool contextEnabled(const std::string& context) const;
    // Devices this map listens to for "any device" sources (split screen).
    void setDevices(std::vector<uint32_t> devices) { m_devices = std::move(devices); }
    // The devices it listens to (empty: all of them).
    const std::vector<uint32_t>& devices() const { return m_devices; }

    // Evaluates every binding. `now` in seconds (monotonic).
    void update(const InputState& state, double now);
    // By name; a literal or a string_view is looked up as it is (no std::string is built for the lookup).
    const ActionState& state(std::string_view action) const;
    // Whether the action is held now.
    bool held(std::string_view a) const { return state(a).held; }
    // Whether it went down this update.
    bool pressed(std::string_view a) const { return state(a).pressed; }
    // Whether it came up this update.
    bool released(std::string_view a) const { return state(a).released; }
    // How long a binding of `action` has been physically down, in seconds as of the last update (0 when none is), whatever
    // its trigger: a Toggle action's held() flips per press, this is the button itself (CB's crouch: held long to lie down).
    double physicalHeldFor(std::string_view action) const;
    // Whether it went down since the last endTick(): for code that runs at a fixed rate, which can miss a frame's pressed().
    bool pressedInTick(std::string_view a) const { return state(a).pressedSinceTick; }
    // Whether it came up since the last endTick().
    bool releasedInTick(std::string_view a) const { return state(a).releasedSinceTick; }
    // A fixed tick has read its input: the presses and releases it saw are spent (the next tick sees only newer ones).
    void endTick();
    // Its value now (an axis, or 0/1 for a button).
    float axis(std::string_view a) const { return state(a).value; }
    // Its 2D value now (a stick).
    glm::vec2 axis2(std::string_view a) const { return state(a).value2; }
    // Its 2D value now before the look speed and invert (a direction to point with, such as a ring menu pick).
    glm::vec2 axis2Raw(std::string_view a) const { return state(a).raw2; }
    // Forget edges and toggles (after a rebind, a context switch, focus loss).
    void resetStates();
    // A Toggle binding of `action` lets go by itself once the 2D `axis`
    // action has rested (length under 0.2) for `seconds`: a sprint started
    // with a click of the left stick ends when the stick comes back to the
    // middle, as in most third-person games, so the player never has to
    // click again to walk. Held (Continuous) bindings, such as Shift, are
    // not touched. defineCharacterActions sets it for sprint and move.
    void setToggleRelease(const std::string& action, const std::string& axis, float seconds);

    // An on-screen button (a phone's tappable prompt) holding a Button
    // action down, besides its bindings. A press and release between two
    // updates still counts as one frame held, so a quick tap is never lost.
    // Off while the action's context is.
    void setScreenButton(const std::string& action, bool down);
    // An on-screen control's value for an axis action (a touch button
    // holding "throttle" at 1, a drag feeding "look.rate"), added to what
    // its bindings give until set again; zero lets go. Off while the
    // action's context is. See khy/TouchControls.h.
    void setScreenAxis(const std::string& action, const glm::vec2& value);

    // When a controller's gyro turns the view (Settings > Controls "Gyro aim", G544): never, while "aim" is held, always.
    enum class GyroAim : uint8_t { Off, WhileAiming, Always };
    static constexpr float kGyroFullLookDegrees = 120.0f; // degrees a second of gyro turn that count as a full stick push
    static constexpr float kGyroStillDegrees = 0.75f; // degrees a second under which a gyro reads as still (sensor drift)
    // The player's own feel from Settings > Controls (EngineSettings::Controls), on top of every binding
    // the game made, so it reaches every game without the game reading the settings itself:
    //   stickDeadzone   a controller stick's dead zone, at least this (0 = each binding's own)
    //   triggerPoint    how far a controller trigger goes down before it counts as pressed (0 = the binding's)
    //   mouseLook       times the "look" action (mouse look), padLook times "look.rate" (stick, gyro, drag)
    //   invertX/Y       both look actions turned around
    //   gyroAim         a controller's gyro added to "look.rate" (G544): off, while "aim" is held, or always;
    //                   gyroSpeed 1 = the controller turning kGyroFullLookDegrees a second is a full stick push
    struct PlayerFeel {
        float stickDeadzone = 0.0f;
        float triggerPoint = 0.0f;
        float mouseLook = 1.0f;
        float padLook = 1.0f;
        bool invertX = false;
        bool invertY = false;
        GyroAim gyroAim = GyroAim::Off;
        float gyroSpeed = 1.0f;
        // Actions whose Toggle bindings act while held instead (229a: Settings > Controls "Crouch" Hold):
        // held while the source is down, fired on the press, no state left after the release.
        std::vector<std::string> holdToggles;
        bool operator==(const PlayerFeel&) const = default;
    };
    // Sets how the controls feel: sensitivity, deadzones and so on.
    void setPlayerFeel(const PlayerFeel& feel) { m_feel = feel; }
    // How the controls feel.
    const PlayerFeel& playerFeel() const { return m_feel; }
    // Whether the player set `action`'s Toggle bindings to act while held (PlayerFeel::holdToggles).
    bool holdsToggle(const std::string& action) const;
    // What a binding's dead zone and press point are with the player's feel.
    float deadzoneOf(const Binding& b) const;
    // The press point: the player's trigger point for a pad trigger, else the binding's own.
    float thresholdOf(const Binding& b) const;

    // Bindings as JSON (actions are code-defined). load() keeps actions and
    // replaces bindings; unknown actions are dropped with a count.
    nlohmann::json save() const;
    // Returns how many bindings were dropped, or -1 when `j` holds no bindings list.
    int load(const nlohmann::json& j);
    // Snapshot of the current bindings as the defaults, and back.
    void storeDefaults() { m_defaults = m_bindings; }
    // Only for actions with no defaults yet: the earlier ones keep theirs.
    // For a second commit after the player's own bindings were loaded,
    // which must not become the defaults Reset goes back to.
    void storeNewDefaults();
    // The default bindings of `action` (storeDefaults).
    std::vector<Binding> defaultsFor(const std::string& action) const;
    void restoreDefaults(const std::string& action = {});

private:
    // Per binding: what the last update saw (down, taps, holds, toggles).
    struct Runtime {
        bool down = false;       // source + modifiers active last update
        double downAt = 0.0;
        double lastTapAt = -1e9; // release time of the last short press (double-tap candidate)
        bool holdFired = false;
        bool pendingTap = false; // tap waiting to see whether a double tap follows
        double pendingAt = 0.0;
        bool toggled = false;
        bool swallowNextTap = false;  // the release after a double tap isn't a tap
    };
    // `src`'s value on this map's devices; a half axis keeps only its own side.
    float sourceValue(const InputState& s, const InputSource& src) const;
    // `v` through the binding's dead zone, curve, invert and scale.
    float shaped(const Binding& b, float v) const;
    // Whether a double-tap binding shares this one's source and modifiers.
    bool hasDoubleTapSibling(size_t index) const;

    // An on-screen button's state (touch controls).
    struct ScreenButton { bool down = false, tapped = false; };
    std::unordered_map<std::string, ScreenButton> m_screenButtons;
    std::unordered_map<std::string, glm::vec2> m_screenAxes;
    std::vector<ActionDef> m_actions;
    // Looked up by string_view without making a std::string (C++20 transparent hashing).
    struct NameHash {
        using is_transparent = void;
        size_t operator()(std::string_view name) const { return std::hash<std::string_view>{}(name); }
    };
    std::unordered_map<std::string, size_t, NameHash, std::equal_to<>> m_actionIndex;
    std::vector<Binding> m_bindings, m_defaults;
    std::vector<Runtime> m_runtime;
    std::vector<ActionState> m_states;
    std::vector<std::string> m_disabledContexts;
    std::vector<uint32_t> m_devices;
    double m_lastUpdate = -1.0;
    // armed: the axis has moved since the toggle went on (a click with the
    // stick at rest, then a push, must not end the toggle at once).
    struct ToggleRelease { std::string action, axis; float seconds = 0.3f; double restedFor = 0.0; bool armed = false; };
    std::vector<ToggleRelease> m_toggleReleases;
    PlayerFeel m_feel;
    ActionState m_none;
};

// JSON names for enums (used by save/load and the bindings UI).
const char* toString(SourceKind k);
// The trigger's JSON name.
const char* toString(Trigger t);
// The action type's JSON name.
const char* toString(ActionType t);
// The kind from its JSON name; None when unknown.
SourceKind sourceKindFromString(const std::string& s);
// The trigger from its JSON name; Press when unknown.
Trigger triggerFromString(const std::string& s);
// A source as JSON: kind, code, and device and half when set.
nlohmann::json toJson(const InputSource& s);
// A source from JSON (as toJson writes it).
InputSource sourceFromJson(const nlohmann::json& j);

} // namespace khy
