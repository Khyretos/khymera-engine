#include "khy/BuildCommit.h"
#include "khy/modules/VirtualInputModule.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/GameManifest.h"
#include "khy/ButtonPrompts.h"
#include "khy/Gui.h"
#include "khy/LuaAux.h"
#include "khy/InputDevices.h"
#include "khy/Log.h"
#include "khy/ScriptVM.h"
#include "khy/Window.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <typeindex>

#include <lua.h>

namespace khy {

namespace {
const char* kStyle = R"(
<style>
    body { font-family: Noto Sans; pointer-events: none; width: 100%; height: 100%; }
    div { display: block; }
    #vk { position: absolute; left: 0; right: 0; bottom: 0; background-color: #0b0f1ce8; border-top: 3dp #56a8ff; pointer-events: auto; }
    .vkk { position: absolute; text-align: center; color: #ffffff;
           background-color: #2a3a66; border-radius: 8dp; font-size: 20dp; font-weight: bold; pointer-events: auto; cursor: pointer; }
    .vkl { position: absolute; left: 0; width: 100%; top: 50%; margin-top: -13dp; line-height: 26dp; }
    .vkk.mod { background-color: #3a3f58; }
    .vkk.on { background-color: #ffcf5c; color: #0b0f1c; }
    .vkk.held { background-color: #ffffff; color: #0b0f1c; }
    .vkk.layer { background-color: #2f6fd6; }
    .vkk.focus { border-width: 4dp; border-color: #ffcf5c; }
</style>
)";
} // namespace

std::vector<ModuleDependency> VirtualInputModule::dependencies() const {
    return { { std::type_index(typeid(UiModule)), false, "draws the keyboard" },
             { std::type_index(typeid(InputModule)), false, "showPad forces the touch controls" },
             { std::type_index(typeid(ScriptModule)), false, "the vkeyboard.* and vpad.* Lua bindings" } };
}

std::string VirtualInputModule::markupFor(const VirtualKeyboard& kb, float heightShare) {
    // The keys are laid out in a 1000 x 300 box and written as shares of the page's box, so the page needs no window size.
    constexpr float W = 1000.0f, H = 300.0f;
    std::string out = "<rml><head><title>Virtual keyboard</title>";
    out += kStyle;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "</head><body><div id=\"vk\" style=\"height: %.1f%%\">", double(heightShare * 100.0f));
    out += buf;
    const std::vector<VirtualKeyboard::Box> boxes = kb.boxes(W, H, 6.0f);
    for (const VirtualKeyboard::Box& b : boxes) {
        const auto& k = kb.keys()[size_t(b.index)];
        std::string cls = "vkk";
        if (k.kind == VirtualKeyboard::Kind::Shift || k.kind == VirtualKeyboard::Kind::Ctrl || k.kind == VirtualKeyboard::Kind::Alt || k.kind == VirtualKeyboard::Kind::Caps) cls += " mod";
        if (k.kind == VirtualKeyboard::Kind::Layer) cls += " layer";
        std::snprintf(buf, sizeof(buf), "<div class=\"%s\" data-vk=\"%d\" id=\"vk%d\" style=\"left: %.2f%%; top: %.2f%%; width: %.2f%%; height: %.2f%%\">",
                      cls.c_str(), b.index, b.index, double(b.x / W * 100.0f), double(b.y / H * 100.0f), double(b.w / W * 100.0f), double(b.h / H * 100.0f));
        out += buf;
        // The label is in the page from the start (redraw() keeps it right when the layer or a modifier changes).
        // Its own box, centred by hand: RmlUi draws no text that sits straight in a display:flex box.
        std::snprintf(buf, sizeof(buf), "<div class=\"vkl\" id=\"vkt%d\">", b.index);
        out += buf;
        for (const char c : kb.labelOf(b.index)) out += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : std::string(1, c);
        out += "</div></div>";
    }
    out += "</div></body></rml>";
    return out;
}

void VirtualInputModule::init(Application& app) {
    m_app = &app;
    Window* window = &app.window();
    VirtualKeyboard::Sink sink;
    sink.key = [window](Key key, bool down) { window->injectKey(key, down); };
    sink.text = [window](const std::string& text) {
        // G872 round 2: what a tap typed, for the touch trace (only with KHY_TOUCH_TRACE=1: it may be a password).
        if (InputModule::traceTouch()) log::get("VirtualInput")->info("touch trace: keyboard typed {}", traceText(text));
        window->injectText(text);
    };
    m_kb.setSink(sink);
}

void VirtualInputModule::build() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return;
    if (m_doc) m_doc.close();
    m_doc = ui->loadText(markupFor(m_kb, m_height), "virtual_keyboard");
    if (!m_doc) {
        shareScreen(); // no page: nothing covers the bottom (G683)
        return;
    }
    // Keys are pressed from onInput (a mouse or each finger on its own, by position), not from this page's mouse events: a finger
    // also makes a mouse press, which would press a second time, and the mouse is one pointer, so a second finger would be lost.
    m_drawnSerial = 0;
    m_drawnKeys = m_kb.keys().size();
    m_shown ? m_doc.show() : m_doc.hide();
    if (m_shown) m_doc.toFront();
    shareScreen(); // drawn now: the build line goes over it (G683)
    redraw();
}

void VirtualInputModule::raise() {
    if (m_doc && m_shown) m_doc.toFront();
}

void VirtualInputModule::redraw() {
    if (!m_doc) return;
    for (size_t i = 0; i < m_kb.keys().size(); ++i) {
        ui::Element e = m_doc.find("vk" + std::to_string(i));
        if (!e) continue;
        const auto& k = m_kb.keys()[i];
        if (ui::Element t = m_doc.find("vkt" + std::to_string(i))) t.setText(m_kb.labelOf(int(i)));
        bool on = false;
        switch (k.kind) {
        case VirtualKeyboard::Kind::Shift: on = m_kb.shift() != VirtualKeyboard::Mod::Off; break;
        case VirtualKeyboard::Kind::Ctrl: on = m_kb.ctrl() != VirtualKeyboard::Mod::Off; break;
        case VirtualKeyboard::Kind::Alt: on = m_kb.alt() != VirtualKeyboard::Mod::Off; break;
        case VirtualKeyboard::Kind::Caps: on = m_kb.caps(); break;
        default: break;
        }
        e.setClass("on", on);
    }
    m_drawnSerial = m_kb.serial();
}

void VirtualInputModule::shareScreen() {
    // The touch controls (stick, buttons) sit under the keyboard's keys: they take no finger there while it is open.
    // Only while the keys are drawn (G872: on the GL tier there is no page, and the stick and buttons keep the whole screen).
    const bool drawn = static_cast<bool>(m_doc);
    if (auto* input = m_app ? m_app->getModule<InputModule>() : nullptr) input->setTouchControlsAbove(touchControlsAboveFor(m_shown, drawn, m_height));
    // G683: the build line goes over the keys, not on Esc; only while they are drawn (GL tier: no page, the line stays down)
    setBuildStampBottomCovered(bottomCoveredShare(m_shown, drawn, m_height));
}

void VirtualInputModule::showKeyboard(bool on) {
    if (on == m_shown) return;
    m_shown = on;
    shareScreen();
    if (!on) m_kb.releaseAll();
    if (on && !m_doc) build();
    if (m_doc) on ? m_doc.show() : m_doc.hide();
    if (m_doc && on) m_doc.toFront();
}

void VirtualInputModule::setKeyboardHeight(float share) {
    m_height = std::clamp(share, 0.2f, 0.7f);
    shareScreen();
    if (m_doc) build();
}

void VirtualInputModule::showPad(bool on) {
    m_pad = on;
    m_padSent = false;
    if (auto* input = m_app ? m_app->getModule<InputModule>() : nullptr) {
        input->forcePromptStyle(on ? std::optional<PromptStyle>(PromptStyle::Touch) : std::nullopt);
        m_padSent = true;
    }
}

bool VirtualInputModule::applySettings(const std::string& json, std::string* why) {
    if (json.empty()) return true;
    nlohmann::json j;
    if (!datafile::parse(json, datafile::Format::Json, j, why) || !j.is_object()) {
        if (why && why->empty()) *why = "virtualInput is not an object";
        return false;
    }
    if (j.contains("height") && j["height"].is_number()) setKeyboardHeight(j["height"].get<float>());
    if (j.contains("autoShow") && j["autoShow"].is_boolean()) setAutoShow(j["autoShow"].get<bool>());
    if (j.contains("pad") && j["pad"].is_boolean()) showPad(j["pad"].get<bool>());
    if (j.contains("keyboard") && j["keyboard"].is_boolean()) showKeyboard(j["keyboard"].get<bool>());
    if (j.contains("padTyping") && j["padTyping"].is_boolean()) setPadTyping(j["padTyping"].get<bool>());
    return true;
}

void VirtualInputModule::useGameSettings(const std::string& gameFolder) {
    const GameManifest manifest = currentProjectManifest(gameFolder);
    std::string why;
    if (!applySettings(manifest.virtualInputJson, &why)) log::get(name())->warn("game.json virtualInput not used: {}", why);
}

void VirtualInputModule::frameStart(const UpdateContext& ctx) {
    bindLua();
    if (m_pad && !m_padSent) showPad(true); // asked for before the app started: the input module is there now
    shareScreen(); // a keyboard asked for before the app started (main() calls showKeyboard) had no input module to tell
    m_kb.tick(double(ctx.dt));
    updatePadTyping(double(ctx.dt));
    if (m_auto && gui::hasContext()) {
        const bool typing = gui::wantTextInput();
        if (typing != m_wasTextInput) showKeyboard(typing);
        m_wasTextInput = typing;
    }
    if (m_shown && !m_doc) build(); // shown before the page system ran (main() asked for it): build it now
    if (m_doc && m_shown) {
        if (m_kb.keys().size() != m_drawnKeys) build(); // the layer changed: other keys
        else if (m_kb.serial() != m_drawnSerial) redraw();
        // The keys held now show it, and the pad's cursor.
        const bool cursor = padHasKeyboard();
        for (size_t i = 0; i < m_kb.keys().size(); ++i)
            if (ui::Element e = m_doc.find("vk" + std::to_string(i))) {
                e.setClass("held", m_kb.held(int(i)));
                e.setClass("focus", cursor && int(i) == m_kb.focus());
            }
    }
}

void VirtualInputModule::updatePadTyping(double dt) {
    const bool typing = m_app && m_app->window().textInputActive();
    if (!typing) m_padDismissed = false; // the next field opens it again
    if (m_padTyping && typing && m_lastWasPad && !m_padOpen && !m_padDismissed) {
        // A text field took the keyboard and the player is on a pad: the keyboard opens for the pad.
        m_padOpen = true;
        showKeyboard(true);
    } else if (m_padOpen && (!typing || !m_padTyping || !m_shown)) {
        // The field let go (or Back closed the keyboard): the pads go back to the game.
        if (m_shown && !(m_auto && typing)) showKeyboard(false);
        m_kb.pressFocus(false);
        m_padOpen = false;
    }
    if (auto* input = m_app ? m_app->getModule<InputModule>() : nullptr) input->setPadsTyping(padHasKeyboard());
    if (padHasKeyboard()) padStick(m_stickX, m_stickY, dt);
}

bool VirtualInputModule::padButton(PadButton button, bool down) {
    if (!padHasKeyboard()) return false;
    switch (button) {
    case PadButton::DpadUp: if (down) m_kb.moveFocus(0, -1); return true;
    case PadButton::DpadDown: if (down) m_kb.moveFocus(0, 1); return true;
    case PadButton::DpadLeft: if (down) m_kb.moveFocus(-1, 0); return true;
    case PadButton::DpadRight: if (down) m_kb.moveFocus(1, 0); return true;
    case PadButton::South: m_kb.pressFocus(down); return true;
    case PadButton::East: if (down) m_kb.tap(Key::Backspace); return true;
    case PadButton::West: if (down) m_kb.tap(Key::Space, " "); return true;
    case PadButton::Start: if (down) m_kb.tap(Key::Return); return true;
    case PadButton::North:
        // Shift, as the Shift key itself: once for the next letter, twice quickly for caps.
        if (down)
            for (size_t i = 0; i < m_kb.keys().size(); ++i)
                if (m_kb.keys()[i].kind == VirtualKeyboard::Kind::Shift) {
                    m_kb.press(VirtualKeyboard::kPadPointer - 1, int(i));
                    m_kb.release(VirtualKeyboard::kPadPointer - 1);
                    break;
                }
        return true;
    case PadButton::Back:
        if (down) {
            m_padDismissed = true; // stays shut for this field
            showKeyboard(false);
        }
        return true;
    default: return true; // every other button is the keyboard's too while it has the pad
    }
}

void VirtualInputModule::padStick(float x, float y, double dt) {
    constexpr float kOn = 0.6f, kOff = 0.4f;
    const auto way = [&](float v, int was) { return std::abs(v) > (was ? kOff : kOn) ? (v > 0 ? 1 : -1) : 0; };
    // The bigger of the two axes wins, so a stick held a little off straight moves one way only.
    int dx = way(x, m_stickDx), dy = way(y, m_stickDy);
    if (dx && dy) (std::abs(x) >= std::abs(y) ? dy : dx) = 0;
    if (dx != m_stickDx || dy != m_stickDy) {
        m_stickDx = dx;
        m_stickDy = dy;
        m_stickWait = 0.35;
        if (dx || dy) m_kb.moveFocus(dx, dy);
        return;
    }
    if (!dx && !dy) return;
    m_stickWait -= dt;
    if (m_stickWait <= 0.0) {
        m_stickWait += 0.1;
        m_kb.moveFocus(dx, dy);
    }
}

std::string VirtualInputModule::traceText(const std::string& utf8) {
    std::string out = "\"";
    for (const char ch : utf8) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else if (c == '\b') out += "\\b";
        else if (c == '"' || c == '\\') (out += '\\') += ch;
        else if (c < 0x20 || c == 0x7f) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\x%02x", c);
            out += buf;
        } else out += ch; // UTF-8 past ASCII as it is
    }
    return out + "\"";
}

int VirtualInputModule::keyAtWindowPoint(float nx, float ny) const {
    if (!m_shown || !m_doc) return -1; // keys nobody can see take no taps (G872, GL tier)
    const float top = 1.0f - m_height;
    if (nx < 0.0f || nx > 1.0f || ny < top || ny > 1.0f) return -1;
    constexpr float W = 1000.0f, H = 300.0f; // the same box and gap markupFor lays the keys out in
    return m_kb.keyAt(nx * W, (ny - top) / m_height * H, W, H, 6.0f);
}

void VirtualInputModule::onInput(const InputEvent& event) {
    // Pointer 0 is the mouse, a finger is its id + 1. A finger's mouse copy (fromTouch) is ignored: the finger itself presses.
    auto windowPoint = [this](float x, float y, bool normalized, float& nx, float& ny) {
        if (normalized) {
            nx = x;
            ny = y;
            return true;
        }
        int w = 0, h = 0;
        if (m_app) m_app->window().size(w, h);
        if (w <= 0 || h <= 0) return false;
        nx = x / float(w);
        ny = y / float(h);
        return true;
    };
    // Which device the player last pressed: a text field taken after a pad press opens the keyboard for the pad.
    switch (event.type) {
    case EventType::PadButtonDown: m_lastWasPad = true; break;
    case EventType::PadAxisMove: if (std::abs(event.value) > 0.5f) m_lastWasPad = true; break;
    case EventType::KeyDown:
    case EventType::MouseDown:
    case EventType::TouchDown: m_lastWasPad = false; break;
    default: break;
    }
    if (padHasKeyboard()) {
        if (event.type == EventType::PadButtonDown || event.type == EventType::PadButtonUp) padButton(event.padButton, event.type == EventType::PadButtonDown);
        if (event.type == EventType::PadAxisMove && event.padAxis == PadAxis::LeftX) m_stickX = event.value;
        if (event.type == EventType::PadAxisMove && event.padAxis == PadAxis::LeftY) m_stickY = event.value;
    }
    float nx = 0.0f, ny = 0.0f;
    // G872 round 2: the touch trace's "not taken by the touch controls" line says nothing of the keyboard, which reads every
    // finger itself: say here which key a press landed on.
    auto traceKey = [this](const char* who, uint64_t id, int key) {
        if (key >= 0 && InputModule::traceTouch())
            log::get(name())->info("touch trace: {} {} on keyboard key '{}'", who, id, m_kb.labelOf(key));
    };
    switch (event.type) {
    case EventType::MouseDown:
        if (event.button == MouseButton::Left && !event.fromTouch && windowPoint(event.x, event.y, false, nx, ny)) {
            const int key = keyAtWindowPoint(nx, ny);
            traceKey("mouse", 0, key);
            m_kb.press(0, key);
        }
        break;
    case EventType::MouseUp:
        // The button let go anywhere (a slide off a key) must not leave the key held.
        if (event.button == MouseButton::Left && !event.fromTouch) m_kb.release(0);
        break;
    case EventType::TouchDown:
        if (windowPoint(event.x, event.y, true, nx, ny)) {
            const int key = keyAtWindowPoint(nx, ny);
            traceKey("finger", event.finger, key);
            m_kb.press(event.finger + 1, key);
        }
        break;
    case EventType::TouchMove:
        // A finger that slides from one key to another moves on (a modifier under a finger stays where it is).
        if (const uint64_t pointer = event.finger + 1; m_kb.keyHeldBy(pointer) >= 0 && windowPoint(event.x, event.y, true, nx, ny)) {
            const int now = keyAtWindowPoint(nx, ny);
            if (now != m_kb.keyHeldBy(pointer)) m_kb.press(pointer, now);
        }
        break;
    case EventType::TouchUp: m_kb.release(event.finger + 1); break;
    default: break;
    }
}

void VirtualInputModule::shutdown() {
    m_kb.releaseAll();
    m_shown = false;
    if (m_doc) m_doc.close(); // empties the handle
    shareScreen();
}

void VirtualInputModule::bindLua() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (m_luaBound || !scripts || !scripts->hasVm()) return;
    m_luaBound = true;
    ScriptVM& vm = scripts->vm();
    vm.registerFunction("vkeyboard", "show", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) showKeyboard(lua_toboolean(L, 1));
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("vkeyboard", "toggle", [this](lua_State* L) {
        showKeyboard(!m_shown);
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("vkeyboard", "shown", [this](lua_State* L) {
        lua_pushboolean(L, m_shown);
        return 1;
    });
    vm.registerFunction("vkeyboard", "layer", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) {
            VirtualKeyboard::Layer l;
            if (!VirtualKeyboard::layerFromName(luaL_checkstring(L, 1), &l)) return luaL_error(L, "vkeyboard.layer: letters, symbols or game");
            m_kb.setLayer(l);
        }
        lua_pushstring(L, VirtualKeyboard::layerName(m_kb.layer()));
        return 1;
    });
    // vkeyboard.tap("A"[, "a"]): the key for one frame, with the text a typed key would add (none by default)
    vm.registerFunction("vkeyboard", "tap", [this](lua_State* L) {
        const Key key = keyFromName(luaL_checkstring(L, 1));
        const std::string text = lua_isnoneornil(L, 2) ? std::string() : luaL_checkstring(L, 2);
        if (!m_kb.tap(key, text)) return luaL_error(L, "vkeyboard.tap: no key named '%s'", lua_tostring(L, 1));
        return 0;
    });
    vm.registerFunction("vkeyboard", "type", [this](lua_State* L) {
        m_kb.type(luaL_checkstring(L, 1));
        return 0;
    });
    vm.registerFunction("vpad", "show", [this](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) showPad(lua_toboolean(L, 1));
        lua_pushboolean(L, m_pad);
        return 1;
    });
    vm.registerFunction("vpad", "shown", [this](lua_State* L) {
        lua_pushboolean(L, m_pad);
        return 1;
    });
}

} // namespace khy
