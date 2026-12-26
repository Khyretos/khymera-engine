// The editor's Things panel (tasks 99-101, docs/EDITOR.md "The Things panel", docs/PARTS.md): every thing and its parts
// (khy/Parts.h). The inspector is generic: each field is drawn from its kind's description (type, range, unit, tooltip),
// so a new kind of part, even one a script registers, has an inspector with no editor code. Also: find things by their
// parts, add and remove parts while the game runs, save to things.json, and see how big the thing is on the network.
#include "khy/modules/EditorModule.h"
#include "khy/Text.h"

#include "EditorFieldRow.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/PartSync.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;
using parts::FieldDesc;
using parts::FieldType;
using parts::ThingId;
using parts::Value;

struct ThingsViewState {
    ThingId picked = 0;
    bool dirty = false;
    bool visible = false;
    int focusFrames = 0;
    char query[96] = "";
    char newName[64] = "";
    char openName[48] = "";
    float openValue = 0.0f;
    std::string storeBefore; // every thing as it was when a name or an open field's edit began
    Value editStart;         // a field's value when a drag began (one undo step per drag)
    std::vector<std::string> steps; // KHY_EDITOR_THINGS_STEP: demo, next, save
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

ThingsViewState& EditorModule::thingsView() const {
    if (!m_thingsView) m_thingsView = std::make_shared<ThingsViewState>();
    return *m_thingsView;
}

bool EditorModule::thingsDirty() const { return m_thingsView && m_thingsView->dirty; }

void EditorModule::showThings() {
    openView(Workspace::Scene);
    m_showThings = true;
    thingsView().focusFrames = 30;
    focusWindow(kThings);
}

bool EditorModule::saveThings(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        if (message) *message = "Things not saved: this game runs no scripts.";
        return false;
    }
    const std::string file = scripts->scriptsDir() + "/things.json";
    std::string why;
    const bool ok = scripts->saveThings(&why);
    const std::string msg = ok ? "Saved " + std::to_string(scripts->things().store().size()) + " thing(s) to " + file : "Things not saved: " + why;
    if (ok) thingsView().dirty = false;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

// A field's value drawn from its description (EditorFieldRow.h: the Zones panel draws its rows with it too).
bool drawDescribedValue(const FieldDesc& f, Value& v, const std::string& id) {
    const std::string label = "##" + id;
    // As many decimals as the drag step moves (a described step of 0.5 deg shows "12.5 deg"); 3 when no step is given.
    const char* digits = f.step >= 1.0 ? "%.0f" : f.step >= 0.1 ? "%.1f" : f.step >= 0.01 ? "%.2f" : "%.3f";
    const std::string fmtUnit = f.unit.empty() ? std::string(digits) : std::string(digits) + " " + f.unit;
    bool changed = false;
    const bool ranged = f.max > f.min;
    gui::setNextItemWidth(-FLT_MIN);
    switch (f.type) {
    case FieldType::Bool: {
        bool b = std::get<bool>(v);
        if (gui::checkbox(label.c_str(), &b)) {
            v = b;
            changed = true;
        }
        break;
    }
    case FieldType::Int: {
        int n = int(std::get<int64_t>(v));
        if (gui::dragInt(label.c_str(), &n, f.step > 0.0 ? float(f.step) : 1.0f, ranged ? int(f.min) : 0, ranged ? int(f.max) : 0)) {
            v = int64_t(n);
            changed = true;
        }
        break;
    }
    case FieldType::Float: {
        float x = float(std::get<double>(v));
        const float speed = f.step > 0.0 ? float(f.step) : ranged ? float((f.max - f.min) / 400.0) : 0.05f;
        if (gui::dragFloat(label.c_str(), &x, speed, ranged ? float(f.min) : 0.0f, ranged ? float(f.max) : 0.0f, fmtUnit.c_str())) {
            v = double(x);
            changed = true;
        }
        break;
    }
    case FieldType::String: {
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s", std::get<std::string>(v).c_str());
        if (gui::inputText(label.c_str(), buf, sizeof buf)) {
            v = std::string(buf);
            changed = true;
        }
        break;
    }
    case FieldType::Vec3: {
        glm::vec3 g = std::get<glm::vec3>(v);
        const float speed = f.step > 0.0 ? float(f.step) : ranged ? float((f.max - f.min) / 400.0) : 0.05f;
        // A described step gives the decimals and unit ("0.50 m"); none: two decimals, as the Things panel always showed.
        if (gui::dragFloat3(label.c_str(), &g.x, speed, ranged ? float(f.min) : 0.0f, ranged ? float(f.max) : 0.0f, f.step > 0.0 ? fmtUnit.c_str() : "%.2f")) {
            v = g;
            changed = true;
        }
        break;
    }
    case FieldType::Colour: {
        glm::vec3 g = std::get<glm::vec3>(v);
        if (ui::colourEdit3(label.c_str(), &g.x)) {
            v = g;
            changed = true;
        }
        break;
    }
    default: {
        const std::string cur = std::get<std::string>(v);
        if (gui::beginCombo(label.c_str(), cur.c_str())) {
            for (const std::string& o : f.options)
                if (gui::selectable(o.c_str(), o == cur)) {
                    v = o;
                    changed = true;
                }
            gui::endCombo();
        }
        break;
    }
    }
    ui::tip(f.tip.empty() ? f.name.c_str() : (f.tip + (ranged ? " (" + khy::floatText(f.min).substr(0, khy::floatText(f.min).find('.') + 3) + " to " + khy::floatText(f.max).substr(0, khy::floatText(f.max).find('.') + 3) + ")" : "")).c_str());
    return changed;
}

bool drawDescribedField(const FieldDesc& f, Value& v, const std::string& id) {
    // Rule 6: the name leads in a column of its own (a third of the width, as ui::beginProps), the value fills the rest.
    const float fs = gui::fontSize();
    const float labelW = std::clamp(gui::contentRegionAvail().x * 0.33f, fs * 6.0f, fs * 12.0f);
    gui::alignTextToFramePadding();
    gui::textUnformatted((f.label.empty() ? f.name : f.label).c_str());
    gui::sameLine(labelW);
    return drawDescribedValue(f, v, id);
}

// KHY_EDITOR_THINGS_STEP=demo,next,save: one every 60 frames once the game's scripts are up. `demo` makes a door (transform,
// zone, state), a lamp (transform, light) and a barrel (transform, model, body) and picks the door.
void EditorModule::thingsStep(ThingsViewState& v, ScriptModule& scripts) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_THINGS_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) v.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (v.stepNext >= v.steps.size() || m_openFrames < 3 || ++v.stepWait < 60) return;
    v.stepWait = 0;
    const std::string s = v.steps[v.stepNext++];
    parts::Store& st = scripts.things().store();
    if (s == "demo") {
        const glm::vec3 at = m_app->camera().target;
        const ThingId door = st.create("door");
        st.addPart(door, "transform", { { "pos", at + glm::vec3(0, 1, 4) } });
        st.addPart(door, "zone", { { "size", glm::vec3(2, 2, 2) }, { "who", std::string("player") } });
        st.addPart(door, "state", { { "line", std::string("Locked. We need a key.") }, { "locked", true } });
        const ThingId lamp = st.create("lamp");
        st.addPart(lamp, "transform", { { "pos", at + glm::vec3(-3, 2.5f, 0) } });
        st.addPart(lamp, "light", { { "intensity", 3.0 }, { "range", 9.0 } });
        const ThingId barrel = st.create("barrel");
        st.addPart(barrel, "transform", { { "pos", at + glm::vec3(3, 0, 1) }, { "yaw", 30.0 } });
        st.addPart(barrel, "body", { { "shape", std::string("capsule") }, { "mass", 40.0 } });
        v.picked = door;
        v.dirty = true;
    } else if (s == "next") {
        const auto ids = st.ids();
        auto it = std::upper_bound(ids.begin(), ids.end(), v.picked);
        if (!ids.empty()) v.picked = it == ids.end() ? ids.front() : *it;
    } else if (s == "save") {
        saveThings();
    } else {
        log::get(name())->warn("KHY_EDITOR_THINGS_STEP: unknown step '{}' (demo, next, save)", s);
    }
}

void EditorModule::thingsPanel() {
    ThingsViewState& v = thingsView();
    if (v.focusFrames > 0 && m_showThings) {
        --v.focusFrames;
        focusWindow(kThings);
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (scripts && m_showThings) thingsStep(v, *scripts);
    if (!m_showThings) {
        v.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Box).s) + "  Things" + kThings;
    v.visible = gui::begin(title.c_str(), &m_showThings);
    if (!v.visible) {
        gui::end();
        return;
    }
    if (!scripts) {
        gui::textDisabled("This game runs no scripts, so it has no things.");
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    parts::Store& store = scripts->things().store();
    if (v.picked && !store.get(v.picked)) v.picked = 0;
    // A structural edit (a thing or a part added or removed) is one undo step: the whole store before and after.
    auto step = [&](const std::string& label, const std::string& before) {
        const std::string after = store.toJson();
        if (after == before) return;
        v.dirty = true;
        m_undo.push({ label, [this, before] { auto* sc = m_app->getModule<ScriptModule>(); if (sc) { if (!sc->things().store().fromJson(before)) m_status = "Undo could not put the things back."; thingsView().dirty = true; } },
                      [this, after] { auto* sc = m_app->getModule<ScriptModule>(); if (sc) { if (!sc->things().store().fromJson(after)) m_status = "Redo could not put the things back."; thingsView().dirty = true; } } });
    };
    auto structural = [&](const char* label, auto&& change) {
        const std::string before = store.toJson();
        change();
        step(label, before);
    };

    ui::beginSplit("##thingsSplit", 22.0f, 0.4f);
    gui::beginChild("##thingslist", glm::vec2(0.0f, 0.0f));
    if (ui::button(tb::Plus, "Thing##add", "A new empty thing: add parts to it.")) structural("New thing", [&] { v.picked = store.create("thing " + std::to_string(store.size() + 1)); });
    ui::sameLineIfFits(fs * 6.0f);
    gui::beginDisabled(!v.dirty);
    if (ui::button(tb::DeviceFloppy, "Save##things", "Writes every thing and part to <game>/scripts/things.json (Ctrl+S too).")) saveThings();
    gui::endDisabled();
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##thingsquery", "find by parts: model light ...", v.query, sizeof v.query);
    ui::tip("Only things that have all of these parts (space separated kinds).");
    std::vector<std::string> wanted;
    {
        std::istringstream is(v.query);
        for (std::string w; is >> w;) wanted.push_back(w);
    }
    const std::vector<ThingId> shown = store.with(wanted);
    if (!shown.empty() && gui::beginTable("##things", 3, gui::TableFlags::RowBg | gui::TableFlags::ScrollY | gui::TableFlags::SizingStretchProp, glm::vec2(0.0f, gui::contentRegionAvail().y - fs * 1.6f))) {
        gui::tableSetupScrollFreeze(0, 1);
        gui::tableSetupColumn("Thing", gui::TableColumnFlags::WidthStretch, 2.0f);
        gui::tableSetupColumn("Parts", gui::TableColumnFlags::WidthStretch, 3.0f);
        gui::tableSetupColumn("Id", gui::TableColumnFlags::WidthStretch, 0.5f);
        gui::tableHeadersRow();
        for (ThingId id : shown) {
            const parts::Thing* t = store.get(id);
            gui::tableNextRow();
            gui::pushId(int(id));
            gui::tableSetColumnIndex(0);
            if (ui::selectable(tb::Category, ((t->name.empty() ? "thing" : t->name) + "##row").c_str(), id == v.picked, "Pick it to see and edit its parts.")) v.picked = id;
            gui::tableSetColumnIndex(1);
            std::string kinds;
            for (const parts::Part& p : t->parts) kinds += (kinds.empty() ? "" : ", ") + p.kind;
            gui::textUnformatted(kinds.c_str());
            gui::tableSetColumnIndex(2);
            gui::text("%u", id);
            gui::popId();
        }
        gui::endTable();
    }
    gui::textDisabled("%zu %s, full sync %zu bytes", store.size(), store.size() == 1 ? "thing" : "things", parts::fullSyncBytes(store));
    ui::tip("What one message to a new player costs for every thing (docs/PARTS.md \"Online\"). Moving things cost a few bytes each.");
    gui::endChild();
    ui::splitNext();

    gui::beginChild("##thingspage", glm::vec2(0.0f, 0.0f));
    const parts::Thing* cur = store.get(v.picked);
    if (!cur) {
        if (store.size() == 0)
            ui::emptyState(tb::Box, "No thing yet", "A thing is a name and parts: a model, a light, a trigger area, a body, some script state. Thing adds one; scripts add their own part kinds with thing.register.");
        else
            ui::hint("Pick a thing in the list to see and edit its parts.");
    } else {
        const ThingId id = cur->id;
        ui::heading(tb::Category, cur->name.empty() ? "thing" : cur->name.c_str());
        char nm[64];
        std::snprintf(nm, sizeof nm, "%s", cur->name.c_str());
        if (ui::beginProps("##thingName")) {
            ui::prop("Name", "What thing.find looks for; a zone part is a wire thing with this name (docs/WIRES.md).");
            if (gui::inputText("##thingname", nm, sizeof nm)) {
                if (store.rename(id, nm)) v.dirty = true; // false: the thing is gone
            }
            if (gui::isItemActivated()) v.storeBefore = store.toJson();
            if (gui::isItemDeactivatedAfterEdit()) step("Rename thing", v.storeBefore);
            ui::endProps();
        }
        const std::vector<parts::Part> partsNow = cur->parts; // the edits below may change the thing
        std::string removeKind;
        for (const parts::Part& part : partsNow) {
            const parts::KindDesc* k = store.kind(part.kind);
            if (!k) continue;
            gui::pushId(part.kind.c_str());
            const std::string fields = std::to_string(part.values.size()) + (part.values.size() == 1 ? " field" : " fields");
            if (ui::section(tb::Forms, part.kind.c_str(), true, k->tip.c_str(), fields.c_str())) {
                for (const FieldDesc& f : k->fields) {
                    Value value = part.values.at(f.name);
                    const std::string fid = part.kind + "." + f.name;
                    const bool changed = drawDescribedField(f, value, fid);
                    if (gui::isItemActivated()) v.editStart = part.values.at(f.name);
                    if (changed) {
                        store.setField(id, part.kind, f.name, value);
                        v.dirty = true;
                    }
                    if (gui::isItemDeactivatedAfterEdit()) {
                        const Value before = v.editStart, after = store.get(id)->find(part.kind)->values.at(f.name);
                        const std::string kind = part.kind, field = f.name;
                        m_undo.push({ "Edit " + kind + "." + field, [this, id, kind, field, before] { if (auto* sc = m_app->getModule<ScriptModule>()) sc->things().store().setField(id, kind, field, before); thingsView().dirty = true; },
                                      [this, id, kind, field, after] { if (auto* sc = m_app->getModule<ScriptModule>()) sc->things().store().setField(id, kind, field, after); thingsView().dirty = true; } });
                    }
                }
                if (k->open) { // script state: whatever fields it has, numbers and words and yes/no
                    for (const auto& [fname, fv] : part.values) {
                        if (k->find(fname) >= 0) continue;
                        gui::pushId(fname.c_str());
                        FieldDesc d;
                        d.name = fname;
                        d.type = std::holds_alternative<bool>(fv) ? FieldType::Bool : std::holds_alternative<std::string>(fv) ? FieldType::String : std::holds_alternative<glm::vec3>(fv) ? FieldType::Vec3 : FieldType::Float;
                        Value value = fv;
                        if (std::holds_alternative<int64_t>(value)) value = double(std::get<int64_t>(value));
                        const bool changed = drawDescribedField(d, value, part.kind + "." + fname);
                        if (gui::isItemActivated()) v.storeBefore = store.toJson(); // before this frame's change
                        if (changed) {
                            store.setField(id, part.kind, fname, value);
                            v.dirty = true;
                        }
                        if (gui::isItemDeactivatedAfterEdit()) step("Edit " + part.kind + "." + fname, v.storeBefore);
                        gui::popId();
                    }
                    gui::setNextItemWidth(fs * 8.0f);
                    gui::inputTextWithHint("##openname", "new field", v.openName, sizeof v.openName);
                    gui::sameLine();
                    gui::setNextItemWidth(fs * 6.0f);
                    gui::dragFloat("##openvalue", &v.openValue, 0.1f);
                    gui::sameLine();
                    if (ui::button(tb::Plus, "Add##open", "Adds a number field to this state.") && v.openName[0]) {
                        structural("Add field", [&] { store.setField(id, part.kind, v.openName, double(v.openValue)); });
                        v.openName[0] = 0;
                    }
                }
                if (ui::button(tb::Trash, ("Remove " + part.kind + "##removepart").c_str(), "Take this part off the thing (undo puts it back).")) removeKind = part.kind;
                ui::endSection();
            }
            gui::popId();
        }
        if (!removeKind.empty()) structural("Remove part", [&] { store.removePart(id, removeKind); });
        gui::spacing();
        ui::fillNext(fs * 11.0f);
        if (gui::beginCombo("##addpart", "Add a part...")) {
            for (const std::string& kn : store.kindNames())
                if (!store.hasPart(id, kn) && gui::selectable(kn.c_str())) structural("Add part", [&] { store.addPart(id, kn); });
            gui::endCombo();
        }
        ui::tip("Adds a part of this kind with its default values. Scripts do the same with thing.add.");
        gui::sameLine();
        if (ui::button(tb::Trash, "Delete thing##t", "Removes the thing and everything its parts made (undo brings it back).")) structural("Delete thing", [&] { store.destroy(id); v.picked = 0; });
        // How big it is online.
        parts::Store one = store;
        one.onChange = nullptr;
        for (ThingId other : one.ids())
            if (other != id) one.destroy(other);
        gui::textDisabled("Online: %zu bytes first time (docs/PARTS.md)", parts::fullSyncBytes(one));
    }
    gui::endChild();
    ui::endSplit();
    gui::end();
}

} // namespace khy
