// The editor's Effects tool (task 158-37, docs/EDITOR.md "The Effects panel"): a particle effect edited as data. Pick an
// effect (or make a new one, or a copy), then change its layers: a layer's kind, rate, speed, size, colours, curves,
// forces, trails and what it spawns when a particle dies. The fields come from khy/EffectFields.h, every edit is checked
// by the engine's own loader first (a wrong value is refused and named), the effect changes live everywhere it plays,
// Play shows it in the scene, Undo goes back, Save writes editor_effects.json next to the game's scripts.
#include "khy/Parse.h"
#include "EditorJsonStep.h"
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorWatch.h"
#include "khy/EffectFields.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/ParticleLibrary.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Index.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using json = nlohmann::json;
namespace fs = std::filesystem;
using editor::EffectField;
using editor::EffectFieldType;

namespace {

struct EffectsView {
    std::string name;   // the effect being edited
    json effect;        // its working copy (toJson's form)
    std::vector<json> undo, redo;
    json kept;          // what the last change of a drag replaced (editor::replaceKeepingOld)
    int layer = 0;
    bool dirty = false; // changed since the last Save
    float curveH = 0.0f; // the curves' height in pixels, dragged with the bar under them (0: five lines)
    std::string error, note;
    ParticleLibrary::EmitterId keep = 0;
    ParticleLibrary* keepLib = nullptr;
    char newName[64] = {};
    int addKind = 0;
    std::string mergeKey;    // a drag in progress: its edits are one undo step
    std::string curveDrag;   // the curve key being dragged (field key + index)
    int dragIndex = -1;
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
bool change(EffectsView& v, const std::function<std::string(json&)>& edit, const std::string& merge = std::string()) {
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
    const bool step = merge.empty() || v.mergeKey != merge || v.undo.empty(); // a drag is one step
    v.mergeKey = merge;
    v.redo.clear();
    editor::replaceKeepingOld(v.effect, std::move(next), step, v.undo, v.kept);
    v.error.clear();
    v.dirty = true;
    return true;
}

json rangeOf(const json& j) {
    if (j.is_array() && j.size() == 2) return j;
    const float x = j.is_number() ? j.get<float>() : 0.0f;
    return json::array({ x, x });
}

float niceCeil(float x) { // 1, 2 or 5 times a power of ten, so the view does not jump while a key moves
    if (x <= 0.0f) return 1.0f;
    const float e = std::pow(10.0f, std::floor(std::log10(x)));
    const float m = x / e;
    return (m <= 1.0f ? 1.0f : m <= 2.0f ? 2.0f : m <= 5.0f ? 5.0f : 10.0f) * e;
}

// A curve you draw: its keys are spread evenly from birth (left) to death (right); drag a key up or down, click the line to add a
// key there, right-click a key to remove it. Returns the new list when it changed.
bool curveEditor(EffectsView& v, const EffectField& f, const json& now, float fs, json& out) {
    json list = now.is_array() && !now.empty() ? now : json::array({ f.fallback });
    // As wide as its cell (less room for "reset"), so it lines up with the fields above and below.
    const float w = std::max(fs * 8.0f, gui::contentRegionAvail().x - fs * 3.5f), h = v.curveH > 0.0f ? v.curveH : fs * 5.0f;
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##curve", glm::vec2(w, h), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight);
    const bool hovered = gui::isItemHovered();
    gui::DrawList dl = gui::windowDrawList();
    float top = 0.0f;
    for (const json& x : list) top = std::max(top, x.is_number() ? x.get<float>() : 0.0f);
    const float lo = f.min, hi = std::min(f.max, niceCeil(std::max(top * 1.15f, f.step * 20.0f + lo)));
    const float pad = fs * 0.5f;
    auto pos = [&](size_t i, float value) {
        const float tx = list.size() == 1 ? 0.5f : float(i) / float(list.size() - 1);
        return glm::vec2(o.x + pad + tx * (w - 2.0f * pad), o.y + pad + (1.0f - (value - lo) / std::max(1e-6f, hi - lo)) * (h - 2.0f * pad));
    };
    dl.addRectFilled(o, glm::vec2(o.x + w, o.y + h), ui::colour(ui::Colour::Night), fs * 0.2f);
    dl.addLine(pos(0, lo) - glm::vec2(pad, 0), glm::vec2(o.x + w, pos(0, lo).y), ui::colour(ui::Colour::Slate), 1.0f);
    dl.addLine(glm::vec2(o.x, pos(0, hi).y), glm::vec2(o.x + w, pos(0, hi).y), ui::colour(ui::Colour::Slate, 0.5f), 1.0f);
    char buf[24];
    std::snprintf(buf, sizeof buf, "%g", double(hi));
    dl.addText(glm::vec2(o.x + fs * 0.3f, o.y + fs * 0.1f), ui::colour(ui::Colour::Muted), buf);
    for (size_t i = 0; i + 1 < list.size(); ++i) dl.addLine(pos(i, list[i].get<float>()), pos(i + 1, list[i + 1].get<float>()), ui::colour(ui::Colour::Lilac), 2.0f);
    if (list.size() == 1) dl.addLine(glm::vec2(o.x + pad, pos(0, list[0].get<float>()).y), glm::vec2(o.x + w - pad, pos(0, list[0].get<float>()).y), ui::colour(ui::Colour::Lilac), 2.0f);
    const glm::vec2 mouse = gui::mousePos();
    int hot = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        const glm::vec2 p = pos(i, list[i].get<float>());
        if ((p.x - mouse.x) * (p.x - mouse.x) + (p.y - mouse.y) * (p.y - mouse.y) < fs * fs * 0.6f) hot = int(i);
    }
    for (size_t i = 0; i < list.size(); ++i)
        dl.addCircleFilled(pos(i, list[i].get<float>()), fs * 0.3f, ui::colour(int(i) == hot || (v.curveDrag == f.key && v.dragIndex == int(i)) ? ui::Colour::Orange : ui::Colour::Mist));
    bool changed = false;
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        if (hot >= 0) {
            v.curveDrag = f.key;
            v.dragIndex = hot;
        } else if (list.size() < 16) { // a key where the line was clicked
            const float t = std::clamp((mouse.x - o.x - pad) / (w - 2.0f * pad), 0.0f, 1.0f);
            const float at = t * float(list.size() - 1);
            const size_t i = std::min(list.size() - 1, size_t(at));
            const float a = list[i].get<float>(), b = list[std::min(list.size() - 1, i + 1)].get<float>(), k = at - float(i);
            list.insert(list.begin() + long(i) + 1, std::round((a + (b - a) * k) * 1000.0f) / 1000.0f);
            changed = true;
        }
    }
    if (hovered && gui::isMouseClicked(khy::MouseButton::Right) && hot >= 0 && list.size() > 1) {
        list.erase(list.begin() + hot);
        changed = true;
    }
    if (!gui::isMouseDown(khy::MouseButton::Left)) {
        v.curveDrag.clear();
        v.dragIndex = -1;
    } else if (v.curveDrag == f.key && v.dragIndex >= 0 && v.dragIndex < int(list.size())) {
        const float t = 1.0f - (mouse.y - o.y - pad) / (h - 2.0f * pad);
        float value = lo + std::clamp(t, 0.0f, 1.0f) * (hi - lo);
        value = std::round(value * 1000.0f) / 1000.0f;
        if (list[size_t(v.dragIndex)].get<float>() != value) {
            list[size_t(v.dragIndex)] = value;
            changed = true;
        }
    }
    if (changed) out = list;
    return changed;
}

// The colours over life as a strip, the way a particle will look from birth to death (values above 1 are clamped for the picture).
void colourStrip(const json& list, float fs) {
    const float w = std::max(fs * 8.0f, gui::contentRegionAvail().x), h = fs * 1.2f;
    const glm::vec2 o = gui::cursorScreenPos();
    gui::dummy(glm::vec2(w, h));
    gui::DrawList dl = gui::windowDrawList();
    if (!list.is_array() || list.empty()) return;
    const int steps = 48;
    for (int s = 0; s < steps; ++s) {
        const float t = float(s) / float(steps - 1) * float(list.size() - 1);
        const size_t i = std::min(list.size() - 1, size_t(t));
        const size_t j = std::min(list.size() - 1, i + 1);
        const float k = t - float(i);
        float c[3];
        for (int ch = 0; ch < 3; ++ch) {
            const float a = list[i].is_array() && list[i].size() == 3 ? list[i][size_t(ch)].get<float>() : 1.0f;
            const float b = list[j].is_array() && list[j].size() == 3 ? list[j][size_t(ch)].get<float>() : 1.0f;
            c[ch] = std::clamp(a + (b - a) * k, 0.0f, 1.0f);
        }
        const uint32_t col = 0xFF000000u | (uint32_t(c[2] * 255.0f) << 16) | (uint32_t(c[1] * 255.0f) << 8) | uint32_t(c[0] * 255.0f);
        dl.addRectFilled(glm::vec2(o.x + w * float(s) / float(steps), o.y), glm::vec2(o.x + w * float(s + 1) / float(steps), o.y + h), col);
    }
}

} // namespace

bool EditorModule::showEffects() {
    openView(Workspace::Scene, editor_windows::kEffects);
    m_showEffects = true;
    focusWindow(editor_windows::kEffects);
    return true;
}

// KHY_EDITOR_EFFECTS=<effect name> and KHY_EDITOR_EFFECTS_STEP=layer:4;set:key=json;add:spark;copy:name;play;save (or with commas when no value has one) opens the tool on
// that effect and does those edits, one every 10 frames, for the pictures of task 158-37.
void EditorModule::effectsTick() {
    const char* effect = dev::env("KHY_EDITOR_EFFECTS");
    if (!effect || !*effect || m_openFrames < 3) return;
    static std::string left;
    static bool started = false;
    static int wait = 0;
    static char sep = ',';
    EffectsView& v = ev();
    if (!started) {
        started = true;
        const char* steps = dev::env("KHY_EDITOR_EFFECTS_STEP");
        left = steps ? steps : "";
        // Steps are split on ';' when there is one (a value like [0,1,0.5] has commas), else on ','. Decided once for the
        // whole list: the last step has no ';' after it, and splitting it on ',' would cut its value apart.
        sep = left.find(';') != std::string::npos ? ';' : ',';
        showEffects();
        pick(v, effect);
    }
    if (left.empty() || ++wait < 10) return;
    wait = 0;
    const size_t comma = left.find(sep);
    const std::string step = left.substr(0, comma);
    left = comma == std::string::npos ? std::string() : left.substr(comma + 1);
    if (step.rfind("layer:", 0) == 0) {
        v.layer = khy::toInt(step.c_str() + 6);
    } else if (step.rfind("set:", 0) == 0) { // set:key=json
        const std::string rest = step.substr(4);
        const size_t eq = rest.find('=');
        if (eq != std::string::npos) {
            const std::string key = rest.substr(0, eq);
            json value = json::parse(rest.substr(eq + 1), nullptr, false);
            if (value.is_discarded()) v.error = "KHY_EDITOR_EFFECTS_STEP: " + key + " is not a JSON value";
            else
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
            khy::isolation::makeFolders(file.parent_path(), ec);
            khy::isolation::ofstream out(file);
            out << (ParticleLibrary::edits() ? ParticleLibrary::edits()->dump(2) : std::string("{}")) << "\n";
            v.dirty = false;
            log::get(name())->info("Effects saved: {}", file.string());
        }
    }
}

void EditorModule::effectsPanel() {
    EffectsView& v = ev();
    if (!m_showEffects) return;
    const std::string title = std::string(ui::utf8(tb::Sparkles).s) + "  Effects" + editor_windows::kEffects;
    if (!gui::begin(title.c_str(), &m_showEffects)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ParticleLibrary* lib = anyLibrary();
    if (!lib) {
        ui::emptyState(tb::Sparkles, "No particle effects yet",
                       "Particle effects are sparks, smoke, fire and glows. A script makes one with fx.define and plays it with fx.play "
                       "(the effects recipe does both); once the game has one, you change how it looks here.");
        showMeHow("fx.define");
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
    if (ui::button(tb::FilePlus, "New", "A new effect with one burst of sparks, named in the box beside it.") && named) {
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
    if (ui::button(tb::Copy, "Copy", "Copies the picked effect under the name in the box.") && named && !v.name.empty()) {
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
        if (!v.error.empty()) ui::message(ui::Colour::Bad, v.error.c_str());
        gui::end();
        return;
    }
    const bool canSave = scripts && !scripts->scriptsDir().empty();
    if (ui::button(tb::DeviceFloppy, "Save", "Writes the effects you changed to editor_effects.json next to the game's scripts; the game loads them every run.") && canSave) {
        const fs::path file = ParticleLibrary::editsFileIn(scripts->scriptsDir());
        std::error_code ec;
        khy::isolation::makeFolders(file.parent_path(), ec);
        khy::isolation::ofstream out(file);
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
    gui::beginDisabled(v.undo.empty()); // greyed with nothing to take back (U3 sweep b54)
    if (ui::button(tb::ArrowBackUp, "Undo", v.undo.empty() ? "Greyed: no change to take back yet." : "Takes the last change back.") && !v.undo.empty()) {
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
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(v.redo.empty());
    if (ui::button(tb::ArrowForwardUp, "Redo", v.redo.empty() ? "Greyed: Undo has taken nothing back to put back." : "Puts back what Undo took.") && !v.redo.empty()) {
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
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::PlayerPlay, "Play", "Plays the effect once, a metre above the scene's centre.")) lib->play(v.name, { glm::vec3(0.0f, 1.0f, 0.0f) });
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
    if (!v.error.empty()) ui::message(ui::Colour::Bad, v.error.c_str());
    else if (!v.note.empty()) ui::message(ui::Colour::Good, v.note.c_str());

    // ---- layers (left) and the picked layer's settings (right) ----
    const json& layers = v.effect["layers"]; // the list as this frame began; a button below changes v.effect
    const auto clampLayer = [&v] { v.layer = std::clamp(v.layer, 0, std::max(0, int(v.effect["layers"].size()) - 1)); };
    clampLayer();
    // docs/editor-ui-guidelines.md rules 1-3: the whole width, the layers beside their settings when there is room,
    // each group of settings a section with label and value columns.
    ui::beginSplit("##effectsSplit", 16.0f, 0.3f);
    char layerCount[32];
    std::snprintf(layerCount, sizeof layerCount, "%zu", layers.size());
    if (ui::section(tb::Stack2, "Layers", true, "The effect's layers: each one a burst or a stream of one kind of particle.", layerCount)) {
        for (int i = 0; i < int(layers.size()); ++i) {
            const std::string label = std::to_string(i + 1) + "  " + editor::layerSummary(layers[size_t(i)]);
            if (gui::selectable(label.c_str(), i == v.layer)) v.layer = i;
        }
        ui::gap();
        static const char* kinds[] = { "spark", "smoke", "glow", "flake", "ring" };
        ui::fillNext(gui::calcTextSize("Add").x + fs * 2.5f + gui::style().framePadding.x * 2.0f);
        gui::combo("##kind", &v.addKind, kinds, 5);
        ui::tip("The kind of layer Add makes.");
        gui::sameLine();
        if (ui::button(tb::Plus, "Add", "Adds a stream layer of that kind (a burst has a count instead: set it in the layer)."))
            change(v, [&](json& e) {
                e["layers"].push_back(editor::newLayer(kinds[v.addKind], true));
                v.layer = int(e["layers"].size()) - 1;
                return std::string();
            });
        if (!layers.empty()) {
            if (ui::button(tb::Copy, "Duplicate", "Copies the picked layer."))
                change(v, [&](json& e) {
                    e["layers"].insert(e["layers"].begin() + v.layer + 1, e["layers"][size_t(v.layer)]);
                    return std::string();
                });
            if (ui::button(tb::ArrowUp, "Up", "Moves the layer earlier in the list.") && v.layer > 0)
                if (change(v, [&](json& e) {
                        std::swap(e["layers"][size_t(v.layer)], e["layers"][size_t(v.layer - 1)]);
                        return std::string();
                    }))
                    --v.layer;
            gui::sameLine();
            if (ui::button(tb::ArrowDown, "Down", "Moves the layer later in the list.") && v.layer + 1 < int(layers.size()))
                if (change(v, [&](json& e) {
                        std::swap(e["layers"][size_t(v.layer)], e["layers"][khy::toIndex(v.layer + 1)]);
                        return std::string();
                    }))
                    ++v.layer;
            if (ui::button(tb::Trash, "Remove", "Removes the picked layer (an effect needs at least one)."))
                change(v, [&](json& e) {
                    if (e["layers"].size() <= 1) return std::string("an effect needs at least one layer");
                    e["layers"].erase(e["layers"].begin() + v.layer);
                    return std::string();
                });
        }
        ui::endSection();
    }
    ui::splitNext();
    clampLayer(); // Remove may have taken the last one
    if (v.effect["layers"].empty()) {
        ui::emptyState(tb::Stack2, "No layers added.", "Add a layer on the left: a burst or a stream of sparks, smoke, glow, flakes or rings.");
    } else {
        const json layer = v.effect["layers"][size_t(v.layer)];
        auto set = [&](const std::string& key, const json& value) {
            change(v, [&](json& e) { return editor::setLayerField(e["layers"][size_t(v.layer)], key, value); });
        };
        for (const char* group : editor::effectFieldGroups()) {
            bool any = false;
            for (const EffectField& f : editor::effectFields())
                if (std::string(f.group) == group) any = true;
            if (!any) continue;
            // KHY_EDITOR_EFFECTS_OPEN=Over life: only that group starts open (for the pictures).
            const char* only = dev::env("KHY_EDITOR_EFFECTS_OPEN");
            const bool startOpen = only && *only ? std::string(group) == only : (std::string(group) == "What" || std::string(group) == "Emit");
            if (!ui::section(tb::Adjustments, group, startOpen, "A group of the picked layer's settings.")) continue;
            if (!ui::beginProps(group)) {
                ui::endSection();
                continue;
            }
            const float resetW = gui::calcTextSize("reset").x + gui::style().framePadding.x * 2.0f + gui::style().itemSpacing.x;
            for (const EffectField& f : editor::effectFields()) {
                if (std::string(f.group) != group) continue;
                gui::pushId(f.key);
                const json now = editor::layerFieldValue(layer, f);
                const bool has = layer.contains(f.key);
                ui::prop(f.label, f.tip);
                ui::fillNext(has && f.type != EffectFieldType::Choice ? resetW : 0.0f);
                switch (f.type) {
                case EffectFieldType::Number: {
                    float x = now.is_number() ? now.get<float>() : f.fallback;
                    if (gui::dragFloat("##v", &x, f.step, f.min, f.max, "%.3f")) set(f.key, x);
                    break;
                }
                case EffectFieldType::Range: {
                    const json r = rangeOf(now);
                    float a[2] = { r[0].get<float>(), r[1].get<float>() };
                    if (gui::dragFloat2("##v", a, f.step, f.min, f.max, "%.3f")) set(f.key, json::array({ std::min(a[0], a[1]), std::max(a[0], a[1]) }));
                    break;
                }
                case EffectFieldType::Bool: {
                    bool b = now.is_boolean() ? now.get<bool>() : false;
                    if (gui::checkbox("##v", &b)) set(f.key, b);
                    break;
                }
                case EffectFieldType::Vec3: {
                    float a[3] = { 0, 0, 0 };
                    if (now.is_array() && now.size() == 3)
                        for (int i = 0; i < 3; ++i) a[i] = now[size_t(i)].get<float>();
                    if (gui::dragFloat3("##v", a, f.step, f.min, f.max, "%.2f")) set(f.key, json::array({ a[0], a[1], a[2] }));
                    break;
                }
                case EffectFieldType::Colour: {
                    float a[3] = { 1, 1, 1 };
                    if (now.is_array() && now.size() == 3)
                        for (int i = 0; i < 3; ++i) a[i] = now[size_t(i)].get<float>();
                    if (ui::colourEdit3("##v", a)) set(f.key, json::array({ a[0], a[1], a[2] }));
                    break;
                }
                case EffectFieldType::ColourList:
                case EffectFieldType::ColourCurve: {
                    if (f.type == EffectFieldType::ColourCurve) colourStrip(now, fs);
                    json list = now.is_array() ? now : json::array();
                    bool changed = false;
                    for (size_t i = 0; i < list.size(); ++i) {
                        gui::pushId(int(i));
                        float a[3] = { 1, 1, 1 };
                        if (list[i].is_array() && list[i].size() == 3)
                            for (int k = 0; k < 3; ++k) a[k] = list[i][size_t(k)].get<float>();
                        ui::fillNext(gui::calcTextSize("x").x + gui::style().framePadding.x * 2.0f + gui::style().itemSpacing.x);
                        if (ui::colourEdit3("##c", a)) {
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
                    json out;
                    if (curveEditor(v, f, now, fs, out)) change(v, [&](json& e) { return editor::setLayerField(e["layers"][size_t(v.layer)], f.key, out); }, std::string(f.key) + "#" + std::to_string(v.layer));
                    ui::itemTip("%s", "Drag a key up or down. Click the line to add a key. Right-click a key to remove it.");
                    // Rule 8: a graph can be made bigger. One height for every curve, so they stay in line.
                    if (v.curveH <= 0.0f) v.curveH = fs * 5.0f;
                    ui::resizeHandle(("##curveSize" + std::string(f.key)).c_str(), &v.curveH, fs * 3.0f, fs * 20.0f);
                    break;
                }
                case EffectFieldType::EffectName: {
                    const std::string cur = now.is_string() ? now.get<std::string>() : std::string();
                    if (gui::beginCombo("##v", cur.empty() ? "none" : cur.c_str())) {
                        for (const std::string& n : allEffects())
                            if (n != v.name && gui::selectable(n.c_str(), n == cur)) set(f.key, n);
                        gui::endCombo();
                    }
                    break;
                }
                case EffectFieldType::AssetName: {
                    // Typed, then Enter: an asset name as the game's packs know it (empty: none).
                    char buf[160];
                    std::snprintf(buf, sizeof buf, "%s", now.is_string() ? now.get<std::string>().c_str() : "");
                    if (gui::inputTextWithHint("##v", "asset name", buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue)) {
                        if (buf[0]) set(f.key, std::string(buf));
                        else change(v, [&](json& e) { return editor::clearLayerField(e["layers"][size_t(v.layer)], f.key); });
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
                    if (gui::beginCombo("##v", cur.c_str())) {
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
            ui::endProps();
            ui::endSection();
        }
    }
    ui::endSplit();
    gui::end();
}

} // namespace khy
