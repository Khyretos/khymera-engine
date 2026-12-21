#pragma once
// The "controller connected" card (Kees 2026-12-21): when a controller comes in (or goes) while a game runs, a lower
// third in the bottom right corner says what it is: a title for its kind ("PlayStation controller", "Racing wheel"),
// the name the system gives it, its number and USB ids in smaller letters, and a picture of that kind of controller.
// Every kind is welcome: pads, flight sticks, wheels, arcade sticks; nothing here decides what may play.
// Pure logic (no SDL, no UI), unit-tested in tests/test_controller_notice.cpp; GameShellModule shows the cards
// (docs/INPUT.md "Controller connected card"), a game may restyle or switch it off (settings: controls.controllerNotice).
#include "khy/InputDevices.h"

#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace khy {

// What one card says.
struct ControllerCard {
    std::string family;     // "playstation", "xbox", "switch", "gamecube", "steamdeck", "steamcontroller", "pad", "wheel", "flightstick",
                            // "throttle", "arcadestick", "guitar", "drumkit", "dancepad", "joystick"
    std::string title;      // "PlayStation controller", "Racing wheel", ...
    std::string name;       // the system's name for it ("DualSense Wireless Controller")
    std::string id;         // "Controller 2 · 054C:0CE6" (its number among the connected controllers, USB vendor:product)
    std::string icon;       // a picture (from the runtime folder, "/assets/prompts/kenney/devices/..."); "" = a drawn shape
    bool connected = true;  // false: the card says it went
    uint32_t ref = 0;       // InputDevices::Device::ref
};

// The family of a controller (see ControllerCard::family).
std::string controllerFamily(const InputDevices::Device& d);
// The card for device `d`, the `number`th connected controller (from 1).
ControllerCard controllerCard(const InputDevices::Device& d, int number);
// The default picture for a family (Kenney's CC0 Input Prompts: assets/prompts/kenney/devices, a path from the runtime
// folder); "" when the pack has none (a wheel, a guitar: the card draws a plain shape).
std::string defaultControllerIcon(const std::string& family);
// The picture for device `d` of `family`: its model's own where SDL tells the model (PS4, Xbox 360, Joy-Cons, the 2015
// Steam Controller), else the family's.
std::string controllerIcon(const InputDevices::Device& d, const std::string& family);

// Turns the list of connected controllers into cards, one at a time in the order they came.
class ControllerNotice {
public:
    // When a card shows, and for how long.
    struct Options {
        bool enabled = true;      // EngineSettings controls.controllerNotice
        bool atStart = false;     // also a card for each controller already in when the game starts
        bool goneCards = true;    // a card when a controller goes
        float seconds = 4.0f;     // how long a card stays (it slides in and out within it)
        bool virtualToo = false;  // also SDL's virtual test pads (KHY_VIRTUAL_INPUT; for test runs and films)
    };
    // This game's choices; read on every update().
    Options options;
    // A game's own picture per family (replaces the default; "" hides the picture for that family).
    std::map<std::string, std::string> icons;

    // Once a frame: the controllers (gamepads and joysticks) that came or went since the last call become cards. The
    // first call only notes what is there (unless options.atStart).
    void update(const std::vector<InputDevices::Device>& devices, double now);
    // The card on screen at `now`, or nullptr; `shown` 0..1..0 over its time (for the slide).
    const ControllerCard* current(double now, float* shown = nullptr) const;
    // Cards still to show after the current one.
    size_t waiting() const { return m_queue.size() > 0 ? m_queue.size() - 1 : 0; }
    // Forgets what was seen (a game that turns the cards back on does not get one for every controller).
    void reset() { m_seen.clear(); m_started = false; m_queue.clear(); }

private:
    // A card in the queue, and when it came on screen (below 0: still waiting).
    struct Shown { ControllerCard card; double from = -1.0; };
    std::set<uint32_t> m_seen;
    bool m_started = false;
    mutable std::deque<Shown> m_queue;
};

} // namespace khy
