// The editor's node graph view (phase 3, docs/EDITOR.md "The node graph
// view"): a graph's nodes, pins and wires on a canvas that pans and zooms,
// built and changed with the mouse (drag a wire out of a pin, Space for the
// node search), with the graph checker's findings drawn on the nodes they
// are about and the Lua it becomes beside it. The layout, hit testing and
// file reading are in kke/EditorGraph.h (tested); this file draws.
#include "kke/modules/EditorModule.h"
#include "kke/Parse.h"

#include "kke/Application.h"
#include "kke/Diagnostic.h"
#include "kke/EditorGraph.h"
#include "kke/EditorIcons.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Log.h"
#include "kke/LuaCheck.h"
#include "kke/NodeGraph.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>
#include <utility>

namespace kke {

namespace nf = ui::icons::nf;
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

    editor::GraphCanvas canvas;
    bool fitPending = true;
    int fitFrames = 0; // a fit is done over a few frames: the page's size settles after it opens
    int level = 0;           // 0: the graph itself; else the id of one of its own blocks, opened
    std::set<int> selected;
    std::vector<NodeLayout> layouts; // this frame's, for the nodes at `level`

    enum class Drag { None, Nodes, Pan, Wire, Box } drag = Drag::None;
    int dragButton = 0;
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
    if (!def) return nf::CodWarning;
    if (node.type.rfind("my:", 0) == 0) return nf::CodSymbolStructure;
    if (node.type.rfind("var:", 0) == 0) return nf::CodSymbolField;
    switch (def->kind) {
    case NodeDef::Kind::Event: return nf::CodSymbolEvent;
    case NodeDef::Kind::Action: return nf::CodPlay;
    case NodeDef::Kind::Flow: return nf::CodTypeHierarchySub;
    case NodeDef::Kind::Value: return nf::CodSymbolVariable;
    }
    return nf::CodSymbolVariable;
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
    case Severity::Error: return nf::CodError;
    case Severity::Warning: return nf::CodWarning;
    case Severity::Info: return nf::CodInfo;
    case Severity::Hint: return nf::CodLightbulb;
    }
    return nf::CodInfo;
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

ImVec2 iv(const glm::vec2& v) { return ImVec2(v.x, v.y); }
glm::vec2 gv(const ImVec2& v) { return glm::vec2(v.x, v.y); }

void drawIcon(ImDrawList* dl, ui::Icon icon, float size, const glm::vec2& at, uint32_t colour) {
    dl->AddText(ui::fontFor(icon.set), size, iv(at), colour, ui::utf8(icon).s);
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
    std::filesystem::create_directories(to.parent_path(), ec);
    const std::filesystem::path tmp = to.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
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
    std::filesystem::rename(tmp, to, ec);
    if (ec) {
        error = "can't replace " + to.string() + ": " + ec.message();
        return false;
    }
    return true;
}

} // namespace

// ---------------------------------------------------------------- state, opening and saving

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

// KKE_EDITOR_DOCS_STEP graphpick:<text>: the first node whose type holds the text, picked as a click would.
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

void showSource(GraphViewState& g, editor::GraphSource s) {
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
    editor::GraphSource meta = g.shown;
    meta.graph = NodeGraph{};
    std::weak_ptr<GraphViewState> weak = state;
    auto restore = [weak, meta](const std::string& json) {
        auto s = weak.lock();
        if (!s) return;
        try {
            NodeGraph graph = NodeGraph::fromJson(json, meta.label);
            if (s->shown.label != meta.label || s->shown.file != meta.file) {
                // The step belongs to another graph: show that one again.
                editor::GraphSource back = meta;
                back.graph = std::move(graph);
                showSource(*s, std::move(back));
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

} // namespace

bool EditorModule::openGraph(const std::string& what, std::string* error) {
    GraphViewState& g = graphView();
    auto fail = [&](const std::string& why) {
        g.openError = why;
        if (error) *error = why;
        log::get(name())->warn("Node graph: {}", why);
        return false;
    };
    if (what.empty() || what == "new") {
        editor::GraphSource s;
        s.label = "New graph";
        s.graph.name = "New graph";
        g.sources = { s };
        showSource(g, s);
    } else if (std::error_code ec; std::filesystem::is_regular_file(what, ec)) {
        std::string why;
        std::vector<editor::GraphSource> found = editor::graphsInFile(what, &why);
        if (found.empty()) return fail(why);
        g.sources = found;
        showSource(g, found.front());
    } else {
        std::string want = what;
        for (char& c : want) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (want.rfind("example:", 0) == 0) want = want.substr(8);
        std::vector<editor::GraphSource> examples = editor::exampleGraphs();
        auto it = std::find_if(examples.begin(), examples.end(), [&](const editor::GraphSource& s) { return s.block == want; });
        if (it == examples.end()) return fail("No graph file or example called \"" + what + "\".");
        g.sources = std::move(examples);
        showSource(g, *it);
    }
    g.openError.clear();
    m_tab = Tab::Graph;
    if (error) error->clear();
    return true;
}

bool EditorModule::saveGraph(std::string* message) {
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
            const std::string root = scripts ? scripts->gameFolder() : std::string();
            if (root.empty()) {
                msg = "Not saved: this game has no folder of its own to put graphs/ in.";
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
            if (writeFile(to, g.shown.graph.toJson(), why)) {
                ok = true;
                const bool copy = !g.shown.ownFile;
                g.shown.file = to.generic_string();
                g.shown.ownFile = true;
                g.dirty = false;
                g.filesAt = -100.0;
                msg = (copy ? "Saved a copy of the graph to " : "Saved the graph to ") + to.generic_string();
            } else {
                msg = "Not saved: " + why;
            }
        }
    }
    log::get(name())->info("{}", msg);
    m_status = msg;
    m_statusUntil = float(ImGui::GetTime()) + 4.0f;
    if (message) *message = msg;
    return ok;
}

// ---------------------------------------------------------------- the page

void EditorModule::graphPage() {
    GraphViewState& g = graphView();
    if (!g.libraryMade) {
        auto* scripts = m_app->getModule<ScriptModule>();
        static const std::vector<ApiFunction> noFunctions;
        static const std::vector<ApiEvent> noEvents;
        g.library = editor::graphLibrary(scripts ? scripts->vm().apiFunctions() : noFunctions, scripts ? scripts->vm().apiEvents() : noEvents);
        g.libraryMade = true;
    }
    // The checker runs when the graph changed (or strict mode was flipped).
    if (g.has && (g.checkedVersion != g.version || g.checkedStrict != m_prefs.strict)) {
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

    const float fs = ImGui::GetFontSize();
    ImGui::SetCursorPos(ImVec2(fs * 0.5f, fs * 0.35f));
    ImGui::BeginGroup();
    graphToolbar();
    ImGui::EndGroup();
    ImGui::SetCursorPosX(0.0f);
    ImGui::Dummy(ImVec2(0.0f, fs * 0.1f));
    ui::line(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y),
             ui::colour(ui::Colour::Panel), 1.0f);

    if (!g.has) {
        // Nothing open yet: what can be.
        ImGui::SetCursorPos(ImVec2(fs * 1.5f, ImGui::GetCursorPosY() + fs));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(fs * 42.0f);
        ui::heading(nf::CodRepoForked, "Node graphs");
        ImGui::TextUnformatted("A node graph is a script drawn as blocks and wires: an event starts a chain, steps run along the white wires, and "
                               "values flow along the coloured ones into the pins that need them. The game runs the Lua it becomes.");
        ImGui::Dummy(ImVec2(0, fs * 0.4f));
        if (!g.openError.empty()) {
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "%s", g.openError.c_str());
            ImGui::Dummy(ImVec2(0, fs * 0.3f));
        }
        if (ui::button(nf::CodNewFile, "New graph", "Start an empty graph. Space (or a right click on the canvas) adds a node.")) openGraph("new");
        ImGui::Dummy(ImVec2(0, fs * 0.4f));
        ui::heading(nf::CodBook, "Examples");
        for (const editor::GraphSource& s : editor::exampleGraphs()) {
            ImGui::PushID(s.block.c_str());
            const std::string tip = "The play-to-make palette's " + s.graph.name + " block: what it does, as a graph. Open it to see how it is made.";
            if (ui::selectable(nf::CodSymbolEvent, s.label.c_str(), false, tip.c_str())) openGraph(s.block);
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0, fs * 0.4f));
        ui::heading(nf::CodFiles, "In this game");
        if (g.files.empty()) ImGui::TextDisabled("No graph files, scenes with graphs or palette blocks in the game's folder.");
        for (const std::string& f : g.files) {
            ImGui::PushID(f.c_str());
            if (ui::selectable(nf::CodFileCode, std::filesystem::path(f).filename().string().c_str(), false, f.c_str())) openGraph(f);
            ImGui::PopID();
        }
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        return;
    }

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float rowH = fs * 1.3f + ImGui::GetStyle().ItemSpacing.y;
    const float stripH = g.diags.empty() ? 0.0f : std::round(rowH * float(std::min<size_t>(g.diags.size(), 4)) + fs * 0.6f + 2.0f);
    const float luaW = g.showLua ? std::round(std::max(fs * 18.0f, avail.x * 0.36f)) : 0.0f;
    const ImGuiWindowFlags still = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::colour(ui::Colour::Night));
    if (ImGui::BeginChild("##graphCanvas", ImVec2(avail.x - luaW, avail.y - stripH), ImGuiChildFlags_None, still)) graphCanvas();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (g.showLua) {
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::colour(ui::Colour::Plum));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs * 0.5f, fs * 0.4f));
        if (ImGui::BeginChild("##graphLua", ImVec2(luaW, avail.y - stripH), ImGuiChildFlags_AlwaysUseWindowPadding)) graphLuaPanel(luaW);
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar();
    if (stripH > 0.0f) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fs * 0.5f, fs * 0.3f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::colour(ui::Colour::Plum));
        if (ImGui::BeginChild("##graphIssues", ImVec2(avail.x, stripH), ImGuiChildFlags_AlwaysUseWindowPadding)) graphIssueStrip();
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
}

void EditorModule::graphToolbar() {
    GraphViewState& g = graphView();
    const float fs = ImGui::GetFontSize();
    // The game's graph files, looked for every few seconds.
    if (ImGui::GetTime() - g.filesAt > 3.0) {
        g.filesAt = ImGui::GetTime();
        g.files.clear();
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->gameFolder().empty()) {
            std::error_code ec;
            auto it = std::filesystem::recursive_directory_iterator(scripts->gameFolder(), std::filesystem::directory_options::skip_permission_denied, ec);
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
    const std::string current = g.has ? std::string(ui::utf8(nf::CodRepoForked).s) + "  " + g.shown.label + (g.dirty ? std::string("  ") + ui::utf8(nf::CodCircleFilled).s : std::string())
                                      : std::string(ui::utf8(nf::CodRepoForked).s) + "  Open a graph";
    ImGui::SetNextItemWidth(fs * 16.0f);
    if (ImGui::BeginCombo("##graphPick", current.c_str(), ImGuiComboFlags_HeightLarge)) {
        if (ui::selectable(nf::CodNewFile, "New graph", false, "An empty graph to build from nothing.")) openGraph("new");
        if (g.sources.size() > 1 && !g.sources.front().file.empty()) {
            ImGui::SeparatorText(std::filesystem::path(g.sources.front().file).filename().string().c_str());
            for (size_t i = 0; i < g.sources.size(); ++i) {
                ImGui::PushID(int(i));
                const editor::GraphSource& s = g.sources[i];
                if (ui::selectable(nf::CodRepoForked, s.label.c_str(), g.has && s.label == g.shown.label, "Another graph in the same file.")) showSource(g, s);
                ImGui::PopID();
            }
        }
        ImGui::SeparatorText("Examples");
        for (const editor::GraphSource& s : editor::exampleGraphs()) {
            ImGui::PushID(s.block.c_str());
            const std::string tip = "The play-to-make palette's " + s.graph.name + " block, as a graph. Save makes your own copy.";
            if (ui::selectable(nf::CodBook, s.label.c_str(), g.has && g.shown.label == s.label, tip.c_str())) openGraph(s.block);
            ImGui::PopID();
        }
        ImGui::SeparatorText("In this game");
        if (g.files.empty()) ImGui::TextDisabled("No files with graphs yet.");
        for (const std::string& f : g.files) {
            ImGui::PushID(f.c_str());
            if (ui::selectable(nf::CodFileCode, std::filesystem::path(f).filename().string().c_str(), g.has && g.shown.file == f, f.c_str())) openGraph(f);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    {
        std::string why = "Which graph is shown. A file can hold several (a scene's level graph, its recipes and its things' graphs); the examples are "
                          "the palette's own blocks.";
        if (g.has) why += g.shown.file.empty() ? "\n\nThis one is not in a file yet: Save (Ctrl+S) puts it in the game's graphs/ folder."
                                               : "\n\nFrom " + g.shown.file + (g.shown.ownFile ? "" : " (Save writes a copy to graphs/, the file stays as it is)");
        ui::explain("Graph", why.c_str());
    }
    if (!g.has) return;
    ImGui::SameLine();
    if (ui::iconButton(nf::CodSave, "graphSave", "Save", g.shown.ownFile ? "Write the graph back to its file." : "Write a copy of the graph to the game's graphs/ folder.", "Ctrl+S"))
        saveGraph();
    // Inside one of the graph's own blocks: the way back.
    if (g.level != 0) {
        ImGui::SameLine();
        const GraphBlock* b = g.shown.graph.block(g.level);
        const std::string label = std::string("Back to ") + g.shown.graph.name;
        if (ui::button(nf::CodArrowLeft, label.c_str(), "Leave the block and go back to the graph that uses it (Backspace).")) {
            g.level = 0;
            g.selected.clear();
            g.fitPending = true;
        }
        ImGui::SameLine();
        ui::icon(nf::CodChevronRight, ui::colour(ui::Colour::Muted));
        ImGui::SameLine();
        ui::icon(nf::CodSymbolStructure, ui::colour(ui::Colour::Periwinkle));
        ImGui::SameLine();
        ImGui::TextUnformatted(b ? b->title.c_str() : "block");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();
    if (ui::iconButton(nf::CodAdd, "graphAdd", "Add a node", "Search the node library and put one where the canvas's middle is.", "Space")) {
        g.addWanted = true;
        g.addLinks = false;
        g.addAt = glm::vec2(1e30f);
    }
    ImGui::SameLine();
    if (ui::iconButton(nf::CodScreenFull, "graphFrame", "Frame", "Fit the picked nodes (or all of them) in the view.", "F")) g.fitPending = true;
    ImGui::SameLine();
    char zoom[32];
    std::snprintf(zoom, sizeof zoom, "%d%%", int(std::lround(g.canvas.zoom * 100.0f)));
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", zoom);
    ui::explain("Zoom", "How big the canvas is drawn. The wheel zooms around the mouse; Frame (F) fits the graph in the view.");
    ImGui::SameLine();
    ui::pushIconTint(ui::colour(ui::Colour::Teal));
    if (ui::toggle(nf::CodCode, "Show Lua", &g.showLua, "Show Lua", "The Lua the graph becomes, beside it. Hover a line to see which node made it; click to pick that node."))
        g.fitPending = true; // the canvas got narrower or wider
    ui::popIconTint();

    // The checker's verdict, at the right.
    const auto [errors, warnings] = graphProblemCounts();
    int hints = 0;
    for (const Diagnostic& d : g.diags)
        if (d.severity == Severity::Hint || d.severity == Severity::Info) ++hints;
    char verdict[96];
    ui::Icon icon = nf::CodPassFilled;
    ui::Colour hue = ui::Colour::Good;
    if (errors + warnings == 0) {
        std::snprintf(verdict, sizeof verdict, hints ? "Runs (%d hint%s)" : "No problems", hints, hints == 1 ? "" : "s");
    } else {
        std::snprintf(verdict, sizeof verdict, "%d error%s, %d warning%s", errors, errors == 1 ? "" : "s", warnings, warnings == 1 ? "" : "s");
        icon = errors > 0 || m_prefs.strict ? nf::CodError : nf::CodWarning;
        hue = errors > 0 || m_prefs.strict ? ui::Colour::Bad : ui::Colour::Warn;
    }
    const float w = ImGui::CalcTextSize(verdict).x + fs * 2.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + fs, ui::contentRight() - w - fs * 0.5f));
    ImGui::AlignTextToFramePadding();
    ui::icon(icon, ui::colour(hue));
    ImGui::SameLine();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(hue)), "%s", verdict);
    ui::explain("The graph checker",
                m_prefs.strict ? "Checked as you edit: every node's pins, every wire, and the Lua it becomes. Strict mode is on, so warnings count as errors."
                               : "Checked as you edit: every node's pins, every wire, and the Lua it becomes. The list under the canvas has each finding; "
                                 "click one to go to its node. Hints (a node not wired in yet) are faded.");
}

// ---------------------------------------------------------------- the canvas

void EditorModule::graphCanvas() {
    GraphViewState& g = graphView();
    NodeGraph& graph = g.shown.graph;
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fs = ImGui::GetFontSize();
    const glm::vec2 origin = gv(ImGui::GetCursorScreenPos());
    const glm::vec2 size = gv(ImGui::GetContentRegionAvail());
    if (size.x < 8.0f || size.y < 8.0f) return;
    ImGui::InvisibleButton("##area", iv(size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    editor::GraphCanvas& cv = g.canvas;
    const glm::vec2 mouse = gv(io.MousePos);
    const glm::vec2 mouseCanvas = cv.toCanvas(mouse, origin);

    // Layouts of the nodes on this level.
    auto textWidth = [](const std::string& s) { return ImGui::CalcTextSize(s.c_str()).x; };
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
    const bool ctrl = io.KeyCtrl, shift = io.KeyShift;

    // ---- the mouse
    if (hovered && io.MouseWheel != 0.0f && g.drag == GraphViewState::Drag::None) cv.zoomAround(io.MouseWheel, mouse, origin);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        g.pressAt = mouse;
        g.moved = false;
        g.dragButton = 0;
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
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                const GraphNode* n = graph.find(hit.node);
                if (n && n->type.rfind("my:", 0) == 0 && n->type != "my:start" && n->type != "my:end") {
                    // Open the block: its insides fill the canvas.
                    g.level = kke::toInt(n->type.c_str() + 3);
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
        } else if (hit.what == GraphHit::What::Wire && io.KeyAlt) {
            const std::string before = graph.toJson();
            graph.disconnect(graph.links[size_t(hit.link)]);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove link", before);
        } else {
            g.drag = GraphViewState::Drag::Box;
            if (!ctrl && !shift) g.selected.clear();
        }
    }
    for (int b : { 1, 2 }) {
        if (hovered && ImGui::IsMouseClicked(b) && g.drag == GraphViewState::Drag::None) {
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
            cv.pan += gv(io.MouseDelta) / z;
            if (!ImGui::IsMouseDown(g.dragButton)) {
                g.drag = GraphViewState::Drag::None;
                if (!g.moved && g.dragButton == 1) {
                    // A right click, not a drag: the node's menu, the wire's, or the node search.
                    const GraphHit at = editor::hitTest(g.layouts, graph, cv.toCanvas(g.pressAt, origin), pinR);
                    g.menuNode = 0;
                    g.menuLink = -1;
                    if (at.what == GraphHit::What::Node || at.what == GraphHit::What::Pin) {
                        g.menuNode = at.node;
                        if (!g.selected.count(at.node)) g.selected = { at.node };
                        ImGui::OpenPopup("##nodeMenu");
                    } else if (at.what == GraphHit::What::Wire) {
                        g.menuLink = at.link;
                        ImGui::OpenPopup("##wireMenu");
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
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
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
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                g.drag = GraphViewState::Drag::None;
                try {
                    graph = NodeGraph::fromJson(g.before, graph.name);
                    g.changed();
                } catch (const std::exception& e) {
                    log::get("Editor")->warn("Graph cancel: {}", e.what());
                }
                break;
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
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
                        m_statusUntil = float(ImGui::GetTime()) + 4.0f;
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
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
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
    if ((focused || hovered) && !io.WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        if ((ImGui::IsKeyPressed(ImGuiKey_Delete) || (ImGui::IsKeyPressed(ImGuiKey_Backspace) && !g.selected.empty())) && !g.selected.empty()) {
            const std::string before = graph.toJson();
            for (int id : g.selected) graph.remove(id);
            const size_t n = g.selected.size();
            g.selected.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, n == 1 ? "Delete node" : "Delete nodes", before);
        } else if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && g.level != 0) {
            g.level = 0;
            g.fitPending = true;
        }
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_A))
            for (const NodeLayout& l : g.layouts) g.selected.insert(l.node);
        if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_F)) g.fitPending = true;
        if (!ctrl && (ImGui::IsKeyPressed(ImGuiKey_Space) || ImGui::IsKeyPressed(ImGuiKey_Tab))) openAdd(hovered ? mouseCanvas : glm::vec2(1e30f), false);
        if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D) && !g.selected.empty()) {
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
    dl->PushClipRect(iv(origin), iv(origin + size), true);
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
                ui::line(dl, ImVec2(cv.toScreen({ x, 0.0f }, origin).x, origin.y), ImVec2(cv.toScreen({ x, 0.0f }, origin).x, origin.y + size.y), col);
            }
            for (int i = 0;; ++i) {
                const float y = firstY + float(i) * s;
                if (cv.toScreen({ 0.0f, y }, origin).y >= origin.y + size.y) break;
                ui::line(dl, ImVec2(origin.x, cv.toScreen({ 0.0f, y }, origin).y), ImVec2(origin.x + size.x, cv.toScreen({ 0.0f, y }, origin).y), col);
            }
        }
    }

    // The controls, faint, bottom left (under the wires and nodes).
    {
        const char* help = "Drag: move   Wheel: zoom   Right drag: pan   Drag a pin: wire   Space: add   Del: delete   F: frame";
        dl->AddText(ImVec2(origin.x + fs * 0.6f, origin.y + size.y - fs * 1.5f), ui::colour(ui::Colour::Muted, 0.7f), help);
    }

    // Wires under the nodes.
    auto wire = [&](const glm::vec2& a, const glm::vec2& b, uint32_t col, float thick) {
        const float reach = std::max(std::abs(b.x - a.x) * 0.5f, 60.0f);
        dl->AddBezierCubic(iv(cv.toScreen(a, origin)), iv(cv.toScreen(a + glm::vec2(reach, 0.0f), origin)), iv(cv.toScreen(b - glm::vec2(reach, 0.0f), origin)),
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
        dl->AddRectFilled(iv(p0 + glm::vec2(3.0f * z)), iv(p1 + glm::vec2(4.0f * z)), ui::rgba(0, 0, 0, 90), r);
        dl->AddRectFilled(iv(p0), iv(p1), ui::colour(ui::Colour::Panel), r);
        dl->AddRectFilled(iv(p0), ImVec2(p1.x, headerB), ui::colour(hue, 0.30f), r, ImDrawFlags_RoundTop);
        ui::line(dl, ImVec2(p0.x + 1.0f, headerB), ImVec2(p1.x - 1.0f, headerB), ui::colour(hue, 0.85f), std::max(1.0f, 1.5f * z));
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
        dl->AddRect(iv(p0), iv(p1), border, r, bw);
        // Title with its kind's icon.
        const std::string title = def ? def->title : n->type;
        const float ty = p0.y + (l.header * z - text) * 0.5f;
        drawIcon(dl, kindIcon(def, *n), text, { p0.x + pad * 0.7f * z, ty }, ui::colour(hue));
        dl->AddText(nullptr, text, ImVec2(p0.x + (pad * 0.7f + fs * 1.4f) * z, ty), ui::colour(ui::Colour::Mist), title.c_str());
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
                const ImVec2 a(s.x - pr, s.y - pr * 1.15f), b(s.x + pr * 1.1f, s.y), c(s.x - pr, s.y + pr * 1.15f);
                if (on) dl->AddTriangleFilled(a, b, c, pc);
                else dl->AddTriangle(a, b, c, pc, 1.5f);
            } else {
                dl->AddCircleFilled(iv(s), pr, on ? pc : ui::colour(ui::Colour::Night));
                dl->AddCircle(iv(s), pr, pc, 0, 1.5f);
            }
            const bool pinHot = hit.what == GraphHit::What::Pin && hit.node == l.node && hit.pin == p.name && hit.input == p.input;
            if (pinHot) {
                dl->AddCircle(iv(s), pr * 1.9f, ui::colour(ui::Colour::Lilac), 0, 1.5f);
                hoverKey = "pin:" + std::to_string(l.node) + ":" + (p.input ? "in:" : "out:") + p.name;
            }
            if (mk != marks.end() && p.input && mk->second.pins.count(p.name))
                dl->AddCircle(iv(s), pr * 1.7f, ui::colour(severityHue(mk->second.worst, m_prefs.strict)), 0, 1.5f);
            if (small) continue;
            const std::string label = pinShownLabel(p);
            const uint32_t tc = ui::colour(on ? ui::Colour::Mist : ui::Colour::Muted, dim ? 0.4f : 1.0f);
            const float ly = s.y - text * 0.5f;
            if (p.input) {
                float x = s.x + fs * 0.75f * z;
                if (!label.empty()) {
                    dl->AddText(nullptr, text, ImVec2(x, ly), tc, label.c_str());
                    x += textWidth(label) * z;
                }
                if (p.type != "flow" && !on) {
                    // What goes in when nothing is wired: typed, or the pin's own default.
                    const PinDef* pd = def ? def->input(p.name) : nullptr;
                    const bool typed = !p.value.empty();
                    // In a recipe or a thing's own graph, a thing left empty is the thing itself.
                    const bool isMe = !typed && p.type == api_type::Thing && (!g.shown.block.empty() || g.shown.ownThing);
                    const std::string shown = typed ? p.value : isMe ? std::string("me") : (pd && !pd->fallback.empty() ? pd->fallback : std::string("?"));
                    const float bwid = std::max(fs * 3.5f, textWidth(shown) + pad) * z;
                    const glm::vec2 lo{ x + pad * 0.6f * z, s.y - fs * 0.62f * z }, hi{ lo.x + bwid, s.y + fs * 0.62f * z };
                    const bool needs = !typed && !isMe && (!pd || pd->fallback.empty());
                    const bool boxHot = hovered && mouse.x >= lo.x && mouse.y >= lo.y && mouse.x <= hi.x && mouse.y <= hi.y;
                    dl->AddRectFilled(iv(lo), iv(hi), ui::colour(ui::Colour::Night, 0.85f), fs * 0.25f * z);
                    dl->AddRect(iv(lo), iv(hi), ui::colour(boxHot ? ui::Colour::Lilac : (needs ? ui::Colour::Warn : ph), boxHot ? 1.0f : 0.45f), fs * 0.25f * z);
                    dl->AddText(nullptr, text, ImVec2(lo.x + pad * 0.4f * z, ly), ui::colour(typed ? ui::Colour::Mist : (needs ? ui::Colour::Warn : ui::Colour::Muted)),
                                shown.c_str());
                    g.valueBoxes.push_back({ l.node, p.name, lo, hi });
                    if (boxHot) hoverKey = "value:" + std::to_string(l.node) + ":" + p.name;
                }
            } else if (!label.empty()) {
                const float w = textWidth(label) * z;
                dl->AddText(nullptr, text, ImVec2(s.x - fs * 0.75f * z - w, ly), tc, label.c_str());
            }
        }
    }
    // The box being dragged out.
    if (g.drag == GraphViewState::Drag::Box && g.moved) {
        dl->AddRectFilled(iv(glm::min(g.pressAt, mouse)), iv(glm::max(g.pressAt, mouse)), ui::colour(ui::Colour::Lilac, 0.12f));
        dl->AddRect(iv(glm::min(g.pressAt, mouse)), iv(glm::max(g.pressAt, mouse)), ui::colour(ui::Colour::Lilac, 0.8f));
    }
    // An empty graph says how to start.
    if (g.layouts.empty()) {
        const char* hint = g.level ? "This block is empty. Space adds a node inside it." : "An empty graph. Press Space (or right-click) to add a node: start with an event, like When the game starts.";
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        dl->AddText(ImVec2(origin.x + (size.x - ts.x) * 0.5f, origin.y + size.y * 0.45f), ui::colour(ui::Colour::Muted), hint);
    }
    dl->PopClipRect();

    // ---- tooltips, after the mouse rests a moment
    if (hoverKey != g.hoverKey) {
        g.hoverKey = hoverKey;
        g.hoverSince = ImGui::GetTime();
    }
    if (!hoverKey.empty() && ImGui::GetTime() - g.hoverSince > 0.45 && g.drag == GraphViewState::Drag::None && ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(fs * 26.0f);
        const size_t c1 = hoverKey.find(':');
        const std::string what = hoverKey.substr(0, c1);
        const int nodeId = kke::toInt(hoverKey.c_str() + c1 + 1);
        const GraphNode* n = graph.find(nodeId);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        if (what == "node" && n) {
            ui::icon(kindIcon(def, *n), ui::colour(kindHue(def, *n)));
            ImGui::SameLine();
            ImGui::TextUnformatted(def ? def->title.c_str() : n->type.c_str());
            ImGui::TextDisabled("%s", kindName(def, *n));
            if (def && !def->doc.empty()) ImGui::TextUnformatted(def->doc.c_str());
            if (!def) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "This build has no node \"%s\". It is kept, but the graph can't run it.", n->type.c_str());
            if (def && !def->function.empty()) {
                ui::pushFont(ui::font(ui::Font::Code));
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Periwinkle)), "%s()", def->function.c_str());
                ImGui::PopFont();
            }
            ImGui::TextDisabled("Drag to move, double-click a block of your own to open it, right-click for more.");
        } else if (what == "issues") {
            for (const Diagnostic& d : g.diags) {
                if (!d.nodeId || *d.nodeId != nodeId) continue;
                ui::icon(severityIcon(d.severity), ui::colour(severityHue(d.severity, m_prefs.strict)));
                ImGui::SameLine();
                ImGui::TextUnformatted((d.code.empty() ? d.message : d.code + "  " + d.message).c_str());
            }
        } else if (what == "pin" && n) {
            const size_t c2 = hoverKey.find(':', c1 + 1), c3 = hoverKey.find(':', c2 + 1);
            const bool input = hoverKey.compare(c2 + 1, c3 - c2 - 1, "in") == 0;
            const std::string pin = hoverKey.substr(c3 + 1);
            const PinDef* pd = def ? (input ? def->input(pin) : def->output(pin)) : nullptr;
            const std::string type = pd ? pd->type : "any";
            ui::icon(type == "flow" ? nf::CodTriangleRight : nf::CodCircleFilled, ui::colour(pinHue(type)));
            ImGui::SameLine();
            ImGui::Text("%s (%s %s)", pd && !pd->label.empty() ? pd->label.c_str() : pin.c_str(), input ? "in," : "out,", type.c_str());
            ImGui::TextUnformatted(typeExplained(type));
            ImGui::TextDisabled(input ? (type == "flow" ? "Drag from an arrow out to here: this step runs after that one." : "Drag a wire here from a value out, or type a value in its box.")
                                      : (type == "flow" ? "Drag to a step's arrow in: it runs next." : "Drag to the inputs that need this value: one value can feed many."));
            if (pd && !pd->fallback.empty()) ImGui::TextDisabled("When nothing goes in: %s", pd->fallback.c_str());
        } else if (what == "value" && n) {
            const std::string pin = hoverKey.substr(hoverKey.find(':', c1 + 1) + 1);
            const PinDef* pd = def ? def->input(pin) : nullptr;
            ImGui::Text("%s: click to type it", pd && !pd->label.empty() ? pd->label.c_str() : pin.c_str());
            ImGui::TextUnformatted(typeExplained(pd ? pd->type : "any"));
            if (pd && pd->type == api_type::Thing && n->values.count(pin) == 0 && (!g.shown.block.empty() || g.shown.ownThing))
                ImGui::TextDisabled("Left empty, it is me: the thing this graph belongs to.");
            else if (pd && pd->fallback.empty() && (n->values.count(pin) == 0)) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Warn)), "Needed: wire something in or type a value.");
            else if (pd && !pd->fallback.empty()) ImGui::TextDisabled("Left empty, it is %s.", pd->fallback.c_str());
        }
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    // ---- menus and popups
    if (ImGui::BeginPopup("##nodeMenu")) {
        const GraphNode* n = graph.find(g.menuNode);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        ImGui::TextDisabled("%s", def ? def->title.c_str() : "Node");
        ImGui::Separator();
        if (ui::menuItem(nf::CodTrash, "Delete", "Del", false, "Take the picked nodes away, with their wires.")) {
            const std::string before = graph.toJson();
            for (int id : g.selected) graph.remove(id);
            g.selected.clear();
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Delete nodes", before);
        }
        if (ui::menuItem(nf::CodCopy, "Duplicate", "Ctrl+D", false, "A copy of the picked nodes next to them, with the wires between them (events are left out: one per chain).")) {
            // Same as Ctrl+D, next frame (the canvas has focus again then).
            ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
            ImGui::GetIO().AddKeyEvent(ImGuiKey_D, true);
            ImGui::GetIO().AddKeyEvent(ImGuiKey_D, false);
            ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
        }
        if (ui::menuItem(nf::CodDebugDisconnect, "Remove Its Wires", nullptr, false, "Unplug every wire into and out of this node.")) {
            const std::string before = graph.toJson();
            const std::vector<GraphLink> links = graph.links;
            for (const GraphLink& k : links)
                if (k.fromNode == g.menuNode || k.toNode == g.menuNode) graph.disconnect(k);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove wires", before);
        }
        if (g.selected.size() > 1 && ui::menuItem(nf::CodSymbolStructure, "Make a Block", nullptr, false,
                                                  "Put the picked nodes inside a block of your own: one node stands in for them, and every use of it changes when you change it.")) {
            const std::string before = graph.toJson();
            const NodeGraph::MadeBlock made = graph.makeBlock(g.library, std::vector<int>(g.selected.begin(), g.selected.end()), "My block");
            if (made.block) {
                g.selected = { made.use };
                g.changed();
                pushGraphStep(m_undo, m_graphView, "Make a block", before);
            } else {
                m_status = "Can't make a block: " + made.error;
                m_statusUntil = float(ImGui::GetTime()) + 5.0f;
            }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##wireMenu")) {
        if (g.menuLink >= 0 && size_t(g.menuLink) < graph.links.size() && ui::menuItem(nf::CodDebugDisconnect, "Remove Wire", "Alt+Click", false, "Unplug this wire.")) {
            const std::string before = graph.toJson();
            graph.disconnect(graph.links[size_t(g.menuLink)]);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Remove link", before);
        }
        ImGui::EndPopup();
    }

    // The node search.
    if (g.addWanted) {
        g.addWanted = false;
        if (g.addAt.x > 1e29f) g.addAt = cv.toCanvas(origin + size * 0.5f, origin);
        g.query[0] = 0;
        g.addRow = 0;
        g.addJustOpened = true;
        if (!g.addLinks) g.addBefore = graph.toJson();
        ImGui::SetNextWindowPos(iv(cv.toScreen(g.addAt, origin)));
        ImGui::OpenPopup("##addNode");
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(fs * 20.0f, 0.0f), ImVec2(fs * 26.0f, fs * 24.0f));
    if (ImGui::BeginPopup("##addNode")) {
        if (g.addJustOpened) {
            ImGui::SetKeyboardFocusHere();
            g.addJustOpened = false;
        }
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputTextWithHint("##q", "Search nodes (name, section or function)", g.query, sizeof g.query)) g.addRow = 0;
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
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) g.addRow = std::min(g.addRow + 1, int(found.size()) - 1);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) g.addRow = std::max(g.addRow - 1, 0);
        const NodeDef* chosen = nullptr;
        if (ImGui::IsKeyPressed(ImGuiKey_Enter) && !found.empty()) chosen = found[size_t(std::clamp(g.addRow, 0, int(found.size()) - 1))];
        ImGui::BeginChild("##found", ImVec2(0.0f, std::min(fs * 1.6f * float(std::max<size_t>(found.size(), 1)), fs * 18.0f)));
        for (size_t i = 0; i < found.size(); ++i) {
            const NodeDef* d = found[i];
            ImGui::PushID(int(i));
            GraphNode probe;
            probe.type = d->type;
            const ImVec2 rowStart = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##row", int(i) == g.addRow, 0, ImVec2(0.0f, fs * 1.3f))) chosen = d;
            if (int(i) == g.addRow && ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) ImGui::SetScrollHereY();
            if (ImGui::IsItemHovered()) {
                g.addRow = int(i);
                if (!d->doc.empty()) ui::itemTip("%s", d->doc.c_str());
            }
            ImDrawList* pl = ImGui::GetWindowDrawList();
            const float ty = rowStart.y + (fs * 1.3f - fs) * 0.5f;
            drawIcon(pl, kindIcon(d, probe), fs, { rowStart.x + fs * 0.2f, ty }, ui::colour(kindHue(d, probe)));
            pl->AddText(ImVec2(rowStart.x + fs * 1.6f, ty), ui::colour(ui::Colour::Mist), d->title.c_str());
            const ImVec2 cs = ImGui::CalcTextSize(d->category.c_str());
            pl->AddText(ImVec2(rowStart.x + ImGui::GetContentRegionAvail().x - cs.x - fs * 0.3f, ty), ui::colour(ui::Colour::Muted), d->category.c_str());
            ImGui::PopID();
        }
        if (found.empty()) ImGui::TextDisabled(g.addLinks ? "No node takes that wire." : "Nothing matches.");
        ImGui::EndChild();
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
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            if (g.addLinks) pushGraphStep(m_undo, m_graphView, "Remove link", g.addBefore);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else if (g.addLinks && !g.addBefore.empty() && !ImGui::IsPopupOpen("##addNode")) {
        // Closed by a click elsewhere: the wire that was picked up stays off, as one step.
        pushGraphStep(m_undo, m_graphView, "Remove link", g.addBefore);
        g.addLinks = false;
        g.addBefore.clear();
    }

    // Typing a value into a pin's box.
    if (g.editWanted) {
        g.editWanted = false;
        for (const GraphViewState::ValueBox& b : g.valueBoxes)
            if (b.node == g.editNode && b.pin == g.editPin) ImGui::SetNextWindowPos(ImVec2(b.lo.x - fs * 0.4f, b.lo.y - fs * 0.4f));
        ImGui::OpenPopup("##editValue");
        g.addJustOpened = true;
    }
    if (ImGui::BeginPopup("##editValue")) {
        GraphNode* n = graph.find(g.editNode);
        const NodeDef* def = n ? graph.nodeDef(g.library, *n) : nullptr;
        const PinDef* pd = def ? def->input(g.editPin) : nullptr;
        const std::string type = pd ? pd->type : "any";
        ImGui::TextDisabled("%s (%s)", pd && !pd->label.empty() ? pd->label.c_str() : g.editPin.c_str(), type.c_str());
        if (g.addJustOpened) {
            ImGui::SetKeyboardFocusHere();
            g.addJustOpened = false;
        }
        ImGui::SetNextItemWidth(fs * 14.0f);
        ui::pushFont(ui::font(ui::Font::Code));
        const bool enter = ImGui::InputText("##v", g.editText, sizeof g.editText, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopFont();
        std::string lua;
        const bool valid = g.editText[0] == 0 || valueToLua(type, g.editText, lua);
        if (!valid) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "Not a %s: %s", type.c_str(), typeExplained(type));
        else ImGui::TextDisabled(g.editText[0] ? "Enter keeps it, Esc leaves it." : "Empty: the pin's default (%s).", pd && !pd->fallback.empty() ? pd->fallback.c_str() : "none");
        if (enter && valid && n) {
            const std::string before = graph.toJson();
            if (g.editText[0]) n->values[g.editPin] = g.editText;
            else n->values.erase(g.editPin);
            g.changed();
            pushGraphStep(m_undo, m_graphView, "Set " + (pd ? pd->label : g.editPin), before);
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------- the Lua beside it

void EditorModule::graphLuaPanel(float) {
    GraphViewState& g = graphView();
    const float fs = ImGui::GetFontSize();
    ui::heading(nf::CodCode, "Lua");
    ImGui::SameLine();
    ImGui::TextDisabled("what the game runs");
    ui::explain("The graph as Lua",
                "Made from the graph every time it changes: this is what the game runs. Hover a line to light up the node it came from; click to pick it. "
                "Lines the checker found something in have a mark in the gutter.");
    ImGui::Separator();
    std::map<int, Severity> marked; // Lua line -> worst finding on it
    for (const Diagnostic& d : g.diags)
        for (const DiagnosticRelated& r : d.related)
            if (r.line > 0 && r.message.find("Lua") != std::string::npos) {
                auto it = marked.find(r.line);
                if (it == marked.end() || int(d.severity) < int(it->second)) marked[r.line] = d.severity;
            }
    ui::pushFont(ui::font(ui::Font::Code));
    ImGui::BeginChild("##lua", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const float lineH = ImGui::GetTextLineHeightWithSpacing();
    const float gutter = ImGui::CalcTextSize("0000").x + fs * 1.2f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int hoverNode = 0;
    // Tokens by line, for colouring.
    std::vector<std::vector<const LuaToken*>> byLine(g.luaLines.size());
    for (const LuaToken& t : g.tokens)
        if (t.line >= 1 && size_t(t.line) <= byLine.size()) byLine[size_t(t.line - 1)].push_back(&t);
    ImGuiListClipper clip;
    clip.Begin(int(g.luaLines.size()), lineH);
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const std::string& text = g.luaLines[size_t(i)];
            const int node = size_t(i) < g.compiled.lineNode.size() ? g.compiled.lineNode[size_t(i)] : 0;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float w = std::max(ImGui::GetContentRegionAvail().x, ImGui::CalcTextSize(text.c_str()).x + gutter + fs);
            ImGui::PushID(i);
            ImGui::InvisibleButton("##line", ImVec2(w, lineH));
            const bool hot = ImGui::IsItemHovered();
            if (hot && node) hoverNode = node;
            if (ImGui::IsItemClicked() && node) {
                g.selected = { node };
                if (const GraphNode* n = g.shown.graph.find(node); n && n->inside != g.level) g.level = n->inside;
                g.focusNode = node;
            }
            ImGui::PopID();
            const bool lit = node && (g.selected.count(node) || node == g.luaHoverNode);
            if (lit || hot) dl->AddRectFilled(at, ImVec2(at.x + w, at.y + lineH), ui::colour(hot ? ui::Colour::Panel : ui::Colour::Violet, hot ? 1.0f : 0.35f));
            char num[12];
            std::snprintf(num, sizeof num, "%4d", i + 1);
            dl->AddText(at, ui::colour(ui::Colour::Muted, 0.8f), num);
            if (auto m = marked.find(i + 1); m != marked.end()) {
                const ui::Icon ic = severityIcon(m->second);
                drawIcon(dl, ic, fs * 0.9f, { at.x + ImGui::CalcTextSize("0000").x + fs * 0.15f, at.y }, ui::colour(severityHue(m->second, m_prefs.strict)));
            }
            // The line, span by span (what no token covers is plain text).
            const float x0 = at.x + gutter;
            const float cw = ImGui::CalcTextSize("M").x; // Fira Code: every character is as wide
            dl->AddText(ImVec2(x0, at.y), ui::colour(ui::Colour::Mist, 0.85f), text.c_str());
            for (const LuaToken* t : byLine[size_t(i)]) {
                if (t->col < 1 || size_t(t->col - 1) >= text.size()) continue;
                const size_t from = size_t(t->col - 1), len = std::min(size_t(t->len), text.size() - from);
                const float x = x0 + cw * float(from);
                // Paint over the plain text with the token's colour.
                dl->AddRectFilled(ImVec2(x, at.y), ImVec2(x + cw * float(len), at.y + lineH), ui::colour(lit || hot ? (hot ? ui::Colour::Panel : ui::Colour::Plum) : ui::Colour::Plum));
                if (lit && !hot) dl->AddRectFilled(ImVec2(x, at.y), ImVec2(x + cw * float(len), at.y + lineH), ui::colour(ui::Colour::Violet, 0.35f));
                dl->AddText(ImVec2(x, at.y), ui::colour(tokenHue(t->kind)), text.c_str() + from, text.c_str() + from + len);
                if (t->kind == LuaTokenKind::Deprecated)
                    ui::line(dl, ImVec2(x, at.y + lineH * 0.5f), ImVec2(x + cw * float(len), at.y + lineH * 0.5f), ui::colour(ui::Colour::Muted));
                if (t->kind == LuaTokenKind::Unknown || t->kind == LuaTokenKind::Error)
                    ui::line(dl, ImVec2(x, at.y + lineH - 2.0f), ImVec2(x + cw * float(len), at.y + lineH - 2.0f), ui::colour(ui::Colour::Bad), 1.5f);
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopFont();
    g.luaHoverNode = hoverNode;
}

// ---------------------------------------------------------------- the findings under the canvas

void EditorModule::graphIssueStrip() {
    GraphViewState& g = graphView();
    const float fs = ImGui::GetFontSize();
    for (size_t i = 0; i < g.diags.size(); ++i) {
        const Diagnostic& d = g.diags[i];
        ImGui::PushID(int(i));
        const ui::Colour hue = severityHue(d.severity, m_prefs.strict);
        const GraphNode* n = d.nodeId ? g.shown.graph.find(*d.nodeId) : nullptr;
        const NodeDef* def = n ? g.shown.graph.nodeDef(g.library, *n) : nullptr;
        std::string line = d.message;
        if (def) line = def->title + ": " + line;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##issue", n && g.selected.count(n->id), 0, ImVec2(0.0f, fs * 1.3f)) && n) {
            g.selected = { n->id };
            if (n->inside != g.level) g.level = n->inside;
            g.focusNode = n->id;
        }
        if (ImGui::IsItemHovered()) {
            std::string tip = d.tip.empty() ? d.message : d.message + "\n\n" + d.tip;
            for (const DiagnosticRelated& r : d.related) tip += "\n" + r.message + " (line " + std::to_string(r.line) + ")";
            if (n) tip += "\n\nClick to go to the node.";
            ui::itemTip("%s", tip.c_str());
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float ty = at.y + (fs * 1.3f - fs) * 0.5f;
        drawIcon(dl, severityIcon(d.severity), fs, { at.x + fs * 0.2f, ty }, ui::colour(hue));
        float x = at.x + fs * 1.6f;
        if (!d.code.empty()) {
            ui::pushFont(ui::font(ui::Font::Code));
            dl->AddText(ImVec2(x, ty), ui::colour(hue), d.code.c_str());
            x += ImGui::CalcTextSize(d.code.c_str()).x + fs * 0.7f;
            ImGui::PopFont();
        }
        dl->AddText(ImVec2(x, ty), ui::colour(d.severity == Severity::Hint ? ui::Colour::Muted : ui::Colour::Mist), line.c_str());
        ImGui::PopID();
    }
}

// ---------------------------------------------------------------- the inspector while the graph shows

bool EditorModule::graphInspector() {
    if (m_tab != Tab::Graph) return false;
    GraphViewState& g = graphView();
    const float fs = ImGui::GetFontSize();
    if (!g.has) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Open a graph in the Node Graph tab: a picked node's pins and values show here.");
        ImGui::PopTextWrapPos();
        return true;
    }
    NodeGraph& graph = g.shown.graph;
    auto row = [&](const char* name, const char* tip) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        ImGui::TableSetColumnIndex(1);
    };
    auto table = [&](const char* id) {
        if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        return true;
    };
    if (g.selected.size() != 1) {
        // The graph as a whole.
        ui::heading(nf::CodRepoForked, graph.name.c_str());
        ImGui::Separator();
        if (table("##graph")) {
            row("From", "Where the graph is kept.");
            ImGui::TextWrapped("%s", g.shown.file.empty() ? "not saved yet" : g.shown.file.c_str());
            row("Runs as", "How the game runs it.");
            ImGui::TextWrapped("%s", !g.shown.block.empty() ? ("the " + g.shown.block + " block's recipe: for every one placed").c_str()
                                     : g.shown.ownThing                ? "one thing's own graph"
                                                                        : "a graph of its own (the level's)");
            row("Nodes", nullptr);
            ImGui::Text("%zu", graph.nodes.size());
            row("Wires", nullptr);
            ImGui::Text("%zu", graph.links.size());
            row("Your blocks", "Blocks made from picked nodes (Make a Block): double-click one to open it.");
            ImGui::Text("%zu", graph.blocks.size());
            row("Variables", nullptr);
            ImGui::Text("%zu", graph.variables.size());
            ImGui::EndTable();
        }
        if (g.selected.size() > 1) {
            ImGui::Dummy(ImVec2(0, fs * 0.4f));
            ImGui::Text("%zu nodes picked", g.selected.size());
            if (ui::button(nf::CodTrash, "Delete them", "Take the picked nodes away, with their wires (Del).")) {
                const std::string before = graph.toJson();
                for (int id : g.selected) graph.remove(id);
                g.selected.clear();
                g.changed();
                pushGraphStep(m_undo, m_graphView, "Delete nodes", before);
            }
        } else {
            ImGui::Dummy(ImVec2(0, fs * 0.4f));
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Click a node to see its pins here. Shift or Ctrl adds to the pick; drag on empty canvas to pick with a box.");
            ImGui::PopTextWrapPos();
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
    ImGui::SameLine();
    ui::pushFont(ui::font(ui::Font::Heading));
    ImGui::TextUnformatted(def ? def->title.c_str() : n->type.c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%s", kindName(def, *n));
    ImGui::Separator();
    ImGui::PushTextWrapPos(0.0f);
    if (def && !def->doc.empty()) ImGui::TextUnformatted(def->doc.c_str());
    if (!def) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "This build has no node \"%s\".", n->type.c_str());
    ImGui::PopTextWrapPos();
    if (def && !def->function.empty()) {
        ui::pushFont(ui::font(ui::Font::Code));
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Periwinkle)), "%s()", def->function.c_str());
        ImGui::PopFont();
        ui::itemTip("The Lua function this node calls.");
    }
    if (!def) return true;
    auto pinIcon = [&](const PinDef& p) {
        ui::icon(p.flow() ? nf::CodTriangleRight : nf::CodCircleFilled, ui::colour(pinHue(p.type)));
        ImGui::SameLine(0.0f, fs * 0.3f);
    };
    auto nodeTitle = [&](int other) {
        const GraphNode* o = graph.find(other);
        const NodeDef* od = o ? graph.nodeDef(g.library, *o) : nullptr;
        return od ? od->title : std::string("node ") + std::to_string(other);
    };
    if (!def->inputs.empty()) {
        ImGui::Dummy(ImVec2(0, fs * 0.3f));
        ui::heading(nf::CodArrowLeft, "In");
        if (table("##in")) {
            for (const PinDef& p : def->inputs) {
                ImGui::PushID(p.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                pinIcon(p);
                ImGui::TextUnformatted(p.flow() && p.name == ">" ? "Runs after" : (p.label.empty() ? p.name.c_str() : p.label.c_str()));
                ui::itemTip("%s (%s)", typeExplained(p.type), p.type.c_str());
                ImGui::TableSetColumnIndex(1);
                if (p.flow()) {
                    int count = 0;
                    for (const GraphLink& k : graph.links)
                        if (k.toNode == id && k.toPin == p.name) ++count;
                    ImGui::AlignTextToFramePadding();
                    if (count) ImGui::Text("%d step%s", count, count == 1 ? "" : "s");
                    else ImGui::TextDisabled("nothing yet");
                } else if (const GraphLink* k = graph.linkInto(id, p.name)) {
                    const std::string from = nodeTitle(k->fromNode) + " \xc2\xb7 " + k->fromPin;
                    if (ImGui::Selectable(from.c_str())) {
                        g.selected = { k->fromNode };
                        g.focusNode = k->fromNode;
                    }
                    ui::itemTip("Wired from this node: click to go to it.");
                } else {
                    char buf[160];
                    const auto v = n->values.find(p.name);
                    std::snprintf(buf, sizeof buf, "%s", v != n->values.end() ? v->second.c_str() : "");
                    ImGui::SetNextItemWidth(-1.0f);
                    ui::pushFont(ui::font(ui::Font::Code));
                    const bool edited = ImGui::InputTextWithHint("##v", p.fallback.empty() ? "needed" : p.fallback.c_str(), buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue);
                    ImGui::PopFont();
                    std::string lua;
                    const bool valid = buf[0] == 0 || valueToLua(p.type, buf, lua);
                    ui::itemTip("%s\n%s", typeExplained(p.type), p.fallback.empty() ? "Needed: type one or wire one in." : ("Left empty, it is " + p.fallback + ".").c_str());
                    if ((edited || ImGui::IsItemDeactivatedAfterEdit()) && valid && (v == n->values.end() ? std::string() : v->second) != buf) {
                        const std::string before = graph.toJson();
                        if (buf[0]) n->values[p.name] = buf;
                        else n->values.erase(p.name);
                        g.changed();
                        pushGraphStep(m_undo, m_graphView, "Set " + (p.label.empty() ? p.name : p.label), before);
                    }
                    if (!valid) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::colour(ui::Colour::Bad)), "not a %s", p.type.c_str());
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    if (!def->outputs.empty()) {
        ImGui::Dummy(ImVec2(0, fs * 0.3f));
        ui::heading(nf::CodArrowRight, "Out");
        if (table("##out")) {
            for (const PinDef& p : def->outputs) {
                ImGui::PushID(p.name.c_str());
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                pinIcon(p);
                ImGui::TextUnformatted(p.flow() && p.name == ">" ? "Then" : (p.label.empty() ? p.name.c_str() : p.label.c_str()));
                ui::itemTip("%s (%s)", typeExplained(p.type), p.type.c_str());
                ImGui::TableSetColumnIndex(1);
                std::vector<int> to;
                for (const GraphLink& k : graph.links)
                    if (k.fromNode == id && k.fromPin == p.name) to.push_back(k.toNode);
                ImGui::AlignTextToFramePadding();
                if (to.empty()) ImGui::TextDisabled("not wired");
                for (size_t i = 0; i < to.size(); ++i) {
                    ImGui::PushID(int(i));
                    if (ImGui::Selectable(nodeTitle(to[i]).c_str())) {
                        g.selected = { to[i] };
                        g.focusNode = to[i];
                    }
                    ImGui::PopID();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    // What the checker says about this node.
    bool any = false;
    for (const Diagnostic& d : g.diags) {
        if (!d.nodeId || *d.nodeId != id) continue;
        if (!any) {
            ImGui::Dummy(ImVec2(0, fs * 0.3f));
            ui::heading(nf::CodChecklist, "Checker");
            any = true;
        }
        ui::icon(severityIcon(d.severity), ui::colour(severityHue(d.severity, m_prefs.strict)));
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted((d.code.empty() ? d.message : d.code + "  " + d.message).c_str());
        ImGui::PopTextWrapPos();
    }
    return true;
}

} // namespace kke
