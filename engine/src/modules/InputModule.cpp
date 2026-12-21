#include "khy/modules/InputModule.h"
#include "khy/Parse.h"
#include "khy/InputDevices.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"
#include "khy/Platform.h"

#include "khy/Application.h"

#include "khy/DataFile.h"
#include "khy/DevTools.h"
#include "khy/Log.h"

#include "khy/Gui.h"
#include "khy/modules/UiModule.h"
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <atomic>
#include <algorithm>
#include <string_view>
#include <cstdio>

namespace khy {

InputModule::InputModule(std::string path, int players) : m_path(std::move(path)) { setPlayers(players); }
InputModule::~InputModule() = default;

void InputModule::setPlayers(int count) {
    count = std::clamp(count, 1, 8);
    while (static_cast<int>(m_maps.size()) < count) {
        auto m = std::make_unique<InputMap>();
        defineUiActions(*m);
        // A new player copies player 1's actions and bindings.
        if (!m_maps.empty()) {
            for (const ActionDef& a : m_maps[0]->actions()) m->defineAction(a);
            for (const Binding& b : m_maps[0]->bindings()) m->addBinding(b);
            m->storeDefaults();
            m->setPlayerFeel(m_maps[0]->playerFeel());
        }
        m_maps.push_back(std::move(m));
    }
    m_promptStyles.resize(m_maps.size(), m_promptStyles.empty() ? PromptStyle::Keyboard : m_promptStyles.front());
    m_maps.resize(static_cast<size_t>(count));
}

void InputModule::setPlayerFeel(const InputMap::PlayerFeel& feel) {
    for (auto& m : m_maps) m->setPlayerFeel(feel);
}

HapticMixer& InputModule::haptics(int player) {
    if (m_haptics.size() < static_cast<size_t>(std::max(players(), player + 1))) m_haptics.resize(static_cast<size_t>(std::max(players(), player + 1)));
    return m_haptics[static_cast<size_t>(player)].mixer;
}

HapticMix InputModule::hapticOutput(int player) const {
    return player >= 0 && static_cast<size_t>(player) < m_haptics.size() ? m_haptics[static_cast<size_t>(player)].sent : HapticMix{};
}

void InputModule::sendHaptics(float dt) {
    for (size_t p = 0; p < m_haptics.size(); ++p) {
        PlayerHaptics& h = m_haptics[p];
        const HapticMix mix = h.mixer.update(dt);
        const bool silent = mix == HapticMix{};
        // SDL keeps a rumble going for the time given (250 ms of real time,
        // whatever the game clock does): refresh a steady one before it runs
        // out, send a change at once, and a stop once.
        const bool changed = !(mix == h.sent);
        const uint64_t wallMs = platform::ticksMs();
        if (!changed && (silent || wallMs - h.sentAtMs < 150)) continue;
        std::vector<uint32_t> pads;
        if (p < m_maps.size()) pads = m_maps[p]->devices();
        if (pads.empty() && (p == 0 || players() == 1))
            for (const InputDevices::Device& d : m_devices.devices())
                if (d.connected && d.hasRumble) pads.push_back(d.ref);
        for (uint32_t ref : pads) {
            const bool sent = m_devices.rumble(ref, mix.low, mix.high, 250);
            m_devices.rumbleTriggers(ref, mix.leftTrigger, mix.rightTrigger, 250);
            // Once per pad: whether the controller took it (a pad that
            // can't rumble, or a driver that refuses, fails quietly otherwise).
            if (!silent && std::find(m_rumbleReported.begin(), m_rumbleReported.end(), ref) == m_rumbleReported.end()) {
                m_rumbleReported.push_back(ref);
                const InputDevices::Device* d = m_devices.find(ref);
                const std::string name = d ? d->name : "controller";
                if (sent) log::get("Input")->info("rumble: '{}' takes it", name);
                else log::get("Input")->warn("rumble: '{}' refused it", name);
            }
        }
        h.sent = mix;
        h.sentAtMs = wallMs;
    }
}

void InputModule::assignDevices(int player, std::vector<uint32_t> devices) {
    if (player >= 0 && player < players()) m_maps[static_cast<size_t>(player)]->setDevices(std::move(devices));
}

Binding InputModule::bind(const std::string& action, InputSource s, Trigger t) {
    Binding b;
    b.action = action;
    b.source = s;
    b.trigger = t;
    return b;
}

void InputModule::defineUiActions(InputMap& m) {
    // Controller-only by default: the keyboard already reaches RmlUi
    // directly (arrows, Enter, Esc, Tab), so binding keys here too would
    // move the focus twice. Add keys here for a custom layout (IJKL).
    const struct { const char* id; const char* label; } ui[] = {
        { "ui.up", "Up" }, { "ui.down", "Down" }, { "ui.left", "Left" }, { "ui.right", "Right" },
        { "ui.accept", "Accept" }, { "ui.back", "Back" }, { "ui.prev", "Previous tab" }, { "ui.next", "Next tab" },
    };
    for (auto& a : ui) m.defineAction({ a.id, a.label, "Menus", "ui" });
    // Every game: the mouse back on screen (setCursorFree), in a context of
    // its own that no menu or game turns off.
    m.defineAction({ kCursorFree, "Free the mouse (menus, panels)", "Menus", "cursor" });
    m.addBinding(bind(kCursorFree, key(khy::Key::F6)));
    m.addBinding(bind(kCursorFree, key(khy::Key::F1))); // F1 brings the mouse back (task 218-9)
    m.addBinding(bind("ui.up", pad(khy::PadButton::DpadUp)));
    m.addBinding(bind("ui.down", pad(khy::PadButton::DpadDown)));
    m.addBinding(bind("ui.left", pad(khy::PadButton::DpadLeft)));
    m.addBinding(bind("ui.right", pad(khy::PadButton::DpadRight)));
    // the stick moves the menu only well past its middle (0.6; it lets go under 0.36, InputMap): a worn stick's drift
    // never moves the highlight by itself (CB demo 13 Dec)
    const struct { const char* action; khy::PadAxis axis; int8_t half; } sticks[] = {
        { "ui.up", khy::PadAxis::LeftY, -1 }, { "ui.down", khy::PadAxis::LeftY, 1 },
        { "ui.left", khy::PadAxis::LeftX, -1 }, { "ui.right", khy::PadAxis::LeftX, 1 },
    };
    for (const auto& st : sticks) {
        Binding b = bind(st.action, padAxis(st.axis, st.half));
        b.threshold = 0.6f;
        m.addBinding(b);
    }
    m.addBinding(bind("ui.accept", pad(khy::PadButton::South)));
    m.addBinding(bind("ui.back", pad(khy::PadButton::East)));
    m.addBinding(bind("ui.prev", pad(khy::PadButton::LeftShoulder)));
    m.addBinding(bind("ui.next", pad(khy::PadButton::RightShoulder)));
}

void InputModule::defineCharacterActions(InputMap& m) {
    auto def = [&](const char* id, const char* label, const char* cat, ActionType t = ActionType::Button, bool clamp = true) {
        m.defineAction({ id, label, cat, "game", t, clamp });
    };
    def("move", "Move", "Movement", ActionType::Axis2D);
    def("look", "Look (mouse)", "Movement", ActionType::Axis2D, false);
    def("look.rate", "Look (stick / gyro)", "Movement", ActionType::Axis2D, false);
    def("jump", "Jump", "Movement");
    def("sprint", "Sprint", "Movement");
    def("walk", "Walk", "Movement");
    def("crouch", "Crouch", "Movement");
    def("fire", "Fire", "Combat");
    def("aim", "Aim", "Combat");
    def("interact", "Interact / push", "Interact");
    def("camera.toggle", "First / third person", "Camera");
    def("camera.zoom", "Camera distance", "Camera", ActionType::Axis1D, false);
    def("audio.ping", "Ping surroundings (hear the walls)", "Accessibility");
    def("voice.talk", "Push to talk (voice chat)", "Voice");

    auto dirKey = [&](khy::Key sc, int component, float scale) {
        Binding b = bind("move", key(sc), Trigger::Continuous);
        b.component = component;
        b.scale = scale;
        m.addBinding(b);
    };
    dirKey(khy::Key::W, 1, 1.0f);
    dirKey(khy::Key::S, 1, -1.0f);
    dirKey(khy::Key::D, 0, 1.0f);
    dirKey(khy::Key::A, 0, -1.0f);
    // The arrow keys too, as every help text says ("WASD or the arrow keys"): G67, the Player control component did not
    // move with them.
    dirKey(khy::Key::Up, 1, 1.0f);
    dirKey(khy::Key::Down, 1, -1.0f);
    dirKey(khy::Key::Right, 0, 1.0f);
    dirKey(khy::Key::Left, 0, -1.0f);
    Binding stick = bind("move", padAxis(khy::PadAxis::LeftX), Trigger::Continuous);
    stick.sourceY = padAxis(khy::PadAxis::LeftY);
    stick.deadzone = 0.15f;
    stick.invert = true; // SDL's stick Y is down-positive; +Y is forward
    m.addBinding(stick);
    Binding mx = bind("look", { SourceKind::MouseMotion, 0, 0, 0 }, Trigger::Continuous);
    Binding my = bind("look", { SourceKind::MouseMotion, 0, 1, 0 }, Trigger::Continuous);
    my.component = 1;
    my.invert = true; // mouse down = look down
    m.addBinding(mx);
    m.addBinding(my);
    Binding rs = bind("look.rate", padAxis(khy::PadAxis::RightX), Trigger::Continuous);
    rs.sourceY = padAxis(khy::PadAxis::RightY);
    rs.deadzone = 0.12f;
    rs.curve = 1.6f; // fine aim near the centre
    rs.invert = true;
    m.addBinding(rs);
    m.addBinding(bind("jump", key(khy::Key::Space)));
    m.addBinding(bind("jump", pad(khy::PadButton::South)));
    m.addBinding(bind("sprint", key(khy::Key::LeftShift), Trigger::Continuous));
    m.addBinding(bind("sprint", pad(khy::PadButton::LeftStick), Trigger::Toggle));
    m.setToggleRelease("sprint", "move", 0.3f); // a stick-click sprint ends when the stick comes back to the middle
    m.addBinding(bind("walk", key(khy::Key::LeftAlt), Trigger::Continuous));
    m.addBinding(bind("crouch", key(khy::Key::C), Trigger::Toggle));
    m.addBinding(bind("crouch", pad(khy::PadButton::East), Trigger::Toggle));
    m.addBinding(bind("fire", mouse(khy::MouseButton::Left), Trigger::Continuous));
    Binding rt = bind("fire", padAxis(khy::PadAxis::RightTrigger, 1), Trigger::Continuous);
    rt.threshold = 0.4f;
    m.addBinding(rt);
    m.addBinding(bind("aim", mouse(khy::MouseButton::Right), Trigger::Continuous));
    m.addBinding(bind("aim", padAxis(khy::PadAxis::LeftTrigger, 1), Trigger::Continuous));
    m.addBinding(bind("interact", key(khy::Key::E)));
    m.addBinding(bind("interact", pad(khy::PadButton::North)));
    m.addBinding(bind("camera.toggle", key(khy::Key::V)));
    m.addBinding(bind("camera.toggle", pad(khy::PadButton::RightStick)));
    m.addBinding(bind("camera.zoom", { SourceKind::MouseWheel, 0, 0, 0 }, Trigger::Continuous));
    // Ctrl+Q, not Q alone: a ping out of nowhere when a player reaches for
    // a nearby key was a surprise (Kees 2026-11-13, task 118). Q picks the
    // next item in games that have items (khy/DemoControls.h).
    Binding ping = bind("audio.ping", key(khy::Key::Q));
    ping.modifiers.push_back(key(khy::Key::LeftCtrl));
    m.addBinding(ping);
    m.addBinding(bind("voice.talk", key(khy::Key::B))); // held while down
}

int InputModule::mirrorScancode(int scancode) {
    const auto sc = static_cast<khy::Key>(scancode);
    // Pairs mirrored across the G/H line (and the modifiers across the space bar).
    static const khy::Key pairs[][2] = {
        { khy::Key::Num1, khy::Key::Num0 }, { khy::Key::Num2, khy::Key::Num9 }, { khy::Key::Num3, khy::Key::Num8 },
        { khy::Key::Num4, khy::Key::Num7 }, { khy::Key::Num5, khy::Key::Num6 },
        { khy::Key::Q, khy::Key::P }, { khy::Key::W, khy::Key::O }, { khy::Key::E, khy::Key::I },
        { khy::Key::R, khy::Key::U }, { khy::Key::T, khy::Key::Y },
        { khy::Key::A, khy::Key::Semicolon }, { khy::Key::S, khy::Key::L }, { khy::Key::D, khy::Key::K },
        { khy::Key::F, khy::Key::J }, { khy::Key::G, khy::Key::H },
        { khy::Key::Z, khy::Key::Slash }, { khy::Key::X, khy::Key::Period }, { khy::Key::C, khy::Key::Comma },
        { khy::Key::V, khy::Key::M }, { khy::Key::B, khy::Key::N },
        { khy::Key::LeftShift, khy::Key::RightShift }, { khy::Key::LeftCtrl, khy::Key::RightCtrl }, { khy::Key::LeftAlt, khy::Key::RightAlt },
        { khy::Key::Tab, khy::Key::Backslash }, { khy::Key::CapsLock, khy::Key::Return },
    };
    for (const auto& p : pairs) {
        if (sc == p[0]) return khy::asInt(p[1]);
        if (sc == p[1]) return khy::asInt(p[0]);
    }
    return scancode;
}

void InputModule::mirrorKeyboard(InputMap& m) {
    auto mirror = [](InputSource& s) {
        if (s.kind == SourceKind::Key) s.code = mirrorScancode(s.code);
    };
    for (size_t i = 0; i < m.bindings().size(); ++i) {
        Binding& b = m.binding(i);
        const bool key = b.source.kind == SourceKind::Key;
        mirror(b.source);
        mirror(b.sourceY);
        for (InputSource& mod : b.modifiers) mirror(mod);
        // A key that meant "left" now sits on the right of its cluster
        // (A -> ;), so its axis direction flips to keep meaning left.
        const ActionDef* def = m.action(b.action);
        if (key && def && def->type == ActionType::Axis2D && b.component == 0) b.scale = -b.scale;
    }
    m.resetStates();
}

void InputModule::init(Application& app) {
    m_app = &app;
    m_claimId = app.addEventClaim([this](const khy::InputEvent& e) { return claimTouch(e); });
    m_devices.init();
    m_devices.setTapePlayback(app.inputTapePlaying()); // before the first frame's tape events arrive
    if (platform::isTouchDevice())
        for (PromptStyle& s : m_promptStyles) s = PromptStyle::Touch;
    if (dev::kEnabled) {
        if (const char* forced = std::getenv("KHY_PROMPT_STYLE"); forced && *forced) {
            PromptStyle s{};
            if (promptStyleFromString(forced, s)) forcePromptStyle(s);
            else log::get(name())->warn("KHY_PROMPT_STYLE='{}' is not a prompt style (keyboard, xbox, playstation, switch, steamdeck, steamcontroller, touch)", forced);
        }
    }
    m_sanity.onFinding = [this](const InputSanity::Finding& f) {
        log::get(name())->info("input sanity: {} on control {:#x}: {}", toString(f.kind), f.control, f.detail);
    };
    // Device names/swaps load now (bindings load in commitDefaults(), after
    // the game has defined its actions).
    std::string error;
    bool exists = false;
    nlohmann::json j;
    const bool parsed = datafile::loadPath(m_path, j, &error, &exists); // input.json or input.yml
    if (exists && (!parsed || !j.is_object())) log::get(name())->warn("{}", error.empty() ? m_path + ": not an object" : error);
    else if (exists && j.contains("devices")) {
        try {
            m_devices.loadDevices(j["devices"]);
        } catch (const std::exception& e) {
            log::get(name())->warn("{}: {}", m_path, e.what());
        }
    }
    commitDefaults(); // UI actions; games call it again after adding theirs
    // Virtual devices are a developer tool (headless tests, recordings):
    // a shipping build never creates them (khy/DevTools.h), so they
    // can't be used to inject input.
    if (const char* v = dev::env("KHY_VIRTUAL_INPUT"); v && *v) attachVirtualDevices(v);
    // KHY_VIRTUAL_INPUT_LATE=<s>:<spec>: plugged in <s> seconds in (hot-plug tests).
    if (const char* v = dev::env("KHY_VIRTUAL_INPUT_LATE"); v && *v) {
        const std::string late = v;
        const size_t colon = late.find(':');
        if (colon != std::string::npos) {
            m_lateAt = khy::toDouble(late.substr(0, colon).c_str());
            m_lateSpec = late.substr(colon + 1);
        }
    }
    m_animateVirtual = dev::flag("KHY_VIRTUAL_INPUT_ANIMATE");
    if (const char* v = dev::env("KHY_VIRTUAL_PAD_SCRIPT"); v && *v) {
        // A script needs a pad to play on: with none attached, attach one rather than silently doing nothing.
        const bool havePad = std::any_of(m_virtual.begin(), m_virtual.end(), [](const Virtual& d) { return d.pad; });
        if (!havePad && dev::env("KHY_VIRTUAL_INPUT_LATE") == nullptr) attachVirtualDevices("pad");
        std::string spec = v;
        size_t start = 0;
        while (start <= spec.size()) {
            const size_t comma = std::min(spec.find(',', start), spec.size());
            const std::string item = spec.substr(start, comma - start);
            start = comma + 1;
            const size_t colon = item.find(':');
            if (colon == std::string::npos) continue;
            PadStep step;
            step.at = khy::toDouble(item.substr(0, colon).c_str());
            std::string control = item.substr(colon + 1);
            // "pad3.a*2": on the third virtual pad (KHY_VIRTUAL_INPUT=pad,pad,pad: local players 2 to 4 in split-screen
            // shots, CB demo 13 Dec); without it the first
            if (control.rfind("pad", 0) == 0 && control.find('.') != std::string::npos) {
                const size_t dot = control.find('.');
                step.pad = std::max(0, static_cast<int>(khy::toDouble(control.substr(3, dot - 3).c_str())) - 1);
                control = control.substr(dot + 1);
            }
            const size_t eq = control.find('=');
            if (eq != std::string::npos) {
                step.value = static_cast<float>(khy::toDouble(control.substr(eq + 1).c_str()));
                control = control.substr(0, eq);
                // The axis names (leftx, lefty, rightx, righty, lefttrigger,
                // righttrigger) or the prompt names (lt, rt, ...).
                step.axis = ButtonPrompts::padAxisFromName(control);
            } else {
                // "a*1.5": held for 1.5 s instead of tapped.
                if (const size_t star = control.find('*'); star != std::string::npos) {
                    step.hold = std::max(0.05f, static_cast<float>(khy::toDouble(control.substr(star + 1).c_str())));
                    control = control.substr(0, star);
                }
                step.button = ButtonPrompts::padButtonFromName(control);
            }
            if (step.button < 0 && step.axis < 0) {
                log::get(name())->warn("KHY_VIRTUAL_PAD_SCRIPT: no pad control called '{}'", control);
                continue;
            }
            m_padScript.push_back(step);
        }
        std::stable_sort(m_padScript.begin(), m_padScript.end(), [](const PadStep& a, const PadStep& b) { return a.at < b.at; });
    }
    if (const char* v = dev::env("KHY_VIRTUAL_TOUCH_SCRIPT"); v && *v) {
        // "3:down 1 0.15 0.8,3.5:move 1 0.15 0.6,5:up 1,6:tap 0.9 0.8":
        // fingers as SDL events, positions 0..1 of the window.
        std::string spec = v;
        size_t start = 0;
        while (start <= spec.size()) {
            const size_t comma = std::min(spec.find(',', start), spec.size());
            const std::string item = spec.substr(start, comma - start);
            start = comma + 1;
            TouchStep step;
            // "<seconds>:<kind> <a> <b> <c>", e.g. "5:tap 0.4 0.6" or "2:down 1 0.2 0.3"
            std::string_view fields = item;
            float a = 0.0f, b = 0.0f, c = 0.0f;
            int n = 0;
            std::string k;
            if (const std::optional<double> at = takeNumber<double>(fields); at && takeChar(fields, ':')) {
                step.at = *at;
                while (!fields.empty() && fields.front() == ' ') fields.remove_prefix(1);
                const size_t kindLength = fields.find(' ');
                k = std::string(fields.substr(0, kindLength));
                fields = kindLength == std::string_view::npos ? std::string_view() : fields.substr(kindLength);
                n = k.empty() ? 1 : 2;
                for (float* value : { &a, &b, &c }) {
                    const std::optional<float> parsedHere = takeNumber<float>(fields);
                    if (!parsedHere) break;
                    *value = *parsedHere;
                    ++n;
                }
            }
            if (k == "tap" && n >= 4) {
                step.type = khy::EventType::TouchDown;
                step.finger = 99;
                step.pos = { a, b };
                m_touchScript.push_back(step);
                step.at += 0.1;
                step.type = khy::EventType::TouchUp;
            } else if ((k == "down" || k == "move") && n >= 5) {
                step.type = k == "down" ? khy::EventType::TouchDown : khy::EventType::TouchMove;
                step.finger = static_cast<uint64_t>(a);
                step.pos = { b, c };
            } else if (k == "up" && n >= 3) {
                step.type = khy::EventType::TouchUp;
                step.finger = static_cast<uint64_t>(a);
            } else {
                log::get(name())->warn("KHY_VIRTUAL_TOUCH_SCRIPT: can't read '{}' (want <s>:down|move <finger> <x> <y>, <s>:up <finger>, <s>:tap <x> <y>)", item);
                continue;
            }
            m_touchScript.push_back(step);
        }
        std::stable_sort(m_touchScript.begin(), m_touchScript.end(), [](const TouchStep& x, const TouchStep& y) { return x.at < y.at; });
    }
}

void InputModule::playTouchScript(double now) {
    while (!m_touchScript.empty() && now >= m_touchScript.front().at) {
        TouchStep s = m_touchScript.front();
        m_touchScript.erase(m_touchScript.begin());
        if (s.type == khy::EventType::TouchUp) {
            if (auto it = m_scriptFingers.find(s.finger); it != m_scriptFingers.end()) s.pos = it->second;
            m_scriptFingers.erase(s.finger);
        } else {
            m_scriptFingers[s.finger] = s.pos;
        }
        if (m_app) m_app->window().injectTouch(s.type, s.finger, s.pos.x, s.pos.y);
    }
}

void InputModule::playPadScript(double now) {
    std::vector<VirtualPad*> pads; // the attached virtual gamepads, in the order they came in
    for (const Virtual& v : m_virtual)
        if (v.pad && v.device) pads.push_back(v.device.get());
    if (pads.empty()) {
        if (!m_padScriptWarned && now > 1.0) {
            m_padScriptWarned = true;
            log::get(name())->warn("KHY_VIRTUAL_PAD_SCRIPT: no virtual gamepad is attached (it needs /dev/uinput), so the script does nothing");
        }
        return;
    }
    auto padAt = [&](int i) { return pads[static_cast<size_t>(std::clamp(i, 0, static_cast<int>(pads.size()) - 1))]; };
    for (auto it = m_padReleases.begin(); it != m_padReleases.end();) {
        if (now >= it->at) {
            padAt(it->pad)->setButton(static_cast<khy::PadButton>(it->button), false);
            it = m_padReleases.erase(it);
        } else {
            ++it;
        }
    }
    size_t done = 0;
    for (; done < m_padScript.size() && m_padScript[done].at <= now; ++done) {
        const PadStep& s = m_padScript[done];
        if (s.pad >= static_cast<int>(pads.size()))
            log::get(name())->warn("KHY_VIRTUAL_PAD_SCRIPT: pad{} asked for, {} virtual pad(s) attached: the last one plays it", s.pad + 1, pads.size());
        VirtualPad* pad = padAt(s.pad);
        if (s.button >= 0) {
            pad->setButton(static_cast<khy::PadButton>(s.button), true);
            m_padReleases.push_back({ now + double(s.hold), s.button, s.pad });
        } else {
            pad->setAxis(static_cast<khy::PadAxis>(s.axis), s.value); // the pad maps a trigger's 0..1 onto its axis
        }
    }
    m_padScript.erase(m_padScript.begin(), m_padScript.begin() + static_cast<std::ptrdiff_t>(done));
}

void InputModule::attachVirtualDevices(const std::string& spec) {
    auto attach = [&](bool pad, int index) {
        auto device = std::make_unique<VirtualPad>();
        const char* name = pad ? "KHY virtual gamepad" : "KHY virtual flight stick"; // two flight sticks = a HOSAS pair
        if (!device->attach(name, pad ? VirtualPad::Kind::Gamepad : VirtualPad::Kind::FlightStick, true)) {
            log::get(this->name())->warn("virtual device failed: {}", device->error());
            return;
        }
        m_virtual.push_back({ std::move(device), pad, index });
        log::get(this->name())->info("attached {} (virtual)", name);
    };
    if (spec.find("hosas") != std::string::npos) {
        attach(false, 0);
        attach(false, 1);
    }
    // One gamepad per "pad" (pad,pad,pad: three, for local multiplayer).
    int pads = 0;
    for (size_t at = spec.find("pad"); at != std::string::npos; at = spec.find("pad", at + 3)) attach(true, pads++);
}

void InputModule::animateVirtualDevices(float t) {
    for (const Virtual& v : m_virtual) {
        if (!v.device) continue;
        VirtualPad& d = *v.device;
        const float ph = t * (v.index ? 0.6f : 1.0f) + static_cast<float>(v.index) * 1.7f;
        if (v.pad) {
            // Right stick (the left one navigates menus).
            d.setAxis(khy::PadAxis::RightX, std::sin(ph));
            d.setAxis(khy::PadAxis::RightY, std::cos(ph));
            d.setAxis(khy::PadAxis::RightTrigger, 0.5f + 0.5f * std::sin(ph * 2.0f));
            // Only buttons that don't drive menus (not D-pad/A/B/LB/RB/Back),
            // so an animated pad can't wander off the screen being tested.
            static const khy::PadButton safe[] = { khy::PadButton::West, khy::PadButton::North, khy::PadButton::LeftStick, khy::PadButton::RightStick,
                                                   khy::PadButton::Misc1, khy::PadButton::RightPaddle1, khy::PadButton::LeftPaddle1,
                                                   khy::PadButton::RightPaddle2, khy::PadButton::LeftPaddle2 };
            const khy::PadButton b = safe[static_cast<size_t>(static_cast<int>(t * 2.0f)) % std::size(safe)];
            for (int k = 0; k < kPadButtons; ++k) d.setButton(static_cast<khy::PadButton>(k), static_cast<khy::PadButton>(k) == b);
            const float gyro[3] = { 0.3f * std::sin(ph), 1.5f * std::cos(ph * 0.5f), 0.0f }; // rad/s
            const float accel[3] = { 0.0f, 9.81f, 0.0f };
            d.setSensors(gyro, accel);
        } else {
            d.setStickAxis(0, std::sin(ph));
            d.setStickAxis(1, std::sin(ph * 1.3f));
            d.setStickAxis(2, std::sin(ph * 0.4f));
            d.setStickAxis(3, -1.0f + std::fmod(t * 0.2f, 2.0f)); // throttle sweep
            const int b = static_cast<int>(t * 3.0f + static_cast<float>(v.index * 5)) % 24;
            for (int k = 0; k < 24; ++k) d.setStickButton(k, k == b);
            d.setHat(static_cast<Hat>(static_cast<int>(t) % 4));
        }
    }
}

void InputModule::commitDefaults() {
    // After the player's file was loaded the bindings of the actions
    // committed before are theirs, not defaults: only new actions add.
    for (auto& m : m_maps) m_userLoaded ? m->storeNewDefaults() : m->storeDefaults();
    m_userLoaded = load() || m_userLoaded;
    m_touchActions = 0; // guess the touch layout again from the actions there are now
}

// ---------------------------------------------------------------- touch controls

void InputModule::setTouchLayout(const TouchLayoutOptions& options) {
    m_touchOptions = options;
    m_touchActions = 0;
}

bool InputModule::touchEnabled() const {
    if (m_touch.editing()) return true;
    if (m_touch.layout().empty() || m_maps.empty() || !m_maps[0]->contextEnabled("game")) return false;
    return std::none_of(m_touchHiders.begin(), m_touchHiders.end(), [](const std::function<bool()>& h) { return h && h(); });
}

bool InputModule::touchShown() const { return m_touch.editing() || (touchEnabled() && promptStyle(0) == PromptStyle::Touch); }

void InputModule::editTouch(bool editing) {
    if (editing == m_touch.editing()) return;
    m_touch.setEditing(editing);
    if (!editing) {
        m_touchSaved = m_touch.save().dump();
        if (!save()) log::get(name())->warn("could not save {}", m_path);
    }
}

void InputModule::updateTouch(double now) {
    // Gestures: last frame's presses let go, this frame's recognised and pressed for a frame.
    if (!m_maps.empty())
        for (const std::string& action : m_gesturePressed) m_maps[0]->setScreenButton(action, false);
    m_gesturePressed.clear();
    m_gestures.update(now);
    m_gestureEvents = m_gestures.take();
    for (const TouchGesture& g : m_gestureEvents)
        for (const auto& [kind, action] : m_gestureBindings)
            if (kind == g.kind && !m_maps.empty()) {
                m_maps[0]->setScreenButton(action, true);
                m_gesturePressed.push_back(action);
            }
    const float dt = m_touchApplied < 0.0 ? 0.0f : static_cast<float>(now - m_touchApplied);
    m_touchApplied = now;
    if (m_app) {
        const glm::uvec2 e = m_app->frameSize();
        const glm::vec2 size(static_cast<float>(e.x), static_cast<float>(e.y));
        // TouchLayoutOptions::edgeDp: the whole screen less that margin, not the safe area (KHY_TOUCH_EDGE_DP=<dp>, -1 off)
        float edgeDp = m_touchOptions.edgeDp;
        if (const char* env = dev::env("KHY_TOUCH_EDGE_DP"); env && *env) edgeDp = khy::toFloat(env);
        const khy::UiModule* ui = m_app->getModule<khy::UiModule>();
        const float edge = edgeDp >= 0.0f ? edgeDp * (ui ? ui->dpRatio() : 1.0f) : -1.0f;
        // (the editor's scene view keeps its own area)
        if (edge >= 0.0f && !m_app->gameArea() && size.x > 4.0f * edge && size.y > 4.0f * edge)
            m_touch.setScreen(size, ScreenRect{ edge, edge, size.x - 2.0f * edge, size.y - 2.0f * edge });
        else
            m_touch.setScreen(size, m_app->uiSafeRect());
    }
    if (m_app && m_touchBarTop) {
        // G267: the bar's real top, and the margin in dp as pixels.
        float marginDp = m_touchOptions.keepClearMarginDp;
        if (const char* env = dev::env("KHY_TOUCH_CLEAR_MARGIN"); env && *env) marginDp = khy::toFloat(env);
        const khy::UiModule* ui = m_app->getModule<khy::UiModule>();
        m_touch.setKeepClear(m_touchBarTop(), std::max(0.0f, marginDp) * (ui ? ui->dpRatio() : 1.0f));
        const TouchControls::KeepClearReport r = m_touch.keepClearReport();
        const float key = r.barTop + r.controlsBottom * 3.0f + r.margin * 7.0f;
        if (r.barTop > 0.0f && std::fabs(key - m_clearLogged) > 0.5f) {
            m_clearLogged = key;
            log::get(name())->info("touch keep-clear: bar top {:.0f} px, controls bottom {:.0f} px, margin {:.0f} px: {}", r.barTop,
                                   r.controlsBottom, r.margin, r.pass ? "PASS" : "FAIL");
        }
    }
    // Guess the layout from the actions (again when a script adds some),
    // then put the player's own back over it.
    if (!m_maps.empty() && m_maps[0]->actions().size() != m_touchActions) {
        m_touchActions = m_maps[0]->actions().size();
        m_touch.setDefaults(TouchControls::autoLayout(*m_maps[0], m_touchOptions));
        m_touch.setPortraitLift(m_touchOptions.portraitLift);
        m_touch.setStickReach(m_touchOptions.stickReach);
        std::string shown;
        for (const TouchControl& c : m_touch.defaults())
            shown += std::string(shown.empty() ? "" : ", ") + TouchControls::kindName(c.kind) +
                     (c.kind == TouchControl::Kind::Stick ? (c.stick ? " right" : " left") : c.action.empty() ? "" : " " + c.action);
        log::get(name())->info("touch controls: {}", shown);
        if (!m_touchSaved.empty()) {
            const nlohmann::json j = nlohmann::json::parse(m_touchSaved, nullptr, false);
            if (!j.is_discarded() && !m_touch.load(j, *m_maps[0])) log::get(name())->warn("the saved touch layout does not fit this game: the default layout stays");
        }
    }
    const bool enabled = touchEnabled();
    if (!enabled && m_touchWasEnabled) {
        m_touch.releaseAll(); // a menu took the screen: nothing stays held
        m_touchMouse = false;
    }
    m_touchWasEnabled = enabled;
    if (!m_maps.empty()) m_touch.apply(*m_maps[0], dt);
}

bool InputModule::touchCountShown() {
    static const bool on = [] {
        for (const char* name : { "KHY_TOUCH_COUNT", "KHY_TOUCH_TRACE" }) {
            const char* v = dev::env(name);
            if (v && *v && std::string_view(v) != "0") return true;
        }
        return false;
    }();
    return on;
}

bool InputModule::traceTouch() {
    static const bool always = [] { const char* v = dev::env("KHY_TOUCH_TRACE"); return v && *v && std::string_view(v) != "0"; }();
    if (always) return true;
#if defined(__ANDROID__)
    static std::atomic<int> left{ 80 };
    return left.fetch_sub(1) > 0;
#else
    return false;
#endif
}

bool InputModule::claimTouch(const khy::InputEvent& e) {
    // Every finger, claimed or not: how many are down, and the most at once (218-6a).
    if (e.type == khy::EventType::TouchDown) {
        if (std::find(m_touchIds.begin(), m_touchIds.end(), e.finger) == m_touchIds.end()) m_touchIds.push_back(e.finger);
        m_touchMost = std::max(m_touchMost, static_cast<int>(m_touchIds.size()));
    } else if (e.type == khy::EventType::TouchUp) {
        m_touchIds.erase(std::remove(m_touchIds.begin(), m_touchIds.end(), static_cast<uint64_t>(e.finger)), m_touchIds.end());
    }
    // A finger the look drag took (anywhere free, not a stick or button)
    // is a gesture too: a tap on the world while looking around is still
    // a tap. Fingers on the sticks and buttons never are.
    bool lookFinger = false;
    if (e.type == khy::EventType::TouchDown || e.type == khy::EventType::TouchMove || e.type == khy::EventType::TouchUp) {
        const uint64_t id = e.finger;
        if (e.type == khy::EventType::TouchDown && m_app) {
            const glm::uvec2 x = m_app->frameSize();
            const glm::vec2 px(e.x * static_cast<float>(x.x), e.y * static_cast<float>(x.y));
            if (touchEnabled() && !m_touch.editing() && m_touch.controlAt(px) < 0) m_lookFingers.push_back(id);
        }
        lookFinger = std::find(m_lookFingers.begin(), m_lookFingers.end(), id) != m_lookFingers.end();
        if (e.type == khy::EventType::TouchUp)
            m_lookFingers.erase(std::remove(m_lookFingers.begin(), m_lookFingers.end(), id), m_lookFingers.end());
    }
    const bool claimed = claimTouchControls(e);
    if (!claimed || lookFinger) feedGesture(e);
    // KHY_TOUCH_TRACE=1: every finger, mouse copy and who took it, for a phone that loses a second finger (218-6).
    if ((e.type == khy::EventType::TouchDown || e.type == khy::EventType::TouchUp || e.type == khy::EventType::MouseDown || e.type == khy::EventType::MouseUp) && traceTouch())
        log::get(name())->info("touch trace: {} finger {} at {:.2f},{:.2f}{} {} (controls on {}, hold {} fingers)", e.type == khy::EventType::TouchDown ? "down" : e.type == khy::EventType::TouchUp ? "up" : e.type == khy::EventType::MouseDown ? "mouse down" : "mouse up",
                               e.finger, e.x, e.y, e.fromTouch ? " (SDL's copy of a finger)" : "", claimed ? "taken by the touch controls" : "not taken by the touch controls (the keyboard and the game may still use it)", touchEnabled() ? "yes" : "no", m_touch.fingerCount());
    return claimed;
}

void InputModule::feedGesture(const khy::InputEvent& e) {
    if (e.type != khy::EventType::TouchDown && e.type != khy::EventType::TouchMove && e.type != khy::EventType::TouchUp) return;
    glm::vec2 frame(1.0f);
    if (m_app) {
        const glm::uvec2 x = m_app->frameSize();
        frame = glm::vec2(static_cast<float>(x.x), static_cast<float>(x.y));
    }
    const glm::vec2 n(e.x, e.y);
    switch (e.type) {
    case khy::EventType::TouchDown:
        if (m_uiHit && m_uiHit(n.x, n.y)) return; // a button on the HUD, not the game
        m_gestures.fingerDown(e.finger, n * frame, m_now);
        break;
    case khy::EventType::TouchMove: m_gestures.fingerMove(e.finger, n * frame, m_now); break;
    case khy::EventType::TouchUp: m_gestures.fingerUp(e.finger, m_now); break;
    default: m_gestures.clear(); break; // cancelled: nothing it was doing counts
    }
}

bool InputModule::bindGesture(const std::string& gesture, const std::string& action) {
    TouchGesture::Kind kind;
    if (!TouchGesture::fromName(gesture, kind) || action.empty()) return false;
    m_gestureBindings.emplace_back(kind, action);
    prompts().setTouchGesture(action, TouchGesture::name(kind));
    return true;
}

void InputModule::unbindGestures(const std::string& action) {
    m_gestureBindings.erase(std::remove_if(m_gestureBindings.begin(), m_gestureBindings.end(), [&](const auto& b) { return b.second == action; }),
                            m_gestureBindings.end());
}

bool InputModule::claimTouchControls(const khy::InputEvent& e) {
    if (!touchEnabled()) return false;
    const glm::vec2 frame = [&] {
        if (!m_app) return glm::vec2(0.0f);
        const glm::uvec2 x = m_app->frameSize();
        return glm::vec2(static_cast<float>(x.x), static_cast<float>(x.y));
    }();
    // Window points (mouse events) to 0..1.
    auto normalized = [this](float x, float y, glm::vec2& out) {
        int w = 0, h = 0;
        if (m_app) m_app->window().size(w, h);
        if (w <= 0 || h <= 0) return false;
        out = { x / static_cast<float>(w), y / static_cast<float>(h) };
        return true;
    };
    // The controls are drawn over the game's HUD, so a control under the
    // finger wins over a HUD prompt; while editing, the edit bar wins.
    auto onUi = [&](glm::vec2 n) {
        if (m_touchBelow >= 0.0f && n.y >= m_touchBelow) return true; // an on-screen keyboard's place: the controls take nothing there
        return m_uiHit && m_uiHit(n.x, n.y) && (m_touch.editing() || m_touch.controlAt(n * frame) < 0);
    };
    constexpr uint64_t kMouse = ~uint64_t{ 0 }; // the real mouse, while editing
    switch (e.type) {
    case khy::EventType::TouchDown: {
        const glm::vec2 n(e.x, e.y);
        if (onUi(n) || !m_touch.fingerDown(e.finger, n * frame)) return false;
        notePromptDevice(0, false, PromptStyle::Touch);
        return true;
    }
    case khy::EventType::TouchMove: return m_touch.fingerMove(e.finger, glm::vec2(e.x, e.y) * frame);
    case khy::EventType::TouchUp: return m_touch.fingerUp(e.finger);
    case khy::EventType::MouseDown: {
        if (e.button != khy::MouseButton::Left) return false;
        glm::vec2 n;
        if (!normalized(e.x, e.y, n) || onUi(n)) return false;
        if (e.fromTouch) {
            // SDL's mouse made from the first finger: the finger's own
            // events above decide; the copy mustn't click in the game.
            m_touchMouse = m_touch.wouldTake(n * frame);
            return m_touchMouse;
        }
        return m_touch.editing() && m_touch.fingerDown(kMouse, n * frame);
    }
    case khy::EventType::MouseMove: {
        if (e.fromTouch) return m_touchMouse;
        if (!m_touch.owns(kMouse)) return false;
        glm::vec2 n;
        return normalized(e.x, e.y, n) && m_touch.fingerMove(kMouse, n * frame);
    }
    case khy::EventType::MouseUp:
        if (e.button != khy::MouseButton::Left) return false;
        if (e.fromTouch) {
            const bool mine = m_touchMouse;
            m_touchMouse = false;
            return mine;
        }
        return m_touch.fingerUp(kMouse);
    default: return false;
    }
}

namespace {
// Files saved before version 2 have the ping on plain Q, where the shared
// demo controls now put "next item" (task 131): it moves to Ctrl+Q, as
// the new default has it. A game whose own default is plain Q keeps it.
void migratePing(InputMap& m) {
    auto plainQ = [](const Binding& b) { return b.source.kind == SourceKind::Key && b.source.code == khy::asInt(khy::Key::Q) && b.modifiers.empty(); };
    const std::vector<Binding> defaults = m.defaultsFor("audio.ping");
    if (std::any_of(defaults.begin(), defaults.end(), plainQ)) return;
    std::vector<Binding> ping;
    for (size_t i : m.bindingsFor("audio.ping")) ping.push_back(m.bindings()[i]);
    if (std::none_of(ping.begin(), ping.end(), plainQ)) return;
    m.clearBindings("audio.ping");
    for (Binding b : ping) {
        if (plainQ(b)) b.modifiers.push_back(InputModule::key(khy::Key::LeftCtrl));
        m.addBinding(b);
    }
}
} // namespace

bool InputModule::load() {
    std::string error;
    bool exists = false;
    nlohmann::json j;
    const bool parsed = datafile::loadPath(m_path, j, &error, &exists);
    if (!exists) return false;
    if (!parsed || !j.is_object()) {
        log::get(name())->warn("could not read {} (using defaults)", error.empty() ? m_path + ": not an object" : error);
        return false;
    }
    try {
        const nlohmann::json& list = j.value("players", nlohmann::json::array());
        for (size_t p = 0; p < m_maps.size() && p < list.size(); ++p) {
            const int dropped = m_maps[p]->load(list[p]);
            if (dropped < 0) m_maps[p]->restoreDefaults();
            // Actions the file doesn't mention yet (added by an update) keep their defaults.
            for (const ActionDef& a : m_maps[p]->actions())
                if (m_maps[p]->bindingsFor(a.id).empty()) m_maps[p]->restoreDefaults(a.id);
            if (datafile::numberOf(j.value("version", nlohmann::json(1))).value_or(1.0) < 2.0) migratePing(*m_maps[p]);
        }
        if (const auto t = j.find("touch"); t != j.end() && t->is_object()) {
            m_touchSaved = t->dump();
            m_touchActions = 0; // put back over the guessed layout next frame
        }
        return true;
    } catch (const std::exception& e) {
        log::get(name())->warn("could not read {}: {} (using defaults)", m_path, e.what());
        return false;
    }
}

bool InputModule::save() const {
    nlohmann::json j{ { "version", 2 }, { "devices", m_devices.saveDevices() }, { "players", nlohmann::json::array() } };
    for (const auto& m : m_maps) j["players"].push_back(m->save());
    j["touch"] = m_touch.save();
    const std::filesystem::path target = datafile::saveTarget(m_path); // input.yml stays YAML
    // Written next to it and moved over it: the old bindings stay whole until the new file is complete (they used to be
    // removed first, so a failed rename lost both).
    std::string error;
    if (datafile::saveFile(target, j, &error)) return true;
    log::get(name())->warn("could not save the controls to {}: {}", target.string(), error);
    return false;
}

void InputModule::frameStart(const UpdateContext& ctx) {
    m_now = static_cast<double>(ctx.totalTime);
    if (!m_lateSpec.empty() && m_now >= m_lateAt) {
        attachVirtualDevices(m_lateSpec);
        m_lateSpec.clear();
    }
    if (m_animateVirtual) animateVirtualDevices(ctx.totalTime);
    if (!m_padScript.empty() || !m_padReleases.empty()) playPadScript(m_now);
    if (!m_touchScript.empty()) playTouchScript(m_now);
    // Replays (ENG-F54): a tape that plays sets the pads; one that records keeps their changes.
    if (m_app) m_devices.setTapePlayback(m_app->inputTapePlaying());
    m_devices.poll();
    if (m_app && m_app->inputTapeRecording() && !m_devices.tapePlayback()) {
        m_devices.recordTapeChanges(*m_app);
    }
    if (!m_haptics.empty()) sendHaptics(ctx.dt);
    if (!m_promptTouched) {
        // Until someone presses something, a Steam Deck's own controls are
        // the best guess on a Deck.
        for (const InputDevices::Device& d : m_devices.devices())
            if (d.connected && d.kind == InputDevices::Kind::Gamepad && promptStyleFor(d) == PromptStyle::SteamDeck)
                for (int p = 0; p < players(); ++p) setPromptStyle(p, PromptStyle::SteamDeck);
    }
    updateTouch(m_now);
    // The touch sticks are "any controller's" sticks for player 1.
    class WithTouch : public InputState {
    public:
        WithTouch(const InputState& base, const TouchControls& touch) : m_base(base), m_touch(touch) {}
        float value(const InputSource& s, const std::vector<uint32_t>* allowed) const override {
            const float v = m_base.value(s, allowed);
            const float full = m_touch.sourceValue(s);
            if (full == 0.0f) return v;
            const float t = s.half > 0 ? std::max(0.0f, full) : s.half < 0 ? std::max(0.0f, -full) : full;
            return std::abs(t) > std::abs(v) ? t : v;
        }

    private:
        const InputState& m_base;
        const TouchControls& m_touch;
    };
    const WithTouch withTouch(m_devices, m_touch);
    // The mouse let go of (cursor.free): its buttons and motion reach no
    // action, so the camera stays and nothing fires while the player uses a
    // menu; still masked until the click that took it back is let go.
    // A text field being typed into (a name, a chat line): the keyboard types, so its keys reach no action either
    // (W types a w and doesn't walk), as in other engines' UI focus. Pads and the mouse still work, unless the on-screen
    // keyboard has the pads (setPadsTyping).
    class Masked : public InputState {
    public:
        Masked(const InputState& base, bool mouse, bool keys, bool pads) : m_base(base), m_mouse(mouse), m_keys(keys), m_pads(pads) {}
        float value(const InputSource& s, const std::vector<uint32_t>* allowed) const override {
            if (m_mouse && (s.kind == SourceKind::MouseButton || s.kind == SourceKind::MouseMotion || s.kind == SourceKind::MouseWheel)) return 0.0f;
            if (m_keys && s.kind == SourceKind::Key) return 0.0f;
            if (m_pads && (s.kind == SourceKind::GamepadButton || s.kind == SourceKind::GamepadAxis)) return 0.0f;
            return m_base.value(s, allowed);
        }

    private:
        const InputState& m_base;
        bool m_mouse, m_keys, m_pads;
    };
    if (m_mouseMasked && !m_cursorFree && !m_app->window().anyMouseButtonDown()) m_mouseMasked = false;
    const bool typing = m_app && m_app->window().textInputActive();
    for (size_t i = 0; i < m_maps.size(); ++i) {
        const InputState& base = i == 0 && touchEnabled() ? static_cast<const InputState&>(withTouch) : m_devices;
        const Masked masked(base, m_mouseMasked, typing, m_padsTyping);
        m_maps[i]->update(m_mouseMasked || typing || m_padsTyping ? static_cast<const InputState&>(masked) : base, m_now);
    }
    if (!m_maps.empty() && m_maps[0]->pressed(kCursorFree)) setCursorFree(!m_cursorFree);
    // The game took the mouse itself (its bag closed and it grabbed again): it has it back.
    if (m_cursorFree && m_app && m_app->window().mouseCaptured()) {
        m_cursorFree = false;
        m_cursorWasGrabbed = false;
        log::get(name())->info("mouse: the game took it back");
    }
    m_sanity.update(static_cast<double>(platform::ticksNs()) * 1e-9); // same clock as event timestamps
}

void InputModule::frameEnd() { m_devices.endFrame(); }

void InputModule::setCursorFree(bool free) {
    if (!m_app || free == m_cursorFree) return;
    Window& w = m_app->window();
    m_cursorFree = free;
    if (free) {
        m_cursorWasGrabbed = w.mouseCaptured();
        w.setMouseCaptured(false);
        m_mouseMasked = true;
        log::get(name())->info("mouse: free (F1 or F6, a click in the game or a controller button takes it back)");
    } else {
        if (m_cursorWasGrabbed) w.setMouseCaptured(true);
        m_cursorWasGrabbed = false;
        log::get(name())->info("mouse: back to the game");
    }
}

uint32_t InputModule::sanityControl(const khy::InputEvent& e) {
    switch (e.type) {
    case khy::EventType::KeyDown:
    case khy::EventType::KeyUp: return (1u << 28) | (static_cast<uint32_t>(e.key) & 0xFFFFu);
    case khy::EventType::MouseDown:
    case khy::EventType::MouseUp: return (2u << 28) | static_cast<uint32_t>(e.button);
    case khy::EventType::PadButtonDown:
    case khy::EventType::PadButtonUp: return (3u << 28) | ((static_cast<uint32_t>(e.device) & 0xFFFu) << 8) | static_cast<uint32_t>(e.padButton);
    case khy::EventType::PadAxisMove: return (4u << 28) | ((static_cast<uint32_t>(e.device) & 0xFFFu) << 8) | static_cast<uint32_t>(e.padAxis);
    default: return 0;
    }
}

static const InputDevices::Device* nthPad(const InputDevices& devices, int pad) {
    int n = 0;
    for (const auto& d : devices.devices())
        if (d.connected && d.kind == InputDevices::Kind::Gamepad && n++ == pad) return &d;
    return nullptr;
}

int InputModule::padCount() const {
    int n = 0;
    for (const auto& d : m_devices.devices())
        if (d.connected && d.kind == InputDevices::Kind::Gamepad) ++n;
    return n;
}

float InputModule::padAxisValue(PadAxis axis, int pad) const {
    const auto* d = nthPad(m_devices, pad);
    const size_t i = static_cast<size_t>(axis);
    return d && i < d->padAxes.size() ? d->padAxes[i] : 0.0f;
}

std::string InputModule::padName(int pad) const {
    const auto* d = nthPad(m_devices, pad);
    return d ? d->label() : std::string();
}

bool InputModule::screenButtonEvent(const khy::InputEvent& event) {
    auto press = [&](const HeldScreenButton& b, bool down) {
        if (b.player >= 0 && b.player < players()) m_maps[static_cast<size_t>(b.player)]->setScreenButton(b.action, down);
    };
    auto find = [&](float nx, float ny, HeldScreenButton& out) { return m_screenButtonAt && m_screenButtonAt(nx, ny, out.player, out.action); };
    auto windowPoint = [this](float x, float y, float& nx, float& ny) {
        int w = 0, h = 0;
        if (m_app) m_app->window().size(w, h);
        if (w <= 0 || h <= 0) return false;
        nx = x / static_cast<float>(w);
        ny = y / static_cast<float>(h);
        return true;
    };
    switch (event.type) {
    case khy::EventType::TouchDown: {
        HeldScreenButton b;
        if (!find(event.x, event.y, b)) return false;
        press(b, true);
        m_fingerButtons[event.finger] = std::move(b);
        return true;
    }
    case khy::EventType::TouchUp: {
        auto it = m_fingerButtons.find(event.finger);
        if (it == m_fingerButtons.end()) return false;
        press(it->second, false);
        m_fingerButtons.erase(it);
        return true;
    }
    case khy::EventType::MouseDown: {
        if (event.button != khy::MouseButton::Left) return false;
        float nx = 0.0f, ny = 0.0f;
        HeldScreenButton b;
        if (!windowPoint(event.x, event.y, nx, ny) || !find(nx, ny, b)) return false;
        if (event.fromTouch) {
            m_touchMouseOnButton = true; // the finger's own event pressed it
        } else {
            press(b, true);
            m_mouseButton = std::move(b);
        }
        return true;
    }
    case khy::EventType::MouseUp:
        if (event.button != khy::MouseButton::Left) return false;
        if (event.fromTouch && m_touchMouseOnButton) {
            m_touchMouseOnButton = false;
            return true;
        }
        if (!event.fromTouch && m_mouseButton) {
            press(*m_mouseButton, false);
            m_mouseButton.reset();
            return true;
        }
        return false;
    default: return false;
    }
}

void InputModule::onInput(const khy::InputEvent& event) {
    // A free mouse goes back to the game on a click in its view (not on a
    // menu, a panel or the HUD's buttons), or as soon as a controller is used:
    // a pad player has no use for the cursor.
    if (m_cursorFree) {
        if (event.type == khy::EventType::MouseDown && !event.fromTouch && m_app && !m_app->uiCapturesMouse() &&
            !(gui::hasContext() && gui::wantCaptureMouse())) {
            int ww = 0, wh = 0;
            m_app->window().size(ww, wh);
            const bool onUi = m_uiHit && ww > 0 && wh > 0 && m_uiHit(event.x / float(ww), event.y / float(wh));
            if (!onUi) setCursorFree(false);
        } else if (event.type == khy::EventType::PadButtonDown) {
            setCursorFree(false);
        }
    }
    // A press on an on-screen button is the button's, not a click in the game.
    if (!screenButtonEvent(event) && m_app) m_app->feedInputDevices(m_devices);
    // OS timestamps (ns), not frame times: frames would make every human
    // look machine-regular (khy/InputSanity.h).
    const double t = static_cast<double>(event.timestampNs) * 1e-9;
    switch (event.type) {
    case khy::EventType::KeyDown:
    case khy::EventType::KeyUp:
        if (!event.repeat) m_sanity.button(sanityControl(event), event.type == khy::EventType::KeyDown, t);
        break;
    case khy::EventType::MouseDown:
    case khy::EventType::MouseUp:
        m_sanity.button(sanityControl(event), event.type == khy::EventType::MouseDown, t);
        break;
    case khy::EventType::PadButtonDown:
    case khy::EventType::PadButtonUp:
        m_sanity.button(sanityControl(event), event.type == khy::EventType::PadButtonDown, t);
        break;
    case khy::EventType::PadAxisMove:
        m_sanity.axis(sanityControl(event), event.value, t);
        break;
    default: break;
    }

    // Button prompts follow the device that was just used.
    switch (event.type) {
    case khy::EventType::KeyDown:
        // Android's back button is the phone's own, not a keyboard (phone n109: keyboard hints after Back).
        if (!event.repeat && event.key != khy::Key::AcBack) notePromptDevice(0, true, PromptStyle::Keyboard);
        break;
    case khy::EventType::MouseDown:
        if (!event.fromTouch) notePromptDevice(0, true, PromptStyle::Keyboard);
        break;
    case khy::EventType::MouseWheel:
        if (!event.fromTouch) notePromptDevice(0, true, PromptStyle::Keyboard);
        break;
    case khy::EventType::MouseMove:
        // A real push of the mouse, not a jitter or a finger's emulated one.
        if (!event.fromTouch && std::abs(event.dx) + std::abs(event.dy) > 6.0f)
            notePromptDevice(0, true, PromptStyle::Keyboard);
        break;
    case khy::EventType::TouchDown: notePromptDevice(0, false, PromptStyle::Touch); break;
    case khy::EventType::PadButtonDown:
    case khy::EventType::PadAxisMove: {
        const uint32_t which = event.device;
        if (event.type == khy::EventType::PadAxisMove && std::abs(event.value) < 0.5f) break;
        for (const InputDevices::Device& d : m_devices.devices())
            if (d.connected && d.kind == InputDevices::Kind::Gamepad && d.sdlId == which) notePromptDevice(d.ref, false, promptStyleFor(d));
        break;
    }
    default: break;
    }
}

PromptStyle InputModule::promptStyleFor(const InputDevices::Device& d) {
    // The type as opened (SDL_GetGamepadType takes SDL's joystick lock every frame).
    return promptStyleForPad(d.padType, d.vendor, d.product);
}

void InputModule::notePromptDevice(uint32_t deviceRef, bool keyboardOrMouse, PromptStyle style) {
    m_promptTouched = true;
    for (int p = 0; p < players(); ++p) {
        const std::vector<uint32_t>& mine = m_maps[static_cast<size_t>(p)]->devices();
        bool listens = mine.empty() || (deviceRef != 0 && std::find(mine.begin(), mine.end(), deviceRef) != mine.end());
        if (!listens && (keyboardOrMouse || style == PromptStyle::Touch)) {
            // Split screen: the keyboard/mouse and the screen belong to
            // whoever was given a keyboard or mouse.
            for (uint32_t ref : mine)
                if (const InputDevices::Device* d = m_devices.find(ref); d && (d->kind == InputDevices::Kind::Keyboard || d->kind == InputDevices::Kind::Mouse))
                    listens = true;
        }
        if (listens) setPromptStyle(p, style);
    }
}

void InputModule::setPromptStyle(int player, PromptStyle style) {
    PromptStyle& s = m_promptStyles[static_cast<size_t>(player)];
    if (s == style) return;
    s = style;
    ++m_promptSerial;
}

PromptStyle InputModule::promptStyle(int player) const {
    if (m_forcedStyle) return *m_forcedStyle;
    return m_promptStyles[static_cast<size_t>(std::clamp(player, 0, players() - 1))];
}

void InputModule::forcePromptStyle(std::optional<PromptStyle> style) {
    if (style == m_forcedStyle) return;
    m_forcedStyle = style;
    ++m_promptSerial;
}

std::string InputModule::promptRml(const std::string& action, const std::string& label, int player) const {
    const int p = std::clamp(player, 0, players() - 1);
    const InputMap& m = *m_maps[static_cast<size_t>(p)];
    const PromptStyle style = promptStyle(p);
    if (style == PromptStyle::Touch && m_prompts.isTouchButton(m, action)) {
        const ActionDef* def = m.action(action);
        return ButtonPrompts::touchButton(action, !label.empty() ? label : !def->label.empty() ? def->label : action, p,
                                         ButtonPrompts::touchColour(m, action));
    }
    std::vector<ButtonPrompts::Glyph> g = m.action(action) ? m_prompts.actionGlyphs(style, m, action) : m_prompts.namedGlyphs(style, action);
    return m_prompts.rml(g, label);
}

std::string InputModule::promptText(const std::string& text, int player) const {
    const int p = std::clamp(player, 0, players() - 1);
    return m_prompts.format(promptStyle(p), *m_maps[static_cast<size_t>(p)], text, p);
}

void InputModule::shutdown() {
    if (m_app && m_claimId) m_app->removeEventClaim(m_claimId);
    m_claimId = 0;
    m_virtual.clear(); // unplugs them
    m_devices.shutdown();
}

} // namespace khy
