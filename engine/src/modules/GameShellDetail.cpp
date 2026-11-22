// The full-screen layout of the shared Settings and Controls pages (GameShellModule::wideMenu):
// the pane on the right that explains the focused row, lists every choice, maps the
// controller's buttons and shows the on-screen touch controls. docs/GAME_SHELL.md.
#include "kke/modules/GameShellModule.h"
#include "kke/InputKeys.h"

#include "kke/Application.h"
#include "kke/ButtonPrompts.h"
#include "kke/Localization.h"
#include "kke/RmlTextSafety.h"
#include "kke/TouchControls.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>

#include <algorithm>
#include <map>
#include <set>
#include <cstdio>
#include <string>
#include <vector>

namespace kke {

namespace {

std::string esc(const std::string& s) { return escapeRmlText(s); }

std::string pct(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f%%", static_cast<double>(v));
    return buf;
}

std::string dpText(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0fdp", static_cast<double>(v));
    return buf;
}

// One place on the drawn controller: a button, a trigger or a stick.
struct PadSpot {
    SourceKind kind;
    int code;
    float x, y; // centre on the drawing, % of its width and height
    bool left;  // listed under the left or the right half
};

// Where each input sits on a pad drawn 360 x 200dp (an Xbox-like shape; every pad style draws its
// own glyphs on it).
const std::vector<PadSpot>& padSpots() {
    static const std::vector<PadSpot> spots = {
        { SourceKind::GamepadAxis, kke::asInt(kke::PadAxis::LeftTrigger), 20.0f, 4.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::LeftShoulder), 24.0f, 17.0f, true },
        { SourceKind::GamepadAxis, kke::asInt(kke::PadAxis::LeftX), 25.0f, 40.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::LeftStick), 25.0f, 40.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::DpadUp), 38.0f, 56.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::DpadLeft), 31.0f, 66.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::DpadRight), 45.0f, 66.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::DpadDown), 38.0f, 76.0f, true },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::Back), 42.0f, 36.0f, true },
        { SourceKind::GamepadAxis, kke::asInt(kke::PadAxis::RightTrigger), 80.0f, 4.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::RightShoulder), 76.0f, 17.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::Start), 58.0f, 36.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::North), 76.0f, 28.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::West), 69.0f, 40.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::East), 83.0f, 40.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::South), 76.0f, 52.0f, false },
        { SourceKind::GamepadAxis, kke::asInt(kke::PadAxis::RightX), 62.0f, 68.0f, false },
        { SourceKind::GamepadButton, kke::asInt(kke::PadButton::RightStick), 62.0f, 68.0f, false },
    };
    return spots;
}

// The spot a binding's source lands on: sticks by either of their axes, triggers by their axis.
bool onSpot(const PadSpot& spot, const InputSource& src) {
    if (src.kind != spot.kind) return false;
    if (spot.kind == SourceKind::GamepadButton) return src.code == spot.code;
    if (spot.code == kke::asInt(kke::PadAxis::LeftX)) return src.code == kke::asInt(kke::PadAxis::LeftX) || src.code == kke::asInt(kke::PadAxis::LeftY);
    if (spot.code == kke::asInt(kke::PadAxis::RightX)) return src.code == kke::asInt(kke::PadAxis::RightX) || src.code == kke::asInt(kke::PadAxis::RightY);
    return src.code == spot.code;
}

// Menu-only actions crowd the map without telling the player anything about the game.
bool menuAction(const std::string& id) { return id.rfind("ui.", 0) == 0 || id.rfind("panel.", 0) == 0 || id.rfind("dev.", 0) == 0; }

} // namespace

bool GameShellModule::wideMenu(const std::string& layout, UiProfile profile, float widthDp, float heightDp) {
    if (layout == "full") return true;
    if (layout == "side") return false;
    return profile != UiProfile::Phone && widthDp >= heightDp && widthDp >= 1100.0f;
}

bool GameShellModule::wantWide() {
    if (!m_app || !m_doc || (m_page != Page::Settings && m_page != Page::Controls)) return false;
    Rml::Context* ctx = m_doc->GetContext();
    if (!ctx) return false;
    const float dp = std::max(ctx->GetDensityIndependentPixelRatio(), 0.01f);
    return wideMenu(engineSettings().graphics.menuLayout, m_app->uiProfile(), static_cast<float>(ctx->GetDimensions().x) / dp,
                    static_cast<float>(ctx->GetDimensions().y) / dp);
}

std::string GameShellModule::detailRml() const {
    if (m_focus >= m_rows.size() || !rowVisible(m_rows[m_focus])) return {};
    const Row& r = m_rows[m_focus];
    // Each word in an element of its own: RmlUi puts it in the player's language (whole text nodes).
    std::string out = "<div class=\"dtitle\">" + esc(r.label) + "</div>";
    if (!r.locked.empty()) out += "<div class=\"dvalue\">" + esc(Localization::get().tr("Not on this renderer.")) + "</div>";
    if (!r.hint.empty()) out += "<div class=\"dhint\">" + esc(Localization::get().tr(r.hint)) + "</div>";
    if (r.locked.empty()) switch (r.kind) {
        case Row::Kind::Choice: {
            const int at = r.i && r.i() ? *r.i() : -1;
            out += "<div class=\"opts\">";
            for (size_t k = 0; k < r.options.size(); ++k)
                out += std::string("<div class=\"opt") + (static_cast<int>(k) == at ? " on" : "") + "\" data-pick=\"" + std::to_string(k) + "\">" +
                       esc(r.options[k]) + "</div>";
            out += "</div>";
            break;
        }
        case Row::Kind::Toggle: {
            const bool on = r.b && r.b() && *r.b();
            out += std::string("<div class=\"opts\"><div class=\"opt") + (on ? "" : " on") + "\" data-pick=\"0\">Off</div><div class=\"opt" +
                   (on ? " on" : "") + "\" data-pick=\"1\">On</div></div>";
            break;
        }
        case Row::Kind::SliderF:
        case Row::Kind::SliderI: {
            const float v = r.kind == Row::Kind::SliderF ? (r.f && r.f() ? *r.f() : r.min) : static_cast<float>(r.i && r.i() ? *r.i() : 0);
            const std::string fmt = r.format.empty() ? std::string("%.0f") : r.format;
            out += "<div class=\"dbig\">" + esc(DemoPanelModule::formatValue(fmt, v)) + "</div><div class=\"dvalue\">" +
                   esc(DemoPanelModule::formatValue(fmt, r.min)) + "  …  " + esc(DemoPanelModule::formatValue(fmt, r.max)) + "</div>";
            break;
        }
        case Row::Kind::Binding:
            out += "<div class=\"dvalue\"><span class=\"dkey\">" + bindingText(r.action, DeviceClass::KeyboardMouse) + "</span>  " +
                   bindingText(r.action, DeviceClass::Controller) + "</div>";
            break;
        default:
            break;
        }
    if (r.kind == Row::Kind::Binding) // the column the player picked: keyboard and mouse, or the controller
        out += m_controlsDevice == 0 ? keyboardMapRml(r.action) : controllerMapRml(r.action);
    else if (r.detail == Row::Detail::Keyboard) out += keyboardMapRml(r.action);
    else if (r.detail == Row::Detail::Controller) out += controllerMapRml(r.action);
    else if (r.detail == Row::Detail::Both) out += keyboardMapRml(r.action) + controllerMapRml(r.action);
    else if (r.detail == Row::Detail::Touch) out += touchPreviewRml();
    return out;
}

std::string GameShellModule::controllerMapRml(const std::string& action, bool list) const {
    if (!m_input) return {};
    PromptStyle style = m_input->promptStyle(0);
    if (!isPadStyle(style)) style = PromptStyle::Xbox;
    const InputMap& map = m_input->map(0);
    const ButtonPrompts& prompts = m_input->prompts();
    const std::vector<PadSpot>& spots = padSpots();
    // What each spot does, in the map's order.
    std::vector<std::vector<std::string>> does(spots.size());
    std::vector<bool> lit(spots.size(), false);
    for (const Binding& b : map.bindings()) {
        if (menuAction(b.action)) continue;
        const ActionDef* a = map.action(b.action);
        const std::string label = a && !a->label.empty() ? a->label : b.action;
        for (size_t k = 0; k < spots.size(); ++k) {
            if (!onSpot(spots[k], b.source) && !(b.sourceY.valid() && onSpot(spots[k], b.sourceY))) continue;
            if (std::find(does[k].begin(), does[k].end(), label) == does[k].end()) does[k].push_back(label);
            if (!action.empty() && b.action == action) lit[k] = true;
        }
    }
    auto glyph = [&](const PadSpot& s) {
        InputSource src;
        src.kind = s.kind;
        src.code = s.code;
        return prompts.rml({ prompts.glyph(style, src) });
    };
    std::string out = "<div class=\"padhead\">" + esc(Localization::get().tr("What the controller's buttons do")) + "</div>";
    // The drawing: a body with two grips, the glyphs where the buttons are. A stick's click shares
    // the stick's place, so only the stick is drawn there.
    out += "<div class=\"pad\"><div class=\"grip gl\"></div><div class=\"grip gr\"></div><div class=\"padbody\"></div>";
    for (size_t k = 0; k < spots.size(); ++k) {
        const PadSpot& s = spots[k];
        if (s.kind == SourceKind::GamepadButton && (s.code == kke::asInt(kke::PadButton::LeftStick) || s.code == kke::asInt(kke::PadButton::RightStick))) continue;
        bool hl = lit[k];
        if (s.kind == SourceKind::GamepadAxis && (s.code == kke::asInt(kke::PadAxis::LeftX) || s.code == kke::asInt(kke::PadAxis::RightX))) hl = hl || lit[k + 1];
        out += std::string("<div class=\"spot") + (hl ? " hl" : "") + (does[k].empty() ? " unused" : "") + "\" style=\"left: " + pct(s.x) +
               "; top: " + pct(s.y) + ";\">" + glyph(s) + "</div>";
    }
    out += "</div>";
    if (!list) return out;
    // The list: each used spot and what it does, left half then right half.
    for (int half = 0; half < 2; ++half) {
        out += std::string("<div class=\"pcol\">");
        for (size_t k = 0; k < spots.size(); ++k) {
            if (spots[k].left != (half == 0) || does[k].empty()) continue;
            std::string what;
            for (const std::string& d : does[k]) what += (what.empty() ? "" : ", ") + d;
            out += std::string("<div class=\"pline") + (lit[k] ? " hl" : "") + "\">" + glyph(spots[k]) + " " + esc(what) + "</div>";
        }
        out += "</div>";
    }
    return out;
}

std::string GameShellModule::keyboardMapRml(const std::string& action, bool list) const {
    if (!m_input) return {};
    const InputMap& map = m_input->map(0);
    // What each key and mouse input does: scancode keys, mouse buttons 1..5 (codes 1..5), the
    // wheel (100) and moving the mouse (101).
    std::map<int, std::vector<std::string>> keyDoes, mouseDoes;
    std::set<int> keyLit, mouseLit;
    for (const Binding& b : map.bindings()) {
        if (menuAction(b.action)) continue;
        const ActionDef* a = map.action(b.action);
        const std::string label = a && !a->label.empty() ? a->label : b.action;
        for (const InputSource* src : { &b.source, &b.sourceY }) {
            std::map<int, std::vector<std::string>>* to = nullptr;
            int code = src->code;
            if (src->kind == SourceKind::Key) to = &keyDoes;
            else if (src->kind == SourceKind::MouseButton) to = &mouseDoes;
            else if (src->kind == SourceKind::MouseWheel) {
                to = &mouseDoes;
                code = 100;
            } else if (src->kind == SourceKind::MouseMotion) {
                to = &mouseDoes;
                code = 101;
            }
            if (!to) continue;
            std::vector<std::string>& labels = (*to)[code];
            if (std::find(labels.begin(), labels.end(), label) == labels.end()) labels.push_back(label);
            if (!action.empty() && b.action == action) (to == &keyDoes ? keyLit : mouseLit).insert(code);
        }
    }
    // A plain ANSI keyboard, row by row: scancode, its cap, its width in key units (0 = a gap).
    struct Cap {
        int code;
        const char* text;
        float units;
    };
    static const std::vector<std::vector<Cap>> rows = {
        { { kke::asInt(kke::Key::Escape), "Esc", 1 }, { 0, "", 0.4f }, { kke::asInt(kke::Key::Num1), "1", 1 }, { kke::asInt(kke::Key::Num2), "2", 1 }, { kke::asInt(kke::Key::Num3), "3", 1 },
          { kke::asInt(kke::Key::Num4), "4", 1 }, { kke::asInt(kke::Key::Num5), "5", 1 }, { kke::asInt(kke::Key::Num6), "6", 1 }, { kke::asInt(kke::Key::Num7), "7", 1 }, { kke::asInt(kke::Key::Num8), "8", 1 },
          { kke::asInt(kke::Key::Num9), "9", 1 }, { kke::asInt(kke::Key::Num0), "0", 1 }, { kke::asInt(kke::Key::Minus), "-", 1 }, { kke::asInt(kke::Key::Equals), "=", 1 },
          { kke::asInt(kke::Key::Backspace), "Bksp", 1.6f } },
        { { kke::asInt(kke::Key::Tab), "Tab", 1.5f }, { kke::asInt(kke::Key::Q), "Q", 1 }, { kke::asInt(kke::Key::W), "W", 1 }, { kke::asInt(kke::Key::E), "E", 1 }, { kke::asInt(kke::Key::R), "R", 1 },
          { kke::asInt(kke::Key::T), "T", 1 }, { kke::asInt(kke::Key::Y), "Y", 1 }, { kke::asInt(kke::Key::U), "U", 1 }, { kke::asInt(kke::Key::I), "I", 1 }, { kke::asInt(kke::Key::O), "O", 1 },
          { kke::asInt(kke::Key::P), "P", 1 }, { kke::asInt(kke::Key::LeftBracket), "[", 1 }, { kke::asInt(kke::Key::RightBracket), "]", 1 }, { kke::asInt(kke::Key::Backslash), "\\", 1.5f } },
        { { kke::asInt(kke::Key::CapsLock), "Caps", 1.8f }, { kke::asInt(kke::Key::A), "A", 1 }, { kke::asInt(kke::Key::S), "S", 1 }, { kke::asInt(kke::Key::D), "D", 1 }, { kke::asInt(kke::Key::F), "F", 1 },
          { kke::asInt(kke::Key::G), "G", 1 }, { kke::asInt(kke::Key::H), "H", 1 }, { kke::asInt(kke::Key::J), "J", 1 }, { kke::asInt(kke::Key::K), "K", 1 }, { kke::asInt(kke::Key::L), "L", 1 },
          { kke::asInt(kke::Key::Semicolon), ";", 1 }, { kke::asInt(kke::Key::Apostrophe), "'", 1 }, { kke::asInt(kke::Key::Return), "Enter", 2.2f } },
        { { kke::asInt(kke::Key::LeftShift), "Shift", 2.3f }, { kke::asInt(kke::Key::Z), "Z", 1 }, { kke::asInt(kke::Key::X), "X", 1 }, { kke::asInt(kke::Key::C), "C", 1 }, { kke::asInt(kke::Key::V), "V", 1 },
          { kke::asInt(kke::Key::B), "B", 1 }, { kke::asInt(kke::Key::N), "N", 1 }, { kke::asInt(kke::Key::M), "M", 1 }, { kke::asInt(kke::Key::Comma), ",", 1 }, { kke::asInt(kke::Key::Period), ".", 1 },
          { kke::asInt(kke::Key::Slash), "/", 1 }, { kke::asInt(kke::Key::RightShift), "Shift", 1.7f }, { 0, "", 0.6f }, { kke::asInt(kke::Key::Up), "Up", 1 } },
        { { kke::asInt(kke::Key::LeftCtrl), "Ctrl", 1.5f }, { kke::asInt(kke::Key::LeftAlt), "Alt", 1.3f }, { kke::asInt(kke::Key::Space), "Space", 6.2f }, { kke::asInt(kke::Key::RightAlt), "Alt", 1.3f },
          { kke::asInt(kke::Key::RightCtrl), "Ctrl", 1.5f }, { 0, "", 0.3f }, { kke::asInt(kke::Key::Left), "Left", 1 }, { kke::asInt(kke::Key::Down), "Down", 1 }, { kke::asInt(kke::Key::Right), "Right", 1 } },
    };
    constexpr float kUnit = 23.0f; // dp per key, 3dp apart
    auto cls = [](bool used, bool lit) { return std::string(lit ? " hl" : used ? " used" : ""); };
    std::string out = "<div class=\"padhead\">" + esc(Localization::get().tr("What the keys and the mouse do")) + "</div><div class=\"kbd\"><div style=\"display: inline-block;\">";
    for (const std::vector<Cap>& row : rows) {
        out += "<div class=\"krow\">";
        for (const Cap& c : row) {
            const std::string w = dpText(c.units * kUnit + (c.units - 1.0f) * 3.0f);
            if (c.code == 0) {
                out += "<span class=\"gap\" style=\"width: " + w + ";\"></span>";
                continue;
            }
            out += "<span class=\"key" + cls(keyDoes.count(c.code) > 0, keyLit.count(c.code) > 0) + "\" style=\"width: " + w + ";\">" + esc(c.text) + "</span>";
        }
        out += "</div>";
    }
    out += "</div>";
    // The mouse: left and right buttons, the wheel between them, the side buttons on its left.
    struct MouseSpot {
        int code;
        const char* text;
        float x, y, w, h; // dp inside the 62 x 96dp body
    };
    static const std::vector<MouseSpot> mouse = {
        { 1, "L", 3, 3, 26, 34 }, { 3, "R", 33, 3, 26, 34 }, { 100, "", 27, 10, 8, 18 }, { 2, "", 27, 10, 8, 18 },
        { 4, "4", -10, 44, 12, 14 }, { 5, "5", -10, 62, 12, 14 }, { 101, "Move", 11, 70, 40, 16 },
    };
    out += "<div class=\"mouse\">";
    for (const MouseSpot& m : mouse) {
        if (m.code == 2 && mouseDoes.count(100)) continue; // the wheel and its click share a place
        char style[160];
        std::snprintf(style, sizeof(style), "left: %.0fdp; top: %.0fdp; width: %.0fdp; height: %.0fdp; line-height: %.0fdp;", static_cast<double>(m.x),
                      static_cast<double>(m.y), static_cast<double>(m.w), static_cast<double>(m.h), static_cast<double>(m.h));
        out += "<div class=\"mb" + cls(mouseDoes.count(m.code) > 0, mouseLit.count(m.code) > 0) + "\" style=\"" + style + "\">" + esc(m.text) + "</div>";
    }
    out += "</div></div>";
    if (!list) return out;
    // The list: each used key, then the mouse, and what it does.
    const ButtonPrompts& prompts = m_input->prompts();
    // Keys that do the same share a line (W A S D: Move).
    struct Line {
        std::string what;
        std::vector<ButtonPrompts::Glyph> glyphs;
        bool lit = false;
    };
    std::vector<Line> grouped;
    auto line = [&](const InputSource& src, const std::vector<std::string>& does, bool lit) {
        std::string what;
        for (const std::string& d : does) what += (what.empty() ? "" : ", ") + d;
        auto it = std::find_if(grouped.begin(), grouped.end(), [&](const Line& l) { return l.what == what; });
        if (it == grouped.end()) it = grouped.insert(grouped.end(), Line{ what, {}, false });
        it->glyphs.push_back(prompts.glyph(PromptStyle::Keyboard, src));
        it->lit = it->lit || lit;
    };
    for (const auto& [code, does] : keyDoes) {
        InputSource src;
        src.kind = SourceKind::Key;
        src.code = code;
        line(src, does, keyLit.count(code) > 0);
    }
    for (const auto& [code, does] : mouseDoes) {
        InputSource src;
        src.kind = code == 100 ? SourceKind::MouseWheel : code == 101 ? SourceKind::MouseMotion : SourceKind::MouseButton;
        src.code = code >= 100 ? 0 : code;
        line(src, does, mouseLit.count(code) > 0);
    }
    std::vector<std::string> lines;
    lines.reserve(grouped.size());
    for (const Line& l : grouped)
        lines.push_back(std::string("<div class=\"pline") + (l.lit ? " hl" : "") + "\">" + prompts.rml(l.glyphs) + " " + esc(l.what) + "</div>");
    const size_t half = (lines.size() + 1) / 2;
    for (int col = 0; col < 2; ++col) {
        out += "<div class=\"pcol\">";
        for (size_t k = col == 0 ? 0 : half; k < (col == 0 ? half : lines.size()); ++k) out += lines[k];
        out += "</div>";
    }
    return out;
}

std::string GameShellModule::slotText(const std::string& action, DeviceClass cls, int slot) const {
    if (!m_input) return {};
    const InputMap& map = m_input->map(0);
    const std::vector<size_t> slots = slotsOf(map, action, cls);
    if (slot < 0 || static_cast<size_t>(slot) >= slots.size()) return "<span class=\"unset\">-</span>";
    PromptStyle style = PromptStyle::Keyboard;
    if (cls == DeviceClass::Controller) {
        style = m_input->promptStyle(0);
        if (!isPadStyle(style)) style = PromptStyle::Xbox;
    }
    const ButtonPrompts& prompts = m_input->prompts();
    const Binding& b = map.bindings()[slots[static_cast<size_t>(slot)]];
    // Modifiers first, as the player presses them: Ctrl + T.
    std::string out;
    for (const InputSource& m : b.modifiers) out += prompts.rml({ prompts.glyph(style, m) }) + " + ";
    return out + prompts.rml({ prompts.glyph(style, b.source) });
}

std::string GameShellModule::bindingsHeadRml() const {
    const bool keys = !m_input || m_input->promptStyle() == PromptStyle::Keyboard;
    std::string out = "<div class=\"btitle\">" + esc(Localization::get().tr("Controls")) + "</div><div>";
    const char* names[2] = { "Keyboard and mouse", "Controller" };
    for (int d = 0; d < 2; ++d) {
        const std::string glyph = m_input ? m_input->promptText(d == 0 ? (keys ? "{key:PageUp}" : "{ui.prev}") : (keys ? "{key:PageDown}" : "{ui.next}")) : "";
        out += std::string("<span class=\"dev") + (d == m_controlsDevice ? " on" : "") + "\" data-devtab=\"" + std::to_string(d) + "\">" +
               (d == 0 ? glyph + " " : "") + esc(Localization::get().tr(names[d])) + (d == 1 ? " " + glyph : "") + "</span>";
    }
    out += "</div>";
    if (m_search.empty())
        out += "<div class=\"search empty\">" + esc(Localization::get().tr(keys ? "Type to search actions" : "Search with a keyboard")) + "</div>";
    else
        out += "<div class=\"search\">" + esc(m_search) + "<span class=\"caret\">|</span></div>";
    return out;
}

std::string GameShellModule::touchPreviewRml() const {
    if (!m_input) return {};
    const TouchControls& touch = m_input->touch();
    const std::vector<TouchControl> layout = touch.layout().empty() ? TouchControls::autoLayout(m_input->map(0)) : touch.layout();
    // A phone held sideways (20:9), drawn 480 x 216dp; the controls placed as on a real one.
    constexpr float kW = 1000.0f, kH = 450.0f, kDrawW = 480.0f;
    TouchControls place;
    place.setScreen({ kW, kH }, ScreenRect{});
    char opacity[32];
    std::snprintf(opacity, sizeof(opacity), "%.2f", static_cast<double>(std::clamp(touch.opacity, 0.15f, 1.0f)));
    std::string out = "<div class=\"padhead\">" + esc(Localization::get().tr("The touch controls on a phone")) + "</div>";
    out += "<div class=\"phone\"><div class=\"lookarea\">" + esc(Localization::get().tr("Drag here to look")) + "</div>";
    for (const TouchControl& c : layout) {
        if (c.kind == TouchControl::Kind::Look) continue;
        const glm::vec2 p = place.centre(c);
        const float d = 2.0f * place.radius(c) / kW * kDrawW;
        std::string label;
        if (c.kind == TouchControl::Kind::Pause) label = "II";
        else if (c.kind == TouchControl::Kind::Button) {
            const ActionDef* a = m_input->map(0).action(c.action);
            label = !c.label.empty() ? c.label : a && !a->label.empty() ? a->label : c.action;
        }
        const char* cls = c.kind == TouchControl::Kind::Stick ? "tc stick" : c.kind == TouchControl::Kind::Pause ? "tc pause" : "tc";
        out += std::string("<div class=\"") + cls + "\" style=\"opacity: " + opacity + "; left: " + pct(p.x / kW * 100.0f) + "; top: " +
               pct(p.y / kH * 100.0f) + "; width: " + dpText(d) + "; height: " + dpText(d) + "; margin-left: " + dpText(-d * 0.5f) +
               "; margin-top: " + dpText(-d * 0.5f) + "; border-radius: " + dpText(d * 0.5f) + "; line-height: " + dpText(d) + ";\">" +
               esc(label) + "</div>";
    }
    out += "</div><div class=\"dhint\">" +
           esc(Localization::get().tr("Edit touch layout opens the game with its controls: drag one to move it, then Smaller, Bigger, a new action, "
                                      "Remove or Add button on the bar. Done saves.")) +
           "</div>";
    return out;
}

void GameShellModule::addTouchRows() {
    if (!m_input) return;
    Row h;
    h.kind = Row::Kind::Heading;
    h.label = "TOUCH SCREEN";
    addRow(std::move(h));
    Row edit;
    edit.kind = Row::Kind::Button;
    edit.label = "Edit touch layout";
    edit.hint = "Move, resize and change the on-screen stick and buttons, on the game itself.";
    edit.detail = Row::Detail::Touch;
    edit.onChange = [this] { startTouchEdit(); };
    addRow(std::move(edit));
    Row op;
    op.kind = Row::Kind::SliderF;
    op.label = "Touch controls opacity";
    op.hint = "How solid the on-screen stick and buttons are drawn.";
    op.detail = Row::Detail::Touch;
    op.min = 0.15f;
    op.max = 1.0f;
    op.step = 0.05f;
    op.format = "%.2f";
    op.f = [this] { return &m_input->touch().opacity; };
    op.onChange = [this] { m_bindingsChanged = true; };
    addRow(std::move(op));
    Row look;
    look.kind = Row::Kind::SliderF;
    look.label = "Touch look speed";
    look.hint = "How far a drag on the screen turns the view.";
    look.detail = Row::Detail::Touch;
    look.min = 0.25f;
    look.max = 3.0f;
    look.step = 0.25f;
    look.format = "%.2fx";
    look.f = [this] { return &m_input->touch().lookSpeed; };
    look.onChange = [this] { m_bindingsChanged = true; };
    addRow(std::move(look));
}

} // namespace kke
