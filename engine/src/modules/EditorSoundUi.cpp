// The editor's Sound Graph tool (task 158-38, docs/SOUND_GRAPH.md): a sound built from nodes. Pick a node, change
// its settings (a number, or a link to another node that moves it), add and remove nodes, press Play to hear it,
// see its wave, and Save it as sounds/<name>.sound.json in the game's folder. Every edit is checked by
// khy::sound::check() first; a problem is named and nothing changes.
#include "khy/Parse.h"
#include "EditorJsonStep.h"
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorGraph.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/SoundGraph.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/ScriptModule.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace nf = ui::icons::nf;
using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

struct SoundView {
    json graph;
    std::string path, error, picked;
    bool open = false, dirty = false;
    std::vector<json> undo, redo;
    json kept; // editor::replaceKeepingOld
    uint32_t voice = 0;
    std::vector<float> wave; // peaks for the picture
    float seconds = 0;
    int addType = 1;
    editor::GraphCanvas canvas{ glm::vec2(12.0f, 12.0f), 1.0f }; // scroll and zoom (the wheel), as the Graph tab's
    std::string dragNode;           // the node being moved
    std::string linkFrom;           // a link being drawn from this node's output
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
    const std::string folder = scripts ? scripts->projectFolder() : std::string();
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
    editor::replaceKeepingOld(v.graph, std::move(next), true, v.undo, v.kept);
    v.redo.clear();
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

// ---- the drawn canvas: nodes as boxes, links as curves --------------------------------------------------------------
// A node box: a title row, an "in" row when it takes a sound, one row per setting. Output dot on the right of the title,
// input dots on the left of the rows that can take a link. Click an output dot, then an input dot, to link; right-click an
// input dot to take its link away (a setting goes back to a number); drag a box to move it (x and y are kept in the file).
struct Port {
    std::string node, key; // key: "in" or a setting
    glm::vec2 at{ 0, 0 };
};

struct Box {
    std::string id;
    glm::vec2 min{ 0, 0 }, max{ 0, 0 };
    glm::vec2 out{ 0, 0 };
};

void drawCanvas(SoundView& v, glm::vec2 size, float fs, const std::function<bool(const std::function<void(json&)>&)>& edit) {
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##soundCanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight);
    const bool hovered = gui::isItemHovered();
    dl.pushClipRect(o, glm::vec2(o.x + size.x, o.y + size.y), true);
    dl.addRectFilled(o, glm::vec2(o.x + size.x, o.y + size.y), ui::colour(ui::Colour::Night));
    const json& nodes = v.graph["nodes"];
    // Canvas units are points at zoom 1; everything drawn is scaled by the zoom, text too (`zs`).
    const float z = v.canvas.zoom, zs = fs * z;
    const float boxW = zs * 10.5f, rowH = zs * 1.35f, gap = fs * 2.2f;
    gui::Font* font = gui::font();
    auto text = [&](glm::vec2 at, uint32_t col, const std::string& t) { dl.addText(font, zs, at, col, t.c_str()); };

    // Automatic places for nodes that have none: left to right by how far they are from a source.
    std::map<std::string, int> depth;
    std::function<int(const std::string&)> depthOf = [&](const std::string& id) -> int {
        auto it = depth.find(id);
        if (it != depth.end()) return it->second;
        depth[id] = 0;
        const json* n = nodeById(v.graph, id);
        int d = 0;
        if (n) {
            for (auto k = n->begin(); k != n->end(); ++k) {
                if (k.value().is_object() && k.value().contains("from")) d = std::max(d, depthOf(k.value()["from"].get<std::string>()) + 1);
                if (k.key() == "in") {
                    if (k.value().is_string()) d = std::max(d, depthOf(k.value().get<std::string>()) + 1);
                    else if (k.value().is_array())
                        for (const json& x : k.value()) d = std::max(d, depthOf(x.get<std::string>()) + 1);
                }
            }
        }
        return depth[id] = d;
    };
    std::map<int, int> perLayer;
    std::vector<Box> boxes;
    std::vector<Port> ports;
    auto boxOf = [&](const std::string& id) -> const Box* {
        for (const Box& b : boxes)
            if (b.id == id) return &b;
        return nullptr;
    };
    for (const json& n : nodes) {
        const std::string id = n.value("id", std::string()), type = n.value("type", std::string());
        const sound::NodeType* t = sound::nodeType(type);
        const int layer = depthOf(id), slot = perLayer[layer]++;
        float x = n.contains("x") && n["x"].is_number() ? n["x"].get<float>() : float(layer) * (fs * 10.5f + gap);
        float y = n.contains("y") && n["y"].is_number() ? n["y"].get<float>() : float(slot) * fs * 9.0f;
        const size_t rows = 1 + (t && !std::string(t->inputs).empty() ? 1 : 0) + (t ? t->params.size() : 0);
        Box b;
        b.id = id;
        b.min = v.canvas.toScreen(glm::vec2(x, y), o);
        b.max = glm::vec2(b.min.x + boxW, b.min.y + rowH * float(rows) + zs * 0.4f);
        b.out = glm::vec2(b.max.x, b.min.y + rowH * 0.5f);
        boxes.push_back(b);
    }
    // ports
    for (size_t i = 0; i < nodes.size(); ++i) {
        const json& n = nodes[i];
        const sound::NodeType* t = sound::nodeType(n.value("type", std::string()));
        if (!t) continue;
        float row = 1.0f;
        if (!std::string(t->inputs).empty()) {
            ports.push_back({ boxes[i].id, "in", glm::vec2(boxes[i].min.x, boxes[i].min.y + rowH * (row + 0.5f)) });
            row += 1.0f;
        }
        for (const sound::NodeParam& p : t->params) {
            if (p.signal) ports.push_back({ boxes[i].id, p.key, glm::vec2(boxes[i].min.x, boxes[i].min.y + rowH * (row + 0.5f)) });
            row += 1.0f;
        }
    }
    const glm::vec2 mouse = gui::mousePos();
    auto near = [&](glm::vec2 a, glm::vec2 b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) < zs * zs * 0.35f; };
    auto portAt = [&](glm::vec2 m) -> const Port* {
        for (const Port& p : ports)
            if (near(p.at, m)) return &p;
        return nullptr;
    };
    auto outputAt = [&](glm::vec2 m) -> const Box* {
        for (const Box& b : boxes)
            if (near(b.out, m)) return &b;
        return nullptr;
    };

    // links
    const uint32_t wire = ui::colour(ui::Colour::Muted), hot = ui::colour(ui::Colour::Orange);
    auto link = [&](const std::string& from, const Port& to, uint32_t col) {
        const Box* f = boxOf(from);
        if (!f) return;
        const float d = std::max(zs * 2.0f, std::fabs(to.at.x - f->out.x) * 0.5f);
        dl.addBezierCubic(f->out, glm::vec2(f->out.x + d, f->out.y), glm::vec2(to.at.x - d, to.at.y), to.at, col, 2.0f);
    };
    for (const json& n : nodes) {
        const std::string id = n.value("id", std::string());
        for (auto k = n.begin(); k != n.end(); ++k) {
            const Port* to = nullptr;
            for (const Port& p : ports)
                if (p.node == id && p.key == k.key()) to = &p;
            if (!to) continue;
            const bool sel = v.picked == id;
            if (k.value().is_object() && k.value().contains("from")) link(k.value()["from"].get<std::string>(), *to, sel ? hot : wire);
            else if (k.key() == "in" && k.value().is_string()) link(k.value().get<std::string>(), *to, sel ? hot : wire);
            else if (k.key() == "in" && k.value().is_array())
                for (const json& x : k.value()) link(x.get<std::string>(), *to, sel ? hot : wire);
        }
    }
    // boxes
    for (size_t i = 0; i < nodes.size(); ++i) {
        const json& n = nodes[i];
        const Box& b = boxes[i];
        const sound::NodeType* t = sound::nodeType(n.value("type", std::string()));
        const bool sel = b.id == v.picked;
        dl.addRectFilled(b.min, b.max, ui::colour(ui::Colour::Panel), zs * 0.3f);
        dl.addRectFilled(b.min, glm::vec2(b.max.x, b.min.y + rowH), ui::colour(sel ? ui::Colour::Violet : ui::Colour::Plum), zs * 0.3f);
        dl.addRect(b.min, b.max, ui::colour(sel ? ui::Colour::Orange : ui::Colour::Slate), zs * 0.3f, sel ? 2.0f : 1.0f);
        const std::string head = b.id + "  " + (t ? t->label : "?");
        text(glm::vec2(b.min.x + zs * 0.5f, b.min.y + zs * 0.15f), ui::colour(ui::Colour::Mist), head);
        const bool pendingFrom = v.linkFrom == b.id;
        dl.addCircleFilled(b.out, zs * 0.4f, ui::colour(pendingFrom ? ui::Colour::Orange : ui::Colour::Lime));
        if (!t) continue;
        float row = 1.0f;
        if (!std::string(t->inputs).empty()) {
            std::string in = n.contains("in") && n["in"].is_string() ? n["in"].get<std::string>() : std::string();
            if (n.contains("in") && n["in"].is_array()) {
                for (const json& x : n["in"]) in += (in.empty() ? "" : "+") + x.get<std::string>();
            }
            text(glm::vec2(b.min.x + zs * 0.7f, b.min.y + rowH * row + zs * 0.15f), ui::colour(ui::Colour::Muted), "in  " + in);
            row += 1.0f;
        }
        for (const sound::NodeParam& p : t->params) {
            std::string val;
            if (n.contains(p.key) && n[p.key].is_object()) val = "< " + n[p.key].value("from", std::string());
            else {
                char buf[32];
                std::snprintf(buf, sizeof buf, "%g", n.contains(p.key) && n[p.key].is_number() ? n[p.key].get<double>() : double(p.fallback));
                val = buf;
            }
            text(glm::vec2(b.min.x + zs * 0.7f, b.min.y + rowH * row + zs * 0.15f), ui::colour(ui::Colour::Mist), std::string(p.key) + "  " + val);
            row += 1.0f;
        }
    }
    for (const Port& p : ports) {
        const bool lit = near(p.at, mouse) && v.linkFrom != "";
        dl.addCircleFilled(p.at, zs * 0.35f, ui::colour(lit ? ui::Colour::Orange : ui::Colour::Cyan));
    }
    if (!v.linkFrom.empty())
        if (const Box* f = boxOf(v.linkFrom)) dl.addBezierCubic(f->out, glm::vec2(f->out.x + zs * 3.0f, f->out.y), glm::vec2(mouse.x - zs * 3.0f, mouse.y), mouse, hot, 2.0f);
    dl.popClipRect();

    // mouse
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        if (const Box* out = outputAt(mouse)) {
            v.linkFrom = out->id;
        } else if (const Port* in = portAt(mouse); in && !v.linkFrom.empty()) {
            const std::string from = v.linkFrom, node = in->node, key = in->key;
            edit([&](json& g) {
                json* n = nodeById(g, node);
                if (!n) return;
                if (key == "in") {
                    if ((*n)["in"].is_array()) {
                        bool have = false;
                        for (const json& x : (*n)["in"]) have = have || x == from;
                        if (!have) (*n)["in"].push_back(from);
                    } else {
                        (*n)["in"] = from;
                    }
                } else {
                    (*n)[key] = json{ { "from", from } };
                }
            });
            v.linkFrom.clear();
        } else {
            v.linkFrom.clear();
            v.dragNode.clear();
            for (size_t i = boxes.size(); i-- > 0;)
                if (mouse.x >= boxes[i].min.x && mouse.x <= boxes[i].max.x && mouse.y >= boxes[i].min.y && mouse.y <= boxes[i].max.y) {
                    v.picked = boxes[i].id;
                    v.dragNode = boxes[i].id;
                    break;
                }
        }
    }
    if (hovered && gui::isMouseClicked(khy::MouseButton::Right)) {
        if (const Port* in = portAt(mouse)) { // take the link away
            const std::string node = in->node, key = in->key;
            edit([&](json& g) {
                json* n = nodeById(g, node);
                if (!n) return;
                if (key == "in") {
                    if ((*n)["in"].is_array() && !(*n)["in"].empty()) (*n)["in"].erase((*n)["in"].size() - 1);
                } else if ((*n)[key].is_object()) {
                    (*n)[key] = 0.0;
                    for (const sound::NodeParam& p : sound::nodeType((*n)["type"].get<std::string>())->params)
                        if (key == p.key) (*n)[key] = p.fallback;
                }
            });
        }
    }
    if (!gui::isMouseDown(khy::MouseButton::Left)) v.dragNode.clear();
    if (!v.dragNode.empty() && gui::isMouseDragging(khy::MouseButton::Left, 2.0f)) {
        const glm::vec2 d = gui::mouseDelta();
        if (json* n = nodeById(v.graph, v.dragNode)) {
            const Box* b = boxOf(v.dragNode);
            const glm::vec2 at = b ? v.canvas.toCanvas(b->min + d, o) : d / z;
            (*n)["x"] = at.x;
            (*n)["y"] = at.y;
            v.dirty = true;
        }
    } else if (gui::isItemActive() && gui::isMouseDragging(khy::MouseButton::Right)) {
        v.canvas.pan += gui::mouseDelta() / z;
    }
    // The wheel zooms around the mouse (25% to 250%), as on the Graph tab; the text grows with the boxes.
    if (hovered && gui::mouseWheel() != 0.0f) v.canvas.zoomAround(gui::mouseWheel(), mouse, o);
}

} // namespace

bool EditorModule::soundUnsaved() const { return sv().open && sv().dirty; }

bool EditorModule::soundSave(std::string* message) {
    SoundView& v = sv();
    std::error_code ec;
    khy::isolation::makeFolders(fs::path(v.path).parent_path(), ec);
    khy::isolation::ofstream out(v.path);
    out << v.graph.dump(2) << "\n";
    const bool ok = bool(out);
    if (ok) v.dirty = false;
    v.error = ok ? std::string() : "can't write " + v.path;
    const std::string said = ok ? "Saved the sound to " + v.path : "Sound not saved: " + v.error;
    log::get(name())->info("{}", said);
    if (message) *message = said;
    return ok;
}

bool EditorModule::showSoundGraph() {
    openView(Workspace::Procedural, editor_windows::kSound);
    m_showSound = true;
    focusWindow(editor_windows::kSound);
    return true;
}

// KHY_EDITOR_SOUND=<file.sound.json> and KHY_EDITOR_SOUND_STEP=new,add:filter,pick:f,setfreq,save: opens the tool on a new sound
// and does those edits, one every 10 frames, for the pictures of task 158-38.
void EditorModule::soundGraphTick() {
    const char* file = dev::env("KHY_EDITOR_SOUND");
    const char* steps = dev::env("KHY_EDITOR_SOUND_STEP");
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
    } else if (step.rfind("move:", 0) == 0) { // move:node=x,y
        const std::string rest = step.substr(5);
        const size_t eq = rest.find('='), c = rest.find(',', eq == std::string::npos ? 0 : eq);
        if (eq != std::string::npos && c != std::string::npos)
            if (json* n = nodeById(v.graph, rest.substr(0, eq))) {
                (*n)["x"] = khy::toDouble(rest.c_str() + eq + 1);
                (*n)["y"] = khy::toDouble(rest.c_str() + c + 1);
                v.dirty = true;
            }
    } else if (step.rfind("link:", 0) == 0) { // link:from>node.key  (key: in, or a setting)
        const std::string rest = step.substr(5);
        const size_t gt = rest.find('>'), dot = rest.find('.', gt == std::string::npos ? 0 : gt);
        if (gt != std::string::npos && dot != std::string::npos) {
            const std::string from = rest.substr(0, gt), node = rest.substr(gt + 1, dot - gt - 1), key = rest.substr(dot + 1);
            apply(v, [&](json& g) {
                if (json* n = nodeById(g, node)) (*n)[key] = key == "in" ? json(from) : json{ { "from", from } };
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
        soundSave(nullptr);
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

    // ---- how hits between bodies sound (AudioModule::Settings, the same as Lua audio.impacts) ----
    if (audio && gui::collapsingHeader("Impact sounds")) {
        AudioModule::Settings& st = audio->settings;
        gui::checkbox("Loudness from energy", &st.impactByEnergy);
        ui::tip("On: a hit is as loud as the energy it took (half the mass times the speed squared, on a log scale), so a "
                "splinter ticks and a beam booms. Off: from the closing speed alone.");
        gui::dragFloat("Quiet at (J)", &st.impactQuietJoules, 0.01f, 0.0001f, 100.0f, "%.3f J");
        ui::tip("Hits with less energy than this make no sound.");
        gui::dragFloat("Full at (J)", &st.impactFullJoules, 1.0f, st.impactQuietJoules * 1.01f, 100000.0f, "%.0f J");
        ui::tip("Hits with this much energy or more play at full loudness.");
        gui::dragFloat("Pitch mass (kg)", &st.impactPitchMass, 0.1f, 0.001f, 10000.0f, "%.1f kg");
        ui::tip("A body this heavy plays its sound at its own pitch; lighter ones higher, heavier ones lower (mass to the -1/6).");
        gui::sliderFloat("Lowest pitch", &st.impactPitchLow, 0.25f, 1.0f, "%.2f");
        gui::sliderFloat("Highest pitch", &st.impactPitchHigh, 1.0f, 4.0f, "%.2f");
        gui::sliderInt("Per material a frame", &st.impactsPerMaterial, 0, 64);
        ui::tip("At most this many hits of one material start a sound in one frame (the loudest first): a falling wall is a "
                "few big knocks, not a hundred pings. 0: no limit.");
        gui::sliderFloat("Body cooldown (s)", &st.bodyCooldown, 0.0f, 2.0f, "%.2f s");
        ui::tip("A body that just made a sound waits this long before its next one: a piece rattling to rest does not ping.");
        // Row 28: destruction sounds, each kind with its own volume (the same as Lua audio.impacts).
        gui::separator();
        gui::checkbox("Breaking sounds", &st.breakSounds);
        ui::tip("Breakables coming apart crumble (stone, brick, concrete, plaster), splinter (wood) or shatter (glass): the "
                "library's break.<kind>, as loud as the pieces that came loose are heavy.");
        gui::sliderInt("Breaks a frame", &st.maxBreaksPerFrame, 0, 16);
        ui::tip("At most this many breaking sounds start in one frame, the heaviest first; breaks of one kind close together are one.");
        gui::sliderFloat("Impact volume", &st.impactVolume, 0.0f, 2.0f, "x%.2f");
        ui::tip("Things hitting each other (impact.*). 0: off, 1: as recorded.");
        gui::sliderFloat("Crumbling volume", &st.crumbleVolume, 0.0f, 2.0f, "x%.2f");
        ui::tip("Walls, wood and metal coming apart (break.*, not glass).");
        gui::sliderFloat("Glass volume", &st.glassVolume, 0.0f, 2.0f, "x%.2f");
        ui::tip("Glass breaking (break.glass).");
        gui::sliderFloat("Gunfire volume", &st.gunfireVolume, 0.0f, 2.0f, "x%.2f");
        ui::tip("Gunshots, reloads and dry fire (gun.*, and a game's own <game>.gun.*).");
        gui::sliderFloat("Explosion volume", &st.explosionVolume, 0.0f, 2.0f, "x%.2f");
        ui::tip("Explosions (explosion, and any event named with it).");
    }

    // ---- how a hit feels on screen (khy/ImpactFeedback.h, the same as Lua impact.define) ----
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (scripts && gui::collapsingHeader("Hit feel")) {
        ImpactFeedback& feel = scripts->impactFeedback();
        ui::tip("Each kind of hit a game's impact.hit uses: the camera's shake and kick, the hit-stop and speed lines, at "
                "force 1. A script's impact.define sets them too (the last one wins).");
        for (auto& [name, k] : feel.kinds) {
            if (!gui::treeNode(name.c_str())) continue; // a section, not a tree list
            gui::pushId(name.c_str());
            gui::sliderFloat("Shake", &k.shake, 0.0f, 1.0f, "%.2f");
            gui::sliderFloat("Shake seconds", &k.shakeSeconds, 0.02f, 2.0f, "%.2f s");
            gui::sliderFloat("Kick", &k.kick, 0.0f, 15.0f, "%.1f deg");
            ui::tip("The view jolts this far away from the face it hit (along the hit's normal), then springs back.");
            gui::sliderFloat("Kick seconds", &k.kickSeconds, 0.02f, 2.0f, "%.2f s");
            gui::sliderFloat("FOV punch", &k.fovPunch, 0.0f, 20.0f, "%.1f deg");
            ui::tip("The field of view widens this much at the kick's peak.");
            gui::sliderFloat("Hit-stop", &k.hitStop, 0.0f, 0.5f, "%.2f s");
            gui::sliderFloat("Hit-stop from force", &k.hitStopFrom, 0.0f, 1.0f, "%.2f");
            gui::sliderFloat("Speed lines", &k.lines, 0.0f, 1.0f, "%.2f");
            gui::popId();
            gui::treePop();
        }
        gui::sliderFloat("All shake and kick", &feel.scales.shake, 0.0f, 2.0f, "x%.2f");
        gui::sliderFloat("All hit-stops", &feel.scales.hitStop, 0.0f, 2.0f, "x%.2f");
    }

    // ---- top row: pick, new, save, undo, redo, play ----
    gui::setNextItemWidth(fs * 14.0f);
    if (gui::beginCombo("##sound", v.open ? fs::path(v.path).filename().string().c_str() : "No sound open")) {
        const std::vector<fs::path> saved = savedSounds(m_app);
        // An empty list read as a list that did not open (b56 sweep): say why it is empty and what fills it.
        if (saved.empty()) gui::textDisabled("No saved sounds yet: type a name beside this list and press New.");
        for (const fs::path& f : saved) {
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
    if (ui::button(tb::FilePlus, "New", "Starts a new sound (a plucked tone) with the name beside it, or that name and a number when the game has such a sound.") && !folder.empty()) {
        if (v.dirty) {
            v.error = "Save or revert before starting another.";
        } else {
            std::string stem = v.name[0] ? v.name : "sound";
            for (char& c : stem)
                if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
            stem = editor::freeStem(folder, stem, ".sound.json"); // a sound saved with that name stays as it is
            openSoundDoc(v, sound::newGraph(stem), (folder / (stem + ".sound.json")).string(), true);
        }
    }
    if (!v.open) {
        ui::emptyState(tb::Volume, "No sound open", "A sound is a few nodes joined: a tone, a shape over time (envelope), filters and echoes, "
                                                     "then an Output. Press New above to start one; it is saved in the game's sounds folder.");
        if (!v.error.empty()) ui::message(ui::Colour::Bad, v.error.c_str());
        gui::end();
        return;
    }
    if (ui::button(tb::DeviceFloppy, "Save", "Writes sounds/<name>.sound.json in the game's folder.")) {
        soundSave(nullptr);
    }
    gui::sameLine();
    // Greyed with nothing to take back or put back (U3 sweep b54: Redo looked ready with nothing to redo).
    gui::beginDisabled(v.undo.empty());
    if (ui::button(tb::ArrowBackUp, "Undo", v.undo.empty() ? "Greyed: no change to take back yet." : "Takes the last change back.") && !v.undo.empty()) {
        v.redo.push_back(v.graph);
        v.graph = v.undo.back();
        v.undo.pop_back();
        v.dirty = true;
        rebuildWave(v);
    }
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(v.redo.empty());
    if (ui::button(tb::ArrowForwardUp, "Redo", v.redo.empty() ? "Greyed: Undo has taken nothing back to put back." : "Puts back what Undo took.") && !v.redo.empty()) {
        v.undo.push_back(v.graph);
        v.graph = v.redo.back();
        v.redo.pop_back();
        v.dirty = true;
        rebuildWave(v);
    }
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::PlayerPlay, "Play", "Renders the sound and plays it.") && audio) {
        if (v.voice) audio->mixer().stop(v.voice);
        VoiceDesc d;
        d.sound = std::make_shared<const SoundBuffer>(sound::render(v.graph));
        d.spatial = false;
        d.category = SoundCategory::Ui;
        v.voice = audio->mixer().play(d);
    }
    gui::sameLine();
    if (ui::button(tb::PlayerStop, "Stop", "Stops it.") && audio && v.voice) audio->mixer().stop(v.voice);
    gui::sameLine();
    gui::textDisabled("%s%s, %.2f s", fs::path(v.path).filename().string().c_str(), v.dirty ? " *" : "", static_cast<double>(v.seconds));
    if (!v.error.empty()) ui::message(ui::Colour::Bad, v.error.c_str());

    // ---- left: the canvas; right: the sound and the picked node (one column under the other when narrow) ----
    // docs/editor-ui-guidelines.md rules 1 and 2: the panel's whole width, two columns when it is wide.
    const float bodyH = gui::contentRegionAvail().y;
    ui::beginSplit("##soundSplit", 18.0f, 0.62f);
    {
        const float addRow = gui::frameHeight() + gui::style().itemSpacing.y * 2.0f;
        const float canvasH = ui::splitIsWide() ? std::max(fs * 8.0f, bodyH - addRow - gui::style().itemSpacing.y) : std::max(fs * 14.0f, bodyH * 0.55f);
        drawCanvas(v, glm::vec2(gui::contentRegionAvail().x, canvasH), fs,
                   [&](const std::function<void(json&)>& e) { return apply(v, e); });
        ui::tip("Drag a box to move it. Click a green output dot, then a blue input dot, to link. Right-click an input dot to take its link away. "
                "Right-drag moves the view; the wheel zooms (25% to 250%) around the mouse, text with it.");
        std::vector<const char*> names;
        for (const sound::NodeType& t : sound::nodeTypes())
            if (std::string(t.type) != "output") names.push_back(t.label);
        ui::fillNext(gui::calcTextSize("Add").x + fs * 2.5f + gui::style().framePadding.x * 2.0f);
        gui::combo("##addtype", &v.addType, names.data(), int(names.size()));
        ui::tip("The kind of node Add makes.");
        gui::sameLine();
        if (ui::button(tb::Plus, "Add", "Adds a node of that kind.")) {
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
    ui::splitNext();
    char summary[48];
    std::snprintf(summary, sizeof summary, "%.2f s", static_cast<double>(v.graph.value("duration", 1.0f)));
    if (ui::section(tb::Volume, "Sound", true, "The whole sound: how long it is rendered and how loud it is over time.", summary)) {
        if (ui::beginProps("##soundProps")) {
            float duration = v.graph.value("duration", 1.0f);
            ui::prop("Length", "How long it is rendered, in seconds.");
            if (gui::sliderFloat("##length", &duration, 0.05f, 10.0f, "%.2f s"))
                apply(v, [&](json& g) { g["duration"] = std::round(duration * 100.0f) / 100.0f; });
            ui::tip("How long it is rendered.");
            ui::endProps();
        }
        static float waveH = 0.0f;
        if (waveH <= 0.0f) waveH = fs * 4.0f;
        if (!v.wave.empty()) {
            gui::plotLines("##wave", v.wave.data(), int(v.wave.size()), 0, "loudness", 0.0f, 1.0f, glm::vec2(-1.0f, waveH));
            ui::tip("How loud it is over time (the peaks of the rendered sound).");
            ui::resizeHandle("##waveSize", &waveH, fs * 2.0f, fs * 16.0f);
        }
        ui::endSection();
    }
    const json* picked = nodeById(v.graph, v.picked); // stays valid through this frame's changes (editor::replaceKeepingOld)
    if (!picked) {
        ui::emptyState(tb::Point, "No node picked.", "Click a box on the canvas to edit its settings here.");
    } else {
        const std::string id = v.picked, type = picked->value("type", std::string());
        const sound::NodeType* t = sound::nodeType(type);
        const std::string head = id + "  -  " + (t ? t->label : type);
        if (ui::section(nf::SetiAudio, head.c_str(), true, t ? t->tip : "The picked node.", t ? t->label : nullptr)) {
        if (t) ui::hint(t->tip);
        if (t && ui::beginProps("##nodeProps")) {
            for (const sound::NodeParam& p : t->params) {
                gui::pushId(p.key);
                const json& cur = picked->contains(p.key) ? (*picked)[p.key] : json();
                const bool linked = cur.is_object() && cur.contains("from");
                float value = cur.is_number() ? cur.get<float>() : p.fallback;
                ui::prop(p.key, p.tip);
                const float smallW = gui::calcTextSize("number").x + gui::style().framePadding.x * 2.0f + gui::style().itemSpacing.x;
                if (linked || p.signal) ui::fillNext(smallW);
                if (linked) {
                    // a link: which node moves it
                    std::string from = cur["from"].get<std::string>();
                    if (gui::beginCombo("##v", ("from " + from).c_str())) {
                        for (const json& o : v.graph["nodes"]) {
                            const std::string oid = o.value("id", std::string());
                            if (oid != id && o.value("type", std::string()) != "output" && gui::selectable(oid.c_str(), oid == from))
                                apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = json{ { "from", oid } }; });
                        }
                        gui::endCombo();
                    }
                    gui::sameLine();
                    if (gui::smallButton("Number")) apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = value; });
                    ui::itemTip("%s", "Back to a plain number.");
                } else {
                    const bool wide = p.max - p.min > 100.0f;
                    if (wide ? gui::dragFloat("##v", &value, std::max(0.5f, (p.max - p.min) * 0.002f), p.min, p.max, "%.2f")
                             : gui::sliderFloat("##v", &value, p.min, p.max, "%.3f")) {
                        value = std::clamp(value, p.min, p.max);
                        apply(v, [&](json& g) { (*nodeById(g, id))[p.key] = value; });
                    }
                    if (p.signal) {
                        gui::sameLine();
                        if (gui::smallButton("Link")) {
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
                ui::prop(key.c_str(), "Which kind it is.");
                if (gui::beginCombo("##choice", now.c_str())) {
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
                    ui::prop("in", "Which node's sound goes in.");
                    if (gui::beginCombo("##in", now.c_str())) {
                        for (const json& o : v.graph["nodes"]) {
                            const std::string oid = o.value("id", std::string());
                            if (oid != id && o.value("type", std::string()) != "output" && gui::selectable(oid.c_str(), oid == now))
                                apply(v, [&](json& g) { (*nodeById(g, id))["in"] = oid; });
                        }
                        gui::endCombo();
                    }
                    ui::itemTip("%s", "Which node's sound goes in.");
                } else {
                    ui::prop("in", "What is mixed: tick each node whose sound goes in.");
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
            ui::endProps();
        }
        if (type != "output" && ui::button(tb::Trash, "Remove node", "Removes it; what pointed at it is pointed at its input, or the edit is refused.")) {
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
        ui::endSection();
        }
    }
    ui::endSplit();
    gui::end();
}

} // namespace khy
