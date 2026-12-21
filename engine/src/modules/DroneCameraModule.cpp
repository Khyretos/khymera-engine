#include "khy/modules/DroneCameraModule.h"
#include "khy/Parse.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"

#include "khy/Application.h"
#include "khy/DevConsole.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/EditorModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"

#include "khy/Gui.h"

#include <cstdio>
#include <cstdlib>
#include <typeindex>

namespace khy {

namespace {
constexpr const char* kToggle = "camera.drone";
constexpr const char* kMove = "drone.move";
constexpr const char* kTurn = "drone.turn";
constexpr const char* kRise = "drone.rise";
constexpr const char* kZoom = "drone.zoom";
constexpr const char* kBoost = "drone.boost";
constexpr const char* kExit = "drone.exit";
constexpr const char* kContext = "drone";
} // namespace

DroneCameraModule::DroneCameraModule() = default;

std::vector<ModuleDependency> DroneCameraModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), false, "the controller and the rebindable keys" },
             { std::type_index(typeid(GameShellModule)), false, "the speed and smoothing rows on Settings" },
             { std::type_index(typeid(DemoControlsModule)), false, "the drone's buttons on the controls bar" } };
}

void DroneCameraModule::defineActions(InputMap& m) {
    using IM = InputModule;
    auto def = [&](const char* id, const char* label, const char* context, ActionType t = ActionType::Button) {
        if (!m.action(id)) m.defineAction({ id, label, "Drone camera", context, t, true });
    };
    def(kToggle, "Drone camera on / off", "drone.toggle");
    def(kMove, "Fly (drone)", kContext, ActionType::Axis2D);
    def(kTurn, "Turn (drone)", kContext, ActionType::Axis2D);
    def(kRise, "Up / down (drone)", kContext, ActionType::Axis1D);
    def(kZoom, "Closer / further (drone)", kContext, ActionType::Axis1D);
    def(kBoost, "Faster (drone)", kContext);
    def(kExit, "Leave the drone", kContext);
    auto once = [&](const char* id, const std::function<void()>& add) {
        if (m.bindingsFor(id).empty()) add();
    };
    once(kToggle, [&] {
        m.addBinding(IM::bind(kToggle, IM::key(khy::Key::F4)));
        m.addBinding(IM::bind(kToggle, IM::pad(khy::PadButton::Misc1)));    // Xbox Share, Switch Capture
        m.addBinding(IM::bind(kToggle, IM::pad(khy::PadButton::Touchpad))); // PlayStation touchpad press
    });
    once(kMove, [&] {
        auto dir = [&](khy::Key sc, int component, float scale) {
            Binding b = IM::bind(kMove, IM::key(sc), Trigger::Continuous);
            b.component = component;
            b.scale = scale;
            m.addBinding(b);
        };
        dir(khy::Key::W, 1, 1.0f);
        dir(khy::Key::S, 1, -1.0f);
        dir(khy::Key::D, 0, 1.0f);
        dir(khy::Key::A, 0, -1.0f);
        Binding stick = IM::bind(kMove, IM::padAxis(khy::PadAxis::LeftX), Trigger::Continuous);
        stick.sourceY = IM::padAxis(khy::PadAxis::LeftY);
        stick.deadzone = 0.15f;
        stick.curve = 1.5f; // fine, slow moves near the middle: framing a shot
        stick.invert = true; // SDL's stick y is down-positive; +y is forward
        m.addBinding(stick);
    });
    once(kTurn, [&] {
        auto dir = [&](khy::Key sc, int component, float scale) {
            Binding b = IM::bind(kTurn, IM::key(sc), Trigger::Continuous);
            b.component = component;
            b.scale = scale;
            m.addBinding(b);
        };
        dir(khy::Key::Right, 0, 1.0f);
        dir(khy::Key::Left, 0, -1.0f);
        dir(khy::Key::Up, 1, 1.0f);
        dir(khy::Key::Down, 1, -1.0f);
        Binding stick = IM::bind(kTurn, IM::padAxis(khy::PadAxis::RightX), Trigger::Continuous);
        stick.sourceY = IM::padAxis(khy::PadAxis::RightY);
        stick.deadzone = 0.12f;
        stick.curve = 1.6f;
        stick.invert = true;
        m.addBinding(stick);
    });
    once(kRise, [&] {
        auto key = [&](khy::Key sc, float scale) {
            Binding b = IM::bind(kRise, IM::key(sc), Trigger::Continuous);
            b.scale = scale;
            m.addBinding(b);
        };
        key(khy::Key::Space, 1.0f);
        key(khy::Key::E, 1.0f);
        key(khy::Key::C, -1.0f);
        key(khy::Key::Q, -1.0f);
        Binding up = IM::bind(kRise, IM::padAxis(khy::PadAxis::RightTrigger), Trigger::Continuous);
        up.deadzone = 0.05f;
        Binding down = IM::bind(kRise, IM::padAxis(khy::PadAxis::LeftTrigger), Trigger::Continuous);
        down.deadzone = 0.05f;
        down.scale = -1.0f;
        m.addBinding(up);
        m.addBinding(down);
    });
    once(kZoom, [&] {
        auto add = [&](InputSource s, float scale) {
            Binding b = IM::bind(kZoom, s, Trigger::Continuous);
            b.scale = scale;
            m.addBinding(b);
        };
        add(IM::pad(khy::PadButton::DpadUp), 1.0f);
        add(IM::pad(khy::PadButton::DpadDown), -1.0f);
        add(IM::key(khy::Key::Equals), 1.0f);
        add(IM::key(khy::Key::KeypadPlus), 1.0f);
        add(IM::key(khy::Key::Minus), -1.0f);
        add(IM::key(khy::Key::KeypadMinus), -1.0f);
    });
    once(kBoost, [&] {
        m.addBinding(IM::bind(kBoost, IM::key(khy::Key::LeftShift), Trigger::Continuous));
        m.addBinding(IM::bind(kBoost, IM::key(khy::Key::RightShift), Trigger::Continuous));
        m.addBinding(IM::bind(kBoost, IM::pad(khy::PadButton::LeftStick), Trigger::Continuous));
    });
    once(kExit, [&] { m.addBinding(IM::bind(kExit, IM::pad(khy::PadButton::East))); });
    m.setContextEnabled(kContext, false);
}

void DroneCameraModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    if (m_input) defineActions(m_input->map(0));
    // KHY_DRONE=1: start flying a few frames in (once the game has put its camera somewhere).
    if (const char* v = dev::env("KHY_DRONE"); v && khy::toInt(v) != 0) m_startFlying = true;
    if constexpr (dev::kEnabled)
        DevConsole::get().add("trailer", "Clean camera moves: trailer a (start here), trailer b (end here), trailer go 6 (seconds, UI hidden), trailer off",
                              [this](const std::vector<std::string>& args) { return trailerCommand(args); });
    // KHY_DRONE_SPEED / _ACCEL / _BRAKE / _TURN / _LOOK: the settings for one run (videos).
    auto num = [](const char* name, float& out) {
        if (const char* v = dev::env(name); v && *v) out = static_cast<float>(khy::toDouble(v));
    };
    DroneCamera::Settings& s = m_drone.settings;
    num("KHY_DRONE_SPEED", s.speed);
    num("KHY_DRONE_ACCEL", s.accelTime);
    num("KHY_DRONE_BRAKE", s.brakeTime);
    num("KHY_DRONE_TURN", s.turnRate);
    num("KHY_DRONE_LOOK", s.lookTime);
}

void DroneCameraModule::afterInit(Application& app) {
    DroneCamera::Settings& s = m_drone.settings;
    if (auto* shell = app.getModule<GameShellModule>()) {
        shell->settings("Drone camera (F4)", SettingsTab::Controls)
            .slider("Speed", &s.speed, 1.0f, 60.0f, "%.0f m/s").hint("How fast it flies level near the ground (Shift or a left-stick click: faster).")
            .slider("Faster when high", &s.heightSpeed, 0.0f, 3.0f, "%.1f").hint("Higher up it goes faster, so a town crosses as quickly from 200 m as a street from 2 m. 0: the same speed everywhere.")
            .slider("Climb speed", &s.climbSpeed, 1.0f, 40.0f, "%.0f m/s").hint("Up (Space, E, the right trigger) and down (C, Q, the left trigger).")
            .slider("Getting going", &s.accelTime, 0.0f, 1.5f, "%.2f s").hint("How long it takes to reach full speed. 0: at once.")
            .slider("Gliding to a stop", &s.brakeTime, 0.0f, 2.5f, "%.2f s").hint("How long it coasts after you let go. 0: it stops dead.")
            .slider("Turn speed", &s.turnRate, 20.0f, 240.0f, "%.0f deg/s").hint("A stick or the arrow keys at full.")
            .slider("Turn smoothing", &s.turnTime, 0.0f, 0.6f, "%.2f s").hint("How softly a stick turn starts and ends.")
            .slider("Mouse smoothing", &s.lookTime, 0.0f, 0.4f, "%.2f s").hint("Mouse turns are spread over this long, so a jerk of the hand is a smooth pan. 0: raw.")
            .slider("Zoom step", &s.zoomStep, 0.05f, 0.6f, "%.2f").hint("A wheel notch (or the d-pad) moves this share of the height over the ground.");
    }
    if (auto* controls = app.getModule<DemoControlsModule>()) {
        controls->allowShared(kToggle, "drone.*");
        controls->note("Drone camera: {drone.move} fly  {drone.rise} up/down  {drone.turn} turn  {drone.zoom} closer  {drone.boost} faster  {camera.drone} leave",
                       [this] { return m_on; });
    }
}

void DroneCameraModule::setFlying(bool on) {
    if (on == m_on || !m_app) return;
    if (on) {
        if (auto* editor = m_app->getModule<EditorModule>(); editor && editor->open()) return; // the editor has its own free camera
        m_drone.placeAt(m_app->camera());
    }
    m_on = on;
    if (m_input) {
        InputMap& m = m_input->map(0);
        if (on) m_gameWasOn = m.contextEnabled("game");
        m.setContextEnabled(kContext, on);
        m.setContextEnabled("game", on ? false : m_gameWasOn); // the player doesn't walk under the drone
    }
    if (!on) m_app->setCameraOverride(std::nullopt);
    log::get(name())->info("drone camera {}", on ? "on" : "off");
    if (onChange) onChange(on);
}

void DroneCameraModule::onInput(const InputEvent& e) {
    // F4 straight from the key too: a game without an InputModule still gets the drone.
    if (!m_input && m_toggleKey && e.type == EventType::KeyDown && !e.repeat && e.key == khy::Key::F4) setFlying(!m_on);
    // Trailer keys while the drone flies: Z marks the start, X the end, R plays (developer builds).
    if constexpr (dev::kEnabled) {
        if (m_on && e.type == EventType::KeyDown && !e.repeat && !DevConsole::get().open()) {
            if (e.key == khy::Key::Z) DevConsole::get().print(trailerCommand({ "a" }));
            if (e.key == khy::Key::X) DevConsole::get().print(trailerCommand({ "b" }));
            if (e.key == khy::Key::R) DevConsole::get().print(trailerCommand({ "go" }));
        }
    }
}

void DroneCameraModule::shutdown() {
    endTrailer();
    if constexpr (dev::kEnabled) DevConsole::get().remove("trailer");
}

std::string DroneCameraModule::trailerCommand(const std::vector<std::string>& args) {
    const std::string what = args.empty() ? "" : args[0];
    auto here = [this] {
        if (!m_app) return TrailerMark();
        if (m_on) {
            Camera c = m_app->gameCamera();
            m_drone.applyTo(c);
            return TrailerMark::of(c);
        }
        return TrailerMark::of(m_app->camera());
    };
    auto where = [](const TrailerMark& m) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "(%.1f, %.1f, %.1f) facing %.0f deg", double(m.position.x), double(m.position.y), double(m.position.z), double(m.yaw * 57.2957795f));
        return std::string(buf);
    };
    if (what == "a" || what == "b") {
        (what == "a" ? m_trailer.a : m_trailer.b) = here();
        return "trailer " + what + " at " + where(what == "a" ? m_trailer.a : m_trailer.b);
    }
    if (what == "go") {
        const float seconds = args.size() > 1 ? parseNumber<float>(args[1]).value_or(m_trailer.seconds) : m_trailer.seconds;
        if (!m_trailer.play(seconds)) return "trailer: mark both ends first (trailer a, then trailer b)";
        if (m_app && m_uiBefore.empty())
            for (Module* mod : m_app->modules()) {
                m_uiBefore.emplace_back(mod, mod->uiVisible());
                mod->setUiVisible(false);
            }
        DevConsole::get().setOpen(false); // out of the shot
        char buf[64];
        std::snprintf(buf, sizeof(buf), "trailer: %.1f s from a to b", double(m_trailer.seconds));
        return buf;
    }
    if (what == "off") {
        endTrailer();
        if (!m_on && m_app) m_app->setCameraOverride(std::nullopt);
        return "trailer off";
    }
    return std::string("trailer a | b | go [seconds] | off") + (m_trailer.a.set ? "; a " + where(m_trailer.a) : "") +
           (m_trailer.b.set ? "; b " + where(m_trailer.b) : "");
}

void DroneCameraModule::endTrailer() {
    m_trailer.stop();
    for (auto& [mod, shown] : m_uiBefore) mod->setUiVisible(shown);
    m_uiBefore.clear();
}

void DroneCameraModule::frameStart(const UpdateContext& ctx) {
    if (!m_app) return;
    if (m_trailer.playing()) { // a trailer move owns the camera until it ends (then holds on b until trailer off or F4)
        Camera c = m_app->gameCamera();
        m_trailer.step(ctx.dt).applyTo(c);
        m_app->setCameraOverride(c);
        if (!m_trailer.playing()) {
            for (auto& [mod, shown] : m_uiBefore) mod->setUiVisible(shown);
            m_uiBefore.clear();
            if (m_on) m_drone.placeAt(c); // the drone carries on from the end of the move
        }
        return;
    }
    if (m_startFlying && ++m_startDelay > 3) {
        m_startFlying = false;
        setFlying(true);
    }
    const InputMap* m = m_input ? &m_input->map(0) : nullptr;
    if (m && m_toggleKey && m->pressed(kToggle)) setFlying(!m_on);
    if (m_on && m && m->pressed(kExit)) setFlying(false);
    if (!m_on) return;
    if (auto* editor = m_app->getModule<EditorModule>(); editor && editor->open()) {
        setFlying(false);
        return;
    }

    DroneCamera::Input in;
    const bool typing = gui::hasContext() && gui::wantTextInput();
    if (m && !typing) {
        in.move = m->axis2(kMove);
        in.turn = m->axis2(kTurn);
        in.rise = m->axis(kRise);
        in.zoom = m->axis(kZoom) * ctx.dt * 8.0f;
        in.boost = m->held(kBoost);
    }
    const bool uiMouse = m_app->uiCapturesMouse() || (gui::hasContext() && gui::wantCaptureMouse());
    const auto& mouse = m_app->window().mouseState();
    if (!uiMouse) {
        if (mouse.rightButtonDown) in.lookPixels = { mouse.deltaX, mouse.deltaY };
        if (mouse.middleButtonDown) in.panPixels = { mouse.deltaX, mouse.deltaY };
        in.zoom += mouse.scrollDelta;
    }
    int w = 0, h = 0;
    m_app->window().size(w, h);
    m_drone.update(ctx.dt, in, m_ground, static_cast<float>(h));
    Camera c = m_app->gameCamera(); // its planes
    m_drone.applyTo(c);
    c.farPlane = std::max(c.farPlane, m_drone.heightOverGround() * 6.0f);
    m_app->setCameraOverride(c);
}

} // namespace khy
