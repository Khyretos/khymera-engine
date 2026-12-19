#pragma once

// The game UI's tree (khy/UiAccess.h) handed to the platform's accessibility
// API through AccessKit (MIT/Apache-2.0, built from source with cargo when
// KHY_ENABLE_ACCESSKIT is on): AT-SPI on Linux (Orca), UI Automation on
// Windows (Narrator, NVDA, JAWS), NSAccessibility on macOS (VoiceOver). A
// screen reader then reads the focused control itself and can move focus,
// press buttons, tick boxes and move sliders. Without AccessKit every call
// here does nothing and available() is false.

#include "khy/UiAccess.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class Window;
}

namespace khy::ui {

// Hands the game UI's tree to the platform's accessibility service.
class AccessKitBridge {
// Something a screen reader asked for.
public:
    // What a screen reader asked for; done on the main thread (takeActions).
    struct Action {
        // What was asked: focus, click, increment, decrement or set a value.
        enum Kind : uint8_t { Focus, Click, Increment, Decrement, SetValue } kind = Focus;
        uint64_t target = 0;
        std::string text; // SetValue on a text field
        double number = 0; // SetValue on a slider
        bool hasNumber = false;
    };

    AccessKitBridge();
    ~AccessKitBridge();
    AccessKitBridge(const AccessKitBridge&) = delete;
    AccessKitBridge& operator=(const AccessKitBridge&) = delete;

    // Whether this build has AccessKit.
    static bool available();

    // Attaches to the window. False when there is no AccessKit, no window, or it failed.
    bool start(const Window* window);
    void stop(); // lets the window go (nothing if not started)
    [[nodiscard]] bool started() const; // attached (false always without AccessKit)
    // A screen reader (or another assistive tool) has asked for the tree.
    bool active() const;

    // The tree as it is now: sends what changed when a screen reader listens.
    void publish(const AccessTree& tree);
    // Text a screen reader says without moving focus (a live region:
    // captions, "Saved"). `interrupt` makes it assertive.
    void announce(const std::string& text, bool interrupt);
    // Window moved, resized, or gained or lost focus (Linux needs telling).
    void windowChanged(const Window* window);
    void windowFocus(bool focused); // the window gained or lost the focus (logged; Linux and macOS are told)

    // Takes the requests and clears them.
    std::vector<Action> takeActions();

    struct State;

private:
    std::unique_ptr<State> m_state;
};

} // namespace khy::ui
