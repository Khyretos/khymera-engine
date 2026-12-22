#include "khy/Accessibility.h"
#include "khy/BuildCommit.h"
#include "khy/Parse.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"
#include "khy/Localization.h"
#include "khy/Timers.h"
#include "khy/Concat.h"
#include "khy/UiPages.h"
#include "khy/modules/GameShellModule.h"

#include "khy/GameManifest.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/GlFrame.h"
#include "khy/Log.h"
#include "khy/SettingsCatalog.h"
#include "khy/ResourceGovernor.h"
#include "khy/RuntimeFolder.h"
#include "khy/RmlTextSafety.h"
#include "DebugUi.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/NetModule.h"
#include "khy/net/Protocol.h"
#include "khy/net/ServerBrowser.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/UiModule.h"


#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <typeindex>

// NetModule is built only with KHY_ENABLE_NET and Jolt (engine/CMakeLists.txt).
// Without it (the web export, docs/WEB.md, has no UDP) the shell is offline
// and lists no friends' games.
#define KHY_SHELL_HAS_NET (KHY_ENABLE_NET && KHY_ENABLE_JOLT)

namespace khy {

namespace {

// How long the game runs behind the title before it is frozen there: long
// enough for it to put its world and characters in place.
constexpr float kTitleSettle = 0.75f;
// After a key or button is caught for a binding, the menu ignores the pad
// this long, so the same press doesn't also press the row again.
constexpr float kCaptureCooldown = 0.3f;

// khy_demo's pause menu (games/showcase/ui/showcase_pause.rml), which Kees
// picked as the look for every game's menus: a column of rows on the left
// over the dimmed game. The document draws itself (no theme file) so it is
// the same in every game.
// The document itself: engine/ui/game_shell.rml (khy/UiPages.h, task 158-12).

// The player's word for an English UI word (khy::Localization); the word itself when there is none.
std::string tr(const std::string& word) { return Localization::get().tr(word); }

bool envIs(const char* value) {
    const char* v = dev::env("KHY_MAIN_MENU");
    return v && std::strcmp(v, value) == 0;
}

// The menu's document shown or put away. Hidden is not enough on its own:
// RmlUi still finds a visibility: hidden body under the mouse, so where
// the game's own documents let clicks through (the sandbox palette's
// body), the hidden menu took the click, came to the front and from then
// on took every click meant for the game's buttons.
void showDocument(ui::Document doc, bool shown) {
    if (!doc) return;
    doc.setProperty("visibility", shown ? "visible" : "hidden");
    doc.setProperty("pointer-events", shown ? "auto" : "none");
}

} // namespace

// ---------------------------------------------------------------- Rows

GameShellModule::Rows& GameShellModule::Rows::add(Row row) {
    m_owner.m_gameRows.push_back(std::move(row));
    m_rows.push_back(m_owner.m_gameRows.size() - 1);
    m_owner.m_dirty = true;
    return *this;
}

GameShellModule::Rows& GameShellModule::Rows::heading(std::string title) {
    Row r;
    r.kind = Row::Kind::Heading;
    r.label = std::move(title);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::text(std::function<std::string()> live) {
    Row r;
    r.kind = Row::Kind::Text;
    r.live = std::move(live);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::button(std::string label, std::function<void()> onPress) {
    Row r;
    r.kind = Row::Kind::Button;
    r.label = std::move(label);
    r.onChange = std::move(onPress);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::toggle(std::string label, bool* value, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Toggle;
    r.label = std::move(label);
    r.b = [value] { return value; };
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::choice(std::string label, int* value, std::vector<std::string> options,
                                                     std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Choice;
    r.label = std::move(label);
    r.i = [value] { return value; };
    r.options = std::move(options);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::slider(std::string label, float* value, float min, float max, std::string format,
                                                     std::function<void()> onChange, float step) {
    Row r;
    r.kind = Row::Kind::SliderF;
    r.label = std::move(label);
    r.f = [value] { return value; };
    r.min = min;
    r.max = max;
    r.step = step > 0.0f ? step : (max - min) / 50.0f;
    r.format = std::move(format);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::slider(std::string label, int* value, int min, int max, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::SliderI;
    r.label = std::move(label);
    r.i = [value] { return value; };
    r.min = static_cast<float>(min);
    r.max = static_cast<float>(max);
    r.step = 1.0f;
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::showIf(std::function<bool()> visible) {
    if (!m_rows.empty()) m_owner.m_gameRows[m_rows.back()].visible = std::move(visible);
    return *this;
}

GameShellModule::Rows& GameShellModule::Rows::hint(std::string text) {
    if (!m_rows.empty()) m_owner.m_gameRows[m_rows.back()].hint = std::move(text);
    return *this;
}

// ---------------------------------------------------------------- clicks

// ---------------------------------------------------------------- helpers

bool GameShellModule::sourceIs(DeviceClass cls, const InputSource& s) {
    switch (s.kind) {
    case SourceKind::Key:
    case SourceKind::MouseButton:
    case SourceKind::MouseMotion:
    case SourceKind::MouseWheel:
        return cls == DeviceClass::KeyboardMouse;
    case SourceKind::GamepadButton:
    case SourceKind::GamepadAxis:
        return cls == DeviceClass::Controller;
    default:
        return false;
    }
}

bool GameShellModule::rebind(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source) {
    if (!map.action(action) || !sourceIs(cls, source)) return false;
    Trigger trigger = Trigger::Press;
    std::vector<size_t> old = map.bindingsFor(action);
    std::sort(old.rbegin(), old.rend()); // remove from the back: indices stay valid
    for (size_t index : old) {
        const Binding& b = map.bindings()[index];
        if (!sourceIs(cls, b.source)) continue;
        trigger = b.trigger; // the last one seen is the first in order
        map.removeBinding(index);
    }
    Binding b = InputModule::bind(action, source, trigger);
    if (source.kind == SourceKind::GamepadAxis) b.threshold = 0.4f; // a trigger pulled a little way
    map.addBinding(b);
    return true;
}

std::vector<size_t> GameShellModule::slotsOf(const InputMap& map, const std::string& action, DeviceClass cls) {
    std::vector<size_t> out;
    for (size_t i : map.bindingsFor(action))
        if (sourceIs(cls, map.bindings()[i].source)) out.push_back(i);
    std::sort(out.begin(), out.end());
    return out;
}

bool GameShellModule::rebindSlot(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source, int slot) {
    if (!map.action(action) || !sourceIs(cls, source) || slot < 0) return false;
    const std::vector<size_t> slots = slotsOf(map, action, cls);
    if (static_cast<size_t>(slot) < slots.size()) {
        Binding& b = map.binding(slots[static_cast<size_t>(slot)]);
        b.source = source;
        b.sourceY = InputSource{};
        b.modifiers.clear();
        b.threshold = source.kind == SourceKind::GamepadAxis ? 0.4f : 0.5f;
        return true;
    }
    Binding b = InputModule::bind(action, source, slots.empty() ? Trigger::Press : map.bindings()[slots.front()].trigger);
    if (source.kind == SourceKind::GamepadAxis) b.threshold = 0.4f; // a trigger pulled a little way
    map.addBinding(b);
    return true;
}

bool GameShellModule::clearSlot(InputMap& map, const std::string& action, DeviceClass cls, int slot) {
    const std::vector<size_t> slots = slotsOf(map, action, cls);
    if (slot < 0 || static_cast<size_t>(slot) >= slots.size()) return false;
    map.removeBinding(slots[static_cast<size_t>(slot)]);
    return true;
}

bool GameShellModule::setPressType(InputMap& map, const std::string& action, DeviceClass cls, Trigger trigger) {
    bool any = false;
    for (size_t i : slotsOf(map, action, cls)) {
        map.binding(i).trigger = trigger;
        any = true;
    }
    return any;
}

const std::vector<Trigger>& GameShellModule::pressTypes() {
    static const std::vector<Trigger> types = { Trigger::Press, Trigger::Continuous, Trigger::Release, Trigger::Hold, Trigger::Tap, Trigger::DoubleTap,
                                                Trigger::Toggle };
    return types;
}

const char* GameShellModule::pressTypeName(Trigger trigger) {
    switch (trigger) {
    case Trigger::Press: return "Press";
    case Trigger::Release: return "Release";
    case Trigger::Hold: return "Hold";
    case Trigger::Tap: return "Tap";
    case Trigger::DoubleTap: return "Double tap";
    case Trigger::Continuous: return "While held";
    case Trigger::Toggle: return "Toggle";
    }
    return "Press";
}

bool GameShellModule::searchMatches(const std::string& label, const std::string& category, const std::string& search) {
    if (search.empty()) return true;
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string want = lower(search);
    return lower(label).find(want) != std::string::npos || lower(category).find(want) != std::string::npos;
}

std::vector<std::string> GameShellModule::remappable(const InputMap& map, bool developerPanels) {
    std::vector<std::string> out;
    for (const ActionDef& a : map.actions()) {
        if (a.type != ActionType::Button) continue;
        if (a.context == "ui" || a.context == "panel" || a.context == "shell" || a.context == "debug") continue;
        if (a.id.rfind("ui.", 0) == 0 || a.id.rfind("panel.", 0) == 0 || a.id.rfind("shell.", 0) == 0) continue;
        if (a.category == "Debug" || a.category == "Developer") continue;
        if (!developerPanels && a.id == "panels") continue;
        out.push_back(a.id);
    }
    // One group per category (Kees 2026-12-21: COMBAT showed twice, once above INTERACT and once below MOVEMENT): the
    // categories in the order they first come, each action's order inside its category kept.
    std::vector<std::string> order;
    for (const std::string& id : out) {
        const std::string& c = map.action(id)->category;
        if (std::find(order.begin(), order.end(), c) == order.end()) order.push_back(c);
    }
    std::stable_sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        return std::find(order.begin(), order.end(), map.action(a)->category) < std::find(order.begin(), order.end(), map.action(b)->category);
    });
    return out;
}

const std::vector<int>& GameShellModule::frameCaps() { return frameCapChoices(); }

int GameShellModule::frameCapIndex(float fps) {
    const std::vector<int>& caps = frameCaps();
    int best = 0;
    for (size_t i = 0; i < caps.size(); ++i)
        if (std::abs(static_cast<float>(caps[i]) - fps) < std::abs(static_cast<float>(caps[static_cast<size_t>(best)]) - fps))
            best = static_cast<int>(i);
    return best;
}

// ---------------------------------------------------------------- module

GameShellModule::GameShellModule(std::string title, std::string subtitle) : m_title(std::move(title)), m_subtitle(std::move(subtitle)) {}
GameShellModule::~GameShellModule() = default;

std::vector<ModuleDependency> GameShellModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the menus are driven by actions and show button prompts" },
             { std::type_index(typeid(UiModule)), true, "draws the menus" },
             { std::type_index(typeid(SettingsModule)), false, "shares the settings when the game has them" },
             { std::type_index(typeid(LobbyModule)), false, "Play goes on to the lobby" },
             { std::type_index(typeid(DemoPanelModule)), false, "the pause menu opens the demo's panel" } };
}

void GameShellModule::addPauseItem(std::string label, std::function<void()> onPress, std::function<bool()> visible) {
    m_pauseRows.button(std::move(label), std::move(onPress));
    if (visible) m_pauseRows.showIf(std::move(visible));
}

GameShellModule::Rows& GameShellModule::settings(const std::string& title, SettingsTab tab) {
    for (auto& s : m_sections)
        if (s->title == title && s->tab == tab) return s->rows;
    m_sections.push_back(std::make_unique<Section>(Section{ title, tab, Rows(*this) }));
    m_dirty = true;
    return m_sections.back()->rows;
}

// ---------------------------------------------------------------- settings by key

namespace {

std::string upperText(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool validGameKey(const std::string& key) {
    if (key.empty() || key.size() > 64 || findSetting(key)) return false;
    for (char c : key)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-') return false;
    return true;
}

std::string shortNumber(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
    return buf;
}

// A game setting's value as it is saved: "true"/"false", a number in range, one of the values; false when it can't be.
bool normalGameValue(const GameShellModule::GameSetting& g, const std::string& value, std::string& out) {
    switch (g.kind) {
    case SettingInfo::Kind::Toggle:
        if (value == "true" || value == "on" || value == "1") out = "true";
        else if (value == "false" || value == "off" || value == "0") out = "false";
        else return false;
        return true;
    case SettingInfo::Kind::Slider: {
        char* end = nullptr;
        const float v = std::strtof(value.c_str(), &end);
        if (value.empty() || end != value.c_str() + value.size() || !std::isfinite(v)) return false;
        out = shortNumber(std::clamp(v, g.min, g.max));
        return true;
    }
    case SettingInfo::Kind::Choice:
        for (const std::string& v : g.values)
            if (v == value) {
                out = v;
                return true;
            }
        return false;
    }
    return false;
}

} // namespace

const GameShellModule::GameSetting* GameShellModule::findGameSetting(const std::string& key) const {
    for (const GameSetting& g : m_gameSettings)
        if (g.key == key) return &g;
    return nullptr;
}

bool GameShellModule::addGameSetting(GameSetting g, std::string* why) {
    auto fail = [&](std::string message) {
        if (why) *why = std::move(message);
        return false;
    };
    if (!validGameKey(g.key)) return fail("'" + g.key + "' can't be a setting's key: letters, digits, '.', '_' and '-', and not one of the engine's");
    if (g.label.empty()) return fail(g.key + " needs a label");
    if (g.kind == SettingInfo::Kind::Slider && !(g.max > g.min)) return fail(g.key + ": max must be more than min");
    if (g.kind == SettingInfo::Kind::Choice) {
        if (g.values.empty()) g.values = g.options;
        if (g.options.empty()) g.options = g.values;
        if (g.values.empty() || g.values.size() != g.options.size()) return fail(g.key + ": a choice needs as many values as options");
    }
    std::string def;
    if (g.defaultValue.empty())
        def = g.kind == SettingInfo::Kind::Toggle ? "false" : g.kind == SettingInfo::Kind::Slider ? shortNumber(g.min) : g.values.front();
    else if (!normalGameValue(g, g.defaultValue, def))
        return fail(g.key + ": the default '" + g.defaultValue + "' isn't a value it can take");
    g.defaultValue = def;
    if (g.kind == SettingInfo::Kind::Slider && g.format.empty()) g.format = g.step >= 1.0f ? "%.0f" : "%.2f";
    for (GameSetting& old : m_gameSettings)
        if (old.key == g.key) {
            old = std::move(g);
            m_dirty = true;
            return true;
        }
    m_gameSettings.push_back(std::move(g));
    m_dirty = true;
    return true;
}

void GameShellModule::loadGameValues(const EngineSettings& s) {
    for (const GameSetting& g : m_gameSettings) {
        std::unique_ptr<CustomValue>& cv = m_customValues[g.key];
        if (!cv) cv = std::make_unique<CustomValue>();
        std::string text = g.defaultValue;
        if (auto it = s.custom.find(g.key); it != s.custom.end()) normalGameValue(g, it->second, text);
        cv->b = text == "true";
        cv->f = std::strtof(text.c_str(), nullptr);
        cv->i = 0;
        for (size_t k = 0; k < g.values.size(); ++k)
            if (g.values[k] == text) cv->i = static_cast<int>(k);
    }
}

SettingInfo GameShellModule::gameSettingInfo(const GameSetting& g) {
    SettingInfo i;
    i.key = g.key;
    i.tab = g.tab;
    i.group = g.group.empty() ? upperText(m_title) : g.group;
    i.label = g.label;
    i.hint = g.hint;
    i.kind = g.kind;
    i.min = g.min;
    i.max = g.max;
    i.step = g.step;
    i.format = g.format;
    i.options = g.options;
    i.values = g.values;
    std::unique_ptr<CustomValue>& slot = m_customValues[g.key];
    if (!slot) slot = std::make_unique<CustomValue>();
    CustomValue* cv = slot.get();
    i.toggle = [cv](EngineSettings&) { return &cv->b; };
    i.number = [cv](EngineSettings&) { return &cv->f; };
    i.getIndex = [cv](const EngineSettings&) { return cv->i; };
    i.setIndex = [cv](EngineSettings&, int k) { cv->i = k; };
    return i;
}

bool GameShellModule::settingText(const std::string& key, std::string& out) {
    EngineSettings& s = engineSettings();
    if (const SettingInfo* info = findSetting(key)) {
        out = settingValue(*info, s);
        return true;
    }
    if (const GameSetting* g = findGameSetting(key)) {
        out = g->defaultValue;
        if (auto it = s.custom.find(key); it != s.custom.end()) normalGameValue(*g, it->second, out);
        return true;
    }
    return false;
}

bool GameShellModule::setSetting(const std::string& key, const std::string& value, std::string* why) {
    EngineSettings& s = engineSettings();
    if (const SettingInfo* info = findSetting(key)) {
        if (!setSettingValue(*info, s, value, why)) return false;
    } else if (const GameSetting* g = findGameSetting(key)) {
        std::string text;
        if (!normalGameValue(*g, value, text)) {
            if (why) *why = key + " can't be '" + value + "'";
            return false;
        }
        s.custom[key] = text;
        loadGameValues(s);
    } else {
        if (why) *why = "there is no setting '" + key + "' (settings.keys() lists them)";
        return false;
    }
    m_settingsChanged = true;
    applySettings();
    if (m_page != Page::None) m_dirty = true;
    if (m_page == Page::None && m_app) saveSettings(); // no menu to close: keep it now
    if (onSettingChanged) onSettingChanged(key);
    return true;
}

void GameShellModule::settingChanged(const std::string& key, bool display) {
    m_settingsChanged = true;
    applySettings();
    // A new window mode, size or monitor can leave a screen black or unreadable: the menu asks to keep
    // it, and goes back by itself when nobody answers.
    if (display) m_confirmLeft = 15.0f;
    if (onSettingChanged) onSettingChanged(key);
    if (m_app)
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->settingChanged(key);
}

void GameShellModule::confirmDisplay(bool keep) {
    if (m_confirmLeft < 0.0f) return;
    m_confirmLeft = -1.0f;
    EngineSettings& s = engineSettings();
    if (!keep) {
        s.graphics.fullscreen = m_confirmBefore.fullscreen;
        s.graphics.exclusiveFullscreen = m_confirmBefore.exclusiveFullscreen;
        s.graphics.windowWidth = m_confirmBefore.windowWidth;
        s.graphics.windowHeight = m_confirmBefore.windowHeight;
        s.graphics.display = m_confirmBefore.display;
        applySettings();
        if (onSettingChanged) onSettingChanged("graphics.windowMode");
        m_dirty = true;
    }
    m_confirmBefore = s.graphics;
}

void GameShellModule::openSettings(SettingsTab tab) {
    m_settingsTab = tab;
    if (m_page == Page::None) openPause();
    if (m_page != Page::Settings) {
        m_stack.push_back(m_page);
        m_page = Page::Settings;
    }
    m_dirty = true;
    m_focus = 0;
}

bool GameShellModule::hideSetting(const std::string& keyOrPrefix, std::string* why) {
    const bool prefix = !keyOrPrefix.empty() && keyOrPrefix.back() == '*';
    const std::string stem = prefix ? keyOrPrefix.substr(0, keyOrPrefix.size() - 1) : keyOrPrefix;
    bool names = false;
    for (const SettingInfo& i : settingsCatalog())
        if (prefix ? std::string_view(i.key).starts_with(stem) : i.key == stem) names = true;
    for (const GameSetting& g : m_gameSettings)
        if (prefix ? g.key.starts_with(stem) : g.key == stem) names = true;
    if (!names) {
        if (why) *why = "no setting is called '" + keyOrPrefix + "' (docs/SETTINGS_REFERENCE.md lists every key)";
        return false;
    }
    if (std::find(m_hiddenSettings.begin(), m_hiddenSettings.end(), keyOrPrefix) == m_hiddenSettings.end()) m_hiddenSettings.push_back(keyOrPrefix);
    m_dirty = true;
    return true;
}

void GameShellModule::showSetting(const std::string& keyOrPrefix) {
    std::erase(m_hiddenSettings, keyOrPrefix);
    m_dirty = true;
}

bool GameShellModule::settingShown(const std::string& key) const {
    for (const std::string& h : m_hiddenSettings) {
        if (!h.empty() && h.back() == '*' ? key.starts_with(std::string_view(h).substr(0, h.size() - 1)) : key == h) return false;
    }
    return true;
}

bool GameShellModule::tabHasRows(SettingsTab tab) const {
    for (const SettingInfo& i : settingsCatalog())
        if (i.tab == tab && settingShown(i.key)) return true;
    for (const GameSetting& g : m_gameSettings)
        if (g.tab == tab && settingShown(g.key)) return true;
    for (const auto& sec : m_sections)
        if (sec->tab == tab && !sec->rows.m_rows.empty()) return true;
    return false;
}

void GameShellModule::switchTab(int direction) {
    if (bindingsView()) { // the bindings table: keyboard and mouse, or the controller
        m_controlsDevice = m_controlsDevice == 0 ? 1 : 0;
        m_dirty = true;
        return;
    }
    if (m_page != Page::Settings) return;
    int k = static_cast<int>(m_settingsTab);
    for (int n = 0; n < kSettingsTabCount; ++n) {
        k = (k + direction + kSettingsTabCount) % kSettingsTabCount;
        if (tabHasRows(static_cast<SettingsTab>(k))) break;
    }
    if (static_cast<SettingsTab>(k) == m_settingsTab) return;
    m_settingsTab = static_cast<SettingsTab>(k);
    m_dirty = true;
    m_focus = 0;
}

std::string GameShellModule::tabsRml() const {
    if (m_page != Page::Settings) return {};
    const bool pad = m_input && m_input->promptStyle() != PromptStyle::Keyboard && m_input->promptStyle() != PromptStyle::Touch;
    const bool touch = m_input && m_input->promptStyle() == PromptStyle::Touch;
    std::string rml;
    if (!touch) rml += "<span class=\"key\">" + prompts(pad ? "{ui.prev}" : "{key:Q}") + "</span>";
    for (int k = 0; k < kSettingsTabCount; ++k) {
        const SettingsTab tab = static_cast<SettingsTab>(k);
        if (!tabHasRows(tab)) continue;
        rml += std::string("<span class=\"tab") + (tab == m_settingsTab ? " on" : "") + "\" data-tab=\"" + std::to_string(k) + "\">" +
               escapeRmlText(tr(settingsTabName(tab))) + "</span>";
    }
    if (!touch) rml += "<span class=\"key\">" + prompts(pad ? "{ui.next}" : "{key:E}") + "</span>";
    return rml;
}

void GameShellModule::addSettingsTab(SettingsTab tab, EngineSettings& s) {
    // What this machine can't run is greyed out with why (G149): the GL tier has none of the vulkanOnly rows (docs/plans/rhi.md
    // R4; KHY_RENDERER=vulkan or the Renderer row brings them back), and rows or choices needing ray tracing, variable-rate
    // shading or more processor threads than there are.
    const MachineCaps caps = m_app ? m_app->machineCaps() : MachineCaps{};
    // The device profile (docs/DEVICE_PROFILE.md): what this device is, and what its profile switched off, at the top of Graphics.
    if (tab == SettingsTab::Graphics && m_app) {
        const DeviceInfo device = m_app->deviceInfo();
        Row head;
        head.kind = Row::Kind::Note;
        head.label = deviceHeaderText(device, tr);
        addRow(std::move(head));
        if (const std::string note = deviceProfileNote(deviceTier(device.targetName), tr); !note.empty()) {
            Row profile;
            profile.kind = Row::Kind::Note;
            profile.label = note;
            addRow(std::move(profile));
        }
    }
    std::string group;
    auto heading = [&](const std::string& g) {
        if (g == group) return;
        group = g;
        Row r;
        r.kind = Row::Kind::Heading;
        r.label = g;
        addRow(std::move(r));
    };
    for (const SettingInfo& info : settingsCatalog()) {
        if (info.tab != tab || !settingShown(info.key)) continue; // the game hid it (hideSetting, G149)
        if (touchMenu() && desktopOnlySetting(info.key)) continue; // a phone has no window, monitor or VSync to choose
        heading(info.group);
        addSettingRow(info, s, &caps);
    }
    for (const GameSetting& g : m_gameSettings) {
        if (g.tab != tab || !settingShown(g.key)) continue;
        const SettingInfo info = gameSettingInfo(g);
        heading(info.group);
        addSettingRow(info, s, nullptr);
    }
    for (const auto& sec : m_sections) {
        if (sec->tab != tab || sec->rows.m_rows.empty()) continue;
        heading(upperText(sec->title));
        addGameRows(m_gameRows, sec->rows.m_rows);
    }
}

void GameShellModule::addSettingRow(const SettingInfo& info, EngineSettings& s, const MachineCaps* caps) {
    Row r;
    r.label = info.label;
    r.hint = tr(info.hint);
    if (info.restart) r.hint += " " + tr("Changes after a restart.");
    if (info.visible) r.visible = [&s, v = info.visible] { return v(s); };
    if (caps) r.locked = tr(settingLockedBy(info, *caps));
    if (caps && m_app && !heavyOptionCost(info.key).empty()) {
        // Heavy for a phone or a weak PC: red while the player has it above what the device's profile starts on. Never blocks.
        r.warn = [this, &s, info] {
            EngineSettings base = m_app->targetDefaultSettings();
            bool heavier = false;
            switch (info.kind) {
            case SettingInfo::Kind::Toggle: heavier = info.toggle && *info.toggle(s) && !*info.toggle(base); break;
            case SettingInfo::Kind::Slider: {
                float now = info.number ? *info.number(s) : info.whole ? float(*info.whole(s)) : 0.0f;
                float was = info.number ? *info.number(base) : info.whole ? float(*info.whole(base)) : 0.0f;
                if (info.key == "performance.pixelBudgetMpx") { // 0 is no limit: the most pixels
                    if (now <= 0.0f) now = 1.0e9f;
                    if (was <= 0.0f) was = 1.0e9f;
                }
                heavier = now > was + 1e-4f;
                // A slider at or under what the profile starts on has nothing to warn about ("off by default" is for switches).
                if (!heavier) return std::string();
                break;
            }
            case SettingInfo::Kind::Choice:
                heavier = info.getIndex && info.getIndex(s) > info.getIndex(base);
                if (!heavier) return std::string();
                break;
            }
            const DeviceInfo device = m_app->deviceInfo();
            return riskWarning(info.key, deviceTier(device.targetName), device.gpu, heavier, tr);
        };
    }
    if (caps && r.locked.empty())
        for (size_t k = 0; k < info.optionNeeds.size(); ++k) {
            r.optionLocked.resize(info.optionNeeds.size());
            r.optionLocked[k] = tr(settingOptionLockedBy(info, k, *caps));
        }
    const std::string key = info.key;
    const bool display = info.display;
    const bool game = findGameSetting(key) != nullptr;
    // Controller rows: the full-screen pane shows what each button does.
    if (key.rfind("controls.", 0) == 0) r.detail = key == "controls.mouseSensitivity" ? Row::Detail::Keyboard : Row::Detail::Controller;
    if (key == "controls.invertY" || key == "controls.invertX") r.detail = Row::Detail::Both;
    auto changed = [this, key, display] { settingChanged(key, display); };
    switch (info.kind) {
    case SettingInfo::Kind::Toggle:
        r.kind = Row::Kind::Toggle;
        r.b = [&s, f = info.toggle] { return f(s); };
        r.onChange = changed;
        if (game) r.onChange = [&s, key, f = info.toggle, changed] {
            s.custom[key] = *f(s) ? "true" : "false";
            changed();
        };
        break;
    case SettingInfo::Kind::Slider:
        r.min = info.min;
        r.max = info.max;
        r.step = info.step;
        r.format = info.format;
        if (info.number) {
            r.kind = Row::Kind::SliderF;
            r.f = [&s, f = info.number] { return f(s); };
            r.onChange = changed;
            if (game) r.onChange = [&s, key, f = info.number, changed] {
                s.custom[key] = shortNumber(*f(s));
                changed();
            };
        } else {
            r.kind = Row::Kind::SliderI;
            r.i = [&s, f = info.whole] { return f(s); };
            r.onChange = changed;
        }
        break;
    case SettingInfo::Kind::Choice: {
        r.kind = Row::Kind::Choice;
        m_choiceIndex.push_back(std::make_unique<int>(0));
        int* index = m_choiceIndex.back().get();
        if (!info.dynamic) {
            r.options = info.options;
            r.i = [index, &s, get = info.getIndex] {
                *index = get(s);
                return index;
            };
            r.onChange = [index, &s, set = info.setIndex, changed] {
                set(s, *index);
                changed();
            };
            if (game) r.onChange = [this, index, &s, key, values = info.values, changed] {
                if (*index >= 0 && static_cast<size_t>(*index) < values.size()) s.custom[key] = values[static_cast<size_t>(*index)];
                loadGameValues(s);
                changed();
            };
            break;
        }
        // The choices this machine has: its monitors, the sizes this monitor runs, the languages.
        std::vector<std::string> values;
        if (key == "graphics.display") {
            const std::vector<Window::DisplayInfo> screens = m_app->window().displays();
            if (screens.size() < 2) return; // one screen: nothing to choose
            for (const Window::DisplayInfo& d : screens) {
                values.push_back(d.name);
                r.options.push_back(d.name + " (" + std::to_string(d.width) + "x" + std::to_string(d.height) + ")");
            }
            // The monitor the window is on now, when the saved one isn't set or isn't plugged in.
            const int on = std::max(0, m_app->window().displayIndex());
            r.i = [index, &s, values, on] {
                *index = on;
                for (size_t k = 0; k < values.size(); ++k)
                    if (values[k] == s.graphics.display) *index = static_cast<int>(k);
                return index;
            };
        } else {
            if (key == "graphics.resolution") {
                values.push_back("auto");
                r.options.push_back(s.graphics.fullscreen ? "Desktop" : "As the game opened");
                for (const Window::Resolution& res : m_app->window().resolutions()) {
                    values.push_back(resolutionText(res.width, res.height));
                    r.options.push_back(std::to_string(res.width) + " x " + std::to_string(res.height));
                }
                const std::string saved = resolutionText(s.graphics.windowWidth, s.graphics.windowHeight);
                if (std::find(values.begin(), values.end(), saved) == values.end()) {
                    values.push_back(saved);
                    r.options.push_back(std::to_string(s.graphics.windowWidth) + " x " + std::to_string(s.graphics.windowHeight));
                }
            } else if (key == "text.language") {
                values.push_back("auto");
                r.options.push_back("Automatic");
                for (const Localization::Language& l : Localization::get().languages()) {
                    values.push_back(l.code);
                    r.options.push_back(l.name);
                }
            }
            r.i = [index, &s, values, get = info.getText] {
                const std::string v = get(s);
                *index = 0;
                for (size_t k = 0; k < values.size(); ++k)
                    if (values[k] == v) *index = static_cast<int>(k);
                return index;
            };
        }
        r.onChange = [this, index, &s, values, set = info.setText, changed, key] {
            if (*index >= 0 && static_cast<size_t>(*index) < values.size()) set(s, values[static_cast<size_t>(*index)]);
            changed();
            if (key == "text.language") m_dirty = true; // the page is drawn again in the new language
        };
        break;
    }
    }
    // Variable-rate shading only where the GPU has a shading-rate image.
    if (key == "graphics.shadingRate" || key == "graphics.shadingRateStrength") {
        auto available = [this] { return !m_app->glTier() && m_app->renderer().shadingRateAvailable(); };
        r.visible = [available, v = r.visible] { return available() && (!v || v()); };
    }
    addRow(std::move(r));
    // Which GPU API (docs/plans/rhi.md R4): read when the game starts, so it applies after a restart.
    if (key == "graphics.renderer") {
        Row note;
        note.kind = Row::Kind::Note;
        const std::string running = gpuBackendName(m_app->window().backend());
        note.live = [&s, running] {
            const GpuChoice choice = gpuChoiceFromName(s.graphics.renderer);
            const bool same = (choice == GpuChoice::Vulkan && running == "Vulkan") || (choice == GpuChoice::Gl && running == "OpenGL") ||
                              (choice == GpuChoice::Gles && running == "OpenGL ES");
            if (choice == GpuChoice::Auto || same) return "Drawing with " + running + ".";
            return "Drawing with " + running + "; the change applies after a restart.";
        };
        addRow(std::move(note));
    }
}

EngineSettings& GameShellModule::engineSettings() {
    return m_settingsModule ? m_settingsModule->settings() : m_settings;
}

void GameShellModule::loadSettings() {
    if (m_settingsModule) return; // SettingsModule loaded and applied them in its own init
    std::string error;
    m_settings = loadSettingsFile(m_settingsPath, &error, m_app->targetDefaultSettings());
    if (!error.empty()) log::get(name())->info("{}", error);
    applySettings();
}

void GameShellModule::applySettings() {
    if (!m_app) return;
    if (m_settingsModule) {
        m_settingsModule->apply();
        return;
    }
    // Only what a player expects a game's settings to change: the game
    // keeps its own camera, light and physics choices.
    m_settings.sanitize();
    const auto& g = m_settings.graphics;
    m_app->window().moveToDisplay(g.display); // the saved monitor, when it's plugged in (ENG-F46)
    m_app->window().applyMode(g.fullscreen, g.exclusiveFullscreen, g.windowWidth, g.windowHeight);
    if (!m_app->glTier()) m_app->renderer().setVSync(g.vsync);
    m_app->setResourceBudget(computeBudget(m_settings, usableCpuCount())); // the frame cap too
    if (!m_app->glTier()) m_app->renderer().setShadingRatePlayer(g.shadingRate, g.shadingRateStrength); // ENG-F06
    if (auto* input = m_app->getModule<InputModule>()) {
        for (int p = 0; p < input->players(); ++p) input->haptics(p).setScale(m_settings.controls.vibration);
        input->setPlayerFeel(playerFeelFrom(m_settings));
    }
    applyTextAndAccessibility(m_settings);
    for (ISettingsListener* listener : m_app->findCapability<ISettingsListener>()) listener->onSettingsChanged(m_settings);
}

bool GameShellModule::saveSettings() {
    if (m_settingsModule) return m_settingsModule->save();
    m_settings.sanitize();
    if (std::string why; settingsSaveBlocked(&why)) {
        log::get(name())->info("settings not saved to '{}': {}", m_settingsPath, why);
        return true;
    }
    if (!saveSettingsFile(m_settings, m_settingsPath)) {
        log::get(name())->error("could not write settings to '{}'", m_settingsPath);
        return false;
    }
    log::get(name())->info("saved settings to '{}'", m_settingsPath);
    return true;
}

bool GameShellModule::isOnline() const {
    if (online) return online();
    if (!m_app) return false;
#if KHY_SHELL_HAS_NET
    NetModule* net = m_app->getModule<NetModule>();
    return net && (net->connected() || net->role() == NetModule::Role::Host);
#else
    return false;
#endif
}

bool GameShellModule::netBusy() const {
    if (isOnline()) return true;
#if KHY_SHELL_HAS_NET
    NetModule* net = m_app ? m_app->getModule<NetModule>() : nullptr;
    return net && net->busy();
#else
    return false;
#endif
}

void GameShellModule::definePauseAction() {
    // Only for button prompts ("{shell.pause} menu" in a game's hints): the
    // menu itself listens to Start, Select and Esc directly.
    for (int p = 0; m_input && p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        if (!m.action("shell.pause")) m.defineAction({ "shell.pause", "Pause menu", "Menus", "shell" });
        if (m.bindingsFor("shell.pause").empty()) {
            m.addBinding(InputModule::bind("shell.pause", InputModule::key(khy::Key::Escape)));
            m.addBinding(InputModule::bind("shell.pause", InputModule::pad(khy::PadButton::Start)));
        }
    }
}

void GameShellModule::init(Application& app) {
    m_app = &app;
    // A Lua project run by another game's program (the launcher's Blank, 3D base ...): its own name and line on the title,
    // not the program's ("Starter Game", "Your game starts here").
    // Also a Lua game pointed at with KHY_SCRIPTS_DIR alone (two_d_demo and scribble_dungeon run by starter_game, G998): the
    // game.json beside its scripts/ folder.
    std::string project;
    if (const char* dir = std::getenv("KHY_PROJECT_DIR"); dir && *dir) project = dir;
    else if (const char* scripts = std::getenv("KHY_SCRIPTS_DIR"); scripts && *scripts) project = gameFolderOfScripts(scripts);
    if (!project.empty()) {
        const GameManifest m = currentProjectManifest(project);
        if (!m.title.empty()) {
            m_title = m.title;
            m_subtitle = m.description;
        }
    }
    m_input = app.getModule<InputModule>();
    definePauseAction();
    m_lobby = app.getModule<LobbyModule>();
    m_panel = app.getModule<DemoPanelModule>();
    m_settingsModule = app.getModule<SettingsModule>();
    // Esc is the pause key here, never "quit at once".
    app.window().setQuitOnEscape(false);
    loadSettings();

    auto* ui = app.getModule<UiModule>();
    if (ui && ui->running()) {
        m_doc = ui->loadText(uipages::text("game_shell"), uipages::url("game_shell"));
        if (!m_doc) log::get(name())->error("could not build the menu document");
        else if (!m_style.empty() && !m_doc.addStyle(m_style)) log::get(name())->warn("the game's menu style did not parse");
        if (m_doc && !m_theme.empty()) m_doc.setClass(m_theme, true);
        initControllerNotice(ui);
    }
    if (m_doc) {
        for (const char* event : { "click", "mousedown", "mouseover" }) // mouseover: the hint follows the mouse
            m_doc.root().listen(event, [this](const ui::ElementEvent& e) {
                if (e.type == "mouseover") onHover(e.target());
                else {
                    if (e.type == "mousedown" && touchMenu() && m_page != Page::None) { // a finger: a drag may be a scroll
                        m_fingerDown = true;
                        m_fingerMode = 0;
                        m_fingerRow = -1;
                        m_fingerX = e.x;
                        m_fingerY = e.y;
                        if (ui::Element menu = m_doc.find("menu")) m_fingerScroll = menu.scrollTop();
                    }
                    onClick(e.target(), e.x, e.type == "mousedown");
                }
            });
        m_rowsEl = m_doc.find("rows");
        showClosed(m_doc);
        // Above the game's own documents (the HUD, the lobby).
        m_doc.toFront();
    }

    // A benchmark or a headless check plays the game, not the menu.
    const bool skip = !m_startOnTitle || app.benchmark() || envIs("0");
    if (envIs("pause")) {
        m_openAt = 1.5f;
        m_openPage = Page::Pause;
    } else if (envIs("controls") && dev::env("KHY_MENU_SEARCH")) {
        // KHY_MAIN_MENU=controls KHY_MENU_SEARCH=jump: the bindings table searched (screenshots).
        m_search = dev::env("KHY_MENU_SEARCH");
        m_openAt = 1.5f;
        m_openPage = Page::Controls;
    } else if (envIs("controls")) {
        // KHY_MAIN_MENU=controls: the controls page (screenshots); KHY_MENU_PICK_KEY=<scancode> clicks that key on its picture.
        m_openAt = 1.5f;
        m_openPage = Page::Controls;
    } else if (envIs("touch")) {
        // KHY_MAIN_MENU=touch: the touch layout editor (screenshots).
        m_openAt = 1.5f;
        m_openPage = Page::Controls;
        m_openTouchEdit = true;
    } else if (const char* hv = dev::env("KHY_MAIN_MENU"); hv && (std::strcmp(hv, "hud") == 0 || std::strncmp(hv, "hud:", 4) == 0)) {
        // KHY_MAIN_MENU=hud (or hud:<seconds>, once the game's HUD has something in it): the HUD layout editor (screenshots).
        m_openAt = hv[3] == ':' ? std::max(0.1f, khy::toFloat(hv + 4)) : 1.5f;
        m_openPage = Page::Settings;
        m_openHudEdit = true;
    } else if (envIs("online")) {
        // KHY_MAIN_MENU=online: the Play online page from the title (screenshots, the row 83 list check).
        m_openOnline = true;
    } else if (envIs("settings") || envIs("controls") || envIs("mods")) {
        m_openAt = 1.5f;
        m_openPage = envIs("settings") ? Page::Settings : envIs("mods") ? Page::Mods : Page::Controls;
    } else if (const char* v = dev::env("KHY_MAIN_MENU"); v && std::strncmp(v, "settings:", 9) == 0) {
        // KHY_MAIN_MENU=settings:graphics: that tab (screenshots of each tab).
        SettingsTab tab = SettingsTab::Display;
        std::string tabName = v + 9;
        if (const size_t colon = tabName.find(':'); colon != std::string::npos) { // settings:controls:3, the 4th row
            m_openFocus = khy::toInt(tabName.c_str() + colon + 1);
            tabName.resize(colon);
        }
        if (!settingsTabFromName(tabName, tab)) log::get(name())->warn("KHY_MAIN_MENU={}: no such tab (display, graphics, effects, sound, controls, accessibility, game)", v);
        m_settingsTab = tab;
        m_openAt = 1.5f;
        m_openPage = Page::Settings;
    }
    if (!skip && m_openPage == Page::None) setPage(Page::Title);
    if (skip) m_openOnline = false;
}

void GameShellModule::showClosed(ui::Document doc) {
    if (!doc) return;
    doc.show();
    showDocument(doc, false);
}

const char* GameShellModule::menuRml() { return uipages::embedded("game_shell"); }

namespace {

// The text written directly in an element (its label), not in its children.
std::string ownText(ui::Element el) {
    std::string text;
    for (size_t i = 0; i < el.childCount(); ++i) text += el.child(i).text();
    return text;
}

ui::Element childWithClass(ui::Element el, const char* cls) {
    for (size_t i = 0; i < el.childCount(); ++i)
        if (el.child(i).hasClass(cls)) return el.child(i);
    return nullptr;
}

ui::Element withOptions(ui::Element el) {
    if (el.hasAttribute("data-options")) return el;
    for (size_t i = 0; i < el.childCount(); ++i)
        if (ui::Element e = withOptions(el.child(i))) return e;
    return nullptr;
}

} // namespace

float GameShellModule::fitMenuWidth(ui::Document doc, const MenuWidth& w) {
    ui::Element menu = doc ? doc.find("menu") : nullptr;
    ui::Element rows = doc ? doc.find("rows") : nullptr;
    if (!menu || !rows) return w.width;
    const float dp = std::max(doc.dpRatio(), 0.01f);
    // The box around the rows: their 20dp side padding and room for the scroll bar (440dp box, 380dp rows).
    constexpr float kBoxExtra = 60.0f;
    // Between a label and its value, and the focused row's extra left padding (32dp instead of 20dp).
    constexpr float kGap = 24.0f, kFocusShift = 12.0f;

    float neededDp = 0.0f;
    if (w.grow) {
        // Measure the values on one line, in rows far wider than any text: a float is never
        // wider than its row, so in the current rows a long value would measure short.
        menu.setClass("wrap", false);
        menu.setProperty("max-width", "none");
        menu.setProperty("width", "100000px");
        for (size_t i = 0; i < rows.childCount(); ++i)
            if (rows.child(i).hasClass("item")) rows.child(i).setProperty("width", "90000px");
        doc.update();
        for (size_t i = 0; i < rows.childCount(); ++i) {
            ui::Element row = rows.child(i);
            if (!row.hasClass("item") || row.hasClass("hidden")) continue;
            float px = std::floor(row.textWidth(ownText(row)));
            if (ui::Element value = childWithClass(row, "value")) {
                float valuePx = value.width(ui::Area::Border);
                if (ui::Element opts = withOptions(value)) {
                    // Swap the shown option's width for the widest option's.
                    const std::string all = opts.attribute("data-options", "");
                    float widest = 0.0f;
                    size_t start = 0;
                    while (start <= all.size()) {
                        size_t end = all.find('\n', start);
                        if (end == std::string::npos) end = all.size();
                        widest = std::max(widest, std::floor(opts.textWidth(all.substr(start, end - start))));
                        start = end + 1;
                    }
                    const float current = std::floor(opts.textWidth(ownText(opts)));
                    valuePx += std::max(widest - current, 0.0f);
                }
                px += kGap * dp + valuePx;
            }
            neededDp = std::max(neededDp, px / dp + kFocusShift + 2.0f); // +2: rounding of the measured widths
        }
    }
    // The widest the box may be on this window.
    const float capDp = doc.viewSize().x * w.maxScreen / dp - kBoxExtra;
    const float rowDp = w.grow ? std::max(w.width, std::min(neededDp, capDp)) : w.width;
    // A value that is still too wide wraps, inside its row (the rows are flow roots, so they grow taller).
    menu.setClass("wrap", !w.grow || neededDp > capDp);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1fdp", static_cast<double>(rowDp + kBoxExtra));
    menu.setProperty("width", buf);
    std::snprintf(buf, sizeof(buf), "%.1f%%", static_cast<double>(w.maxScreen * 100.0f));
    menu.setProperty("max-width", buf);
    std::snprintf(buf, sizeof(buf), "%.1fdp", static_cast<double>(rowDp));
    for (size_t i = 0; i < rows.childCount(); ++i) {
        ui::Element row = rows.child(i);
        if (row.hasClass("item") || row.hasClass("text") || row.hasClass("colhead")) row.setProperty("width", buf);
    }
    return rowDp;
}

void GameShellModule::shutdown() {
    m_doc.close(); // its listeners go with it
    if (m_bindingsChanged && m_input) m_input->save();
}

void GameShellModule::setGameInput(bool enabled) {
    if (!m_input || m_gameInputOff == !enabled) return;
    m_gameInputOff = !enabled;
    for (int p = 0; p < m_input->players(); ++p) {
        m_input->map(p).setContextEnabled("game", enabled);
        if (!enabled) m_input->map(p).resetStates(); // nothing stays held while the menu is up
    }
}

void GameShellModule::setFrozen(bool frozen) {
    if (frozen == m_frozen || !m_app) return;
    if (frozen && m_app->isPaused()) return; // someone else paused it (the developer panel): theirs to undo
    m_frozen = frozen;
    m_app->setPaused(frozen);
}

void GameShellModule::setPage(Page page) {
    const Page was = m_page;
    m_page = page;
    m_dirty = true;
    m_capture.clear();
    if (page == Page::None) m_stack.clear();
    const bool open = page != Page::None;
    setGameInput(!open);
    if (m_panel) {
        if (open && !m_panelHidden) {
            m_panelHidden = true;
            m_panel->setVisible(false);
        } else if (!open && m_panelHidden) {
            m_panelHidden = false;
            m_panel->setVisible(true);
        }
    }
    if (m_lobby && m_lobbySuspended != open) {
        m_lobbySuspended = open;
        m_lobby->setSuspended(open);
    }
    // The mouse is free in a menu (and stays free after it: every game
    // takes it back with a click, as after Esc).
    if (open && was == Page::None) {
        m_app->window().setMouseCaptured(false);
        if (m_doc) m_doc.toFront(); // over documents the game opened since
    }
    // Freezing: the pause menu offline; the title once the game behind it
    // has settled (frameStart).
    const Page root = m_stack.empty() ? page : m_stack.front();
    if (!open) {
        setFrozen(false);
        m_titleAt = -1.0f;
    } else if (root == Page::Pause) {
        setFrozen(!netBusy());
    } else if (root == Page::Title && was == Page::None) {
        m_titleAt = kTitleSettle;
    }
    m_focus = 0;
    showMenu();
}

void GameShellModule::showMenu() {
    const bool shown = m_page != Page::None && !m_hidden;
    showDocument(m_doc, shown);
    if (shown == m_shown) return;
    m_shown = shown;
    log::get(name())->info("menu {}", shown ? "shown" : "hidden");
}

void GameShellModule::stepAside() {
    const bool now = hidden && hidden();
    if (now == m_hidden) return;
    m_hidden = now;
    const Page root = m_stack.empty() ? m_page : m_stack.front();
    const bool title = root == Page::Title || root == Page::Modes;
    if (now) {
        if (m_page != Page::None && !title) closeMenu(); // the editor was opened over a pause or settings page
    } else if (m_page != Page::None && title) {
        setFrozen(false); // Play: the game runs a moment behind its title, then waits there
        m_titleAt = kTitleSettle;
    }
    m_dirty = true;
    showMenu();
}

void GameShellModule::openPause() {
    if (m_page != Page::None) return;
    setPage(Page::Pause);
}

void GameShellModule::startTouchEdit() {
    if (!m_input) return;
    m_touchEditing = true;
    showDocument(m_doc, false); // the game (still frozen) shows behind the controls
    m_input->editTouch(true);
}

void GameShellModule::addHudRows() {
    UiModule* ui = m_app->getModule<UiModule>();
    if (!ui || !ui->hudEditable() || ui->hudElements().empty()) return;
    auto row = [this](Row::Kind kind, const char* label, const char* hint, std::function<void()> fn) {
        Row r;
        r.kind = kind;
        r.label = label;
        r.hint = hint;
        r.onChange = std::move(fn);
        addRow(std::move(r));
    };
    row(Row::Kind::Heading, "HUD", "", nullptr);
    row(Row::Kind::Button, "Edit HUD layout", "Move, size or hide parts of the HUD, on the game itself. A phone keeps one layout upright and one sideways.",
        [this] { startHudEdit(); });
    row(Row::Kind::Button, "Reset HUD layout", "Every part of the HUD back where the game puts it, upright and sideways.", [this] {
        if (UiModule* u = m_app->getModule<UiModule>()) {
            u->hudLayout().reset(HudShape::Landscape);
            u->hudLayout().reset(HudShape::Portrait);
            (void)u->saveHudLayout();
        }
    });
    row(Row::Kind::Heading, "", "", nullptr);
}

void GameShellModule::startHudEdit() {
    UiModule* ui = m_app->getModule<UiModule>();
    if (!ui) return;
    m_hudEditing = true;
    showDocument(m_doc, false); // the game (still frozen) shows behind its HUD
    ui->editHud(true);
}

void GameShellModule::quitGame() {
    if (onQuit && onQuit()) return;
    m_app->window().requestClose();
}

void GameShellModule::closeMenu() {
    if (m_settingsChanged) {
        saveSettings();
        m_settingsChanged = false;
    }
    if (m_bindingsChanged && m_input) {
        m_input->save();
        m_bindingsChanged = false;
    }
    setPage(Page::None);
}

bool GameShellModule::play() {
    if (m_page == Page::None) return false;
    if (m_page == Page::Title && !m_modes.empty()) { // the player picks a mode: the modes page, as the title's Play button
        m_stack.push_back(m_page);
        m_page = Page::Modes;
        m_dirty = true;
        m_focus = 0;
        return true;
    }
    const bool title = m_page == Page::Title;
    closeMenu();
    if (title && onPlay) onPlay("");
    return true;
}

void GameShellModule::showTitle() {
    m_stack.clear();
    if (m_page != Page::None) setPage(Page::None);
    setPage(Page::Title);
}

GameShellModule::DeviceClass GameShellModule::deviceClass() const {
    return m_controlsDevice == 0 ? DeviceClass::KeyboardMouse : DeviceClass::Controller;
}

void GameShellModule::addRow(Row row) {
    m_rows.push_back(std::move(row));
}

void GameShellModule::addGameRows(const std::vector<Row>& source, const std::vector<size_t>& indices) {
    for (size_t i : indices) addRow(source[i]);
}

void GameShellModule::buildPage() {
    m_dirty = false;
    m_rows.clear();
    m_wide = wantWide();
    if (m_doc) {
        m_doc.setClass("wide", m_wide);
        m_doc.setClass("bindings", m_wide && m_page == Page::Controls);
    }
    m_bheadShown = m_mapShown = "-";
    auto button = [&](std::string label, std::function<void()> fn) {
        Row r;
        r.kind = Row::Kind::Button;
        r.label = std::move(label);
        r.onChange = std::move(fn);
        addRow(std::move(r));
    };
    auto heading = [&](std::string label) {
        Row r;
        r.kind = Row::Kind::Heading;
        r.label = std::move(label);
        addRow(std::move(r));
    };
    auto push = [this](Page p) {
        m_stack.push_back(m_page);
        m_page = p;
        m_dirty = true;
        m_focus = 0;
    };
    auto play = [this](const std::string& mode) {
        closeMenu();
        if (onPlay) onPlay(mode);
    };
    std::string title = m_title, subtitle = m_subtitle;
    EngineSettings& s = engineSettings();
    switch (m_page) {
    case Page::None:
        break;
    case Page::Title:
        if (m_app && !m_app->safeStartNotice().empty()) { // a reset or a crash-loop safe start (docs/SAFE_START.md): said once, at the top
            Row note;
            note.kind = Row::Kind::Note;
            note.label = m_app->safeStartNotice();
            addRow(std::move(note));
        }
        if (m_modes.empty()) button("Play", [play] { play(""); });
        else button("Play", [push] { push(Page::Modes); });
#if KHY_SHELL_HAS_NET
        if (m_onlinePage && m_app->getModule<NetModule>()) button("Play online", [this, push] {
                push(Page::Online);
                refreshOnline();
            });
        for (const HostedGame& g : m_friends) {
            button(g.label, [this, g] {
                closeMenu(); // to the game (a lobby game: its lobby, where the host's picks show)
                NetModule* net = m_app->getModule<NetModule>();
                std::string error;
                if (net && !net->join(g.address, g.port, &error)) log::get(name())->warn("Can't join {}: {}", g.label, error);
            });
        }
#endif
        button("Settings", [push] { push(Page::Settings); });
        button("Controls", [push] { push(Page::Controls); });
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->mods().found.empty()) button("Mods", [push] { push(Page::Mods); });
        button("Quit", [this] { quitGame(); });
        break;
    case Page::Mods: {
        // ENG-G14: every pack found, on or off; why one that's on doesn't load.
        title = "Mods";
        subtitle = "Changes apply at once";
        auto* scripts = m_app->getModule<ScriptModule>();
        if (!scripts) {
            button("Back", [this] { back(); });
            break;
        }
        Mods& mods = scripts->mods();
        // In the player's order (mods.json's, then any pack it doesn't list): a later pack's files win.
        std::vector<const packs::PackManifest*> shown;
        for (const packs::ModList::Entry& e : mods.list.entries)
            for (const packs::PackManifest& m : mods.found)
                if (m.id == e.id && std::find(shown.begin(), shown.end(), &m) == shown.end()) shown.push_back(&m);
        for (const packs::PackManifest& m : mods.found)
            if (std::find(shown.begin(), shown.end(), &m) == shown.end()) shown.push_back(&m);
        if (shown.size() > 1) subtitle = "Changes apply at once. Lower in the list wins when two packs change the same file";
        m_modOn = std::make_unique<bool[]>(shown.size());
        for (size_t k = 0; k < shown.size(); ++k) {
            const packs::PackManifest& m = *shown[k];
            m_modOn[k] = mods.list.enabled(m.id);
            Row r;
            r.kind = Row::Kind::Toggle;
            r.label = m.title + " " + m.version + (m.kind == packs::Kind::Dlc ? " (DLC)" : "");
            r.format = m.description;
            bool* on = &m_modOn[k];
            r.b = [on] { return on; };
            const std::string id = m.id;
            r.onChange = [this, scripts, id, on] {
                scripts->mods().list.setEnabled(id, *on);
                std::string error;
                if (!scripts->applyMods(&error)) log::get(name())->warn("Mods: {}", error);
            };
            addRow(std::move(r));
            // The switch itself says on or off; a note only when a pack that is
            // on still didn't load, saying why.
            Row note;
            note.kind = Row::Kind::Note;
            note.live = [scripts, id] { return scripts->mods().whyNot(id); };
            note.visible = [scripts, id] {
                const Mods& now = scripts->mods();
                return !now.mounted(id) && !now.whyNot(id).empty();
            };
            addRow(std::move(note));
            if (k > 0) {
                // Reordering (ENG-G14): this pack loads before the one above it, so that one's files win.
                std::vector<std::string> order;
                order.reserve(shown.size());
                for (const packs::PackManifest* each : shown) order.push_back(each->id);
                button("Load before " + shown[k - 1]->title, [this, scripts, order, k] {
                    Mods& now = scripts->mods();
                    for (size_t i = 0; i < order.size(); ++i) now.list.move(order[i], i); // the list holds every pack, in this order
                    now.list.move(order[k], k - 1);
                    std::string error;
                    if (!scripts->applyMods(&error)) log::get(name())->warn("Mods: {}", error);
                    m_dirty = true; // drawn again in the new order
                });
            }
        }
        for (const packs::Problem& p : mods.problems) {
            Row note;
            note.kind = Row::Kind::Note;
            note.label = p.pack + ": " + p.message; // fixed text: no live function needed
            addRow(std::move(note));
        }
        button("Back", [this] { back(); });
        break;
    }
    case Page::Online: {
        // Row 83: the game's server list (NetModule::directories, KHY_DIRECTORIES) and the games hosted on this network.
        title = "Play online";
        subtitle = "Choose a game to join";
#if KHY_SHELL_HAS_NET
        NetModule* net = m_app->getModule<NetModule>();
        if (net) {
            heading("Internet servers");
            Row status;
            status.kind = Row::Kind::Note;
            status.live = [net] {
                if (net->directories.empty()) return std::string("This game has no server list.");
                const std::string& sHere = net->serverListStatus();
                return sHere.empty() ? std::string("Asking the server list...") : sHere;
            };
            addRow(std::move(status));
            const std::vector<server::DirectoryEntry>& listed = net->directoryServers();
            for (const net::ServerChoice& c : net::serverChoices(listed, net::kProtocolVersion, net->hasJoinPassword(), NetModule::listJoinsOverUdp())) {
                if (!c.joinable()) {
                    Row note;
                    note.kind = Row::Kind::Note;
                    note.label = c.label + " (" + c.why + ")";
                    addRow(std::move(note));
                    continue;
                }
                const server::DirectoryEntry entry = listed[c.index];
                Row r;
                r.kind = Row::Kind::Button;
                r.label = "Join " + c.label;
                r.format = net::joinAddressText(entry.address, entry.port); // under the menu while focused
                r.onChange = [this, net, entry] {
                    std::string error;
                    if (net->joinListed(entry, &error)) closeMenu(); // to the game, which runs while it connects
                    else log::get(name())->warn("Can't join {}: {}", entry.name, error);
                };
                addRow(std::move(r));
            }
            heading("On this network");
            if (m_friends.empty()) {
                Row note;
                note.kind = Row::Kind::Note;
                note.label = "No game hosted here yet.";
                addRow(std::move(note));
            }
            for (const HostedGame& g : m_friends) {
                button(g.label, [this, net, g] {
                    std::string error;
                    if (net->join(g.address, g.port, &error)) closeMenu();
                    else log::get(name())->warn("Can't join {}: {}", g.label, error);
                });
            }
            button("Refresh", [this] { refreshOnline(); });
        }
#endif
        button("Back", [this] { back(); });
        break;
    }
    case Page::Modes:
        subtitle = "Choose a game";
        for (const Mode& m : m_modes) {
            Row r;
            r.kind = Row::Kind::Button;
            r.label = m.label;
            r.format = m.description; // shown under the menu while focused
            const std::string id = m.id;
            r.onChange = [play, id] { play(id); };
            addRow(std::move(r));
        }
        button("Back", [this] { back(); });
        break;
    case Page::Pause: {
        title = "Paused";
        subtitle.clear();
        Row note;
        note.kind = Row::Kind::Text;
        note.live = [this] { return isOnline() ? std::string("Online: the game keeps running while this menu is open.") : std::string(); };
        addRow(std::move(note));
        button("Resume", [this] { closeMenu(); });
        addGameRows(m_gameRows, m_pauseRows.m_rows);
        if (m_panel && m_panel->hasContent()) {
            // The demo's own panel, live: the game runs while it's used.
            button("Demo settings", [this] {
                closeMenu();
                m_panel->setState(DemoPanelModule::State::Active);
            });
        }
        button("Settings", [push] { push(Page::Settings); });
        button("Controls", [push] { push(Page::Controls); });
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->mods().found.empty()) button("Mods", [push] { push(Page::Mods); });
        button("Main menu", [this] {
            closeMenu();
            if (onMainMenu) onMainMenu();
            showTitle();
        });
        button("Quit", [this] { quitGame(); });
        break;
    }
    case Page::Settings: {
        // Tabs of rows drawn from the settings catalog (khy/SettingsCatalog.h), then the game's own
        // (settings(), addGameSetting(), Lua's settings.add): every row has a hint under the menu.
        title = "Settings";
        subtitle.clear();
        m_choiceIndex.clear();
        loadGameValues(s);
        if (!tabHasRows(m_settingsTab)) m_settingsTab = SettingsTab::Display;
        if (m_confirmLeft < 0.0f) m_confirmBefore = s.graphics;
        if (touchMenu()) button("Back", [this] { back(); }); // a phone: the way out at the top, not only after a long list
        addSettingsTab(m_settingsTab, s);
        heading("");
        if (m_settingsTab == SettingsTab::Display) addHudRows();
        if (m_settingsTab == SettingsTab::Controls) {
            button("Change buttons", [push] { push(Page::Controls); });
            m_rows.back().hint = "Which key or button does what, for the keyboard and mouse or a controller.";
            m_rows.back().detail = Row::Detail::Both;
            addTouchRows();
            heading("");
        }
        // G147 (Kees 2026-11-28: "there's no button to apply the settings"): most rows already change the game as
        // they are picked; Apply uses every change and keeps it now (Back keeps them too), and says so.
        button("Apply", [this] {
            applySettings();
            if (saveSettings()) m_settingsChanged = false;
            if (m_bindingsChanged && m_input) {
                m_input->save();
                m_bindingsChanged = false;
            }
            m_dirty = true;
        });
        m_rows.back().hint = "Uses every change now and keeps it for the next time the game starts. A new GPU API (Vulkan or OpenGL) is used from the next start.";
        {
            Row note;
            note.kind = Row::Kind::Note;
            note.live = [this] { return m_settingsChanged || m_bindingsChanged ? std::string("Changed: Apply keeps it.") : std::string("Applied and kept."); };
            addRow(std::move(note));
        }
        button("Defaults", [this, &s] {
            const std::map<std::string, std::string> custom = s.custom;
            s = m_app->targetDefaultSettings();
            s.custom = custom;
            for (const GameSetting& g : m_gameSettings) s.custom.erase(g.key); // the game's own back to its defaults too
            loadGameValues(s);
            settingChanged("", false);
        });
        m_rows.back().hint = "Every setting back to how this device starts.";
        button("Back", [this] { back(); });
        break;
    }
    case Page::Controls: {
        title = "Controls";
        subtitle.clear();
        if (m_input && m_input->promptStyle() != PromptStyle::Keyboard && m_controlsDevice == 0 && !m_bindingsChanged) m_controlsDevice = 1;
        {
            Row r;
            r.kind = Row::Kind::Choice;
            r.label = "Buttons of";
            r.options = { "Keyboard and mouse", "Controller" };
            r.i = [this] { return &m_controlsDevice; };
            r.onChange = [this] { m_dirty = true; };
            r.visible = [this] { return !m_wide; }; // full screen: both columns side by side
            addRow(std::move(r));
        }
        if (m_input) {
            const InputMap& map = m_input->map(0);
            std::string category;
            for (const std::string& id : remappable(map, debugToolsAllowed())) {
                const ActionDef* a = map.action(id);
                if (a->category != category) {
                    category = a->category;
                    std::string upper = category;
                    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    heading(upper);
                    m_rows.back().visible = [this] { return m_search.empty(); };
                }
                Row r;
                r.kind = Row::Kind::Binding;
                r.label = a->label.empty() ? a->id : a->label;
                r.action = a->id;
                r.category = a->category;
                r.hint = m_wide ? "Pick a box with Left and Right or the mouse, press Enter, then the new key or button."
                                : "Press Enter, then the new key or button.";
                r.visible = [this, label = tr(r.label), rowCategory = r.category] { return searchMatches(label, rowCategory, m_search); };
                addRow(std::move(r));
            }
        }
        heading("");
        // On-screen sticks and buttons: move, resize and rebind them on the game itself.
        if (m_input) button("Touch controls", [this] { startTouchEdit(); });
        if (m_input) m_rows.back().detail = Row::Detail::Touch;
        button("Reset to defaults", [this] {
            for (int p = 0; m_input && p < m_input->players(); ++p) m_input->map(p).restoreDefaults();
            definePauseAction();
            m_bindingsChanged = true;
        });
        if (m_advanced) button("Advanced", [this] {
            closeMenu();
            m_advanced();
        });
        button("Back", [this] { back(); });
        break;
    }
    }
    if (!m_doc || !m_rowsEl) return;
    // Land on the first row that does something.
    if (m_focus >= m_rows.size() || !m_rows[m_focus].focusable())
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].focusable()) {
                m_focus = i;
                break;
            }
    std::string rml;
    bool headed = false; // the full-screen binding table's column titles
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        const std::string id = std::to_string(i);
        const std::string attrs = khy::concat("id=\"r", id, "\" data-row=\"", id, "\"");
        if (!r.locked.empty() && r.kind >= Row::Kind::SliderF) {
            rml += "<div class=\"item locked\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\">" + escapeRmlText(r.locked) +
                   "</span></div>";
            continue;
        }
        switch (r.kind) {
        case Row::Kind::Heading:
            if (m_wide && m_page == Page::Controls && !headed && !r.label.empty()) { // the table's titles above its first group
                const bool keys = m_controlsDevice == 0;
                rml += "<div class=\"colhead\"><span class=\"cact\">" + escapeRmlText(tr("ACTION")) + "</span><span class=\"hcells\"><span class=\"hc\">" +
                       escapeRmlText(tr(keys ? "KEY" : "BUTTON")) + "</span><span class=\"hc\">" + escapeRmlText(tr(keys ? "SECOND KEY" : "SECOND BUTTON")) +
                       "</span><span class=\"hc trig\">" + escapeRmlText(tr("PRESS TYPE")) + "</span></span></div>";
                headed = true;
            }
            rml += "<div class=\"heading\" " + attrs + ">" + escapeRmlText(r.label) + "</div>";
            break;
        case Row::Kind::Text:
        case Row::Kind::Note:
            khy::append(rml, "<div class=\"text\" ", attrs, "><span id=\"v", id, "\"></span></div>");
            break;
        case Row::Kind::Button:
            rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "</div>";
            break;
        case Row::Kind::Toggle:
            khy::append(rml, "<div class=\"item\" ", attrs, ">", escapeRmlText(r.label), "<span class=\"value\"><span class=\"box\" id=\"v", id, "\"></span></span></div>");
            break;
        case Row::Kind::Choice:
            rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\">" + DemoPanelModule::stepperRml(id) +
                   "</span></div>";
            break;
        case Row::Kind::SliderF:
        case Row::Kind::SliderI:
            khy::append(rml, "<div class=\"item\" ", attrs, ">", escapeRmlText(r.label), "<span class=\"value\" id=\"v", id, "\"></span><div class=\"bar\" id=\"b", id, "\"><div class=\"fill\" id=\"f", id, "\"><div class=\"knob\" id=\"k", id, "\"></div></div></div></div>");
            break;
        case Row::Kind::Binding:
            if (m_wide) {
                // The table: the action, its two keys and its press type (onClick: data-col).
                if (!headed) {
                    const bool keys = m_controlsDevice == 0;
                    // (Kees 2026-12-21: a real table header, laid out like the rows under it so each title sits over its column)
                    rml += "<div class=\"colhead\"><span class=\"cact\">" + escapeRmlText(tr("ACTION")) + "</span><span class=\"hcells\"><span class=\"hc\">" +
                           escapeRmlText(tr(keys ? "KEY" : "BUTTON")) + "</span><span class=\"hc\">" + escapeRmlText(tr(keys ? "SECOND KEY" : "SECOND BUTTON")) +
                           "</span><span class=\"hc trig\">" + escapeRmlText(tr("PRESS TYPE")) + "</span></span></div>";
                }
                headed = true;
                rml += "<div class=\"item brow\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\"><span class=\"cell\" data-col=\"0\" id=\"v" +
                       id + "\"></span><span class=\"cell\" data-col=\"1\" id=\"k" + id + "\"></span><span class=\"cell trig\" data-col=\"2\" id=\"t" + id +
                       "\"></span></span></div>";
            } else
                rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\" id=\"v" + id + "\"></span></div>";
            break;
        }
    }
    m_rowsEl.setMarkup(rml);
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const std::string id = std::to_string(i);
        m_rows[i].el = m_doc.find("r" + id);
        m_rows[i].value = m_doc.find("v" + id);
        m_rows[i].value2 = m_doc.find("k" + id);
        m_rows[i].value3 = m_doc.find("t" + id);
        m_rows[i].countEl = m_doc.find("c" + id);
        m_rows[i].shownCount.clear();
        m_rows[i].shown2.clear();
        m_rows[i].shown3.clear();
        m_rows[i].fill = m_doc.find("f" + id);
        m_rows[i].shown.clear();
        m_rows[i].shownFill = -1.0f;
        // The widest choice sizes the row (fitMenuWidth), not the one shown now.
        if (m_rows[i].kind == Row::Kind::Choice && m_rows[i].value && m_rows[i].locked.empty()) {
            std::string all;
            for (const std::string& o : m_rows[i].options) all += (all.empty() ? "" : "\n") + o;
            m_rows[i].value.setAttribute("data-options", all);
        }
    }
    m_fitDirty = true;
    if (ui::Element e = m_doc.find("brand")) e.setMarkup(escapeRmlText(m_brand));
    // G650: which build this is (khy/BuildCommit.h), red when the play-games stamp names another commit.
    // In a proof run (or on a wrong stamp) the debug overlay already draws the line over every frame, menu included:
    // the menu leaves its own empty so the two don't sit on top of each other.
    if (ui::Element e = m_doc.find("build")) {
        const bool overlay = buildStampOnScreen();
        e.setMarkup(overlay ? std::string() : escapeRmlText(buildStamp().line()));
        e.setClass("wrong", !overlay && buildStamp().mismatch);
    }
    if (ui::Element e = m_doc.find("title")) e.setMarkup(escapeRmlText(title));
    if (ui::Element e = m_doc.find("subtitle")) {
        e.setMarkup(prompts(subtitle));
        e.setClass("hidden", subtitle.empty());
    }
    if (ui::Element e = m_doc.find("tabs")) {
        const std::string tabs = tabsRml();
        e.setMarkup(tabs);
        e.setClass("hidden", tabs.empty());
    }
    m_hintShown.clear();
    m_aboutShown = "-";
    m_detailShown = "-";
    // KHY_MAIN_MENU=settings:tab:n (screenshots): the n-th row that does something.
    if (m_openFocus >= 0) {
        int n = m_openFocus;
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].focusable() && rowVisible(m_rows[i]) && n-- == 0) m_focus = i;
        m_openFocus = -1;
    }
}

bool GameShellModule::rowVisible(const Row& r) const {
    if (r.visible && !r.visible()) return false;
    if (r.kind == Row::Kind::Text && r.live && r.live().empty()) return false;
    return true;
}

std::string GameShellModule::menuHintText(HintDevice device, bool bindings, bool settingsPage, bool canGoBack) {
    if (device == HintDevice::Touch) return tr("Tap a row to choose it");
    if (device == HintDevice::Keyboard && bindings)
        return "{key:PageUp}{key:PageDown} " + tr("keyboard or controller") + "  ·  " + tr("type to search") + "  ·  {key:Left}{key:Right} " +
               tr("column") + "  {key:Enter} " + tr("change") + "  {key:Delete} " + tr("clear") + "  {key:Escape} " + tr("back");
    if (bindings)
        return "{ui.prev}{ui.next} " + tr("keyboard or controller") + "  {ui.left}{ui.right} " + tr("column") + "  {ui.accept} " + tr("change") +
               "  {ui.back} " + tr("back");
    if (device == HintDevice::Keyboard)
        return (settingsPage ? "{key:Q}{key:E} " + tr("tab") + "  " : std::string()) + "{key:Up}{key:Down} " + tr("choose") + "  {key:Left}{key:Right} " +
               tr("change") + "  {key:Enter} " + tr("select") + (canGoBack ? "  {key:Escape} " + tr("back") : "");
    return (settingsPage ? "{ui.prev}{ui.next} " + tr("tab") + "  " : std::string()) + "{ui.up}{ui.down} " + tr("choose") + "  {ui.left}{ui.right} " +
           tr("change") + "  {ui.accept} " + tr("select") + (canGoBack ? "  {ui.back} " + tr("back") : "");
}

std::string GameShellModule::prompts(const std::string& text) const {
    return m_input ? m_input->promptText(text) : escapeRmlText(text);
}

std::string GameShellModule::bindingText(const std::string& action) const { return bindingText(action, deviceClass()); }

std::string GameShellModule::bindingText(const std::string& action, DeviceClass cls) const {
    if (!m_input) return {};
    PromptStyle style = PromptStyle::Keyboard;
    if (cls == DeviceClass::Controller) {
        style = m_input->promptStyle(0);
        if (!isPadStyle(style)) style = PromptStyle::Xbox;
    }
    const ButtonPrompts& p = m_input->prompts();
    const std::vector<ButtonPrompts::Glyph> glyphs = p.actionGlyphs(style, m_input->map(0), action);
    return glyphs.empty() ? std::string("not set") : p.rml(glyphs);
}

void GameShellModule::refresh() {
    if (!m_doc) return;
    // The window changed shape or the player picked another layout: the page again, laid out anew.
    if (wantWide() != m_wide) m_dirty = true;
    // Rows that come and go.
    bool focusLost = false;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        Row& r = m_rows[i];
        if (!r.el) continue;
        const bool vis = rowVisible(r);
        if (r.el.hasClass("hidden") == vis) m_fitDirty = true; // a row came or went
        r.el.setClass("hidden", !vis);
        r.el.setClass("focused", i == m_focus && vis);
        if (!vis) {
            focusLost |= i == m_focus;
            continue;
        }
        if (!r.locked.empty()) continue; // its text is set once, in buildPage
        std::string shown;
        float fill = -1.0f;
        switch (r.kind) {
        case Row::Kind::Text:
        case Row::Kind::Note:
            shown = prompts(r.live ? r.live() : r.label); // a fixed note keeps its text in label
            break;
        case Row::Kind::Toggle:
            shown = (r.b && r.b() && *r.b()) ? "on" : "off";
            break;
        case Row::Kind::Choice: {
            const int v = r.i && r.i() ? *r.i() : -1;
            const int count = static_cast<int>(r.options.size());
            shown = v >= 0 && v < count ? escapeRmlText(r.options[static_cast<size_t>(v)]) : "-";
            std::string at = DemoPanelModule::positionText(v, count);
            if (r.countEl && at != r.shownCount) {
                r.countEl.setMarkup(escapeRmlText(at));
                r.shownCount = std::move(at);
                m_fitDirty = true;
            }
            break;
        }
        case Row::Kind::SliderF: {
            const float v = r.f && r.f() ? *r.f() : r.min;
            shown = escapeRmlText(DemoPanelModule::formatValue(r.format, v));
            fill = r.max > r.min ? (v - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::SliderI: {
            const int v = r.i && r.i() ? *r.i() : 0;
            shown = escapeRmlText(r.format.empty() ? std::to_string(v) : DemoPanelModule::formatValue(r.format, static_cast<float>(v)));
            fill = r.max > r.min ? (static_cast<float>(v) - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::Binding:
            shown = m_wide ? slotText(r.action, deviceClass(), 0) : bindingText(r.action);
            if (r.value2 && r.value3) {
                const std::string second = slotText(r.action, deviceClass(), 1);
                if (second != r.shown2) {
                    r.shown2 = second;
                    r.value2.setMarkup(second);
                }
                std::string type = "-";
                if (m_input) {
                    const std::vector<size_t> slots = slotsOf(m_input->map(0), r.action, deviceClass());
                    if (!slots.empty()) {
                        // The same back/forward buttons as a choice row (DemoPanelModule::stepperRml), with where it is in
                        // the list ("1/7", Kees 2026-12-21). The name sits in a box of one width (game_shell.rml .cell.trig
                        // .pick) so every row's arrows line up. A click reads data-dir (onClick).
                        const Trigger trig = m_input->map(0).bindings()[slots.front()].trigger;
                        const std::vector<Trigger>& types = pressTypes();
                        const int at = static_cast<int>(std::find(types.begin(), types.end(), trig) - types.begin());
                        type = "<div class=\"stepper\"><div class=\"step\" data-dir=\"-1\"><div class=\"tri prev\"></div></div><div class=\"pick\">" +
                               escapeRmlText(tr(pressTypeName(trig))) + "</div><div class=\"count\">" +
                               DemoPanelModule::positionText(at < static_cast<int>(types.size()) ? at : -1, static_cast<int>(types.size())) +
                               "</div><div class=\"step\" data-dir=\"1\"><div class=\"tri next\"></div></div></div>";
                    }
                }
                if (type != r.shown3) {
                    r.shown3 = type;
                    r.value3.setMarkup(type);
                }
                // The box Enter acts on: the focused row's, in the picked column.
                if (r.value) r.value.setClass("on", i == m_focus && m_bindCol == 0);
                r.value2.setClass("on", i == m_focus && m_bindCol == 1);
                r.value3.setClass("on", i == m_focus && m_bindCol == 2);
            }
            break;
        default:
            continue;
        }
        if (r.value && shown != r.shown) {
            r.shown = shown;
            if (r.kind == Row::Kind::Toggle) r.value.setClass("on", shown == "on");
            else {
                r.value.setMarkup(shown);
                m_fitDirty = true;
            }
        }
        if (r.fill && fill >= 0.0f && std::abs(fill - r.shownFill) > 1e-4f) {
            r.shownFill = fill;
            char pct[32];
            std::snprintf(pct, sizeof(pct), "%.2f%%", static_cast<double>(std::clamp(fill, 0.0f, 1.0f) * 100.0f));
            r.fill.setProperty("width", pct);
        }
    }
    if (focusLost) move(1);

    // Rows as wide as their text (a long monitor name), again when the window or the menu size changes.
    if (m_doc) {
        const int widthPx = static_cast<int>(m_doc.viewSize().x);
        const float dp = m_doc.dpRatio();
        if (widthPx != m_fitWidthPx || dp != m_fitDp) m_fitDirty = true;
        if (m_fitDirty) {
            m_fitWidthPx = widthPx;
            m_fitDp = dp;
            m_fitDirty = false;
            MenuWidth w = m_menuWidth;
            if (bindingsView()) { // the table: the whole width under the map
                w.width = std::max(w.width, static_cast<float>(widthPx) / std::max(dp, 0.01f) * 0.88f - 60.0f);
                w.grow = false;
                w.maxScreen = 0.9f;
            } else if (m_wide) { // half the screen for the rows, the rest for the pane
                w.width = std::max(w.width, 640.0f); // the tabs on one line
                w.maxScreen = std::min(w.maxScreen, 0.5f);
            }
            fitMenuWidth(m_doc, w);
        }
    }

    // The line at the bottom: how to use the menu with what the player holds,
    // or what the focused game mode is.
    std::string hint;
    if (m_focus < m_rows.size() && !m_rows[m_focus].format.empty() && m_page == Page::Modes) hint = escapeRmlText(m_rows[m_focus].format) + "<br/>";
    const PromptStyle style = m_input ? m_input->promptStyle() : PromptStyle::Keyboard;
    const HintDevice device = style == PromptStyle::Touch ? HintDevice::Touch : style == PromptStyle::Keyboard ? HintDevice::Keyboard : HintDevice::Controller;
    const std::string line = menuHintText(device, bindingsView(), m_page == Page::Settings, m_page != Page::Title);
    hint += device == HintDevice::Touch ? escapeRmlText(line) : prompts(line);
    if (hint != m_hintShown) {
        m_hintShown = hint;
        if (ui::Element e = m_doc.find("hint")) e.setMarkup(hint);
    }
    // What the focused row does (Kees: a tooltip on everything).
    {
        std::string about;
        if (m_focus < m_rows.size() && rowVisible(m_rows[m_focus])) {
            const Row& r = m_rows[m_focus];
            about = tr(r.hint); // a catalog row's is in the player's words already; a game row's gets them here
            if (bindingsView() && r.kind == Row::Kind::Binding && m_bindCol == 2)
                about = tr("Press: the moment it goes down. While held: as long as it is down. Release: when it comes up. Hold: after holding it a "
                           "moment. Tap: a short press. Double tap: two quick presses. Toggle: one press on, the next off.");
            if (!r.locked.empty()) about = r.locked + ". " + about;
        }
        std::string markup = escapeRmlText(about);
        bool warned = false;
        if (m_focus < m_rows.size() && rowVisible(m_rows[m_focus]) && m_rows[m_focus].warn)
            if (const std::string warn = m_rows[m_focus].warn(); !warn.empty()) {
                markup += "<br/><span style=\"color: #ff5a4a;\">" + escapeRmlText(warn) + "</span>";
                warned = true;
            }
        if (warned != m_warnedShown) { // the menu leaves room for the longer text (game_shell.rml), also where the wide layout hides it
            m_warnedShown = warned;
            m_doc.setClass("warned", warned);
            m_rescroll = 3; // the rows end higher or lower now: the focused one must stay in view
        }
        if (m_rescroll > 0 && !(m_fingerDown && m_fingerMode != 0) && --m_rescroll == 0 && m_focus < m_rows.size() && m_rows[m_focus].el) m_rows[m_focus].el.scrollIntoView();
        if (markup != m_aboutShown) {
            m_aboutShown = markup;
            if (ui::Element e = m_doc.find("about")) e.setMarkup(markup);
        }
        // Full screen: the pane on the right says it all again, bigger, with every choice.
        if (bindingsView()) {
            const std::string head = bindingsHeadRml();
            if (head != m_bheadShown) {
                m_bheadShown = head;
                if (ui::Element e = m_doc.find("bhead")) e.setMarkup(head);
            }
            const std::string action = m_focus < m_rows.size() ? m_rows[m_focus].action : std::string();
            const std::string map = m_controlsDevice == 0 ? keyboardMapRml(action, false) : controllerMapRml(action, false);
            if (map != m_mapShown) {
                m_mapShown = map;
                if (ui::Element e = m_doc.find("mapbar")) e.setMarkup(map);
            }
        }
        const std::string detail = m_wide && !bindingsView() ? detailRml() : std::string();
        if (detail != m_detailShown) {
            m_detailShown = detail;
            if (ui::Element e = m_doc.find("detail")) e.setMarkup(detail);
        }
    }
    if (ui::Element c = m_doc.find("confirm")) {
        const bool asking = m_confirmLeft >= 0.0f;
        if (asking != m_confirmShown) {
            m_confirmShown = asking;
            c.setProperty("display", asking ? "block" : "none");
        }
        if (asking)
            if (ui::Element t = m_doc.find("confirmtext")) {
                const bool keys = !m_input || m_input->promptStyle() == PromptStyle::Keyboard;
                const int left = static_cast<int>(std::ceil(m_confirmLeft));
                const std::string text = escapeRmlText(tr("Keep these display settings?")) + "<br/><span>" +
                                         escapeRmlText(tr("Going back in") + " " + std::to_string(left) + " s") + "</span><br/>" +
                                         "<span class=\"answer\" data-confirm=\"1\">" + prompts(keys ? "{key:Enter}" : "{ui.accept}") + " " +
                                         escapeRmlText(tr("Keep")) + "</span><span class=\"answer\" data-confirm=\"0\">" +
                                         prompts(keys ? "{key:Escape}" : "{ui.back}") + " " + escapeRmlText(tr("Go back")) + "</span>";
                if (text != m_confirmText) {
                    m_confirmText = text;
                    t.setMarkup(text);
                }
            }
    }
    if (ui::Element c = m_doc.find("capture")) {
        const bool capturing = !m_capture.empty();
        c.setProperty("display", capturing ? "block" : "none");
        if (capturing)
            if (ui::Element t = m_doc.find("capturetext")) {
                const ActionDef* a = m_input ? m_input->map(0).action(m_capture) : nullptr;
                const std::string what = a ? (a->label.empty() ? a->id : a->label) : m_capture;
                const std::string deviceHere = deviceClass() == DeviceClass::KeyboardMouse ? "a key or a mouse button" : "a button on the controller";
                const std::string cancel = deviceClass() == DeviceClass::KeyboardMouse ? "Esc" : "Start";
                t.setMarkup(escapeRmlText("Press " + deviceHere + " for " + what) + "<br/><span>" + escapeRmlText(cancel + " keeps it as it was") + "</span>");
            }
    }
}

void GameShellModule::move(int direction) {
    std::vector<size_t> focusable;
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].focusable() && rowVisible(m_rows[i])) focusable.push_back(i);
    if (focusable.empty()) return;
    auto it = std::find(focusable.begin(), focusable.end(), m_focus);
    int at = it == focusable.end() ? 0 : static_cast<int>(it - focusable.begin()) + direction;
    if (it == focusable.end() && direction < 0) at = static_cast<int>(focusable.size()) - 1;
    at = DemoPanelModule::cycle(at, static_cast<int>(focusable.size()), 0);
    m_focus = focusable[static_cast<size_t>(at)];
    if (m_focus < m_rows.size() && m_rows[m_focus].el) m_rows[m_focus].el.scrollIntoView();
}

void GameShellModule::change(int direction) {
    if (m_focus >= m_rows.size()) return;
    Row& r = m_rows[m_focus];
    switch (r.kind) {
    case Row::Kind::SliderF:
        if (float* v = r.f ? r.f() : nullptr) {
            const float nv = DemoPanelModule::stepValue(*v, r.min, r.max, r.step, direction);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::SliderI:
        if (int* v = r.i ? r.i() : nullptr) {
            const int step = std::max(1, static_cast<int>(r.step));
            const int nv = std::clamp(*v + direction * step, static_cast<int>(r.min), static_cast<int>(r.max));
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::Choice:
        if (int* v = r.i ? r.i() : nullptr) {
            // (Past the options this machine can't run, G149.)
            const int n = static_cast<int>(r.options.size());
            int next = *v;
            for (int tries = 0; tries < n; ++tries) {
                next = DemoPanelModule::cycle(next, n, direction);
                if (static_cast<size_t>(next) >= r.optionLocked.size() || r.optionLocked[static_cast<size_t>(next)].empty()) break;
            }
            if (next == *v) break;
            *v = next;
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Toggle:
        press();
        break;
    case Row::Kind::Binding:
        if (m_wide) m_bindCol = std::clamp(m_bindCol + direction, 0, 2); // the box Enter acts on
        break;
    default:
        break;
    }
}

void GameShellModule::press() {
    if (m_focus >= m_rows.size()) return;
    Row& r = m_rows[m_focus];
    switch (r.kind) {
    case Row::Kind::Toggle:
        if (bool* v = r.b ? r.b() : nullptr) {
            *v = !*v;
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Choice:
        change(1);
        break;
    case Row::Kind::Button: {
        // The callback may rebuild the rows (a new page): copy it first.
        const std::function<void()> fn = r.onChange;
        if (fn) fn();
        break;
    }
    case Row::Kind::Binding:
        if (m_wide && m_bindCol == 2) { // the press type: the next one
            if (!m_input) break;
            const std::vector<size_t> slots = slotsOf(m_input->map(0), r.action, deviceClass());
            if (slots.empty()) break;
            const std::vector<Trigger>& types = pressTypes();
            const auto at = std::find(types.begin(), types.end(), m_input->map(0).bindings()[slots.front()].trigger);
            const int k = at == types.end() ? 0 : static_cast<int>(at - types.begin());
            const Trigger next = types[static_cast<size_t>(DemoPanelModule::cycle(k, static_cast<int>(types.size()), m_pressDir))];
            for (int p = 0; p < m_input->players(); ++p) m_bindingsChanged |= setPressType(m_input->map(p), r.action, deviceClass(), next);
            m_pressDir = 1;
            break;
        }
        m_captureSlot = m_wide ? m_bindCol : -1;
        startCapture(r.action);
        break;
    default:
        break;
    }
}

void GameShellModule::back() {
    if (!m_capture.empty()) {
        finishCapture(nullptr);
        return;
    }
    if (m_page == Page::Settings && m_settingsChanged) {
        saveSettings();
        m_settingsChanged = false;
    }
    if ((m_page == Page::Controls || m_page == Page::Settings) && m_bindingsChanged && m_input) { // Settings: the touch rows
        m_input->save();
        m_bindingsChanged = false;
    }
    if (!m_stack.empty()) {
        const Page from = m_page;
        m_page = m_stack.back();
        m_stack.pop_back();
        m_dirty = true;
        m_focus = 0;
        buildPage();
        // Back on the row that led to the page we left.
        const char* label = from == Page::Settings ? "Settings" : from == Page::Controls ? "Controls" : from == Page::Modes ? "Play" : from == Page::Mods ? "Mods"
                          : from == Page::Online ? "Play online" : "";
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].label == label) m_focus = i;
        return;
    }
    if (m_page == Page::Pause) closeMenu();
}

void GameShellModule::startCapture(const std::string& action) {
    m_capture = action;
    m_captureCooldown = kCaptureCooldown;
}

void GameShellModule::finishCapture(const InputSource* source) {
    if (source && m_input) {
        bool any = false;
        for (int p = 0; p < m_input->players(); ++p)
            any |= m_captureSlot >= 0 ? rebindSlot(m_input->map(p), m_capture, deviceClass(), *source, m_captureSlot)
                                      : rebind(m_input->map(p), m_capture, deviceClass(), *source);
        m_bindingsChanged |= any;
    }
    m_capture.clear();
    m_captureCooldown = kCaptureCooldown;
    for (int p = 0; m_input && p < m_input->players(); ++p) m_input->map(p).resetStates();
}

void GameShellModule::captureEvent(const khy::InputEvent& e) {
    const bool keys = deviceClass() == DeviceClass::KeyboardMouse;
    if (e.type == khy::EventType::KeyDown && !e.repeat) {
        if (e.key == khy::Key::Escape) {
            finishCapture(nullptr);
        } else if (keys) {
            const InputSource s = InputModule::key(e.key);
            finishCapture(&s);
        }
    } else if (e.type == khy::EventType::MouseDown && keys) {
        const InputSource s = InputModule::mouse(e.button);
        finishCapture(&s);
    } else if (e.type == khy::EventType::PadButtonDown && !keys) {
        if (e.padButton == khy::PadButton::Start) {
            finishCapture(nullptr);
        } else {
            const InputSource s = InputModule::pad(static_cast<khy::PadButton>(e.padButton));
            finishCapture(&s);
        }
    } else if (e.type == khy::EventType::PadAxisMove && !keys &&
               (e.padAxis == khy::PadAxis::LeftTrigger || e.padAxis == khy::PadAxis::RightTrigger) && e.value > 0.61f) { // 20000 of SDL's 32767
        const InputSource s = InputModule::padAxis(static_cast<khy::PadAxis>(e.padAxis), 1);
        finishCapture(&s);
    }
}

bool GameShellModule::touchMenu() const {
    return m_input && m_input->promptStyle() == PromptStyle::Touch;
}

void GameShellModule::setSliderFromMouse(size_t index, float mouseX) {
    if (index >= m_rows.size() || !m_doc) return;
    Row& r = m_rows[index];
    ui::Element bar = m_doc.find("b" + std::to_string(index));
    if (!bar) return;
    const ui::Box inner = bar.box(ui::Area::Padding);
    const float left = inner.x;
    const float width = inner.width;
    if (width <= 0.0f) return;
    const float t = std::clamp((mouseX - left) / width, 0.0f, 1.0f);
    if (r.kind == Row::Kind::SliderF) {
        if (float* v = r.f ? r.f() : nullptr) {
            const float nv = DemoPanelModule::stepValue(r.min + t * (r.max - r.min), r.min, r.max, r.step, 0);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
    } else if (int* v = r.i ? r.i() : nullptr) {
        const int step = std::max(1, static_cast<int>(r.step));
        const int nv = static_cast<int>(std::lround((r.min + t * (r.max - r.min)) / static_cast<float>(step))) * step;
        if (nv != *v) {
            *v = std::clamp(nv, static_cast<int>(r.min), static_cast<int>(r.max));
            if (r.onChange) r.onChange();
        }
    }
}

void GameShellModule::onHover(ui::Element target) {
    // Only a mouse that moved: rows drawn again under a resting pointer (a new tab) must not take the
    // controller's or the keyboard's focus.
    if (!m_mouseMoved || m_page == Page::None || !m_capture.empty() || m_confirmLeft >= 0.0f || m_dragRow >= 0) return;
    if (m_fingerDown && m_fingerMode != 0) return; // a finger scrolling the list must not move the focus under it
    for (ui::Element el = target; el; el = el.parent())
        if (el.hasAttribute("data-row")) {
            const size_t index = static_cast<size_t>(el.attributeInt("data-row", -1));
            if (index < m_rows.size() && m_rows[index].focusable()) m_focus = index;
            return;
        }
}

void GameShellModule::pickKeyboardInput(int kind, int code) {
    m_pickKind = kind;
    m_pickCode = code;
    m_dirty = true;
    if (!m_input) return;
    // The first action on it (in the menu's order) gets the focus, so its row shows what it is and how to rebind it.
    const InputMap& map = m_input->map(0);
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        if (r.kind != Row::Kind::Binding || r.action.empty() || !rowVisible(r)) continue;
        for (const Binding& b : map.bindings()) {
            if (b.action != r.action) continue;
            for (const InputSource* src : { &b.source, &b.sourceY }) {
                const bool hit = kind == 1 ? src->kind == SourceKind::Key && src->code == code
                                           : (src->kind == SourceKind::MouseButton && src->code == code) || (src->kind == SourceKind::MouseWheel && code == 100) ||
                                                 (src->kind == SourceKind::MouseMotion && code == 101);
                if (hit) {
                    m_focus = i;
                    m_rescroll = 2;
                    return;
                }
            }
        }
    }
}

void GameShellModule::onClick(ui::Element target, float mouseX, bool down) {
    if (!down && target && InputModule::traceTouch())
        log::get(name())->info("touch trace: menu click on <{}>, page {}, capturing {}", target.id().empty() ? "?" : target.id(), static_cast<int>(m_page), m_capture.empty() ? "no" : "yes");
    if (!target || m_page == Page::None || !m_capture.empty()) return;
    if (!down && touchMenu() && m_fingerMode != 0) return; // the finger scrolled or slid: that is no tap
    for (ui::Element el = target; el && !down; el = el.parent()) {
        if (el.hasAttribute("data-confirm")) {
            confirmDisplay(el.attributeInt("data-confirm", 0) == 1);
            return;
        }
        if (el.hasAttribute("data-pick") && m_focus < m_rows.size() && m_confirmLeft < 0.0f) {
            // The pane's list of choices (full screen): that one, for the focused row.
            Row& r = m_rows[m_focus];
            const int k = el.attributeInt("data-pick", 0);
            const bool pickLocked = k >= 0 && static_cast<size_t>(k) < r.optionLocked.size() && !r.optionLocked[static_cast<size_t>(k)].empty();
            if (r.kind == Row::Kind::Choice && !pickLocked && r.i && r.i() && k >= 0 && k < static_cast<int>(r.options.size()) && *r.i() != k) {
                *r.i() = k;
                if (r.onChange) r.onChange();
            } else if (r.kind == Row::Kind::Toggle && r.b && r.b() && *r.b() != (k == 1)) {
                *r.b() = k == 1;
                if (r.onChange) r.onChange();
            }
            return;
        }
        if (el.hasAttribute("data-padspot")) {
            pickPadSpot(el.attributeInt("data-padspot", -1));
            return;
        }
        if (el.hasAttribute("data-kbkey") || el.hasAttribute("data-kbmouse")) {
            const bool key = el.hasAttribute("data-kbkey");
            pickKeyboardInput(key ? 1 : 2, el.attributeInt(key ? "data-kbkey" : "data-kbmouse", 0));
            return;
        }
        if (el.hasAttribute("data-devtab") && bindingsView()) {
            const int d = el.attributeInt("data-devtab", 0);
            if (d != m_controlsDevice) switchTab(1);
            return;
        }
        if (el.hasAttribute("data-tab") && m_page == Page::Settings) {
            const int k = el.attributeInt("data-tab", 0);
            if (k >= 0 && k < kSettingsTabCount && static_cast<SettingsTab>(k) != m_settingsTab) {
                m_settingsTab = static_cast<SettingsTab>(k);
                m_dirty = true;
                m_focus = 0;
            }
            return;
        }
    }
    if (m_confirmLeft >= 0.0f) return;
    int dir = 0;
    ui::Element rowEl = target;
    int dev = -1;
    for (; rowEl && !rowEl.hasAttribute("data-row"); rowEl = rowEl.parent()) {
        if (dir == 0 && rowEl.hasAttribute("data-dir")) dir = rowEl.attributeInt("data-dir", 1);
        if (dev < 0 && rowEl.hasAttribute("data-col")) dev = rowEl.attributeInt("data-col", 0);
    }
    if (!rowEl) return;
    const size_t index = static_cast<size_t>(rowEl.attributeInt("data-row", -1));
    if (index >= m_rows.size() || !m_rows[index].focusable()) return;
    if (!(down && touchMenu())) m_focus = index; // a finger's press only becomes the focus when it turns out to be a tap (a drag scrolls)
    const Row::Kind kind = m_rows[index].kind;
    if (!down && InputModule::traceTouch()) log::get(name())->info("touch trace: menu row '{}' chosen", m_rows[index].label);
    if (kind == Row::Kind::SliderF || kind == Row::Kind::SliderI) {
        if (touchMenu()) {
            // A finger moves a slider only from its knob (Kees): anywhere else on the row a press may start a scroll
            // (phone n109: a drag up the page set Render scale and Sharpening). Dragged from where the knob is: no jump.
            if (!down) return;
            m_fingerRow = -1;
            const ui::Element knob = m_doc.find("k" + std::to_string(index));
            if (!knob) return;
            const ui::Box kb = knob.box(ui::Area::Border);
            const UiModule* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
            const float reach = 12.0f * (ui ? ui->dpRatio() : 1.0f);
            if (mouseX < kb.x - reach || mouseX > kb.x + kb.width + reach) return;
            m_fingerRow = static_cast<long long>(index);
            m_fingerGrab = mouseX - (kb.x + kb.width * 0.5f);
            return;
        }
        if (down) {
            m_dragRow = static_cast<long long>(index);
            setSliderFromMouse(index, mouseX);
        }
        return;
    }
    if (down) return;
    if (kind == Row::Kind::Binding && dev >= 0) { // the box clicked, full screen; a press type's arrows step it either way
        m_bindCol = dev;
        if (dev == 2 && dir < 0) m_pressDir = -1;
    }
    if (kind == Row::Kind::Choice) change(dir == 0 ? 1 : dir);
    else press();
}

void GameShellModule::onInput(const khy::InputEvent& e) {
    if (!m_app || (hidden && hidden())) return; // the editor's keys and clicks are never the menu's
    if (blockKeys && blockKeys() && e.type != khy::EventType::MouseMove && e.type != khy::EventType::MouseUp) return;
    if (!m_capture.empty()) {
        captureEvent(e);
        return;
    }
    if (m_hudEditing) {
        // The HUD editor's own bar has the screen; Esc or B is Done.
        if ((e.type == khy::EventType::KeyDown && e.key == khy::Key::Escape) ||
            (e.type == khy::EventType::PadButtonDown && e.padButton == khy::PadButton::East))
            if (UiModule* ui = m_app->getModule<UiModule>()) ui->editHud(false);
        return;
    }
    if (m_touchEditing) {
        // The touch layout's own bar has the screen; Esc or B is Done.
        if ((e.type == khy::EventType::KeyDown && e.key == khy::Key::Escape) ||
            (e.type == khy::EventType::PadButtonDown && e.padButton == khy::PadButton::East))
            m_input->editTouch(false);
        return;
    }
    if (e.type == khy::EventType::MouseMove) m_mouseTravel = std::min(kHoverTravel * 4.0f, m_mouseTravel + std::abs(e.dx) + std::abs(e.dy));
    if (e.type == khy::EventType::MouseMove && (e.fromTouch || m_mouseTravel >= kHoverTravel)) {
        m_mouseMoved = true;
        // RmlUi may have moved its hover before this module heard the motion: the row under it now.
        if (const UiModule* ui = m_doc ? m_app->getModule<UiModule>() : nullptr) onHover(ui->hovered());
    }
    if (InputModule::traceTouch() && (e.type == khy::EventType::MouseDown || e.type == khy::EventType::MouseUp))
        log::get(name())->info("touch trace: menu mouse {} down {} finger {}", e.type == khy::EventType::MouseDown ? "down" : "up", m_fingerDown, e.fromTouch);
    if (e.type == khy::EventType::MouseMove && m_fingerDown && touchMenu()) {
        const UiModule* ui = m_app->getModule<UiModule>();
        if (ui) {
            const glm::vec2 p = ui->toContext(glm::vec2(e.x, e.y));
            const float dx = p.x - m_fingerX, dy = p.y - m_fingerY;
            // A finger on a knob slides it only when it moves clearly sideways: a thumb going up the page wobbles a little
            // sideways at first (phone n115: such a drag from the Render scale knob did not scroll).
            if (m_fingerMode == 0 && m_fingerRow < 0 && std::max(std::fabs(dx), std::fabs(dy)) > 14.0f) m_fingerMode = 1;
            else if (m_fingerMode == 0 && m_fingerRow >= 0) {
                if (std::fabs(dx) > 24.0f && std::fabs(dx) > std::fabs(dy) * 2.0f) m_fingerMode = 2;
                else if (std::fabs(dy) > 14.0f && std::fabs(dy) * 0.7f >= std::fabs(dx)) m_fingerMode = 1;
                else if (std::max(std::fabs(dx), std::fabs(dy)) > 40.0f) m_fingerMode = std::fabs(dx) > std::fabs(dy) ? 2 : 1;
            }
            if (InputModule::traceTouch()) log::get(name())->info("touch trace: menu finger d=({:.0f},{:.0f}) mode {} row {}", dx, dy, m_fingerMode, m_fingerRow);
            if (m_fingerMode == 1) {
                m_rescroll = 0; // a pending "keep the focused row in view" would pull the list back when the finger lifts
                if (ui::Element menu = m_doc.find("menu")) menu.setScrollTop(std::max(0.0f, m_fingerScroll - dy));
            } else if (m_fingerMode == 2) {
                setSliderFromMouse(static_cast<size_t>(m_fingerRow), p.x - m_fingerGrab);
            }
        }
    } else if (e.type == khy::EventType::MouseMove && m_dragRow >= 0) {
        const UiModule* ui = m_app->getModule<UiModule>();
        if (ui) setSliderFromMouse(static_cast<size_t>(m_dragRow), ui->toContext(glm::vec2(e.x, e.y)).x);
    } else if (e.type == khy::EventType::MouseUp) {
        m_dragRow = -1;
        m_fingerDown = false;
    }

    // Opening the pause menu: Start or Select on any controller, Esc on the
    // keyboard. In the lobby Start starts the game and Esc steps back, so
    // there only Select opens it (and the lobby's own Menu row).
    if (m_page == Page::None) {
        if (blockPause && blockPause()) return;
        const bool inLobby = m_lobby && m_lobby->isOpen();
        bool open = false;
        if (e.type == khy::EventType::PadButtonDown)
            open = (e.padButton == khy::PadButton::Back && !(selectIsTheGames && selectIsTheGames())) ||
                   (e.padButton == khy::PadButton::Start && !inLobby && !(startIsTheGames && startIsTheGames()));
        else if (e.type == khy::EventType::KeyDown && !e.repeat)
            open = (e.key == khy::Key::Escape || e.key == khy::Key::AcBack) && !inLobby && !m_app->toolsWantEscape(); // Esc closes the editor's popup or field first
        if (open) openPause();
        return;
    }

    // In a menu: Start / Select on the pause page go back to the game.
    if (e.type == khy::EventType::PadButtonDown && m_stack.empty() && m_page == Page::Pause &&
        (e.padButton == khy::PadButton::Start || e.padButton == khy::PadButton::Back)) {
        closeMenu();
        return;
    }
    if (e.type != khy::EventType::KeyDown) return;
    if (m_confirmLeft >= 0.0f) {
        if (e.repeat) return;
        if (e.key == khy::Key::Return || e.key == khy::Key::KeypadEnter || e.key == khy::Key::Space) confirmDisplay(true);
        else if (e.key == khy::Key::Escape || e.key == khy::Key::AcBack || e.key == khy::Key::Backspace) confirmDisplay(false);
        return;
    }
    // The bindings table: letters and digits search, Backspace takes one back, Esc clears the search
    // first, Delete empties the picked key box.
    if (bindingsView()) {
        const khy::Key k = e.key;
        const bool plain = (khy::heldMods(e.mods) & ~static_cast<uint16_t>(khy::Mod::Shift)) == 0; // no Ctrl, Alt or Super (locks are fine)
        const bool letter = k >= khy::Key::A && k <= khy::Key::Z, digit = k >= khy::Key::Num1 && k <= khy::Key::Num0;
        if (plain && (letter || digit)) {
            if (m_search.size() < 32) {
                if (letter) m_search += static_cast<char>('a' + (static_cast<int>(k) - static_cast<int>(khy::Key::A)));
                else m_search += k == khy::Key::Num0 ? '0' : static_cast<char>('1' + (static_cast<int>(k) - static_cast<int>(khy::Key::Num1)));
            }
            return;
        }
        if ((k == khy::Key::Backspace || k == khy::Key::Escape) && !m_search.empty()) {
            if (k == khy::Key::Backspace) m_search.pop_back();
            else m_search.clear();
            return;
        }
        if (k == khy::Key::Delete && !e.repeat && m_focus < m_rows.size() && m_rows[m_focus].kind == Row::Kind::Binding && m_bindCol < 2 && m_input) {
            for (int p = 0; p < m_input->players(); ++p) m_bindingsChanged |= clearSlot(m_input->map(p), m_rows[m_focus].action, deviceClass(), m_bindCol);
            return;
        }
    }
    // The keyboard reaches the menu directly (ui.* are pad-only by default).
    switch (e.key) {
    case khy::Key::Q:
    case khy::Key::PageUp:
        if (!e.repeat) switchTab(-1);
        break;
    case khy::Key::E:
    case khy::Key::PageDown:
        if (!e.repeat) switchTab(1);
        break;
    case khy::Key::Up: move(-1); break;
    case khy::Key::Down: move(1); break;
    case khy::Key::Left: change(-1); break;
    case khy::Key::Right: change(1); break;
    case khy::Key::Return:
    case khy::Key::KeypadEnter:
    case khy::Key::Space:
        if (!e.repeat) press();
        break;
    case khy::Key::Escape:
    case khy::Key::AcBack: // Android's Back
    case khy::Key::Backspace:
        if (!e.repeat) back();
        break;
    default: break;
    }
}

void GameShellModule::input(float dt) {
    m_mouseTravel = std::max(0.0f, m_mouseTravel - kHoverLeak * dt);
    if (!m_input || !m_capture.empty() || (hidden && hidden())) return;
    if (blockKeys && blockKeys()) return; // a tool over the game has the pad (the code editor)
    if (m_captureCooldown > 0.0f) {
        m_captureCooldown -= dt;
        return;
    }
    // Any local player's controller drives the menu.
    auto any = [this](const char* action, bool held) {
        for (int p = 0; p < m_input->players(); ++p)
            if (held ? m_input->map(p).held(action) : m_input->map(p).pressed(action)) return true;
        return false;
    };
    if (m_confirmLeft >= 0.0f) {
        if (any("ui.accept", false)) confirmDisplay(true);
        else if (any("ui.back", false)) confirmDisplay(false);
        return;
    }
    if (any("ui.back", false)) {
        back();
        return;
    }
    if (any("ui.accept", false)) {
        press();
        return;
    }
    if (any("ui.prev", false)) switchTab(-1);
    if (any("ui.next", false)) switchTab(1);
    auto repeat = [&](const char* action, float& held, float& at, float first, float every) {
        if (any(action, false)) {
            held = 0.0f;
            at = first;
            return true;
        }
        if (!any(action, true)) return false;
        held += dt;
        if (held < at) return false;
        at += every;
        return true;
    };
    if (repeat("ui.up", m_vHeld[0], m_vRepeatAt[0], 0.4f, 0.12f)) move(-1);
    if (repeat("ui.down", m_vHeld[1], m_vRepeatAt[1], 0.4f, 0.12f)) move(1);
    if (repeat("ui.left", m_held[0], m_repeatAt[0], 0.35f, 0.06f)) change(-1);
    if (repeat("ui.right", m_held[1], m_repeatAt[1], 0.35f, 0.06f)) change(1);
}

void GameShellModule::frameEnd() {
    // The menu covers the game: a click anywhere is the menu's, never the
    // game's (games grab the mouse on a click unless the UI has it). After
    // UiModule's renderUi, which sets the flag from what the mouse is over.
    if (m_page != Page::None && m_app) m_app->setUiCapturesMouse(true);
    m_mouseMoved = false; // RmlUi has sent this frame's hovers (onHover)
    // Scripts hear the menu open and close (hook "Menu"), also on the pause menu, where the
    // game is paused and their Think doesn't run: a script's cards can step aside. Not while the HUD layout
    // editor is up: it shows the game's HUD to move, so the cards come back (menuCoversGame).
    const bool covered = menuCoversGame(menuOpen(), m_hudEditing);
    if (covered != m_menuWasOpen && m_app) {
        m_menuWasOpen = covered;
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->menuChanged(m_menuWasOpen);
        if (!covered) stepGamePagesBack();
    }
    if (covered) stepGamePagesAside(); // every frame: a card a game shows while the menu is up steps aside too
}

void GameShellModule::stepGamePagesAside() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return;
    for (const ui::Document& d : ui->documents()) {
        if (!d || d == m_doc || d == m_ctlDoc || d.hasClass("over-menu") || !d.visible()) continue;
        if (std::find(m_steppedAside.begin(), m_steppedAside.end(), d) != m_steppedAside.end()) continue;
        if (d.setProperty("visibility", "hidden")) m_steppedAside.push_back(d);
    }
}

void GameShellModule::stepGamePagesBack() {
    // Only the pages still open: a script that reloaded behind the menu (a new level, leaving an online game) closed its
    // own, and what we kept of those points at nothing (it crashed on the first join after leaving, 22 Dec 2026).
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (ui && ui->running())
        for (const ui::Document& d : ui->documents())
            if (d && std::find(m_steppedAside.begin(), m_steppedAside.end(), d) != m_steppedAside.end()) d.root().removeProperty("visibility");
    m_steppedAside.clear();
}

// The title lists friends hosting this game (LAN or VPN, NetModule's
// search), so joining one is a single press from the main menu.
void GameShellModule::findFriends(float dt) {
    std::vector<HostedGame> found;
#if KHY_SHELL_HAS_NET
    NetModule* net = m_app ? m_app->getModule<NetModule>() : nullptr;
    if (net && (m_page == Page::Title || m_page == Page::Online) && net->role() == NetModule::Role::Offline) {
        if (tickDown(m_searchIn, dt)) {
            net->searchLan();
            m_searchIn = 3.0f;
        }
        for (const NetModule::LanGame& g : net->lanGames())
            if (g.ours) found.push_back({ "Join " + g.hostName + (g.players.empty() ? "" : " (" + g.players + ")"), g.address, g.port });
    } else {
        m_searchIn = 0.0f; // search at once when the title shows again
    }
#else
    (void)dt;
#endif
#if KHY_SHELL_HAS_NET
    // The Play online page is drawn again when what it lists changes (an answer came in, a player joined a listed server).
    if (net && m_page == Page::Online) {
        std::string shown = net->serverListStatus();
        for (const server::DirectoryEntry& e : net->directoryServers())
            shown += "|" + e.name + " " + std::to_string(e.players) + "/" + std::to_string(e.maxPlayers) + " " + e.address + ":" + std::to_string(e.port);
        if (shown != m_onlineShown) {
            m_onlineShown = std::move(shown);
            m_dirty = true;
        }
    }
#endif
    if (found == m_friends) return;
    m_friends = std::move(found);
    if (m_page == Page::Title || m_page == Page::Online) m_dirty = true;
}

void GameShellModule::refreshOnline() {
#if KHY_SHELL_HAS_NET
    NetModule* net = m_app ? m_app->getModule<NetModule>() : nullptr;
    if (!net) return;
    if (!net->directories.empty()) {
        std::string error;
        if (!net->browseDirectory(net->directories.front(), &error)) log::get(name())->warn("Server list: {}", error);
    }
    if (net->role() == NetModule::Role::Offline) net->searchLan();
    m_searchIn = 3.0f;
    m_dirty = true;
#endif
}

int GameShellModule::placeMenuBelow(ui::Document doc, int belowPx) {
    ui::Element menu = doc ? doc.find("menu") : nullptr;
    if (!menu || belowPx <= 0) return -1;
    if (menu.box(ui::Area::Border).y >= static_cast<float>(belowPx)) return -1; // already clear of it
    const float viewH = doc.viewSize().y;
    menu.setProperty("top", std::to_string(belowPx) + "px");
    menu.setProperty("max-height", std::to_string(static_cast<int>(std::max(viewH * 0.84f - static_cast<float>(belowPx), viewH * 0.25f))) + "px");
    return belowPx;
}

void GameShellModule::placeMenuAtRest(ui::Document doc) {
    ui::Element menu = doc ? doc.find("menu") : nullptr;
    if (!menu) return;
    menu.removeProperty("top");
    menu.removeProperty("max-height");
}

// G408: the frame-rate readout has the top left corner and, on a phone with its big UI scale and the screen's edge insets, reached down over
// the menu's title. The menu box starts under it instead (as the demo panel does), only when it would otherwise be covered, and goes back
// to its own place when the readout is off or the page changes.
void GameShellModule::keepMenuUnderFpsReadout() {
    static const bool off = [] { const char* e = std::getenv("KHY_MENU_UNDER_FPS"); return e && e[0] == '0'; }(); // A/B for the proof pictures
    if (off || !m_app || !m_doc || m_page == Page::None) return;
    const float bottom = m_app->debugUi().fpsBoxBottom();
    const float viewH = m_doc.viewSize().y;
    const int wanted = bottom > 0.0f && viewH > 0.0f ? static_cast<int>(std::ceil(bottom * viewH)) + 8 : 0;
    if (m_menuPushed >= 0 && (m_menuPushedPage != m_page || wanted == 0 || wanted != m_menuPushed)) {
        placeMenuAtRest(m_doc); // the stylesheet's place again, then see whether the readout covers it
        m_menuPushed = -1;
        m_doc.update();
    }
    if (wanted == 0 || m_menuPushed >= 0) return;
    m_menuPushed = placeMenuBelow(m_doc, wanted);
    m_menuPushedPage = m_page;
}

// The help text under the list (#about: a long one with the device warning is several lines) was drawn over the list's last rows on a
// phone (n115). The menu box ends above it: its max-height is cut to the room there is, and goes back to the stylesheet's when the
// text, the page or the menu's place changes.
namespace {
// What the border and padding add to an element's height: the border box less the content box.
float boxExtra(const ui::Element& e) { return std::max(e.box(ui::Area::Border).height - e.box(ui::Area::Content).height, 0.0f); }
} // namespace

void GameShellModule::keepMenuAboveHelp() {
    if (!m_doc || m_page == Page::None) return;
    const std::string key = m_aboutShown + "|" + std::to_string(m_menuPushed) + "|" + std::to_string(static_cast<int>(m_page));
    ui::Element menu = m_doc.find("menu"), about = m_doc.find("about");
    if (!menu || !about) return;
    if (key == m_helpKey) {
        // Same text and page: only tighten when the help text grew or moved since (its lines wrap after the text is set, so the
        // first measure can be of the old text). Uses the last layout, no extra update.
        const ui::Box a = about.box(ui::Area::Border), m = menu.box(ui::Area::Border);
        if (a.height <= 0.0f || a.width <= 0.0f) return;
        const float room = a.y - 8.0f - m.y;
        if (m.height > room + 1.0f && room > m_doc.viewSize().y * 0.2f) {
            menu.setProperty("max-height", std::to_string(static_cast<int>(std::max(room - boxExtra(menu), 1.0f))) + "px");
            m_helpClamped = true;
        }
        return;
    }
    m_helpKey = key;
    if (m_helpClamped) {
        if (m_menuPushed >= 0) placeMenuBelow(m_doc, m_menuPushed);
        else menu.removeProperty("max-height");
        m_helpClamped = false;
    }
    m_doc.update();
    const ui::Box a = about.box(ui::Area::Border), m = menu.box(ui::Area::Border);
    if (a.height <= 0.0f || a.width <= 0.0f) return;
    const float room = a.y - 8.0f - m.y;
    const bool clamp = m.height > room && room > m_doc.viewSize().y * 0.2f;
    // On a phone (n121) the help text still covered the last rows and nothing here could say why: one line a change of text.
    log::get("GameShell")->info("help text: view {:.0f}x{:.0f} dp {:.2f}; menu y {:.0f} h {:.0f}; help y {:.0f} h {:.0f}; room {:.0f}; {}", m_doc.viewSize().x,
                                m_doc.viewSize().y, m_doc.dpRatio(), m.y, m.height, a.y, a.height, room, clamp ? "clamped" : "left alone");
    if (clamp) {
        // max-height is the content box's: the padding and border come on top (n123 phone: the list ended 68 px into the help text).
        menu.setProperty("max-height", std::to_string(static_cast<int>(std::max(room - boxExtra(menu), 1.0f))) + "px");
        m_helpClamped = true;
    }
}

void GameShellModule::frameStart(const UpdateContext& ctx) {
    // frameStart runs while the game is paused too, so the menus work then.
    stepAside();
    // A script's cards are opened after the menu and so lie over it: on a phone one covered Play, which then
    // couldn't be tapped.
    if (m_raiseIn > 0 && --m_raiseIn == 0 && m_doc && m_page != Page::None) m_doc.toFront();
    stepControllerNotice();
    if (m_lobby && !m_lobbyRowsAdded) {
        // The lobby is a menu of its own: a row there reaches this one.
        m_lobbyRowsAdded = true;
        m_lobby->lobby().addOption({ "shell.menu", "Settings and quit", {}, 0, true, [this] { openPause(); }, {} });
    }
    if (m_openAt > 0.0f && tickDown(m_openAt, ctx.dt)) {
        openPause();
        if (m_openPage == Page::Settings || m_openPage == Page::Controls || m_openPage == Page::Mods) {
            m_stack.push_back(Page::Pause);
            m_page = m_openPage;
            m_dirty = true;
            if (m_openTouchEdit) {
                buildPage();
                startTouchEdit();
                m_openTouchEdit = false;
            }
            if (m_openHudEdit) {
                buildPage();
                startHudEdit();
                m_openHudEdit = false;
            }
            if (const char* k = dev::env("KHY_MENU_PICK_KEY"); k && *k && m_page == Page::Controls) {
                buildPage();
                pickKeyboardInput(1, static_cast<int>(khy::toDouble(k, 0.0)));
            }
            if (const char* k = dev::env("KHY_MENU_PICK_PAD"); k && *k && m_page == Page::Controls) {
                // KHY_MENU_PICK_PAD=<spot>: that spot on the controller picture clicked (the controller tab shown).
                m_controlsDevice = 1;
                buildPage();
                pickPadSpot(static_cast<int>(khy::toDouble(k, -1.0)));
            }
        }
    }
    if (m_openOnline && m_page == Page::Title) {
        // KHY_MAIN_MENU=online, on the first frame (every module's init is done: NetModule has its directories).
        m_openOnline = false;
        m_stack.push_back(Page::Title);
        m_page = Page::Online;
        refreshOnline();
    }
    if (m_titleAt > 0.0f && tickDown(m_titleAt, ctx.dt) && onTitle() && !netBusy()) setFrozen(true); // also while hidden: a project opens paused
    if (m_frozen && netBusy()) setFrozen(false); // joining or online (KHY_NET=join behind the title): the game runs, or it never connects
    if (m_hidden) return;
    keepMenuUnderFpsReadout();
    keepMenuAboveHelp();
    findFriends(ctx.dt);
    if (m_hudEditing) {
        if (const UiModule* ui = m_app->getModule<UiModule>(); ui && ui->editingHud()) return;
        m_hudEditing = false; // Done: back to the Settings page
        showDocument(m_doc, true);
        m_dirty = true;
    }
    if (m_touchEditing) {
        if (m_input && m_input->touch().editing()) return;
        m_touchEditing = false; // Done: back to the Controls page
        showDocument(m_doc, true);
        m_dirty = true;
    }
    // The touch controls' pause button opens the menu as Start does.
    if (m_input && m_page == Page::None && !(blockPause && blockPause()) && !(m_lobby && m_lobby->isOpen()) && m_input->touch().takePause())
        openPause();
    if (m_input && m_input->players() != m_players) {
        m_players = m_input->players(); // the lobby added players: their maps get the prompt action too
        definePauseAction();
    }
    // A game's own pause buttons, for controllers that aren't gamepads (a
    // flight stick, a wheel): bound to "shell.open" (the events above only
    // see gamepads and the keyboard).
    if (m_page == Page::None && m_input && m_capture.empty())
        for (int p = 0; p < m_input->players(); ++p)
            if (m_input->map(p).action("shell.open") && m_input->map(p).pressed("shell.open")) {
                openPause();
                break;
            }
    if (m_page == Page::None) return;
    if (m_panel) m_panel->setVisible(false); // a game may show it again meanwhile (online, the game runs)
    // A pause menu opened offline that went online meanwhile (a friend
    // joined): the game runs again.
    if ((m_stack.empty() ? m_page : m_stack.front()) == Page::Pause) setFrozen(!netBusy());
    if (m_confirmLeft >= 0.0f && (m_confirmLeft -= ctx.dt) < 0.0f) {
        m_confirmLeft = 0.0f;
        confirmDisplay(false); // nobody said keep: the screen may be black
    }
    if (m_dirty) buildPage();
    input(ctx.dt);
    if (m_dirty) buildPage();
    refresh();
}

void GameShellModule::setStyle(std::string rcss) {
    m_style = std::move(rcss);
    if (m_doc && !m_style.empty() && !m_doc.addStyle(m_style)) log::get(name())->warn("the game's menu style did not parse");
}

void GameShellModule::setTheme(std::string theme) {
    if (theme == m_theme) return;
    if (m_doc && !m_theme.empty()) m_doc.setClass(m_theme, false);
    m_theme = std::move(theme);
    if (m_doc && !m_theme.empty()) m_doc.setClass(m_theme, true);
}

} // namespace khy
