# khy/modules/CalloutModule.h

The pickup callout (docs/CALLOUT.md): a thing you can grab, use or pick up gets a dot on its middle, a thin straight line from the dot to a small label beside the crosshair, and in the label its name, its condition ("26%") and the button with what it does ("F GRAB"). Our own look: a dark panel, an orange edge, the key as a cap.

- `struct Callout`: What one callout says and where it points.
- `class CalloutModule : public Module`: The pickup callout: dot, line and label for what you can grab.
- `struct Settings`: How it looks, every number tunable (Lua callout.look{...}).
- `void show(const std::string& key, const Callout& callout)`: Shows (or refreshes) the callout under `key`; it goes when not refreshed for `hold` seconds.
- `void hide(const std::string& key)`: Takes it away at once.
- `Settings& settings()`: The settings, to change.
- `size_t count() const`: How many callouts show now.
- `const std::string& plain() const`: What shows now as plain text ("F  GRAB  Supply crate 26%"), "" when none: checks and logs read it.
- `const CalloutLayout* layout() const`: The layout of the first one shown now (checks read it), or null.
