// The editor's Effects tool (task 158-37, docs/EDITOR.md "The Effects panel"): a particle effect edited as data. Pick an
// effect (or make a new one, or a copy), then change its layers: a layer's kind, rate, speed, size, colours, curves,
// forces, trails and what it spawns when a particle dies. The fields come from kke/EffectFields.h, every edit is checked
// by the engine's own loader first (a wrong value is refused and named), the effect changes live everywhere it plays,
// Play shows it in the scene, Undo goes back, Save writes editor_effects.json next to the game's scripts.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/EditorWatch.h"
#include "kke/EffectFields.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/ParticleLibrary.h"
#include "kke/modules/ScriptModule.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using json = nlohmann::json;
namespace fs = std::filesystem;
using editor::EffectField;
using editor::EffectFieldType;

namespace {

struct EffectsView {
    std::string name;   // the effect being edited
    json effect;        // its working copy (toJson's form)
    std::vector<json> undo, redo;
    int layer = 0;
    bool dirty = false; // changed since the last Save
    std::string error, note;
    ParticleLibrary::EmitterId keep = 0;
    ParticleLibrary* keepLib = nullptr;
    char newName[64] = {};
    int addKind = 0;
};
EffectsView& ev() {
    static EffectsView v;
    return v;
}

ParticleLibrary* anyLibrary() {
    const auto libs = editor::watch::libraries();
    for (const auto& l : libs)
        if (ParticleLibrary* p = editor::watch::library(l.slot)) return p;
    return nullptr;
}

std::vector<std::string> allEffects() {
    std::vector<std::string> out;
    for (const auto& l : editor::watch::libraries()) {
        ParticleLibrary* p = editor::watch::library(l.slot);
        if (!p) continue;
        for (const std::string& n : p->names())
            if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void pick(EffectsView& v, const std::string& name) {
    ParticleLibrary* lib = nullptr;
    for (const auto& l : editor::watch::libraries()) {
        ParticleLibrary* p = editor::watch::library(l.slot);
        if (p && p->has(name)) {
            lib = p;
            break;
        }
    }
    const ParticleLibrary::Effect* e = lib ? lib->effect(name) : nullptr;
    if (!e) {
        v.error = "no effect called " + name;
        return;
    }
    v.name = name;
    v.effect = ParticleLibrary::toJson(*e);
    if (!v.effect.contains("layers") || !v.effect["layers"].is_array()) v.effect["layers"] = json::array();
    v.undo.clear();
    v.redo.clear();
    v.layer = 0;
    v.error.clear();
    v.note.clear();
}

// Every change goes through here: checked by the loader, then live everywhere the effect plays.
bool change(EffectsView& v, const std::function<std::string(json&)>& edit) {
    json next = v.effect;
    if (std::string e = edit(next); !e.empty()) {
        v.error = e;
        return false;
    }
    std::string error;
    if (!ParticleLibrary::setEffect(v.name, next, &error)) {
        v.error = error;
        return false;
    }
    v.undo.push_back(v.effect);
    v.redo.clear();
    v.effect = std::move(next);
    v.error.clear();
    v.dirty = true;
    return true;
}

json rangeOf(const json& j) {
    if (j.is_array() && j.size() == 2) return j;
    const float x = j.is_number() ? j.get<float>() : 0.0f;
    return json::array({ x, x });
}

} // namespace

bool EditorModule::showEffects() {
    openView(Workspace::Scene, editor_windows::kEffects);
    m_showEffects = true;
    focusWindow(editor_windows::kEffects);
    return true;
}

// KKE_EDITOR_EFFECTS=<effect name> and KKE_EDITOR_EFFECTS_STEP=layer,speed:12,size:0.4,add:spark,copy:name,play,save opens the tool on
// that effect and does those edits, one every 10 frames, for the pictures of task 158-37.
void EditorModule::effectsTick() {
    const char* effect = dev::env("KKE_EDITOR_EFFECTS");
    if (!effect || !*effect || m_openFrames < 3) return;
    static std::string left;
    static bool started = false;
    static int wait = 0;
    EffectsView& v = ev();
    if (!started) {
        started = true;
        const char* steps = dev::env("KKE_EDITOR_EFFECTS_STEP");
        left = steps ? steps : "";
        showEffects();
        pick(v, effect);
    }
    if (left.empty() || ++wait < 10) return;
    wait = 0;
    const size_t comma = left.find(',');
    const std::string step = left.substr(0, comma);
    left = comma == std::string::npos ? std::string() : left.substr(comma + 1);
    if (step.rfind("layer:", 0) == 0) {
        v.layer = std::atoi(step.c_str() + 6);
    } else if (step.rfind("set:", 0) == 0) { // set:key=json
        const std::string rest = step.substr(4);
        const size_t eq = rest.find('=');
        if (eq != std::string::npos) {
            const std::string key = rest.substr(0, eq);
            json value = json::parse(rest.substr(eq + 1), nullptr, false);
            if (!value.is_discarded())
                change(v, [&](json& e) { return v.layer < int(e["layers"].size()) ? editor::setLayerField(e["layers"][size_t(v.layer)], key, value) : std::string("no layer"); });
        }
    } else if (step.rfind("add:", 0) == 0) {
        change(v, [&](json& e) {
            e["layers"].push_back(editor::newLayer(step.substr(4), true));
            v.layer = int(e["layers"].size()) - 1;
            return std::string();
        });
    } else if (step.rfind("copy:", 0) == 0) {
        json copy = v.effect;
        const std::string name = step.substr(5);
        std::string error;
        if (ParticleLibrary::setEffect(name, copy, &error)) pick(v, name), v.dirty = true;
        else v.error = error;
    } else if (step == "play") {
        if (ParticleLibrary* lib = anyLibrary()) lib->play(v.name, { glm::vec3(0.0f, 1.0f, 0.0f) });
    } else if (step == "save") {
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (scripts) {
            const fs::path file = ParticleLibrary::editsFileIn(scripts->scriptsDir());
            std::error_code ec;
            fs::create_directories(file.parent_path(), ec);
            std::ofstream out(file);
            out << (ParticleLibrary::edits() ? ParticleLibrary::edits()->dump(2) : std::string("{}")) << "\n";
            v.dirty = false;
            log::get(name())->info("Effects saved: {}", file.string());
        }
    }
}

void EditorModule::effectsPanel() {
    EffectsView& v = ev();
    if (!m_showEffects) return;
    const std::string title = std::string(ui::utf8(nf::CodSparkle).s) + "  Effects" + editor_windows::kEffects;
    if (!gui::begin(title.c_str(), &m_showEffects)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ParticleLibrary* lib = anyLibrary();
    if (!lib) {
        gui::textWrapped("No particle effects here: this game has no particle library yet. Start a game or demo that plays effects.");
        gui::end();
        return;
    }

    // ---- top row ----
    gui::setNextItemWidth(fs * 14.0f);
    if (gui::beginCombo("##effect", v.name.empty() ? "Pick an effect" : v.name.c_str())) {
        for (const std::string& n : allEffects())
            if (gui::selectable(n.c_str(), n == v.name)) pick(v, n);
        gui::endCombo();
    }
    ui::tip("Every effect in this game: the built-in ones, the game's own and the ones you made.");
    gui::sameLine();
    gui::setNextItemWidth(fs * 8.0f);
    gui::inputTextWithHint("##newname", "name", v.newName, sizeof v.newName);
    gui::sameLine();
    const bool named = v.newName[0] != 0;
    if (ui::button(nf::CodNewFile, "New", "A new effect with one burst of sparks, named in the box beside it.") && named) {
        const std::string n = v.newName;
        json e = { { "description", "" }, { "layers", json::array({ editor::newLayer("spark", false) }) } };
        std::string error;
        if (ParticleLibrary::setEffect(n, e, &error)) {
            pick(v, n);
            v.dirty = true;
            v.newName[0] = 0;
        } else {
            v.error = error;
        }
    }
    gui::sameLine();
    if (ui::button(nf::CodCopy, "Copy", "Copies the picked effect under the name in the box.") && named && !v.name.empty()) {
        std::string error;
        if (ParticleLibrary::setEffect(v.newName, v.effect, &error)) {
            pick(v, v.newName);
            v.dirty = true;
            v.newName[0] = 0;
        } else {
            v.error = error;
        }
    }
    if (v.name.empty()) {
        if (!v.error.empty()) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s", v.error.c_str());
        gui::end();
        return;
    }
    const bool canSave = scripts && !scripts->scriptsDir().empty();
    if (ui::button(nf::CodSave, "Save", "Writes the effects you changed to editor_effects.json next to the game's scripts; the game loads them every run.") && canSave) {
        const fs::path file = ParticleLibrary::editsFileIn(scripts->scriptsDir());
        std::error_code ec;
        fs::create_directories(file.parent_path(), ec);
        std::ofstream out(file);
        out << (ParticleLibrary::edits() ? ParticleLibrary::edits()->dump(2) : std::string("{}")) << "\n";
        if (out) {
            v.dirty = false;
            v.note = "Saved " + file.string();
            log::get(name())->info("Effects saved: {}", file.string());
        } else {
            v.error = "can't write " + file.string();
        }
    }
    gui::sameLine();
    if (ui::button(nf::CodDiscard, "Undo", "Takes the last change back.") && !v.undo.empty()) {
        json prev = v.undo.back();
        std::string error;
        if (ParticleLibrary::setEffect(v.name, prev, &error)) {
            v.redo.push_back(v.effect);
            v.effect = prev;
            v.undo.pop_back();
            v.dirty = true;
        } else {
            v.error = error;
        }
    }
    gui::sameLine();
    if (ui::button(nf::CodRedo, "Redo", "Puts back what Undo took.") && !v.redo.empty()) {
        json next = v.redo.back();
        std::string error;
        if (ParticleLibrary::setEffect(v.name, next, &error)) {
            v.undo.push_back(v.effect);
            v.effect = next;
            v.redo.pop_back();
            v.dirty = true;
        } else {
            v.error = error;
        }
    }
    gui::sameLine();
    if (ui::button(nf::CodDebugStart, "Play", "Plays the effect once, a metre above the scene's centre.")) lib->play(v.name, { glm::vec3(0.0f, 1.0f, 0.0f) });
    gui::sameLine();
    bool keeping = v.keep != 0 && v.keepLib == lib;
    if (gui::checkbox("Keep going", &keeping)) {
        if (v.keep && v.keepLib) v.keepLib->stop(v.keep);
        v.keep = keeping ? lib->start(v.name, { glm::vec3(0.0f, 1.0f, 0.0f) }) : 0;
        v.keepLib = keeping ? lib : nullptr;
    }
    ui::tip("Keeps the effect running (its streams go on) while you change it.");
    gui::sameLine();
    gui::textDisabled("%s%s", v.name.c_str(), v.dirty ? " *" : "");
    if (!v.error.empty()) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s", v.error.c_str());
    else if (!v.note.empty()) gui::textDisabled("%s", v.note.c_str());

    // ---- layers (left) and the picked layer's settings (right) ----
    json& layers = v.effect["layers"];
    v.layer = std::clamp(v.layer, 0, std::max(0, int(layers.size()) - 1));
    if (gui::beginChild("##layers", glm::vec2(fs * 15.0f, 0.0f), gui::ChildFlags::Borders)) {
        for (int i = 0; i < int(layers.size()); ++i) {
            const std::string label = std::to_string(i + 1) + "  " + editor::layerSummary(layers[size_t(i)]);
            if (gui::selectable(label.c_str(), i == v.layer)) v.layer = i;
        }
        gui::separator();
        static const char* kinds[] = { "spark", "smoke", "glow", "flake", "ring" };
        gui::setNextItemWidth(fs * 5.0f);
        gui::combo("##kind", &v.addKind, kinds, 5);
        gui::sameLine();
        if (ui::button(nf::CodAdd, "Add", "Adds a stream layer of that kind (a burst has a count instead: set it in the layer)."))
            change(v, [&](json& e) {
                e["layers"].push_back(editor::newLayer(kinds[v.addKind], true));
                v.layer = int(e["layers"].size()) - 1;
                return std::string();
            });
        if (!layers.empty()) {
            if (ui::button(nf::CodCopy, "Duplicate", "Copies the picked layer."))
                change(v, [&](json& e) {
                    e["layers"].insert(e["layers"].begin() + v.layer + 1, e["layers"][size_t(v.layer)]);
                    return std::string();
                });
            if (ui::button(nf::CodArrowUp, "Up", "Moves the layer earlier in the list.") && v.layer > 0)
                if (change(v, [&](json& e) {
                        std::swap(e["layers"][size_t(v.layer)], e["layers"][size_t(v.layer - 1)]);
                        return std::string();
                    }))
                    --v.layer;
            gui::sameLine();
            if (ui::button(nf::CodArrowDown, "Down", "Moves the layer later in the list.") && v.layer + 1 < int(layers.size()))
                if (change(v, [&](json& e) {
                        std::swap(e["layers"][size_t(v.layer)], e["layers"][size_t(v.layer + 1)]);
                        return std::string();
                    }))
                    ++v.layer;
            if (ui::button(nf::CodTrash, "Remove", "Removes the picked layer (an effect needs at least one)."))
                change(v, [&](json& e) {
                    if (e["layers"].size() <= 1) return std::string("an effect needs at least one layer");
                    e["layers"].erase(e["layers"].begin() + v.layer);
                    return std::string();
                });
        }
    }
    gui::endChild();
    gui::sameLine();
    gui::beginGroup();
    if (layers.empty()) {
        gui::textDisabled("No layers.");
    } else {
        const json layer = layers[size_t(v.layer)];
        auto set = [&](const std::string& key, const json& value) {
            change(v, [&](json& e) { return editor::setLayerField(e["layers"][size_t(v.layer)], key, value); });
        };
        for (const char* group : editor::effectFieldGroups()) {
            bool any = false;
            for (const EffectField& f : editor::effectFields())
                if (std::string(f.group) == group) any = true;
            if (!any) continue;
            if (!gui::collapsingHeader(group, std::string(group) == "What" || std::string(group) == "Emit" ? gui::TreeNodeFlags::DefaultOpen : 0)) continue;
            for (const EffectField& f : editor::effectFields()) {
                if (std::string(f.group) != group) continue;
                gui::pushId(f.key);
                const json now = editor::layerFieldValue(layer, f);
                const bool has = layer.contains(f.key);
                gui::setNextItemWidth(fs * 11.0f);
                switch (f.type) {
                case EffectFieldType::Number: {
                    float x = now.is_number() ? now.get<float>() : f.fallback;
                    if (gui::dragFloat(f.label, &x, f.step, f.min, f.max, "%.3f")) set(f.key, x);
                    break;
                }
                case EffectFieldType::Range: {
                    const json r = rangeOf(now);
                    float a[2] = { r[0].get<float>(), r[1].get<float>() };
                    if (gui::dragFloat2(f.label, a, f.step, f.min, f.max, "%.3f")) set(f.key, json::array({ std::min(a[0], a[1]), std::max(a[0], a[1]) }));
                    break;
                }
                case EffectFieldType::Bool: {
                    bool b = now.is_boolean() ? now.get<bool>() : false;
                    if (gui::checkbox(f.label, &b)) set(f.key, b);
                    break;
                }
                case EffectFieldType::Vec3: {
                    float a[3] = { 0, 0, 0 };
                    if (now.is_array() && now.size() == 3)
                        for (int i = 0; i < 3; ++i) a[i] = now[size_t(i)].get<float>();
                    if (gui::dragFloat3(f.label, a, f.step, f.min, f.max, "%.2f")) set(f.key, json::array({ a[0], a[1], a[2] }));
                    break;
                }
                case EffectFieldType::Colour: {
                    float a[3] = { 1, 1, 1 };
                    if (now.is_array() && now.size() == 3)
                        for (int i = 0; i < 3; ++i) a[i] = now[size_t(i)].get<float>();
                    if (gui::colorEdit3(f.label, a)) set(f.key, json::array({ a[0], a[1], a[2] }));
                    break;
                }
                case EffectFieldType::ColourList:
                case EffectFieldType::ColourCurve: {
                    gui::textUnformatted(f.label);
                    json list = now.is_array() ? now : json::array();
                    bool changed = false;
                    for (size_t i = 0; i < list.size(); ++i) {
                        gui::pushId(int(i));
                        float a[3] = { 1, 1, 1 };
                        if (list[i].is_array() && list[i].size() == 3)
                            for (int k = 0; k < 3; ++k) a[k] = list[i][size_t(k)].get<float>();
                        gui::setNextItemWidth(fs * 9.0f);
                        if (gui::colorEdit3("##c", a)) {
                            list[i] = json::array({ a[0], a[1], a[2] });
                            changed = true;
                        }
                        gui::sameLine();
                        if (gui::smallButton("x") && list.size() > 1) {
                            list.erase(list.begin() + long(i));
                            changed = true;
                            gui::popId();
                            break;
                        }
                        gui::popId();
                    }
                    if (gui::smallButton("+ colour")) {
                        list.push_back(list.empty() ? json::array({ 1, 1, 1 }) : list.back());
                        changed = true;
                    }
                    if (changed) set(f.key, list);
                    break;
                }
                case EffectFieldType::Curve: {
                    gui::textUnformatted(f.label);
                    json list = now.is_array() ? now : json::array();
                    bool changed = false;
                    for (size_t i = 0; i < list.size(); ++i) {
                        gui::pushId(int(i));
                        float x = list[i].is_number() ? list[i].get<float>() : 0.0f;
                        gui::setNextItemWidth(fs * 7.0f);
                        if (gui::dragFloat("##k", &x, f.step, f.min, f.max, "%.3f")) {
                            list[i] = x;
                            changed = true;
                        }
                        gui::sameLine();
                        if (gui::smallButton("x") && list.size() > 1) {
                            list.erase(list.begin() + long(i));
                            changed = true;
                            gui::popId();
                            break;
                        }
                        gui::popId();
                    }
                    if (gui::smallButton("+ key")) {
                        list.push_back(list.empty() ? json(1.0) : list.back());
                        changed = true;
                    }
                    if (changed) set(f.key, list);
                    break;
                }
                case EffectFieldType::EffectName: {
                    const std::string cur = now.is_string() ? now.get<std::string>() : std::string();
                    if (gui::beginCombo(f.label, cur.empty() ? "none" : cur.c_str())) {
                        for (const std::string& n : allEffects())
                            if (n != v.name && gui::selectable(n.c_str(), n == cur)) set(f.key, n);
                        gui::endCombo();
                    }
                    break;
                }
                case EffectFieldType::Choice: {
                    std::vector<std::string> values;
                    const std::string all = f.choices ? f.choices : "";
                    for (size_t pos = 0; pos <= all.size();) {
                        size_t comma = all.find(',', pos);
                        if (comma == std::string::npos) comma = all.size();
                        values.push_back(all.substr(pos, comma - pos));
                        pos = comma + 1;
                    }
                    const std::string cur = now.is_string() ? now.get<std::string>() : std::string();
                    if (gui::beginCombo(f.label, cur.c_str())) {
                        for (const std::string& w : values)
                            if (gui::selectable(w.c_str(), w == cur)) set(f.key, w);
                        gui::endCombo();
                    }
                    break;
                }
                }
                ui::itemTip("%s", f.tip);
                if (has && f.type != EffectFieldType::Choice) {
                    gui::sameLine();
                    if (gui::smallButton("reset")) change(v, [&](json& e) { return editor::clearLayerField(e["layers"][size_t(v.layer)], f.key); });
                    ui::itemTip("%s", "Takes this setting out: the engine's own value applies again.");
                }
                gui::popId();
            }
        }
    }
    gui::endGroup();
    gui::end();
}

} // namespace kke
