#include "khy/modules/DemoControlsModule.h"
#include "khy/InputKeys.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/RmlTextSafety.h"
#include "khy/TouchControls.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/OrbitCameraModule.h"
#include "khy/modules/ScriptModule.h"

#include "khy/LuaAux.h"
#include "khy/modules/UiModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <typeindex>

namespace khy {

namespace {

// How long a button stays lit after a press too short to see.
constexpr float kLitSeconds = 0.25f;

// The bar draws itself (no theme file), like DemoPanelModule's panel, so
// it looks the same in every demo. It never takes the mouse. Block and
// inline boxes only: an inline-block box here shrank to one word wide
// (RmlUi's shrink-to-fit inside an absolute box).
const char* kBarRml = R"(
<rml>
<head>
    <title>Controls</title>
    <style>
        body { font-family: Noto Sans; color: #e8ecf4; pointer-events: none; width: 100%; height: 100%; }
        div { display: block; }
        #bar { position: absolute; left: 0; width: 100%; bottom: 10dp; text-align: center; }
        #bar.top { bottom: auto; top: 8dp; }
        /* Task 196 (Kees: the help panel took about 90% of the screen's width): a narrow, quiet card;
           a phone keeps the width it needs for thumbs. */
        .box { display: block; width: 46%; min-width: 440dp; max-width: 820dp; margin-left: auto; margin-right: auto; padding: 4dp 8dp; border-radius: 8dp; background-color: #0e1322b8; border: 1dp #2f3a5c; }
        body.khy-phone .box { width: 92%; min-width: 0; }
        .line { font-size: 15dp; padding: 1dp 0; }
        .line img { font-size: 15dp; }
        .basics { font-size: 12dp; color: #aab3cc; }
        .basics img { font-size: 12dp; }
        .note { font-size: 12dp; color: #cfd6e6; }
        .chip { display: inline; padding: 1dp 6dp; margin: 1dp 3dp; border-radius: 6dp; border: 1dp #00000000; }
        /* Lit while its button is down: the player sees the press landed. */
        .chip.on { background-color: #4f7cff; border-color: #cfd9ff; color: #ffffff; }
        .pick { color: #ffffff; font-weight: bold; padding: 0 4dp; }
        .count { color: #8b93aa; font-size: 12dp; padding-right: 4dp; }
        .title { color: #9fb4e0; }
        /* The tool wheel (task 220): every item on a ring round the middle while LB or G is held. */
        #wheel { position: absolute; left: 50%; top: 50%; width: 0; height: 0; }
        .disc { position: absolute; left: -200dp; top: -200dp; width: 400dp; height: 400dp; border-radius: 200dp; background-color: #0e1322a0; border: 2dp #2f3a5c; }
        .slot { position: absolute; width: 130dp; margin-left: -65dp; margin-top: -15dp; padding: 4dp 0; text-align: center; font-size: 14dp;
                border-radius: 8dp; background-color: #1a2236e0; border: 1dp #3a4870; color: #cfd6e6; }
        .slot.cur { border-color: #9fb4e0; }
        .slot.on { background-color: #4f7cff; border: 2dp #ffffff; color: #ffffff; font-weight: bold; }
        .mid { position: absolute; left: -90dp; top: -26dp; width: 180dp; text-align: center; }
        .mid .title { font-size: 13dp; }
        .mid .pick { font-size: 18dp; }
        .mid .count { font-size: 11dp; }
        /* With pictures (itemDetails): square slots with the item's snapshot, the one pointed at large in the middle. */
        .slot.pic { width: 84dp; height: 84dp; margin-left: -42dp; margin-top: -42dp; padding: 0; border-radius: 42dp; }
        .slot.pic img { position: absolute; left: 6dp; top: 6dp; width: 72dp; height: 72dp; }
        .slot.pic .word { display: block; padding-top: 32dp; font-size: 12dp; }
        .slot.pic { background-color: #3a4566f0; border-color: #56648c; }
        .slot.pic.on { background-color: #4f7cff; }
        .disc.pic { background-color: #0e1322e8; }
        .mid.pic { left: -100dp; top: -112dp; width: 200dp; }
        .mid .big { display: block; margin: 0 auto; width: 112dp; height: 112dp; }
        .mid .about { font-size: 12dp; color: #cfd6e6; padding: 2dp 6dp; }
    </style>
</head>
<body><div id="bar"></div><div id="wheel"></div></body>
</rml>
)";

std::string countText(int i, int n) { return std::to_string(i + 1) + "/" + std::to_string(n); }

} // namespace

DemoControlsModule::DemoControlsModule(Layout layout) : m_layout(layout) {}
DemoControlsModule::~DemoControlsModule() = default;

std::vector<ModuleDependency> DemoControlsModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the shared actions and the button pictures" },
             { std::type_index(typeid(UiModule)), false, "draws the controls bar" },
             { std::type_index(typeid(ScriptModule)), false, "the controls.* Lua bindings" } };
}

void DemoControlsModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    for (int p = 0; p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        if (m_layout == Layout::Shared) demo_controls::define(m);
        else if (!m.action(demo_controls::kBar)) {
            // Only the bar's own key: a vehicle demo keeps its layout.
            m.defineAction({ demo_controls::kBar, "Controls bar: big / small", "Menus" });
            m.addBinding(InputModule::bind(demo_controls::kBar, InputModule::key(khy::Key::H)));
        }
    }
    applyLabels();
    // The wheel's pointing actions are off until it opens.
    for (int p = 0; p < m_input->players(); ++p) m_input->map(p).setContextEnabled(demo_controls::kWheelContext, false);
    if (const char* bar = std::getenv("KHY_CONTROLS_BAR")) {
        const std::string b = bar;
        m_bar = b == "small" ? Bar::Small : b == "off" || b == "0" ? Bar::Hidden : Bar::Full;
        m_barChosen = true;
    }
    registerLua();
}

void DemoControlsModule::setScriptPrompts(std::vector<std::pair<std::string, std::string>> prompts) {
    if (prompts == m_scriptPrompts) return;
    m_scriptPrompts = std::move(prompts);
    m_scriptLit.assign(m_scriptPrompts.size(), 0.0f);
}

void DemoControlsModule::registerLua() {
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!scripts) return;
    ScriptVM& vm = scripts->vm();
    // controls.prompts{{action, label}, ...}: the script's buttons on the bar ({} or nil: none).
    vm.registerFunction("controls", "prompts", [this](lua_State* L) {
        std::vector<std::pair<std::string, std::string>> list;
        if (lua_istable(L, 1)) {
            const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, 1));
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                if (!lua_istable(L, -1)) return luaL_error(L, "controls.prompts: entry %d is not {action, label}", static_cast<int>(i));
                lua_rawgeti(L, -1, 1);
                lua_rawgeti(L, -2, 2);
                const char* action = lua_tostring(L, -2);
                const char* label = lua_tostring(L, -1);
                if (!action) return luaL_error(L, "controls.prompts: entry %d has no action", static_cast<int>(i));
                list.emplace_back(action, label ? label : "");
                lua_pop(L, 3);
            }
        } else if (!lua_isnoneornil(L, 1)) {
            return luaL_error(L, "controls.prompts: give a list of {action, label}");
        }
        setScriptPrompts(std::move(list));
        return 0;
    });
    // controls.note(text): a line under the buttons, {action} placeholders as pictures (nil: none).
    vm.registerFunction("controls", "note", [this](lua_State* L) {
        setScriptNote(lua_isnoneornil(L, 1) ? std::string() : std::string(luaL_checkstring(L, 1)));
        return 0;
    });
    // controls.pressed(action): pressed this frame, not while a menu has the controls.
    vm.registerFunction("controls", "pressed", [this](lua_State* L) {
        lua_pushboolean(L, pressed(luaL_checkstring(L, 1)));
        return 1;
    });
}

void DemoControlsModule::afterInit(Application& app) {
    // Every module has defined its actions now: they are the defaults the
    // Controls page's Reset goes back to, under the player's own changes.
    applyLabels();
    if (m_touchOwn) applyTouchButtons();
    m_input->commitDefaults();
    if (auto* orbit = app.getModule<OrbitCameraModule>(); orbit && m_layout == Layout::Shared) orbit->setWalkControls(true);
    updateTouchButtons(); // from the first frame on, not the guess for a frame
    for (const std::string& p : audit()) log::get(name())->warn("controls: {}", p);
    build();
}

void DemoControlsModule::build() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running() || m_doc) return;
    m_doc = ui->loadText(kBarRml, "demo_controls");
    if (!m_doc) {
        log::get(name())->error("could not build the controls bar");
        return;
    }
    m_barEl = m_doc.find("bar");
    m_wheelEl = m_doc.find("wheel");
    m_doc.show();
}

void DemoControlsModule::shutdown() {
    m_doc.close();
    m_doc = nullptr;
    m_barEl = nullptr;
    m_wheelEl = nullptr;
}

DemoControlsModule& DemoControlsModule::items(std::string title, std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set,
                                              std::function<bool()> when) {
    m_items = { std::move(title), std::move(names), std::move(get), std::move(set), std::move(when), {}, {} };
    return *this;
}

DemoControlsModule& DemoControlsModule::itemDetails(std::function<std::string(int)> picture, std::vector<std::string> abouts) {
    m_items.picture = std::move(picture);
    m_items.abouts = std::move(abouts);
    return *this;
}

DemoControlsModule& DemoControlsModule::scenes(std::vector<std::string> names, std::function<int()> get, std::function<void(int)> set) {
    m_scenes = { "Scene", std::move(names), std::move(get), std::move(set), {}, {}, {} };
    return *this;
}

DemoControlsModule& DemoControlsModule::prompt(std::string action, std::string label, std::function<bool()> when) {
    m_prompts.push_back({ std::move(action), std::move(label), std::move(when), {} });
    m_lit.push_back(0.0f);
    return *this;
}

DemoControlsModule& DemoControlsModule::onPress(std::string action, std::string label, std::function<void()> run, std::function<bool()> when) {
    prompt(std::move(action), std::move(label), std::move(when));
    m_prompts.back().run = std::move(run);
    return *this;
}

DemoControlsModule& DemoControlsModule::note(std::string text, std::function<bool()> when) {
    m_notes.push_back({ std::move(text), std::move(when), {} });
    return *this;
}

DemoControlsModule& DemoControlsModule::note(std::function<std::string()> text, std::function<bool()> when) {
    m_notes.push_back({ std::string(), std::move(when), std::move(text) });
    return *this;
}

void DemoControlsModule::relabel(const std::string& action, const std::string& label) {
    m_labels.emplace_back(action, label);
    applyLabels();
}

void DemoControlsModule::applyLabels() {
    for (int p = 0; m_input && p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        for (const auto& [action, label] : m_labels)
            if (const ActionDef* d = m.action(action); d && d->label != label) {
                ActionDef copy = *d;
                copy.label = label;
                m.defineAction(copy);
            }
    }
}

void DemoControlsModule::touchButtons(std::vector<std::string> actions) {
    m_touchOwn = true;
    m_touchShown = std::move(actions);
    applyTouchButtons(); // again in afterInit, in case InputModule was not there yet
}

std::vector<std::string> DemoControlsModule::smallTouchButtons() const {
    // Kees 2026-11-26 (b42 on his phone): "next weapon or previous weapon ... next demo and previous demo ... another
    // one to change the camera view", so the menu is not needed while playing; and the menu itself opens and closes
    // from the same button.
    std::vector<std::string> out;
    if (!m_input) return out;
    const InputMap& m = m_input->map(0);
    auto add = [&](const char* a) {
        if (m.action(a)) out.emplace_back(a);
    };
    if (m_items.used()) {
        add(demo_controls::kItemPrev);
        add(demo_controls::kItemNext);
    }
    if (m_scenes.used()) {
        add(demo_controls::kScenePrev);
        add(demo_controls::kSceneNext);
    }
    add("camera.toggle");
    const DemoPanelModule* panel = m_app ? m_app->getModule<DemoPanelModule>() : nullptr;
    if (panel && panel->hasContent()) add("panel.toggle");
    return out;
}

void DemoControlsModule::applyTouchButtons() {
    if (!m_input) return;
    TouchLayoutOptions o;
    o.small = smallTouchButtons();
    m_touchSmall = o.small;
    // What has a small button needs no big one: the big ones keep the thumb's actions.
    for (const std::string& a : m_touchShown)
        if (std::find(o.small.begin(), o.small.end(), a) == o.small.end()) o.buttons.push_back(a);
    o.maxButtons = m_touchShown.empty() ? 0 : o.maxButtons; // none, not the guess
    m_input->setTouchLayout(o);
}

void DemoControlsModule::uses(std::string action) { m_uses.push_back(std::move(action)); }

void DemoControlsModule::updateTouchButtons() {
    // A viewer demo: the buttons of what it does right now (demo_controls::touchButtons).
    if (m_layout != Layout::Shared || !m_input) return;
    // What the shown prompts call their buttons, C++ ones first, then a Lua
    // script's (controls.prompts{...}): the words on the touch buttons too.
    m_promptsNow.clear();
    for (const Prompt& p : m_prompts)
        if (!p.when || p.when()) m_promptsNow.emplace_back(p.action, p.label);
    m_promptsNow.insert(m_promptsNow.end(), m_scriptPrompts.begin(), m_scriptPrompts.end());
    if (!m_touchOwn) {
        m_touchNow.clear();
        for (const auto& p : m_promptsNow) m_touchNow.push_back(p.first);
        // What another module reads for the demo (a player's jump) goes after the prompts.
        m_touchNow.insert(m_touchNow.end(), m_uses.begin(), m_uses.end());
        const std::vector<std::string> buttons = demo_controls::touchButtons(m_input->map(0), m_touchNow, m_items.used(), m_scenes.used());
        if (buttons != m_touchShown || m_frames == 0 || smallTouchButtons() != m_touchSmall) {
            m_touchShown = buttons;
            applyTouchButtons();
        }
    }
    // In place, every frame: "take the torch out" becomes "put the torch
    // away" without the finger on the stick letting go (task 131c).
    // item.next names what it picks: "Next: Particles" (the water demo's list is called "Water").
    std::string title, next;
    if (m_items.used()) {
        title = m_items.title;
        const int n = static_cast<int>(m_items.names.size());
        next = m_items.names[static_cast<size_t>(demo_controls::Cycle::step(m_items.get(), n, 1))];
    }
    std::vector<std::pair<std::string, std::string>> labels = demo_controls::touchLabels(m_touchShown, m_promptsNow, title, next);
    // The small row's words: short, they are small buttons.
    const std::string what = m_items.used() && !m_items.title.empty() ? m_items.title : std::string("Item");
    for (const std::string& a : m_touchSmall) {
        std::string word = a == demo_controls::kItemPrev ? "< " + what
                           : a == demo_controls::kItemNext ? what + " >"
                           : a == demo_controls::kScenePrev ? std::string("< Scene")
                           : a == demo_controls::kSceneNext ? std::string("Scene >")
                           : a == "camera.toggle" ? std::string("View")
                           : a == "panel.toggle" ? std::string("Menu")
                                                 : std::string();
        if (word.empty()) continue;
        labels.erase(std::remove_if(labels.begin(), labels.end(), [&](const auto& l) { return l.first == a; }), labels.end());
        labels.emplace_back(a, std::move(word));
    }
    m_input->touch().setButtonLabels(std::move(labels));
}

std::vector<std::pair<std::string, std::string>> DemoControlsModule::touchLabels() const {
    std::vector<std::pair<std::string, std::string>> out;
    if (!m_input) return out;
    for (const TouchControl& c : m_input->touch().layout())
        if (c.kind == TouchControl::Kind::Button) out.emplace_back(c.action, c.label);
    return out;
}

std::vector<std::string> DemoControlsModule::idleTouchButtons() const {
    std::vector<std::string> idle;
    if (!m_input) return idle;
    auto in = [](const std::vector<std::string>& v, const std::string& a) { return std::find(v.begin(), v.end(), a) != v.end(); };
    for (const TouchControl& c : m_input->touch().defaults()) {
        if (c.kind != TouchControl::Kind::Button) continue;
        const std::string& a = c.action;
        bool used = in(m_read, a) || in(m_uses, a);
        // A prompt counts in any state: interact gets into the crane in that scene only.
        for (const Prompt& p : m_prompts) used = used || p.action == a;
        for (const auto& sp : m_scriptPrompts) used = used || sp.first == a;
        if (m_items.used() && (a == demo_controls::kItemNext || a == demo_controls::kItemPrev || a.rfind("item.", 0) == 0)) used = true;
        if (m_scenes.used() && (a == demo_controls::kSceneNext || a == demo_controls::kScenePrev)) used = true;
        if (!used) idle.push_back(a);
    }
    return idle;
}

void DemoControlsModule::allowShared(const std::string& a, const std::string& b) { m_shared.push_back(a + "|" + b); }

std::vector<std::string> DemoControlsModule::audit() const {
    if (!m_input) return {};
    return demo_controls::audit(m_input->map(0), m_shared, /*basics=*/m_layout == Layout::Shared);
}

bool DemoControlsModule::mouseOnUi() const {
    return m_app && (m_app->uiCapturesMouse() || (gui::hasContext() && gui::wantCaptureMouse()));
}

bool DemoControlsModule::typing() const { return gui::hasContext() && gui::wantTextInput(); }

bool DemoControlsModule::mouseButtonDown(int button) const {
    if (!m_app) return false;
    // The window's state, fed by the events (and a replay's tape), not SDL's live mouse.
    const auto& ms = m_app->window().mouseState();
    return button == khy::asInt(khy::MouseButton::Left) ? ms.leftButtonDown : button == khy::asInt(khy::MouseButton::Right) ? ms.rightButtonDown : button == khy::asInt(khy::MouseButton::Middle) && ms.middleButtonDown;
}

bool DemoControlsModule::clickOnUi(const std::string& action) const {
    if (!m_mouseWasOnUi) return false;
    const InputMap& m = m_input->map(0);
    for (size_t i : m.bindingsFor(action))
        if (m.bindings()[i].source.kind == SourceKind::MouseButton && mouseButtonDown(m.bindings()[i].source.code)) return true;
    return false;
}

bool DemoControlsModule::pressed(const std::string& action) const {
    if (!m_reported && std::find(m_read.begin(), m_read.end(), action) == m_read.end()) m_read.push_back(action);
    if (!m_input || typing() || !m_input->map(0).pressed(action)) return false;
    // A click on a menu or the panel is the menu's, not the game's.
    return !clickOnUi(action);
}

bool DemoControlsModule::held(const std::string& action) const {
    if (!m_reported && std::find(m_read.begin(), m_read.end(), action) == m_read.end()) m_read.push_back(action);
    if (!m_input || typing() || !m_input->map(0).held(action)) return false;
    return !clickOnUi(action);
}

void DemoControlsModule::setBar(Bar b) {
    m_bar = b;
    m_barChosen = true;
    m_shown.clear();
}

void DemoControlsModule::frameStart(const UpdateContext& ctx) {
    if (!m_input) return;
    const InputMap& m = m_input->map(0);
    // Where the mouse was when a button went down decides whose click it is
    // for as long as it is held.
    const bool anyDown = mouseButtonDown(khy::asInt(khy::MouseButton::Left)) || mouseButtonDown(khy::asInt(khy::MouseButton::Right)) || mouseButtonDown(khy::asInt(khy::MouseButton::Middle));
    if (!anyDown) m_mouseWasOnUi = mouseOnUi();
    // Keys typed into a text box (a search field) are not the game's.
    if (typing()) {
        draw();
        return;
    }
    updateWheel();
    if (m_items.used() && !m_wheel.isOpen()) {
        const int cur = m_items.get();
        const int next = demo_controls::Cycle::fromInput(m, cur, static_cast<int>(m_items.names.size()), false);
        if (next != cur) m_items.set(next);
    }
    if (m_scenes.used()) {
        const int cur = m_scenes.get();
        const int next = demo_controls::Cycle::fromInput(m, cur, static_cast<int>(m_scenes.names.size()), true);
        if (next != cur) m_scenes.set(next);
    }
    // H switches big and small; a bar the demo hid stays hidden.
    if (m.pressed(demo_controls::kBar) && m_bar != Bar::Hidden) setBar(m_bar == Bar::Full ? Bar::Small : Bar::Full);
    // Decide which handlers fire before running any: one may change what
    // the others' `when` says (a press that switches the tool must not also
    // use the new one).
    std::vector<size_t> run;
    for (size_t i = 0; i < m_prompts.size(); ++i) {
        const Prompt& p = m_prompts[i];
        const bool shown = !p.when || p.when();
        if (shown && pressed(p.action)) {
            m_lit[i] = kLitSeconds;
            if (p.run) run.push_back(i);
        } else m_lit[i] = std::max(0.0f, m_lit[i] - ctx.dt);
    }
    for (size_t i : run) m_prompts[i].run();
    for (size_t i = 0; i < m_scriptPrompts.size(); ++i)
        m_scriptLit[i] = pressed(m_scriptPrompts[i].first) ? kLitSeconds : std::max(0.0f, m_scriptLit[i] - ctx.dt);
    updateTouchButtons();
    ++m_frames;
    if (!m_reported && m_frames >= 3) {
        m_reported = true;
        writeReport();
    }
    draw();
}

void DemoControlsModule::updateWheel() {
    if (m_layout != Layout::Shared) return;
    InputMap& m = m_input->map(0);
    const bool want = m.held(demo_controls::kWheel) && m_items.used() && m_items.names.size() > 1;
    if (want && !m_wheel.isOpen()) {
        m_wheel.open(static_cast<int>(m_items.names.size()), m_items.get());
        // The camera and the tool stand still while the player points: "game" off, the wheel's pointing on.
        m.setContextEnabled("game", false);
        m.setContextEnabled(demo_controls::kWheelContext, true);
        // The tool's name sits where the crosshair is: hide it while the wheel is open.
        if (auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr) ui->setCrosshairCovered(true);
    }
    if (!m_wheel.isOpen()) return;
    if (want) {
        m_wheel.point(m.axis2(demo_controls::kWheelMouse), m.axis2(demo_controls::kWheelStick));
        return;
    }
    const int take = m_wheel.close();
    if (auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr) ui->setCrosshairCovered(false);
    m.setContextEnabled(demo_controls::kWheelContext, false);
    m.setContextEnabled("game", true);
    if (m_items.used() && take != m_items.get()) m_items.set(take);
}

std::string DemoControlsModule::wheelRml() const {
    if (!m_wheel.isOpen() || !m_items.used()) return {};
    const int n = static_cast<int>(m_items.names.size());
    const int on = m_wheel.pointed() >= 0 ? m_wheel.pointed() : m_wheel.current();
    const int shown = std::clamp(on, 0, n - 1);
    const bool pics = static_cast<bool>(m_items.picture);
    auto picture = [&](int i) { return pics ? m_items.picture(i) : std::string(); };
    auto attr = [](const std::string& t) {
        std::string o = escapeRmlText(t);
        for (size_t k = 0; (k = o.find('"', k)) != std::string::npos; k += 6) o.replace(k, 1, "&quot;");
        return o;
    };
    // The ring grows with the number of tools so no two labels overlap
    // (9 tools put "Grenade" on ".50 rifle" at a fixed 150); with pictures the slots are 84 dp
    // round and the middle holds the big picture and its line, so the ring starts further out.
    const float ring = pics ? ToolWheel::ringRadius(n, 92.0f, 175.0f) : ToolWheel::ringRadius(n, 130.0f, 150.0f);
    const float disc = ring + (pics ? 55.0f : 75.0f);
    char at[128];
    std::snprintf(at, sizeof(at), "left: %.0fdp; top: %.0fdp; width: %.0fdp; height: %.0fdp; border-radius: %.0fdp;", double(-disc), double(-disc),
                  double(2.0f * disc), double(2.0f * disc), double(disc));
    std::string out = std::string("<div class=\"disc") + (pics ? " pic" : "") + "\" style=\"" + at + "\"></div>";
    for (int i = 0; i < n; ++i) {
        const glm::vec2 o = m_wheel.itemOffset(i, ring);
        std::snprintf(at, sizeof(at), "left: %.0fdp; top: %.0fdp;", double(o.x), double(o.y));
        const std::string& name = m_items.names[static_cast<size_t>(i)];
        std::string inner = escapeRmlText(name);
        if (pics) {
            const std::string file = picture(i);
            inner = file.empty() ? "<span class=\"word\">" + escapeRmlText(name) + "</span>" : "<img src=\"" + attr(file) + "\"/>";
        }
        out += std::string("<div class=\"slot") + (pics ? " pic" : "") + (i == on ? " on" : "") + (i == m_wheel.current() ? " cur" : "") + "\" style=\"" + at + "\">" +
               inner + "</div>";
    }
    const std::string hint = m_input ? m_input->promptText("let go of {item.wheel} to take it") : std::string();
    if (pics) {
        const std::string file = picture(shown);
        const std::string about = static_cast<size_t>(shown) < m_items.abouts.size() ? m_items.abouts[static_cast<size_t>(shown)] : std::string();
        out += "<div class=\"mid pic\">" + (file.empty() ? std::string() : "<img class=\"big\" src=\"" + attr(file) + "\"/>") + "<div class=\"pick\">" +
               escapeRmlText(m_items.names[static_cast<size_t>(shown)]) + "</div><div class=\"about\">" + escapeRmlText(about) + "</div><div class=\"count\">" + hint +
               "</div></div>";
        return out;
    }
    out += "<div class=\"mid\"><div class=\"title\">" + escapeRmlText(m_items.title) + "</div><div class=\"pick\">" +
           escapeRmlText(m_items.names[static_cast<size_t>(shown)]) + "</div><div class=\"count\">" + hint + "</div></div>";
    return out;
}

DemoControlsModule::Bar DemoControlsModule::shownBar() const {
    // On a touch screen the on-screen buttons carry their own labels and
    // the bar would cover the view of a phone held upright: no bar unless
    // the demo or KHY_CONTROLS_BAR asks for one (task 135).
    if (!m_barChosen && m_input && m_input->promptStyle(0) == PromptStyle::Touch) return Bar::Hidden;
    return m_bar;
}

std::string DemoControlsModule::barRml() const {
    if (!m_input || shownBar() == Bar::Hidden) return {};
    // An open lobby has the bottom of the screen (its players' cards) and says its own keys: no bar over it.
    if (const LobbyModule* lobby = m_app ? m_app->getModule<LobbyModule>() : nullptr; lobby && lobby->isOpen() && !lobby->suspended()) return {};
    const InputMap& m = m_input->map(0);
    const PromptStyle style = m_input->promptStyle(0);
    const bool keyboard = style == PromptStyle::Keyboard;
    std::string out = "<div class=\"box\">";
    if (shownBar() == Bar::Small) return out + "<div class=\"basics\">" + m_input->promptText("{controls.bar} controls") + "</div></div>";

    auto picker = [&](const List& l, const char* prev, const char* next, bool numbers) {
        if (!l.used()) return std::string();
        const int n = static_cast<int>(l.names.size());
        const int cur = std::clamp(l.get(), 0, n - 1);
        std::string s = "<div class=\"line\">" + m_input->promptRml(prev) + " <span class=\"title\">" + escapeRmlText(l.title) +
                        "</span> <span class=\"pick\">" + escapeRmlText(l.names[static_cast<size_t>(cur)]) + "</span><span class=\"count\">" +
                        countText(cur, n) + "</span>" + m_input->promptRml(next);
        if (numbers && keyboard && n > 1) s += " <span class=\"count\">keys 1-" + std::to_string(std::min(n, 9)) + "</span>";
        return s + "</div>";
    };
    out += picker(m_scenes, demo_controls::kScenePrev, demo_controls::kSceneNext, false);
    out += picker(m_items, demo_controls::kItemPrev, demo_controls::kItemNext, true);

    std::string chips;
    for (size_t i = 0; i < m_prompts.size(); ++i) {
        const Prompt& p = m_prompts[i];
        if (p.when && !p.when()) continue;
        if (!m.action(p.action)) continue;
        const bool on = m_lit[i] > 0.0f || held(p.action); // not for a click the game ignored
        // A button that has to be held (Y to start again) says so.
        bool hold = false, other = false;
        for (size_t b : m.bindingsFor(p.action)) {
            const Binding& bd = m.bindings()[b];
            if (demo_controls::isKeyboardMouse(bd.source) != keyboard) continue;
            (bd.trigger == Trigger::Hold ? hold : other) = true;
        }
        const std::string label = hold && !other && p.label.rfind("hold", 0) != 0 ? "hold: " + p.label : p.label;
        chips += std::string("<span class=\"chip") + (on ? " on" : "") + "\">" + m_input->promptRml(p.action, label) + "</span>";
    }
    for (size_t i = 0; i < m_scriptPrompts.size(); ++i) {
        const auto& [action, label] = m_scriptPrompts[i];
        if (!m.action(action)) continue;
        const bool on = m_scriptLit[i] > 0.0f || held(action);
        chips += std::string("<span class=\"chip") + (on ? " on" : "") + "\">" + m_input->promptRml(action, label) + "</span>";
    }
    if (!chips.empty()) out += "<div class=\"line\">" + chips + "</div>";
    for (const Note& n : m_notes)
        if (!n.when || n.when()) out += "<div class=\"note\">" + m_input->promptText(n.make ? n.make() : n.text) + "</div>";
    if (!m_scriptNote.empty()) out += "<div class=\"note\">" + m_input->promptText(m_scriptNote) + "</div>";

    // The basics, smaller: how to move, look and get to the settings.
    const OrbitCameraModule* orbit = m_app ? m_app->getModule<OrbitCameraModule>() : nullptr;
    std::string basics;
    if (m_layout == Layout::Own) {
    } else if (orbit && !orbit->walkMoves()) // the camera follows something, or stays put
        basics = keyboard ? "{mouse:right} drag: camera" : "{look.rate} camera";
    else if (orbit)
        basics = keyboard ? "{move} move  ·  {mouse:right} drag: camera  ·  {sprint} faster" : "{move} move  ·  {look.rate} camera  ·  {sprint} faster";
    else
        basics = "{move} walk  ·  " + std::string(keyboard ? "{look}" : "{look.rate}") + " camera  ·  {sprint} sprint";
    // Only buttons this device has: "{panel.toggle} settings" without one is just "settings".
    auto bound = [&](const char* action) {
        for (size_t i : m.bindingsFor(action))
            if (demo_controls::isKeyboardMouse(m.bindings()[i].source) == keyboard) return true;
        return false;
    };
    auto add = [&](const char* part) { basics += (basics.empty() ? "" : "  ·  ") + std::string(part); };
    if (bound("panel.toggle")) add("{panel.toggle} settings");
    add(keyboard ? "{key:Escape} menu" : "{start} menu");
    if (keyboard && m.action(demo_controls::kBar)) add("{controls.bar} hide");
    out += "<div class=\"basics\">" + m_input->promptText(basics) + "</div>";
    return out + "</div>";
}

std::string DemoControlsModule::barText() const {
    // The markup without tags: what a screen reader or a test reads.
    std::string rml = barRml(), out;
    bool tag = false;
    for (char c : rml) {
        if (c == '<') {
            tag = true;
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else if (c == '>') tag = false;
        else if (!tag) out += c;
    }
    return out;
}

void DemoControlsModule::draw() {
    if (m_wheelEl) {
        const std::string rml = wheelRml();
        if (rml != m_wheelShown) {
            m_wheelShown = rml;
            m_wheelEl.setMarkup(rml);
        }
    }
    if (!m_barEl) return;
    const std::string rml = barRml();
    if (rml != m_shown) {
        m_shown = rml;
        m_barEl.setMarkup(rml);
    }
    // On a phone the bottom of the screen is the touch sticks'.
    m_barEl.setClass("top", m_input && m_input->promptStyle(0) == PromptStyle::Touch);
}

void DemoControlsModule::writeReport() const {
    const char* path = std::getenv("KHY_CONTROLS_REPORT");
    if (!path || !*path || !m_input) return;
    std::ofstream f(path);
    if (!f) {
        log::get(name())->warn("could not write the controls report to {}", path);
        return;
    }
    f << "# Controls report (khy::DemoControlsModule)\n";
    if (m_app) f << "demo: " << m_app->window().title() << "\n";
    std::vector<std::string> problems = audit();
    // Touch buttons that do nothing here (task 131b), shared layout only:
    // a demo with its own layout reads its actions straight from the map.
    if (m_layout == Layout::Shared)
        for (const std::string& a : idleTouchButtons()) problems.push_back("touch button \"" + a + "\" does nothing in this demo (no prompt, list or read uses it)");
    // A touch button whose words are not its shown prompt's (task 131c: the
    // dungeon's scene.next said "Next scene" and switched the shadows).
    if (m_layout == Layout::Shared)
        for (const auto& [action, label] : touchLabels()) {
            auto p = std::find_if(m_promptsNow.begin(), m_promptsNow.end(), [&](const auto& pr) { return pr.first == action && !pr.second.empty(); });
            if (p == m_promptsNow.end()) continue;
            const auto want = demo_controls::touchLabels({ action }, { *p });
            if (want.empty() || want[0].second != label)
                problems.push_back("touch button \"" + action + "\" says \"" + label + "\" but its prompt says \"" + p->second + "\"");
        }
    f << "problems: " << problems.size() << "\n";
    for (const std::string& p : problems) f << "  PROBLEM " << p << "\n";
    std::string touch;
    std::string labels;
    for (const TouchControl& c : m_input->touch().defaults())
        if (c.kind == TouchControl::Kind::Button) {
            touch += (touch.empty() ? "" : ", ") + c.action;
            labels += (labels.empty() ? "" : ", ") + c.action + " \"" + (c.label.empty() ? "(its own label)" : c.label) + "\"";
        }
    f << "touch buttons: " << (touch.empty() ? "none" : touch) << "\n";
    f << "touch labels: " << (labels.empty() ? "none" : labels) << "\n";
    f << "bar: " << barText() << "\n";
    f << "bindings:\n";
    for (const std::string& line : demo_controls::describe(m_input->map(0))) f << "  " << line << "\n";
}

} // namespace khy
