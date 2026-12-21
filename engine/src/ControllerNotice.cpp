#include "khy/ControllerNotice.h"

#include "khy/ButtonPrompts.h"

#include <algorithm>
#include <cstdio>

namespace khy {

namespace {

bool noticeIsController(const InputDevices::Device& d) {
    return d.kind == InputDevices::Kind::Gamepad || d.kind == InputDevices::Kind::Joystick;
}

} // namespace

std::string controllerFamily(const InputDevices::Device& d) {
    if (d.kind == InputDevices::Kind::Joystick) {
        // InputDevices names a joystick by what SDL says it is (SDL_GetJoystickTypeForID).
        static const std::pair<const char*, const char*> kinds[] = {
            { "wheel", "wheel" }, { "flight stick", "flightstick" }, { "throttle", "throttle" }, { "arcade stick", "arcadestick" },
            { "guitar", "guitar" }, { "drum kit", "drumkit" }, { "dance pad", "dancepad" }, { "arcade pad", "pad" },
        };
        for (const auto& [name, family] : kinds)
            if (d.typeName == name) return family;
        return "joystick";
    }
    switch (promptStyleForPad(d.padType, d.vendor, d.product)) {
    case PromptStyle::PlayStation: return "playstation";
    case PromptStyle::Switch: return "switch";
    case PromptStyle::SteamDeck: return "steamdeck";
    case PromptStyle::SteamController: return "steamcontroller";
    default: break;
    }
    // SDL_GamepadType: 2 XBOX360, 3 XBOXONE; anything else unnamed is a plain pad (promptStyleForPad draws it as Xbox).
    if (d.padType == 2 || d.padType == 3 || d.vendor == 0x045e) return "xbox";
    return "pad";
}

std::string defaultControllerIcon(const std::string& family) {
    static const std::map<std::string, std::string> icons = {
        { "playstation", "ps5/PS5_Diagram_Simple.png" },
        { "xbox", "xbox_series/XboxSeriesX_Diagram_Simple.png" },
        { "switch", "switch/Switch_Controllers.png" },
        { "steamdeck", "steam_deck/SteamDeck_Dots.png" },
        { "steamcontroller", "others/steam/Steam_System.png" },
        // A plain pad, a wheel and the rest have no picture: the card draws a plain shape for them (game_shell.rml
        // .ctl-shape), so no brand stands in for a controller that isn't one.
        { "flightstick", "others/steam/Steam_Stick.png" },
        { "throttle", "others/steam/Steam_Stick.png" },
        { "arcadestick", "others/steam/Steam_Stick.png" },
        { "joystick", "others/steam/Steam_Stick.png" },
        { "gone", "others/Controller_Disconnected.png" },
    };
    const auto it = icons.find(family);
    return it == icons.end() ? std::string() : it->second;
}

ControllerCard controllerCard(const InputDevices::Device& d, int number) {
    static const std::map<std::string, std::string> titles = {
        { "playstation", "PlayStation controller" }, { "xbox", "Xbox controller" }, { "switch", "Nintendo Switch controller" },
        { "steamdeck", "Steam Deck" }, { "steamcontroller", "Steam Controller" }, { "pad", "Controller" },
        { "wheel", "Racing wheel" }, { "flightstick", "Flight stick" }, { "throttle", "Throttle" }, { "arcadestick", "Arcade stick" },
        { "guitar", "Guitar controller" }, { "drumkit", "Drum kit" }, { "dancepad", "Dance pad" }, { "joystick", "Joystick" },
    };
    ControllerCard c;
    c.ref = d.ref;
    c.connected = d.connected;
    c.family = controllerFamily(d);
    const auto t = titles.find(c.family);
    c.title = t == titles.end() ? "Controller" : t->second;
    c.name = d.alias.empty() ? d.name : d.alias;
    // (number 0: no number, a controller that went)
    char usb[16] = "";
    if (d.vendor || d.product) std::snprintf(usb, sizeof usb, "%04X:%04X", unsigned(d.vendor), unsigned(d.product));
    c.id = number > 0 ? "Controller " + std::to_string(number) : "";
    if (usb[0]) c.id += (c.id.empty() ? "" : " \xC2\xB7 ") + std::string(usb);
    if (d.duplicateCount > 1) c.id += std::string(c.id.empty() ? "" : " \xC2\xB7 ") + "#" + std::to_string(d.duplicateIndex + 1) + " of " + std::to_string(d.duplicateCount);
    c.icon = defaultControllerIcon(c.family);
    return c;
}

void ControllerNotice::update(const std::vector<InputDevices::Device>& devices, double now) {
    std::set<uint32_t> in;
    int number = 0;
    std::map<uint32_t, int> numbers;
    for (const InputDevices::Device& d : devices) {
        if (!d.connected || !noticeIsController(d) || (d.isVirtual && !options.virtualToo)) continue;
        in.insert(d.ref);
        numbers[d.ref] = ++number;
    }
    const bool cards = options.enabled && (m_started || options.atStart);
    if (cards) {
        for (const InputDevices::Device& d : devices) {
            if (!noticeIsController(d) || (d.isVirtual && !options.virtualToo)) continue;
            const bool came = in.count(d.ref) && !m_seen.count(d.ref);
            const bool went = !in.count(d.ref) && m_seen.count(d.ref);
            if (!came && !(went && options.goneCards)) continue;
            ControllerCard c = controllerCard(d, came ? numbers[d.ref] : 0);
            c.connected = came;
            if (went) c.title += " disconnected";
            const auto own = icons.find(went ? "gone" : c.family);
            if (own != icons.end()) c.icon = own->second;
            else if (went) c.icon = defaultControllerIcon("gone");
            m_queue.push_back({ c, -1.0 });
        }
    }
    m_seen = in;
    m_started = true;
    (void)now;
}

const ControllerCard* ControllerNotice::current(double now, float* shown) const {
    while (!m_queue.empty()) {
        Shown& s = m_queue.front();
        if (s.from < 0.0) s.from = now;
        const double age = now - s.from;
        const double total = std::max(0.5, double(options.seconds));
        if (age >= total) {
            m_queue.pop_front();
            continue;
        }
        if (shown) {
            const double slide = 0.25; // seconds in and out
            *shown = float(std::clamp(std::min(age / slide, (total - age) / slide), 0.0, 1.0));
        }
        return &s.card;
    }
    if (shown) *shown = 0.0f;
    return nullptr;
}

} // namespace khy
