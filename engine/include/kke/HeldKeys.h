#pragma once

// Which keys are held, from the key events themselves. SDL_GetKeyboardState only follows the keyboard of a
// focused window: keys played back from an input tape (KKE_INPUT_PLAYBACK pushes events) never reach it, and a
// window run silently never has focus. Code that moves while a key is held reads both: held(sc) || SDL's state.

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>
#include <bitset>
#include <cstddef>

namespace kke {

// Remembers which keys are held, from the key events.
class HeldKeys {
// Feeds an event in.
public:
    void onEvent(const SDL_Event& e) {
        switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (e.key.scancode > SDL_SCANCODE_UNKNOWN && e.key.scancode < SDL_SCANCODE_COUNT)
                m_down.set(static_cast<size_t>(e.key.scancode), e.type == SDL_EVENT_KEY_DOWN);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: m_down.reset(); break; // the key-ups go to some other window
        default: break;
        }
    }
    // True when the key is held.
    bool held(SDL_Scancode sc) const { return sc > SDL_SCANCODE_UNKNOWN && sc < SDL_SCANCODE_COUNT && m_down.test(static_cast<size_t>(sc)); }
    // Forgets all keys.
    void clear() { m_down.reset(); }

private:
    std::bitset<SDL_SCANCODE_COUNT> m_down;
};

} // namespace kke
