#pragma once
// Credit: see khy/Random.h.

#include "khy/InputKeys.h"
#include "khy/InputMap.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <string>
#include <vector>

union SDL_Event;   // the engine's own side only: a game never sees these
struct SDL_Gamepad;
struct SDL_Joystick;

namespace khy {

class Application;

// How many buttons and axes a gamepad has in SDL's standard layout (checked against SDL in InputDevices.cpp).
inline constexpr int kPadButtons = 26;
inline constexpr int kPadAxes = 6;

// Every input device SDL can see, with an identity that survives restarts
// and hot-plugging, and a value for every InputSource (InputState).
//
// Identity: devices get a stable key = vendor:product + serial number, or
// the USB port (Linux: the sysfs topology, not /dev/input/eventN which
// changes between boots; Windows: the HID instance path), or the name and
// an ordinal. Its hash is the `device` field bindings use. Identical twins
// (two of the same flight stick in a HOSAS setup, two of the same pad) are
// grouped and numbered #1/#2 by port so they keep their bindings, and the
// user can name them ("Left stick") and swap them in the input tester.
//
// Gamepads (SDL's standard layout, incl. paddles/QAM) are also raw
// joysticks, so buttons SDL doesn't map are still bindable. Sensors (gyro,
// accelerometer), touchpads, rumble and LEDs are opened when present.
// Keyboards and mice are devices too (a left-hand keypad can be bound on
// its own) where the platform reports them separately.
// A hat (d-pad) direction on a joystick.
enum class Hat : uint8_t { Up, Right, Down, Left };

// What a key is called on screen ("Left Shift", "Space").
std::string keyName(Key key);
// The name of the key the player's keyboard layout puts at that position (AZERTY: the Q position says "A"); keyName() when unknown.
std::string keyLayoutName(Key key);
// The key with that name ("Space", "Left Shift", "F5"); Key::Unknown when there is none.
Key keyFromName(const std::string& name);
// A pad button's or axis's own short name ("a", "leftx", "lefttrigger"); "" when it has none.
std::string padButtonName(PadButton button);
// A pad axis's own short name ("leftx", "lefttrigger"); "" when it has none.
std::string padAxisName(PadAxis axis);
// The pad axis for such a name ("leftx", "righttrigger"); -1 when it is none.
int padAxisFromName(const std::string& name);
// The make of a pad, as far as button pictures care.
enum class PadFamily : uint8_t { Generic, PlayStation, Switch };
// The family from the number the controller library reports for its type.
PadFamily padFamilyOf(int gamepadType);

// Every input device the engine sees (keyboards, mice, pads, touch), with its live state and its name for players.
class InputDevices : public InputState {
public:
    // What sort of device it is.
    enum class Kind : uint8_t { Keyboard, Mouse, Gamepad, Joystick };

    // One finger on a touch device: down or not, where, and how hard.
    struct Finger { bool down = false; float x = 0.0f, y = 0.0f, pressure = 0.0f; };

    // One input device: its stable id, kind, names, make, and whether it is plugged in.
    struct Device {
        uint32_t ref = 0;              // stable, = hash(stableKey)
        Kind kind = Kind::Joystick;
        uint32_t sdlId = 0;            // SDL instance id while connected
        bool connected = false;
        std::string name, typeName, guid, serial, path, port, stableKey, alias;
        uint16_t vendor = 0, product = 0;
        int duplicateIndex = 0, duplicateCount = 1; // #1 of 2 identical devices
        // Capabilities.
        int numButtons = 0, numAxes = 0, numHats = 0, numTouchpads = 0;
        bool hasGyro = false, hasAccel = false, hasRumble = false, hasLed = false;
        bool isSteamVirtual = false;   // Steam Input's virtual pad (the real device is hidden by Steam)
        bool isVirtual = false;        // SDL's virtual joystick (KHY_VIRTUAL_INPUT, tests)
        int padType = 0;               // SDL_GamepadType when opened (SDL_GAMEPAD_TYPE_UNKNOWN for a joystick)
        // A flight stick, throttle, wheel, rudder or the like (CB demo 13 Dec: two resting Thrustmaster sticks moved the title
        // menu and pressed Play / Quit on their own): never opened as a gamepad, so menus, joining and the default pad
        // bindings ignore it; a player can still bind its buttons and axes, or pick it in a lobby that takes flight sticks.
        bool flightClass = false;
        // A real edge (same 13 Dec): a pad or joystick button counts once it was seen up, a pad axis once it was seen near
        // rest (|v| < 0.3), since the device came in. A control held or off-centre from the start reads 0 until then.
        bool restGate = false;
        std::array<uint8_t, kPadButtons> padReady{};
        std::array<uint8_t, kPadAxes> padAxisReady{};
        std::vector<uint8_t> joyButtonReady;
        // State (joysticks/gamepads).
        std::vector<uint8_t> buttons;
        std::vector<float> axes;
        std::vector<uint8_t> hats;
        std::array<uint8_t, kPadButtons> padButtons{};
        std::array<float, kPadAxes> padAxes{};
        glm::vec3 gyro{0.0f}, accel{0.0f}; // deg/s, m/s^2
        std::vector<std::vector<Finger>> touch;
        // State (keyboards/mice).
        std::vector<uint8_t> keys;
        std::array<uint8_t, 32> mouseButtons{};
        // Keys and mouse buttons that went down since the last endFrame(), even if they came up again before it: a tap that is down
        // and up inside one frame is still seen as held for that frame (G63), so a pressed() edge is never lost.
        std::vector<uint8_t> keysTapped;
        std::array<uint8_t, 32> mouseTapped{};
        glm::vec2 motion{0.0f}, wheel{0.0f}; // this frame
        double lastActivity = -1.0;          // seconds (SDL ticks), for "which one did I just touch"
        SDL_Gamepad* gamepad = nullptr; // engine internal
        SDL_Joystick* joystick = nullptr;

        std::string label() const;           // alias, or name (+ " #2")

        // Raw state, in the engine's names (a gamepad's buttons and sticks, a keyboard's keys, a joystick's hats).
        // True when the pad has such a button.
        bool hasPadButton(PadButton button) const;
        // True when the pad has such a stick or trigger.
        bool hasPadAxis(PadAxis axis) const;
        // True while the pad button is held.
        bool padButtonDown(PadButton button) const;
        // A stick or trigger now: -1..1 (triggers 0..1).
        float padAxisValue(PadAxis axis) const;
        // True while the key is held (a keyboard device).
        bool keyDown(Key key) const;
        // Every key held now.
        std::vector<Key> heldKeys() const;
        // True while a joystick hat (0 is the first) points that way.
        bool hatDown(int hat, Hat direction) const;
        // Seconds since the player last touched the device; a huge number if never.
        double secondsSinceActive() const;
    };

    // Identity for keying: pure, so HOSAS numbering is unit-tested.
    struct Identity { std::string name, serial, port, path; uint16_t vendor = 0, product = 0; };
    // A device's stable key, its ref from the key, and its number among identical twins.
    struct Keyed { std::string stableKey; uint32_t ref = 0; int duplicateIndex = 0, duplicateCount = 1; };
    // Keys every device and numbers identical twins (by port, then path, then serial) so each keeps its key across runs.
    static std::vector<Keyed> keyDevices(const std::vector<Identity>& ids);
    // A device ref from a stable key (FNV-1a, never 0).
    static uint32_t hashKey(const std::string& key);
    // Linux: /dev/input/eventN or /dev/hidrawN -> "usb-1-2:1.0"-style port; "" elsewhere.
    static std::string portFromPath(const std::string& path);

    // How the devices are opened: driver choices, sensors, background reading and the reading thread.
    struct Options {
        bool steamControllerHidapi = true; // SDL's own Steam Controller driver (gyro, paddles, QAM)
        bool gamepadSensors = true;
        bool backgroundEvents = false;     // keep reading pads while unfocused
        // Read the pads on their own thread (engine/src/backends/sdl/PadReader.h): Auto = where
        // PadReader::wanted() says; On/Off force it (tests, A/B).
        enum class PadThread : uint8_t { Auto, On, Off };
        PadThread padThread = PadThread::Auto;
    };
    // Starts the device list with these options.
    void init(const Options& options);
    // Starts the device list with the defaults.
    void init() { init(Options{}); }
    // SDL's joystick/gamepad start-up enumerates every HID device: about
    // 450 ms on a desk with two HOTAS sticks and three receivers, plus ~50 ms
    // to open each stick. Application starts it on a worker right after the
    // window exists (Linux), and nothing waits for it: init() lists the
    // keyboards and mice, and the first poll() after the worker is done adds
    // the pads, as if they had been plugged in then (docs/OPTIMIZATION.md
    // #50). finishEarly() waits for it: call it before using SDL's joystick
    // functions directly (virtual pads). KHY_INPUT_EARLY=0 turns it off.
    static void startEarly(const Options& options);
    // The same with the default options.
    static void startEarly() { startEarly(Options{}); }
    // Waits for the early start to finish.
    static void finishEarly();
    // The early start is still running.
    static bool earlyPending();
    // Closes every pad and stops the pad thread and subsystems.
    void shutdown();
    ~InputDevices() override;

    // Call for every SDL event, then poll() once per frame before reading,
    // then endFrame() after everything read this frame's deltas.
    void handleEvent(const SDL_Event& e);
    // Reads the pads for this frame (the tape sets them instead while it plays).
    void poll();
    // Clears this frame's mouse motion and wheel.
    void endFrame();

    // All the devices, plugged in or known.
    const std::vector<Device>& devices() const { return m_devices; }
    // A device by its id, or null.
    const Device* find(uint32_t ref) const;
    // A device by its id, to change, or null.
    Device* find(uint32_t ref);
    // The device touched most recently (buttons/axes past 0.5): for "press
    // a button on the stick you want to name".
    const Device* lastActive() const;
    // Names a device (empty: back to its own name); kept by its stable key.
    void setAlias(uint32_t ref, const std::string& alias);
    // Swaps two identical devices' identities (plugged into each other's ports).
    void swapIdentities(uint32_t a, uint32_t b);
    // Rumbles a device's low and high motors (0..1) for `ms`; false when it can't.
    bool rumble(uint32_t ref, float low, float high, uint32_t ms);
    bool rumbleTriggers(uint32_t ref, float left, float right, uint32_t ms); // the trigger motors (Xbox One and later)
    // Sets a device's light colour; false when it has none.
    bool setLed(uint32_t ref, glm::vec3 rgb);
    void identify(uint32_t ref); // rumble + LED flash where supported

    // `source`'s value: on its own device when it names one, else the strongest over the matching devices (`allowed` refs only, when given; relative ones such as mouse motion add up).
    float value(const InputSource& source, const std::vector<uint32_t>* allowed) const override;
    // Controllers muted (the editor on a controller, task 79): bindings read 0 from pads and joysticks, so the game doesn't
    // hear them; the devices' own state (Device::padButtonDown) still reads them.
    void setPadsMuted(bool muted) { m_padsMuted = muted; }
    // True while setPadsMuted(true) holds.
    bool padsMuted() const { return m_padsMuted; }
    std::string describe(const InputSource& s) const; // "Keyboard W", "Pad Cross", "HOSAS #2 Button 5"

    // Rebinding: press a combination, release to finish. Earlier inputs
    // still held become modifiers (Ctrl, a HOSAS shift button, LB).
    struct CaptureOptions {
        bool allowMouseMotion = false; // for axis actions: move the mouse to bind it
        bool allowGyro = false;        // for axis actions: turn the controller
        bool escapeCancels = true;
    };
    // What a capture found: the button or axis and the modifiers held.
    struct Captured { InputSource source; std::vector<InputSource> modifiers; };
    // How a capture is going: idle, listening, done or cancelled.
    enum class CaptureStatus : uint8_t { Idle, Listening, Done, Cancelled };
    // Starts listening for the next button or axis the player uses (to bind a key).
    void beginCapture(const CaptureOptions& options);
    // Stops listening.
    void cancelCapture() { m_capture = CaptureStatus::Cancelled; }
    // How the capture is going.
    CaptureStatus captureStatus() const { return m_capture; }
    // What the capture found.
    const Captured& captured() const { return m_captured; }

    // Replays (ENG-F54, engine/src/backends/sdl/TestHarness.h PadTapeChange): what the pads and
    // sticks did since the last call, as tape events (the first call lists
    // every non-zero control); with tape playback on, poll() leaves them
    // alone (the real ones read zero) and the tape's events set them in
    // handleEvent, on a stand-in device when this machine lacks it.
    void takeTapeEvents(std::vector<SDL_Event>& out);
    // Hands this frame's pad changes to the app's input tape while it records.
    void recordTapeChanges(Application& app);
    // Lets a tape play the pads (real pads then read zero).
    void setTapePlayback(bool on);
    // True while a tape plays the pads.
    bool tapePlayback() const { return m_tapePlayback; }

    // Aliases and swapped identities, as JSON (lives next to the bindings).
    nlohmann::json saveDevices() const;
    // Reads back what saveDevices() wrote.
    void loadDevices(const nlohmann::json& j);

private:
    // Adds a device, or puts it back in its old disconnected entry (keeping its alias).
    Device& addOrReconnect(Device&& d);
    // Starts the joystick and gamepad subsystems (from the early start when it ran) and opens every pad plugged in.
    void startPads(const Options& options);
    // Opens a joystick or gamepad SDL reported (once).
    void openJoystick(uint32_t id);
    void pollDirect(Device& d, bool& active);   // the controls from SDL (main thread)
    static void markRest(Device& d);            // Device::restGate: what has been seen up / at rest counts from now
    void pollThreaded(Device& d, bool& active); // the controls from PadReader's copy
    // Closes it and marks it disconnected.
    void closeJoystick(uint32_t id);
    // Recomputes keys and twin numbering for the connected pads.
    void refreshKeying();
    // The keyboard device for an SDL keyboard id (added on first sight).
    Device& keyboardFor(uint32_t id);
    // The mouse device for an SDL mouse id (added on first sight).
    Device& mouseFor(uint32_t id);
    // While capturing a binding: notes which control moved away from rest this tick.
    void captureTick();
    // True when device `d` can give source `s` (the right kind, connected, allowed).
    bool deviceMatches(const Device& d, const InputSource& s, const std::vector<uint32_t>* allowed) const;
    // Source `s`'s value on device `d`.
    float deviceValue(const Device& d, const InputSource& s) const;

    std::vector<Device> m_devices;
    // What the tape last recorded of a device: its buttons, hats, axes and pad buttons.
    struct TapeSeen { std::vector<uint8_t> buttons, hats; std::vector<float> axes; std::array<uint8_t, kPadButtons> padButtons{};
                      std::array<float, kPadAxes> padAxes{}; };
    std::unordered_map<uint32_t, TapeSeen> m_tapeSeen;
    bool m_tapePlayback = false;
    bool m_padsMuted = false;
    // Plays one tape event onto its device (a stand-in when this machine lacks it).
    void applyTapeChange(const SDL_Event& e);
    std::map<std::string, std::string> m_aliases;  // stableKey -> alias
    std::map<std::string, std::string> m_swapped;  // stableKey -> the key it answers to
    Options m_options;
    bool m_initialized = false;
    bool m_padThread = false;    // started PadReader (stopped in shutdown)
    double m_lastPadRescan = 0.0; // nowSeconds() of the last rescanPads()
    // Opens every pad SDL lists that has no open device (once a second), in case its added event was missed (G680).
    void rescanPads(double now);
    bool m_waitingEarly = false; // init() ran while the early start was still going

    CaptureStatus m_capture = CaptureStatus::Idle;
    CaptureOptions m_captureOptions;
    Captured m_captured;
    std::vector<InputSource> m_captureDown;               // pressed since beginCapture, in order
    std::vector<InputSource> m_captureIgnore;             // held when capture began (the button that opened it)
    std::map<uint32_t, std::vector<float>> m_captureRest; // axis baselines per device
    std::map<uint32_t, std::array<float, kPadAxes>> m_captureRestPad;
    glm::vec2 m_captureMotion{0.0f};
};

} // namespace khy
