# khy/AccessKitBridge.h

The game UI's tree (khy/UiAccess.h) handed to the platform's accessibility API through AccessKit (MIT/Apache-2.0, built from source with cargo when KHY_ENABLE_ACCESSKIT is on): AT-SPI on Linux (Orca), UI Automation on Windows (Narrator, NVDA, JAWS), NSAccessibility on macOS (VoiceOver). A screen reader then reads the focused control itself and can move focus, press buttons, tick boxes and move sliders. Without AccessKit every call here does nothing and available() is false.

- `class AccessKitBridge`: Hands the game UI's tree to the platform's accessibility service.
- `struct Action`: Something a screen reader asked for.
- `enum Kind : uint8_t`: What was asked: focus, click, increment, decrement or set a value.
- `static bool available()`: Whether this build has AccessKit.
- `bool start(const Window* window)`: Attaches to the window. False when there is no AccessKit, no window, or it failed.
- `void stop()`: lets the window go (nothing if not started)
- `[[nodiscard]] bool started() const`: attached (false always without AccessKit)
- `bool active() const`: A screen reader (or another assistive tool) has asked for the tree.
- `void publish(const AccessTree& tree)`: The tree as it is now: sends what changed when a screen reader listens.
- `void announce(const std::string& text, bool interrupt)`: Text a screen reader says without moving focus (a live region: captions, "Saved"). `interrupt` makes it assertive.
- `void windowChanged(const Window* window)`: Window moved, resized, or gained or lost focus (Linux needs telling).
- `void windowFocus(bool focused)`: the window gained or lost the focus (logged; Linux and macOS are told)
- `std::vector<Action> takeActions()`: Takes the requests and clears them.
