// The full-screen layout of the shared Settings and Controls pages (GameShellModule::wideMenu):
// the pane on the right that explains the focused row, lists every choice, maps the
// controller's buttons and shows the on-screen touch controls. docs/GAME_SHELL.md.
#include "kke/modules/GameShellModule.h"

#include "kke/Application.h"
#include "kke/ButtonPrompts.h"
#include "kke/Localization.h"
#include "kke/RmlTextSafety.h"
#include "kke/TouchControls.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <SDL3/SDL_gamepad.h>

#include <algorithm>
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
        { SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 20.0f, 4.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 24.0f, 17.0f, true },
        { SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_LEFTX, 25.0f, 40.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_STICK, 25.0f, 40.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_UP, 38.0f, 56.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 31.0f, 66.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 45.0f, 66.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 38.0f, 76.0f, true },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_BACK, 42.0f, 36.0f, true },
        { SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 80.0f, 4.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 76.0f, 17.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_START, 58.0f, 36.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_NORTH, 76.0f, 28.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_WEST, 69.0f, 40.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_EAST, 83.0f, 40.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_SOUTH, 76.0f, 52.0f, false },
        { SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_RIGHTX, 62.0f, 68.0f, false },
        { SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_RIGHT_STICK, 62.0f, 68.0f, false },
    };
    return spots;
}

// The spot a binding's source lands on: sticks by either of their axes, triggers by their axis.
bool onSpot(const PadSpot& spot, const InputSource& src) {
    if (src.kind != spot.kind) return false;
    if (spot.kind == SourceKind::GamepadButton) return src.code == spot.code;
    if (spot.code == SDL_GAMEPAD_AXIS_LEFTX) return src.code == SDL_GAMEPAD_AXIS_LEFTX || src.code == SDL_GAMEPAD_AXIS_LEFTY;
    if (spot.code == SDL_GAMEPAD_AXIS_RIGHTX) return src.code == SDL_GAMEPAD_AXIS_RIGHTX || src.code == SDL_GAMEPAD_AXIS_RIGHTY;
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
    if (r.detail == Row::Detail::Controller || r.kind == Row::Kind::Binding) out += controllerMapRml(r.action);
    else if (r.detail == Row::Detail::Touch) out += touchPreviewRml();
    return out;
}

std::string GameShellModule::controllerMapRml(const std::string& action) const {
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
        if (s.kind == SourceKind::GamepadButton && (s.code == SDL_GAMEPAD_BUTTON_LEFT_STICK || s.code == SDL_GAMEPAD_BUTTON_RIGHT_STICK)) continue;
        bool hl = lit[k];
        if (s.kind == SourceKind::GamepadAxis && (s.code == SDL_GAMEPAD_AXIS_LEFTX || s.code == SDL_GAMEPAD_AXIS_RIGHTX)) hl = hl || lit[k + 1];
        out += std::string("<div class=\"spot") + (hl ? " hl" : "") + (does[k].empty() ? " unused" : "") + "\" style=\"left: " + pct(s.x) +
               "; top: " + pct(s.y) + ";\">" + glyph(s) + "</div>";
    }
    out += "</div>";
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
