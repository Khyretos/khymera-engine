# khy/HeldKeys.h

Which keys are held, from the key events themselves. The window's own keyboard state only follows the keyboard of a focused window: keys played back from an input tape (KHY_INPUT_PLAYBACK pushes events) never reach it, and a window run silently never has focus. Code that moves while a key is held reads both: held(key) || the window's state.

- `class HeldKeys`: Remembers which keys are held, from the key events.
- `void onEvent(const InputEvent& e)`: Feeds an event in.
- `bool held(int key) const`: True when the key is held. `key` is a khy::Key (a keyboard position number).
- `bool held(Key key) const`: the same for a Key
- `void clear()`: Forgets all keys.
