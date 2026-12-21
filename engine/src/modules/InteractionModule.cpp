// The shared interaction system (task 208, khy/modules/InteractionModule.h,
// docs/INTERACTION.md): focus, the white outline, the prompt and its list,
// and the press as an event to the thing's owner.
#include "khy/modules/InteractionModule.h"
#include "khy/InputKeys.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/modules/CalloutModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <typeindex>
#include <vector>

namespace khy {

namespace {
// Low in the middle of the screen (the lower half, clear of the controls bar
// at the very bottom), the same place as the world buttons' prompt was
// (task 166b), so every game's prompt is where the player looks for it.
const char* kRml = R"(<rml><head><style>
body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
#p { position: absolute; left: 0; right: 0; bottom: 30%; text-align: center; }
#t { display: inline-block; padding: 7dp 16dp; background-color: #10131ee0; border-radius: 8dp; font-size: 19dp; color: #ffffff; text-align: left; }
.row { display: block; padding: 2dp 6dp; color: #ffffff9a; }
.row.on { color: #ffffff; background-color: #ffffff1c; border-radius: 5dp; }
.row.off { color: #ffffff55; }
.more { display: block; font-size: 13dp; color: #ffffff80; text-align: center; }
.name { display: block; font-size: 14dp; color: #ffffffb0; padding: 0dp 6dp 3dp 6dp; }
.e { position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; display: none; transform-origin: 0px 50%; }
</style></head><body>
<div id="g0" class="e"/><div id="g1" class="e"/><div id="g2" class="e"/><div id="g3" class="e"/>
<div id="g4" class="e"/><div id="g5" class="e"/><div id="g6" class="e"/><div id="g7" class="e"/>
<div id="l0" class="e"/><div id="l1" class="e"/><div id="l2" class="e"/><div id="l3" class="e"/>
<div id="l4" class="e"/><div id="l5" class="e"/><div id="l6" class="e"/><div id="l7" class="e"/>
<div id="p"><div id="t"></div></div></body></rml>)";
constexpr int kEdges = 8; // a box's outline has at most 6 sides; 8 elements are ready

std::string escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '&': out += "&amp;"; break;
        case '"': out += "&quot;"; break;
        default: out += c;
        }
    }
    return out;
}

std::string capital(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A');
    return s;
}
} // namespace

InteractionModule::InteractionModule() = default;

std::vector<ModuleDependency> InteractionModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the buttons that use things, and their pictures" },
             { std::type_index(typeid(UiModule)), false, "draws the prompt" } };
}

void InteractionModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    if (dev::flag("KHY_INTERACT_DEBUG")) m_settings.debug = true;
    // The outline and the prompt's place, with this frame's camera, just
    // before the UI lays itself out.
    if (auto* ui = app.getModule<UiModule>()) m_layoutHook = ui->addBeforeLayout([this] { layoutOutline(); });
    if (!m_input) return;
    // The choice in a list: the wheel and the d-pad's up / down, only while
    // a list shows (their own context), so the rest of the time they zoom
    // the camera as before.
    for (int p = 0; p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        if (!m.action("interact")) {
            m.defineAction({ "interact", "Interact / push", "Interact", "game" });
            m.addBinding(InputModule::bind("interact", InputModule::key(khy::Key::E)));
            m.addBinding(InputModule::bind("interact", InputModule::pad(khy::PadButton::North)));
        }
        if (!m.action(kPrev)) m.defineAction({ kPrev, "Choose the action above", "Interact", kListContext });
        if (!m.action(kNext)) m.defineAction({ kNext, "Choose the action below", "Interact", kListContext });
        if (m.bindingsFor(kPrev).empty()) {
            m.addBinding(InputModule::bind(kPrev, { SourceKind::MouseWheel, 0, 0, 1 }));
            m.addBinding(InputModule::bind(kPrev, InputModule::pad(khy::PadButton::DpadUp)));
        }
        if (m.bindingsFor(kNext).empty()) {
            m.addBinding(InputModule::bind(kNext, { SourceKind::MouseWheel, 0, 0, -1 }));
            m.addBinding(InputModule::bind(kNext, InputModule::pad(khy::PadButton::DpadDown)));
        }
        m.setContextEnabled(kListContext, false);
    }
    m_input->commitDefaults(); // the new actions are defaults (the player's saved bindings still win)
}

bool InteractionModule::blocked() const {
    if (const auto* shell = m_app->getModule<GameShellModule>(); shell && shell->menuOpen()) return true;
    for (const auto& b : m_blockers)
        if (b && b()) return true;
    return false;
}

void InteractionModule::fire(const Interactable& thing, const InteractAction& action) {
    m_events.push_back({ thing.id, thing.owner, thing.name, action.id });
    log::get(name())->info("interact: {} '{}' ({})", action.id, thing.name.empty() ? action.label : thing.name, thing.owner);
    if (thing.onAction) {
        // The callback may add or remove things: call it on a copy.
        const auto snapshot = [](const auto& value) { return value; };
        const Interactable copy = snapshot(thing);
        const InteractAction a = snapshot(action);
        copy.onAction(copy, a);
    }
}

void InteractionModule::update(const UpdateContext& ctx) {
    m_time += ctx.dt;
    m_events.clear();
    m_blocked = blocked();
    // Where the player is: the game says, else the camera's target.
    Interactables::Player p;
    bool have = false;
    if (m_playerSource) have = m_playerSource(p);
    if (!have) {
        const Camera& c = m_app->camera();
        p.feet = c.target;
        p.facing = c.target - c.position;
    }
    m_player = p;
    const int focus = m_blocked ? 0 : m_things.updateFocus(p);
    const Interactable* f = focus ? m_things.focused() : nullptr;
    const bool list = f && f->enabledActions() > 1 && m_settings.prompt;
    if (!m_callout) m_callout = m_app->getModule<CalloutModule>();
    m_calloutOn = f && m_callout && m_settings.callout && m_settings.prompt && f->enabledActions() == 1 && m_things.chosen();
    if (m_calloutOn) {
        const InteractAction* a = m_things.chosen();
        Callout co;
        co.world = f->worldCenter();
        co.name = f->name.empty() ? a->label : capital(f->name);
        co.condition = f->condition;
        co.detail = f->detail;
        co.input = a->input;
        co.label = a->label;
        m_callout->show("interaction", co);
    }
    if (m_input && list != m_listOpen) m_input->map(0).setContextEnabled(kListContext, list);
    m_listOpen = list;
    if (f && m_input) {
        InputMap& in = m_input->map(0);
        if (list) {
            if (in.pressed(kNext)) m_things.scroll(1);
            if (in.pressed(kPrev)) m_things.scroll(-1);
        }
        // The chosen action's button does it; another action on a button of
        // its own (khy_demo's F to pick up, E to push) does that one.
        const InteractAction* chosen = m_things.chosen();
        const InteractAction* hit = nullptr;
        if (chosen && in.pressed(chosen->input)) hit = chosen;
        else
            for (const InteractAction& a : f->actions)
                if (a.enabled && (!chosen || a.input != chosen->input) && in.pressed(a.input)) {
                    hit = &a;
                    break;
                }
        if (hit) fire(*f, *hit);
    }
    // The log says what the focus is when it changes (checks and videos read it).
    const Interactable* now = m_blocked ? nullptr : m_things.focused();
    const std::string focusName = now ? (now->name.empty() ? (now->actions.empty() ? std::string("?") : now->actions[0].label) : now->name) : std::string();
    if (focusName != m_loggedFocus) {
        if (!focusName.empty()) log::get(name())->info("interact: focus '{}' ({} action{})", focusName, now->enabledActions(), now->enabledActions() == 1 ? "" : "s");
        m_loggedFocus = focusName;
    }
    updatePrompt();
    m_things.age();
}

void InteractionModule::updatePrompt() {
    std::string want;
    m_plain.clear();
    const Interactable* f = m_blocked ? nullptr : m_things.focused();
    if (f && m_settings.prompt && m_input) {
        const int n = int(f->actions.size());
        if (f->enabledActions() == 1) {
            const InteractAction* a = m_things.chosen();
            if (a) {
                const std::string text = actionText(*a, f->name);
                want = m_input->promptRml(a->input, text);
                const auto glyphs = m_input->prompts().actionGlyphs(m_input->promptStyle(0), m_input->map(0), a->input);
                if (!glyphs.empty() && !glyphs.back().text.empty()) m_plain = glyphs.back().text + "  ";
                m_plain += text;
            }
        } else {
            // A short list: the thing's name, the rows round the choice, the
            // chosen one lit with its button, and how to move the choice.
            const int sel = m_things.selected();
            const int rows = std::max(1, m_settings.listRows);
            int first = std::clamp(sel - rows / 2, 0, std::max(0, n - rows));
            const int last = std::min(n, first + rows);
            if (!f->name.empty()) want += "<span class=\"name\">" + escape(capital(f->name)) + "</span>";
            if (first > 0) want += "<span class=\"more\">&#x25B2;</span>";
            for (int i = first; i < last; ++i) {
                const InteractAction& a = f->actions[size_t(i)];
                const std::string text = actionText(a, f->name);
                if (i == sel) {
                    want += "<span class=\"row on\">" + m_input->promptRml(a.input, text) + "</span>";
                    m_plain = "> " + text;
                } else {
                    want += std::string("<span class=\"row") + (a.enabled ? "" : " off") + "\">" + escape(text) + "</span>";
                }
            }
            if (last < n) want += "<span class=\"more\">&#x25BC;</span>";
            want += "<span class=\"more\">" + m_input->promptRml(kPrev, "") + m_input->promptRml(kNext, "choose") + "</span>";
        }
    }
    if (m_calloutOn) want.clear(); // the callout says it (m_plain still does for logs)
    if (want == m_shown) return;
    m_shown = want;
    if (!m_doc) {
        auto* ui = m_app->getModule<UiModule>();
        if (!ui || !ui->running()) return;
        m_doc = ui->loadText(kRml, "interaction_prompt.rml");
        if (!m_doc) return;
    }
    if (ui::Element t = m_doc.find("t")) t.setMarkup(want);
    if (ui::Element p = m_doc.find("p")) p.setProperty("display", want.empty() ? "none" : "block");
}

// The white outline: each side of the thing's screen outline is a thin
// RmlUi box, turned to lie along it (a line in any UI, drawn in every
// build and on the GL tier; RmlUi has no line primitive). A wider, fainter
// box under each is the halo. Round ends close the corners. The prompt
// moves to just under the outline, staying in the lower half.
void InteractionModule::layoutOutline() {
    auto* ui = m_app->getModule<UiModule>();
    if (!ui || !ui->running()) return;
    const Interactable* f = m_blocked ? nullptr : m_things.focused();
    std::vector<glm::vec2> hull;
    const glm::vec2 frame = ui->frameSize();
    const glm::vec2 origin = ui->frameOrigin();
    const float s = frame.y / 1080.0f; // the same weight on any screen
    if (f && f->outline && m_settings.outline && !m_calloutOn && frame.x >= 1.0f && frame.y >= 1.0f) {
        const Camera& c = m_app->camera();
        const glm::mat4 view = glm::lookAt(c.position, c.target, c.up);
        const glm::mat4 viewProj = engineProjection(c.fovDegrees, frame.x / frame.y, c.nearPlane, c.farPlane) * view;
        hull = outlineHull(viewProj, frame, f->world, f->center, f->half, m_settings.pad * s);
        if (hull.size() > size_t(kEdges)) hull.clear();
        // a thing at or behind the camera's eye projects to no point (NaN): no outline then, not a "-nanpx" style
        for (const glm::vec2& q : hull)
            if (!std::isfinite(q.x) || !std::isfinite(q.y)) { hull.clear(); break; }
    }
    const bool outline = hull.size() >= 3;
    if (!m_doc && (outline || !m_shown.empty())) {
        m_doc = ui->loadText(kRml, "interaction_prompt.rml");
        if (m_doc)
            if (ui::Element t = m_doc.find("t")) t.setMarkup(m_shown);
    }
    if (!m_doc) return;
    const bool show = outline || !m_shown.empty();
    if (show != m_docShown) {
        if (show) m_doc.show();
        else m_doc.hide();
        m_docShown = show;
    }
    if (!show && !m_edgesShown) return;
    // The breath: the alpha eases a little up and down.
    const float a = m_settings.color.a * (1.0f - m_settings.pulse * (0.5f + 0.5f * std::sin(m_time * m_settings.pulseSpeed * 6.2831853f)));
    auto colour = [&](float alpha) {
        char buf[64];
        const auto ch = [](float v) { return int(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        std::snprintf(buf, sizeof(buf), "rgba(%d,%d,%d,%d)", ch(m_settings.color.r), ch(m_settings.color.g), ch(m_settings.color.b), ch(alpha));
        return std::string(buf);
    };
    const std::string line = colour(a), glow = colour(a * m_settings.glowAlpha);
    auto place = [&](ui::Element e, const glm::vec2& p0, const glm::vec2& p1, float thick, const std::string& col) {
        const glm::vec2 d = p1 - p0;
        const float len = glm::length(d);
        if (len < 0.5f || thick <= 0.0f) {
            e.setProperty("display", "none");
            return;
        }
        const glm::vec2 dir = d / len;
        const glm::vec2 start = p0 - dir * (thick * 0.5f) - origin; // round ends close the corners
        char buf[96];
        e.setProperty("display", "block");
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(start.x));
        e.setProperty("left", buf);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(start.y - thick * 0.5f));
        e.setProperty("top", buf);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(len + thick));
        e.setProperty("width", buf);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(thick));
        e.setProperty("height", buf);
        std::snprintf(buf, sizeof(buf), "%.1fpx", double(thick * 0.5f));
        e.setProperty("border-radius", buf);
        std::snprintf(buf, sizeof(buf), "rotate(%.2fdeg)", double(std::atan2(dir.y, dir.x) * 57.29578f));
        e.setProperty("transform", buf);
        e.setProperty("background-color", col);
    };
    const int n = outline ? int(hull.size()) : 0;
    for (int i = 0; i < kEdges; ++i) {
        ui::Element g = m_doc.find("g" + std::to_string(i));
        ui::Element l = m_doc.find("l" + std::to_string(i));
        if (!g || !l) continue;
        if (i >= n) {
            if (m_edgesShown) {
                g.setProperty("display", "none");
                l.setProperty("display", "none");
            }
            continue;
        }
        const glm::vec2 p0 = hull[size_t(i)], p1 = hull[size_t((i + 1) % n)];
        place(g, p0, p1, m_settings.glow * s, glow);
        place(l, p0, p1, m_settings.width * s, line);
    }
    m_edgesShown = n > 0;
    // The prompt just under the thing, kept in the lower half and clear of
    // the controls bar; without an outline, at its usual place.
    if (ui::Element p = m_doc.find("p")) {
        char buf[48];
        if (outline && m_settings.promptFollows) {
            float low = 0.0f, high = 1e9f;
            for (const glm::vec2& q : hull) {
                low = std::max(low, q.y);
                high = std::min(high, q.y);
            }
            const float h = float(ui->size().y);
            float top = low - origin.y + 14.0f * s;
            if (top > h * 0.78f) {
                // No room under it (it lies low on the screen): above it instead,
                // the prompt's own height (a box, or a list's rows) clear of it.
                ui::Element t = m_doc.find("t");
                const float tall = t ? t.height(ui::Area::Border) : 44.0f * s;
                top = high - origin.y - 14.0f * s - std::max(tall, 30.0f * s);
            }
            top = std::clamp(top, h * 0.5f, h * 0.78f);
            std::snprintf(buf, sizeof(buf), "%.1fpx", double(top));
            p.setProperty("top", buf);
            p.setProperty("bottom", "auto");
        } else {
            std::snprintf(buf, sizeof(buf), "%.1f%%", double(std::clamp(m_settings.promptBottom, 0.02f, 0.5f) * 100.0f));
            p.setProperty("top", "auto");
            p.setProperty("bottom", buf);
        }
    }
}

// The debug view (developer builds, the ImGui layer over the picture):
// every interactable near you outlined in grey with its name and whether it
// is in reach. The white outline itself is RmlUi (layoutOutline). Drawn on
// the foreground list: it shows with the developer panels hidden too (the
// demos hide them until Ctrl+`), where the background list never reached the
// screen (task 208 leftover).
void InteractionModule::renderUi() {
    if (!m_settings.debug) return;
    const glm::vec2 viewport(gui::displaySize().x, gui::displaySize().y);
    if (viewport.x < 1.0f || viewport.y < 1.0f) return;
    const Camera& c = m_app->camera();
    const glm::mat4 view = glm::lookAt(c.position, c.target, c.up);
    const glm::mat4 viewProj = engineProjection(c.fovDegrees, viewport.x / viewport.y, c.nearPlane, c.farPlane) * view;
    gui::DrawList dl = gui::foregroundDrawList();
    const Interactable* f = m_blocked ? nullptr : m_things.focused();
    const float r2 = m_settings.debugRadius * m_settings.debugRadius;
    auto each = [&](const Interactable& t) {
        const glm::vec3 d = t.worldCenter() - m_player.feet;
        if (glm::dot(d, d) > r2 || (f && t.id == f->id)) return;
        const std::vector<glm::vec2> hull = outlineHull(viewProj, viewport, t.world, t.center, t.half, 0.0f);
            if (hull.size() < 3) return;
        std::vector<glm::vec2> pts;
        pts.reserve(hull.size());
        for (const glm::vec2& p : hull) pts.emplace_back(p.x, p.y);
        dl.addPolyline(pts.data(), int(pts.size()), ui::srgb(0.7f, 0.7f, 0.7f, t.enabled ? 0.6f : 0.3f), 1.2f, gui::DrawFlags::Closed);
        const glm::vec4 clip = viewProj * glm::vec4(t.worldCenter(), 1.0f);
        if (clip.w <= 1e-3f) return;
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        char label[160];
        std::snprintf(label, sizeof(label), "%s  %s", t.name.empty() ? "(no name)" : t.name.c_str(), m_things.score(t, m_player) < 0.0f ? "out of reach" : "in reach");
        dl.addText(glm::vec2((ndc.x * 0.5f + 0.5f) * viewport.x, (ndc.y * 0.5f + 0.5f) * viewport.y), ui::srgb(0.85f, 0.85f, 0.85f, 0.85f), label);
    };
    for (const Interactable& t : m_things.all()) each(t);
    for (const Interactable& t : m_things.offers()) each(t);
}

void InteractionModule::shutdown() {
    if (auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr; ui && m_layoutHook) ui->removeBeforeLayout(m_layoutHook);
    m_layoutHook = 0;
    if (m_doc) {
        m_doc.close();
        m_doc = nullptr;
    }
    m_things.clear();
    m_blockers.clear();
    m_playerSource = {};
}

} // namespace khy
