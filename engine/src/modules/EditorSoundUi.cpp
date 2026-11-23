// The editor's Sound Graph tool (task 158-38, docs/SOUND_GRAPH.md): a sound built from nodes. Pick a node, change
// its settings (a number, or a link to another node that moves it), add and remove nodes, press Play to hear it,
// see its wave, and Save it as sounds/<name>.sound.json in the game's folder. Every edit is checked by
// kke::sound::check() first; a problem is named and nothing changes.
#include "kke/modules/EditorModule.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Gui.h"
#include "kke/Log.h"
#include "kke/SoundGraph.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/ScriptModule.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

struct SoundView {
    json graph;
    std::string path, error, picked;
    bool open = false, dirty = false;
    std::vector<json> undo, redo;
    uint32_t voice = 0;
    std::vector<float> wave; // peaks for the picture
    float seconds = 0;
    int addType = 1;
    char name[64] = {};
};
SoundView& sv() {
    static SoundView v;
    return v;
}

const json* nodeById(const json& g, const std::string& id) {
    for (const json& n : g["nodes"])
        if (n.value("id", std::string()) == id) return &n;
    return nullptr;
}
json* nodeById(json& g, const std::string& id) {
    for (json& n : g["nodes"])
        if (n.value("id", std::string()) == id) return &n;
    return nullptr;
}

fs::path soundFolder(Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    const std::string folder = scripts ? scripts->gameFolder() : std::string();
    return folder.empty() ? fs::path() : fs::path(folder) / "sounds";
}

std::vector<fs::path> savedSounds(Application* app) {
    std::vector<fs::path> out;
    std::error_code ec;
    const fs::path folder = soundFolder(app);
    if (folder.empty() || !fs::is_directory(folder, ec)) return out;
    for (const auto& e : fs::directory_iterator(folder, ec)) {
        const std::string f = e.path().filename().string();
        if (f.size() > 11 && f.substr(f.size() - 11) == ".sound.json") out.push_back(e.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

void rebuildWave(SoundView& v) {
    v.wave.clear();
    std::string error;
    const SoundBuffer b = sound::render(v.graph, 48000, 0, &error);
    v.seconds = b.samples.empty() ? 0.0f : float(b.samples.size()) / float(b.sampleRate);
    const size_t bins = 400;
    if (b.samples.empty()) return;
    for (size_t i = 0; i < bins; ++i) {
        const size_t from = i * b.samples.size() / bins, to = std::max(from + 1, (i + 1) * b.samples.size() / bins);
        float p = 0;
        for (size_t k = from; k < to && k < b.samples.size(); ++k) p = std::max(p, std::fabs(b.samples[k]));
        v.wave.push_back(p);
    }
}

// Every change goes through here: checked, and put back when it is wrong (the problem is named).
bool apply(SoundView& v, const std::function<void(json&)>& edit) {
    json next = v.graph;
    edit(next);
    if (std::string e = sound::check(next); !e.empty()) {
        v.error = e;
        return false;
    }
    v.undo.push_back(v.graph);
    v.redo.clear();
    v.graph = std::move(next);
    v.error.clear();
    v.dirty = true;
    rebuildWave(v);
    return true;
}

std::string freshId(const json& g, const std::string& base) {
    for (int n = 1; n < 1000; ++n) {
        const std::string id = n == 1 ? base : base + std::to_string(n);
        if (!nodeById(g, id)) return id;
    }
    return base;
}

void openSoundDoc(SoundView& v, json g, const std::string& path, bool dirty) {
    v.graph = std::move(g);
    v.path = path;
    v.dirty = dirty;
    v.undo.clear();
    v.redo.clear();
    v.error.clear();
    v.picked = v.graph["nodes"].empty() ? std::string() : v.graph["nodes"][0].value("id", std::string());
    rebuildWave(v);
    v.open = true;
}

} // namespace

bool EditorModule::showSoundGraph() {
    openView(Workspace::Procedural, editor_windows::kSound);
    m_showSound = true;
    focusWindow(editor_windows::kSound);
    return true;
}

// KKE_EDITOR_SOUND=<file.sound.json> and KKE_EDITOR_SOUND_STEP=new,add:filter,pick:f,setfreq,save: opens the tool on a new sound
// and does those edits, one every 10 frames, for the pictures of task 158-38.
void EditorModule::soundGraphTick() {
    const char* file = dev::env("KKE_EDITOR_SOUND");
    const char* steps = dev::env("KKE_EDITOR_SOUND_STEP");
    if (!file || !*file || !steps || m_openFrames < 3) return;
    static std::string left;
    static bool started = false;
    static int wait = 0;
    SoundView& v = sv();
    if (!started) {
        started = true;
        left = steps;
        showSoundGraph();
    }
    if (left.empty() || ++wait < 10) return;
    wait = 0;
    const size_t comma = left.find(',');
    const std::string step = left.substr(0, comma);
    left = comma == std::string::npos ? std::string() : left.substr(comma + 1);
    if (step == "new") {
        openSoundDoc(v, sound::newGraph(fs::path(file).filename().string().substr(0, fs::path(file).filename().string().size() - 11)), file, true);
    } else if (step.rfind("add:", 0) == 0) {
        const std::string type = step.substr(4);
        apply(v, [&](json& g) {
            const std::string id = freshId(g, type);
            json n = { { "id", id }, { "type", type } };
            if (type != "osc" && type != "noise" && type != "env" && type != "const" && type != "mix") n["in"] = "tone";
            if (type == "mix") n["in"] = json::array({ "tone" });
            g["nodes"].push_back(n);
            v.picked = id;
        });
    } else if (step.rfind("pick:", 0) == 0) {
        v.picked = step.substr(5);
    } else if (step.rfind("set:", 0) == 0) { // set:node.key=value
        const std::string rest = step.substr(4);
        const size_t dot = rest.find('.'), eq = rest.find('=');
        if (dot != std::string::npos && eq != std::string::npos) {
            const std::string id = rest.substr(0, dot), key = rest.substr(dot + 1, eq - dot - 1), val = rest.substr(eq + 1);
            apply(v, [&](json& g) {
                if (json* n = nodeById(g, id)) {
                    char* end = nullptr;
                    const double d = std::strtod(val.c_str(), &end);
                    (*n)[key] = (end && *end == 0) ? json(d) : json(val);
                }
            });
        }
    } else if (step == "play") {
        auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
        if (audio) {
            VoiceDesc d;
            d.sound = std::make_shared<const SoundBuffer>(sound::render(v.graph));
            d.spatial = false;
            d.category = SoundCategory::Ui;
            v.voice = audio->mixer().play(d);
        }
    } else if (step == "save") {
        std::error_code ec;
        fs::create_directories(fs::path(v.path).parent_path(), ec);
        std::ofstream out(v.path);
        out << v.graph.dump(2) << "\n";
        v.dirty = false;
        log::get(name())->info("Sound graph saved: {}", v.path);
    }
}

void EditorModule::soundGraphPanel() {
    SoundView& v = sv();
    if (!m_showSound) return;
    const std::string title = std::string(ui::utf8(nf::SetiAudio).s) + "  Sound Graph" + editor_windows::kSound;
    if (!gui::begin(title.c_str(), &m_showSound)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    auto* audio = m_app ? m_app->getModule<AudioModule>() : nullptr;
    const fs::path folder = soundFolder(m_app);

    // ---- top row: pick, new, save, undo, redo, play ----
    gui::setNextItemWidth(fs * 14.0f);
    if (gui::beginCombo("##sound", v.open ? fs::path(v.path).filename().string().c_str() : "No sound open")) {
        for (const fs::path& f : savedSounds(m_app)) {
            if (gui::selectable(f.filename().string().c_str(), v.open && v.path == f.string())) {
                if (v.dirty) {
                    v.error = "Save or revert before opening another.";
                } else {
                    std::ifstream in(f);
                    json g = json::parse(in, nullptr, false);
                    if (g.is_discarded()) v.error = f.filename().string() + ": not valid JSON";
                    else if (std::string e = sound::check(g); !e.empty()) v.error = f.filename().string() + ": " + e;
                    else openSoundDoc(v, std::move(g), f.string(), false);
                }
            }
        }
        gui::endCombo();
    }
    ui::tip("The game's saved sounds (sounds/*.sound.json). Pick one to edit it.");
    gui::sameLine();
    gui::setNextItemWidth(fs * 8.0f);
    gui::inputTextWithHint("##newname", "new name", v.name, sizeof v.name);
    gui::sameLine();
    if (ui::button(nf::CodNewFile, "New", "Starts a new sound (a plucked tone) with the name beside it.") && !folder.empty()) {
        if (v.dirty) {
            v.error = "Save or revert before starting another.";
        } else {
            std::string stem = v.name[0] ? v.name : "sound";
            for (char& c : stem)
                if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
            openSoundDoc(v, sound::newGraph(stem), (folder / (stem + ".sound.json")).string(), true);
        }
    }
    if (!v.open) {
        gui::textWrapped("A sound is a few nodes joined: a tone, a shape over time (envelope), filters and echoes, then an Output. Press New to start one; "
                         "it is saved in the game's sounds folder.");
        if (!v.error.empty()) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s", v.error.c_str());
        gui::end();
        return;
    }
    if (ui::button(nf::CodSave, "Save", "Writes sounds/<name>.sound.json in the game's folder.")) {
        std::error_code ec;
        fs::create_directories(fs::path(v.path).parent_path(), ec);
        std::ofstream out(v.path);
        out << v.graph.dump(2) << "\n";
        if (out) {
            v.dirty = false;
            v.error.clear();
            log::get(name())->info("Sound graph saved: {}", v.path);
        } else {
            v.error = "can't write " + v.path;
        }
    }
    gui::sameLine();
    if (ui::button(nf::CodDiscard, "Undo", "Takes the last change back.") && !v.undo.empty()) {
        v.redo.push_back(v.graph);
        v.graph = v.undo.back();
        v.undo.pop_back();
        v.dirty = true;
        rebuildWave(v);
    }
    gui::sameLine();
    if (ui::button(nf::CodRedo, "Redo", "Puts back what Undo took.") && !v.redo.empty()) {
        v.undo.push_back(v.graph);
        v.graph = v.redo.back();
        v.redo.pop_back();
        v.dirty = true;
        rebuildWave(v);
    }
    gui::sameLine();
    if (ui::button(nf::CodDebugStart, "Play", "Renders the sound and plays it.") && audio) {
        if (v.voice) audio->mixer().stop(v.voice);
        VoiceDesc d;
        d.sound = std::make_shared<const SoundBuffer>(sound::render(v.graph));
        d.spatial = false;
        d.category = SoundCategory::Ui;
        v.voice = audio->mixer().play(d);
    }
    gui::sameLine();
    if (ui::button(nf::CodDebugStop, "Stop", "Stops it.") && audio && v.voice) audio->mixer().stop(v.voice);
    gui::sameLine();
    gui::textDisabled("%s%s, %.2f s", fs::path(v.path).filename().string().c_str(), v.dirty ? " *" : "", static_cast<double>(v.seconds));
    if (!v.error.empty()) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s", v.error.c_str());

    float duration = v.graph.value("duration", 1.0f);
    gui::setNextItemWidth(fs * 10.0f);
    if (gui::sliderFloat("Length (s)", &duration, 0.05f, 10.0f, "%.2f"))
        apply(v, [&](json& g) { g["duration"] = std::round(duration * 100.0f) / 100.0f; });
    ui::tip("How long it is rendered.");
    if (!v.wave.empty()) gui::plotLines("##wave", v.wave.data(), int(v.wave.size()), 0, "loudness", 0.0f, 1.0f, glm::vec2(0.0f, fs * 4.0f));

    // ---- left: the nodes; right: the picked node ----
    if (gui::beginChild("##nodes", glm::vec2(fs * 15.0f, 0.0f), gui::ChildFlags::Borders)) {
        for (const json& n : v.graph["nodes"]) {
            const std::string id = n.value("id", std::string()), type = n.value("type", std::string());
            const sound::NodeType* t = sound::nodeType(type);
            std::string label = id + "  (" + (t ? t->label : type) + ")";
            if (gui::selectable(label.c_str(), id == v.picked)) v.picked = id;
            if (t) ui::itemTip("%s", t->tip);
        }
        gui::separator();
        std::vector<const char*> names;
        for (const sound::NodeType& t : sound::nodeTypes())
            if (std::string(t.type) != "output") names.push_back(t.label);
        gui::setNextItemWidth(fs * 9.0f);
        gui::combo("##addtype", &v.addType, names.data(), int(names.size()));
        gui::sameLine();
        if (ui::button(nf::CodAdd, "Add", "Adds a node of that kind.")) {
            const sound::NodeType* t = nullptr;
            int k = 0;
            for (const sound::NodeType& x : sound::nodeTypes()) {
                if (std::string(x.type) == "output") continue;
                if (k++ == v.addType) t = &x;
            }
            if (t) {
                apply(v, [&](json& g) {
                    const std::string id = freshId(g, t->type);
                    json n = { { "id", id }, { "type", t->type } };
                    if (!std::string(t->inputs).empty()) {
                        std::string first;
                        for (const json& o : g["nodes"])
                            if (o.value("type", std::string()) != "output") {
                                first = o.value("id", std::string());
                                break;
                            }
                        if (std::string(t->inputs).find("list") != std::string::npos) n["in"] = json::array({ first });
                        else n["in"] = first;
                    }
                    g["nodes"].push_back(n);
                    v.picked = id;
                });
            }
        }
        ui::tip("A new node starts with its input on the first node; link it where you want it.");
    }
    gui::endChild();
    gui::sameLine();
    gui::beginGroup();
    const json* picked = nodeById(v.graph, v.picked);
    if (!picked) {
        gui::textDisabled("Pick a node.");
    } else {
        const std::string id = v.picked, type = picked->value("type", std::string());
        const sound::NodeType* t = sound::nodeType(type);
        ui::heading(nf::SetiAudio, (id + "  -  " + (t ? t->label : type)).c_str());
        if (t) gui::textWrapped("%s", t->tip);
        if (t) {
            for (const sound::NodeParam& p : t->params) {
                gui::pushId(p.key);
                const json& cur = picked->contains(p.key) ? (*picked)[p.key] : json();
                const bool linked = cur.is_object() && cur.contains("from");
                float value = cur.is_number() ? cur.get<float>() : p.fallback;
                gui::setNextItemWidth(fs * 11.0f);
                if (linked) {
                    // a link: which node moves it
                    std::string from = cur["from"].get<std::string>();
                    if (gui::beginCombo(p.key, ("from " + from).c_str())) {
                        for (const json& o : v.graph["nodes"]) {
                            const std::string oid = o.value("id", std::string());
                            if (oid != id && o.value("type", std::string()) != "output" && gui::selectable(oid.c_str(), oid == from))
                                apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = json{ { "from", oid } }; });
                        }
                        gui::endCombo();
                    }
                    gui::sameLine();
                    if (gui::smallButton("number")) apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = value; });
                    ui::itemTip("%s", "Back to a plain number.");
                } else {
                    const bool wide = p.max - p.min > 100.0f;
                    if (wide ? gui::dragFloat(p.key, &value, std::max(0.5f, (p.max - p.min) * 0.002f), p.min, p.max, "%.2f")
                             : gui::sliderFloat(p.key, &value, p.min, p.max, "%.3f")) {
                        value = std::clamp(value, p.min, p.max);
                        apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = value; });
                    }
                    if (p.signal) {
                        gui::sameLine();
                        if (gui::smallButton("link")) {
                            std::string first;
                            for (const json& o : v.graph["nodes"])
                                if (o.value("id", std::string()) != id && o.value("type", std::string()) != "output") {
                                    first = o.value("id", std::string());
                                    break;
                                }
                            if (!first.empty()) apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = json{ { "from", first } }; });
                        }
                        ui::itemTip("%s", "Lets another node move this (an envelope sweeping a pitch, a slow tone for vibrato).");
                    }
                }
                ui::itemTip("%s", p.tip);
                gui::popId();
            }
            // the choice (wave, colour, filter mode)
            const std::string choice = t->choice;
            if (!choice.empty()) {
                const size_t colon = choice.find(':');
                const std::string key = choice.substr(0, colon);
                std::vector<std::string> values;
                for (size_t pos = colon + 1; pos < choice.size();) {
                    size_t comma = choice.find(',', pos);
                    if (comma == std::string::npos) comma = choice.size();
                    std::string w = choice.substr(pos, comma - pos);
                    while (!w.empty() && w.front() == ' ') w.erase(w.begin());
                    values.push_back(w);
                    pos = comma + 1;
                }
                const std::string now = picked->value(key, values.empty() ? std::string() : values[0]);
                gui::setNextItemWidth(fs * 11.0f);
                if (gui::beginCombo(key.c_str(), now.c_str())) {
                    for (const std::string& w : values)
                        if (gui::selectable(w.c_str(), w == now)) apply(v, [&](json& g) { (*nodeById(g, id))[key] = w; });
                    gui::endCombo();
                }
            }
            // the input(s)
            if (!std::string(t->inputs).empty()) {
                const bool list = std::string(t->inputs).find("list") != std::string::npos;
                if (!list) {
                    const std::string now = picked->value("in", std::string());
                    gui::setNextItemWidth(fs * 11.0f);
                    if (gui::beginCombo("in", now.c_str())) {
                        for (const json& o : v.graph["nodes"]) {
                            const std::string oid = o.value("id", std::string());
                            if (oid != id && o.value("type", std::string()) != "output" && gui::selectable(oid.c_str(), oid == now))
                                apply(v, [&](json& g) { (*nodeById(g, id))["in"] = oid; });
                        }
                        gui::endCombo();
                    }
                    ui::itemTip("%s", "Which node's sound goes in.");
                } else {
                    gui::textDisabled("in (what is mixed):");
                    for (const json& o : v.graph["nodes"]) {
                        const std::string oid = o.value("id", std::string());
                        if (oid == id || o.value("type", std::string()) == "output") continue;
                        bool on = false;
                        if (picked->contains("in"))
                            for (const json& s : (*picked)["in"])
                                if (s == oid) on = true;
                        gui::pushId(oid.c_str());
                        if (gui::checkbox(oid.c_str(), &on))
                            apply(v, [&](json& g) {
                                json& in = (*nodeById(g, id))["in"];
                                json next = json::array();
                                for (const json& s : in)
                                    if (s != oid) next.push_back(s);
                                if (on) next.push_back(oid);
                                in = next;
                            });
                        gui::popId();
                    }
                }
            }
        }
        if (type != "output" && ui::button(nf::CodTrash, "Remove node", "Removes it; what pointed at it is pointed at its input, or the edit is refused.")) {
            apply(v, [&](json& g) {
                std::string through = picked->value("in", std::string());
                if (picked->contains("in") && (*picked)["in"].is_array()) through.clear();
                json nodes = json::array();
                for (const json& n : g["nodes"])
                    if (n.value("id", std::string()) != id) nodes.push_back(n);
                g["nodes"] = nodes;
                for (json& n : g["nodes"]) {
                    if (n.value("in", std::string()) == id && !through.empty()) n["in"] = through;
                }
            });
            v.picked.clear();
        }
    }
    gui::endGroup();
    gui::end();
}

} // namespace kke
