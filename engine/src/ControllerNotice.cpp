#include "khy/ControllerNotice.h"

#include "khy/ButtonPrompts.h"

#include <utility>
#include <algorithm>
#include <cstdio>

namespace khy {

namespace {

// Where the controller pictures are, as RmlUi sees them (a path from the runtime folder: the card uses it as it is).
constexpr const char* kKenneyDevices = "/assets/prompts/kenney/devices/";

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
    if (d.padType == 11) return "gamecube"; // SDL_GAMEPAD_TYPE_GAMECUBE
    return "pad";
}

std::string defaultControllerIcon(const std::string& family) {
    // G1001 r2 (Kees 2026-12-21: real pictures, not drawn circles): Kenney's Input Prompts (CC0,
    // assets/prompts/kenney/License.txt), white on clear, 128 px. A wheel, guitar, drum kit and dance pad have none in the
    // pack: the card draws a plain shape for them (game_shell.rml .ctl-shape), so no pad stands in for them.
    static const std::map<std::string, std::string> icons = {
        { "playstation", "ps5.png" }, { "xbox", "xbox.png" },
        { "switch", "switch_pro.png" }, { "gamecube", "gamecube.png" },
        { "steamdeck", "steam_deck.png" }, { "steamcontroller", "steam_controller_2026.png" },
        { "pad", "pad.png" }, { "flightstick", "joystick.png" }, { "throttle", "joystick.png" },
        { "arcadestick", "joystick_arcade.png" }, { "joystick", "joystick.png" }, { "gone", "pad_disconnected.png" },
    };
    const auto it = icons.find(family);
    return it == icons.end() ? std::string() : std::string(kKenneyDevices) + it->second;
}

std::string controllerIcon(const InputDevices::Device& d, const std::string& family) {
    // The model's own picture where SDL tells the model (SDL_GamepadType; Valve's ids as in promptStyleForPad).
    const char* own = nullptr;
    if (family == "playstation") own = d.padType == 5 ? "ps4.png" : d.padType == 4 ? "ps3.png" : nullptr;
    else if (family == "xbox") own = d.padType == 2 ? "xbox_360.png" : nullptr;
    else if (family == "switch") own = d.padType >= 8 && d.padType <= 10 ? "joycon.png" : nullptr;
    else if (family == "steamcontroller") own = d.product < 0x1300 ? "steam_controller_2015.png" : nullptr; // the 2015 one
    return own ? std::string(kKenneyDevices) + own : defaultControllerIcon(family);
}

ControllerCard controllerCard(const InputDevices::Device& d, int number) {
    static const std::map<std::string, std::string> titles = {
        { "playstation", "PlayStation controller" }, { "xbox", "Xbox controller" }, { "switch", "Nintendo Switch controller" },
        { "steamdeck", "Steam Deck" }, { "steamcontroller", "Steam Controller" }, { "pad", "Controller" }, { "gamecube", "GameCube controller" },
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
    c.icon = controllerIcon(d, c.family);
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
    m_seen = std::move(in);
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
