// The editor's Wires panel (task 77, docs/EDITOR.md "The Wires panel", docs/WIRES.md): the scene's wires (khy/Wires.h)
// as a list, with lines drawn in the scene view between the things they join. Pick things and outputs and inputs from
// lists, set a delay, test-fire an output, see the Lua a wire means, and Save (into the scene file).
#include "khy/modules/EditorModule.h"

#include "EditorFieldRow.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/EngineKinds.h"
#include "khy/Log.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct WiresViewState {
    int picked = -1;
    bool dirty = false;
    bool draw = true;
    bool visible = false;
    bool showLua = false;
    int focusFrames = 0;
    int zonesMade = 0;
    std::vector<std::string> steps; // KHY_EDITOR_WIRES_STEP: zones, wire, fire, lua, save
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
    std::optional<std::vector<Wire>> before; // a change is going on: the wires as they were, for its undo step
    std::string label;
};

WiresViewState& EditorModule::wiresView() const {
    if (!m_wiresView) m_wiresView = std::make_shared<WiresViewState>();
    return *m_wiresView;
}

bool EditorModule::wiresDirty() const { return m_wiresView && m_wiresView->dirty; }

void EditorModule::showWires() {
    openView(Workspace::Scene);
    m_showWires = true;
    wiresView().focusFrames = 30;
    focusWindow(kWires);
}

void EditorModule::wiresTouch(const char* label) {
    WiresViewState& v = wiresView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || v.before) return;
    v.before = scripts->wires().bus().wires().wires;
    v.label = label;
}

void EditorModule::wiresFlush() {
    WiresViewState& v = wiresView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !v.before) return;
    const auto put = [this](std::vector<Wire> wires) {
        return [this, wires = std::move(wires)] {
            auto* now = m_app->getModule<ScriptModule>();
            if (!now) return;
            now->wires().bus().edit().wires = wires;
            wiresView().dirty = true;
        };
    };
    std::vector<Wire> before = std::move(*v.before);
    v.before.reset();
    m_undo.push({ v.label, put(std::move(before)), put(scripts->wires().bus().wires().wires) });
}

bool EditorModule::saveWires(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        if (message) *message = "Wires not saved: this game runs no scripts.";
        return false;
    }
    // The wires go into the scene file (editor_placed.json) with the placed models.
    const WireSet& w = scripts->wires().bus().wires();
    scripts->setSceneWires(w.wires);
    std::string where, why;
    const bool ok = scripts->savePlacedOverrides(&where, &why);
    const std::string msg = ok ? "Saved " + std::to_string(w.wires.size()) + " wire(s) to " + where : "Wires not saved: " + why;
    if (ok) wiresView().dirty = false;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

namespace {

// A combo of names; returns whether the pick changed. `value` may name something that is not in the list (a thing
// that is gone): it is shown and kept until another is picked.
bool nameCombo(const char* label, std::string& value, const std::vector<std::string>& names, const char* tip) {
    bool changed = false;
    ui::fillNext();
    if (gui::beginCombo(label, value.empty() ? "(pick)" : value.c_str())) {
        for (const std::string& n : names)
            if (gui::selectable(n.c_str(), n == value)) {
                value = n;
                changed = true;
            }
        gui::endCombo();
    }
    ui::tip(tip);
    return changed;
}

} // namespace

// KHY_EDITOR_WIRES_STEP=zones,wire,win,fire,lua,save: one every 90 frames once the game's scripts are up. `zones` makes two
// zones called "button" and "door" (a picture needs things to wire), `wire` joins button.onEnter to door.enable.
void EditorModule::wiresStep(WiresViewState& v, ScriptModule& scripts) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_WIRES_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) v.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (v.stepNext >= v.steps.size() || m_openFrames < 3 || ++v.stepWait < 90) return;
    v.stepWait = 0;
    const std::string s = v.steps[v.stepNext++];
    WireBus& bus = scripts.wires().bus();
    if (s == "zones") {
        const char* names[] = { "button", "door" };
        for (int i = 0; i < 2; ++i) {
            ZoneDesc d;
            d.shape = ZoneDesc::Shape::Box;
            d.name = names[i];
            d.position = m_app->camera().target + glm::vec3(i == 0 ? -4.0f : 4.0f, 1.0f, 0.0f);
            d.size = glm::vec3(2.0f, 2.0f, 2.0f);
            scripts.zones().addEditorZone(d);
        }
    } else if (s == "wire") {
        Wire w;
        w.from = "button";
        w.output = "onEnter";
        w.to = "door";
        w.input = "disable";
        w.delay = 0.5f;
        wiresTouch("Add wire");
        bus.edit().wires.push_back(w);
        v.picked = int(bus.wires().wires.size()) - 1;
        v.dirty = true;
    } else if (s == "win") {
        Wire w; // the end of the level: sent to "game" (a picture of the Dependencies window needs a goal)
        w.from = "door";
        w.output = "onEnter";
        w.to = "game";
        w.input = "win";
        wiresTouch("Add wire");
        bus.edit().wires.push_back(w);
        v.dirty = true;
    } else if (s == "fire") {
        bus.fire("button", "onEnter");
    } else if (s == "lua") {
        v.showLua = true;
    } else if (s == "save") {
        saveWires();
    } else {
        log::get(name())->warn("KHY_EDITOR_WIRES_STEP: unknown step '{}' (zones, wire, win, fire, lua, save)", s);
    }
}

void EditorModule::wiresPanel() {
    WiresViewState& v = wiresView();
    if (v.before && !gui::isAnyItemActive()) wiresFlush(); // the drag or the typing is over
    if (v.focusFrames > 0 && m_showWires) {
        --v.focusFrames;
        focusWindow(kWires);
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (scripts && m_showWires) wiresStep(v, *scripts);
    if (!m_showWires) {
        v.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Hierarchy2).s) + "  Wires" + kWires;
    v.visible = gui::begin(title.c_str(), &m_showWires);
    if (!v.visible) {
        gui::end();
        return;
    }
    if (!scripts) {
        gui::textDisabled("This game runs no scripts, so it has no wires.");
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    WireBus& bus = scripts->wires().bus();
    WireSet& set = bus.edit();
    const std::vector<std::string> things = bus.thingNames();
    if (v.picked >= int(set.wires.size())) v.picked = int(set.wires.size()) - 1;

    ui::beginSplit("##wiresSplit", 22.0f, 0.5f);
    gui::beginChild("##wireslist", glm::vec2(0.0f, 0.0f));
    ui::toggle(tb::Hierarchy2, "Draw##wires", &v.draw, "Draw", "Draws a line in the scene view from each wire's thing to the thing it drives: dim when idle, bright when it just sent.");
    ui::sameLineIfFits(fs * 6.0f);
    if (ui::button(tb::Plus, "Wire##add", "Adds a wire: pick the thing and output, then the thing and input it drives.")) {
        Wire w;
        if (!things.empty()) {
            w.from = things.front();
            if (const WireThing* t = bus.thing(w.from); t && !t->outputs.empty()) w.output = t->outputs.front();
        }
        wiresTouch("Add wire");
        set.wires.push_back(w);
        v.picked = int(set.wires.size()) - 1;
        v.dirty = true;
    }
    ui::sameLineIfFits(fs * 6.0f);
    gui::beginDisabled(!v.dirty);
    if (ui::button(tb::DeviceFloppy, "Save##wires", "Writes the wires into the scene file (editor_placed.json) with the placed models.")) saveWires();
    gui::endDisabled();
    ui::sameLineIfFits(fs * 5.0f);
    ui::toggle(tb::Code, "Lua##wires", &v.showLua, "Show Lua", "Shows the Lua these wires mean, to read or paste into a script.");
    if (!set.wires.empty() && gui::beginTable("##wires", 5, gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp, glm::vec2(0.0f, v.showLua ? gui::contentRegionAvail().y * 0.55f : gui::contentRegionAvail().y))) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("From", gui::TableColumnFlags::WidthStretch, 2.0f);
        gui::tableSetupColumn("To", gui::TableColumnFlags::WidthStretch, 2.0f);
        gui::tableSetupColumn("Delay", gui::TableColumnFlags::WidthStretch, 0.7f);
        gui::tableSetupColumn("Sent", gui::TableColumnFlags::WidthStretch, 0.6f);
        gui::tableSetupColumn("", gui::TableColumnFlags::WidthFixed, fs * 1.5f);
        gui::tableHeadersRow();
        for (int i = 0; i < int(set.wires.size()); ++i) {
            const Wire& w = set.wires[size_t(i)];
            gui::tableNextRow();
            gui::pushId(i);
            gui::tableSetColumnIndex(0);
            const bool missing = !bus.thing(w.from) || !bus.thing(w.to);
            const std::string row = (w.from.empty() ? "?" : w.from) + "." + (w.output.empty() ? "?" : w.output);
            if (ui::selectable(tb::Hierarchy2, (row + "##row").c_str(), i == v.picked, missing ? "One of its things does not exist (yet): the wire waits." : "Pick it to edit it."))
                v.picked = i;
            gui::tableSetColumnIndex(1);
            if (missing) gui::pushStyleColor(gui::StyleColor::Text, ui::colour(ui::Colour::Warn));
            gui::text("%s.%s", w.to.empty() ? "?" : w.to.c_str(), w.input.empty() ? "?" : w.input.c_str());
            if (missing) gui::popStyleColor();
            gui::tableSetColumnIndex(2);
            gui::text("%.2f s%s", double(w.delay), w.once ? " once" : "");
            gui::tableSetColumnIndex(3);
            gui::text("%llu", static_cast<unsigned long long>(bus.sent(size_t(i))));
            gui::popId();
        }
        gui::endTable();
    }
    if (v.showLua) {
        gui::beginChild("##wireslua", glm::vec2(0.0f, 0.0f), gui::ChildFlags::Borders);
        const std::string lua = set.toLua();
        gui::pushTextWrapPos(0.0f);
        gui::textUnformatted(lua.empty() ? "-- no wires" : lua.c_str());
        gui::popTextWrapPos();
        gui::endChild();
    }
    gui::endChild();
    ui::splitNext();
    gui::beginChild("##wirespage", glm::vec2(0.0f, 0.0f));
    if (v.picked < 0 || v.picked >= int(set.wires.size())) {
        if (set.wires.empty())
            ui::emptyState(tb::Hierarchy2, "No wire yet", "A wire joins what one thing fires to what another does. Wire adds one.");
        else
            ui::hint("Pick a wire in the list to edit it.");
        const std::string thingCount = std::to_string(things.size()) + (things.size() == 1 ? " thing" : " things");
        if (ui::section(tb::RulerMeasure, "Things", true, "What can fire or be driven. A named zone is a thing already (onEnter, onLeave; enable, disable); a script makes more with wire.thing{...}.", thingCount.c_str())) {
            if (things.empty()) gui::textDisabled("None yet.");
            for (const std::string& n : things) gui::bulletText("%s", n.c_str());
            ui::endSection();
        }
    } else {
        Wire w = set.wires[size_t(v.picked)];
        bool changed = false;
        // G696: every row comes from the wire's description (parts::wireKind): its label, tip, range, unit, step and section.
        // The four names are picked from what the running game offers (WireBus): its things, and the chosen thing's outputs
        // or inputs.
        std::vector<std::string> ends; // the outputs or inputs of the thing as picked so far (a thing picked just now offers its own)
        const auto namesFor = [&](const std::string& field) -> const std::vector<std::string>* {
            if (field == "from" || field == "to") return &things;
            if (field != "output" && field != "input") return nullptr;
            const WireThing* t = bus.thing(field == "output" ? w.from : w.to);
            ends = !t ? std::vector<std::string>() : field == "output" ? t->outputs : t->inputs;
            return &ends;
        };
        const auto rows = [&](const char* group, const char* propsId) {
            if (!ui::beginProps(propsId)) return;
            for (const parts::FieldDesc& f : parts::wireKind().fields) {
                if (f.group != group) continue;
                ui::prop(f.label.c_str(), f.tip.c_str());
                const std::string id = "##w" + f.name;
                if (const std::vector<std::string>* names = namesFor(f.name)) {
                    std::string word = std::get<std::string>(parts::wireValue(w, f.name));
                    if (nameCombo(id.c_str(), word, *names, f.tip.c_str())) changed |= parts::setWireValue(w, f.name, word);
                } else {
                    parts::Value value = parts::wireValue(w, f.name);
                    if (drawDescribedValue(f, value, "w" + f.name)) changed |= parts::setWireValue(w, f.name, value);
                }
            }
            ui::endProps();
        };
        if (ui::section(tb::Hierarchy2, "When", true, "What fires.")) {
            rows("When", "##wFrom");
            ui::endSection();
        }
        if (ui::section(tb::ArrowRight, "Send", true, "What is driven.")) {
            rows("Send", "##wTo");
            ui::endSection();
        }
        if (changed) {
            wiresTouch("Change wire");
            set.wires[size_t(v.picked)] = w;
            v.dirty = true;
        }
        gui::spacing();
        // G93: greyed, with the reason, until the wire can do something (both things exist and it names an output and an input).
        const char* cannot = w.from.empty() || w.output.empty() ? "Greyed: pick the thing that fires and its output under When first."
                             : w.to.empty() || w.input.empty()   ? "Greyed: pick the thing it drives and its input under Send first."
                             : !bus.thing(w.from)                ? "Greyed: the thing that fires does not exist (yet): start the game or make it, then try again."
                             : !bus.thing(w.to)                  ? "Greyed: the thing it drives does not exist (yet): start the game or make it, then try again."
                                                                 : nullptr;
        gui::beginDisabled(cannot != nullptr);
        if (ui::button(tb::PlayerPlay, "Test fire##w", cannot ? cannot : "Fires this wire's output now, as if the thing had: what is wired to it runs.")) bus.fire(w.from, w.output, w.arg);
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::Trash, "Delete##w", "Takes this wire away (saved gone with Save).")) {
            wiresTouch("Delete wire");
            set.wires.erase(set.wires.begin() + v.picked);
            v.picked = std::min(v.picked, int(set.wires.size()) - 1);
            v.dirty = true;
        }
    }
    gui::endChild();
    ui::endSplit();
    gui::end();
}

// Each wire as a line between the places of its two things, with an arrow head at the end that is driven.
void EditorModule::wiresOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_wiresView || !m_showWires || !m_wiresView->visible || !m_wiresView->draw) return;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    const WireBus& bus = scripts->wires().bus();
    const auto& wires = bus.wires().wires;
    for (size_t i = 0; i < wires.size(); ++i) {
        const WireThing* a = bus.thing(wires[i].from);
        const WireThing* b = bus.thing(wires[i].to);
        if (!a || !b || !a->hasPosition || !b->hasPosition) continue;
        const bool picked = int(i) == m_wiresView->picked;
        const bool recent = bus.lastSent(i) >= 0.0 && bus.now() - bus.lastSent(i) < 1.0;
        const uint32_t col = ui::colour(recent ? ui::Colour::Good : ui::Colour::Info, picked || recent ? 1.0f : 0.55f);
        const glm::vec3 up(0.0f, 0.4f, 0.0f);
        glm::vec2 pa, pb;
        if (!editor::projectSegment(viewProj, rect, a->position + up, b->position + up, pa, pb)) continue;
        dl.addLine(glm::vec2(pa.x, pa.y), glm::vec2(pb.x, pb.y), col, picked ? 3.0f : 2.0f);
        const glm::vec2 d = pb - pa;
        const float len = std::sqrt(d.x * d.x + d.y * d.y);
        if (len > 8.0f) {
            const glm::vec2 n = d / len, side(-n.y, n.x);
            const glm::vec2 tip = pb, back = pb - n * 12.0f;
            dl.addTriangleFilled(glm::vec2(tip.x, tip.y), glm::vec2(back.x + side.x * 5.0f, back.y + side.y * 5.0f), glm::vec2(back.x - side.x * 5.0f, back.y - side.y * 5.0f), col);
        }
        const glm::vec2 mid = (pa + pb) * 0.5f;
        const std::string label = wires[i].output + " > " + wires[i].input;
        dl.addText(glm::vec2(mid.x + 4.0f, mid.y - 14.0f), col, label.c_str());
    }
}

} // namespace khy
