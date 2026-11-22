// The editor's Things panel (tasks 99-101, docs/EDITOR.md "The Things panel", docs/PARTS.md): every thing and its parts
// (kke/Parts.h). The inspector is generic: each field is drawn from its kind's description (type, range, unit, tooltip),
// so a new kind of part, even one a script registers, has an inspector with no editor code. Also: find things by their
// parts, add and remove parts while the game runs, save to things.json, and see how big the thing is on the network.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/PartSync.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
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
    Value editStart;         // a field's value when a drag began (one undo step per drag)
    std::vector<std::string> steps; // KKE_EDITOR_THINGS_STEP: demo, next, save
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
    const bool ok = scripts->things().save(file, &why);
    const std::string msg = ok ? "Saved " + std::to_string(scripts->things().store().size()) + " thing(s) to " + file : "Things not saved: " + why;
    if (ok) thingsView().dirty = false;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

namespace {

// One field drawn from its description. Returns true when the value changed this frame.
bool drawField(const FieldDesc& f, Value& v, const std::string& id) {
    const float fs = ImGui::GetFontSize();
    const std::string label = f.name + "##" + id;
    const std::string fmtUnit = f.unit.empty() ? "%.3f" : "%.3f " + f.unit;
    bool changed = false;
    const bool ranged = f.max > f.min;
    ImGui::SetNextItemWidth(fs * 12.0f);
    switch (f.type) {
    case FieldType::Bool: {
        bool b = std::get<bool>(v);
        if (ImGui::Checkbox(label.c_str(), &b)) {
            v = b;
            changed = true;
        }
        break;
    }
    case FieldType::Int: {
        int n = int(std::get<int64_t>(v));
        if (ImGui::DragInt(label.c_str(), &n, 1.0f, ranged ? int(f.min) : 0, ranged ? int(f.max) : 0)) {
            v = int64_t(n);
            changed = true;
        }
        break;
    }
    case FieldType::Float: {
        float x = float(std::get<double>(v));
        const float speed = ranged ? float((f.max - f.min) / 400.0) : 0.05f;
        if (ImGui::DragFloat(label.c_str(), &x, speed, ranged ? float(f.min) : 0.0f, ranged ? float(f.max) : 0.0f, fmtUnit.c_str())) {
            v = double(x);
            changed = true;
        }
        break;
    }
    case FieldType::String: {
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s", std::get<std::string>(v).c_str());
        if (ImGui::InputText(label.c_str(), buf, sizeof buf)) {
            v = std::string(buf);
            changed = true;
        }
        break;
    }
    case FieldType::Vec3: {
        glm::vec3 g = std::get<glm::vec3>(v);
        ImGui::SetNextItemWidth(fs * 18.0f);
        if (ImGui::DragFloat3(label.c_str(), &g.x, ranged ? float((f.max - f.min) / 400.0) : 0.05f, ranged ? float(f.min) : 0.0f, ranged ? float(f.max) : 0.0f, "%.2f")) {
            v = g;
            changed = true;
        }
        break;
    }
    case FieldType::Colour: {
        glm::vec3 g = std::get<glm::vec3>(v);
        if (ImGui::ColorEdit3(label.c_str(), &g.x, ImGuiColorEditFlags_Float)) {
            v = g;
            changed = true;
        }
        break;
    }
    default: {
        const std::string cur = std::get<std::string>(v);
        if (ImGui::BeginCombo(label.c_str(), cur.c_str())) {
            for (const std::string& o : f.options)
                if (ImGui::Selectable(o.c_str(), o == cur)) {
                    v = o;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        break;
    }
    }
    ui::tip(f.tip.empty() ? f.name.c_str() : (f.tip + (ranged ? " (" + std::to_string(f.min).substr(0, std::to_string(f.min).find('.') + 3) + " to " + std::to_string(f.max).substr(0, std::to_string(f.max).find('.') + 3) + ")" : "")).c_str());
    return changed;
}

} // namespace

// KKE_EDITOR_THINGS_STEP=demo,next,save: one every 60 frames once the game's scripts are up. `demo` makes a door (transform,
// zone, state), a lamp (transform, light) and a barrel (transform, model, body) and picks the door.
void EditorModule::thingsStep(ThingsViewState& v, ScriptModule& scripts) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_THINGS_STEP")) {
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
        log::get(name())->warn("KKE_EDITOR_THINGS_STEP: unknown step '{}' (demo, next, save)", s);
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
    const std::string title = std::string(ui::utf8(nf::CodSymbolMisc).s) + "  Things" + kThings;
    v.visible = ImGui::Begin(title.c_str(), &m_showThings);
    if (!v.visible) {
        ImGui::End();
        return;
    }
    if (!scripts) {
        ImGui::TextDisabled("This game runs no scripts, so it has no things.");
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    parts::Store& store = scripts->things().store();
    if (v.picked && !store.get(v.picked)) v.picked = 0;
    // A structural edit (a thing or a part added or removed) is one undo step: the whole store before and after.
    auto structural = [&](const char* label, auto&& change) {
        const std::string before = store.toJson();
        change();
        const std::string after = store.toJson();
        v.dirty = true;
        m_undo.push({ label, [this, before] { auto* sc = m_app->getModule<ScriptModule>(); if (sc) { sc->things().store().fromJson(before); thingsView().dirty = true; } },
                      [this, after] { auto* sc = m_app->getModule<ScriptModule>(); if (sc) { sc->things().store().fromJson(after); thingsView().dirty = true; } } });
    };

    ImGui::BeginChild("##thingslist", ImVec2(std::max(fs * 22.0f, ImGui::GetContentRegionAvail().x * 0.4f), 0.0f));
    if (ui::button(nf::CodAdd, "Thing##add", "A new empty thing: add parts to it.")) structural("New thing", [&] { v.picked = store.create("thing " + std::to_string(store.size() + 1)); });
    ImGui::SameLine();
    ImGui::BeginDisabled(!v.dirty);
    if (ui::button(nf::CodSave, "Save##things", "Writes every thing and part to <game>/scripts/things.json (Ctrl+S too).")) saveThings();
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##thingsquery", "find by parts: model light ...", v.query, sizeof v.query);
    ui::tip("Only things that have all of these parts (space separated kinds).");
    std::vector<std::string> wanted;
    {
        std::istringstream is(v.query);
        for (std::string w; is >> w;) wanted.push_back(w);
    }
    const std::vector<ThingId> shown = store.with(wanted);
    if (ImGui::BeginTable("##things", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0.0f, ImGui::GetContentRegionAvail().y - fs * 1.6f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Thing", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("Parts", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Id", ImGuiTableColumnFlags_WidthStretch, 0.5f);
        ImGui::TableHeadersRow();
        for (ThingId id : shown) {
            const parts::Thing* t = store.get(id);
            ImGui::TableNextRow();
            ImGui::PushID(int(id));
            ImGui::TableSetColumnIndex(0);
            if (ui::selectable(nf::CodSymbolMisc, ((t->name.empty() ? "thing" : t->name) + "##row").c_str(), id == v.picked, "Pick it to see and edit its parts.")) v.picked = id;
            ImGui::TableSetColumnIndex(1);
            std::string kinds;
            for (const parts::Part& p : t->parts) kinds += (kinds.empty() ? "" : ", ") + p.kind;
            ImGui::TextUnformatted(kinds.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", id);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("%zu thing(s), full sync %zu bytes", store.size(), parts::fullSyncBytes(store));
    ui::tip("What one message to a new player costs for every thing (docs/PARTS.md \"Online\"). Moving things cost a few bytes each.");
    ImGui::EndChild();
    ImGui::SameLine();

    ImGui::BeginChild("##thingspage", ImVec2(0.0f, 0.0f));
    const parts::Thing* cur = store.get(v.picked);
    if (!cur) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Pick a thing. A thing is a name and parts: a model, a light, a trigger area, a body, some script state. Each part is edited from its description, and scripts add their own kinds with thing.register.");
        ImGui::PopTextWrapPos();
    } else {
        const ThingId id = cur->id;
        ui::heading(nf::CodSymbolMisc, cur->name.empty() ? "thing" : cur->name.c_str());
        char nm[64];
        std::snprintf(nm, sizeof nm, "%s", cur->name.c_str());
        ImGui::SetNextItemWidth(fs * 12.0f);
        if (ImGui::InputText("Name##thing", nm, sizeof nm)) {
            store.rename(id, nm);
            v.dirty = true;
        }
        ui::tip("What thing.find looks for; a zone part is a wire thing with this name (docs/WIRES.md).");
        const std::vector<parts::Part> partsNow = cur->parts; // the edits below may change the thing
        std::string removeKind;
        for (const parts::Part& part : partsNow) {
            const parts::KindDesc* k = store.kind(part.kind);
            if (!k) continue;
            ImGui::PushID(part.kind.c_str());
            const bool open = ImGui::CollapsingHeader((part.kind + "##part").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
            ui::tip(k->tip.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - fs * 1.2f);
            if (ui::iconButton(nf::CodTrash, "##removepart", "Take this part off the thing (undo puts it back).")) removeKind = part.kind;
            if (open) {
                for (const FieldDesc& f : k->fields) {
                    Value value = part.values.at(f.name);
                    const std::string fid = part.kind + "." + f.name;
                    const bool changed = drawField(f, value, fid);
                    if (ImGui::IsItemActivated()) v.editStart = part.values.at(f.name);
                    if (changed) {
                        store.setField(id, part.kind, f.name, value);
                        v.dirty = true;
                    }
                    if (ImGui::IsItemDeactivatedAfterEdit()) {
                        const Value before = v.editStart, after = store.get(id)->find(part.kind)->values.at(f.name);
                        const std::string kind = part.kind, field = f.name;
                        m_undo.push({ "Edit " + kind + "." + field, [this, id, kind, field, before] { if (auto* sc = m_app->getModule<ScriptModule>()) sc->things().store().setField(id, kind, field, before); thingsView().dirty = true; },
                                      [this, id, kind, field, after] { if (auto* sc = m_app->getModule<ScriptModule>()) sc->things().store().setField(id, kind, field, after); thingsView().dirty = true; } });
                    }
                }
                if (k->open) { // script state: whatever fields it has, numbers and words and yes/no
                    for (const auto& [fname, fv] : part.values) {
                        if (k->find(fname) >= 0) continue;
                        ImGui::PushID(fname.c_str());
                        FieldDesc d;
                        d.name = fname;
                        d.type = std::holds_alternative<bool>(fv) ? FieldType::Bool : std::holds_alternative<std::string>(fv) ? FieldType::String : std::holds_alternative<glm::vec3>(fv) ? FieldType::Vec3 : FieldType::Float;
                        Value value = fv;
                        if (std::holds_alternative<int64_t>(value)) value = double(std::get<int64_t>(value));
                        if (drawField(d, value, part.kind + "." + fname)) {
                            store.setField(id, part.kind, fname, value);
                            v.dirty = true;
                        }
                        ImGui::PopID();
                    }
                    ImGui::SetNextItemWidth(fs * 8.0f);
                    ImGui::InputTextWithHint("##openname", "new field", v.openName, sizeof v.openName);
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(fs * 6.0f);
                    ImGui::DragFloat("##openvalue", &v.openValue, 0.1f);
                    ImGui::SameLine();
                    if (ui::button(nf::CodAdd, "Add##open", "Adds a number field to this state.") && v.openName[0]) {
                        store.setField(id, part.kind, v.openName, double(v.openValue));
                        v.openName[0] = 0;
                        v.dirty = true;
                    }
                }
            }
            ImGui::PopID();
        }
        if (!removeKind.empty()) structural("Remove part", [&] { store.removePart(id, removeKind); });
        ImGui::Spacing();
        ImGui::SetNextItemWidth(fs * 10.0f);
        if (ImGui::BeginCombo("##addpart", "Add a part...")) {
            for (const std::string& kn : store.kindNames())
                if (!store.hasPart(id, kn) && ImGui::Selectable(kn.c_str())) structural("Add part", [&] { store.addPart(id, kn); });
            ImGui::EndCombo();
        }
        ui::tip("Adds a part of this kind with its default values. Scripts do the same with thing.add.");
        ImGui::SameLine();
        if (ui::button(nf::CodTrash, "Delete thing##t", "Removes the thing and everything its parts made (undo brings it back).")) structural("Delete thing", [&] { store.destroy(id); v.picked = 0; });
        // How big it is online.
        parts::Store one = store;
        one.onChange = nullptr;
        for (ThingId other : one.ids())
            if (other != id) one.destroy(other);
        ImGui::TextDisabled("Online: %zu bytes first time (docs/PARTS.md)", parts::fullSyncBytes(one));
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace kke
