#pragma once

#include <SDL3/SDL.h>
#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace khy {

// Reads every open joystick and gamepad on a thread of its own, so a slow
// controller can't hold up a frame (PF6b, docs/INPUT.md "The pad thread").
//
// SDL_UpdateJoysticks() reads the devices and looks for new ones. Most of
// the time it takes microseconds, but for about a minute after a USB
// device changes it can take ~15 ms a call: on soucouyant, with a
// GameCube adapter replugged, sandbox and tennis_singles each had ~20
// frames of 14-16 ms in the "events" stage, all of it in that call. SDL
// holds its joystick lock for the whole call, and every SDL_GetJoystick*
// read takes the same lock, so reading on the main thread would only move
// the wait. The thread therefore does both: it updates SDL, then copies
// each tracked device's controls into a State under its own short lock.
// The game reads the copy (read()), never SDL's lock.
// See direct() for virtual joysticks.
//
// Rumble and LEDs go through it too (they take SDL's lock as well): the
// call queues the request and the thread sends it after the next update.
//
// One per process (SDL has one joystick lock). InputDevices starts it once
// SDL's joystick subsystem is up and stops it before closing the devices.
// Window::pollEvents leaves SDL_UpdateJoysticks to it while it runs.
// On by default on Linux desktops (where it was measured); KHY_PAD_THREAD=0
// reads on the main thread as before (A/B), =1 turns it on elsewhere.
// KHY_PAD_HZ sets how often it reads (default 500, so a press is at most
// 2 ms old when the frame starts).
class PadReader {
public:
    struct Finger {
        bool down = false;
        float x = 0.0f, y = 0.0f, pressure = 0.0f;
    };
    // One device's controls as of the last read (raw SDL values).
    struct State {
        std::vector<uint8_t> buttons, hats;
        std::vector<Sint16> axes;
        std::array<uint8_t, SDL_GAMEPAD_BUTTON_COUNT> padButtons{};
        std::array<Sint16, SDL_GAMEPAD_AXIS_COUNT> padAxes{};
        bool gyroValid = false, accelValid = false;
        glm::vec3 gyro{ 0.0f }, accel{ 0.0f }; // rad/s, m/s^2 (SDL's units)
        std::vector<std::vector<Finger>> touch;
        uint64_t reads = 0; // how many times the thread has read it
    };
    // What to read from a device (its counts, as opened).
    struct Track {
        SDL_JoystickID id = 0;
        SDL_Joystick* joystick = nullptr;
        SDL_Gamepad* gamepad = nullptr; // null for a plain joystick
        int buttons = 0, axes = 0, hats = 0;
        bool gyro = false, accel = false;
        std::vector<int> touchFingers; // per touchpad
        bool isVirtual = false;        // SDL's virtual joystick (tests, recordings, KHY_VIRTUAL_INPUT)
    };
    // Its own timing, for the Performance panel and the benchmark.
    struct Stats {
        double lastUpdateMs = 0.0, maxUpdateMs = 0.0; // SDL_UpdateJoysticks
        uint64_t updates = 0;
    };

    // The pad reader.
    static PadReader& get();
    // Whether this platform and KHY_PAD_THREAD want the thread.
    static bool wanted();

    // Starts the thread (counted: one start per stop). Call with SDL's
    // joystick subsystem up.
    void start();
    void stop();
    bool running() const { return m_running.load(std::memory_order_acquire); }
    // While a virtual joystick is tracked (dev tools, tests, recordings),
    // the thread stands aside and everything runs on the main thread as it
    // did before: a pad script's press then lands on the same frame every
    // run (determinism), not up to 2 ms later. InputDevices reads SDL
    // directly and Window::pollEvents updates SDL itself while direct().
    bool direct() const { return m_virtualDirect.load(std::memory_order_acquire) && m_virtual.load(std::memory_order_acquire) > 0; }
    // Tests only: read virtual pads on the thread too (the lock-hold test).
    void setVirtualDirect(bool on) { m_virtualDirect.store(on, std::memory_order_release); }
    // Whether the frame reads the copies (running and not direct).
    bool threaded() const { return running() && !direct(); }

    // Begin and end reading a device. untrack() waits for a read in
    // progress, so the handles can be closed right after it.
    void track(Track t);
    void untrack(SDL_JoystickID id);
    // Copies the device's controls; false when it isn't tracked or hasn't
    // been read yet.
    bool read(SDL_JoystickID id, State& out) const;
    // Waits until the thread has read every device at least once more
    // (tests, and the first frame after a device opens).
    void waitForRead();

    // Queued for the thread; false when the device isn't tracked.
    bool rumble(SDL_JoystickID id, Uint16 low, Uint16 high, Uint32 ms);
    bool rumbleTriggers(SDL_JoystickID id, Uint16 left, Uint16 right, Uint32 ms);
    bool setLed(SDL_JoystickID id, Uint8 r, Uint8 g, Uint8 b);

    // The counts.
    Stats stats() const;

    PadReader(const PadReader&) = delete;
    PadReader& operator=(const PadReader&) = delete;

private:
    PadReader() = default;
    ~PadReader();
    void loop();
    void readAll(); // with m_trackLock held

    struct Entry {
        Track track;
        State state;
    };
    enum class Cmd : uint8_t { Rumble, RumbleTriggers, Led };
    struct Command {
        SDL_JoystickID id = 0;
        Cmd cmd = Cmd::Rumble;
        Uint16 a = 0, b = 0;
        Uint32 ms = 0;
        Uint8 r = 0, g = 0, bl = 0;
    };
    bool queue(const Command& c);

    // Two locks, so the game's read() never waits for SDL: m_trackLock
    // guards what is read (the handles, the queued commands) and is held by
    // the thread while it reads the devices; m_stateLock guards the copies
    // the game reads and is only held to copy them.
    std::mutex m_trackLock;
    std::vector<Entry> m_entries;
    std::vector<Command> m_commands;
    mutable std::mutex m_stateLock;
    std::condition_variable m_readDone;
    std::vector<std::pair<SDL_JoystickID, State>> m_published;
    uint64_t m_passes = 0;
    Stats m_stats;
    std::thread m_thread;
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_stop{ false };
    std::atomic<int> m_virtual{ 0 };
    std::atomic<bool> m_virtualDirect{ true };
    int m_starts = 0;
    std::mutex m_startLock;
};

} // namespace khy
