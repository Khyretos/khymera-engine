// The editor's node graph view (phase 3, docs/EDITOR.md "The node graph
// view"): a graph's nodes, pins and wires on a canvas that pans and zooms,
// built and changed with the mouse (drag a wire out of a pin, Space for the
// node search), with the graph checker's findings drawn on the nodes they
// are about and the Lua it becomes beside it. The layout, hit testing and
// file reading are in khy/EditorGraph.h (tested); this file draws.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/Diagnostic.h"
#include "khy/EditorGraph.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/LuaCheck.h"
#include "khy/MaterialGraph.h"
#include "khy/NodeGraph.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cstring>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include <utility>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
using editor::GraphHit;
using editor::NodeLayout;
using editor::PinLayout;

// Everything the view keeps between frames.
struct GraphViewState {
    std::vector<editor::GraphSource> sources; // every graph of the file last opened (the picker lists them)
    editor::GraphSource shown;                 // the graph on the canvas
    bool has = false;
    bool dirty = false;                        // changed since it was opened or saved

    NodeLibrary library;
    bool libraryMade = false;

    // A material graph (task 220b, khy/MaterialGraph.h): its own nodes, checked by matgraph::check, baked to texture maps
    // instead of becoming Lua. The side panel shows the look (a tile and a lit ball) instead of the Lua.
    bool material = false;
    bool libraryIsMaterial = false;
    matgraph::Maps preview;            // baked small whenever the graph changes
    std::vector<uint32_t> ball;        // the lit ball, kBall x kBall packed colours (0: outside it)
    std::string previewError;
    static constexpr int kPreview = 128, kBall = 56;

    editor::GraphCanvas canvas;
    bool fitPending = true;
    int fitFrames = 0; // a fit is done over a few frames: the page's size settles after it opens
    int level = 0;           // 0: the graph itself; else the id of one of its own blocks, opened
    std::set<int> selected;
    std::vector<NodeLayout> layouts; // this frame's, for the nodes at `level`

    enum class Drag { None, Nodes, Pan, Wire, Box } drag = Drag::None;
    khy::MouseButton dragButton = khy::MouseButton::Left;
    glm::vec2 pressAt{ 0.0f }; // screen
    bool moved = false;
    std::map<int, glm::vec2> startPos;
    std::string before; // the graph's JSON when the drag started: its undo step's "before"
    int wireNode = 0;   // the wire's fixed end while one is dragged out
    std::string wirePin;
    bool wireFromInput = false;

    // The node search (Space, or a wire let go on nothing).
    bool addWanted = false, addJustOpened = false;
    char query[64] = {};
    glm::vec2 addAt{ 0.0f }; // canvas
    int addRow = 0;
    bool addLinks = false;   // link the new node to the wire's fixed end
    int addFromNode = 0;
    std::string addFromPin;
    bool addFromInput = false;
    std::string addBefore;

    // The text field of the inspector being typed in (variables and block pins): which one, and what is typed so far.
    std::string fieldKey;
    std::string fieldText;
    std::string inspectorError; // why the last variable or pin change was refused
    char newVarName[48] = {};

    // Typing a pin's value on the canvas.
    struct ValueBox {
        int node = 0;
        std::string pin;
        glm::vec2 lo{ 0.0f }, hi{ 0.0f }; // screen
    };
    std::vector<ValueBox> valueBoxes; // last frame's
    bool editWanted = false;
    int editNode = 0;
    std::string editPin;
    char editText[160] = {};

    // The checker.
    uint64_t version = 1, checkedVersion = 0;
    bool checkedStrict = false;
    CompiledGraph compiled;
    std::vector<Diagnostic> diags;
    std::vector<LuaToken> tokens;
    std::vector<std::string> luaLines;

    bool showLua = false;
    int luaHoverNode = 0;    // the Lua panel's line under the mouse came from this node
    int focusNode = 0;       // centre the canvas on it next frame
    int menuNode = 0, menuLink = -1;

    std::string hoverKey;    // what the mouse rests on, for the delayed tooltip
    double hoverSince = 0.0;

    std::vector<std::string> files; // the game's files that hold graphs
    double filesAt = -100.0;
    std::string openError;

    editor::GraphHomes homes; // what undo steps belong to
    int home = -1;            // the shown graph's
    // Another graph asked for while this one has unsaved changes: opened after the answer (R38).
    std::function<void()> waiting;
    bool askOpen = false;

    void changed() {
        ++version;
        dirty = true;
    }
};

namespace {

// ---------------------------------------------------------------- colours and icons

ui::Colour kindHue(const NodeDef* def, const GraphNode& node) {
    if (!def) return ui::Colour::Bad;
    if (node.type.rfind("my:", 0) == 0) return ui::Colour::Periwinkle;
    if (node.type.rfind("var:", 0) == 0) return ui::Colour::Magenta;
    switch (def->kind) {
    case NodeDef::Kind::Event: return ui::Colour::Good; // the same colours as the play-to-make editor
    case NodeDef::Kind::Action: return ui::Colour::Info;
    case NodeDef::Kind::Flow: return ui::Colour::Orange;
    case NodeDef::Kind::Value: return ui::Colour::Slate;
    }
    return ui::Colour::Slate;
}

ui::Icon kindIcon(const NodeDef* def, const GraphNode& node) {
    if (!def) return tb::AlertTriangle;
    if (node.type.rfind("my:", 0) == 0) return tb::BoxModel2;
    if (node.type.rfind("var:", 0) == 0) return tb::Forms;
    switch (def->kind) {
    case NodeDef::Kind::Event: return tb::Bolt;
    case NodeDef::Kind::Action: return tb::PlayerPlay;
    case NodeDef::Kind::Flow: return tb::Hierarchy;
    case NodeDef::Kind::Value: return tb::Variable;
    }
    return tb::Variable;
}

const char* kindName(const NodeDef* def, const GraphNode& node) {
    if (!def) return "Unknown node";
    if (node.type.rfind("my:", 0) == 0) return "Your own block";
    if (node.type.rfind("var:", 0) == 0) return "Variable";
    switch (def->kind) {
    case NodeDef::Kind::Event: return "Event: starts a chain";
    case NodeDef::Kind::Action: return "Step: does something, then goes on";
    case NodeDef::Kind::Flow: return "Flow: picks which way to go on";
    case NodeDef::Kind::Value: return "Value: worked out where it is used";
    }
    return "";
}

ui::Colour pinHue(const std::string& type) {
    if (type == "flow") return ui::Colour::Mist;
    if (type == api_type::Thing) return ui::Colour::Orange;
    if (type == api_type::Number) return ui::Colour::Lime;
    if (type == api_type::Text) return ui::Colour::Magenta;
    if (type == api_type::Vec) return ui::Colour::Info;
    if (type == api_type::Bool) return ui::Colour::Bad;
    if (type == api_type::Block) return ui::Colour::Cyan;
    if (type == api_type::Sound) return ui::Colour::Teal;
    if (type == "any") return ui::Colour::Slate;
    return ui::Colour::Periwinkle;
}

const char* typeExplained(const std::string& type) {
    if (type == "flow") return "Flow: the order steps run in. A wire from an arrow out to an arrow in.";
    if (type == api_type::Thing) return "A thing: a placed object (its id).";
    if (type == api_type::Number) return "A number (3, 0.5, -2).";
    if (type == api_type::Text) return "Text (hello).";
    if (type == api_type::Vec) return "A point or direction: three numbers, x y z (1 0 2).";
    if (type == api_type::Bool) return "Yes or no.";
    if (type == api_type::Block) return "A palette block's id (person, crate, bat).";
    if (type == api_type::Sound) return "A sound's name (bonk, wood, metal).";
    if (type == "any") return "Anything.";
    return "A value.";
}

ui::Colour severityHue(Severity s, bool strict) {
    switch (s) {
    case Severity::Error: return ui::Colour::Bad;
    case Severity::Warning: return strict ? ui::Colour::Bad : ui::Colour::Warn;
    case Severity::Info: return ui::Colour::Info;
    case Severity::Hint: return ui::Colour::Muted;
    }
    return ui::Colour::Muted;
}

ui::Icon severityIcon(Severity s) {
    switch (s) {
    case Severity::Error: return tb::CircleX;
    case Severity::Warning: return tb::AlertTriangle;
    case Severity::Info: return tb::InfoCircle;
    case Severity::Hint: return tb::Bulb;
    }
    return tb::InfoCircle;
}

ui::Colour tokenHue(LuaTokenKind k) {
    switch (k) {
    case LuaTokenKind::Keyword: return ui::Colour::Magenta;
    case LuaTokenKind::String: return ui::Colour::Lime;
    case LuaTokenKind::Number: return ui::Colour::Cyan;
    case LuaTokenKind::Comment: return ui::Colour::Muted;
    case LuaTokenKind::Operator: return ui::Colour::Slate;
    case LuaTokenKind::Local: return ui::Colour::Mist;
    case LuaTokenKind::Global: return ui::Colour::Info;
    case LuaTokenKind::ApiTable: return ui::Colour::Teal;
    case LuaTokenKind::ApiFunction: return ui::Colour::Periwinkle;
    case LuaTokenKind::HookName: return ui::Colour::Good;
    case LuaTokenKind::Deprecated: return ui::Colour::Muted;
    case LuaTokenKind::Unknown: return ui::Colour::Bad;
    case LuaTokenKind::Error: return ui::Colour::Bad;
    case LuaTokenKind::Name: return ui::Colour::Mist;
    }
    return ui::Colour::Mist;
}

glm::vec2 iv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }
glm::vec2 gv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }

void drawIcon(gui::DrawList dl, ui::Icon icon, float size, const glm::vec2& at, uint32_t colour) {
    dl.addText(ui::fontFor(icon.set), size, iv(at), ui::iconColour(colour), ui::utf8(icon).s);
}

std::string pinShownLabel(const PinLayout& p) {
    if (p.type == "flow" && (p.name == ">" || p.label == ">")) return {};
    return p.label;
}

std::string fileSafe(std::string name) {
    for (char& c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        c = std::isalnum(u) ? char(std::tolower(u)) : '_';
    }
    while (name.find("__") != std::string::npos) name.erase(name.find("__"), 1);
    if (name.empty()) name = "graph";
    return name;
}

// The worst finding per node, and which pins have one.
struct NodeMarks {
    Severity worst = Severity::Hint;
    int count = 0;
    std::set<std::string> pins;
};

std::map<int, NodeMarks> marksOf(const std::vector<Diagnostic>& diags) {
    std::map<int, NodeMarks> out;
    for (const Diagnostic& d : diags) {
        if (!d.nodeId) continue;
        NodeMarks& m = out[*d.nodeId];
        if (m.count == 0 || int(d.severity) < int(m.worst)) m.worst = d.severity;
        ++m.count;
        if (!d.pin.empty()) m.pins.insert(d.pin);
    }
    return out;
}

bool linked(const NodeGraph& g, int node, const std::string& pin, bool input) {
    for (const GraphLink& k : g.links)
        if (input ? (k.toNode == node && k.toPin == pin) : (k.fromNode == node && k.fromPin == pin)) return true;
    return false;
}

// The first pin of `def` that a wire from (type, from an output when `fromOutput`) fits.
std::string fittingPin(const NodeDef& def, const std::string& type, bool fromOutput) {
    const std::vector<PinDef>& pins = fromOutput ? def.inputs : def.outputs;
    for (const PinDef& p : pins) {
        if ((type == "flow") != p.flow()) continue;
        if (type == "flow" || (fromOutput ? NodeLibrary::compatible(type, p.type) : NodeLibrary::compatible(p.type, type))) return p.name;
    }
    return {};
}

std::string pinType(const NodeGraph& g, const NodeLibrary& lib, int node, const std::string& pin, bool input) {
    const GraphNode* n = g.find(node);
    const NodeDef* d = n ? g.nodeDef(lib, *n) : nullptr;
    if (!d) return "any";
    const PinDef* p = input ? d->input(pin) : d->output(pin);
    return p ? p->type : "any";
}

bool writeFile(const std::filesystem::path& to, const std::string& text, std::string& error) {
    std::error_code ec;
    khy::isolation::makeFolders(to.parent_path(), ec);
    const std::filesystem::path tmp = to.string() + ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "can't write " + tmp.string();
            return false;
        }
        out << text << '\n';
        if (!out) {
            error = "writing " + tmp.string() + " failed";
            return false;
        }
    }
    khy::isolation::rename(tmp, to, ec);
    if (ec) {
        error = "can't replace " + to.string() + ": " + ec.message();
        return false;
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------- state, opening and saving

bool EditorModule::graphUnsaved() const { return m_graphView && m_graphView->dirty; }

GraphViewState& EditorModule::graphView() const {
    if (!m_graphView) m_graphView = std::make_shared<GraphViewState>();
    return *m_graphView;
}

// F1 in the Node Graph view: the picked node's function ("call:play.ragdoll" -> "play.ragdoll") or hook ("event:Hit" -> "Hit").
std::string EditorModule::graphSelectedName() const {
    const GraphViewState& g = graphView();
    if (!g.has || g.selected.empty()) return {};
    const GraphNode* n = g.shown.graph.find(*g.selected.begin());
    if (!n) return {};
    for (const char* prefix : { "call:", "event:", "value:" })
        if (n->type.rfind(prefix, 0) == 0) return n->type.substr(std::strlen(prefix));
    return {};
}

// KHY_EDITOR_DOCS_STEP graphpick:<text>: the first node whose type holds the text, picked as a click would.
bool EditorModule::graphPick(const std::string& text) {
    GraphViewState& g = graphView();
    if (!g.has) return false;
    for (const GraphNode& n : g.shown.graph.nodes)
        if (n.type.find(text) != std::string::npos) {
            g.selected = { n.id };
            return true;
        }
    return false;
}

std::string EditorModule::graphName() const {
    const GraphViewState& g = graphView();
    return g.has ? g.shown.graph.name : std::string();
}

size_t EditorModule::graphNodeCount() const {
    const GraphViewState& g = graphView();
    return g.has ? g.shown.graph.nodes.size() : 0;
}

std::pair<int, int> EditorModule::graphProblemCounts() const {
    const GraphViewState& g = graphView();
    int errors = 0, warnings = 0;
    for (const Diagnostic& d : g.diags) {
        if (d.severity == Severity::Error) ++errors;
        else if (d.severity == Severity::Warning) ++warnings;
    }
    return { errors, warnings };
}

namespace {

void showSource(GraphViewState& g, editor::GraphSource s, int home = -1) {
    g.home = home >= 0 ? home : g.homes.add(s, g.material);
    g.shown = std::move(s);
    if (g.shown.graph.name.empty()) g.shown.graph.name = g.shown.label;
    g.has = true;
    g.dirty = false;
    g.level = 0;
    g.selected.clear();
    g.fitPending = true;
    g.drag = GraphViewState::Drag::None;
    ++g.version;
}

// One undo step from `before` to the graph as it is now (nothing when they are the same).
void pushGraphStep(UndoStack& undo, const std::shared_ptr<GraphViewState>& state, const std::string& label, const std::string& before) {
    GraphViewState& g = *state;
    const std::string after = g.shown.graph.toJson();
    if (after == before) return;
    std::weak_ptr<GraphViewState> weak = state;
    auto restore = [weak, home = g.home](const std::string& json) {
        auto s = weak.lock();
        if (!s) return;
        try {
            NodeGraph graph = NodeGraph::fromJson(json, s->homes.source(home).label);
            if (!s->homes.same(s->home, home)) {
                // The step belongs to another graph: show that one again, from the file it is in now.
                editor::GraphSource back = s->homes.source(home);
                back.graph = std::move(graph);
                s->material = s->homes.material(home);
                showSource(*s, std::move(back), home);
            } else {
                s->shown.graph = std::move(graph);
            }
            for (auto it = s->selected.begin(); it != s->selected.end();)
                it = s->shown.graph.find(*it) ? std::next(it) : s->selected.erase(it);
            s->changed();
        } catch (const std::exception& e) {
            log::get("Editor")->warn("Graph undo: {}", e.what());
        }
    };
    undo.push({ label, [restore, before] { restore(before); }, [restore, after] { restore(after); } });
}

// ---------------------------------------------------------------- material graphs (task 220b)

glm::vec3 linearOf(const uint8_t* rgb) { return glm::pow(glm::vec3(rgb[0], rgb[1], rgb[2]) / 255.0f, glm::vec3(2.2f)); }

// Checks a material graph (matgraph::check, as the issue strip's findings) and bakes its small preview and lit ball.
void checkMaterialGraph(GraphViewState& g) {
    g.compiled = CompiledGraph{};
    g.tokens.clear();
    g.luaLines.clear();
    g.diags.clear();
    for (const GraphIssue& i : matgraph::check(g.shown.graph)) {
        Diagnostic d;
        d.source = "material-graph";
        d.file = g.shown.graph.name;
        d.severity = i.error ? Severity::Error : Severity::Hint;
        d.code = i.code;
        d.message = i.message;
        if (i.node) d.nodeId = i.node;
        d.pin = i.pin;
        g.diags.push_back(std::move(d));
    }
    g.previewError.clear();
    g.preview = matgraph::bake(g.shown.graph, GraphViewState::kPreview, &g.previewError);
    const int n = GraphViewState::kBall, p = g.preview.size;
    g.ball.assign(size_t(n) * size_t(n), 0u);
    if (p == 0) return;
    // A ball lit by a sun from the top left, the maps wrapped round it twice: plain Lambert plus a Blinn-Phong highlight
    // as sharp as the roughness says, enough to see colour, bumps and shine (the game's own shading is the real look).
    const glm::vec3 sun = glm::normalize(glm::vec3(-0.5f, 0.7f, 0.6f)), half = glm::normalize(sun + glm::vec3(0.0f, 0.0f, 1.0f));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float px = (float(x) + 0.5f) / float(n) * 2.0f - 1.0f, py = 1.0f - (float(y) + 0.5f) / float(n) * 2.0f;
            const float r2 = px * px + py * py;
            if (r2 > 1.0f) continue;
            const glm::vec3 nrm(px, py, std::sqrt(1.0f - r2));
            const float u = std::atan2(nrm.x, nrm.z) / 6.2831853f + 0.5f, v = 0.5f + std::asin(std::clamp(nrm.y, -1.0f, 1.0f)) / 3.14159265f;
            const int tx = std::clamp(int(u * 2.0f * float(p)) % p, 0, p - 1), ty = std::clamp(int((1.0f - v) * float(p)), 0, p - 1);
            const size_t i = (size_t(ty) * size_t(p) + size_t(tx)) * 4;
            const glm::vec3 albedo = linearOf(&g.preview.albedo[i]), glow = linearOf(&g.preview.emission[i]);
            const glm::vec3 nt = glm::vec3(g.preview.normal[i], g.preview.normal[i + 1], g.preview.normal[i + 2]) / 127.5f - 1.0f;
            const glm::vec3 t = glm::normalize(glm::vec3(nrm.z, 0.0f, -nrm.x) + glm::vec3(1e-5f, 0.0f, 0.0f)), b = glm::cross(nrm, t);
            const glm::vec3 lit = glm::normalize(t * nt.x + b * nt.y + nrm * nt.z);
            const float rough = std::max(float(g.preview.roughness[i]) / 255.0f, 0.05f), metal = float(g.preview.metallic[i]) / 255.0f;
            const float diffuse = std::max(glm::dot(lit, sun), 0.0f);
            const float shine = std::clamp(2.0f / (rough * rough * rough * rough) - 2.0f, 1.0f, 2048.0f);
            const float spec = std::pow(std::max(glm::dot(lit, half), 0.0f), shine) * (1.0f - rough) * 0.6f;
            const glm::vec3 c = albedo * (0.12f + 0.88f * diffuse) * (1.0f - metal * 0.7f) + spec * glm::mix(glm::vec3(1.0f), albedo, metal) + glow;
            const glm::vec3 s = glm::pow(glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f)), glm::vec3(1.0f / 2.2f)) * 255.0f;
            g.ball[size_t(y) * size_t(n) + size_t(x)] = ui::rgba(uint32_t(s.r), uint32_t(s.g), uint32_t(s.b));
        }
}

// Draws one baked map as `cells` x `cells` squares (every texel when cells is the map's size), moved by `shift` of a tile
// each way (0.5: the map's own edges meet in the middle, so a seam would show there).
void drawMap(gui::DrawList dl, const std::vector<uint8_t>& map, int size, glm::vec2 at, float side, int cells, float shift = 0.0f) {
    const float cell = side / float(cells);
    const int step = std::max(1, size / cells), offset = int(std::lround(shift * float(size)));
    for (int y = 0; y < cells; ++y)
        for (int x = 0; x < cells; ++x) {
            // The average of the texels the square covers, so thin lines (mortar) still show when it is drawn smaller.
            uint32_t sum[3] = { 0, 0, 0 };
            for (int dy = 0; dy < step; ++dy)
                for (int dx = 0; dx < step; ++dx) {
                    const int tx = (x * step + dx + offset) % size, ty = (y * step + dy + offset) % size;
                    const uint8_t* c = &map[(size_t(ty) * size_t(size) + size_t(tx)) * 4];
                    for (int k = 0; k < 3; ++k) sum[k] += c[k];
                }
            const uint32_t n = uint32_t(step * step);
            const glm::vec2 lo = at + glm::vec2(float(x), float(y)) * cell;
            dl.addRectFilled(lo, lo + glm::vec2(cell + 0.5f), ui::rgba(sum[0] / n, sum[1] / n, sum[2] / n));
        }
}

// The side panel of a material graph: the colour moved half a tile (a seam would show in the middle), a lit ball, the normal map,
// and what it is made of.
void materialLookPanel(GraphViewState& g, float width) {
    const float fs = gui::fontSize();
    ui::heading(tb::Palette, "Look");
    gui::sameLine();
    gui::textDisabled("what Save bakes");
    ui::explain("The material's look",
                "Baked small every time the graph changes: the colour map moved half a tile (its edges meet in the middle, where a "
                "seam would show), a ball lit by a "
                "sun with the normal, roughness and metallic maps on it, and the normal map. Save writes the full-size maps (512 x 512) "
                "to materials/<name>/ with a .mtl any model can use and preview.obj to look at it in a game.");
    gui::separator();
    gui::pushTextWrapPos(0.0f);
    if (g.preview.size == 0) {
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s",
                         g.previewError.empty() ? "Nothing to show yet." : ("Can't bake: " + g.previewError).c_str());
        gui::popTextWrapPos();
        return;
    }
    gui::DrawList dl = gui::windowDrawList();
    const float side = std::floor(std::min(width - fs * 1.2f, fs * 15.0f));
    glm::vec2 at = gui::cursorScreenPos();
    drawMap(dl, g.preview.albedo, g.preview.size, at, side, 64, 0.5f);
    gui::dummy(glm::vec2(side, side));
    gui::textDisabled("Colour, moved half a tile: its edges meet in the middle");
    const int n = GraphViewState::kBall;
    const float half = std::floor(side * 0.5f - fs * 0.25f), cell = half / float(n);
    at = gui::cursorScreenPos();
    dl.addRectFilled(at, at + glm::vec2(half), ui::colour(ui::Colour::Night));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (const uint32_t c = g.ball[size_t(y) * size_t(n) + size_t(x)])
                dl.addRectFilled(at + glm::vec2(float(x), float(y)) * cell, at + glm::vec2(float(x + 1), float(y + 1)) * cell + glm::vec2(0.5f), c);
    drawMap(dl, g.preview.normal, g.preview.size, at + glm::vec2(half + fs * 0.5f, 0.0f), half, 32);
    gui::dummy(glm::vec2(side, half));
    gui::textDisabled("Lit ball, and the normal map");
    gui::dummy(glm::vec2(0.0f, fs * 0.3f));
    gui::text("Made of: %s", g.preview.physical.empty() ? "not said (the Material node's Made of)" : g.preview.physical.c_str());
    gui::text("Roughness %.2f, metallic %.2f on average", double(g.preview.averageRoughness), double(g.preview.averageMetallic));
    if (g.preview.emits) gui::text("It glows (an emission map is written)");
    gui::popTextWrapPos();
}

} // namespace

bool EditorModule::openGraph(const std::string& what, std::string* error) {
    GraphViewState& g = graphView();
    auto fail = [&](const std::string& why) {
        g.openError = why;
        if (error) *error = why;
        log::get(name())->warn("Node graph: {}", why);
        return false;
    };
    if (g.has && g.dirty) { // the graph shown would be gone without a word
        g.waiting = [this, what] { openGraph(what); };
        g.askOpen = true;
        m_tab = Tab::Graph; // where it asks
        if (error) *error = "The graph shown has unsaved changes: the Node Graph tab asks what to do with them first.";
        return false;
    }
    if (what.empty() || what == "new") {
        editor::GraphSource s;
        s.label = "New graph";
        s.graph.name = "New graph";
        g.material = false;
        g.sources = { s };
        showSource(g, s);
    } else if (what == "new-material") {
        editor::GraphSource s;
        s.label = "New material";
        s.graph = matgraph::newGraph("New material");
        g.material = true;
        g.showLua = true; // the look, beside the graph
        g.sources = { s };
        showSource(g, s);
    } else if (std::error_code ec; std::filesystem::is_regular_file(what, ec)) {
        std::string why;
        std::vector<editor::GraphSource> found = editor::graphsInFile(what, &why);
        if (found.empty()) return fail(why);
        const std::string fname = std::filesystem::path(what).filename().string();
        g.material = fname.size() > 14 && fname.compare(fname.size() - 14, 14, ".matgraph.json") == 0;
        if (g.material) g.showLua = true;
        g.sources = found;
        showSource(g, found.front());
    } else {
        std::string want = what;
        for (char& c : want) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (want.rfind("example:", 0) == 0) want = want.substr(8);
        std::vector<editor::GraphSource> examples = editor::exampleGraphs();
        auto it = std::find_if(examples.begin(), examples.end(), [&](const editor::GraphSource& s) { return s.block == want; });
        if (it == examples.end()) return fail("No graph file or example called \"" + what + "\".");
        g.material = false;
        g.sources = std::move(examples);
        showSource(g, *it);
    }
    g.openError.clear();
    m_tab = Tab::Graph;
    if (error) error->clear();
    return true;
}

bool EditorModule::saveGraph(std::string* message) {
    if (askOwnCopyFirst(message)) return false;
    GraphViewState& g = graphView();
    std::string msg;
    bool ok = false;
    if (!g.has) {
        msg = "No graph to save: open one in the Node Graph tab first.";
    } else {
        std::filesystem::path to;
        if (g.shown.ownFile && !g.shown.file.empty()) {
            to = g.shown.file;
        } else {
            auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
            const std::string root = scripts ? scripts->projectFolder() : std::string();
            if (root.empty()) {
                msg = g.material ? "Not saved: this game has no folder of its own to put materials/ in."
                                 : "Not saved: this game has no folder of its own to put graphs/ in.";
            } else if (g.material) {
                const std::string stem = fileSafe(g.shown.graph.name);
                to = std::filesystem::path(root) / "materials" / (stem + ".matgraph.json");
                std::error_code ec;
                for (int n = 2; std::filesystem::exists(to, ec) && n < 100; ++n)
                    to = std::filesystem::path(root) / "materials" / (stem + "-" + std::to_string(n) + ".matgraph.json");
            } else {
                const std::string stem = fileSafe(g.shown.graph.name);
                to = std::filesystem::path(root) / "graphs" / (stem + ".graph.json");
                std::error_code ec;
                for (int n = 2; std::filesystem::exists(to, ec) && n < 100; ++n)
                    to = std::filesystem::path(root) / "graphs" / (stem + "-" + std::to_string(n) + ".graph.json");
            }
        }
        if (!to.empty()) {
            std::string why;
            std::error_code mk;
            khy::isolation::makeFolders(to.parent_path(), mk);
            if (writeFile(to, g.material ? matgraph::toJson(g.shown.graph) : g.shown.graph.toJson(), why)) {
                ok = true;
                const bool copy = !g.shown.ownFile;
                g.shown.file = to.generic_string();
                g.shown.ownFile = true;
                g.homes.saved(g.home, g.shown.file);
                g.dirty = false;
                g.filesAt = -100.0;
                msg = (copy ? "Saved a copy of the graph to " : "Saved the graph to ") + to.generic_string();
                if (g.material) {
                    // A material is saved baked: its maps go next to it, in a folder named like the file.
                    std::string stem = to.filename().string();
                    stem = stem.substr(0, stem.size() - 14);
                    std::string bakeWhy;
                    const matgraph::Maps maps = matgraph::bake(g.shown.graph, 512, &bakeWhy);
                    if (maps.size > 0 && matgraph::writeMaps(maps, to.parent_path() / stem, stem, nullptr, &bakeWhy))
                        msg += ", baked to " + (to.parent_path() / stem).generic_string() + "/";
                    else
                        msg += " (not baked: " + bakeWhy + ")";
                }
            } else {
                msg = "Not saved: " + why;
            }
        }
    }
    log::get(name())->info("{}", msg);
    m_status = msg;
    m_statusUntil = float(gui::time()) + 4.0f;
    if (message) *message = msg;
    return ok;
}

// ---------------------------------------------------------------- the page

// Another graph asked for while the shown one has unsaved changes (R38: they went without a word).
void EditorModule::graphAskOpen() {
    GraphViewState& g = graphView();
    if (g.askOpen) {
        g.askOpen = false;
        gui::openPopup("Unsaved changes##graph");
    }
    if (!gui::beginPopupModal("Unsaved changes##graph", nullptr, gui::WindowFlags::AlwaysAutoResize)) return;
    gui::textUnformatted((g.shown.graph.name + " has changes that are not saved.").c_str());
    const bool keep = ui::button(tb::DeviceFloppy, "Save and open", "Save this graph, then open the other one.");
    gui::sameLine();
    const bool drop = ui::button(tb::Trash, "Open without saving", "Open the other one. Ctrl+Z still brings these changes back until the editor closes.");
    gui::sameLine();
    const bool stay = ui::button(tb::X, "Keep editing", "Stay with this graph.") || gui::isKeyPressed(khy::Key::Escape, false);
    if (drop || (keep && saveGraph())) {
        const std::function<void()> open = std::move(g.waiting);
        const int was = g.home;
        g.dirty = false;
        if (open) open();
        if (drop && g.home == was) g.dirty = true; // the other one could not be opened: this one stays, unsaved
    }
    if (keep || drop || stay) {
        g.waiting = nullptr;
        gui::closeCurrentPopup();
    }
    gui::endPopup();
}

void EditorModule::graphPage() {
    GraphViewState& g = graphView();
    graphAskOpen();
    if (g.libraryMade && g.libraryIsMaterial != g.material) g.libraryMade = false;
    if (!g.libraryMade && g.material) {
        g.library = matgraph::library();
        g.libraryMade = true;
        g.libraryIsMaterial = true;
    }
    if (!g.libraryMade) {
        g.libraryIsMaterial = false;
        auto* scripts = m_app->getModule<ScriptModule>();
        static const std::vector<ApiFunction> noFunctions;
        static const std::vector<ApiEvent> noEvents;
        g.library = editor::graphLibrary(scripts ? scripts->vm().apiFunctions() : noFunctions, scripts ? scripts->vm().apiEvents() : noEvents);
        g.libraryMade = true;
    }
    // The checker runs when the graph changed (or strict mode was flipped).
    if (g.has && g.material && (g.checkedVersion != g.version || g.checkedStrict != m_prefs.strict)) {
        checkMaterialGraph(g);
        g.checkedVersion = g.version;
        g.checkedStrict = m_prefs.strict;
    }
    if (g.has && !g.material && (g.checkedVersion != g.version || g.checkedStrict != m_prefs.strict)) {
        CompileOptions opts;
        opts.source = "graph:" + g.shown.graph.name;
        opts.block = g.shown.block;
        opts.toolBlock = g.shown.toolBlock;
        opts.owner = g.shown.ownThing ? 1u : 0u;
        g.compiled = compileGraph(g.shown.graph, g.library, opts);
        LuaCheckOptions lo;
        lo.strict = m_prefs.strict;
        g.diags = checkCompiledGraph(g.compiled, g.shown.graph.name, lo);
        g.tokens = luaTokens(g.compiled.lua);
        g.luaLines.clear();
        size_t start = 0;
        while (start <= g.compiled.lua.size()) {
            const size_t end = g.compiled.lua.find('\n', start);
            g.luaLines.push_back(g.compiled.lua.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (!g.luaLines.empty() && g.luaLines.back().empty()) g.luaLines.pop_back();
        g.checkedVersion = g.version;
        g.checkedStrict = m_prefs.strict;
    }

    const float fs = gui::fontSize();
    gui::setCursorPos(glm::vec2(fs * 0.5f, fs * 0.35f));
    gui::beginGroup();
    graphToolbar();
    gui::endGroup();
    gui::setCursorPosX(0.0f);
    gui::dummy(glm::vec2(0.0f, fs * 0.1f));
    ui::line(gui::windowDrawList(), gui::cursorScreenPos(), glm::vec2(gui::cursorScreenPos().x + gui::contentRegionAvail().x, gui::cursorScreenPos().y),
             ui::colour(ui::Colour::Panel), 1.0f);

    if (!g.has) {
        // Nothing open yet: what can be.
        // Rule 1 and 4 (docs/editor-ui-guidelines.md): the page fills the width, examples and files are tiles in a grid.
        gui::dummy(glm::vec2(0, fs * 0.6f));
        gui::indent(fs * 1.0f);
        const float textEnd = std::min(gui::contentRegionAvail().x, fs * 52.0f); // a readable line, not the whole width
        gui::pushTextWrapPos(gui::cursorPosX() + textEnd);
        ui::heading(tb::GitFork, "Node graphs");
        gui::textUnformatted("A node graph is a script drawn as blocks and wires: an event starts a chain, steps run along the white wires, and "
                               "values flow along the coloured ones into the pins that need them. The game runs the Lua it becomes.");
        gui::popTextWrapPos();
        ui::gap();
        if (!g.openError.empty()) {
            ui::message(ui::Colour::Bad, g.openError.c_str());
            ui::gap();
        }
        if (ui::button(tb::FilePlus, "New graph", "Start an empty graph. Space (or a right click on the canvas) adds a node.")) openGraph("new");
        gui::sameLine();
        if (ui::button(tb::Palette, "New material graph",
                       "A surface's look from nodes: patterns, colours and maths into one Material output. Save bakes it to texture maps "
                       "(materials/<name>/) any model can use."))
            openGraph("new-material");
        if (ui::section(tb::Book, "Examples", true, "Graphs of the play-to-make palette's blocks: open one to see how it is made.",
                        (std::to_string(editor::exampleGraphs().size()) + (editor::exampleGraphs().size() == 1 ? " example" : " examples")).c_str())) {
            if (ui::beginTileGrid("##examples", 13.0f)) {
                for (const editor::GraphSource& s : editor::exampleGraphs()) {
                    ui::tileGridNext();
                    const std::string tip = "The play-to-make palette's " + s.graph.name + " block: what it does, as a graph. Open it to see how it is made.";
                    if (ui::tile(tb::Bolt, s.label.c_str(), "Palette block", false, tip.c_str())) openGraph(s.block);
                }
                ui::endTileGrid();
            }
            ui::endSection();
        }
        if (ui::section(tb::Files, "In this game", true, "Graph files, scenes with graphs and palette blocks in the game's folder.",
                        (std::to_string(g.files.size()) + (g.files.size() == 1 ? " file" : " files")).c_str())) {
            if (g.files.empty()) {
                ui::emptyState(tb::Files, "No graphs in this game yet", "New graph above makes one; Save writes it to the game's graphs/ folder.");
            } else if (ui::beginTileGrid("##files", 13.0f)) {
                for (const std::string& f : g.files) {
                    ui::tileGridNext();
                    const std::filesystem::path path(f);
                    if (ui::tile(tb::FileCode, path.filename().string().c_str(), path.parent_path().filename().string().c_str(), false, f.c_str()))
                        openGraph(f);
                }
                ui::endTileGrid();
            }
            ui::endSection();
        }
        gui::unindent(fs * 1.0f);
        return;
    }

    const glm::vec2 avail = gui::contentRegionAvail();
    const float rowH = fs * 1.3f + gui::style().itemSpacing.y;
    const float stripH = g.diags.empty() ? 0.0f : std::round(rowH * float(std::min<size_t>(g.diags.size(), 4)) + fs * 0.6f + 2.0f);
    const float luaW = g.showLua ? std::round(std::max(fs * 18.0f, avail.x * 0.36f)) : 0.0f;
    const int still = gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse | gui::WindowFlags::NoMove;
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Night));
    if (gui::beginChild("##graphCanvas", glm::vec2(avail.x - luaW, avail.y - stripH), gui::ChildFlags::None, still)) graphCanvas();
    gui::endChild();
    gui::popStyleColor();
    if (g.showLua) {
        gui::sameLine(0.0f, 0.0f);
        gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Plum));
        gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.5f, fs * 0.4f));
        if (gui::beginChild("##graphLua", glm::vec2(luaW, avail.y - stripH), gui::ChildFlags::AlwaysUseWindowPadding)) graphLuaPanel(luaW);
        gui::endChild();
        gui::popStyleVar();
        gui::popStyleColor();
    }
    gui::popStyleVar();
    if (stripH > 0.0f) {
        gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(fs * 0.5f, fs * 0.3f));
        gui::pushStyleColor(gui::StyleColor::ChildBg, ui::colour(ui::Colour::Plum));
        if (gui::beginChild("##graphIssues", glm::vec2(avail.x, stripH), gui::ChildFlags::AlwaysUseWindowPadding)) graphIssueStrip();
        gui::endChild();
        gui::popStyleColor();
        gui::popStyleVar();
    }
}

void EditorModule::graphToolbar() {
    GraphViewState& g = graphView();
    const float fs = gui::fontSize();
    // The game's graph files, looked for every few seconds.
    if (gui::time() - g.filesAt > 3.0) {
        g.filesAt = gui::time();
        g.files.clear();
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->projectFolder().empty()) {
            std::error_code ec;
            auto it = std::filesystem::recursive_directory_iterator(scripts->projectFolder(), std::filesystem::directory_options::skip_permission_denied, ec);
            for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (it.depth() > 3) {
                    it.disable_recursion_pending();
                    continue;
                }
                if (it->is_regular_file(ec) && editor::mayHoldGraphs(it->path())) g.files.push_back(it->path().generic_string());
                if (g.files.size() > 200) break;
            }
            std::sort(g.files.begin(), g.files.end());
        }
    }

    // Which graph: the picker.
    const std::string current = g.has ? std::string(ui::utf8(tb::GitFork).s) + "  " + (g.shown.graph.name.empty() ? g.shown.label : g.shown.graph.name) + (g.dirty ? std::string("  ") + ui::utf8(tbf::Circle).s : std::string())
                                      : std::string(ui::utf8(tb::GitFork).s) + "  Open a graph";
    gui::setNextItemWidth(fs * 16.0f);
    if (gui::beginCombo("##graphPick", current.c_str(), gui::ComboFlags::HeightLarge)) {
        if (ui::selectable(tb::FilePlus, "New graph", false, "An empty graph to build from nothing.")) openGraph("new");
        if (ui::selectable(tb::Palette, "New material graph", false, "A surface's look from nodes, baked to texture maps when saved.")) openGraph("new-material");
        if (g.sources.size() > 1 && !g.sources.front().file.empty()) {
            gui::separatorText(std::filesystem::path(g.sources.front().file).filename().string().c_str());
            for (size_t i = 0; i < g.sources.size(); ++i) {
                gui::pushId(int(i));
                const editor::GraphSource& s = g.sources[i];
                if (ui::selectable(tb::GitFork, s.label.c_str(), g.has && s.label == g.shown.label, "Another graph in the same file.")) {
                    if (g.dirty) {
                        g.waiting = [this, s] { showSource(graphView(), s); };
                        g.askOpen = true;
                    } else {
                        showSource(g, s);
                    }
                }
                gui::popId();
            }
        }
        gui::separatorText("Examples");
        for (const editor::GraphSource& s : editor::exampleGraphs()) {
            gui::pushId(s.block.c_str());
            const std::string tip = "The play-to-make palette's " + s.graph.name + " block, as a graph. Save makes your own copy.";
            if (ui::selectable(tb::Book, s.label.c_str(), g.has && g.shown.label == s.label, tip.c_str())) openGraph(s.block);
            gui::popId();
        }
        gui::separatorText("In this game");
        if (g.files.empty()) gui::textDisabled("No files with graphs yet.");
        for (const std::string& f : g.files) {
            gui::pushId(f.c_str());
            if (ui::selectable(tb::FileCode, std::filesystem::path(f).filename().string().c_str(), g.has && g.shown.file == f, f.c_str())) openGraph(f);
            gui::popId();
        }
        gui::endCombo();
    }
    {
        std::string why = "Which graph is shown. A file can hold several (a scene's level graph, its recipes and its things' graphs); the examples are "
                          "the palette's own blocks.";
        if (g.has) why += g.shown.file.empty() ? "\n\nThis one is not in a file yet: Save (Ctrl+S) puts it in the game's graphs/ folder."
                                               : "\n\nFrom " + g.shown.file + (g.shown.ownFile ? "" : " (Save writes a copy to graphs/, the file stays as it is)");
        ui::explain("Graph", why.c_str());
    }
    if (!g.has) return;
    gui::sameLine();
    if (ui::iconButton(tb::DeviceFloppy, "graphSave", "Save",
                       g.material ? (g.shown.ownFile ? "Write the material back to its file and bake its maps next to it."
                                                     : "Write the material to the game's materials/ folder and bake its maps next to it.")
                                  : (g.shown.ownFile ? "Write the graph back to its file." : "Write a copy of the graph to the game's graphs/ folder."),
                       "Ctrl+S"))
        saveGraph();
    // Inside one of the graph's own blocks: the way back.
    if (g.level != 0) {
        gui::sameLine();
        const GraphBlock* b = g.shown.graph.block(g.level);
        const std::string label = std::string("Back to ") + g.shown.graph.name;
        if (ui::button(tb::ArrowLeft, label.c_str(), "Leave the block and go back to the graph that uses it (Backspace).")) {
            g.level = 0;
            g.selected.clear();
            g.fitPending = true;
        }
        gui::sameLine();
        ui::icon(tb::ChevronRight, ui::colour(ui::Colour::Muted));
        gui::sameLine();
        ui::icon(tb::BoxModel2, ui::colour(ui::Colour::Periwinkle));
        gui::sameLine();
        gui::textUnformatted(b ? b->title.c_str() : "block");
    }
    gui::sameLine();
    gui::textDisabled("|");
    gui::sameLine();
    if (ui::iconButton(tb::Plus, "graphAdd", "Add a node", "Search the node library and put one where the canvas's middle is.", "Space")) {
        g.addWanted = true;
        g.addLinks = false;
        g.addAt = glm::vec2(1e30f);
    }
    gui::sameLine();
    if (ui::iconButton(tb::Maximize, "graphFrame", "Frame", "Fit the picked nodes (or all of them) in the view.", "F")) g.fitPending = true;
    gui::sameLine();
    char zoom[32];
    std::snprintf(zoom, sizeof zoom, "%d%%", int(std::lround(g.canvas.zoom * 100.0f)));
    gui::alignTextToFramePadding();
    gui::textDisabled("%s", zoom);
    ui::explain("Zoom", "How big the canvas is drawn. The wheel zooms around the mouse; Frame (F) fits the graph in the view.");
    if (g.canvas.zoom < 0.5f) { // G95: below 50% the nodes show titles and pin dots only, so say why the names and values are gone
        gui::sameLine();
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "Zoom in (wheel) to see pin names and values");
        ui::explain("Zoomed out", "Below 50% the nodes show only their titles and pin dots. Zoom in with the wheel to read pin names and type values, or click a node and edit its values in the Inspector on the right.");
    }
    gui::sameLine();
    ui::pushIconTint(ui::colour(ui::Colour::Teal));
    if (g.material ? ui::toggle(tb::Palette, "Show look", &g.showLua, "Show look", "The material's look beside the graph: one tile of its colour and a lit ball.")
                   : ui::toggle(tb::Code, "Show Lua", &g.showLua, "Show Lua", "The Lua the graph becomes, beside it. Hover a line to see which node made it; click to pick that node."))
        g.fitPending = true; // the canvas got narrower or wider
    ui::popIconTint();

    // The checker's verdict, at the right.
    const auto [errors, warnings] = graphProblemCounts();
    int hints = 0;
    for (const Diagnostic& d : g.diags)
        if (d.severity == Severity::Hint || d.severity == Severity::Info) ++hints;
    char verdict[96];
    ui::Icon icon = tbf::CircleCheck;
    ui::Colour hue = ui::Colour::Good;
    if (errors + warnings == 0) {
        std::snprintf(verdict, sizeof verdict, hints ? "Runs (%d hint%s)" : "No problems", hints, hints == 1 ? "" : "s");
    } else {
        std::snprintf(verdict, sizeof verdict, "%d error%s, %d warning%s", errors, errors == 1 ? "" : "s", warnings, warnings == 1 ? "" : "s");
        icon = errors > 0 || m_prefs.strict ? tb::CircleX : tb::AlertTriangle;
        hue = errors > 0 || m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn;
    }
    const float w = gui::calcTextSize(verdict).x + fs * 2.0f;
    gui::sameLine(std::max(gui::cursorPosX() + fs, ui::contentRight() - w - fs * 0.5f));
    gui::alignTextToFramePadding();
    ui::icon(icon, ui::colour(hue));
    gui::sameLine();
    gui::textColored(gui::toVec4(ui::colour(hue)), "%s", verdict);
    ui::explain("The graph checker",
                m_prefs.strict ? "Checked as you edit: every node's pins, every wire, and the Lua it becomes. Strict mode is on, so warnings count as errors."
                               : "Checked as you edit: every node's pins, every wire, and the Lua it becomes. The list under the canvas has each finding; "
                                 "click one to go to its node. Hints (a node not wired in yet) are faded.");
}

// ---------------------------------------------------------------- the canvas

void EditorModule::graphCanvas() {
    GraphViewState& g = graphView();
    NodeGraph& graph = g.shown.graph;
    gui::DrawList dl = gui::windowDrawList();
    const float fs = gui::fontSize();
    const glm::vec2 origin = gv(gui::cursorScreenPos());
    const glm::vec2 size = gv(gui::contentRegionAvail());
    if (size.x < 8.0f || size.y < 8.0f) return;
    gui::invisibleButton("##area", iv(size), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight | gui::ButtonFlags::MouseButtonMiddle);
    const bool hovered = gui::isItemHovered();
    const bool focused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    editor::GraphCanvas& cv = g.canvas;
    const glm::vec2 mouse = gv(gui::mousePos());
    const glm::vec2 mouseCanvas = cv.toCanvas(mouse, origin);

    // Layouts of the nodes on this level.
    auto textWidth = [](const std::string& s) { return gui::calcTextSize(s.c_str()).x; };
    g.layouts.clear();
    for (const GraphNode& n : graph.nodes)
        if (n.inside == g.level) g.layouts.push_back(editor::layoutNode(graph, g.library, n, textWidth, fs));
    auto layoutOf = [&](int id) -> const NodeLayout* {
        for (const NodeLayout& l : g.layouts)
            if (l.node == id) return &l;
        return nullptr;
    };

    if (g.fitPending) {
        if (++g.fitFrames >= 3) {
            g.fitPending = false;
            g.fitFrames = 0;
        }
        glm::vec2 lo, hi;
        std::vector<NodeLayout> picked;
        for (const NodeLayout& l : g.layouts)
            if (g.selected.count(l.node)) picked.push_back(l);
        if (editor::graphBounds(picked.empty() ? g.layouts : picked, lo, hi)) cv.fit(lo, hi, size);
        else {
            cv.zoom = 1.0f;
            cv.pan = size * 0.5f;
        }
    }
    if (g.focusNode) {
        if (const NodeLayout* l = layoutOf(g.focusNode)) cv.pan = size / (2.0f * cv.zoom) - l->centre();
        g.focusNode = 0;
    }

    const float z = cv.zoom;
    const float pinR = std::max(fs * 0.5f, 7.0f / z);
    GraphHit hit = hovered ? editor::hitTest(g.layouts, graph, mouseCanvas, pinR) : GraphHit{};
    const std::map<int, NodeMarks> marks = marksOf(g.diags);
    auto valueBoxAt = [&](const glm::vec2& p) -> const GraphViewState::ValueBox* {
        for (const GraphViewState::ValueBox& b : g.valueBoxes)
            if (p.x >= b.lo.x && p.y >= b.lo.y && p.x <= b.hi.x && p.y <= b.hi.y) return &b;
        return nullptr;
    };
    auto openAdd = [&](const glm::vec2& at, bool links) {
        g.addWanted = true;
        g.addAt = at;
        g.addLinks = links;
        if (links) {
            g.addFromNode = g.wireNode;
            g.addFromPin = g.wirePin;
            g.addFromInput = g.wireFromInput;
        }
    };
    const bool ctrl = gui::keyCtrl(), shift = gui::keyShift();

    // ---- the mouse
    if (hovered && gui::mouseWheel() != 0.0f && g.drag == GraphViewState::Drag::None) cv.zoomAround(gui::mouseWheel(), mouse, origin);
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        g.pressAt = mouse;
        g.moved = false;
        g.dragButton = khy::MouseButton::Left;
        const GraphViewState::ValueBox* box = valueBoxAt(mouse);
        if (box) {
            g.editWanted = true;
            g.editNode = box->node;
            g.editPin = box->pin;
            const GraphNode* n = graph.find(box->node);
            const auto v = n ? n->values.find(box->pin) : std::map<std::string, std::string>::const_iterator{};
            std::snprintf(g.editText, sizeof g.editText, "%s", n && v != n->values.end() ? v->second.c_str() : "");
            g.selected = { box->node };
        } else if (hit.what == GraphHit::What::Pin) {
            g.before = graph.toJson();
            g.drag = GraphViewState::Drag::Wire;
            const GraphLink* into = hit.input ? graph.linkInto(hit.node, hit.pin) : nullptr;
            if (into && !ctrl) {
                // Pick the wire up from its input end: it hangs from its output again.
                const GraphLink k = *into;
                graph.disconnect(k);
                g.changed();
                g.wireNode = k.fromNode;
                g.wirePin = k.fromPin;
                g.wireFromInput = false;
            } else {
                g.wireNode = hit.node;
                g.wirePin = hit.pin;
                g.wireFromInput = hit.input;
            }
        } else if (hit.what == GraphHit::What::Node) {
            if (ctrl || shift) {
                if (!g.selected.erase(hit.node)) g.selected.insert(hit.node);
            } else if (!g.selected.count(hit.node)) {
                g.selected = { hit.node };
            }
            if (gui::isMouseDoubleClicked(khy::MouseButton::Left)) {
                const GraphNode* n = graph.find(hit.node);
                if (n && n->type.rfind("my:", 0) == 0 && n->type != "my:start" && n->type != "my:end") {
                    // Open the block: its insides fill the canvas.
                    g.level = khy::toInt(n->type.c_str() + 3);
                    g.selected.clear();
                    g.fitPending = true;
                }
            } else {
                g.drag = GraphViewState::Drag::Nodes;
                g.before = graph.toJson();
                g.startPos.clear();
                for (int id : g.selected)
                    if (const GraphNode* n = graph.find(id)) g.startPos[id] = n->pos;
            }
        } else if (hit.what == GraphHit::What::Wire && gui::keyAlt()) {
            const std::string before = graph.toJson();
            graph.disconnect(graph.links[size_t(hit.link)]);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove link", before);
        } else {
            g.drag = GraphViewState::Drag::Box;
            if (!ctrl && !shift) g.selected.clear();
        }
    }
    for (khy::MouseButton b : { khy::MouseButton::Right, khy::MouseButton::Middle }) {
        if (hovered && gui::isMouseClicked(b) && g.drag == GraphViewState::Drag::None) {
            g.pressAt = mouse;
            g.moved = false;
            g.dragButton = b;
            g.drag = GraphViewState::Drag::Pan;
        }
    }
    if (g.drag != GraphViewState::Drag::None) {
        if (glm::length(mouse - g.pressAt) > 4.0f) g.moved = true;
        switch (g.drag) {
        case GraphViewState::Drag::Pan:
            cv.pan += gv(gui::mouseDelta()) / z;
            if (!gui::isMouseDown(g.dragButton)) {
                g.drag = GraphViewState::Drag::None;
                if (!g.moved && g.dragButton == khy::MouseButton::Right) {
                    // A right click, not a drag: the node's menu, the wire's, or the node search.
                    const GraphHit at = editor::hitTest(g.layouts, graph, cv.toCanvas(g.pressAt, origin), pinR);
                    g.menuNode = 0;
                    g.menuLink = -1;
                    if (at.what == GraphHit::What::Node || at.what == GraphHit::What::Pin) {
                        g.menuNode = at.node;
                        if (!g.selected.count(at.node)) g.selected = { at.node };
                        gui::openPopup("##nodeMenu");
                    } else if (at.what == GraphHit::What::Wire) {
                        g.menuLink = at.link;
                        gui::openPopup("##wireMenu");
                    } else {
                        openAdd(cv.toCanvas(g.pressAt, origin), false);
                    }
                }
            }
            break;
        case GraphViewState::Drag::Nodes:
            if (g.moved) {
                const glm::vec2 d = (mouse - g.pressAt) / z;
                for (const auto& [id, start] : g.startPos)
                    if (GraphNode* n = graph.find(id)) n->pos = glm::round(start + d);
            }
            if (!gui::isMouseDown(khy::MouseButton::Left)) {
                g.drag = GraphViewState::Drag::None;
                if (g.moved) {
                    g.changed();
                    pushGraphStep(m_undo, m_graphView, g.startPos.size() == 1 ? "Move node" : "Move nodes", g.before);
                } else if (!ctrl && !shift && hit.what == GraphHit::What::Node) {
                    g.selected = { hit.node };
                }
            }
            break;
        case GraphViewState::Drag::Wire:
            if (gui::isKeyPressed(khy::Key::Escape)) {
                g.drag = GraphViewState::Drag::None;
                try {
                    graph = NodeGraph::fromJson(g.before, graph.name);
                    g.changed();
                } catch (const std::exception& e) {
                    log::get("Editor")->warn("Graph cancel: {}", e.what());
                }
                break;
            }
            if (!gui::isMouseDown(khy::MouseButton::Left)) {
                g.drag = GraphViewState::Drag::None;
                const GraphHit at = editor::hitTest(g.layouts, graph, mouseCanvas, pinR);
                if (at.what == GraphHit::What::Pin && at.input != g.wireFromInput && at.node != g.wireNode) {
                    const GraphLink k = g.wireFromInput ? GraphLink{ at.node, at.pin, g.wireNode, g.wirePin } : GraphLink{ g.wireNode, g.wirePin, at.node, at.pin };
                    if (graph.connect(g.library, k)) {
                        g.changed();
                        pushGraphStep(m_undo, m_graphView, "Link", g.before);
                    } else {
                        m_status = "Those two pins don't fit together: " + pinType(graph, g.library, k.fromNode, k.fromPin, false) + " into " +
                                   pinType(graph, g.library, k.toNode, k.toPin, true) + ".";
                        m_statusUntil = float(gui::time()) + 4.0f;
                        pushGraphStep(m_undo, m_graphView, "Remove link", g.before);
                    }
                } else if (at.what == GraphHit::What::None && g.moved) {
                    // Let go on nothing: pick what to put there, linked to this wire.
                    g.addBefore = g.before;
                    openAdd(mouseCanvas, true);
                } else {
                    pushGraphStep(m_undo, m_graphView, "Remove link", g.before);
                }
            }
            break;
        case GraphViewState::Drag::Box:
            if (!gui::isMouseDown(khy::MouseButton::Left)) {
                g.drag = GraphViewState::Drag::None;
                if (g.moved) {
                    const glm::vec2 a = cv.toCanvas(g.pressAt, origin), b = mouseCanvas;
                    const glm::vec2 lo = glm::min(a, b), hi = glm::max(a, b);
                    for (const NodeLayout& l : g.layouts)
                        if (l.pos.x <= hi.x && l.pos.x + l.size.x >= lo.x && l.pos.y <= hi.y && l.pos.y + l.size.y >= lo.y) g.selected.insert(l.node);
                }
            }
            break;
        case GraphViewState::Drag::None: break;
        }
    }

    // ---- keys (the mouse is over the canvas or it has focus, nothing is being typed)
    if (focused || hovered) {
        claimFrameKey();
        claimEditKeys(EditKeys::Things); // its undo steps are in the scene's list, and Ctrl+S saves by the view
    }
    if ((focused || hovered) && !gui::wantTextInput() && !gui::isPopupOpen("", gui::PopupFlags::AnyPopupId)) {
        if ((gui::isKeyPressed(khy::Key::Delete) || (gui::isKeyPressed(khy::Key::Backspace) && !g.selected.empty())) && !g.selected.empty()) {
            const std::string before = graph.toJson();
            for (int id : g.selected) graph.remove(id);
            const size_t n = g.selected.size();
            g.selected.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, n == 1 ? "Delete node" : "Delete nodes", before);
        } else if (gui::isKeyPressed(khy::Key::Backspace) && g.level != 0) {
            g.level = 0;
            g.fitPending = true;
        }
        if (ctrl && gui::isKeyPressed(khy::Key::A))
            for (const NodeLayout& l : g.layouts) g.selected.insert(l.node);
        if (!ctrl && gui::isKeyPressed(khy::Key::F)) g.fitPending = true;
        if (!ctrl && (gui::isKeyPressed(khy::Key::Space) || gui::isKeyPressed(khy::Key::Tab))) openAdd(hovered ? mouseCanvas : glm::vec2(1e30f), false);
        if (ctrl && gui::isKeyPressed(khy::Key::D) && !g.selected.empty()) {
            const std::string before = graph.toJson();
            std::map<int, int> copies;
            std::set<int> made;
            for (int id : g.selected) {
                const GraphNode* n = graph.find(id);
                if (!n || n->type.rfind("event:", 0) == 0 || n->type == "my:start" || n->type == "my:end") continue;
                const GraphNode copy = *n;
                const int nid = graph.add(copy.type, copy.pos + glm::vec2(fs * 2.0f));
                GraphNode* c = graph.find(nid);
                c->values = copy.values;
                c->inside = copy.inside;
                copies[id] = nid;
                made.insert(nid);
            }
            // Wires between copied nodes come along.
            const std::vector<GraphLink> links = graph.links;
            for (const GraphLink& k : links)
                if (copies.count(k.fromNode) && copies.count(k.toNode)) graph.connect(g.library, { copies[k.fromNode], k.fromPin, copies[k.toNode], k.toPin });
            if (!made.empty()) {
                g.selected = made;
                g.changed();
                pushGraphStep(m_undo, m_graphView, "Duplicate", before);
            }
        }
    }

    // ---- drawing
    dl.pushClipRect(iv(origin), iv(origin + size), true);
    // The grid: fine lines every 32 units, strong ones every 160.
    {
        const float step = 32.0f;
        for (int pass = 0; pass < 2; ++pass) {
            const float s = pass == 0 ? step : step * 5.0f;
            if (s * z < 9.0f) continue;
            const uint32_t col = ui::colour(ui::Colour::Panel, pass == 0 ? 0.55f : 1.0f);
            const glm::vec2 first = cv.toCanvas(origin, origin);
            const float firstX = std::floor(first.x / s) * s, firstY = std::floor(first.y / s) * s;
            for (int i = 0;; ++i) {
                const float x = firstX + float(i) * s;
                if (cv.toScreen({ x, 0.0f }, origin).x >= origin.x + size.x) break;
                ui::line(dl, glm::vec2(cv.toScreen({ x, 0.0f }, origin).x, origin.y), glm::vec2(cv.toScreen({ x, 0.0f }, origin).x, origin.y + size.y), col);
            }
            for (int i = 0;; ++i) {
                const float y = firstY + float(i) * s;
                if (cv.toScreen({ 0.0f, y }, origin).y >= origin.y + size.y) break;
                ui::line(dl, glm::vec2(origin.x, cv.toScreen({ 0.0f, y }, origin).y), glm::vec2(origin.x + size.x, cv.toScreen({ 0.0f, y }, origin).y), col);
            }
        }
    }

    // The controls, faint, bottom left (under the wires and nodes).
    {
        const char* help = "Drag: move   Wheel: zoom   Right drag: pan   Drag a pin: wire   Space: add   Del: delete   F: frame";
        dl.addText(glm::vec2(origin.x + fs * 0.6f, origin.y + size.y - fs * 1.5f), ui::colour(ui::Colour::Muted, 0.7f), help);
    }

    // Wires under the nodes.
    auto wire = [&](const glm::vec2& a, const glm::vec2& b, uint32_t col, float thick) {
        const float reach = std::max(std::abs(b.x - a.x) * 0.5f, 60.0f);
        dl.addBezierCubic(iv(cv.toScreen(a, origin)), iv(cv.toScreen(a + glm::vec2(reach, 0.0f), origin)), iv(cv.toScreen(b - glm::vec2(reach, 0.0f), origin)),
                           iv(cv.toScreen(b, origin)), col, thick);
    };
    for (size_t i = 0; i < graph.links.size(); ++i) {
        const GraphLink& k = graph.links[i];
        const NodeLayout* from = layoutOf(k.fromNode);
        const NodeLayout* to = layoutOf(k.toNode);
        const PinLayout* a = from ? editor::findPin(*from, k.fromPin, false) : nullptr;
        const PinLayout* b = to ? editor::findPin(*to, k.toPin, true) : nullptr;
        if (!a || !b) continue;
        const bool flow = a->type == "flow";
        const bool lit = (hit.what == GraphHit::What::Wire && hit.link == int(i)) || g.selected.count(k.fromNode) || g.selected.count(k.toNode);
        const ui::Colour hue = pinHue(flow ? "flow" : a->type);
        wire(a->at, b->at, ui::colour(hue, lit ? 1.0f : (flow ? 0.8f : 0.7f)), (flow ? 2.6f : 2.0f) * std::max(z, 0.6f) + (lit ? 1.2f : 0.0f));
    }
    if (g.drag == GraphViewState::Drag::Wire) {
        const NodeLayout* l = layoutOf(g.wireNode);
        const PinLayout* p = l ? editor::findPin(*l, g.wirePin, g.wireFromInput) : nullptr;
        if (p) {
            const uint32_t col = ui::colour(pinHue(p->type), 0.95f);
            if (g.wireFromInput) wire(mouseCanvas, p->at, col, 2.4f * std::max(z, 0.6f));
            else wire(p->at, mouseCanvas, col, 2.4f * std::max(z, 0.6f));
        }
    }

    // The nodes.
    g.valueBoxes.clear();
    const std::string dragType = g.drag == GraphViewState::Drag::Wire ? pinType(graph, g.library, g.wireNode, g.wirePin, g.wireFromInput) : std::string();
    const bool small = z < 0.5f; // too small for pin names and values: titles and pins only
    const float text = fs * z;
    const float pad = std::round(fs * 0.6f);
    std::string hoverKey;
    for (const NodeLayout& l : g.layouts) {
        const GraphNode* n = graph.find(l.node);
        if (!n) continue;
        const NodeDef* def = graph.nodeDef(g.library, *n);
        const ui::Colour hue = kindHue(def, *n);
        const glm::vec2 p0 = cv.toScreen(l.pos, origin), p1 = cv.toScreen(l.pos + l.size, origin);
        if (p1.x < origin.x || p1.y < origin.y || p0.x > origin.x + size.x || p0.y > origin.y + size.y) continue;
        const float r = fs * 0.4f * z;
        const float headerB = p0.y + l.header * z;
        const bool picked = g.selected.count(l.node) > 0;
        const auto mk = marks.find(l.node);
        dl.addRectFilled(iv(p0 + glm::vec2(3.0f * z)), iv(p1 + glm::vec2(4.0f * z)), ui::rgba(0, 0, 0, 90), r);
        dl.addRectFilled(iv(p0), iv(p1), ui::colour(ui::Colour::Panel), r);
        dl.addRectFilled(iv(p0), glm::vec2(p1.x, headerB), ui::colour(hue, 0.30f), r, gui::DrawFlags::RoundTop);
        ui::line(dl, glm::vec2(p0.x + 1.0f, headerB), glm::vec2(p1.x - 1.0f, headerB), ui::colour(hue, 0.85f), std::max(1.0f, 1.5f * z));
        // The border says what is going on: picked, a finding, the Lua panel's line.
        uint32_t border = ui::colour(ui::Colour::Violet, 0.6f);
        float bw = 1.0f;
        if (mk != marks.end() && mk->second.worst != Severity::Hint) {
            border = ui::colour(severityHue(mk->second.worst, m_prefs.strict));
            bw = 2.0f;
        }
        if (!l.known) {
            border = ui::colour(ui::Colour::Bad);
            bw = 2.0f;
        }
        if (g.luaHoverNode == l.node) {
            border = ui::colour(ui::Colour::Cyan);
            bw = 2.5f;
        }
        if (picked) {
            border = ui::colour(ui::Colour::Lilac);
            bw = 2.5f;
        }
        dl.addRect(iv(p0), iv(p1), border, r, bw);
        // Title with its kind's icon.
        const std::string title = def ? def->title : n->type;
        const float ty = p0.y + (l.header * z - text) * 0.5f;
        drawIcon(dl, kindIcon(def, *n), text, { p0.x + pad * 0.7f * z, ty }, ui::colour(hue));
        dl.addText(nullptr, text, glm::vec2(p0.x + (pad * 0.7f + fs * 1.4f) * z, ty), ui::colour(ui::Colour::Mist), title.c_str());
        // The finding's badge, at the title's right end.
        if (mk != marks.end()) {
            const ui::Icon ic = severityIcon(mk->second.worst);
            const glm::vec2 at{ p1.x - (fs * 1.3f) * z, ty };
            drawIcon(dl, ic, text, at, ui::colour(severityHue(mk->second.worst, m_prefs.strict)));
            if (hovered && mouse.x >= at.x && mouse.y >= at.y && mouse.x <= at.x + text && mouse.y <= at.y + text) hoverKey = "issues:" + std::to_string(l.node);
        }
        if (hovered && hit.what == GraphHit::What::Node && hit.node == l.node && hoverKey.empty()) hoverKey = "node:" + std::to_string(l.node);
        // Pins.
        for (const PinLayout& p : l.pins) {
            const glm::vec2 s = cv.toScreen(p.at, origin);
            const bool on = linked(graph, l.node, p.name, p.input);
            const ui::Colour ph = pinHue(p.type);
            const float pr = fs * 0.3f * z;
            bool dim = false;
            if (!dragType.empty()) {
                // While a wire hangs from the mouse, pins it can't go into fade.
                const bool other = p.input != g.wireFromInput && l.node != g.wireNode;
                const bool fits = other && ((dragType == "flow") == (p.type == "flow")) &&
                                  (dragType == "flow" || (g.wireFromInput ? NodeLibrary::compatible(p.type, dragType) : NodeLibrary::compatible(dragType, p.type)));
                dim = !fits;
            }
            const uint32_t pc = ui::colour(ph, dim ? 0.25f : 1.0f);
            if (p.type == "flow") {
                const glm::vec2 a(s.x - pr, s.y - pr * 1.15f), b(s.x + pr * 1.1f, s.y), c(s.x - pr, s.y + pr * 1.15f);
                if (on) dl.addTriangleFilled(a, b, c, pc);
                else dl.addTriangle(a, b, c, pc, 1.5f);
            } else {
                dl.addCircleFilled(iv(s), pr, on ? pc : ui::colour(ui::Colour::Night));
                dl.addCircle(iv(s), pr, pc, 0, 1.5f);
            }
            const bool pinHot = hit.what == GraphHit::What::Pin && hit.node == l.node && hit.pin == p.name && hit.input == p.input;
            if (pinHot) {
                dl.addCircle(iv(s), pr * 1.9f, ui::colour(ui::Colour::Lilac), 0, 1.5f);
                hoverKey = "pin:" + std::to_string(l.node) + ":" + (p.input ? "in:" : "out:") + p.name;
            }
            if (mk != marks.end() && p.input && mk->second.pins.count(p.name))
                dl.addCircle(iv(s), pr * 1.7f, ui::colour(severityHue(mk->second.worst, m_prefs.strict)), 0, 1.5f);
            if (small) continue;
            const std::string label = pinShownLabel(p);
            const uint32_t tc = ui::colour(on ? ui::Colour::Mist : ui::Colour::Muted, dim ? 0.4f : 1.0f);
            const float ly = s.y - text * 0.5f;
            if (p.input) {
                float x = s.x + fs * 0.75f * z;
                if (!label.empty()) {
                    dl.addText(nullptr, text, glm::vec2(x, ly), tc, label.c_str());
                    x += textWidth(label) * z;
                }
                if (p.type != "flow" && !on) {
                    // What goes in when nothing is wired: typed, or the pin's own default.
                    const PinDef* pd = def ? def->input(p.name) : nullptr;
                    const bool typed = !p.value.empty();
                    // In a recipe or a thing's own graph, a thing left empty is the thing itself.
                    const bool isMe = !typed && p.type == api_type::Thing && (!g.shown.block.empty() || g.shown.ownThing);
                    const std::string shown = typed ? p.value : isMe ? std::string("me") : (pd && !pd->fallback.empty() ? pd->fallback : std::string("?"));
                    const float bwid = std::min(std::max(fs * 3.5f, textWidth(shown) + pad), std::round(fs * 16.0f)) * z;
                    // A value longer than the box ends in "..." (the whole text is in the field when it is clicked).
                    std::string fitted = shown;
                    if (const float room = bwid / z - pad; textWidth(fitted) > room) {
                        while (fitted.size() > 1 && textWidth(fitted + "...") > room) {
                            fitted.pop_back();
                            while (fitted.size() > 1 && (static_cast<unsigned char>(fitted.back()) & 0xC0) == 0x80) fitted.pop_back(); // not half a UTF-8 letter
                        }
                        fitted += "...";
                    }
                    const glm::vec2 lo{ x + pad * 0.6f * z, s.y - fs * 0.62f * z }, hi{ lo.x + bwid, s.y + fs * 0.62f * z };
                    const bool needs = !typed && !isMe && (!pd || pd->fallback.empty());
                    const bool boxHot = hovered && mouse.x >= lo.x && mouse.y >= lo.y && mouse.x <= hi.x && mouse.y <= hi.y;
                    dl.addRectFilled(iv(lo), iv(hi), ui::colour(ui::Colour::Night, 0.85f), fs * 0.25f * z);
                    dl.addRect(iv(lo), iv(hi), ui::colour(boxHot ? ui::Colour::Lilac : (needs ? ui::Colour::Warn : ph), boxHot ? 1.0f : 0.45f), fs * 0.25f * z);
                    dl.addText(nullptr, text, glm::vec2(lo.x + pad * 0.4f * z, ly), ui::colour(typed ? ui::Colour::Mist : (needs ? ui::Colour::Warn : ui::Colour::Muted)),
                                fitted.c_str());
                    g.valueBoxes.push_back({ l.node, p.name, lo, hi });
                    if (boxHot) hoverKey = "value:" + std::to_string(l.node) + ":" + p.name;
                }
            } else if (!label.empty()) {
                const float w = textWidth(label) * z;
                dl.addText(nullptr, text, glm::vec2(s.x - fs * 0.75f * z - w, ly), tc, label.c_str());
            }
        }
    }
    // The box being dragged out.
    if (g.drag == GraphViewState::Drag::Box && g.moved) {
        dl.addRectFilled(iv(glm::min(g.pressAt, mouse)), iv(glm::max(g.pressAt, mouse)), ui::colour(ui::Colour::Lilac, 0.12f));
        dl.addRect(iv(glm::min(g.pressAt, mouse)), iv(glm::max(g.pressAt, mouse)), ui::colour(ui::Colour::Lilac, 0.8f));
    }
    // An empty graph says how to start.
    if (g.layouts.empty()) {
        const char* hint = g.level ? "This block is empty. Space adds a node inside it." : "An empty graph. Press Space (or right-click) to add a node: start with an event, like When the game starts.";
        const glm::vec2 ts = gui::calcTextSize(hint);
        dl.addText(glm::vec2(origin.x + (size.x - ts.x) * 0.5f, origin.y + size.y * 0.45f), ui::colour(ui::Colour::Muted), hint);
    }
    dl.popClipRect();

    // ---- tooltips, after the mouse rests a moment
    if (hoverKey != g.hoverKey) {
        g.hoverKey = hoverKey;
        g.hoverSince = gui::time();
    }
    if (!hoverKey.empty() && gui::time() - g.hoverSince > 0.45 && g.drag == GraphViewState::Drag::None && gui::beginTooltip()) {
        gui::pushTextWrapPos(fs * 26.0f);
        const size_t c1 = hoverKey.find(':');
        const std::string what = hoverKey.substr(0, c1);
        const int nodeId = khy::toInt(hoverKey.c_str() + c1 + 1);
        const GraphNode* n = graph.find(nodeId);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        if (what == "node" && n) {
            ui::icon(kindIcon(def, *n), ui::colour(kindHue(def, *n)));
            gui::sameLine();
            gui::textUnformatted(def ? def->title.c_str() : n->type.c_str());
            gui::textDisabled("%s", kindName(def, *n));
            if (def && !def->doc.empty()) gui::textUnformatted(def->doc.c_str());
            if (!def) ui::message(ui::Colour::Bad, ("This build has no node \"" + n->type + "\". It is kept, but the graph can't run it.").c_str());
            if (def && !def->function.empty()) {
                ui::pushFont(ui::font(ui::Font::Code));
                gui::textColored(gui::toVec4(ui::colour(ui::Colour::Periwinkle)), "%s()", def->function.c_str());
                gui::popFont();
            }
            gui::textDisabled("Drag to move, double-click a block of your own to open it, right-click for more.");
        } else if (what == "issues") {
            for (const Diagnostic& d : g.diags) {
                if (!d.nodeId || *d.nodeId != nodeId) continue;
                ui::icon(severityIcon(d.severity), ui::colour(severityHue(d.severity, m_prefs.strict)));
                gui::sameLine();
                gui::textUnformatted((d.code.empty() ? d.message : d.code + "  " + d.message).c_str());
            }
        } else if (what == "pin" && n) {
            const size_t c2 = hoverKey.find(':', c1 + 1), c3 = hoverKey.find(':', c2 + 1);
            const bool input = hoverKey.compare(c2 + 1, c3 - c2 - 1, "in") == 0;
            const std::string pin = hoverKey.substr(c3 + 1);
            const PinDef* pd = def ? (input ? def->input(pin) : def->output(pin)) : nullptr;
            const std::string type = pd ? pd->type : "any";
            ui::icon(type == "flow" ? tb::CaretRight : tbf::Circle, ui::colour(pinHue(type)));
            gui::sameLine();
            gui::text("%s (%s %s)", pd && !pd->label.empty() ? pd->label.c_str() : pin.c_str(), input ? "in," : "out,", type.c_str());
            gui::textUnformatted(typeExplained(type));
            gui::textDisabled(input ? (type == "flow" ? "Drag from an arrow out to here: this step runs after that one." : "Drag a wire here from a value out, or type a value in its box.")
                                      : (type == "flow" ? "Drag to a step's arrow in: it runs next." : "Drag to the inputs that need this value: one value can feed many."));
            if (pd && !pd->fallback.empty()) gui::textDisabled("When nothing goes in: %s", pd->fallback.c_str());
        } else if (what == "value" && n) {
            const std::string pin = hoverKey.substr(hoverKey.find(':', c1 + 1) + 1);
            const PinDef* pd = def ? def->input(pin) : nullptr;
            gui::text("%s: click to type it", pd && !pd->label.empty() ? pd->label.c_str() : pin.c_str());
            gui::textUnformatted(typeExplained(pd ? pd->type : "any"));
            if (pd && pd->type == api_type::Thing && n->values.count(pin) == 0 && (!g.shown.block.empty() || g.shown.ownThing))
                gui::textDisabled("Left empty, it is me: the thing this graph belongs to.");
            else if (pd && pd->fallback.empty() && (n->values.count(pin) == 0)) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "Needed: wire something in or type a value.");
            else if (pd && !pd->fallback.empty()) gui::textDisabled("Left empty, it is %s.", pd->fallback.c_str());
        }
        gui::popTextWrapPos();
        gui::endTooltip();
    }

    // ---- menus and popups
    if (gui::beginPopup("##nodeMenu")) {
        const GraphNode* n = graph.find(g.menuNode);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        gui::textDisabled("%s", def ? def->title.c_str() : "Node");
        gui::separator();
        if (ui::menuItem(tb::Trash, "Delete", "Del", false, "Take the picked nodes away, with their wires.")) {
            const std::string before = graph.toJson();
            for (int id : g.selected) graph.remove(id);
            g.selected.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Delete nodes", before);
        }
        if (ui::menuItem(tb::Copy, "Duplicate", "Ctrl+D", false, "A copy of the picked nodes next to them, with the wires between them (events are left out: one per chain).")) {
            // Same as Ctrl+D, next frame (the canvas has focus again then).
            gui::injectMods(gui::Mod::Ctrl, true);
            gui::injectKey(khy::Key::D, true);
            gui::injectKey(khy::Key::D, false);
            gui::injectMods(gui::Mod::Ctrl, false);
        }
        if (ui::menuItem(tb::PlugConnectedX, "Remove Its Wires", nullptr, false, "Unplug every wire into and out of this node.")) {
            const std::string before = graph.toJson();
            const std::vector<GraphLink> links = graph.links;
            for (const GraphLink& k : links)
                if (k.fromNode == g.menuNode || k.toNode == g.menuNode) graph.disconnect(k);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove wires", before);
        }
        if (g.selected.size() > 1 && ui::menuItem(tb::BoxModel2, "Make a Block", nullptr, false,
                                                  "Put the picked nodes inside a block of your own: one node stands in for them, and every use of it changes when you change it.")) {
            const std::string before = graph.toJson();
            const NodeGraph::MadeBlock made = graph.makeBlock(g.library, std::vector<int>(g.selected.begin(), g.selected.end()), "My block");
            if (made.block) {
                g.selected = { made.use };
                g.changed();
                pushGraphStep(m_undo, m_graphView, "Make a block", before);
            } else {
                m_status = "Can't make a block: " + made.error;
                m_statusUntil = float(gui::time()) + 5.0f;
            }
        }
        gui::endPopup();
    }
    if (gui::beginPopup("##wireMenu")) {
        if (g.menuLink >= 0 && size_t(g.menuLink) < graph.links.size() && ui::menuItem(tb::PlugConnectedX, "Remove Wire", "Alt+Click", false, "Unplug this wire.")) {
            const std::string before = graph.toJson();
            graph.disconnect(graph.links[size_t(g.menuLink)]);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove link", before);
        }
        gui::endPopup();
    }

    // The node search.
    if (g.addWanted) {
        g.addWanted = false;
        if (g.addAt.x > 1e29f) g.addAt = cv.toCanvas(origin + size * 0.5f, origin);
        g.query[0] = 0;
        g.addRow = 0;
        g.addJustOpened = true;
        if (!g.addLinks) g.addBefore = graph.toJson();
        gui::setNextWindowPos(iv(cv.toScreen(g.addAt, origin)));
        gui::openPopup("##addNode");
    }
    gui::setNextWindowSizeConstraints(glm::vec2(fs * 20.0f, 0.0f), glm::vec2(fs * 26.0f, fs * 24.0f));
    if (gui::beginPopup("##addNode")) {
        if (g.addJustOpened) {
            gui::setKeyboardFocusHere();
            g.addJustOpened = false;
        }
        gui::setNextItemWidth(-1.0f);
        if (gui::inputTextWithHint("##q", "Search nodes (name, section or function)", g.query, sizeof g.query)) g.addRow = 0;
        ui::tip("Type part of a node's name, its section or the Lua function it calls; Up/Down pick, Enter adds it.");
        // With a wire hanging: only the nodes it can plug into.
        const std::string fromType = g.addLinks ? pinType(graph, g.library, g.addFromNode, g.addFromPin, g.addFromInput) : std::string();
        std::vector<NodeDef> extra = graph.variableDefs();
        for (NodeDef& d : graph.blockDefs()) extra.push_back(std::move(d));
        std::vector<const NodeDef*> found;
        for (const NodeDef* d : editor::searchNodes(g.library, extra, g.query, 400)) {
            if (d->type == "my:start" || d->type == "my:end") continue;
            if (g.addLinks && fittingPin(*d, fromType, !g.addFromInput).empty()) continue;
            found.push_back(d);
            if (found.size() >= 60) break;
        }
        if (gui::isKeyPressed(khy::Key::Down)) g.addRow = std::min(g.addRow + 1, int(found.size()) - 1);
        if (gui::isKeyPressed(khy::Key::Up)) g.addRow = std::max(g.addRow - 1, 0);
        const NodeDef* chosen = nullptr;
        if (gui::isKeyPressed(khy::Key::Return) && !found.empty()) chosen = found[size_t(std::clamp(g.addRow, 0, int(found.size()) - 1))];
        gui::beginChild("##found", glm::vec2(0.0f, std::min(fs * 1.6f * float(std::max<size_t>(found.size(), 1)), fs * 18.0f)));
        for (size_t i = 0; i < found.size(); ++i) {
            const NodeDef* d = found[i];
            gui::pushId(int(i));
            GraphNode probe;
            probe.type = d->type;
            const glm::vec2 rowStart = gui::cursorScreenPos();
            if (gui::selectable("##row", int(i) == g.addRow, 0, glm::vec2(0.0f, fs * 1.3f))) chosen = d;
            if (int(i) == g.addRow && gui::isKeyPressed(khy::Key::Down, false)) gui::setScrollHereY();
            if (gui::isItemHovered()) {
                g.addRow = int(i);
                if (!d->doc.empty()) ui::itemTip("%s", d->doc.c_str());
            }
            gui::DrawList pl = gui::windowDrawList();
            const float ty = rowStart.y + (fs * 1.3f - fs) * 0.5f;
            drawIcon(pl, kindIcon(d, probe), fs, { rowStart.x + fs * 0.2f, ty }, ui::colour(kindHue(d, probe)));
            pl.addText(glm::vec2(rowStart.x + fs * 1.6f, ty), ui::colour(ui::Colour::Mist), d->title.c_str());
            const glm::vec2 cs = gui::calcTextSize(d->category.c_str());
            pl.addText(glm::vec2(rowStart.x + gui::contentRegionAvail().x - cs.x - fs * 0.3f, ty), ui::colour(ui::Colour::Muted), d->category.c_str());
            gui::popId();
        }
        if (found.empty()) gui::textDisabled(g.addLinks ? "No node takes that wire." : "Nothing matches.");
        gui::endChild();
        if (chosen) {
            const std::string type = chosen->type;
            const std::string title = chosen->title;
            const int id = graph.add(type, glm::round(g.addAt));
            if (GraphNode* made = graph.find(id)) made->inside = g.level;
            if (g.addLinks) {
                const NodeDef* d = graph.nodeDef(g.library, *graph.find(id));
                const std::string pin = d ? fittingPin(*d, fromType, !g.addFromInput) : std::string();
                if (!pin.empty()) {
                    if (g.addFromInput) graph.connect(g.library, { id, pin, g.addFromNode, g.addFromPin });
                    else graph.connect(g.library, { g.addFromNode, g.addFromPin, id, pin });
                }
                // A new node to the left of the input it feeds, so the wire doesn't double back.
                if (g.addFromInput) {
                    const NodeLayout nl = editor::layoutNode(graph, g.library, *graph.find(id), textWidth, fs);
                    graph.find(id)->pos.x -= nl.size.x;
                }
            }
            g.selected = { id };
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Add " + title, g.addBefore);
            gui::closeCurrentPopup();
        }
        if (gui::isKeyPressed(khy::Key::Escape)) {
            if (g.addLinks) pushGraphStep(m_undo, m_graphView, "Remove link", g.addBefore);
            gui::closeCurrentPopup();
        }
        gui::endPopup();
    } else if (g.addLinks && !g.addBefore.empty() && !gui::isPopupOpen("##addNode")) {
        // Closed by a click elsewhere: the wire that was picked up stays off, as one step.
        pushGraphStep(m_undo, m_graphView, "Remove link", g.addBefore);
        g.addLinks = false;
        g.addBefore.clear();
    }

    // Typing a value into a pin's box.
    if (g.editWanted) {
        g.editWanted = false;
        for (const GraphViewState::ValueBox& b : g.valueBoxes)
            if (b.node == g.editNode && b.pin == g.editPin) gui::setNextWindowPos(glm::vec2(b.lo.x - fs * 0.4f, b.lo.y - fs * 0.4f));
        gui::openPopup("##editValue");
        g.addJustOpened = true;
    }
    if (gui::beginPopup("##editValue")) {
        GraphNode* n = graph.find(g.editNode);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        const PinDef* pd = def ? def->input(g.editPin) : nullptr;
        const std::string type = pd ? pd->type : "any";
        gui::textDisabled("%s (%s)", pd && !pd->label.empty() ? pd->label.c_str() : g.editPin.c_str(), type.c_str());
        if (g.addJustOpened) {
            gui::setKeyboardFocusHere();
            g.addJustOpened = false;
        }
        gui::setNextItemWidth(fs * 14.0f);
        ui::pushFont(ui::font(ui::Font::Code));
        const bool enter = gui::inputText("##v", g.editText, sizeof g.editText, gui::InputTextFlags::EnterReturnsTrue);
        gui::popFont();
        std::string lua;
        const bool valid = g.editText[0] == 0 || valueToLua(type, g.editText, lua);
        if (!valid) ui::message(ui::Colour::Bad, ("Not a " + type + ": " + typeExplained(type)).c_str());
        else gui::textDisabled(g.editText[0] ? "Enter keeps it, Esc leaves it." : "Empty: the pin's default (%s).", pd && !pd->fallback.empty() ? pd->fallback.c_str() : "none");
        if (enter && valid && n) {
            const std::string before = graph.toJson();
            if (g.editText[0]) n->values[g.editPin] = g.editText;
            else n->values.erase(g.editPin);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Set " + (pd ? pd->label : g.editPin), before);
            gui::closeCurrentPopup();
        }
        if (gui::isKeyPressed(khy::Key::Escape)) gui::closeCurrentPopup();
        gui::endPopup();
    }
}

// ---------------------------------------------------------------- the Lua beside it

void EditorModule::graphLuaPanel(float width) {
    GraphViewState& g = graphView();
    if (g.material) {
        materialLookPanel(g, width);
        return;
    }
    const float fs = gui::fontSize();
    ui::heading(tb::Code, "Lua");
    gui::sameLine();
    gui::textDisabled("what the game runs");
    ui::explain("The graph as Lua",
                "Made from the graph every time it changes: this is what the game runs. Hover a line to light up the node it came from; click to pick it. "
                "Lines the checker found something in have a mark in the gutter.");
    gui::separator();
    std::map<int, Severity> marked; // Lua line -> worst finding on it
    for (const Diagnostic& d : g.diags)
        for (const DiagnosticRelated& r : d.related)
            if (r.line > 0 && r.message.find("Lua") != std::string::npos) {
                auto it = marked.find(r.line);
                if (it == marked.end() || int(d.severity) < int(it->second)) marked[r.line] = d.severity;
            }
    ui::pushFont(ui::font(ui::Font::Code));
    gui::beginChild("##lua", glm::vec2(0, 0), gui::ChildFlags::None, gui::WindowFlags::HorizontalScrollbar);
    const float lineH = gui::textLineHeightWithSpacing();
    const float gutter = gui::calcTextSize("0000").x + fs * 1.2f;
    gui::DrawList dl = gui::windowDrawList();
    int hoverNode = 0;
    // Tokens by line, for colouring.
    std::vector<std::vector<const LuaToken*>> byLine(g.luaLines.size());
    for (const LuaToken& t : g.tokens)
        if (t.line >= 1 && size_t(t.line) <= byLine.size()) byLine[size_t(t.line - 1)].push_back(&t);
    gui::ListClipper clip;
    clip.begin(int(g.luaLines.size()), lineH);
    while (clip.step()) {
        for (int i = clip.displayStart; i < clip.displayEnd; ++i) {
            const std::string& text = g.luaLines[size_t(i)];
            const int node = size_t(i) < g.compiled.lineNode.size() ? g.compiled.lineNode[size_t(i)] : 0;
            const glm::vec2 at = gui::cursorScreenPos();
            const float w = std::max(gui::contentRegionAvail().x, gui::calcTextSize(text.c_str()).x + gutter + fs);
            gui::pushId(i);
            gui::invisibleButton("##line", glm::vec2(w, lineH));
            const bool hot = gui::isItemHovered();
            if (hot && node) hoverNode = node;
            if (gui::isItemClicked() && node) {
                g.selected = { node };
                if (const GraphNode* n = g.shown.graph.find(node); n && n->inside != g.level) g.level = n->inside;
                g.focusNode = node;
            }
            gui::popId();
            const bool lit = node && (g.selected.count(node) || node == g.luaHoverNode);
            if (lit || hot) dl.addRectFilled(at, glm::vec2(at.x + w, at.y + lineH), ui::colour(hot ? ui::Colour::Panel : ui::Colour::Violet, hot ? 1.0f : 0.35f));
            char num[12];
            std::snprintf(num, sizeof num, "%4d", i + 1);
            dl.addText(at, ui::colour(ui::Colour::Muted, 0.8f), num);
            if (auto m = marked.find(i + 1); m != marked.end()) {
                const ui::Icon ic = severityIcon(m->second);
                drawIcon(dl, ic, fs * 0.9f, { at.x + gui::calcTextSize("0000").x + fs * 0.15f, at.y }, ui::colour(severityHue(m->second, m_prefs.strict)));
            }
            // The line, span by span (what no token covers is plain text).
            const float x0 = at.x + gutter;
            const float cw = gui::calcTextSize("M").x; // Fira Code: every character is as wide
            dl.addText(glm::vec2(x0, at.y), ui::colour(ui::Colour::Mist, 0.85f), text.c_str());
            for (const LuaToken* t : byLine[size_t(i)]) {
                if (t->col < 1 || size_t(t->col - 1) >= text.size()) continue;
                const size_t from = size_t(t->col - 1), len = std::min(size_t(t->len), text.size() - from);
                const float x = x0 + cw * float(from);
                // Paint over the plain text with the token's colour.
                dl.addRectFilled(glm::vec2(x, at.y), glm::vec2(x + cw * float(len), at.y + lineH), ui::colour(lit || hot ? (hot ? ui::Colour::Panel : ui::Colour::Plum) : ui::Colour::Plum));
                if (lit && !hot) dl.addRectFilled(glm::vec2(x, at.y), glm::vec2(x + cw * float(len), at.y + lineH), ui::colour(ui::Colour::Violet, 0.35f));
                dl.addText(glm::vec2(x, at.y), ui::colour(tokenHue(t->kind)), text.c_str() + from, text.c_str() + from + len);
                if (t->kind == LuaTokenKind::Deprecated)
                    ui::line(dl, glm::vec2(x, at.y + lineH * 0.5f), glm::vec2(x + cw * float(len), at.y + lineH * 0.5f), ui::colour(ui::Colour::Muted));
                if (t->kind == LuaTokenKind::Unknown || t->kind == LuaTokenKind::Error)
                    ui::line(dl, glm::vec2(x, at.y + lineH - 2.0f), glm::vec2(x + cw * float(len), at.y + lineH - 2.0f), ui::colour(ui::Colour::Bad), 1.5f);
            }
        }
    }
    gui::endChild();
    gui::popFont();
    g.luaHoverNode = hoverNode;
}

// ---------------------------------------------------------------- the findings under the canvas

void EditorModule::graphIssueStrip() {
    GraphViewState& g = graphView();
    const float fs = gui::fontSize();
    for (size_t i = 0; i < g.diags.size(); ++i) {
        const Diagnostic& d = g.diags[i];
        gui::pushId(int(i));
        const ui::Colour hue = severityHue(d.severity, m_prefs.strict);
        const GraphNode* n = d.nodeId ? g.shown.graph.find(*d.nodeId) : nullptr;
        const NodeDef* def = n ? g.shown.graph.nodeDef(g.library, *n) : nullptr;
        std::string line = d.message;
        if (def) line = def->title + ": " + line;
        const glm::vec2 at = gui::cursorScreenPos();
        if (gui::selectable("##issue", n && g.selected.count(n->id), 0, glm::vec2(0.0f, fs * 1.3f)) && n) {
            g.selected = { n->id };
            if (n->inside != g.level) g.level = n->inside;
            g.focusNode = n->id;
        }
        if (gui::isItemHovered()) {
            std::string tip = d.tip.empty() ? d.message : d.message + "\n\n" + d.tip;
            for (const DiagnosticRelated& r : d.related) tip += "\n" + r.message + " (line " + std::to_string(r.line) + ")";
            if (n) tip += "\n\nClick to go to the node.";
            ui::itemTip("%s", tip.c_str());
        }
        gui::DrawList dl = gui::windowDrawList();
        const float ty = at.y + (fs * 1.3f - fs) * 0.5f;
        drawIcon(dl, severityIcon(d.severity), fs, { at.x + fs * 0.2f, ty }, ui::colour(hue));
        float x = at.x + fs * 1.6f;
        if (!d.code.empty()) {
            ui::pushFont(ui::font(ui::Font::Code));
            dl.addText(glm::vec2(x, ty), ui::colour(hue), d.code.c_str());
            x += gui::calcTextSize(d.code.c_str()).x + fs * 0.7f;
            gui::popFont();
        }
        dl.addText(glm::vec2(x, ty), ui::colour(d.severity == Severity::Hint ? ui::Colour::Muted : ui::Colour::Mist), line.c_str());
        gui::popId();
    }
}


// ---------------------------------------------------------------- variables and own-block pins in the inspector

namespace {

const char* const kTypeIds[] = { "number", "bool", "text", "vec", "thing", "block", "sound", "model", "instance", "list" };
const char* const kTypeNames = "Number\0Yes or no\0Text\0Place (x y z)\0Thing\0Block\0Sound\0Model\0Shown model\0List\0";

int typeIndex(const std::string& t) {
    for (int i = 0; i < 10; ++i)
        if (t == kTypeIds[i]) return i;
    return 0;
}

// A one-line text box that keeps what is typed while it has focus; true on Enter with the text in `out`.
bool editField(GraphViewState& g, const std::string& key, const std::string& current, std::string& out, float width) {
    char tmp[96];
    const bool mine = g.fieldKey == key;
    snprintf(tmp, sizeof tmp, "%s", (mine ? g.fieldText : current).c_str());
    gui::setNextItemWidth(width);
    const bool enter = gui::inputText("##f", tmp, sizeof tmp, gui::InputTextFlags::EnterReturnsTrue);
    if (gui::isItemActive()) {
        g.fieldKey = key;
        g.fieldText = tmp;
    } else if (mine) {
        g.fieldKey.clear();
    }
    if (enter) out = tmp;
    return enter;
}

} // namespace

void EditorModule::graphVariablesUi(GraphViewState& g) {
    NodeGraph& graph = g.shown.graph;
    const float fs = gui::fontSize();
    auto apply = [&](const char* label, const std::string& before, bool ok, const std::string& why) {
        if (ok) {
            g.inspectorError.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, label, before);
        } else {
            g.inspectorError = why;
        }
    };
    // The graph's name (G73): it names the file Save makes in graphs/ (a graph already saved keeps its file).
    {
        gui::textDisabled("Name");
        gui::sameLine();
        std::string typed;
        if (editField(g, "graphname", graph.name, typed, fs * 12.0f) && !typed.empty() && typed != graph.name) {
            const std::string before = graph.toJson();
            graph.name = typed;
            apply("Name the graph", before, true, "");
        }
        ui::itemTip(g.shown.ownFile ? "The graph's name. It is already saved to its own file, which keeps its name; Enter changes the name only."
                                    : "The graph's name. Save writes it to the game's graphs/ folder as this name (spaces become underscores). Enter to change it.");
    }
    ui::Section sec(tb::Variable, "Variables", true, "Named values the graph remembers (a score, a count). Each gets a Get and a Set node.");
    if (!sec) return;
    if (graph.variables.empty()) gui::textDisabled("None yet. Type a name below and press Add.");
    for (size_t i = 0; i < graph.variables.size(); ++i) {
        const GraphVariable v = graph.variables[i];
        gui::pushId(int(i));
        std::string typed;
        if (editField(g, "var" + std::to_string(i) + "n", v.name, typed, fs * 8.0f) && typed != v.name) {
            const std::string before = graph.toJson();
            std::string why;
            const bool ok = graph.renameVariable(v.name, typed, &why);
            apply("Rename variable", before, ok, why);
        }
        ui::itemTip("The variable's name. Enter renames it everywhere it is used.");
        gui::sameLine();
        int ti = typeIndex(v.type);
        gui::setNextItemWidth(fs * 8.0f);
        if (gui::combo("##t", &ti, kTypeNames)) {
            const std::string before = graph.toJson();
            GraphVariable nv = v;
            nv.type = kTypeIds[ti];
            nv.start.clear();
            std::string why;
            const bool ok = graph.changeVariable(v.name, nv, &why);
            apply("Change variable type", before, ok, why);
        }
        ui::itemTip("What the variable holds. Changing it clears its start value and takes off wires that no longer fit.");
        if (i < graph.variables.size() && graph.variables[i].name == v.name) {
            gui::textDisabled("starts as");
            gui::sameLine();
            if (editField(g, "var" + std::to_string(i) + "s", v.start, typed, fs * 8.0f)) {
                const std::string before = graph.toJson();
                GraphVariable nv = v;
                nv.start = typed;
                std::string why;
                const bool ok = graph.changeVariable(v.name, nv, &why);
                apply("Change variable start", before, ok, why);
            }
            ui::itemTip("The value it has when the game starts. Empty means the type's empty value (0, no, nothing).");
            gui::sameLine();
            bool shared = v.shared;
            if (gui::checkbox("one for all", &shared)) {
                const std::string before = graph.toJson();
                GraphVariable nv = v;
                nv.shared = shared;
                std::string why;
                const bool ok = graph.changeVariable(v.name, nv, &why);
                apply("Change variable sharing", before, ok, why);
            }
            ui::itemTip("On: the whole graph has one value (a level's score). Off: each placed thing or model keeps its own.");
            if (ui::button(tb::Trash, "Delete", "Take the variable away with its Get and Set nodes.")) {
                const std::string before = graph.toJson();
                graph.removeVariable(v.name);
                apply("Delete variable", before, true, {});
            }
        }
        gui::popId();
        gui::separator();
    }
    gui::setNextItemWidth(fs * 10.0f);
    gui::inputTextWithHint("##newvar", "New variable name", g.newVarName, sizeof g.newVarName);
    ui::itemTip("Letters, digits, spaces and _. A number variable starting at 0 is made; change its type after.");
    gui::sameLine();
    if (ui::button(tb::Plus, "Add", "Make a variable with this name.")) {
        const std::string before = graph.toJson();
        GraphVariable nv;
        nv.name = g.newVarName;
        nv.start = "0";
        std::string why;
        const bool ok = graph.addVariable(nv, &why);
        if (ok) g.newVarName[0] = 0;
        apply("Add variable", before, ok, why);
    }
    if (!g.inspectorError.empty()) ui::message(ui::Colour::Bad, g.inspectorError.c_str());
}

void EditorModule::graphBlockPinsUi(GraphViewState& g) {
    NodeGraph& graph = g.shown.graph;
    const GraphBlock* block = graph.block(g.level);
    if (!block) return;
    const float fs = gui::fontSize();
    const int bid = block->id;
    ui::Section sec(tb::Plug, "Pins of this block", true, "The values this block takes in and gives out, as the nodes using it show them.");
    if (!sec) return;
    auto apply = [&](const char* label, const std::string& before, bool ok) {
        if (ok) {
            g.inspectorError.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, label, before);
        } else {
            g.inspectorError = "That pin could not be changed.";
        }
    };
    for (int side = 0; side < 2; ++side) {
        const bool input = side == 0;
        gui::textDisabled(input ? "Values in" : "Values out");
        const std::vector<PinDef> pins = input ? block->inputs : block->outputs;
        if (pins.empty()) gui::textDisabled("none");
        for (size_t i = 0; i < pins.size(); ++i) {
            const PinDef& pd = pins[i];
            gui::pushId(side * 1000 + int(i));
            std::string typed;
            if (editField(g, "pin" + std::to_string(side) + "_" + std::to_string(i), pd.label, typed, fs * 7.0f) && !typed.empty()) {
                const std::string before = graph.toJson();
                apply("Rename block pin", before, graph.setBlockPin(bid, input, pd.name, pd.type, typed));
            }
            ui::itemTip("What the pin is called on the block.");
            gui::sameLine();
            int ti = typeIndex(pd.type);
            gui::setNextItemWidth(fs * 7.0f);
            if (gui::combo("##t", &ti, kTypeNames)) {
                const std::string before = graph.toJson();
                apply("Change block pin type", before, graph.setBlockPin(bid, input, pd.name, kTypeIds[ti], pd.label));
            }
            ui::itemTip("What the pin carries. Changing it takes off wires that no longer fit.");
            gui::sameLine();
            if (ui::button(tb::Trash, "Delete", "Take the pin off the block, with its wires.")) {
                const std::string before = graph.toJson();
                apply("Delete block pin", before, graph.removeBlockPin(bid, input, pd.name));
            }
            gui::popId();
        }
        if (ui::button(tb::Plus, input ? "Add a value in" : "Add a value out", "Gives the block one more value, a number to start with; change its type and name above.")) {
            const std::string before = graph.toJson();
            const std::string name = graph.addBlockPin(bid, input, "number", input ? "In" : "Out");
            apply(input ? "Add block input" : "Add block output", before, !name.empty());
        }
    }
    if (!g.inspectorError.empty()) ui::message(ui::Colour::Bad, g.inspectorError.c_str());
}

// Steps for KHY_EDITOR_RUN (pictures and tests), after "graph.new": "graph.addvar=score:number:0" adds a variable (name:type:start),
// "graph.name=My game" names the graph (the file Save makes), "graph.newblock=Bonk" makes an own block and opens it, "graph.addpin=in" or "graph.addpin=out" gives the opened block a value in or out.
bool EditorModule::graphStep(const std::string& id) {
    GraphViewState& g = graphView();
    if (!g.has) return false;
    NodeGraph& graph = g.shown.graph;
    const std::string before = graph.toJson();
    auto done = [&](const char* label) {
        g.changed();
        pushGraphStep(m_undo, m_graphView, label, before);
        return true;
    };
    if (id.rfind("graph.addvar=", 0) == 0) {
        const std::string spec = id.substr(13);
        const size_t a = spec.find(':'), b = a == std::string::npos ? a : spec.find(':', a + 1);
        GraphVariable v;
        v.name = spec.substr(0, a);
        if (a != std::string::npos) v.type = spec.substr(a + 1, b == std::string::npos ? b : b - a - 1);
        if (b != std::string::npos) v.start = spec.substr(b + 1);
        return graph.addVariable(v) && done("Add variable");
    }
    if (id.rfind("graph.name=", 0) == 0) { // "graph.name=My game": the Name field typed and Enter (G73)
        const std::string typed = id.substr(11);
        if (typed.empty()) return false;
        graph.name = typed;
        return done("Name the graph");
    }
    if (id.rfind("graph.newblock=", 0) == 0) {
        g.level = graph.newBlock(id.substr(15));
        return g.level != 0 && done("Make block");
    }
    if (id == "graph.addpin=in" || id == "graph.addpin=out") {
        const bool in = id == "graph.addpin=in";
        return g.level != 0 && !graph.addBlockPin(g.level, in, "number", in ? "In" : "Out").empty() && done("Add block pin");
    }
    return false;
}

// ---------------------------------------------------------------- the inspector while the graph shows

bool EditorModule::graphInspector() {
    if (m_tab != Tab::Graph) return false;
    GraphViewState& g = graphView();
    const float fs = gui::fontSize();
    if (!g.has) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Open a graph in the Node Graph tab: a picked node's pins and values show here.");
        gui::popTextWrapPos();
        return true;
    }
    NodeGraph& graph = g.shown.graph;
    auto row = [&](const char* name, const char* tip) {
        gui::tableNextRow();
        gui::tableSetColumnIndex(0);
        gui::alignTextToFramePadding();
        gui::textUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        gui::tableSetColumnIndex(1);
    };
    auto table = [&](const char* id) {
        if (!gui::beginTable(id, 2, gui::TableFlags::SizingStretchProp)) return false;
        gui::tableSetupColumn("name", gui::TableColumnFlags::WidthStretch, 0.4f);
        gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch, 0.6f);
        return true;
    };
    if (g.selected.size() != 1) {
        // The graph as a whole.
        ui::heading(tb::GitFork, graph.name.c_str());
        if (table("##graph")) {
            row("From", "Where the graph is kept.");
            gui::textWrapped("%s", g.shown.file.empty() ? "not saved yet" : g.shown.file.c_str());
            row("Runs as", "How the game runs it.");
            gui::textWrapped("%s", !g.shown.block.empty() ? ("the " + g.shown.block + " block's recipe: for every one placed").c_str()
                                     : g.shown.ownThing                ? "one thing's own graph"
                                                                        : "a graph of its own (the level's)");
            row("Nodes", nullptr);
            gui::text("%zu", graph.nodes.size());
            row("Wires", nullptr);
            gui::text("%zu", graph.links.size());
            row("Your blocks", "Blocks made from picked nodes (Make a Block): double-click one to open it.");
            gui::text("%zu", graph.blocks.size());
            row("Variables", nullptr);
            gui::text("%zu", graph.variables.size());
            gui::endTable();
        }
        gui::dummy(glm::vec2(0, fs * 0.4f));
        graphVariablesUi(g);
        if (g.level != 0) graphBlockPinsUi(g);
        if (g.selected.size() > 1) {
            gui::dummy(glm::vec2(0, fs * 0.4f));
            gui::text("%zu nodes picked", g.selected.size());
            if (ui::button(tb::Trash, "Delete them", "Take the picked nodes away, with their wires (Del).")) {
                const std::string before = graph.toJson();
                for (int id : g.selected) graph.remove(id);
                g.selected.clear();
                g.changed();
                pushGraphStep(m_undo, m_graphView, "Delete nodes", before);
            }
        } else {
            gui::dummy(glm::vec2(0, fs * 0.4f));
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("Click a node to see its pins here. Shift or Ctrl adds to the pick; drag on empty canvas to pick with a box.");
            gui::popTextWrapPos();
        }
        return true;
    }
    const int id = *g.selected.begin();
    GraphNode* n = graph.find(id);
    if (!n) {
        g.selected.clear();
        return true;
    }
    const NodeDef* def = graph.nodeDef(g.library, *n);
    ui::icon(kindIcon(def, *n), ui::colour(kindHue(def, *n)));
    gui::sameLine();
    ui::pushFont(ui::font(ui::Font::Heading));
    gui::textUnformatted(def ? def->title.c_str() : n->type.c_str());
    gui::popFont();
    gui::textDisabled("%s", kindName(def, *n));
    gui::separator();
    gui::pushTextWrapPos(0.0f);
    if (def && !def->doc.empty()) gui::textUnformatted(def->doc.c_str());
    if (!def) ui::message(ui::Colour::Bad, ("This build has no node \"" + n->type + "\".").c_str());
    gui::popTextWrapPos();
    if (def && !def->function.empty()) {
        ui::pushFont(ui::font(ui::Font::Code));
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Periwinkle)), "%s()", def->function.c_str());
        gui::popFont();
        ui::itemTip("The Lua function this node calls.");
    }
    if (!def) return true;
    auto pinIcon = [&](const PinDef& p) {
        ui::icon(p.flow() ? tb::CaretRight : tbf::Circle, ui::colour(pinHue(p.type)));
        gui::sameLine(0.0f, fs * 0.3f);
    };
    auto nodeTitle = [&](int other) {
        const GraphNode* o = graph.find(other);
        const NodeDef* od = o ? graph.nodeDef(g.library, *o) : nullptr;
        return od ? od->title : std::string("node ") + std::to_string(other);
    };
    if (!def->inputs.empty()) {
        gui::dummy(glm::vec2(0, fs * 0.3f));
        ui::heading(tb::ArrowLeft, "In");
        if (table("##in")) {
            for (const PinDef& p : def->inputs) {
                gui::pushId(p.name.c_str());
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::alignTextToFramePadding();
                pinIcon(p);
                gui::textUnformatted(p.flow() && p.name == ">" ? "Runs after" : (p.label.empty() ? p.name.c_str() : p.label.c_str()));
                ui::itemTip("%s (%s)", typeExplained(p.type), p.type.c_str());
                gui::tableSetColumnIndex(1);
                if (p.flow()) {
                    int count = 0;
                    for (const GraphLink& k : graph.links)
                        if (k.toNode == id && k.toPin == p.name) ++count;
                    gui::alignTextToFramePadding();
                    if (count) gui::text("%d step%s", count, count == 1 ? "" : "s");
                    else gui::textDisabled("nothing yet");
                } else if (const GraphLink* k = graph.linkInto(id, p.name)) {
                    const std::string from = nodeTitle(k->fromNode) + " \xc2\xb7 " + k->fromPin;
                    if (gui::selectable(from.c_str())) {
                        g.selected = { k->fromNode };
                        g.focusNode = k->fromNode;
                    }
                    ui::itemTip("Wired from this node: click to go to it.");
                } else {
                    char buf[160];
                    const auto v = n->values.find(p.name);
                    std::snprintf(buf, sizeof buf, "%s", v != n->values.end() ? v->second.c_str() : "");
                    gui::setNextItemWidth(-1.0f);
                    ui::pushFont(ui::font(ui::Font::Code));
                    const bool edited = gui::inputTextWithHint("##v", p.fallback.empty() ? "needed" : p.fallback.c_str(), buf, sizeof buf, gui::InputTextFlags::EnterReturnsTrue);
                    gui::popFont();
                    std::string lua;
                    const bool valid = buf[0] == 0 || valueToLua(p.type, buf, lua);
                    ui::itemTip("%s\n%s", typeExplained(p.type), p.fallback.empty() ? "Needed: type one or wire one in." : ("Left empty, it is " + p.fallback + ".").c_str());
                    if ((edited || gui::isItemDeactivatedAfterEdit()) && valid && (v == n->values.end() ? std::string() : v->second) != buf) {
                        const std::string before = graph.toJson();
                        if (buf[0]) n->values[p.name] = buf;
                        else n->values.erase(p.name);
                        g.changed();
                        pushGraphStep(m_undo, m_graphView, "Set " + (p.label.empty() ? p.name : p.label), before);
                    }
                    if (!valid) gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "not a %s", p.type.c_str());
                }
                gui::popId();
            }
            gui::endTable();
        }
    }
    if (!def->outputs.empty()) {
        gui::dummy(glm::vec2(0, fs * 0.3f));
        ui::heading(tb::ArrowRight, "Out");
        if (table("##out")) {
            for (const PinDef& p : def->outputs) {
                gui::pushId(p.name.c_str());
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::alignTextToFramePadding();
                pinIcon(p);
                gui::textUnformatted(p.flow() && p.name == ">" ? "Then" : (p.label.empty() ? p.name.c_str() : p.label.c_str()));
                ui::itemTip("%s (%s)", typeExplained(p.type), p.type.c_str());
                gui::tableSetColumnIndex(1);
                std::vector<int> to;
                for (const GraphLink& k : graph.links)
                    if (k.fromNode == id && k.fromPin == p.name) to.push_back(k.toNode);
                gui::alignTextToFramePadding();
                if (to.empty()) gui::textDisabled("not wired");
                for (size_t i = 0; i < to.size(); ++i) {
                    gui::pushId(int(i));
                    if (gui::selectable(nodeTitle(to[i]).c_str())) {
                        g.selected = { to[i] };
                        g.focusNode = to[i];
                    }
                    gui::popId();
                }
                gui::popId();
            }
            gui::endTable();
        }
    }
    // What the checker says about this node.
    bool any = false;
    for (const Diagnostic& d : g.diags) {
        if (!d.nodeId || *d.nodeId != id) continue;
        if (!any) {
            gui::dummy(glm::vec2(0, fs * 0.3f));
            ui::heading(tb::ListCheck, "Checker");
            any = true;
        }
        ui::icon(severityIcon(d.severity), ui::colour(severityHue(d.severity, m_prefs.strict)));
        gui::sameLine();
        gui::pushTextWrapPos(0.0f);
        gui::textUnformatted((d.code.empty() ? d.message : d.code + "  " + d.message).c_str());
        gui::popTextWrapPos();
    }
    return true;
}

} // namespace khy
