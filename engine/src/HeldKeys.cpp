#include "kke/HeldKeys.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_scancode.h>

namespace kke {

static_assert(SDL_SCANCODE_COUNT <= 512, "HeldKeys::keyCount is too small for SDL's scancodes");

void HeldKeys::onEvent(const SDL_Event& e) {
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

} // namespace kke
