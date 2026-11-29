// InputDevices from events and a virtual pad: keys, mice, rebinding capture,
// joysticks coming and going, names, aliases, swaps and replay tapes
// (InputDevices.cpp; docs/INPUT.md). SDL's virtual joysticks stand in for
// hardware, so this runs on any machine.
#include "khy/InputDevices.h"
#include "backends/sdl/PadReader.h"
#include "backends/sdl/SdlMouseIds.h"
#include "backends/sdl/TestHarness.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using khy::InputDevices;
using khy::InputSource;
using khy::SourceKind;

namespace {

SDL_Event keyEvent(SDL_Scancode code, bool down, SDL_KeyboardID which = 1, bool repeat = false) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.which = which;
    e.key.scancode = code;
    e.key.down = down;
    e.key.repeat = repeat;
    return e;
}

SDL_Event mouseButton(Uint8 button, bool down, SDL_MouseID which = 1) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.which = which;
    e.button.button = button;
    e.button.down = down;
    return e;
}

SDL_Event mouseMotion(float dx, float dy, SDL_MouseID which = 1) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.which = which;
    e.motion.xrel = dx;
    e.motion.yrel = dy;
    return e;
}

SDL_Event wheel(float x, float y, bool flipped = false, SDL_MouseID which = 1) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.which = which;
    e.wheel.x = x;
    e.wheel.y = y;
    e.wheel.direction = flipped ? SDL_MOUSEWHEEL_FLIPPED : SDL_MOUSEWHEEL_NORMAL;
    return e;
}

SDL_Event joystickEvent(Uint32 type, SDL_JoystickID id) {
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    e.jdevice.which = id;
    return e;
}

// A virtual pad or stick: SDL treats it as plugged in; its controls are set by hand.
struct VirtualStick {
    SDL_JoystickID id = 0;
    SDL_Joystick* handle = nullptr;
    VirtualStick(SDL_JoystickType type, int buttons, int axes, int hats, const char* name) {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = static_cast<Uint16>(type);
        desc.nbuttons = static_cast<Uint16>(buttons);
        desc.naxes = static_cast<Uint16>(axes);
        desc.nhats = static_cast<Uint16>(hats);
        desc.name = name;
        id = SDL_AttachVirtualJoystick(&desc);
        if (id) handle = SDL_OpenJoystick(id);
    }
    ~VirtualStick() {
        if (handle) SDL_CloseJoystick(handle);
        if (id) SDL_DetachVirtualJoystick(id);
    }
    void button(int b, bool down) { SDL_SetJoystickVirtualButton(handle, b, down); }
    void axis(int a, float v) { SDL_SetJoystickVirtualAxis(handle, a, static_cast<Sint16>(v * 32767.0f)); }
    void hat(int h, Uint8 v) { SDL_SetJoystickVirtualHat(handle, h, v); }
};

const InputDevices::Device* bySdlId(const InputDevices& d, SDL_JoystickID id) {
    for (const InputDevices::Device& dev : d.devices())
        if (dev.connected && dev.sdlId == id) return &dev;
    return nullptr;
}

void pump(InputDevices& d) {
    SDL_UpdateJoysticks();
    d.poll();
}

} // namespace

// G63: a key that goes down and up before the frame is read (a fast tap, a hitch, a scripted tap) is still seen once.
TEST(InputDevices, ATapDownAndUpInOneFrameIsStillSeen) {
    InputDevices d;
    const InputSource space{ SourceKind::Key, 0, SDL_SCANCODE_SPACE, 0 };
    const InputSource left{ SourceKind::MouseButton, 0, SDL_BUTTON_LEFT, 0 };
    d.handleEvent(keyEvent(SDL_SCANCODE_SPACE, true));
    d.handleEvent(keyEvent(SDL_SCANCODE_SPACE, false));
    d.handleEvent(mouseButton(SDL_BUTTON_LEFT, true));
    d.handleEvent(mouseButton(SDL_BUTTON_LEFT, false));
    EXPECT_EQ(d.value(space, nullptr), 1.0f);
    EXPECT_EQ(d.value(left, nullptr), 1.0f);
    d.endFrame();
    EXPECT_EQ(d.value(space, nullptr), 0.0f); // the next frame sees it up
    EXPECT_EQ(d.value(left, nullptr), 0.0f);
}

TEST(InputDevices, KeysMiceAndWheelsFromEvents) {
    InputDevices d;
    d.init();
    d.handleEvent(keyEvent(SDL_SCANCODE_W, true));
    EXPECT_EQ(d.value({ SourceKind::Key, 0, SDL_SCANCODE_W, 0 }, nullptr), 1.0f);
    EXPECT_EQ(d.value({ SourceKind::Key, 0, SDL_SCANCODE_S, 0 }, nullptr), 0.0f);
    d.handleEvent(mouseButton(SDL_BUTTON_RIGHT, true));
    EXPECT_EQ(d.value({ SourceKind::MouseButton, 0, SDL_BUTTON_RIGHT, 0 }, nullptr), 1.0f);
    // Motion and wheel add up over the frame and endFrame clears them; a flipped wheel turns round.
    d.handleEvent(mouseMotion(3.0f, -2.0f));
    d.handleEvent(mouseMotion(1.0f, 0.0f));
    d.handleEvent(wheel(0.0f, 1.0f));
    d.handleEvent(wheel(0.0f, 2.0f, true));
    EXPECT_EQ(d.value({ SourceKind::MouseMotion, 0, 0, 0 }, nullptr), 4.0f);
    EXPECT_EQ(d.value({ SourceKind::MouseMotion, 0, 1, 0 }, nullptr), -2.0f);
    EXPECT_EQ(d.value({ SourceKind::MouseWheel, 0, 0, 0 }, nullptr), -1.0f);
    d.endFrame();
    EXPECT_EQ(d.value({ SourceKind::MouseMotion, 0, 0, 0 }, nullptr), 0.0f);
    EXPECT_EQ(d.value({ SourceKind::MouseWheel, 0, 0, 0 }, nullptr), 0.0f);
    // Touch-made mouse events are left to the touch code.
    SDL_Event touchClick = mouseButton(SDL_BUTTON_LEFT, true, khy::kTouchMouseId);
    d.handleEvent(touchClick);
    EXPECT_EQ(d.value({ SourceKind::MouseButton, 0, SDL_BUTTON_LEFT, 0 }, nullptr), 0.0f);
    // Losing the window's focus lets go of every key and button.
    SDL_Event lost;
    SDL_zero(lost);
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    d.handleEvent(lost);
    EXPECT_EQ(d.value({ SourceKind::Key, 0, SDL_SCANCODE_W, 0 }, nullptr), 0.0f);
    EXPECT_EQ(d.value({ SourceKind::MouseButton, 0, SDL_BUTTON_RIGHT, 0 }, nullptr), 0.0f);
    // A second keyboard is a device of its own; unplugging it leaves the first.
    auto countKeyboards = [&] {
        size_t n = 0;
        for (const InputDevices::Device& dev : d.devices()) n += dev.kind == InputDevices::Kind::Keyboard;
        return n;
    };
    const size_t keyboardsBefore = countKeyboards();
    SDL_Event added;
    SDL_zero(added);
    added.type = SDL_EVENT_KEYBOARD_ADDED;
    added.kdevice.which = 7;
    d.handleEvent(added);
    d.handleEvent(keyEvent(SDL_SCANCODE_KP_1, true, 7));
    uint32_t keypad = 0;
    for (const InputDevices::Device& dev : d.devices())
        if (dev.kind == InputDevices::Kind::Keyboard && dev.sdlId == 7) keypad = dev.ref;
    EXPECT_EQ(countKeyboards(), keyboardsBefore + 1);
    ASSERT_NE(keypad, 0u);
    EXPECT_EQ(d.value({ SourceKind::Key, keypad, SDL_SCANCODE_KP_1, 0 }, nullptr), 1.0f);
    SDL_Event removed = added;
    removed.type = SDL_EVENT_KEYBOARD_REMOVED;
    d.handleEvent(removed);
    EXPECT_EQ(d.value({ SourceKind::Key, keypad, SDL_SCANCODE_KP_1, 0 }, nullptr), 0.0f); // not connected
    SDL_Event mouseAdded;
    SDL_zero(mouseAdded);
    mouseAdded.type = SDL_EVENT_MOUSE_ADDED;
    mouseAdded.mdevice.which = 9;
    d.handleEvent(mouseAdded);
    mouseAdded.type = SDL_EVENT_MOUSE_REMOVED;
    d.handleEvent(mouseAdded);
    d.shutdown();
}

TEST(InputDevices, RebindingCapturesCombinationsFromKeysAndMice) {
    InputDevices d;
    d.init();
    // Ctrl held, then K: K with Ctrl as its modifier, finished by the first release.
    d.beginCapture({});
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Listening);
    d.handleEvent(keyEvent(SDL_SCANCODE_LCTRL, true));
    d.handleEvent(keyEvent(SDL_SCANCODE_K, true));
    d.handleEvent(keyEvent(SDL_SCANCODE_K, true, 1, true)); // key repeat: ignored
    d.handleEvent(keyEvent(SDL_SCANCODE_K, false));
    ASSERT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Done);
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::Key, 0, SDL_SCANCODE_K, 0 }));
    ASSERT_EQ(d.captured().modifiers.size(), 1u);
    EXPECT_EQ(d.captured().modifiers[0].code, SDL_SCANCODE_LCTRL);
    d.handleEvent(keyEvent(SDL_SCANCODE_LCTRL, false));
    // Escape cancels, unless told not to.
    d.beginCapture({});
    d.handleEvent(keyEvent(SDL_SCANCODE_ESCAPE, true));
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Cancelled);
    InputDevices::CaptureOptions keepEscape;
    keepEscape.escapeCancels = false;
    d.beginCapture(keepEscape);
    d.handleEvent(keyEvent(SDL_SCANCODE_ESCAPE, true));
    d.handleEvent(keyEvent(SDL_SCANCODE_ESCAPE, false));
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Done);
    EXPECT_EQ(d.captured().source.code, SDL_SCANCODE_ESCAPE);
    // A mouse button, and a wheel notch (down: the negative half).
    d.beginCapture({});
    d.handleEvent(mouseButton(SDL_BUTTON_X1, true));
    d.handleEvent(mouseButton(SDL_BUTTON_X1, false));
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::MouseButton, 0, SDL_BUTTON_X1, 0 }));
    d.beginCapture({});
    d.handleEvent(wheel(0.0f, -1.0f));
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::MouseWheel, 0, 0, -1 }));
    d.beginCapture({});
    d.handleEvent(wheel(2.0f, 0.0f));
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::MouseWheel, 0, 1, 1 }));
    // Mouse motion binds only for axis actions, after a real sweep.
    d.beginCapture({});
    d.handleEvent(mouseMotion(200.0f, 0.0f));
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Listening);
    d.cancelCapture();
    InputDevices::CaptureOptions axis;
    axis.allowMouseMotion = true;
    d.beginCapture(axis);
    d.handleEvent(mouseMotion(0.0f, -60.0f));
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Listening);
    d.handleEvent(mouseMotion(0.0f, -80.0f));
    ASSERT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Done);
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::MouseMotion, 0, 1, 0 })); // the whole axis
    d.shutdown();
}

TEST(InputDevices, AVirtualStickJoinsIsReadCapturedAndLeaves) {
    InputDevices d;
    d.init();
    VirtualStick stick(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 8, 3, 1, "test flight stick");
    ASSERT_NE(stick.id, 0u) << SDL_GetError();
    d.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_ADDED, stick.id));
    const InputDevices::Device* dev = bySdlId(d, stick.id);
    ASSERT_NE(dev, nullptr);
    const uint32_t ref = dev->ref;
    EXPECT_EQ(dev->kind, InputDevices::Kind::Joystick);
    EXPECT_EQ(dev->numButtons, 8);
    EXPECT_EQ(dev->numAxes, 3);
    EXPECT_EQ(dev->numHats, 1);
    // Its controls, by device and by "any joystick".
    stick.button(4, true);
    stick.axis(1, -1.0f);
    stick.hat(0, SDL_HAT_LEFT);
    pump(d);
    EXPECT_EQ(d.value({ SourceKind::JoyButton, ref, 4, 0 }, nullptr), 1.0f);
    EXPECT_EQ(d.value({ SourceKind::JoyButton, 0, 4, 0 }, nullptr), 1.0f);
    EXPECT_LT(d.value({ SourceKind::JoyAxis, ref, 1, 0 }, nullptr), -0.99f);
    EXPECT_GT(d.value({ SourceKind::JoyHat, ref, 0 * 4 + 3, 0 }, nullptr), 0.5f);
    // A real stick or pad plugged into the test machine can report the last movement itself
    // (a resting axis drifts), so only a machine with no real ones checks which device it was.
    bool realDevices = false;
    for (const InputDevices::Device& other : d.devices())
        if (other.connected && other.sdlId != 0 && !SDL_IsJoystickVirtual(other.sdlId)) realDevices = true;
    if (realDevices)
        EXPECT_NE(d.lastActive(), nullptr);
    else
        EXPECT_EQ(d.lastActive(), d.find(ref));
    // What the rebinding screen and prompts call them.
    EXPECT_EQ(d.describe({ SourceKind::JoyButton, 0, 4, 0 }), "Joystick Button 5");
    EXPECT_EQ(d.describe({ SourceKind::JoyAxis, 0, 1, -1 }), "Joystick Axis 2 -");
    EXPECT_EQ(d.describe({ SourceKind::JoyHat, 0, 3, 0 }), "Joystick Hat 1 Left");
    EXPECT_EQ(d.describe({ SourceKind::JoyButton, ref, 0, 0 }).rfind("test flight stick", 0), 0u);
    // Held when capture began: not captured until let go and pressed again.
    d.beginCapture({});
    pump(d);
    EXPECT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Listening);
    stick.button(4, false);
    stick.axis(1, 0.0f);
    stick.hat(0, SDL_HAT_CENTERED);
    pump(d);
    stick.button(2, true);
    pump(d);
    stick.button(2, false);
    pump(d);
    ASSERT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Done);
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::JoyButton, ref, 2, 0 }));
    // An axis pushed past the dead zone, from where it rested.
    d.beginCapture({});
    pump(d);
    stick.axis(0, 0.9f);
    pump(d);
    stick.axis(0, 0.0f);
    pump(d);
    ASSERT_EQ(d.captureStatus(), InputDevices::CaptureStatus::Done);
    EXPECT_EQ(d.captured().source, (InputSource{ SourceKind::JoyAxis, ref, 0, 1 }));
    // A name of the player's own, kept with the bindings.
    d.setAlias(ref, "Left stick");
    EXPECT_EQ(d.find(ref)->label(), "Left stick");
    const nlohmann::json saved = d.saveDevices();
    EXPECT_EQ(saved["aliases"].size(), 1u);
    d.setAlias(ref, "");
    EXPECT_EQ(d.find(ref)->alias, "");
    d.loadDevices(saved);
    EXPECT_EQ(d.find(ref)->alias, "Left stick");
    d.loadDevices(nlohmann::json::array()); // not an object: ignored
    // A virtual stick has no motors or LED.
    EXPECT_FALSE(d.rumble(ref, 1.0f, 1.0f, 50));
    EXPECT_FALSE(d.rumble(12345, 1.0f, 1.0f, 50)); // no such device
    EXPECT_FALSE(d.setLed(12345, glm::vec3(1.0f)));
    EXPECT_FALSE(d.rumbleTriggers(12345, 1.0f, 1.0f, 50));
    d.identify(ref); // does what it can, never fails
    // Unplugged: it reads nothing, but keeps its place (and bindings) for when it is back.
    stick.button(1, true);
    pump(d);
    d.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_REMOVED, stick.id));
    ASSERT_NE(d.find(ref), nullptr);
    EXPECT_FALSE(d.find(ref)->connected);
    EXPECT_EQ(d.value({ SourceKind::JoyButton, ref, 1, 0 }, nullptr), 0.0f);
    d.shutdown();
}

TEST(InputDevices, TwinSticksSwapIdentitiesAndSwapBack) {
    InputDevices d;
    d.init();
    VirtualStick a(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 2, 0, "twin stick");
    VirtualStick b(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 2, 0, "twin stick");
    ASSERT_NE(a.id, 0u);
    ASSERT_NE(b.id, 0u);
    d.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_ADDED, a.id));
    d.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_ADDED, b.id));
    const uint32_t refA = bySdlId(d, a.id)->ref, refB = bySdlId(d, b.id)->ref;
    ASSERT_NE(refA, refB);
    EXPECT_EQ(bySdlId(d, a.id)->duplicateCount, 2);
    d.swapIdentities(refA, refB);
    EXPECT_EQ(bySdlId(d, a.id)->ref, refB); // stick a now answers to b's bindings
    EXPECT_EQ(bySdlId(d, b.id)->ref, refA);
    EXPECT_EQ(d.saveDevices()["swapped"].size(), 2u);
    d.swapIdentities(refA, refB); // and back
    EXPECT_EQ(bySdlId(d, a.id)->ref, refA);
    EXPECT_TRUE(d.saveDevices()["swapped"].empty());
    d.swapIdentities(refA, 999); // no such device: nothing
    EXPECT_EQ(bySdlId(d, a.id)->ref, refA);
    d.shutdown();
}

TEST(InputDevices, ATapeRecordsPadChangesAndPlaysThemOnAStandIn) {
    InputDevices rec;
    rec.init();
    VirtualStick pad(SDL_JOYSTICK_TYPE_GAMEPAD, 15, 6, 1, "tape pad");
    ASSERT_NE(pad.id, 0u);
    rec.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_ADDED, pad.id));
    const uint32_t ref = bySdlId(rec, pad.id)->ref;
    pad.button(SDL_GAMEPAD_BUTTON_SOUTH, true);
    pad.axis(SDL_GAMEPAD_AXIS_LEFTX, 0.5f);
    pad.hat(0, SDL_HAT_UP);
    pump(rec);
    std::vector<SDL_Event> tape;
    rec.takeTapeEvents(tape);
    EXPECT_GE(tape.size(), 4u); // joy button, joy axis, hat, pad button, pad axis
    std::vector<SDL_Event> none;
    rec.takeTapeEvents(none);
    EXPECT_TRUE(none.empty()); // only changes
    rec.shutdown();

    // Playback on a machine without the pad: a stand-in with its identity reads the same.
    InputDevices play;
    play.init();
    play.setTapePlayback(true);
    EXPECT_TRUE(play.tapePlayback());
    for (const SDL_Event& e : tape) play.handleEvent(e);
    play.poll(); // leaves taped pads alone
    const InputDevices::Device* standIn = play.find(ref);
    ASSERT_NE(standIn, nullptr);
    EXPECT_EQ(standIn->name, "replay device");
    EXPECT_EQ(play.value({ SourceKind::GamepadButton, 0, SDL_GAMEPAD_BUTTON_SOUTH, 0 }, nullptr), 1.0f);
    EXPECT_NEAR(play.value({ SourceKind::GamepadAxis, ref, SDL_GAMEPAD_AXIS_LEFTX, 0 }, nullptr), 0.5f, 0.01f);
    // Ending playback clears what the tape set.
    play.setTapePlayback(false);
    EXPECT_EQ(play.value({ SourceKind::GamepadButton, 0, SDL_GAMEPAD_BUTTON_SOUTH, 0 }, nullptr), 0.0f);
    play.shutdown();
}

TEST(InputDevices, DescribeNamesEveryKindOfInput) {
    InputDevices d;
    d.init();
    EXPECT_EQ(d.describe({}), "(unbound)");
    EXPECT_EQ(d.describe({ SourceKind::Key, 0, SDL_SCANCODE_A, 0 }), "A");
    EXPECT_EQ(d.describe({ SourceKind::MouseButton, 0, 1, 0 }), "Mouse Left");
    EXPECT_EQ(d.describe({ SourceKind::MouseButton, 0, 9, 0 }), "Mouse Button 9");
    EXPECT_EQ(d.describe({ SourceKind::MouseWheel, 0, 0, 1 }), "Wheel Up");
    EXPECT_EQ(d.describe({ SourceKind::MouseWheel, 0, 1, -1 }), "Wheel Left");
    EXPECT_EQ(d.describe({ SourceKind::MouseMotion, 0, 1, 1 }), "Mouse Y +");
    EXPECT_EQ(d.describe({ SourceKind::GamepadAxis, 0, SDL_GAMEPAD_AXIS_LEFTY, -1 }).find("Up") != std::string::npos, true);
    EXPECT_EQ(d.describe({ SourceKind::GamepadAxis, 0, SDL_GAMEPAD_AXIS_RIGHTX, 1 }).find("Right") != std::string::npos, true);
    EXPECT_EQ(d.describe({ SourceKind::GamepadAxis, 0, 99, 0 }), "Pad Axis 99");
    EXPECT_EQ(d.describe({ SourceKind::GamepadButton, 0, 99, 0 }), "Pad Button 99");
    EXPECT_EQ(d.describe({ SourceKind::Gyro, 0, 1, 1 }), "Pad Gyro yaw +");
    EXPECT_EQ(d.describe({ SourceKind::Accel, 0, 2, -1 }), "Pad Tilt 2 -");
    EXPECT_EQ(d.describe({ SourceKind::TouchX, 0, 8, 0 }), "Pad Touchpad 2 X");
    EXPECT_EQ(d.describe({ SourceKind::TouchY, 0, 0, 0 }), "Pad Touchpad 1 Y");
    // Sensors and touchpads read 0 on a device without them.
    EXPECT_EQ(d.value({ SourceKind::Gyro, 0, 0, 0 }, nullptr), 0.0f);
    EXPECT_EQ(d.value({ SourceKind::TouchX, 0, 0, 0 }, nullptr), 0.0f);
    d.shutdown();
}

// PF6b: a slow controller must not hold up the frame. On soucouyant a
// replugged GameCube adapter made SDL_UpdateJoysticks take ~15 ms a call for
// about a minute, with SDL's joystick lock held the whole time. With the pad
// thread, the frame reads the thread's copy, so it doesn't wait for that lock.
// Here a helper thread holds the lock for 50 ms (standing in for the slow
// update) while the main thread polls.
TEST(InputDevices, ThePadThreadKeepsTheFrameFromWaitingOnASlowController) {
    khy::PadReader& reader = khy::PadReader::get();
    reader.setVirtualDirect(false); // read the virtual stick on the thread, like hardware
    struct Restore {
        khy::PadReader& r;
        ~Restore() { r.setVirtualDirect(true); }
    } restore{ reader };
    InputDevices d;
    InputDevices::Options options;
    options.padThread = InputDevices::Options::PadThread::On;
    d.init(options);
    ASSERT_TRUE(reader.running());
    VirtualStick stick(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 2, 0, "slow test stick");
    ASSERT_NE(stick.id, 0u) << SDL_GetError();
    d.handleEvent(joystickEvent(SDL_EVENT_JOYSTICK_ADDED, stick.id));
    const InputDevices::Device* dev = bySdlId(d, stick.id);
    ASSERT_NE(dev, nullptr);
    ASSERT_TRUE(reader.threaded());

    // Presses still arrive, read by the thread.
    stick.button(2, true);
    stick.axis(0, 1.0f);
    reader.waitForRead();
    d.poll();
    EXPECT_EQ(dev->buttons[2], 1);
    EXPECT_GT(dev->axes[0], 0.99f);

    // SDL's lock held for 50 ms by someone else: polling doesn't wait for it.
    std::atomic<bool> held{ false };
    std::thread slow([&] {
        SDL_LockJoysticks();
        held = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        SDL_UnlockJoysticks();
    });
    while (!held) std::this_thread::yield();
    double worstMs = 0.0;
    for (int i = 0; i < 10; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        d.poll();
        worstMs = std::max(worstMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    slow.join();
    EXPECT_LT(worstMs, 5.0) << "poll() waited on SDL's joystick lock";
    EXPECT_EQ(dev->buttons[2], 1); // last read's values stay meanwhile

    // Release is seen once SDL is free again.
    stick.button(2, false);
    reader.waitForRead();
    d.poll();
    EXPECT_EQ(dev->buttons[2], 0);
    d.shutdown();
    EXPECT_FALSE(reader.running());
}
