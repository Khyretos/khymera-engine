#include "kke/modules/VirtualInputModule.h"

#include "kke/Application.h"
#include "kke/ButtonPrompts.h"
#include "kke/Gui.h"
#include "kke/InputDevices.h"
#include "kke/Log.h"
#include "kke/ScriptVM.h"
#include "kke/Window.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/UiModule.h"

#include <algorithm>
#include <cstdio>
#include <typeindex>

#include <lauxlib.h> // Lua is built as C++ (CMakeLists.txt): no extern "C"
#include <lua.h>

namespace kke {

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
    sink.text = [window](const std::string& text) { window->injectText(text); };
    m_kb.setSink(sink);
}

void VirtualInputModule::build() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return;
    if (m_doc) m_doc.close();
    m_doc = ui->loadText(markupFor(m_kb, m_height), "virtual_keyboard");
    if (!m_doc) return;
    // Pressing a key and letting go anywhere ends it (a finger that slides off still lets go).
    m_doc.root().listen("mousedown", [this](const ui::ElementEvent& e) {
        if (e.button != 0 || !e.target) return;
        for (ui::Element t = e.target(); t; t = t.parent()) // the key under the pointer (its label is a child)
            if (t.hasAttribute("data-vk")) {
                m_kb.press(0, t.attributeInt("data-vk", -1));
                return;
            }
    });
    m_doc.root().listen("mouseup", [this](const ui::ElementEvent&) { m_kb.release(0); });
    m_drawnSerial = 0;
    m_drawnKeys = m_kb.keys().size();
    m_shown ? m_doc.show() : m_doc.hide();
    if (m_shown) m_doc.toFront();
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

void VirtualInputModule::showKeyboard(bool on) {
    if (on == m_shown) return;
    m_shown = on;
    if (!on) m_kb.releaseAll();
    if (on && !m_doc) build();
    if (m_doc) on ? m_doc.show() : m_doc.hide();
    if (m_doc && on) m_doc.toFront();
}

void VirtualInputModule::setKeyboardHeight(float share) {
    m_height = std::clamp(share, 0.2f, 0.7f);
    if (m_doc) build();
}

void VirtualInputModule::showPad(bool on) {
    m_pad = on;
    if (auto* input = m_app ? m_app->getModule<InputModule>() : nullptr)
        input->forcePromptStyle(on ? std::optional<PromptStyle>(PromptStyle::Touch) : std::nullopt);
}

void VirtualInputModule::frameStart(const UpdateContext& ctx) {
    bindLua();
    m_kb.tick(double(ctx.dt));
    if (m_auto && gui::hasContext()) {
        const bool typing = gui::wantTextInput();
        if (typing != m_wasTextInput) showKeyboard(typing);
        m_wasTextInput = typing;
    }
    if (m_shown && !m_doc) build(); // shown before the page system ran (main() asked for it): build it now
    if (m_doc && m_shown) {
        if (m_kb.keys().size() != m_drawnKeys) build(); // the layer changed: other keys
        else if (m_kb.serial() != m_drawnSerial) redraw();
        // The keys held now show it.
        for (size_t i = 0; i < m_kb.keys().size(); ++i)
            if (ui::Element e = m_doc.find("vk" + std::to_string(i))) e.setClass("held", m_kb.held(int(i)));
    }
}

void VirtualInputModule::onInput(const InputEvent& event) {
    // The button let go off the keyboard's page (a slide off a key) must not leave the key held.
    if (event.type == EventType::MouseUp && event.button == MouseButton::Left) m_kb.release(0);
}

void VirtualInputModule::shutdown() {
    m_kb.releaseAll();
    if (m_doc) m_doc.close();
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

} // namespace kke
