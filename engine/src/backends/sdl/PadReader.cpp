#include "PadReader.h"
#include "khy/Parse.h"

#include "khy/Log.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <SDL3/SDL.h>

namespace khy {

PadReader& PadReader::get() {
    static PadReader r;
    return r;
}

PadReader::~PadReader() {
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
}

bool PadReader::wanted() {
    if (const char* v = SDL_getenv("KHY_PAD_THREAD"); v && *v) return std::strcmp(v, "0") != 0;
#if defined(SDL_PLATFORM_LINUX) && !defined(SDL_PLATFORM_ANDROID)
    return true;
#else
    // Not measured there yet (Windows: SDL's HIDAPI device-change messages
    // go to the thread that made its hidden window; macOS/iOS deliver pads on
    // the main run loop; the web and Android on the browser's/Java's
    // thread): SDL's own update stays where it was. KHY_PAD_THREAD=1 to try.
    return false;
#endif
}

void PadReader::start() {
    std::lock_guard<std::mutex> g(m_startLock);
    if (m_starts++ > 0) return;
    // Pads are read by this thread from now on, not inside SDL_PumpEvents.
    SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0");
    m_stop = false;
    m_running.store(true, std::memory_order_release);
    m_thread = std::thread([this] { loop(); });
    log::get("Input")->info("pads read on their own thread (KHY_PAD_THREAD=0 reads them on the main thread)");
}

void PadReader::stop() {
    std::thread t;
    {
        std::lock_guard<std::mutex> g(m_startLock);
        if (m_starts == 0 || --m_starts > 0) return;
        m_stop = true;
        t = std::move(m_thread);
    }
    if (t.joinable()) t.join();
    m_running.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> g(m_trackLock);
        m_entries.clear();
        m_commands.clear();
        m_virtual = 0;
    }
    std::lock_guard<std::mutex> g(m_stateLock);
    m_published.clear();
    m_readDone.notify_all();
}

void PadReader::track(Track t) {
    std::lock_guard<std::mutex> g(m_trackLock);
    for (Entry& e : m_entries)
        if (e.track.id == t.id) {
            m_virtual += (t.isVirtual ? 1 : 0) - (e.track.isVirtual ? 1 : 0);
            e.track = std::move(t);
            return;
        }
    if (t.isVirtual) ++m_virtual;
    Entry e;
    e.track = std::move(t);
    m_entries.push_back(std::move(e));
}

void PadReader::untrack(SDL_JoystickID id) {
    {
        std::lock_guard<std::mutex> g(m_trackLock); // a read in progress holds it
        for (const Entry& e : m_entries)
            if (e.track.id == id && e.track.isVirtual) --m_virtual;
        m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [id](const Entry& e) { return e.track.id == id; }), m_entries.end());
        m_commands.erase(std::remove_if(m_commands.begin(), m_commands.end(), [id](const Command& c) { return c.id == id; }), m_commands.end());
    }
    std::lock_guard<std::mutex> g(m_stateLock);
    m_published.erase(std::remove_if(m_published.begin(), m_published.end(), [id](const auto& p) { return p.first == id; }), m_published.end());
}

bool PadReader::read(SDL_JoystickID id, State& out) const {
    std::lock_guard<std::mutex> g(m_stateLock);
    for (const auto& [pid, state] : m_published)
        if (pid == id) {
            out = state;
            return true;
        }
    return false;
}

void PadReader::waitForRead() {
    std::unique_lock<std::mutex> g(m_stateLock);
    if (!running()) return;
    const uint64_t target = m_passes + 2; // the pass running now may have started before the caller's change
    m_readDone.wait_for(g, std::chrono::seconds(1), [&] { return m_passes >= target || m_stop.load(); });
}

bool PadReader::queue(const Command& c) {
    std::lock_guard<std::mutex> g(m_trackLock);
    const bool known = std::any_of(m_entries.begin(), m_entries.end(), [&](const Entry& e) { return e.track.id == c.id; });
    if (!known) return false;
    // A newer request of the same kind replaces one not sent yet.
    for (Command& q : m_commands)
        if (q.id == c.id && q.cmd == c.cmd) {
            q = c;
            return true;
        }
    m_commands.push_back(c);
    return true;
}

bool PadReader::rumble(SDL_JoystickID id, Uint16 low, Uint16 high, Uint32 ms) {
    Command c;
    c.id = id;
    c.cmd = Cmd::Rumble;
    c.a = low;
    c.b = high;
    c.ms = ms;
    return queue(c);
}

bool PadReader::rumbleTriggers(SDL_JoystickID id, Uint16 left, Uint16 right, Uint32 ms) {
    Command c;
    c.id = id;
    c.cmd = Cmd::RumbleTriggers;
    c.a = left;
    c.b = right;
    c.ms = ms;
    return queue(c);
}

bool PadReader::setLed(SDL_JoystickID id, Uint8 r, Uint8 g, Uint8 b) {
    Command c;
    c.id = id;
    c.cmd = Cmd::Led;
    c.r = r;
    c.g = g;
    c.bl = b;
    return queue(c);
}

PadReader::Stats PadReader::stats() const {
    std::lock_guard<std::mutex> g(m_stateLock);
    return m_stats;
}

void PadReader::readAll() {
    for (Entry& e : m_entries) {
        const Track& t = e.track;
        State& s = e.state;
        if (!t.joystick) continue;
        s.buttons.resize(static_cast<size_t>(t.buttons));
        s.axes.resize(static_cast<size_t>(t.axes));
        s.hats.resize(static_cast<size_t>(t.hats));
        for (int i = 0; i < t.buttons; ++i) s.buttons[static_cast<size_t>(i)] = SDL_GetJoystickButton(t.joystick, i) ? 1 : 0;
        for (int i = 0; i < t.axes; ++i) s.axes[static_cast<size_t>(i)] = SDL_GetJoystickAxis(t.joystick, i);
        for (int i = 0; i < t.hats; ++i) s.hats[static_cast<size_t>(i)] = SDL_GetJoystickHat(t.joystick, i);
        if (t.gamepad) {
            for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
                s.padButtons[static_cast<size_t>(b)] = SDL_GetGamepadButton(t.gamepad, static_cast<SDL_GamepadButton>(b)) ? 1 : 0;
            for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) s.padAxes[static_cast<size_t>(a)] = SDL_GetGamepadAxis(t.gamepad, static_cast<SDL_GamepadAxis>(a));
            float data[3];
            s.gyroValid = t.gyro && SDL_GetGamepadSensorData(t.gamepad, SDL_SENSOR_GYRO, data, 3);
            if (s.gyroValid) s.gyro = glm::vec3(data[0], data[1], data[2]);
            s.accelValid = t.accel && SDL_GetGamepadSensorData(t.gamepad, SDL_SENSOR_ACCEL, data, 3);
            if (s.accelValid) s.accel = glm::vec3(data[0], data[1], data[2]);
            s.touch.resize(t.touchFingers.size());
            for (size_t tp = 0; tp < t.touchFingers.size(); ++tp) {
                s.touch[tp].resize(static_cast<size_t>(std::max(0, t.touchFingers[tp])));
                for (size_t f = 0; f < s.touch[tp].size(); ++f) {
                    Finger& fi = s.touch[tp][f];
                    bool down = false;
                    SDL_GetGamepadTouchpadFinger(t.gamepad, static_cast<int>(tp), static_cast<int>(f), &down, &fi.x, &fi.y, &fi.pressure);
                    fi.down = down;
                }
            }
        }
        ++s.reads;
    }
}

void PadReader::loop() {
    double hz = 500.0;
    if (const char* v = SDL_getenv("KHY_PAD_HZ"); v && *v) hz = std::clamp(khy::toDouble(v), 30.0, 4000.0);
    const auto period = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(1.0 / hz));
    auto next = std::chrono::steady_clock::now();
    std::vector<Command> commands;
    while (!m_stop.load()) {
        if (direct()) { // the main thread updates and reads (see direct())
            {
                std::lock_guard<std::mutex> g(m_stateLock);
                ++m_passes;
            }
            m_readDone.notify_all();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            next = std::chrono::steady_clock::now();
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        SDL_UpdateJoysticks(); // the slow part, when it is slow: no lock of ours held
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        {
            std::lock_guard<std::mutex> g(m_trackLock);
            readAll();
            // Rumble and LEDs, with the handles still tracked (untrack takes this lock).
            commands.swap(m_commands);
            for (const Command& c : commands)
                for (const Entry& e : m_entries) {
                    if (e.track.id != c.id || !e.track.joystick) continue;
                    if (c.cmd == Cmd::Rumble) SDL_RumbleJoystick(e.track.joystick, c.a, c.b, c.ms);
                    else if (c.cmd == Cmd::RumbleTriggers) SDL_RumbleJoystickTriggers(e.track.joystick, c.a, c.b, c.ms);
                    else SDL_SetJoystickLED(e.track.joystick, c.r, c.g, c.bl);
                }
            commands.clear();
            // Publish: only this copy is under the lock the game reads with.
            std::lock_guard<std::mutex> p(m_stateLock);
            m_published.resize(m_entries.size());
            for (size_t i = 0; i < m_entries.size(); ++i) {
                m_published[i].first = m_entries[i].track.id;
                m_published[i].second = m_entries[i].state;
            }
            m_stats.lastUpdateMs = ms;
            m_stats.maxUpdateMs = std::max(m_stats.maxUpdateMs, ms);
            ++m_stats.updates;
            ++m_passes;
        }
        m_readDone.notify_all();
        next += period;
        // determinism: ok (paces the pad thread's reads; what it read reaches the game through the tick's input)
        const auto now = std::chrono::steady_clock::now();
        if (next < now) next = now; // a slow update: no burst of catch-up reads
        std::this_thread::sleep_until(next);
    }
}

} // namespace khy
