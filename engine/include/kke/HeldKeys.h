#pragma once

// Which keys are held, from the key events themselves. The window's own keyboard state only follows the keyboard of a
// focused window: keys played back from an input tape (KKE_INPUT_PLAYBACK pushes events) never reach it, and a
// window run silently never has focus. Code that moves while a key is held reads both: held(key) || the window's state.

#include <bitset>

union SDL_Event; // the engine's own side only: a game never sees it

namespace kke {

// Remembers which keys are held, from the key events.
class HeldKeys {
public:
    // Feeds an event in.
    void onEvent(const SDL_Event& e);
    // True when the key is held. `key` is a kke::Key (SDL's scancode numbers).
    bool held(int key) const { return key > 0 && key < keyCount && m_down.test(static_cast<size_t>(key)); }
    // Forgets all keys.
    void clear() { m_down.reset(); }

private:
    static constexpr int keyCount = 512;
    std::bitset<keyCount> m_down;
};

} // namespace kke
