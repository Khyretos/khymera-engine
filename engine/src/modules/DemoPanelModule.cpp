#include <chrono>
#include "khy/Parse.h"
#include "khy/Text.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/InputEvent.h"
#include "khy/InputKeys.h"

#include "khy/Application.h"
#include "DebugUi.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/RmlTextSafety.h"
#include "khy/UiPages.h"
#include "khy/UiProfile.h"
#include "khy/Concat.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"


#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <cstdio>
#include <typeindex>

namespace khy {

namespace {

// The folded-up panel's width at most (dp): room for a title and its hint.
constexpr float kCollapsedWidth = 200.0f;

// The panel draws itself (no theme file): it has to look the same in
// every game that adds it. Only the panel takes the mouse; the rest of
// the screen stays the game's.
// The document itself: engine/ui/demo_panel.rml (khy/UiPages.h, task 158-12).

} // namespace

const char* DemoPanelModule::panelRml() {
    return uipages::embedded("demo_panel");
}

const char* DemoPanelModule::liveRml() {
    return uipages::embedded("demo_panel_live");
}

std::string DemoPanelModule::stepperRml(const std::string& id) {
    // data-dir: which way a click on that button turns the choice (onClick).
    return "<div class=\"stepper\"><div class=\"step\" data-dir=\"-1\"><div class=\"tri prev\"></div></div><div class=\"pick\" id=\"v" + id +
           "\"></div><div class=\"count\" id=\"c" + id + "\"></div><div class=\"step\" data-dir=\"1\"><div class=\"tri next\"></div></div></div>";
}

std::string DemoPanelModule::positionText(int value, int count) {
    if (count <= 0) return {};
    if (value < 0 || value >= count) return "-/" + std::to_string(count);
    return std::to_string(value + 1) + "/" + std::to_string(count);
}

// ---------------------------------------------------------------- Section

DemoPanelModule::Section& DemoPanelModule::Section::add(Row row) {
    m_owner.m_rows.push_back(std::move(row));
    m_rows.push_back(m_owner.m_rows.size() - 1);
    m_owner.m_dirty = true;
    return *this;
}

DemoPanelModule::Section& DemoPanelModule::Section::text(std::string fixed) {
    return text([t = std::move(fixed)] { return t; });
}

DemoPanelModule::Section& DemoPanelModule::Section::text(std::function<std::string()> live) {
    Row r;
    r.kind = Row::Kind::Text;
    r.live = std::move(live);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::hint(std::string keyboardMouse, std::string controller) {
    DemoPanelModule* owner = &m_owner;
    return text([owner, k = std::move(keyboardMouse), c = std::move(controller)] {
        const bool keyboard = !owner->m_input || owner->m_input->promptStyle() == PromptStyle::Keyboard;
        return keyboard ? k : c;
    });
}

DemoPanelModule::Section& DemoPanelModule::Section::note(std::string fixed) {
    Row r;
    r.kind = Row::Kind::Note;
    r.live = [t = std::move(fixed)] { return t; };
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::heading(std::string title) {
    Row r;
    r.kind = Row::Kind::Heading;
    r.label = std::move(title);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::separator() {
    Row r;
    r.kind = Row::Kind::Separator;
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::slider(std::string label, float* value, float min, float max, std::string format,
                                                           std::function<void()> onChange, float step) {
    return slider(std::move(label), Ref<float>([value] { return value; }), min, max, std::move(format), std::move(onChange), step);
}

DemoPanelModule::Section& DemoPanelModule::Section::slider(std::string label, Ref<float> value, float min, float max, std::string format,
                                                           std::function<void()> onChange, float step) {
    Row r;
    r.kind = Row::Kind::SliderF;
    r.label = std::move(label);
    r.f = std::move(value);
    r.min = min;
    r.max = max;
    r.step = step > 0.0f ? step : (max - min) / 50.0f;
    r.format = std::move(format);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::slider(std::string label, int* value, int min, int max, std::function<void()> onChange) {
    return slider(std::move(label), Ref<int>([value] { return value; }), min, max, std::move(onChange));
}

DemoPanelModule::Section& DemoPanelModule::Section::slider(std::string label, Ref<int> value, int min, int max, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::SliderI;
    r.label = std::move(label);
    r.i = std::move(value);
    r.min = static_cast<float>(min);
    r.max = static_cast<float>(max);
    r.step = 1.0f;
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::choice(std::string label, int* value, std::vector<std::string> options,
                                                           std::function<void()> onChange) {
    return choice(std::move(label), Ref<int>([value] { return value; }), std::move(options), std::move(onChange));
}

DemoPanelModule::Section& DemoPanelModule::Section::choice(std::string label, Ref<int> value, std::vector<std::string> options,
                                                           std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Choice;
    r.label = std::move(label);
    r.i = std::move(value);
    r.options = std::move(options);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::choice(std::string label, Ref<int> value, std::function<std::vector<std::string>()> options,
                                                           std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Choice;
    r.label = std::move(label);
    r.i = std::move(value);
    r.optionsFn = std::move(options);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::toggle(std::string label, bool* value, std::function<void()> onChange) {
    return toggle(std::move(label), Ref<bool>([value] { return value; }), std::move(onChange));
}

DemoPanelModule::Section& DemoPanelModule::Section::toggle(std::string label, Ref<bool> value, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Toggle;
    r.label = std::move(label);
    r.b = std::move(value);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::button(std::string label, std::function<void()> onPress) {
    Row r;
    r.kind = Row::Kind::Button;
    r.label = std::move(label);
    r.onChange = std::move(onPress);
    return add(std::move(r));
}

DemoPanelModule::Section& DemoPanelModule::Section::showIf(std::function<bool()> visible) {
    if (!m_rows.empty()) m_owner.m_rows[m_rows.back()].visible = std::move(visible);
    return *this;
}

DemoPanelModule::Section& DemoPanelModule::Section::tip(std::string text) {
    if (!m_rows.empty()) m_owner.m_rows[m_rows.back()].tip = std::move(text);
    return *this;
}

DemoPanelModule::Section& DemoPanelModule::Section::labelLive(std::function<std::string()> label) {
    if (!m_rows.empty()) {
        Row& r = m_owner.m_rows[m_rows.back()];
        r.liveLabel = std::move(label);
        r.label = r.liveLabel();
        m_owner.m_dirty = true;
    }
    return *this;
}

DemoPanelModule::Section& DemoPanelModule::Section::sectionIf(std::function<bool()> visible) {
    m_visible = std::move(visible);
    return *this;
}

// ---------------------------------------------------------------- clicks

// ---------------------------------------------------------------- module

DemoPanelModule::DemoPanelModule(std::string title, Side side) : m_title(std::move(title)), m_side(side) {}
DemoPanelModule::~DemoPanelModule() = default;

std::vector<ModuleDependency> DemoPanelModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the panel is driven by actions and shows button prompts" },
             { std::type_index(typeid(UiModule)), true, "draws the panel" } };
}

DemoPanelModule::Section& DemoPanelModule::section(const std::string& title) {
    for (Section& s : m_sections)
        if (s.m_title == title) return s;
    m_sections.push_back(Section(*this, title));
    m_dirty = true;
    return m_sections.back();
}

void DemoPanelModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    // A game with the shared menus (GameShellModule) pauses on Select and
    // Esc and quits from there; the panel is one row of its pause menu.
    const bool shell = app.getModule<GameShellModule>() != nullptr;
    if (shell) m_escapeMenu = false;
    // One action opens and closes it; the rows use the built-in ui.*
    // actions (d-pad / left stick, A, B), remappable like any other.
    for (int p = 0; m_input && p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        if (!m.action("panel.toggle")) m.defineAction({ "panel.toggle", "Settings panel", "Menus", "panel" });
        if (m.bindingsFor("panel.toggle").empty()) {
            if (!shell) m.addBinding(InputModule::bind("panel.toggle", InputModule::pad(khy::PadButton::Back)));
            m.addBinding(InputModule::bind("panel.toggle", InputModule::key(khy::Key::F3)));
        }
    }
    if (m_devPanelsKey) app.debugUi().setVisible(false); // Ctrl+` shows them (onInput)
    if (m_escapeMenu) {
        app.window().setQuitOnEscape(false); // Esc opens and closes the panel (onInput)
        Row quit;
        quit.kind = Row::Kind::Button;
        quit.label = "Quit";
        quit.onChange = [this] { m_app->window().requestClose(); };
        m_rows.push_back(std::move(quit));
        m_quitRow = m_rows.size() - 1;
    }
    // The last row of every panel.
    Row hide;
    hide.kind = Row::Kind::Button;
    hide.label = "Hide panel";
    hide.onChange = [this] { setState(State::Collapsed); };
    m_rows.push_back(std::move(hide));
    m_hideRow = m_rows.size() - 1;

    auto* ui = app.getModule<UiModule>();
    if (!ui || !ui->running()) return;
    m_doc = ui->loadText(uipages::text("demo_panel"), uipages::url("demo_panel"));
    if (!m_doc) {
        log::get(name())->error("could not build the panel document");
        return;
    }
    for (const char* event : { "click", "mousedown" })
        m_doc.root().listen(event, [this](const ui::ElementEvent& e) { onClick(e.target(), e.x, e.type == "mousedown"); });
    m_titleEl = m_doc.find("title");
    m_hint = m_doc.find("hint");
    m_rowsEl = m_doc.find("rows");
    m_doc.show();
    m_live = ui->loadText(uipages::text("demo_panel_live"), uipages::url("demo_panel_live"));
    if (m_live) {
        m_liveClip = m_live.find("clip");
        m_live.show(); // after the panel: drawn over it
        // KHY_OPTION_PANEL_LIVE_ON_TOP=off: a click in the panel leaves the panel over the live text (as before 31b).
        const char* off = std::getenv("KHY_OPTION_PANEL_LIVE_ON_TOP");
        m_liveOnTop = !(off && (std::string(off) == "off" || std::string(off) == "0"));
    }
    m_dirty = true;
}

void DemoPanelModule::shutdown() {
    m_doc.close(); // its listeners go with it
    m_live.close();
    if (m_input && m_state == State::Active) m_input->map(0).setContextEnabled("game", true);
}

void DemoPanelModule::setTitle(std::string title) {
    m_title = std::move(title);
    m_dirty = true;
}

std::vector<DemoPanelModule::ViewSection> DemoPanelModule::view() const {
    std::vector<ViewSection> out;
    for (const Section& s : m_sections) {
        if (s.m_visible && !s.m_visible()) continue;
        ViewSection v;
        v.title = s.m_title;
        for (size_t index : s.m_rows) {
            if (!rowLive(index)) continue;
            const Row& r = m_rows[index];
            ViewRow row;
            row.kind = ViewRow::Kind(int(r.kind));
            row.index = index;
            row.label = r.liveLabel ? r.liveLabel() : r.label;
            row.tip = r.tip;
            if ((r.kind == Row::Kind::Text || r.kind == Row::Kind::Note) && r.live) row.label = r.live();
            row.f = r.f ? r.f() : nullptr;
            row.i = r.i ? r.i() : nullptr;
            row.b = r.b ? r.b() : nullptr;
            row.min = r.min;
            row.max = r.max;
            row.format = r.format;
            row.options = r.optionsFn ? r.optionsFn() : r.options;
            v.rows.push_back(std::move(row));
        }
        if (!v.rows.empty()) out.push_back(std::move(v));
    }
    return out;
}

void DemoPanelModule::changed(size_t index) {
    if (index < m_rows.size() && m_rows[index].onChange) m_rows[index].onChange();
}

void DemoPanelModule::pressed(size_t index) {
    if (index < m_rows.size() && m_rows[index].kind == Row::Kind::Button) press(index);
}

void DemoPanelModule::setVisible(bool visible) {
    m_visible = visible;
    if (!visible && m_state == State::Active) setState(State::Open);
}

void DemoPanelModule::setState(State s) {
    // Under a finger the panel is opened, never Active (the arrow keys' and the d-pad's state): it took the game's
    // controls and only ui.back gave them back, which a finger can't press (the pause menu's "Demo settings" on a phone).
    if (s == State::Active && m_input && m_input->promptStyle() == PromptStyle::Touch) s = State::Open;
    m_stateChosen = true;
    if (s == m_state) return;
    const bool wasActive = m_state == State::Active;
    m_state = s;
    if (m_input && wasActive != (s == State::Active)) {
        // While the panel has the controls the game doesn't hear them.
        // (No resetStates(): it would make the held toggle button press
        // again on the next frame.)
        m_input->map(0).setContextEnabled("game", s != State::Active);
    }
    if (s == State::Active) {
        // Land on the first row that does something.
        const std::vector<size_t> rows = order();
        if (std::find(rows.begin(), rows.end(), m_focus) == rows.end() || !m_rows[m_focus].focusable() || !rowVisible(m_focus)) {
            m_focus = m_hideRow;
            for (size_t r : rows)
                if (m_rows[r].focusable() && rowVisible(r)) { m_focus = r; break; }
        }
    }
    applyState();
}

std::vector<size_t> DemoPanelModule::order() const {
    std::vector<size_t> out;
    for (const Section& s : m_sections)
        for (size_t r : s.m_rows) out.push_back(r);
    if (m_quitRow != SIZE_MAX) out.push_back(m_quitRow);
    out.push_back(m_hideRow);
    return out;
}

bool DemoPanelModule::hasContent() const {
    if (m_quitRow != SIZE_MAX) return true; // the panel is how this game quits
    for (const Section& s : m_sections) {
        if (s.m_visible && !s.m_visible()) continue;
        for (size_t i : s.m_rows)
            if (rowLive(i)) return true;
    }
    return false;
}

bool DemoPanelModule::rowVisible(size_t index) const {
    return !m_rows[index].hidden && rowLive(index);
}

// A row shows unless its own condition or its value's source says no
// (rowVisible adds its section's condition, kept in Row::hidden).
bool DemoPanelModule::rowLive(size_t index) const {
    const Row& r = m_rows[index];
    if (r.visible && !r.visible()) return false;
    if (r.f && !r.f()) return false;
    if (r.i && !r.i()) return false;
    if (r.b && !r.b()) return false;
    return true;
}

std::string DemoPanelModule::prompts(const std::string& text) const {
    return m_input ? m_input->promptText(text) : escapeRmlText(text);
}

void DemoPanelModule::build() {
    m_dirty = false;
    if (alloc::tracking()) log::get(name())->info("Panel built again ({} rows)", m_rows.size()); // KHY_ALLOC_STATS: a build costs a whole layout
    if (!m_rowsEl) return;
    for (Row& r : m_rows) {
        r.el = r.value = r.fill = r.countEl = r.liveEl = nullptr;
        r.shown.clear();
        r.ghost.clear();
        r.livePlace = glm::vec4(-1.0f);
        r.shownFill = -1.0f;
        r.measured = 0.0f;
        r.culled = false;
    }
    std::string rml;
    auto open = [&](size_t i, const char* cls) {
        rml += "<div class=\"row " + std::string(cls) + "\" id=\"r" + std::to_string(i) + "\" data-row=\"" + std::to_string(i) + "\">";
    };
    size_t sectionIndex = 0;
    for (const Section& s : m_sections) {
        // A section heading, unless it repeats the panel's title.
        const bool titled = s.m_title != m_title && !s.m_title.empty();
        if (titled) rml += "<div class=\"row heading\" id=\"s" + std::to_string(sectionIndex) + "\">" + escapeRmlText(s.m_title) + "</div>";
        ++sectionIndex;
        for (size_t i : s.m_rows) {
            const Row& r = m_rows[i];
            const std::string id = std::to_string(i);
            switch (r.kind) {
            case Row::Kind::Heading:
                open(i, "heading");
                rml += escapeRmlText(r.label) + "</div>";
                break;
            case Row::Kind::Text:
                open(i, "text");
                rml += "<span id=\"v" + id + "\"></span></div>";
                break;
            case Row::Kind::Note:
                open(i, "note");
                rml += "<span id=\"v" + id + "\"></span></div>";
                break;
            case Row::Kind::Separator:
                open(i, "separator");
                rml += "</div>";
                break;
            case Row::Kind::SliderF:
            case Row::Kind::SliderI:
                open(i, "slider");
                khy::append(rml, "<span class=\"label\" id=\"l", id, "\">", escapeRmlText(r.label), "</span><span class=\"value\" id=\"v", id, "\"></span><div class=\"bar\" id=\"b", id, "\"><div class=\"fill\" id=\"f", id, "\"></div></div></div>");
                break;
            case Row::Kind::Choice:
                open(i, "choice");
                rml += "<div class=\"label\" id=\"l" + id + "\">" + escapeRmlText(r.label) + "</div>" + stepperRml(id) + "</div>";
                break;
            case Row::Kind::Toggle:
                open(i, "toggle");
                khy::append(rml, "<span class=\"box\" id=\"v", id, "\"></span><span id=\"l", id, "\">", escapeRmlText(r.label), "</span></div>");
                break;
            case Row::Kind::Button:
                open(i, "button");
                rml += "<span id=\"l" + id + "\">" + escapeRmlText(r.label) + "</span></div>";
                break;
            }
        }
    }
    if (m_quitRow != SIZE_MAX) {
        open(m_quitRow, "button hide");
        rml += escapeRmlText(m_rows[m_quitRow].label) + "</div>";
    }
    open(m_hideRow, "button hide");
    rml += escapeRmlText(m_rows[m_hideRow].label) + "</div>";
    m_rowsEl.setMarkup(rml);
    // The live text rows' text in the small document, placed over their rows each frame.
    std::string live;
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].kind == Row::Kind::Text || m_rows[i].kind == Row::Kind::Note)
            khy::append(live, "<div class=\"live", m_rows[i].kind == Row::Kind::Note ? " note" : "", "\" id=\"t", std::to_string(i), "\" style=\"display: none;\"></div>");
    if (m_liveClip) m_liveClip.setMarkup(live);
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const std::string id = std::to_string(i);
        m_rows[i].el = m_doc.find("r" + id);
        m_rows[i].value = m_doc.find("v" + id);
        m_rows[i].fill = m_doc.find("f" + id);
        m_rows[i].labelEl = m_doc.find("l" + id);
        m_rows[i].countEl = m_doc.find("c" + id);
        if (m_live && (m_rows[i].kind == Row::Kind::Text || m_rows[i].kind == Row::Kind::Note)) {
            m_rows[i].liveEl = m_live.find("t" + id);
            if (m_rows[i].liveEl && m_rows[i].value) m_rows[i].value.setClass("ghost", true);
        }
        m_rows[i].shownCount.clear();
        m_rows[i].shownLabel = m_rows[i].label;
    }
    if (m_titleEl) m_titleEl.setMarkup(escapeRmlText(m_title));
    if (m_doc) {
        m_doc.find("panel").setProperty(m_side == Side::Left ? "left" : "right", "12dp");
        m_fpsShown = -1; // placed again under the readout
    }
    m_hintShown.clear();
    applyState();
}

void DemoPanelModule::applyState() {
    if (!m_doc) return;
    if (ui::Element fold = m_doc.find("fold")) fold.setMarkup(m_state == State::Collapsed ? "Show" : "Hide");
    ui::Element panel = m_doc.find("panel");
    if (panel) {
        panel.setClass("active", m_state == State::Active);
        // Folded up it's only the title and one hint line, so it takes less
        // room: on a narrow screen (a phone upright) it leaves the game's
        // own corner panels alone.
        const float width = m_state == State::Collapsed ? std::min(m_width, kCollapsedWidth) : m_width;
        panel.setProperty("width", std::to_string(static_cast<int>(width)) + "dp");
    }
    if (m_rowsEl) m_rowsEl.setProperty("display", m_state == State::Collapsed ? "none" : "block");
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].el) m_rows[i].el.setClass("focused", m_state == State::Active && i == m_focus);
    if (m_state == State::Active && m_focus < m_rows.size() && m_rows[m_focus].el) m_rows[m_focus].el.scrollIntoView();
}

void DemoPanelModule::placeLive(Row& r, bool show, const glm::vec2& clipAt) {
    if (!r.liveEl) return;
    glm::vec4 want(0.0f);
    if (show && r.value) {
        const ui::Box vb = r.value.box(ui::Area::Content);
        want = glm::vec4(vb.x - clipAt.x, vb.y - clipAt.y, vb.width, 1.0f);
    }
    if (want.w < 0.5f && r.livePlace.w > -0.5f && r.livePlace.w < 0.5f) return; // hidden and staying so
    if (!glm::any(glm::greaterThan(glm::abs(want - r.livePlace), glm::vec4(0.5f)))) return;
    if ((want.w > 0.5f) != (r.livePlace.w > 0.5f)) r.liveEl.setProperty("display", want.w > 0.5f ? "block" : "none");
    r.livePlace = want;
    if (want.w < 0.5f) return;
    r.liveEl.setProperty("left", khy::floatText(double(want.x)) + "px");
    r.liveEl.setProperty("top", khy::floatText(double(want.y)) + "px");
    r.liveEl.setProperty("width", khy::floatText(double(want.z)) + "px");
}

bool DemoPanelModule::liveTextDue(double clock, double& lastAt, double period) {
    // A hair of slack: 12 frames of 1/60 s add up to a little under 0.2 in floating point.
    if (lastAt >= 0.0 && clock - lastAt < period - 1e-6) return false;
    lastAt = clock;
    return true;
}

float DemoPanelModule::stepValue(float value, float min, float max, float step, int direction) {
    // Snap to the step grid first, so a value typed in elsewhere (0.3333)
    // lands on a round number after one press.
    const float steps = std::round((value - min) / step);
    float v = min + (steps + static_cast<float>(direction)) * step;
    return std::clamp(v, min, max);
}

int DemoPanelModule::cycle(int value, int count, int direction) {
    if (count <= 0) return 0;
    return ((value + direction) % count + count) % count;
}

std::string DemoPanelModule::formatValue(const std::string& format, float value) {
    // One printf-style number in the game's text ("%.1f m/s", "%d %%",
    // "%.0f C"), done by hand: the format is data, so it never reaches
    // snprintf as a format string.
    const std::string f = format.empty() ? "%.2f" : format;
    std::string out;
    bool done = false;
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') {
            out += f[i];
            continue;
        }
        if (i + 1 < f.size() && f[i + 1] == '%') {
            out += '%';
            ++i;
            continue;
        }
        size_t j = i + 1;
        int precision = -1;
        if (j < f.size() && f[j] == '.') {
            precision = 0;
            for (++j; j < f.size() && f[j] >= '0' && f[j] <= '9'; ++j) precision = precision * 10 + (f[j] - '0');
        }
        if (j >= f.size() || done) {
            out += f[i];
            continue;
        }
        const char conv = f[j];
        char buf[48];
        if (conv == 'd' || conv == 'i') {
            std::snprintf(buf, sizeof(buf), "%ld", std::lround(value));
        } else if (conv == 'f' || conv == 'g') {
            std::snprintf(buf, sizeof(buf), "%.*f", precision < 0 ? 2 : std::min(precision, 9), static_cast<double>(value));
        } else {
            out += f[i];
            continue;
        }
        out += buf;
        done = true;
        i = j;
    }
    return out;
}

void DemoPanelModule::change(size_t index, int direction) {
    Row& r = m_rows[index];
    switch (r.kind) {
    case Row::Kind::SliderF:
        if (float* v = r.f ? r.f() : nullptr) {
            const float nv = stepValue(*v, r.min, r.max, r.step, direction);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::SliderI:
        if (int* v = r.i ? r.i() : nullptr) {
            const int nv = std::clamp(*v + direction, static_cast<int>(r.min), static_cast<int>(r.max));
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::Choice:
        if (r.optionsFn) r.options = r.optionsFn();
        if (int* v = r.i ? r.i() : nullptr) {
            *v = cycle(*v, static_cast<int>(r.options.size()), direction);
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Toggle:
        press(index);
        break;
    default:
        break;
    }
}

void DemoPanelModule::press(size_t index) {
    Row& r = m_rows[index];
    switch (r.kind) {
    case Row::Kind::Toggle:
        if (bool* v = r.b ? r.b() : nullptr) {
            *v = !*v;
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Button:
        if (r.onChange) r.onChange();
        break;
    case Row::Kind::Choice:
        change(index, 1);
        break;
    default:
        break;
    }
}

void DemoPanelModule::move(int direction) {
    const std::vector<size_t> rows = order();
    std::vector<size_t> focusable;
    for (size_t r : rows)
        if (m_rows[r].focusable() && rowVisible(r)) focusable.push_back(r);
    if (focusable.empty()) return;
    auto it = std::find(focusable.begin(), focusable.end(), m_focus);
    int at = it == focusable.end() ? 0 : static_cast<int>(it - focusable.begin());
    at = cycle(at, static_cast<int>(focusable.size()), direction);
    m_focus = focusable[static_cast<size_t>(at)];
    applyState();
}

void DemoPanelModule::change(int direction) {
    if (m_focus < m_rows.size()) change(m_focus, direction);
}

void DemoPanelModule::press() {
    if (m_focus < m_rows.size()) press(m_focus);
}

void DemoPanelModule::setSliderFromMouse(size_t index, float mouseX) {
    Row& r = m_rows[index];
    ui::Element bar = m_doc ? m_doc.find("b" + std::to_string(index)) : nullptr;
    if (!bar) return;
    const ui::Box inner = bar.box(ui::Area::Padding);
    const float left = inner.x;
    const float width = inner.width;
    if (width <= 0.0f) return;
    const float t = std::clamp((mouseX - left) / width, 0.0f, 1.0f);
    if (r.kind == Row::Kind::SliderF) {
        if (float* v = r.f ? r.f() : nullptr) {
            float nv = r.min + t * (r.max - r.min);
            if (r.step > 0.0f) nv = stepValue(nv, r.min, r.max, r.step, 0);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
    } else if (int* v = r.i ? r.i() : nullptr) {
        const int nv = static_cast<int>(std::lround(r.min + t * (r.max - r.min)));
        if (nv != *v) {
            *v = nv;
            if (r.onChange) r.onChange();
        }
    }
}

void DemoPanelModule::onClick(ui::Element target, float mouseX, bool down) {
    if (!target) return;
    // 31b (phone shadow desktop, 5367be345): a click in the panel focuses its document, and RmlUi pulls a focused
    // document of z-index auto to the front, over the live text's document: the rows' own copies are ghosts, so every
    // text line went almost invisible and stayed so. The live document comes back over it on the next frame.
    m_liveToFront = m_liveOnTop;
    // The title folds and unfolds the panel; folded, its hint line ("tap
    // here for settings" on a phone) opens it too.
    bool onHint = false;
    for (ui::Element e = target; e && !onHint; e = e.parent()) onHint = e.id() == "hint";
    bool onFold = false;
    for (ui::Element e = target; e && !onFold; e = e.parent()) onFold = e.id() == "fold";
    if (target.id() == "title" || onFold || (onHint && m_state == State::Collapsed)) {
        if (!down) setState(m_state == State::Collapsed ? State::Open : State::Collapsed);
        return;
    }
    int dir = 0;
    ui::Element rowEl = target;
    for (; rowEl && !rowEl.hasAttribute("data-row"); rowEl = rowEl.parent())
        if (dir == 0 && rowEl.hasAttribute("data-dir")) dir = rowEl.attributeInt("data-dir", 1);
    if (!rowEl) return;
    const size_t index = static_cast<size_t>(rowEl.attributeInt("data-row", -1));
    if (index >= m_rows.size()) return;
    const Row& r = m_rows[index];
    if (r.kind == Row::Kind::SliderF || r.kind == Row::Kind::SliderI) {
        if (down) {
            m_dragRow = static_cast<long long>(index);
            setSliderFromMouse(index, mouseX);
        }
        return;
    }
    if (down) return;
    if (r.kind == Row::Kind::Choice) change(index, dir == 0 ? 1 : dir);
    else press(index);
}

void DemoPanelModule::onInput(const khy::InputEvent& e) {
    if (e.type == khy::EventType::MouseMove && m_dragRow >= 0) {
        const UiModule* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
        if (ui) setSliderFromMouse(static_cast<size_t>(m_dragRow), ui->toContext(glm::vec2(e.x, e.y)).x);
    } else if (e.type == khy::EventType::MouseUp) {
        m_dragRow = -1;
    }
    // The key left of 1 (the console key of Morrowind and the Bethesda games, task 218-9): it hides and shows
    // the settings and scenario panel; with Ctrl, in developer builds only (shipping builds never show the
    // ImGui panels), the developer panels. F1 is the mouse (InputModule: it comes back on screen).
    if (m_app && e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Grave && !m_editorOpen) {
        if (dev::kEnabled && m_devPanelsKey && (e.mods & khy::Mod::Ctrl)) m_app->debugUi().setVisible(!m_app->debugUi().visible());
        else if (m_visible && uiVisible() && m_hasContent) setState(m_state == State::Collapsed ? State::Open : State::Collapsed);
    }
    // Esc is the pause-menu key (setEscapeMenu): it opens the panel with
    // the keyboard on it; while Active it goes back (below).
    if (m_escapeMenu && e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Escape && m_state != State::Active &&
        m_visible && !m_editorOpen && uiVisible()) {
        setState(State::Active);
        return;
    }
    if (e.type != khy::EventType::KeyDown || m_state != State::Active || !m_visible || m_editorOpen) return;
    // The keyboard reaches the panel directly (ui.* are pad-only by
    // default, see InputModule::defineUiActions); key repeat repeats.
    switch (e.key) {
    case khy::Key::Up: move(-1); break;
    case khy::Key::Down: move(1); break;
    case khy::Key::Left: change(-1); break;
    case khy::Key::Right: change(1); break;
    case khy::Key::Return:
    case khy::Key::KeypadEnter:
        if (!e.repeat) press();
        break;
    case khy::Key::Escape:
        if (!e.repeat) setState(State::Open);
        break;
    default: break;
    }
}

void DemoPanelModule::frameStart(const UpdateContext& ctx) {
    // frameStart runs while the game is paused too, so the panel works then.
    input(ctx.dt);
    draw();
}

bool DemoPanelModule::onPhone() const {
    return (m_app && m_app->uiProfile() == UiProfile::Phone) || (m_input && m_input->promptStyle() == PromptStyle::Touch);
}

void DemoPanelModule::input(float dt) {
    m_liveClock += double(std::max(0.0f, dt));
    // On a phone the open panel covered the top half of the screen (task
    // 131c): it starts folded up to its title there, unless the game or the
    // player already picked a state. Tapping the title opens it.
    const bool phone = onPhone();
    if (phone && !m_stateChosen) setState(State::Collapsed);
    if (phone != m_phoneShown && m_doc) {
        m_phoneShown = phone;
        if (ui::Element panel = m_doc.find("panel")) panel.setClass("phone", phone);
        if (m_liveClip) m_liveClip.setClass("phone", phone);
    }
    m_hasContent = hasContent();
    if (!m_hasContent && m_state == State::Active) setState(State::Open);
    if (m_editorOpen && m_state == State::Active) setState(State::Open); // the editor has the keys
    if (!m_input || !m_visible || m_editorOpen || !uiVisible() || !m_hasContent) return;
    const InputMap& m = m_input->map(0);
    if (m.pressed("panel.toggle")) {
        // A finger (the touch Menu button) folds and unfolds it: Active is the keyboard's and the pad's, and a finger
        // has no way back from it (Kees 2026-11-26, b42 on his phone: "there's no way to close it again").
        if (phone) setState(m_state == State::Collapsed ? State::Open : State::Collapsed);
        else setState(m_state == State::Active ? State::Open : State::Active);
        return;
    }
    if (m_state != State::Active) return;
    if (m.pressed("ui.back")) {
        setState(State::Open);
        return;
    }
    if (m.pressed("ui.accept")) press();
    // Directions: once on the press, then repeating while held (faster
    // for left/right, so a slider sweeps).
    auto repeat = [&](const char* action, float& held, float& at, float first, float every) {
        if (m.pressed(action)) {
            held = 0.0f;
            at = first;
            return true;
        }
        if (!m.held(action)) return false;
        held += dt;
        if (held < at) return false;
        at += every;
        return true;
    };
    if (repeat("ui.up", m_vHeld[0], m_vRepeatAt[0], 0.4f, 0.12f)) move(-1);
    if (repeat("ui.down", m_vHeld[1], m_vRepeatAt[1], 0.4f, 0.12f)) move(1);
    if (repeat("ui.left", m_held[0], m_repeatAt[0], 0.35f, 0.05f)) change(-1);
    if (repeat("ui.right", m_held[1], m_repeatAt[1], 0.35f, 0.05f)) change(1);
}

float DemoPanelModule::screenShare() const {
    if (!m_doc || !m_docShown) return 0.0f;
    const UiModule* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    return ui ? screenShareOf(m_doc.find("panel"), static_cast<int>(ui->size().x), m_side) : 0.0f;
}

float DemoPanelModule::screenShareOf(ui::Element panel, int viewWidth, Side side) {
    if (!panel || viewWidth <= 0) return 0.0f;
    // Task 137f: the panel's box is only right after RmlUi lays it out. Read
    // before that (its side and width are set in draw(), the context lays out
    // later), it was still the box from loading: 18 px wide at the left edge,
    // so a right-hand panel "covered" 100% of the view and the Unity close-up
    // camera backed off 2.8 times too far. Lay out what changed first (cheap
    // when nothing did).
    if (ui::Document doc = panel.document()) doc.update();
    const float panelWidth = panel.width(ui::Area::Border);
    if (panelWidth <= 0.0f) return 0.0f;
    const float width = static_cast<float>(viewWidth);
    const float left = panel.box(ui::Area::Border).x, right = left + panelWidth;
    return std::clamp(side == Side::Right ? (width - left) / width : right / width, 0.0f, 1.0f);
}

void DemoPanelModule::draw() {
    if (!m_doc) return;
    if (m_liveToFront && m_live) m_live.toFront();
    m_liveToFront = false;
    // KHY_HIDE_UI (clean screenshots) hides it like any module's panels.
    const bool show = m_visible && !m_editorOpen && uiVisible() && m_hasContent;
    if (show != m_docShown) {
        m_docShown = show;
        m_doc.root().setProperty("visibility", show ? "visible" : "hidden");
        // The live readouts' own document (PF6c) goes with it: it is placed only in refresh(), which a hidden panel skips,
        // so with the editor open from the start it stayed at its unplaced default, a column of word-wrapped numbers in
        // the scene view's corner (PC n106, cloth_demo).
        if (m_live) m_live.root().setProperty("visibility", show ? "visible" : "hidden");
    }
    if (m_dirty) build();
    // The frame-rate readout (khy/FpsCounter.h) has the top left corner: a left panel starts under it. Folded
    // away, it also starts under any touch buttons in its corner (a phone's Menu and pause row).
    float bottom = m_side == Side::Left && m_app ? m_app->debugUi().fpsBoxBottom() : 0.0f;
    if (m_state == State::Collapsed && m_input && m_input->touchShown())
        bottom = std::max(bottom, m_input->touch().topCornerBottom(m_side == Side::Right));
    const int topPx = bottom > 0.0f ? static_cast<int>(std::ceil(bottom * (m_app->getModule<UiModule>() ? m_app->getModule<UiModule>()->size().y : 0.0f))) + 8 : 0;
    if (topPx != m_fpsShown) {
        m_fpsShown = topPx;
        if (ui::Element panel = m_doc.find("panel")) panel.setProperty("top", topPx == 0 ? std::string("12dp") : std::to_string(topPx) + "px");
    }
    if (show) refresh();
}

void DemoPanelModule::refresh() {
    // The hint under the title: how to reach the panel from the device
    // the player is holding.
    const bool keyboard = !m_input || m_input->promptStyle() == PromptStyle::Keyboard;
    const bool touch = m_input && m_input->promptStyle() == PromptStyle::Touch; // no panel.toggle under a finger
    const bool crosshair = m_crosshair && !keyboard && m_state != State::Active;
    if (crosshair != m_crosshairShown) {
        m_crosshairShown = crosshair;
        if (ui::Element c = m_doc.find("crosshair")) c.setProperty("display", crosshair ? "block" : "none");
    }
    std::string hint;
    if (m_state == State::Active)
        hint = keyboard ? "{key:Up}{key:Down} choose  {key:Left}{key:Right} change  {key:Enter} press  {key:Escape} back to the game"
                        : "{ui.up}{ui.down} choose  {ui.left}{ui.right} change  {ui.accept} press  {ui.back} back to the game";
    else if (m_state == State::Collapsed)
        hint = touch ? "tap here for settings" : "{panel.toggle} open settings";
    else if (touch)
        hint = "Hide folds it away";
    else
        hint = keyboard ? "{panel.toggle} use with the keyboard, or click" : "{panel.toggle} change settings";
    hint = prompts(hint);
    if (hint != m_hintShown && m_hint) {
        m_hintShown = hint;
        m_hint.setMarkup(hint);
    }
    if (m_state == State::Collapsed) return;

    // Sections that come and go.
    size_t sectionIndex = 0;
    for (Section& s : m_sections) {
        const bool show = !s.m_visible || s.m_visible();
        for (size_t i : s.m_rows) m_rows[i].hidden = !show;
        if (ui::Element h = m_doc.find("s" + std::to_string(sectionIndex))) h.setClass("hidden", !show);
        ++sectionIndex;
    }
    bool focusLost = false;
    // Live text (a frame time, a count) is read five times a second, not every frame: each change makes RmlUi lay the
    // panel out again (PF6c), and nobody reads a number that changes sixty times a second.
    const bool liveDue = liveTextDue(m_liveClock, m_liveAt);
    // Rows far outside the scrolled view are held at their height with nothing inside (.row.culled in demo_panel.rml): RmlUi
    // lays the whole document out again whenever anything in it changes, so a long panel is as dear as its drawn rows (PF6c).
    // Hysteresis (a page to cull, half a page to bring back) keeps a row from flipping while it is scrolled by.
    float viewTop = 0.0f, viewBottom = 0.0f, page = 0.0f;
    bool cull = false;
    if (ui::Element panel = m_doc.find("panel"); panel && m_state != State::Collapsed) {
        const ui::Box pb = panel.box(ui::Area::Content);
        page = pb.height;
        viewTop = pb.y;
        viewBottom = pb.y + pb.height;
        static const size_t minRows = [] { const char* v = std::getenv("KHY_PANEL_CULL_ROWS"); return v && *v ? size_t(std::max(0, khy::toInt(v))) : size_t(24); }();
        cull = page > 1.0f && m_rows.size() > minRows; // short panels are cheap whole (KHY_PANEL_CULL_ROWS=<n> to try it on a short one)
    }
    // The live text's clip box: the panel's scrolled view (its padding box), in the small document over it.
    const bool liveOn = m_live && m_docShown && m_state != State::Collapsed;
    glm::vec2 clipAt(0.0f);
    if (m_liveClip) {
        glm::vec4 want(0.0f);
        if (ui::Element panel = m_doc.find("panel"); liveOn && panel) {
            const ui::Box pb = panel.box(ui::Area::Padding);
            want = glm::vec4(pb.x, pb.y, pb.width, pb.height);
            clipAt = glm::vec2(pb.x, pb.y);
        }
        if (glm::any(glm::greaterThan(glm::abs(want - m_liveClipShown), glm::vec4(0.5f)))) {
            m_liveClipShown = want;
            m_liveClip.setProperty("display", want.z > 0.0f ? "block" : "none");
            m_liveClip.setProperty("left", khy::floatText(double(want.x)) + "px");
            m_liveClip.setProperty("top", khy::floatText(double(want.y)) + "px");
            m_liveClip.setProperty("width", khy::floatText(double(want.z)) + "px");
            m_liveClip.setProperty("height", khy::floatText(double(want.w)) + "px");
        }
    }
    size_t culledNow = 0, broughtBack = 0;
    // G633 (proof-win-G261.png: "Simulation can't keep up" drawn over the line under it): a row that comes or goes this
    // frame moves the rows under it, but their boxes are only laid out again next frame, so live text placed now lands on
    // the old places. Held hidden for that one frame, then placed on the new layout.
    bool moved = false;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        Row& r = m_rows[i];
        if (!r.el) continue;
        const bool vis = rowVisible(i);
        if (vis != r.wasVisible) {
            r.wasVisible = vis;
            moved = true;
        }
    }
    for (size_t i = 0; i < m_rows.size(); ++i) {
        Row& r = m_rows[i];
        if (!r.el) continue;
        const bool vis = rowVisible(i);
        r.el.setClass("hidden", !vis);
        if (!vis || moved) {
            if (vis) { // shown, only its live text waits a frame for the new layout
                placeLive(r, false, clipAt);
                r.shown.clear();
                continue;
            }
            focusLost |= i == m_focus;
            placeLive(r, false, clipAt);
            continue;
        }
        if (cull) {
            const ui::Box rb = r.el.box(ui::Area::Border);
            const float margin = r.culled ? 0.5f * page : page;
            const bool far = rb.y + rb.height < viewTop - margin || rb.y > viewBottom + margin;
            if (!r.culled && rb.height > 0.0f) r.measured = r.el.height(ui::Area::Content);
            if (far && !r.culled && r.measured > 0.0f) {
                r.culled = true;
                ++culledNow;
                r.shown.clear();
                r.el.setProperty("height", khy::floatText(double(r.measured)) + "px");
                r.el.setClass("culled", true);
            } else if (!far && r.culled) {
                r.culled = false;
                ++broughtBack;
                r.el.setProperty("height", "auto");
                r.el.setClass("culled", false);
            }
            if (r.culled) { // nothing of it is drawn: its live text waits until it is scrolled near
                placeLive(r, false, clipAt);
                continue;
            }
        }
        if (r.liveLabel && r.labelEl) {
            std::string label = r.liveLabel();
            if (label != r.shownLabel) {
                r.labelEl.setMarkup(escapeRmlText(label));
                r.shownLabel = r.label = std::move(label);
            }
        }
        std::string shown;
        float fill = -1.0f;
        switch (r.kind) {
        case Row::Kind::Text:
        case Row::Kind::Note:
            if (r.liveEl && r.value) {
                const bool wasShown = r.livePlace.w > 0.5f;
                placeLive(r, liveOn, clipAt);
                if (liveDue || r.shown.empty()) {
                    std::string now = prompts(r.live ? r.live() : std::string());
                    if (now != r.shown) {
                        r.shown = std::move(now);
                        r.liveEl.setMarkup(r.shown);
                    }
                }
                // The hidden copy in the panel holds the row's height: rewritten (a panel layout) only when the drawn
                // text is laid out taller or shorter than it, as a number that gets a digit more seldom does.
                if (r.ghost != r.shown && (r.ghost.empty() || (wasShown && std::abs(r.liveEl.height(ui::Area::Content) - r.value.height(ui::Area::Content)) > 0.5f))) {
                    r.ghost = r.shown;
                    r.value.setMarkup(r.ghost);
                    ++m_ghostsWritten;
                }
                continue;
            }
            if (!liveDue && !r.shown.empty()) continue; // shown a moment ago
            shown = prompts(r.live ? r.live() : std::string());
            break;
        case Row::Kind::SliderF: {
            const float v = *r.f();
            shown = escapeRmlText(formatValue(r.format, v));
            fill = r.max > r.min ? (v - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::SliderI: {
            const int v = *r.i();
            shown = std::to_string(v);
            fill = r.max > r.min ? (static_cast<float>(v) - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::Choice: {
            if (r.optionsFn) r.options = r.optionsFn();
            const int v = *r.i();
            const int count = static_cast<int>(r.options.size());
            shown = v >= 0 && v < count ? escapeRmlText(r.options[static_cast<size_t>(v)]) : "-";
            // Where the picked option is in the list: "2/4".
            std::string at = positionText(v, count);
            if (r.countEl && at != r.shownCount) {
                r.countEl.setMarkup(escapeRmlText(at));
                r.shownCount = std::move(at);
            }
            break;
        }
        case Row::Kind::Toggle:
            shown = *r.b() ? "on" : "off";
            break;
        default:
            continue;
        }
        if (r.value && shown != r.shown) {
            ++m_rowsWritten;
            r.shown = shown;
            if (r.kind == Row::Kind::Toggle) r.value.setClass("on", shown == "on");
            else r.value.setMarkup(shown);
        }
        if (r.fill && fill >= 0.0f && std::abs(fill - r.shownFill) > 1e-4f) {
            r.shownFill = fill;
            char pct[32];
            std::snprintf(pct, sizeof(pct), "%.2f%%", static_cast<double>(std::clamp(fill, 0.0f, 1.0f) * 100.0f));
            r.fill.setProperty("width", pct);
        }
    }
    if ((culledNow || broughtBack) && alloc::tracking()) log::get(name())->info("Panel rows held empty {}, brought back {}", culledNow, broughtBack);
    // KHY_ALLOC_STATS=1: how many rows the panel rewrote (each rewrite makes RmlUi lay the panel out again), logged every 300 frames.
    if (alloc::tracking() && ++m_refreshFrames >= 300) {
        size_t visible = 0, culled = 0;
        for (size_t i = 0; i < m_rows.size(); ++i) {
            visible += m_rows[i].el && rowVisible(i);
            culled += m_rows[i].culled;
        }
        log::get(name())->info("Panel rows rewritten a frame: {:.2f}, live text copies {:.2f} ({} rows shown of {}, {} of them held empty far out of view)",
                               double(m_rowsWritten) / double(m_refreshFrames), double(m_ghostsWritten) / double(m_refreshFrames), visible, m_rows.size(), culled);
        m_rowsWritten = 0;
        m_ghostsWritten = 0;
        m_refreshFrames = 0;
    }
    if (focusLost && m_state == State::Active) move(1);
}

} // namespace khy
