#include "kke/modules/DroneCameraModule.h"
#include "kke/Parse.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/modules/DemoControlsModule.h"
#include "kke/modules/EditorModule.h"
#include "kke/modules/GameShellModule.h"
#include "kke/modules/InputModule.h"

#include <imgui.h>
#include <SDL3/SDL.h>

#include <cstdlib>
#include <typeindex>

namespace kke {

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
        m.addBinding(IM::bind(kToggle, IM::key(SDL_SCANCODE_F4)));
        m.addBinding(IM::bind(kToggle, IM::pad(SDL_GAMEPAD_BUTTON_MISC1)));    // Xbox Share, Switch Capture
        m.addBinding(IM::bind(kToggle, IM::pad(SDL_GAMEPAD_BUTTON_TOUCHPAD))); // PlayStation touchpad press
    });
    once(kMove, [&] {
        auto dir = [&](SDL_Scancode sc, int component, float scale) {
            Binding b = IM::bind(kMove, IM::key(sc), Trigger::Continuous);
            b.component = component;
            b.scale = scale;
            m.addBinding(b);
        };
        dir(SDL_SCANCODE_W, 1, 1.0f);
        dir(SDL_SCANCODE_S, 1, -1.0f);
        dir(SDL_SCANCODE_D, 0, 1.0f);
        dir(SDL_SCANCODE_A, 0, -1.0f);
        Binding stick = IM::bind(kMove, IM::padAxis(SDL_GAMEPAD_AXIS_LEFTX), Trigger::Continuous);
        stick.sourceY = IM::padAxis(SDL_GAMEPAD_AXIS_LEFTY);
        stick.deadzone = 0.15f;
        stick.curve = 1.5f; // fine, slow moves near the middle: framing a shot
        stick.invert = true; // SDL's stick y is down-positive; +y is forward
        m.addBinding(stick);
    });
    once(kTurn, [&] {
        auto dir = [&](SDL_Scancode sc, int component, float scale) {
            Binding b = IM::bind(kTurn, IM::key(sc), Trigger::Continuous);
            b.component = component;
            b.scale = scale;
            m.addBinding(b);
        };
        dir(SDL_SCANCODE_RIGHT, 0, 1.0f);
        dir(SDL_SCANCODE_LEFT, 0, -1.0f);
        dir(SDL_SCANCODE_UP, 1, 1.0f);
        dir(SDL_SCANCODE_DOWN, 1, -1.0f);
        Binding stick = IM::bind(kTurn, IM::padAxis(SDL_GAMEPAD_AXIS_RIGHTX), Trigger::Continuous);
        stick.sourceY = IM::padAxis(SDL_GAMEPAD_AXIS_RIGHTY);
        stick.deadzone = 0.12f;
        stick.curve = 1.6f;
        stick.invert = true;
        m.addBinding(stick);
    });
    once(kRise, [&] {
        auto key = [&](SDL_Scancode sc, float scale) {
            Binding b = IM::bind(kRise, IM::key(sc), Trigger::Continuous);
            b.scale = scale;
            m.addBinding(b);
        };
        key(SDL_SCANCODE_SPACE, 1.0f);
        key(SDL_SCANCODE_E, 1.0f);
        key(SDL_SCANCODE_C, -1.0f);
        key(SDL_SCANCODE_Q, -1.0f);
        Binding up = IM::bind(kRise, IM::padAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), Trigger::Continuous);
        up.deadzone = 0.05f;
        Binding down = IM::bind(kRise, IM::padAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), Trigger::Continuous);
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
        add(IM::pad(SDL_GAMEPAD_BUTTON_DPAD_UP), 1.0f);
        add(IM::pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN), -1.0f);
        add(IM::key(SDL_SCANCODE_EQUALS), 1.0f);
        add(IM::key(SDL_SCANCODE_KP_PLUS), 1.0f);
        add(IM::key(SDL_SCANCODE_MINUS), -1.0f);
        add(IM::key(SDL_SCANCODE_KP_MINUS), -1.0f);
    });
    once(kBoost, [&] {
        m.addBinding(IM::bind(kBoost, IM::key(SDL_SCANCODE_LSHIFT), Trigger::Continuous));
        m.addBinding(IM::bind(kBoost, IM::key(SDL_SCANCODE_RSHIFT), Trigger::Continuous));
        m.addBinding(IM::bind(kBoost, IM::pad(SDL_GAMEPAD_BUTTON_LEFT_STICK), Trigger::Continuous));
    });
    once(kExit, [&] { m.addBinding(IM::bind(kExit, IM::pad(SDL_GAMEPAD_BUTTON_EAST))); });
    m.setContextEnabled(kContext, false);
}

void DroneCameraModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    if (m_input) defineActions(m_input->map(0));
    // KKE_DRONE=1: start flying a few frames in (once the game has put its camera somewhere).
    if (const char* v = dev::env("KKE_DRONE"); v && kke::toInt(v) != 0) m_startFlying = true;
    // KKE_DRONE_SPEED / _ACCEL / _BRAKE / _TURN / _LOOK: the settings for one run (videos).
    auto num = [](const char* name, float& out) {
        if (const char* v = dev::env(name); v && *v) out = static_cast<float>(kke::toDouble(v));
    };
    DroneCamera::Settings& s = m_drone.settings;
    num("KKE_DRONE_SPEED", s.speed);
    num("KKE_DRONE_ACCEL", s.accelTime);
    num("KKE_DRONE_BRAKE", s.brakeTime);
    num("KKE_DRONE_TURN", s.turnRate);
    num("KKE_DRONE_LOOK", s.lookTime);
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

void DroneCameraModule::onRawEvent(const SDL_Event& e) {
    // F4 straight from the key too: a game without an InputModule still gets the drone.
    if (!m_input && m_toggleKey && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F4) setFlying(!m_on);
}

void DroneCameraModule::frameStart(const UpdateContext& ctx) {
    if (!m_app) return;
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
    const bool typing = ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
    if (m && !typing) {
        in.move = m->axis2(kMove);
        in.turn = m->axis2(kTurn);
        in.rise = m->axis(kRise);
        in.zoom = m->axis(kZoom) * ctx.dt * 8.0f;
        in.boost = m->held(kBoost);
    }
    const bool uiMouse = m_app->uiCapturesMouse() || (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse);
    const auto& mouse = m_app->window().mouseState();
    if (!uiMouse) {
        if (mouse.rightButtonDown) in.lookPixels = { mouse.deltaX, mouse.deltaY };
        if (mouse.middleButtonDown) in.panPixels = { mouse.deltaX, mouse.deltaY };
        in.zoom += mouse.scrollDelta;
    }
    int w = 0, h = 0;
    SDL_GetWindowSize(m_app->window().handle(), &w, &h);
    m_drone.update(ctx.dt, in, m_ground, static_cast<float>(h));
    Camera c = m_app->gameCamera(); // its planes
    m_drone.applyTo(c);
    c.farPlane = std::max(c.farPlane, m_drone.heightOverGround() * 6.0f);
    m_app->setCameraOverride(c);
}

} // namespace kke
