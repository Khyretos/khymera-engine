// The window system's raw events as the engine's loop looks at them (kke/RawEvent.h).
#include "kke/RawEvent.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>

namespace kke {

void PressTracker::note(const SDL_Event& e) {
    if (e.type == SDL_EVENT_FINGER_DOWN) m_fingers.push_back(static_cast<uint64_t>(e.tfinger.fingerID));
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) m_mouse = true;
    else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) m_keys.push_back(e.key.key);
}

bool PressTracker::leftover(const SDL_Event& e) {
    if (m_fingers.empty() && !m_mouse && m_keys.empty()) return false;
    switch (e.type) {
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        const auto it = std::find(m_fingers.begin(), m_fingers.end(), static_cast<uint64_t>(e.tfinger.fingerID));
        if (it == m_fingers.end()) return false;
        if (e.type != SDL_EVENT_FINGER_MOTION) m_fingers.erase(it);
        return true;
    }
    case SDL_EVENT_MOUSE_MOTION: return m_mouse && (e.motion.state != 0);
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (!m_mouse) return false;
        m_mouse = false;
        return true;
    case SDL_EVENT_KEY_UP: {
        const auto it = std::find(m_keys.begin(), m_keys.end(), e.key.key);
        if (it == m_keys.end()) return false;
        m_keys.erase(it);
        return true;
    }
    default: return false;
    }
}

bool PressTracker::beginsPress(const SDL_Event& e) {
    return (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_FINGER_DOWN;
}

std::string rawEventKind(uint32_t type) {
    const char* family = type >= SDL_EVENT_USER                ? "user"
                         : type >= SDL_EVENT_CAMERA_DEVICE_ADDED ? "camera"
                         : type >= SDL_EVENT_PEN_PROXIMITY_IN   ? "pen"
                         : type >= SDL_EVENT_SENSOR_UPDATE      ? "sensor"
                         : type >= SDL_EVENT_AUDIO_DEVICE_ADDED ? "audio"
                         : type >= SDL_EVENT_DROP_FILE          ? "drop"
                         : type >= SDL_EVENT_CLIPBOARD_UPDATE   ? "clipboard"
                         : type >= SDL_EVENT_FINGER_DOWN        ? "touch"
                         : type >= SDL_EVENT_GAMEPAD_AXIS_MOTION ? "gamepad"
                         : type >= SDL_EVENT_JOYSTICK_AXIS_MOTION ? "joystick"
                         : type >= SDL_EVENT_MOUSE_MOTION       ? "mouse"
                         : type >= SDL_EVENT_KEY_DOWN           ? "keyboard"
                         : type >= SDL_EVENT_WINDOW_FIRST       ? "window"
                         : type >= SDL_EVENT_DISPLAY_FIRST      ? "display"
                                                                : "app";
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s event 0x%x", family, static_cast<unsigned>(type));
    return buf;
}

std::string rawEventBenchNote(const SDL_Event& e) {
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) return "window lost focus";
    if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED) return "window got focus back";
    if (e.type == SDL_EVENT_WINDOW_MINIMIZED) return "window minimized";
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) return "window resized to " + std::to_string(e.window.data1) + "x" + std::to_string(e.window.data2);
    return {};
}

} // namespace kke
