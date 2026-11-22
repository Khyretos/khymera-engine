#include "InputScreen.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/OrbitCameraModule.h"
#include "kke/modules/UiModule.h"
#include "kke/ui/Page.h"

#include <algorithm>
#include <cmath>
#include <typeindex>
#include <cstdio>

namespace kke_demo {

using kke::Binding;
using kke::InputModule;
using kke::InputSource;
using kke::SourceKind;
using kke::Trigger;

namespace {

std::string fmt2(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%+.2f", static_cast<double>(v));
    return b;
}

std::string pct(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.1f%%", static_cast<double>(v));
    return b;
}

InputScreen::AxisView axisView(const std::string& name, float v, bool centered = true) {
    InputScreen::AxisView a;
    a.name = name;
    a.value = fmt2(v);
    v = std::clamp(v, -1.0f, 1.0f);
    if (centered) {
        a.left = pct(50.0f + std::min(v, 0.0f) * 50.0f);
        a.width = pct(std::abs(v) * 50.0f);
    } else { // triggers: 0..1 from the left
        a.left = "0%";
        a.width = pct(std::max(v, 0.0f) * 100.0f);
    }
    return a;
}

std::string triggerLabel(const Binding& b) {
    char buf[48];
    switch (b.trigger) {
    case Trigger::Press: return "press";
    case Trigger::Release: return "release";
    case Trigger::Hold: std::snprintf(buf, sizeof(buf), "hold %.2fs", static_cast<double>(b.holdTime)); return buf;
    case Trigger::Tap: return "tap";
    case Trigger::DoubleTap: return "double tap";
    case Trigger::Continuous: return "while held";
    case Trigger::Toggle: return "toggle";
    }
    return "?";
}

const char* kPadButtonShort[] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB", "Up", "Down", "Left", "Right",
                                  "Misc/QAM", "R4", "L4", "R5", "L5", "Touch", "M2", "M3", "M4", "M5", "M6" };

} // namespace

std::vector<kke::ModuleDependency> InputScreen::dependencies() const {
    return { { std::type_index(typeid(kke::InputModule)), true, "devices and bindings" },
             { std::type_index(typeid(kke::UiModule)), true, "the input screen is a page (input.rml)" } };
}

// The standard character actions plus a few Tarkov-style extras, so every
// trigger type has something to try.
void InputScreen::defineGameActions() {
    kke::InputMap& m = m_input->map(0);
    InputModule::defineCharacterActions(m);
    auto def = [&](const char* id, const char* label, const char* cat) { m.defineAction({ id, label, cat, "game" }); };
    def("lean.left", "Lean left", "Movement");
    def("lean.right", "Lean right", "Movement");
    def("reload", "Reload", "Combat");
    def("reload.quick", "Quick reload (drop mag)", "Combat");
    def("ammo.check", "Check ammo", "Combat");
    def("inventory", "Inventory", "Interface");
    auto add = [&](const Binding& b) { m.addBinding(b); };
    add(InputModule::bind("lean.left", InputModule::key(kke::Key::Q), Trigger::Hold));
    add(InputModule::bind("lean.right", InputModule::key(kke::Key::E), Trigger::Hold));
    add(InputModule::bind("reload", InputModule::key(kke::Key::R), Trigger::Tap));
    add(InputModule::bind("reload.quick", InputModule::key(kke::Key::R), Trigger::DoubleTap));
    add(InputModule::bind("reload", InputModule::pad(kke::PadButton::West), Trigger::Tap));
    add(InputModule::bind("reload.quick", InputModule::pad(kke::PadButton::West), Trigger::DoubleTap));
    Binding ammo = InputModule::bind("ammo.check", InputModule::key(kke::Key::T));
    ammo.modifiers = { InputModule::key(kke::Key::LeftAlt) }; // Tarkov's Alt+T
    add(ammo);
    Binding ammoPad = InputModule::bind("ammo.check", InputModule::pad(kke::PadButton::West), Trigger::Hold);
    ammoPad.holdTime = 0.5f;
    add(ammoPad);
    add(InputModule::bind("inventory", InputModule::key(kke::Key::Tab)));
    add(InputModule::bind("inventory", InputModule::pad(kke::PadButton::Back)));

    // The inventory's "use" (drink, eat) for the focused item: pad X or U
    // (the mouse double-clicks). A ui action, so it works on the menus.
    m.defineAction({ "inv.use", "Use item", "Inventory", "ui" });
    add(InputModule::bind("inv.use", InputModule::key(kke::Key::U)));
    add(InputModule::bind("inv.use", InputModule::pad(kke::PadButton::West)));

    // The 3D view behind the menus on a controller: the right stick turns
    // it and the triggers zoom (RT closer, LT further). The d-pad and the
    // left stick move the menu focus, so the camera leaves them alone:
    // camera.zoom is defined here first, and camera.pan gets no pad binding.
    if (auto* camera = m_app->getModule<kke::OrbitCameraModule>()) {
        m.defineAction({ "camera.zoom", "Camera closer / further", "Camera", "game", kke::ActionType::Axis1D, true });
        Binding in = InputModule::bind("camera.zoom", InputModule::padAxis(kke::PadAxis::RightTrigger), Trigger::Continuous);
        Binding out = InputModule::bind("camera.zoom", InputModule::padAxis(kke::PadAxis::LeftTrigger), Trigger::Continuous);
        in.deadzone = out.deadzone = 0.1f;
        out.scale = -1.0f;
        add(in);
        add(out);
        camera->setPadControls(true);
        m.clearBindings("camera.pan");
    }
    m_input->commitDefaults();
}

void InputScreen::init(kke::Application& app) {
    m_app = &app;
    m_input = app.getModule<kke::InputModule>();
    defineGameActions();

    using kke::ui::Args;
    using kke::ui::Value;
    m_page = std::make_unique<kke::ui::Page>(app, "input");
    kke::ui::Page& p = *m_page;
    for (const char* name : { "devices", "buttons", "pad_buttons", "hats", "axes", "actions" }) p.declare(name, Value::list());
    for (const char* name : { "selected", "selected_name", "selected_key", "alias", "sensors", "touch", "capture_hint", "last_input", "status" }) p.declare(name, std::string());
    p.declare("capturing", false);
    p.onChange("alias", [this](const Value& v) { m_alias = v.asText(); });

    auto arg = [](const Args& a, size_t i) { return i < a.size() ? a[i].asText() : std::string(); };
    auto argInt = [](const Args& a, size_t i) { return i < a.size() ? a[i].asInt() : -1; };
    p.on("select_device", [this, arg](const Args& a) {
        m_selected = arg(a, 0);
        if (const auto* d = m_input->devices().find(static_cast<uint32_t>(std::stoul(m_selected.empty() ? "0" : m_selected))))
            m_alias = d->alias;
    });
    p.on("identify", [this, arg](const Args& a) { m_input->devices().identify(static_cast<uint32_t>(std::stoul(arg(a, 0)))); });
    p.on("rename", [this](const Args&) {
        if (m_selected.empty()) return;
        m_input->devices().setAlias(static_cast<uint32_t>(std::stoul(m_selected)), m_alias);
        m_status = m_alias.empty() ? "Name cleared (save to keep)" : "Named '" + m_alias + "' (save to keep)";
    });
    p.on("swap_twin", [this](const Args&) {
        if (m_selected.empty()) return;
        auto& devs = m_input->devices();
        const uint32_t ref = static_cast<uint32_t>(std::stoul(m_selected));
        const auto* d = devs.find(ref);
        if (!d || d->duplicateCount < 2) return;
        for (const auto& o : devs.devices())
            if (o.ref != ref && o.connected && o.name == d->name && o.vendor == d->vendor && o.product == d->product) {
                devs.swapIdentities(ref, o.ref);
                m_selected = std::to_string(o.ref);
                m_status = "Swapped: the two identical devices traded names and bindings (save to keep)";
                break;
            }
    });
    p.on("bind", [this, arg](const Args& a) { startCapture(arg(a, 0) + (a.size() > 1 ? "|" + arg(a, 1) : "")); });
    p.on("cancel_capture", [this](const Args&) { m_input->devices().cancelCapture(); });
    p.on("unbind", [this, argInt](const Args& a) {
        m_input->map(0).removeBinding(static_cast<size_t>(argInt(a, 0)));
        m_input->map(0).resetStates();
    });
    p.on("cycle_trigger", [this, argInt](const Args& a) {
        const int i = argInt(a, 0);
        auto& m = m_input->map(0);
        if (i < 0 || i >= static_cast<int>(m.bindings().size())) return;
        static const Trigger order[] = { Trigger::Press, Trigger::Hold, Trigger::Tap, Trigger::DoubleTap, Trigger::Toggle, Trigger::Release, Trigger::Continuous };
        Binding& b = m.binding(static_cast<size_t>(i));
        size_t k = 0;
        while (k < std::size(order) && order[k] != b.trigger) ++k;
        b.trigger = order[(k + 1) % std::size(order)];
        m.resetStates();
    });
    p.on("reset_action", [this, arg](const Args& a) { m_input->map(0).restoreDefaults(arg(a, 0)); });
    p.on("reset_all", [this](const Args&) {
        m_input->map(0).restoreDefaults();
        m_status = "All bindings back to defaults (save to keep)";
    });
    p.on("left_handed", [this](const Args&) {
        InputModule::mirrorKeyboard(m_input->map(0));
        m_status = "Keyboard mirrored for the left hand (WASD -> OKL;, Shift -> Right Shift ...). Press again to mirror back. Save to keep.";
    });
    p.on("save", [this](const Args&) { m_status = m_input->save() ? "Saved to " + m_input->path() : "Could not write " + m_input->path(); });
    p.on("reload", [this](const Args&) {
        m_input->map(0).restoreDefaults();
        m_status = m_input->load() ? "Reloaded " + m_input->path() : "No saved bindings: using defaults";
    });
    if (!p.load("ui/input.rml")) m_page.reset();
}

void InputScreen::sync() {
    if (!m_page) return;
    using kke::ui::Value;
    kke::ui::Page& p = *m_page;
    auto cells = [](const std::vector<Cell>& v) {
        Value list = Value::list();
        for (const Cell& c : v) {
            Value o = Value::object();
            o["name"] = c.name; o["on"] = c.on;
            list.push(std::move(o));
        }
        return list;
    };
    Value devices = Value::list();
    for (const DeviceView& d : m_devices) {
        Value o = Value::object();
        o["ref"] = d.ref; o["label"] = d.label; o["type"] = d.type; o["info"] = d.info; o["twin"] = d.twin;
        o["active"] = d.active; o["selected"] = d.selected; o["connected"] = d.connected; o["rumble"] = d.rumble;
        devices.push(std::move(o));
    }
    Value axes = Value::list();
    for (const AxisView& a : m_axes) {
        Value o = Value::object();
        o["name"] = a.name; o["value"] = a.value; o["left"] = a.left; o["width"] = a.width;
        axes.push(std::move(o));
    }
    Value actions = Value::list();
    for (const ActionView& a : m_actions) {
        Value o = Value::object();
        o["id"] = a.id; o["label"] = a.label; o["category"] = a.category; o["value"] = a.value; o["type"] = a.type;
        o["held"] = a.held; o["flash"] = a.flash; o["first"] = a.first;
        Value binds = Value::list();
        for (const BindView& b : a.bindings) {
            Value bo = Value::object();
            bo["index"] = b.index; bo["text"] = b.text; bo["trigger"] = b.trigger; bo["conflict"] = b.conflict;
            binds.push(std::move(bo));
        }
        o["bindings"] = std::move(binds);
        actions.push(std::move(o));
    }
    p.set("devices", std::move(devices));
    p.set("selected", m_selected);
    p.set("selected_name", m_selectedName);
    p.set("selected_key", m_selectedKey);
    p.set("alias", m_alias);
    p.set("buttons", cells(m_buttons));
    p.set("pad_buttons", cells(m_padButtons));
    p.set("hats", cells(m_hats));
    p.set("axes", std::move(axes));
    p.set("sensors", m_sensors);
    p.set("touch", m_touch);
    p.set("actions", std::move(actions));
    p.set("capturing", m_capturing);
    p.set("capture_hint", m_captureHint);
    p.set("last_input", m_lastInput);
    p.set("status", m_status);
}

void InputScreen::startCapture(const std::string& spec) {
    m_captureAction = spec;
    const std::string id = spec.substr(0, spec.find('|'));
    const kke::ActionDef* def = m_input->map(0).action(id);
    if (!def) return;
    kke::InputDevices::CaptureOptions o;
    o.allowMouseMotion = def->type != kke::ActionType::Button;
    o.allowGyro = def->type != kke::ActionType::Button;
    m_input->devices().beginCapture(o);
    m_capturing = true;
    // While listening, nothing else reacts to what you press.
    m_input->map(0).setContextEnabled("game", false);
    m_input->map(0).setContextEnabled("ui", false);
    m_captureHint = "Binding '" + def->label + "': press a key, button, hat or combination (hold modifiers first), release to finish." +
                    (o.allowMouseMotion ? " Move the mouse, a stick or turn the controller to bind an axis." : "") + " Esc cancels.";
}

void InputScreen::finishCapture() {
    auto& devs = m_input->devices();
    auto& map = m_input->map(0);
    map.setContextEnabled("game", true);
    map.setContextEnabled("ui", true);
    map.resetStates();
    m_capturing = false;
    if (devs.captureStatus() != kke::InputDevices::CaptureStatus::Done) {
        m_status = "Cancelled";
        devs.cancelCapture();
        return;
    }
    const auto cap = devs.captured();
    const std::string id = m_captureAction.substr(0, m_captureAction.find('|'));
    const std::string dir = m_captureAction.find('|') == std::string::npos ? "" : m_captureAction.substr(m_captureAction.find('|') + 1);
    const kke::ActionDef* def = map.action(id);
    if (!def) return;
    Binding b;
    b.action = id;
    b.source = cap.source;
    b.modifiers = cap.modifiers;
    b.trigger = def->type == kke::ActionType::Button ? Trigger::Press : Trigger::Continuous;
    const bool axis = cap.source.kind == SourceKind::GamepadAxis || cap.source.kind == SourceKind::JoyAxis;
    if (def->type != kke::ActionType::Button) {
        if (dir == "down" || dir == "left" || dir == "neg") b.scale = -1.0f;
        if (dir == "up" || dir == "down") b.component = 1;
    }
    if (def->type == kke::ActionType::Axis2D && axis) {
        // A stick: bind both of its axes as one 2D binding.
        const int base = cap.source.code - cap.source.code % 2;
        b.source = { cap.source.kind, cap.source.device, base, 0 };
        b.sourceY = { cap.source.kind, cap.source.device, base + 1, 0 };
        b.deadzone = 0.15f;
        b.invert = true;
        b.scale = 1.0f;
        b.component = 0;
    } else if (def->type == kke::ActionType::Axis2D && (cap.source.kind == SourceKind::MouseMotion || cap.source.kind == SourceKind::Gyro)) {
        // Mouse / gyro: both axes (x = yaw, y = pitch).
        const bool gyro = cap.source.kind == SourceKind::Gyro;
        Binding x = b, y = b;
        x.source = { cap.source.kind, cap.source.device, gyro ? 1 : 0, 0 };
        y.source = { cap.source.kind, cap.source.device, gyro ? 0 : 1, 0 };
        x.scale = y.scale = gyro ? 1.0f / 180.0f : 1.0f; // gyro deg/s -> "full stick" at 180 deg/s
        x.component = 0;
        y.component = 1;
        x.invert = gyro; // turning left is +yaw
        y.invert = !gyro;
        map.addBinding(x);
        map.addBinding(y);
        m_status = "Bound " + devs.describe(x.source) + " + " + devs.describe(y.source) + " to " + def->label;
        return;
    } else if (def->type == kke::ActionType::Axis1D && axis) {
        b.source.half = 0;
        b.deadzone = 0.08f;
    }
    map.addBinding(b);
    std::string text;
    for (const InputSource& m : b.modifiers) text += devs.describe(m) + " + ";
    m_status = "Bound " + text + devs.describe(b.source) + " to " + def->label;
}

void InputScreen::frameStart(const kke::UpdateContext&) {
    if (m_capturing && m_input->devices().captureStatus() != kke::InputDevices::CaptureStatus::Listening) finishCapture();
}

void InputScreen::refreshDevices() {
    const auto& devs = m_input->devices();
    // determinism: ok (device activity times come from the OS clock; this screen only shows them)
    const double now = static_cast<double>(SDL_GetTicksNS()) * 1e-9;
    m_devices.clear();
    // Pads and sticks first, then keyboards and mice.
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& d : devs.devices()) {
            const bool joy = d.kind == kke::InputDevices::Kind::Gamepad || d.kind == kke::InputDevices::Kind::Joystick;
            if ((pass == 0) != joy) continue;
            if (!joy && (!d.connected || d.sdlId == 0)) continue; // 0 = the catch-all for id-less events
            DeviceView v;
            v.ref = std::to_string(d.ref);
            v.label = d.label();
            v.type = d.typeName;
            v.connected = d.connected;
            v.rumble = d.hasRumble || d.hasLed;
            v.active = d.lastActivity >= 0.0 && now - d.lastActivity < 0.3;
            v.selected = v.ref == m_selected;
            if (joy) {
                char buf[160];
                std::snprintf(buf, sizeof(buf), "%04x:%04x  %d buttons, %d axes, %d hats%s%s%s%s", d.vendor, d.product, d.numButtons, d.numAxes, d.numHats,
                              d.hasGyro ? ", gyro" : "", d.hasAccel ? ", accel" : "", d.numTouchpads ? ", touchpad" : "", d.connected ? "" : "  (disconnected)");
                v.info = buf;
                if (d.isSteamVirtual) v.info += "  Steam Input virtual pad: disable Steam Input for this game to see the real device";
            }
            if (d.duplicateCount > 1) v.twin = "identical #" + std::to_string(d.duplicateIndex + 1) + " of " + std::to_string(d.duplicateCount);
            m_devices.push_back(std::move(v));
        }
    if (m_selected.empty() || !devs.find(static_cast<uint32_t>(std::stoul(m_selected)))) {
        if (const auto* d = devs.lastActive()) m_selected = std::to_string(d->ref);
    }
}

void InputScreen::refreshLive() {
    m_buttons.clear();
    m_padButtons.clear();
    m_hats.clear();
    m_axes.clear();
    m_sensors.clear();
    m_touch.clear();
    const auto* d = m_selected.empty() ? nullptr : m_input->devices().find(static_cast<uint32_t>(std::stoul(m_selected)));
    if (!d) {
        m_selectedName = "No controller selected";
        m_selectedKey.clear();
        return;
    }
    m_selectedName = d->label() + "  (" + d->name + ")";
    m_selectedKey = d->stableKey;
    if (d->kind == kke::InputDevices::Kind::Keyboard) {
        for (size_t k = 0; k < d->keys.size(); ++k)
            if (d->keys[k]) m_buttons.push_back({ SDL_GetScancodeName(static_cast<SDL_Scancode>(k)), true });
        return;
    }
    if (d->kind == kke::InputDevices::Kind::Mouse) {
        static const char* names[] = { "", "Left", "Middle", "Right", "Back", "Forward" };
        for (int b = 1; b <= 5; ++b) m_buttons.push_back({ names[b], d->mouseButtons[static_cast<size_t>(b)] != 0 });
        return;
    }
    if (d->gamepad) {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (SDL_GamepadHasButton(d->gamepad, static_cast<SDL_GamepadButton>(b)))
                m_padButtons.push_back({ kPadButtonShort[b], d->padButtons[static_cast<size_t>(b)] != 0 });
        static const char* an[] = { "Left X", "Left Y", "Right X", "Right Y", "LT", "RT" };
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
            if (SDL_GamepadHasAxis(d->gamepad, static_cast<SDL_GamepadAxis>(a))) m_axes.push_back(axisView(an[a], d->padAxes[static_cast<size_t>(a)], a < 4));
    }
    for (int b = 0; b < d->numButtons; ++b) m_buttons.push_back({ std::to_string(b + 1), d->buttons[static_cast<size_t>(b)] != 0 });
    for (int a = 0; a < d->numAxes; ++a) m_axes.push_back(axisView("Raw axis " + std::to_string(a + 1), d->axes[static_cast<size_t>(a)]));
    static const char* hd[] = { "Up", "Right", "Down", "Left" };
    static const uint8_t bits[] = { SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT };
    for (int h = 0; h < d->numHats; ++h)
        for (int k = 0; k < 4; ++k) m_hats.push_back({ "Hat " + std::to_string(h + 1) + " " + hd[k], (d->hats[static_cast<size_t>(h)] & bits[k]) != 0 });
    char buf[200];
    if (d->hasGyro || d->hasAccel) {
        std::snprintf(buf, sizeof(buf), "Gyro (deg/s)  pitch %+7.1f  yaw %+7.1f  roll %+7.1f      Accel (m/s2)  %+5.2f %+5.2f %+5.2f", static_cast<double>(d->gyro.x), static_cast<double>(d->gyro.y),
                      static_cast<double>(d->gyro.z), static_cast<double>(d->accel.x), static_cast<double>(d->accel.y), static_cast<double>(d->accel.z));
        m_sensors = buf;
    }
    for (size_t t = 0; t < d->touch.size(); ++t)
        for (size_t f = 0; f < d->touch[t].size(); ++f)
            if (d->touch[t][f].down) {
                std::snprintf(buf, sizeof(buf), "Pad %zu finger %zu: %.2f, %.2f  ", t + 1, f + 1, static_cast<double>(d->touch[t][f].x), static_cast<double>(d->touch[t][f].y));
                m_touch += buf;
            }
}

void InputScreen::refreshActions() {
    auto& map = m_input->map(0);
    auto& devs = m_input->devices();
    // Game actions first, menu navigation last.
    std::vector<const kke::ActionDef*> defs;
    for (int pass = 0; pass < 2; ++pass)
        for (const kke::ActionDef& d : map.actions())
            if ((d.context == "ui") == (pass == 1)) defs.push_back(&d);
    m_flash.resize(defs.size(), 0.0f);
    m_actions.resize(defs.size());
    for (size_t a = 0; a < defs.size(); ++a) {
        const kke::ActionDef& def = *defs[a];
        const kke::ActionState& st = map.state(def.id);
        ActionView& v = m_actions[a];
        v.id = def.id;
        v.label = def.label;
        v.category = def.category;
        v.type = kke::toString(def.type);
        v.first = a == 0 || defs[a - 1]->category != def.category;
        v.held = st.held;
        if (st.pressed) m_flash[a] = 0.35f;
        v.flash = m_flash[a] > 0.0f;
        if (def.type == kke::ActionType::Button) v.value = st.held ? "ON" : "";
        else if (def.type == kke::ActionType::Axis1D) v.value = fmt2(st.value);
        else v.value = fmt2(st.value2.x) + "  " + fmt2(st.value2.y);
        v.bindings.clear();
        for (size_t i : map.bindingsFor(def.id)) {
            const Binding& b = map.bindings()[i];
            BindView bv;
            bv.index = static_cast<int>(i);
            for (const InputSource& m : b.modifiers) bv.text += devs.describe(m) + " + ";
            bv.text += devs.describe(b.source);
            if (b.sourceY.valid()) bv.text += " / " + devs.describe(b.sourceY);
            if (def.type != kke::ActionType::Button && !b.sourceY.valid() && !b.source.isAnalog())
                bv.text += def.type == kke::ActionType::Axis2D ? (b.component == 1 ? (b.scale < 0 ? "  (down)" : "  (up)") : (b.scale < 0 ? "  (left)" : "  (right)"))
                                                              : (b.scale < 0 ? "  (-)" : "  (+)");
            bv.trigger = triggerLabel(b);
            bv.conflict = !map.conflicts(i).empty();
            v.bindings.push_back(std::move(bv));
        }
    }
}

void InputScreen::update(const kke::UpdateContext& ctx) {
    for (float& f : m_flash) f = std::max(0.0f, f - ctx.dt);
    // A readable "what did I just press" line, for testing bindings.
    for (const auto& d : m_input->devices().devices())
        // determinism: ok (shows which device was touched, nothing reads it)
        if (d.lastActivity >= 0.0 && static_cast<double>(SDL_GetTicksNS()) * 1e-9 - d.lastActivity < 0.05) m_lastInput = "Last touched: " + d.label();
    refreshDevices();
    refreshLive();
    refreshActions();
    sync();
}

} // namespace kke_demo
