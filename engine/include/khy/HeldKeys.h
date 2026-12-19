#pragma once

// Which keys are held, from the key events themselves. The window's own keyboard state only follows the keyboard of a
// focused window: keys played back from an input tape (KHY_INPUT_PLAYBACK pushes events) never reach it, and a
// window run silently never has focus. Code that moves while a key is held reads both: held(key) || the window's state.

#include "khy/InputEvent.h"
#include "khy/InputKeys.h"

#include <bitset>

namespace khy {

// Remembers which keys are held, from the key events.
class HeldKeys {
public:
    // Feeds an event in.
    void onEvent(const InputEvent& e);
    // True when the key is held. `key` is a khy::Key (a keyboard position number).
    bool held(int key) const { return key > 0 && key < keyCount && m_down.test(static_cast<size_t>(key)); }
    bool held(Key key) const { return held(static_cast<int>(key)); } // the same for a Key
    // Forgets all keys.
    void clear() { m_down.reset(); }

private:
    static constexpr int keyCount = 512;
    std::bitset<keyCount> m_down;
};

} // namespace khy
