#include "khy/DemoControls.h"
#include "khy/InputDevices.h"
#include "khy/InputKeys.h"
#include "khy/TouchControls.h"

#include "khy/modules/InputModule.h"


#include <algorithm>
#include <cstdio>
#include <string_view>

namespace khy::demo_controls {

namespace {

using IM = InputModule;

// Contexts that are on together while a demo is played: the game's own
// actions and the settings panel's toggle. "ui" (menu navigation) only
// runs while a menu has the controls.
bool playContext(const std::string& c) { return c == "game" || c == "panel"; }

// Presses a player tells apart on one button: down (press, held, toggle,
// release all react at once), a hold, a tap, a double tap.
// A press fires as the button goes down, so a hold of the same button
// starts with it: only a tap (fires on a quick release) is told apart
// from a hold.
int pressKind(Trigger t) {
    switch (t) {
    case Trigger::Tap: return 2;
    case Trigger::DoubleTap: return 3;
    default: return 0;
    }
}

// A held key that another action uses as its chord's modifier: holding
// Shift to sprint and pressing Tab would go back a scene.
bool heldUse(Trigger t) { return t == Trigger::Continuous || t == Trigger::Hold || t == Trigger::Press || t == Trigger::Toggle; }

bool sameSource(const InputSource& a, const InputSource& b) {
    if (a.kind != b.kind || a.code != b.code || (a.device != 0 && b.device != 0 && a.device != b.device)) return false;
    // Two halves of one axis are two controls (left and right on a stick).
    return a.half == 0 || b.half == 0 || a.half == b.half;
}

bool sameMods(const std::vector<InputSource>& a, const std::vector<InputSource>& b) {
    if (a.size() != b.size()) return false;
    return std::all_of(a.begin(), a.end(), [&](const InputSource& s) { return std::find(b.begin(), b.end(), s) != b.end(); });
}

void defineIfMissing(InputMap& m, const ActionDef& def) {
    if (!m.action(def.id)) m.defineAction(def);
}

} // namespace

std::string itemAction(int index) { return "item." + std::to_string(index + 1); }

bool isKeyboardMouse(const InputSource& s) {
    return s.kind == SourceKind::Key || s.kind == SourceKind::MouseButton || s.kind == SourceKind::MouseWheel ||
           s.kind == SourceKind::MouseMotion;
}

const std::vector<std::string>& basics() {
    static const std::vector<std::string> list = { "move", "look", "sprint", "jump", "fire", "aim", kUse, "interact",
                                                   kItemNext, kItemPrev, kSceneNext, kScenePrev, kReset };
    return list;
}

namespace {
// The camera is the mouse ("look") on a keyboard and the right stick
// ("look.rate") on a controller: one basic, two actions.
const char* padTwin(const std::string& action) { return action == "look" ? "look.rate" : action.c_str(); }
} // namespace

void define(InputMap& m) {
    if (!m.action("move")) IM::defineCharacterActions(m);
    defineIfMissing(m, { kUse, "Second action (set off, drop another)", "Combat" });
    defineIfMissing(m, { kItemNext, "Next item", "Items" });
    defineIfMissing(m, { kItemPrev, "Previous item", "Items" });
    for (int i = 0; i < 9; ++i) defineIfMissing(m, { itemAction(i), "Item " + std::to_string(i + 1), "Items" });
    defineIfMissing(m, { kSceneNext, "Next scene", "Scenes" });
    defineIfMissing(m, { kScenePrev, "Previous scene", "Scenes" });
    defineIfMissing(m, { kReset, "Start the scene again", "Scenes" });
    defineIfMissing(m, { kCloser, "Camera closer / further (hold)", "Camera", "game", ActionType::Axis1D, true });
    defineIfMissing(m, { kBar, "Controls bar: big / small", "Menus" });
    // In "panel": still heard while the wheel has switched "game" off.
    defineIfMissing(m, { kWheel, "Tool wheel (hold)", "Items", "panel" });
    defineIfMissing(m, { kWheelMouse, "Tool wheel: point (mouse)", "Items", kWheelContext, ActionType::Axis2D, false });
    defineIfMissing(m, { kWheelStick, "Tool wheel: point (stick)", "Items", kWheelContext, ActionType::Axis2D, true });

    auto bindOnce = [&](const char* action, auto&& add) {
        if (m.bindingsFor(action).empty()) add();
    };
    bindOnce(kUse, [&] {
        m.addBinding(IM::bind(kUse, IM::key(khy::Key::F)));
        m.addBinding(IM::bind(kUse, IM::pad(khy::PadButton::West)));
    });
    // Keys without Shift: Shift is held to sprint, and Shift+Q would then
    // turn every Q into "previous". Z and X sit side by side like the d-pad.
    bindOnce(kItemNext, [&] {
        m.addBinding(IM::bind(kItemNext, IM::key(khy::Key::Q)));
        m.addBinding(IM::bind(kItemNext, IM::key(khy::Key::X)));
        m.addBinding(IM::bind(kItemNext, IM::pad(khy::PadButton::DpadRight)));
    });
    bindOnce(kItemPrev, [&] {
        m.addBinding(IM::bind(kItemPrev, IM::key(khy::Key::Z)));
        m.addBinding(IM::bind(kItemPrev, IM::pad(khy::PadButton::DpadLeft)));
    });
    for (int i = 0; i < 9; ++i) {
        const std::string id = itemAction(i);
        if (m.bindingsFor(id).empty()) m.addBinding(IM::bind(id, IM::key(static_cast<khy::Key>(khy::asInt(khy::Key::Num1) + i))));
    }
    bindOnce(kSceneNext, [&] {
        m.addBinding(IM::bind(kSceneNext, IM::key(khy::Key::Tab)));
        m.addBinding(IM::bind(kSceneNext, IM::pad(khy::PadButton::RightShoulder)));
    });
    bindOnce(kScenePrev, [&] {
        // Page Up: the key left of 1 (`) is the panel's hide key now (task 218-9), and Shift+Tab: see Z above.
        m.addBinding(IM::bind(kScenePrev, IM::key(khy::Key::PageUp)));
        // A tap: LB held is the tool wheel.
        Binding lb = IM::bind(kScenePrev, IM::pad(khy::PadButton::LeftShoulder), Trigger::Tap);
        lb.tapTime = 0.3f;
        m.addBinding(lb);
    });
    bindOnce(kWheel, [&] {
        Binding lb = IM::bind(kWheel, IM::pad(khy::PadButton::LeftShoulder), Trigger::Hold);
        lb.holdTime = 0.3f;
        m.addBinding(lb);
        m.addBinding(IM::bind(kWheel, IM::key(khy::Key::G), Trigger::Continuous));
    });
    bindOnce(kWheelMouse, [&] {
        Binding mx = IM::bind(kWheelMouse, { SourceKind::MouseMotion, 0, 0, 0 }, Trigger::Continuous);
        Binding my = IM::bind(kWheelMouse, { SourceKind::MouseMotion, 0, 1, 0 }, Trigger::Continuous);
        my.component = 1; // down is +y, as on the screen
        m.addBinding(mx);
        m.addBinding(my);
    });
    bindOnce(kWheelStick, [&] {
        Binding rs = IM::bind(kWheelStick, IM::padAxis(khy::PadAxis::RightX), Trigger::Continuous);
        rs.sourceY = IM::padAxis(khy::PadAxis::RightY); // SDL's y is down, as on the screen
        m.addBinding(rs);
    });
    bindOnce(kReset, [&] {
        m.addBinding(IM::bind(kReset, IM::key(khy::Key::R)));
        // Held a second: a quick press of Y is "interact", never a reset by accident.
        Binding y = IM::bind(kReset, IM::pad(khy::PadButton::North), Trigger::Hold);
        y.holdTime = 1.0f;
        m.addBinding(y);
        // Then "interact" on Y fires on a quick release (a tap), not as Y
        // goes down: a hold to start again must not interact first.
        std::vector<Binding> in;
        for (size_t i : m.bindingsFor("interact")) in.push_back(m.bindings()[i]);
        auto onY = [](const Binding& b) {
            return b.source.kind == SourceKind::GamepadButton && b.source.code == khy::asInt(khy::PadButton::North) && b.trigger == Trigger::Press && b.modifiers.empty();
        };
        if (std::any_of(in.begin(), in.end(), onY)) {
            m.clearBindings("interact");
            for (Binding b : in) {
                if (onY(b)) {
                    b.trigger = Trigger::Tap;
                    b.tapTime = 0.35f;
                }
                m.addBinding(b);
            }
        }
    });
    bindOnce(kCloser, [&] {
        Binding in = IM::bind(kCloser, IM::pad(khy::PadButton::DpadUp), Trigger::Continuous);
        Binding out = IM::bind(kCloser, IM::pad(khy::PadButton::DpadDown), Trigger::Continuous);
        out.scale = -1.0f;
        m.addBinding(in);
        m.addBinding(out);
    });
    bindOnce(kBar, [&] { m.addBinding(IM::bind(kBar, IM::key(khy::Key::H))); });
}

std::string describe(const InputSource& s) {
    char buf[96];
    switch (s.kind) {
    case SourceKind::Key: {
        const std::string n = keyName(static_cast<khy::Key>(s.code));
        std::snprintf(buf, sizeof(buf), "key %s", !n.empty() ? n.c_str() : std::to_string(s.code).c_str());
        return buf;
    }
    case SourceKind::MouseButton: {
        static const char* names[] = { "?", "left", "middle", "right", "back", "forward" };
        std::snprintf(buf, sizeof(buf), "mouse %s", s.code >= 1 && s.code <= 5 ? names[s.code] : std::to_string(s.code).c_str());
        return buf;
    }
    case SourceKind::MouseWheel: return s.code == 0 ? "mouse wheel" : "mouse wheel sideways";
    case SourceKind::MouseMotion: return s.code == 0 ? "mouse x" : "mouse y";
    case SourceKind::GamepadButton: {
        const std::string n = padButtonName(static_cast<khy::PadButton>(s.code));
        std::snprintf(buf, sizeof(buf), "pad %s", !n.empty() ? n.c_str() : std::to_string(s.code).c_str());
        return buf;
    }
    case SourceKind::GamepadAxis: {
        const std::string n = padAxisName(static_cast<khy::PadAxis>(s.code));
        std::snprintf(buf, sizeof(buf), "pad %s%s", !n.empty() ? n.c_str() : std::to_string(s.code).c_str(), s.half > 0 ? "+" : s.half < 0 ? "-" : "");
        return buf;
    }
    default: std::snprintf(buf, sizeof(buf), "%s %d", toString(s.kind), s.code); return buf;
    }
}

std::vector<std::string> describe(const InputMap& m) {
    std::vector<std::string> out;
    for (const Binding& b : m.bindings()) {
        const ActionDef* def = m.action(b.action);
        std::string src;
        for (const InputSource& mod : b.modifiers) src += describe(mod) + " + ";
        src += describe(b.source);
        if (b.sourceY.valid()) src += " / " + describe(b.sourceY);
        out.push_back(b.action + "  \"" + (def ? def->label : std::string()) + "\"  " + (def ? def->context : std::string("?")) + "  " + src + "  " +
                      toString(b.trigger));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::pair<std::string, std::string>> touchLabels(const std::vector<std::string>& buttons,
                                                             const std::vector<std::pair<std::string, std::string>>& prompts,
                                                             const std::string& itemsTitle, const std::string& itemsNext) {
    // ASCII only: the first byte of a UTF-8 letter is left as it is.
    auto capital = [](std::string s) {
        if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
        return s;
    };
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& b : buttons) {
        auto p = std::find_if(prompts.begin(), prompts.end(), [&](const auto& pr) { return pr.first == b && !pr.second.empty(); });
        if (p != prompts.end()) out.emplace_back(b, capital(p->second));
        else if (b == kItemNext && !itemsNext.empty())
            out.emplace_back(b, "Next: " + itemsNext);
        else if (b == kItemNext && !itemsTitle.empty()) {
            std::string t = itemsTitle;
            if (t.size() > 1 && t[0] >= 'A' && t[0] <= 'Z' && !(t[1] >= 'A' && t[1] <= 'Z')) t[0] = static_cast<char>(t[0] - 'A' + 'a'); // "Tool", not "LOD"
            out.emplace_back(b, "Next " + t);
        }
    }
    return out;
}

std::vector<std::string> touchButtons(const InputMap& m, const std::vector<std::string>& prompted, bool items, bool scenes) {
    const std::vector<std::string> pressable = TouchControls::buttonActions(m);
    auto canPress = [&](const std::string& a) { return std::find(pressable.begin(), pressable.end(), a) != pressable.end(); };
    std::vector<std::string> out;
    auto add = [&](const std::string& a) {
        if (canPress(a) && std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
    };
    // The lists' buttons and reset go after the demo's own: next only
    // (it wraps round), so "before" needs no button of its own.
    bool reset = false;
    for (const std::string& a : prompted) {
        if (a == kReset) reset = true;
        else if (a == kItemNext || a == kItemPrev) items = true;
        else if (a == kSceneNext || a == kScenePrev) scenes = true;
        else add(a);
    }
    if (items) add(kItemNext);
    if (scenes) add(kSceneNext);
    if (reset) add(kReset);
    return out;
}

std::vector<std::string> audit(const InputMap& m, const std::vector<std::string>& allowed, bool checkBasics) {
    std::vector<std::string> problems;
    for (const std::string& a : checkBasics ? basics() : std::vector<std::string>{}) {
        const std::string twin = padTwin(a);
        if (!m.action(a) || !m.action(twin)) {
            problems.push_back("basic action '" + (m.action(a) ? twin : a) + "' is not defined");
            continue;
        }
        bool kbm = false, pad = false;
        for (size_t i : m.bindingsFor(a)) kbm = kbm || isKeyboardMouse(m.bindings()[i].source);
        for (size_t i : m.bindingsFor(twin)) pad = pad || !isKeyboardMouse(m.bindings()[i].source);
        if (!kbm) problems.push_back("basic action '" + a + "' has no keyboard or mouse binding");
        if (!pad) problems.push_back("basic action '" + a + "' has no controller binding");
    }
    // "fly.*" matches every action that starts with "fly.".
    auto matches = [](std::string_view pattern, const std::string& action) {
        if (!pattern.empty() && pattern.back() == '*') return action.compare(0, pattern.size() - 1, pattern.substr(0, pattern.size() - 1)) == 0;
        return pattern == action;
    };
    auto isAllowed = [&](const std::string& a, const std::string& b) {
        for (const std::string& pair : allowed) {
            const size_t bar = pair.find('|');
            if (bar == std::string::npos) continue;
            const std::string_view x = std::string_view(pair).substr(0, bar), y = std::string_view(pair).substr(bar + 1);
            if ((matches(x, a) && matches(y, b)) || (matches(x, b) && matches(y, a))) return true;
        }
        return false;
    };
    const std::vector<Binding>& bs = m.bindings();
    for (size_t i = 0; i < bs.size(); ++i) {
        const ActionDef* di = m.action(bs[i].action);
        if (!di || !playContext(di->context)) continue;
        for (size_t j = i + 1; j < bs.size(); ++j) {
            const ActionDef* dj = m.action(bs[j].action);
            if (!dj || !playContext(dj->context) || bs[i].action == bs[j].action) continue;
            // Mouse motion feeds "look" and anything else that wants it (a drone's turn): not a press.
            if (bs[i].source.kind == SourceKind::MouseMotion) continue;
            // A stick binding is two axes (source and sourceY): any of them shared counts.
            auto shares = [](const Binding& a, const Binding& b) {
                for (const InputSource* x : { &a.source, &a.sourceY })
                    for (const InputSource* y : { &b.source, &b.sourceY })
                        if (x->valid() && y->valid() && sameSource(*x, *y)) return true;
                return false;
            };
            if (!shares(bs[i], bs[j]) || !sameMods(bs[i].modifiers, bs[j].modifiers)) continue;
            if (pressKind(bs[i].trigger) != pressKind(bs[j].trigger)) continue;
            if (isAllowed(bs[i].action, bs[j].action)) continue;
            problems.push_back("'" + bs[i].action + "' and '" + bs[j].action + "' are both on " + describe(bs[i].source));
        }
    }
    // A chord whose modifier another action holds on its own (Shift+Tab
    // while Shift sprints).
    for (const Binding& chord : bs) {
        const ActionDef* dc = m.action(chord.action);
        if (!dc || !playContext(dc->context)) continue;
        for (const InputSource& mod : chord.modifiers)
            for (const Binding& b : bs) {
                const ActionDef* db = m.action(b.action);
                if (!db || !playContext(db->context) || b.action == chord.action || !b.modifiers.empty() || !heldUse(b.trigger)) continue;
                if (!sameSource(b.source, mod) || isAllowed(chord.action, b.action)) continue;
                problems.push_back("'" + chord.action + "' needs " + describe(mod) + ", which is '" + b.action + "' on its own");
            }
    }
    return problems;
}

int Cycle::step(int current, int count, int step) {
    if (count <= 0) return 0;
    const int c = std::clamp(current, 0, count - 1);
    return ((c + step) % count + count) % count;
}

int Cycle::fromInput(const InputMap& m, int current, int count, bool scenes) {
    if (count <= 0) return current;
    if (m.pressed(scenes ? kSceneNext : kItemNext)) return step(current, count, 1);
    if (m.pressed(scenes ? kScenePrev : kItemPrev)) return step(current, count, -1);
    if (!scenes)
        for (int i = 0; i < std::min(count, 9); ++i)
            if (m.pressed(itemAction(i))) return i;
    return current;
}

} // namespace khy::demo_controls
