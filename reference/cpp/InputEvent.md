# khy/InputEvent.h

What a game hears from the player: one small struct, no library types (task 158-21). A module overrides Module::onInput(const InputEvent&) and switches on `type`. Names follow SDL's, minus the prefix, so what you know from SDL carries over. Keys, pad buttons and so on are the enums of khy/InputKeys.h.

- `enum class EventType : uint8_t`: The kinds of input event: quit, key, text, mouse, pad, touch and so on.
- `enum class Mod : uint16_t`: Held modifier keys, as bit flags: `if (e.mods & Mod::Ctrl)`.
- `constexpr uint16_t heldMods(uint16_t mods)`: The modifier keys held down (Shift, Ctrl, Alt, Super), without Caps Lock and Num Lock: those are states that stay on, so "no modifier held" must not count them (Kees 2026-11-29: W and E did nothing in the editor with Num Lock on).
- `struct InputEvent`: One input event: its type, modifiers and values.
- `bool toInputEvent(const SDL_Event& source, InputEvent& out)`: Engine side: false when the event is one a game doesn't get (a mouse hover over another window ...).
