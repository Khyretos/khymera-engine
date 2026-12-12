#include "khy/ui/GraphEditor.h"
#include "khy/Parse.h"
#include "khy/modules/UiModule.h"

#include "khy/Log.h"
#include "khy/PlayScript.h"
#include "khy/RmlTextSafety.h"


#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <cstdlib>
#include <utility>

namespace khy::ui {

namespace {

// Drawflow's look (github.com/jerosoler/drawflow, MIT), in RCSS: a light
// dotted canvas (the dots are drawn by <draw id="wires">), white rounded
// blocks with a coloured head, round ports on the edges, a blue outline
// on what's selected and a round x to remove it. Sizes in dp so it
// scales with the window (UiModule), and big enough for fingers.
const char* kDocument = R"RML(<rml>
<head>
<title>Graph</title>
<style>
body { font-family: Noto Sans; font-size: 15dp; color: #2b2f3a; pointer-events: none; width: 100%; height: 100%; }
div, p, h1 { display: block; }
#panel { position: absolute; left: 1%; top: 1%; width: 66%; height: 74%; pointer-events: auto;
         background-color: #ffffff; border: 2dp #d5d9e3; border-radius: 14dp; }
#top { height: 46dp; padding: 7dp 10dp; border-bottom: 1dp #e3e6ee; }
#title { display: inline-block; font-size: 18dp; font-weight: bold; color: #1f2430; margin-right: 12dp; vertical-align: middle; }
#status { display: inline-block; padding: 4dp 10dp; border-radius: 12dp; font-size: 13dp; vertical-align: middle; }
#status.ok { background-color: #dff5e5; color: #227a3d; }
#status.bad { background-color: #fde2e0; color: #b3261e; }
#status.empty { background-color: #eef0f5; color: #6b7285; }
#tools { position: absolute; right: 10dp; top: 7dp; }
button { display: inline-block; padding: 6dp 14dp; margin-left: 6dp; border-radius: 10dp; background-color: #eef0f5;
         color: #2b2f3a; font-size: 14dp; border: 1dp #d5d9e3; text-align: center; }
button:hover { background-color: #e2e7f5; border-color: #4ea9ff; }
button:active { background-color: #cfd9f2; }
button.primary { background-color: #4ea9ff; color: #ffffff; border-color: #3b8fe0; }
button.primary:hover { background-color: #3b98f0; }
button.danger { background-color: #ffe4e1; color: #b3261e; border-color: #f3b8b1; }
button.off { opacity: 0.4; }
#luabutton { width: 64dp; }
#main { position: absolute; left: 0; right: 0; top: 61dp; bottom: 0; }
#why { position: absolute; left: 0; right: 0; top: 61dp; height: 0; }
#blocks { position: absolute; left: 0; top: 0; bottom: 0; width: 200dp; overflow-y: auto; padding: 8dp;
          background-color: #f7f8fb; border-right: 1dp #e3e6ee; border-bottom-left-radius: 14dp; }
#blocks h1 { font-size: 12dp; color: #8a90a2; margin: 10dp 4dp 4dp 4dp; font-weight: bold; }
.add { display: block; margin: 3dp 0dp; padding: 7dp 10dp; border-radius: 9dp; background-color: #ffffff;
       border: 1dp #e0e3ec; border-left-width: 5dp; font-size: 14dp; }
.add:hover { border-color: #4ea9ff; background-color: #f2f7ff; }
.k-event { border-left-color: #35b464; }
.k-action { border-left-color: #4e8cff; }
.k-flow { border-left-color: #ff9f40; }
.k-value { border-left-color: #a6abba; }
#canvas { position: absolute; left: 201dp; right: 0; top: 0; bottom: 0; overflow: hidden; background-color: #f4f6fa;
          border-bottom-right-radius: 14dp; }
#canvas.withlua { right: 38%; }
/* Big, so blocks size to their contents instead of squeezing into it. */
#world { position: absolute; left: 0; top: 0; width: 20000dp; height: 20000dp; transform-origin: left top; }
/* Dots and wires under the blocks, also after the blocks are rebuilt. */
#wires { display: block; position: absolute; left: 0; top: 0; width: 1dp; height: 1dp; z-index: 0; }
#nodes { position: absolute; left: 0; top: 0; width: 100%; height: 100%; z-index: 1; }
.node { position: absolute; min-width: 190dp; background-color: #ffffff; border: 2dp #cfd4df; border-bottom-width: 4dp;
        border-radius: 12dp; }
.node.selected { border-color: #4ea9ff; }
.node.broken { border-color: #e5484d; }
.node.lit { border-color: #ffc93d; }
.node.picked { border-color: #b05cff; background-color: #fbf7ff; }
.node.k-mine .head { background-color: #b05cff; }
.k-mine { border-left-color: #b05cff; }
.head button { padding: 2dp 8dp; margin-left: 8dp; font-size: 12dp; border-radius: 7dp; background-color: #ffffff; color: #6a2bb8;
               border-color: #ffffff; }
#backbutton, #groupbutton { display: inline-block; }
#groupbutton.on { background-color: #b05cff; color: #ffffff; border-color: #9446e6; }
.head { position: relative; padding: 8dp 30dp 8dp 30dp; border-top-left-radius: 10dp; border-top-right-radius: 10dp; color: #ffffff;
        font-weight: bold; font-size: 15dp; }
.node.k-event .head { background-color: #35b464; }
.node.k-action .head { background-color: #4e8cff; }
.node.k-flow .head { background-color: #ff9f40; }
.node.k-value .head { background-color: #8d93a5; }
.node.unknown .head { background-color: #e5484d; }
.msg { padding: 4dp 12dp; font-size: 12dp; max-width: 240dp; }
.msg.error { color: #b3261e; background-color: #fff0ee; }
.msg.hint { color: #8a6100; background-color: #fff7df; }
.row { position: relative; height: 34dp; padding: 5dp 18dp; }
.row.out { text-align: right; }
.label { display: inline-block; font-size: 13dp; color: #5a6072; margin-right: 6dp; vertical-align: middle; }
.port { position: absolute; top: 8dp; width: 18dp; height: 18dp; border-radius: 9dp; border: 3dp #9aa1b2; background-color: #ffffff; }
.port:hover { background-color: #d6e9ff; }
.row.in .port { left: -11dp; }
.row.out .port { right: -11dp; }
.port.flowport { border-radius: 4dp; }
.port.linked { background-color: #9aa1b2; }
.head .port { top: 7dp; }
.head .port.in { left: -11dp; }
.head .port.out { right: -11dp; }
.t-flow { border-color: #6b7285; }
.t-flow.linked { background-color: #6b7285; }
.t-thing { border-color: #ff8a57; }
.t-thing.linked { background-color: #ff8a57; }
.t-vec { border-color: #e8b400; }
.t-vec.linked { background-color: #e8b400; }
.t-number { border-color: #35b464; }
.t-number.linked { background-color: #35b464; }
.t-bool { border-color: #e5484d; }
.t-bool.linked { background-color: #e5484d; }
.t-text, .t-block, .t-sound { border-color: #b05cff; }
.t-text.linked, .t-block.linked, .t-sound.linked { background-color: #b05cff; }
.row button { padding: 3dp 9dp; margin-left: 3dp; font-size: 13dp; border-radius: 8dp; }
.row button.choice { min-width: 70dp; background-color: #f5edff; border-color: #dcc6ff; }
input.text { display: inline-block; width: 64dp; padding: 3dp 6dp; font-size: 13dp; background-color: #f7f8fb;
             border: 1dp #d5d9e3; border-radius: 7dp; vertical-align: middle; }
input.text.wide { width: 120dp; }
input.text:focus { border-color: #4ea9ff; background-color: #ffffff; }
.me { font-size: 12dp; color: #8a90a2; }
.x { position: absolute; width: 26dp; height: 26dp; border-radius: 13dp; background-color: #1f2430; color: #ffffff;
     text-align: center; font-size: 16dp; line-height: 24dp; font-weight: bold; }
.x:hover { background-color: #e5484d; }
.node .x { right: -13dp; top: -13dp; }
#fits { position: absolute; width: 230dp; max-height: 300dp; overflow-y: auto; padding: 8dp; background-color: #ffffff;
        border: 2dp #4ea9ff; border-radius: 12dp; }
#fits h1 { font-size: 12dp; color: #8a90a2; margin: 0dp 4dp 6dp 4dp; }
#lua { position: absolute; top: 0; bottom: 0; right: 0; width: 38%; overflow: auto; padding: 8dp; background-color: #1f2430;
       color: #d8dcea; font-size: 13dp; border-bottom-right-radius: 14dp; }
#lua p { white-space: pre; }
#lua .n { color: #6b7285; }
#lua .bad { color: #ff8a80; }
#lua h1 { font-size: 12dp; color: #8a90a2; margin-bottom: 6dp; }
scrollbarvertical { width: 8dp; }
scrollbarvertical slidertrack { background-color: #00000000; }
scrollbarvertical sliderbar { background-color: #cfd4df; border-radius: 4dp; min-height: 24dp; }
scrollbarvertical sliderbar:hover { background-color: #aab1c2; }
scrollbarvertical sliderarrowdec, scrollbarvertical sliderarrowinc { height: 0; }
scrollbarhorizontal { height: 8dp; }
scrollbarhorizontal slidertrack { background-color: #00000000; }
scrollbarhorizontal sliderbar { background-color: #4a5063; border-radius: 4dp; min-width: 24dp; }
scrollbarhorizontal sliderarrowdec, scrollbarhorizontal sliderarrowinc { width: 0; }
.var { display: block; margin: 6dp 0dp 2dp 0dp; padding: 6dp; border-radius: 9dp; background-color: #ffffff; border: 1dp #e0e3ec; }
.var input.text.wide { width: 110dp; }
.var button { padding: 2dp 7dp; margin: 3dp 3dp 0dp 0dp; font-size: 12dp; border-radius: 7dp; }
.var .label { font-size: 12dp; margin-left: 2dp; }
.add.new { border-left-width: 1dp; background-color: #f2f7ff; color: #4e8cff; text-align: center; }
.seen { display: inline-block; padding: 1dp 6dp; border-radius: 6dp; background-color: #fff3cf; color: #7a5600; font-size: 12dp; vertical-align: middle; }
.seen.none { display: none; }
.pinbtn { padding: 1dp 6dp; margin: 0dp 3dp; font-size: 11dp; border-radius: 6dp; }
input.text.pinname { width: 80dp; }
#problem { position: absolute; left: 212dp; top: 70dp; max-width: 60%; padding: 6dp 12dp; border-radius: 10dp;
           background-color: #fff0ee; color: #b3261e; font-size: 13dp; }
</style>
</head>
<body>
<div id="panel">
  <div id="top">
    <div id="title"></div><div id="status"></div>
    <div id="tools">
      <button data-act="back" id="backbutton">Back</button>
      <button data-act="group" id="groupbutton">Group</button>
      <button data-act="zoomout">-</button><button data-act="zoomin">+</button><button data-act="fit">Fit</button>
      <button data-act="lua" id="luabutton">Show Lua</button>
      <button data-act="tolua" id="toluabutton">Write Lua</button>
      <button data-act="remove" id="removebutton" class="danger">Remove</button>
      <button data-act="done" class="primary">Done</button>
    </div>
  </div>
  <div id="main">
    <div id="blocks"></div>
    <div id="canvas"><div id="world"><draw id="wires"></draw><div id="nodes"></div></div><div id="overlay"></div></div>
    <div id="lua"></div>
  </div>
  <div id="problem"></div>
</div>
</body>
</rml>)RML";

// Kinds and types as the class names the RCSS colours.
const char* kindClass(khy::NodeDef::Kind k) {
    switch (k) {
    case khy::NodeDef::Kind::Event: return "k-event";
    case khy::NodeDef::Kind::Action: return "k-action";
    case khy::NodeDef::Kind::Flow: return "k-flow";
    case khy::NodeDef::Kind::Value: return "k-value";
    }
    return "k-value";
}

glm::vec4 typeColor(const std::string& t) {
    using namespace khy::api_type;
    if (t == "flow") return { 0.42f, 0.45f, 0.52f, 1.0f };
    if (t == Thing) return { 1.0f, 0.54f, 0.34f, 1.0f };
    if (t == Vec) return { 0.91f, 0.71f, 0.0f, 1.0f };
    if (t == Number) return { 0.21f, 0.71f, 0.39f, 1.0f };
    if (t == Bool) return { 0.9f, 0.28f, 0.3f, 1.0f };
    if (t == Text || t == Block || t == Sound) return { 0.69f, 0.36f, 1.0f, 1.0f };
    return { 0.6f, 0.63f, 0.7f, 1.0f };
}

std::string typeClass(const std::string& t) {
    if (t == "any") return "t-any";
    return "t-" + t;
}

std::string esc(const std::string& s) { return khy::escapeRmlText(s); }

// The kinds of value a variable or one of your own block's pins can be, in
// the order the type button steps through them, and their names on it.
const char* const kValueTypes[] = { "number", "bool", "text", "vec", "thing", "block", "sound" };
const char* typeName(const std::string& t) {
    if (t == "number") return "Number";
    if (t == "bool") return "Yes/no";
    if (t == "text") return "Words";
    if (t == "vec") return "Place";
    if (t == "thing") return "Thing";
    if (t == "block") return "Block";
    if (t == "sound") return "Sound";
    return "Anything";
}
std::string nextType(const std::string& t, bool allowAny) {
    const size_t n = std::size(kValueTypes);
    for (size_t i = 0; i < n; ++i)
        if (t == kValueTypes[i]) return i + 1 < n ? kValueTypes[i + 1] : allowAny ? "any" : kValueTypes[0];
    return kValueTypes[0];
}

// The Start block's name field: not a pin, the block's title.
const char* const kTitlePin = "__title";

std::string fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", double(v));
    return b;
}

// The shown value of an unwired input: what was typed, else the default
// written the way a person would ("wood", not "\"wood\"").
std::string shownValue(const khy::GraphNode& n, const khy::PinDef& p) {
    auto it = n.values.find(p.name);
    if (it != n.values.end() && !it->second.empty()) return it->second;
    std::string v = p.fallback;
    if (v == "nil") return {};
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') return v.substr(1, v.size() - 2);
    if (v.rfind("Vec(", 0) == 0 && v.size() > 5) {
        v = v.substr(4, v.size() - 5);
        std::string out;
        for (char c : v)
            if (c != ',') out += c;
        return out;
    }
    return v;
}

glm::vec2 bezier(const glm::vec2& a, const glm::vec2& c1, const glm::vec2& c2, const glm::vec2& b, float t) {
    const float u = 1.0f - t;
    return u * u * u * a + 3.0f * u * u * t * c1 + 3.0f * u * t * t * c2 + t * t * t * b;
}

// Drawflow's curve: out to the right, in from the left, bending half the
// horizontal distance (at least a little, so short wires still curve).
void curve(const glm::vec2& a, const glm::vec2& b, glm::vec2& c1, glm::vec2& c2) {
    const float bend = std::max(40.0f, std::abs(b.x - a.x) * 0.5f);
    c1 = a + glm::vec2(bend, 0.0f);
    c2 = b - glm::vec2(bend, 0.0f);
}

float distanceToSegment(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

ui::Element withAttribute(ui::Element e, const char* name) {
    for (; e; e = e.parent())
        if (e.hasAttribute(name)) return e;
    return nullptr;
}

std::string attr(ui::Element e, const char* name) { return e ? e.attribute(name, "") : std::string(); }

} // namespace

// ---------------------------------------------------------------- the wires

// <draw id="wires">: the dots of the canvas and the curved wires, drawn as
// geometry inside the zoomed and panned world (so they move and scale
// with the blocks). The UI has no curves of its own.
void GraphEditor::drawWires(Mesh& mesh) const {
    if (!isOpen()) return;
    // Dots, Drawflow's background.
    if (m_gridStep > 1.0f && m_gridMax.x > m_gridMin.x) {
        const glm::vec4 dot(0.72f, 0.75f, 0.82f, 1.0f);
        const float r = std::max(1.0f, m_gridStep * 0.06f);
        const float x0 = std::floor(m_gridMin.x / m_gridStep) * m_gridStep, y0 = std::floor(m_gridMin.y / m_gridStep) * m_gridStep;
        int count = 0;
        for (int row = 0; count < 20000; ++row) {
            const float y = y0 + float(row) * m_gridStep;
            if (y > m_gridMax.y) break;
            for (int col = 0; count < 20000; ++col, ++count) {
                const float x = x0 + float(col) * m_gridStep;
                if (x > m_gridMax.x) break;
                mesh.quad({ x - r, y - r }, { x + r, y - r }, { x + r, y + r }, { x - r, y + r }, dot);
            }
        }
    }
    // Wires: a strip along the curve.
    for (const Wire& w : m_wires) {
        glm::vec2 c1, c2;
        curve(w.a, w.b, c1, c2);
        constexpr int kSteps = 32;
        glm::vec2 prev = w.a;
        for (int i = 1; i <= kSteps; ++i) {
            const glm::vec2 p = bezier(w.a, c1, c2, w.b, float(i) / kSteps);
            glm::vec2 d = p - prev;
            const float len = glm::length(d);
            if (len < 1e-4f) continue;
            const glm::vec2 n = glm::vec2(-d.y, d.x) / len * (w.width * 0.5f);
            // Overlap each piece a little so the joins don't crack.
            const glm::vec2 ext = d / len * (w.width * 0.25f);
            mesh.quad(prev - ext + n, p + ext + n, p + ext - n, prev - ext - n, w.color);
            prev = p;
        }
    }
}

// ---------------------------------------------------------------- events

// Every event on the document comes here: presses, clicks, typed values, the wheel.
void GraphEditor::heard(const ElementEvent& event) {
    const Element target = event.target();
    const glm::vec2 px(event.x, event.y);
    if (event.type == "mousedown") {
        if (event.button == 0) onMouseDown(target, px);
    } else if (event.type == "click") {
        onClick(target);
    } else if (event.type == "change") {
        // Text fields: applied on Enter (and on leaving the field, below),
        // not on every letter, so the game isn't restarted mid-word.
        if (event.linebreak && target.isField()) onValue(target, target.value());
    } else if (event.type == "blur") {
        if (target.isField()) onValue(target, target.value());
    } else if (event.type == "mousescroll") {
        onScroll(event.wheel, isOpen() ? px : glm::vec2(0.0f));
        event.stop();
    }
}

// ---------------------------------------------------------------- editor

GraphEditor::GraphEditor() = default;

GraphEditor::~GraphEditor() { detach(); }

void GraphEditor::detach() {
    close();
    m_doc.close(); // its listeners go with it
}

void GraphEditor::attach(khy::UiModule& ui) {
    m_ui = &ui;
    if (m_doc) return;
    m_doc = ui.loadText(kDocument, "graph-editor");
    if (!m_doc) {
        khy::log::get("Sandbox")->warn("the node graph editor's document didn't load");
        return;
    }
    for (const char* event : { "mousedown", "click", "change", "mousescroll" }) m_doc.root().listen(event, [this](const ElementEvent& e) { heard(e); });
    m_doc.root().listen("blur", [this](const ElementEvent& e) { heard(e); }, true); // blur doesn't bubble: capture it
    m_doc.find("wires").onDraw([this](Mesh& mesh) { drawWires(mesh); });
    m_doc.hide();
}

void GraphEditor::open(khy::NodeGraph* graph, const khy::NodeLibrary* library, std::string title) {
    if (!m_doc) return;
    m_graph = graph;
    m_library = library;
    m_title = std::move(title);
    m_issues.clear();
    m_lua.clear();
    m_lineNode.clear();
    m_errorNode = 0;
    m_runtimeError.clear();
    m_lit.clear();
    m_seen.clear();
    m_drag = Drag::None;
    m_selectedNode = 0;
    m_selectedLink = -1;
    m_fitsOpen = false;
    m_fitPending = true;
    m_view = 0;
    m_picking = false;
    m_picked.clear();
    m_notice.clear();
    rebuildList();
    m_needRebuild = true;
    m_doc.show();
}

void GraphEditor::rebuildList() {
    // The list of blocks, by section; the graph's own blocks last.
    std::string rml;
    auto entry = [&](const khy::NodeDef& d, const char* kind) {
        rml += "<div class=\"add " + std::string(kind) + "\" data-act=\"add\" data-type=\"" + esc(d.type) + "\" title=\"" + esc(d.doc) + "\">" +
               esc(d.title) + "</div>";
    };
    // The graph's variables first: made here, used as Get / Set blocks.
    rml += "<h1>Variables</h1>";
    for (const khy::GraphVariable& v : m_graph->variables) {
        const std::string at = " data-var=\"" + esc(v.name) + "\"";
        rml += "<div class=\"var\"><input type=\"text\" class=\"text wide\" data-varfield=\"name\"" + at + " value=\"" + esc(v.name) + "\"/>";
        rml += "<button data-act=\"vardel\" class=\"danger\"" + at + ">&#215;</button><br/>";
        rml += "<button data-act=\"vartype\"" + at + ">" + std::string(typeName(v.type)) + "</button>";
        rml += "<button data-act=\"varshared\"" + at + ">" + std::string(v.shared ? "Shared" : "Each thing") + "</button><br/>";
        if (v.type != khy::api_type::Thing)
            rml += "<span class=\"label\">Starts at</span><input type=\"text\" class=\"text\" data-varfield=\"start\"" + at + " value=\"" + esc(v.start) + "\"/>";
        rml += "</div>";
    }
    for (const khy::NodeDef& d : m_graph->variableDefs()) entry(d, kindClass(d.kind));
    rml += "<div class=\"add new\" data-act=\"newvar\">+ New variable</div>";
    for (const std::string& cat : m_library->categories()) {
        rml += "<h1>" + esc(cat) + "</h1>";
        for (const khy::NodeDef& d : m_library->nodes())
            if (d.category == cat) entry(d, kindClass(d.kind));
    }
    rml += "<h1>My blocks</h1>";
    for (const khy::NodeDef& d : m_graph->blockDefs()) entry(d, "k-mine");
    rml += "<div class=\"add new\" data-act=\"newblock\">+ New block</div>";
    m_doc.find("blocks").setMarkup(rml);
    std::string title = "Inside: " + esc(m_title);
    if (const khy::GraphBlock* b = m_graph->block(m_view)) title += " &#8250; " + esc(b->title);
    m_doc.find("title").setMarkup(title);
}

const khy::NodeDef* GraphEditor::def(const khy::GraphNode& n) const { return m_graph->nodeDef(*m_library, n); }

bool GraphEditor::visible(const khy::GraphNode& n) const { return n.inside == m_view; }

void GraphEditor::enter(int block) {
    m_view = block;
    m_selectedNode = 0;
    m_selectedLink = -1;
    m_picking = false;
    m_picked.clear();
    m_notice.clear();
    m_fitsOpen = false;
    m_fitPending = true;
    m_needRebuild = true;
    rebuildList();
}

void GraphEditor::groupPicked() {
    if (m_picked.empty()) {
        m_picking = false; // nothing picked: Cancel
        m_needRebuild = true;
        return;
    }
    const khy::NodeGraph::MadeBlock made = m_graph->makeBlock(*m_library, m_picked, "My block " + std::to_string(m_graph->blocks.size() + 1));
    if (!made.error.empty()) {
        m_notice = made.error; // the picks stay, so one can be let go of
        m_needRebuild = true;
        return;
    }
    m_picking = false;
    m_picked.clear();
    m_notice.clear();
    m_selectedNode = made.use;
    m_selectedLink = -1;
    m_changed = m_needRebuild = true;
    rebuildList();
}

void GraphEditor::raise() {
    if (m_doc && m_graph) m_doc.toFront();
}

void GraphEditor::close() {
    m_graph = nullptr;
    m_library = nullptr;
    m_drag = Drag::None;
    if (m_doc) m_doc.hide();
}

void GraphEditor::setCompiled(const khy::CompiledGraph& compiled, const std::string& shownLua) {
    m_issues = compiled.issues;
    m_lineNode = compiled.lineNode;
    m_lua = shownLua;
    m_errorNode = 0;
    m_runtimeError.clear();
    m_needRebuild = true;
}

void GraphEditor::setRuntimeError(int node, const std::string& message) {
    m_errorNode = node;
    m_runtimeError = message;
    m_needRebuild = true;
}

void GraphEditor::ran(int node) {
    for (Lit& l : m_lit)
        if (l.node == node) {
            l.left = 0.6f;
            return;
        }
    if (m_lit.size() < 64) m_lit.push_back({ node, 0.6f });
}

void GraphEditor::saw(int node, const std::string& pin, const std::string& text) {
    std::string& was = m_seen[{ node, pin }];
    if (was == text) return;
    was = text;
    if (!m_doc) return;
    // Straight onto the block's input, without rebuilding the blocks.
    if (ui::Element e = m_doc.find("s" + std::to_string(node) + "-" + pin)) {
        e.setMarkup("= " + esc(text));
        e.setClass("none", false);
    }
}

bool GraphEditor::contains(const glm::vec2& p) const {
    if (!isOpen() || !m_doc) return false;
    ui::Element panel = m_doc.find("panel");
    const glm::vec2 o = panel.box(ui::Area::Border).at();
    const glm::vec2 s = panel.box(ui::Area::Border).size();
    const glm::vec2 px = m_ui->toContext(p);
    return px.x >= o.x && px.y >= o.y && px.x <= o.x + s.x && px.y <= o.y + s.y;
}

glm::vec2 GraphEditor::canvasOrigin() const {
    const glm::vec2 o = m_doc.find("canvas").box(ui::Area::Padding).at();
    return { o.x, o.y };
}

glm::vec2 GraphEditor::toWorld(const glm::vec2& px) const {
    const float dp = m_ui ? m_ui->dpRatio() : 1.0f;
    return (px - canvasOrigin() - m_pan) / (m_zoom * dp);
}

void GraphEditor::pan(const glm::vec2& d) {
    if (!isOpen()) return;
    m_pan += d * m_ui->pixelsPerPoint();
    applyTransform();
}

void GraphEditor::zoom(float steps, const glm::vec2& aroundPoints) {
    if (!isOpen() || steps == 0.0f) return;
    const glm::vec2 px = m_ui->toContext(aroundPoints);
    const glm::vec2 before = toWorld(px);
    m_zoom = std::clamp(m_zoom * std::pow(1.15f, steps), 0.3f, 2.5f);
    // Keep the point under the finger (or cursor) where it is.
    const float dp = m_ui->dpRatio();
    m_pan = px - canvasOrigin() - before * (m_zoom * dp);
    applyTransform();
}

void GraphEditor::removeSelected() {
    if (!isOpen()) return;
    if (m_selectedNode) {
        // A block's Start and End stay: without them it couldn't be used.
        if (const khy::GraphNode* n = m_graph->find(m_selectedNode); n && (n->type == "my:start" || n->type == "my:end")) return;
        m_graph->remove(m_selectedNode);
        m_selectedNode = 0;
        m_changed = m_needRebuild = true;
    } else if (m_selectedLink >= 0 && size_t(m_selectedLink) < m_graph->links.size()) {
        m_graph->links.erase(m_graph->links.begin() + m_selectedLink);
        m_selectedLink = -1;
        m_changed = m_needRebuild = true;
    }
}

void GraphEditor::showAll() { m_fitPending = true; }

void GraphEditor::applyTransform() {
    if (!m_doc) return;
    char t[128];
    std::snprintf(t, sizeof(t), "translate(%.1fpx, %.1fpx) scale(%.3f)", double(m_pan.x), double(m_pan.y), double(m_zoom));
    m_doc.find("world").setProperty("transform", t);
}

int GraphEditor::nodeFromElement(ui::Element e) const {
    ui::Element n = withAttribute(e, "data-node");
    return n ? khy::toInt(attr(n, "data-node").c_str()) : 0;
}

bool GraphEditor::pinFromElement(ui::Element e, PinRef& out) const {
    ui::Element p = withAttribute(e, "data-port");
    if (!p) return false;
    out.node = nodeFromElement(p);
    out.pin = attr(p, "data-port");
    out.output = attr(p, "data-side") == "out";
    return out.node != 0;
}

int GraphEditor::addNode(const std::string& type, glm::vec2 at) {
    const int id = m_graph->add(type, glm::round(at));
    m_graph->find(id)->inside = m_view;
    m_selectedNode = id;
    m_selectedLink = -1;
    m_changed = m_needRebuild = true;
    return id;
}

void GraphEditor::setValue(int node, const std::string& pin, const std::string& value) {
    khy::GraphNode* n = m_graph ? m_graph->find(node) : nullptr;
    if (!n) return;
    if (pin == kTitlePin && n->type == "my:start") {
        // The block's name, typed on its Start.
        khy::GraphBlock* b = m_graph->block(n->inside);
        if (!b || b->title == value || value.empty()) return;
        b->title = value.substr(0, 40);
        m_changed = m_needRebuild = true;
        rebuildList();
        return;
    }
    if (n->values[pin] == value) return;
    n->values[pin] = value;
    m_changed = m_needRebuild = true;
}

void GraphEditor::onMouseDown(ui::Element target, const glm::vec2& px) {
    if (!isOpen()) return;
    m_mousePx = px;
    // Buttons, fields and the block list do their own thing (click).
    if (withAttribute(target, "data-act") || target.isField()) return;
    if (ui::Element fits = m_doc.find("fits"); fits && target && (target == fits || target.parent() == fits)) return;
    m_fitsOpen = false;
    m_dragStartPx = m_dragLastPx = px;
    m_dragMoved = false;
    PinRef pin;
    if (pinFromElement(target, pin)) {
        // From a wired input: pick its wire up (drag it somewhere else).
        if (!pin.output) {
            if (const khy::GraphLink* l = m_graph->linkInto(pin.node, pin.pin)) {
                const khy::GraphLink old = *l;
                m_graph->disconnect(old);
                m_changed = m_needRebuild = true;
                pin = PinRef{ old.fromNode, old.fromPin, true };
            }
        }
        m_drag = Drag::Wire;
        m_dragPin = std::move(pin);
        return;
    }
    if (const int node = nodeFromElement(target)) {
        m_drag = Drag::Node;
        m_dragNode = node;
        m_nodeStart = m_graph->find(node) ? m_graph->find(node)->pos : glm::vec2(0.0f);
        if (m_selectedNode != node || m_selectedLink >= 0) {
            m_selectedNode = node;
            m_selectedLink = -1;
            m_needRebuild = true;
        }
        return;
    }
    // The canvas: a wire under the pointer is selected, else drag the view.
    ui::Element canvas = m_doc.find("canvas");
    bool onCanvas = false;
    for (ui::Element e = target; e; e = e.parent()) onCanvas = onCanvas || e == canvas;
    if (!onCanvas) return;
    const int link = hitWire(toWorld(px));
    if (link != m_selectedLink || m_selectedNode) {
        m_selectedLink = link;
        m_selectedNode = 0;
        m_needRebuild = true;
    }
    m_drag = link >= 0 ? Drag::None : Drag::Canvas;
}

void GraphEditor::onClick(ui::Element target) {
    if (!isOpen()) return;
    ui::Element e = withAttribute(target, "data-act");
    if (!e) return;
    const std::string act = attr(e, "data-act");
    const int node = nodeFromElement(e);
    const std::string pin = attr(e, "data-pin");
    if (act == "done") m_closeAsked = true;
    else if (act == "tolua" && m_allowToLua) m_toLuaAsked = true;
    else if (act == "newvar" || act == "vartype" || act == "varshared" || act == "vardel") variableClick(act, attr(e, "data-var"));
    else if (act == "addpin" || act == "pintype" || act == "delpin") blockPinClick(act, node, pin);
    else if (act == "newblock") {
        const int b = m_graph->newBlock("My block " + std::to_string(m_graph->blocks.size() + 1));
        m_changed = true;
        enter(b);
    }
    else if (act == "group") {
        if (!m_picking) {
            m_picking = true;
            m_picked.clear();
            m_notice.clear();
            m_needRebuild = true;
        } else {
            groupPicked();
        }
    } else if (act == "open") {
        const khy::GraphNode* n = m_graph->find(node);
        const khy::NodeDef* d = n ? def(*n) : nullptr;
        if (d && d->category == "My blocks" && n->type != "my:start" && n->type != "my:end") enter(khy::toInt(n->type.c_str() + 3));
    } else if (act == "back") {
        // Out to where the block is used (blocks can be inside blocks).
        int out = 0;
        for (const khy::GraphNode& n : m_graph->nodes)
            if (n.type == "my:" + std::to_string(m_view)) {
                out = n.inside;
                break;
            }
        if (m_view) enter(out);
    }
    else if (act == "lua") {
        m_showLua = !m_showLua;
        m_needRebuild = true;
    } else if (act == "fit") m_fitPending = true;
    else if (act == "zoomin" || act == "zoomout") {
        const glm::vec2 s = m_doc.find("canvas").box(ui::Area::Padding).size();
        zoom(act == "zoomin" ? 1.0f : -1.0f, m_ui->toPoints(canvasOrigin() + glm::vec2(s.x, s.y) * 0.5f));
    } else if (act == "remove" || act == "delnode" || act == "dellink") removeSelected();
    else if (act == "add") {
        // In the middle of the view, nudged so repeated taps don't stack.
        const glm::vec2 s = m_doc.find("canvas").box(ui::Area::Padding).size();
        const glm::vec2 mid = toWorld(canvasOrigin() + glm::vec2(s.x * 0.4f, s.y * 0.35f));
        const float jitter = float(m_graph->nextId % 5) * 22.0f;
        addNode(attr(e, "data-type"), mid + glm::vec2(jitter));
    } else if (act == "fit-add") {
        // A block from the "what fits" menu, wired to the dropped wire.
        const std::string type = attr(e, "data-type");
        const std::string other = attr(e, "data-pin");
        const glm::vec2 at = m_fitsFrom.output ? m_fitsAt : m_fitsAt - glm::vec2(240.0f, 0.0f);
        const int id = addNode(type, at);
        m_graph->connect(*m_library, m_fitsFrom.output ? khy::GraphLink{ m_fitsFrom.node, m_fitsFrom.pin, id, other }
                                                      : khy::GraphLink{ id, other, m_fitsFrom.node, m_fitsFrom.pin });
        m_fitsOpen = false;
    } else if (act == "fit-cancel") {
        m_fitsOpen = false;
        m_needRebuild = true;
    } else if (act == "dec" || act == "inc") {
        const khy::GraphNode* n = m_graph->find(node);
        const khy::NodeDef* d = n ? def(*n) : nullptr;
        const khy::PinDef* p = d ? d->input(pin) : nullptr;
        if (!p) return;
        std::string lua;
        double v = 0.0;
        if (khy::valueToLua(khy::api_type::Number, shownValue(*n, *p), lua)) v = std::strtod(lua.c_str(), nullptr);
        v += act == "inc" ? 1.0 : -1.0;
        char b[32];
        std::snprintf(b, sizeof(b), "%g", v);
        setValue(node, pin, b);
    } else if (act == "cycle") {
        const khy::GraphNode* n = m_graph->find(node);
        const khy::NodeDef* d = n ? def(*n) : nullptr;
        const khy::PinDef* p = d ? d->input(pin) : nullptr;
        if (!p) return;
        const std::vector<std::string>& choices = p->type == khy::api_type::Sound ? khy::playSoundNames() : m_blocks;
        if (choices.empty()) return;
        const std::string cur = shownValue(*n, *p);
        auto at = std::find(choices.begin(), choices.end(), cur);
        setValue(node, pin, at == choices.end() || at + 1 == choices.end() ? choices.front() : *(at + 1));
    } else if (act == "toggle") {
        const khy::GraphNode* n = m_graph->find(node);
        const khy::NodeDef* d = n ? def(*n) : nullptr;
        const khy::PinDef* p = d ? d->input(pin) : nullptr;
        if (!p) return;
        const std::string cur = shownValue(*n, *p);
        setValue(node, pin, cur == "false" || cur == "no" ? "yes" : "no");
    }
}

void GraphEditor::onValue(ui::Element target, const std::string& value) {
    if (!isOpen()) return;
    if (const std::string field = attr(target, "data-varfield"); !field.empty()) {
        variableValue(attr(target, "data-var"), field, value);
        return;
    }
    const int node = nodeFromElement(target);
    if (const std::string pin = attr(target, "data-pinlabel"); node && !pin.empty()) {
        // A name for one of your own block's values, typed on its Start/End.
        const khy::GraphNode* n = m_graph->find(node);
        const khy::GraphBlock* b = n ? m_graph->block(n->inside) : nullptr;
        if (!b || value.empty()) return;
        const bool input = n->type == "my:start";
        for (const khy::PinDef& p : input ? b->inputs : b->outputs)
            if (p.name == pin && p.label != value) {
                m_graph->setBlockPin(b->id, input, pin, p.type, value);
                m_changed = m_needRebuild = true;
            }
        return;
    }
    const std::string pin = attr(target, "data-pin");
    if (node && !pin.empty()) setValue(node, pin, value);
}

void GraphEditor::variableClick(const std::string& act, const std::string& name) {
    if (act == "newvar") {
        std::string fresh;
        for (int i = 1; fresh.empty() || m_graph->variable(fresh); ++i) fresh = "variable " + std::to_string(i);
        m_graph->addVariable({ fresh, khy::api_type::Number, "0", false });
    } else {
        const khy::GraphVariable* v = m_graph->variable(name);
        if (!v) return;
        if (act == "vardel") {
            m_graph->removeVariable(name);
        } else {
            khy::GraphVariable next = *v;
            if (act == "vartype") {
                next.type = nextType(v->type, false);
                next.start.clear(); // a start of the old type wouldn't fit
            } else {
                next.shared = !v->shared;
            }
            m_graph->changeVariable(name, next);
        }
    }
    m_notice.clear();
    m_changed = m_needRebuild = true;
    rebuildList();
}

void GraphEditor::variableValue(const std::string& name, const std::string& field, const std::string& value) {
    const khy::GraphVariable* v = m_graph->variable(name);
    if (!v) return;
    std::string why;
    bool ok = true;
    if (field == "name") {
        if (value == name) return;
        ok = m_graph->renameVariable(name, value, &why);
    } else if (field == "start") {
        if (value == v->start) return;
        khy::GraphVariable next = *v;
        next.start = value;
        ok = m_graph->changeVariable(name, next, &why);
    }
    m_notice = ok ? std::string() : why;
    if (ok) m_changed = true;
    m_needRebuild = true;
    rebuildList();
}

void GraphEditor::blockPinClick(const std::string& act, int node, const std::string& pin) {
    const khy::GraphNode* n = m_graph->find(node);
    if (!n || (n->type != "my:start" && n->type != "my:end")) return;
    const khy::GraphBlock* b = m_graph->block(n->inside);
    if (!b) return;
    const bool input = n->type == "my:start"; // Start hands out the block's inputs; End takes its outputs
    if (act == "addpin") {
        m_graph->addBlockPin(b->id, input, khy::api_type::Number, "");
    } else if (act == "delpin") {
        m_graph->removeBlockPin(b->id, input, pin);
    } else {
        for (const khy::PinDef& p : input ? b->inputs : b->outputs)
            if (p.name == pin) {
                m_graph->setBlockPin(b->id, input, pin, nextType(p.type, true), "");
                break;
            }
    }
    m_changed = m_needRebuild = true;
    rebuildList(); // its use block in the list changes too
}

void GraphEditor::onScroll(float delta, const glm::vec2& px) {
    if (!isOpen() || delta == 0.0f) return;
    // Only on the canvas: the block list and the Lua scroll as usual.
    ui::Element hover = m_ui->hovered();
    ui::Element canvas = m_doc.find("canvas");
    bool onCanvas = false;
    for (ui::Element e = hover; e; e = e.parent()) onCanvas = onCanvas || e == canvas;
    if (onCanvas) zoom(-delta, m_ui->toPoints(px));
}

int GraphEditor::hitWire(const glm::vec2& world) const {
    const float dp = m_ui->dpRatio();
    const glm::vec2 local = world * dp;
    const float reach = 10.0f * dp;
    int best = -1;
    float bestDist = reach;
    for (size_t i = 0; i < m_wires.size() && i < m_graph->links.size(); ++i) {
        const Wire& w = m_wires[i];
        if (w.width <= 0.0f) continue; // a wire of another level (inside a block)
        glm::vec2 c1, c2;
        curve(w.a, w.b, c1, c2);
        glm::vec2 prev = w.a;
        for (int s = 1; s <= 24; ++s) {
            const glm::vec2 p = bezier(w.a, c1, c2, w.b, float(s) / 24.0f);
            const float d = distanceToSegment(local, prev, p);
            if (d < bestDist) {
                bestDist = d;
                best = int(i);
            }
            prev = p;
        }
    }
    return best;
}

void GraphEditor::openFitsMenu(const PinRef& from, const glm::vec2& world) {
    const khy::GraphNode* n = m_graph->find(from.node);
    const khy::NodeDef* d = n ? def(*n) : nullptr;
    const khy::PinDef* fp = d ? (from.output ? d->output(from.pin) : d->input(from.pin)) : nullptr;
    if (!fp) return;
    std::string rml = "<h1>Add a block here</h1>";
    int count = 0;
    std::vector<khy::NodeDef> choices = m_library->nodes();
    for (khy::NodeDef& mine : m_graph->blockDefs()) choices.push_back(std::move(mine));
    for (const khy::NodeDef& c : choices) {
        const std::vector<khy::PinDef>& pins = from.output ? c.inputs : c.outputs;
        const khy::PinDef* match = nullptr;
        for (const khy::PinDef& p : pins) {
            const bool fits = from.output ? khy::NodeLibrary::compatible(fp->type, p.type) : khy::NodeLibrary::compatible(p.type, fp->type);
            // "any" fits everything: prefer a port of the very same type.
            if (fits && (!match || (p.type == fp->type && match->type != fp->type))) match = &p;
        }
        if (!match) continue;
        rml += "<div class=\"add " + std::string(kindClass(c.kind)) + "\" data-act=\"fit-add\" data-type=\"" + esc(c.type) + "\" data-pin=\"" +
               esc(match->name) + "\">" + esc(c.title) + "</div>";
        ++count;
    }
    if (!count) return;
    rml += "<div class=\"add\" data-act=\"fit-cancel\">Never mind</div>";
    m_fitsOpen = true;
    m_fitsFrom = from;
    m_fitsAt = world;
    // Shown at the drop point, in canvas pixels (outside the zoom).
    const float dp = m_ui->dpRatio();
    const glm::vec2 at = world * (m_zoom * dp) + m_pan;
    char style[96];
    std::snprintf(style, sizeof(style), "left: %.0fpx; top: %.0fpx;", double(at.x), double(at.y));
    m_doc.find("overlay").setMarkup("<div id=\"fits\" style=\"" + std::string(style) + "\">" + rml + "</div>");
}

void GraphEditor::rebuild() {
    m_needRebuild = false;
    if (!m_graph) return;
    if (m_view && !m_graph->block(m_view)) {
        m_view = 0; // the graph was changed under us (undo, a reload): back out
        rebuildList();
    }
    std::ostringstream rml;
    for (const khy::GraphNode& n : m_graph->nodes) {
        if (!visible(n)) continue;
        const khy::NodeDef* d = def(n);
        const bool mine = d && d->category == "My blocks";
        const bool picked = std::find(m_picked.begin(), m_picked.end(), n.id) != m_picked.end();
        const khy::GraphIssue* issue = nullptr;
        for (const khy::GraphIssue& i : m_issues)
            if (i.node == n.id && (!issue || (i.error && !issue->error))) issue = &i;
        const bool broken = n.id == m_errorNode || (issue && issue->error);
        bool lit = false;
        for (const Lit& l : m_lit) lit = lit || l.node == n.id;
        const std::string id = std::to_string(n.id);
        rml << "<div class=\"node " << (d ? kindClass(d->kind) : "unknown") << (mine ? " k-mine" : "") << (picked ? " picked" : "")
            << (n.id == m_selectedNode ? " selected" : "")
            << (broken ? " broken" : "") << (lit ? " lit" : "") << "\" id=\"n" << id << "\" data-node=\"" << id << "\" style=\"left: "
            << fmt(n.pos.x) << "dp; top: " << fmt(n.pos.y) << "dp;\">";
        // The head: the title, with the flow ports on its edges.
        rml << "<div class=\"head\">";
        if (d)
            for (const khy::PinDef& p : d->inputs)
                if (p.flow() && p.name == ">")
                    rml << "<div class=\"port in flowport t-flow" << (m_graph->linkInto(n.id, p.name) ? " linked" : "")
                        << "\" data-port=\">\" data-side=\"in\"></div>";
        rml << esc(d ? d->title : n.type);
        if (mine && n.type != "my:start" && n.type != "my:end") rml << "<button data-act=\"open\">Open</button>";
        if (d)
            for (const khy::PinDef& p : d->outputs)
                if (p.flow() && p.name == ">") {
                    bool linked = false;
                    for (const khy::GraphLink& l : m_graph->links) linked = linked || (l.fromNode == n.id && l.fromPin == ">");
                    rml << "<div class=\"port out flowport t-flow" << (linked ? " linked" : "") << "\" data-port=\">\" data-side=\"out\"></div>";
                }
        rml << "</div>";
        if (n.type == "my:start")
            if (const khy::GraphBlock* b = m_graph->block(n.inside))
                rml << "<div class=\"row in\"><span class=\"label\">Name</span><input type=\"text\" class=\"text wide\" data-pin=\"" << kTitlePin
                    << "\" value=\"" << esc(b->title) << "\"/></div>";
        if (n.id == m_errorNode) rml << "<div class=\"msg error\">" << esc(m_runtimeError.substr(0, 160)) << "</div>";
        else if (issue) rml << "<div class=\"msg " << (issue->error ? "error" : "hint") << "\">" << esc(issue->message) << "</div>";
        if (!d) {
            rml << "<div class=\"msg error\">Not in this version of the engine</div>";
        } else {
            for (const khy::PinDef& p : d->inputs) {
                if (p.flow() && p.name == ">") continue;
                const bool linked = m_graph->linkInto(n.id, p.name) != nullptr;
                rml << "<div class=\"row in\"><div class=\"port in " << typeClass(p.type) << (p.flow() ? " flowport" : "")
                    << (linked ? " linked" : "") << "\" data-port=\"" << esc(p.name) << "\" data-side=\"in\"></div>";
                const bool endPin = n.type == "my:end" && !p.flow();
                if (endPin)
                    rml << "<input type=\"text\" class=\"text pinname\" data-pinlabel=\"" << esc(p.name) << "\" value=\"" << esc(p.label)
                        << "\"/><button class=\"pinbtn\" data-act=\"pintype\" data-pin=\"" << esc(p.name) << "\">" << typeName(p.type)
                        << "</button><button class=\"pinbtn danger\" data-act=\"delpin\" data-pin=\"" << esc(p.name) << "\">&#215;</button>";
                else
                    rml << "<span class=\"label\">" << esc(p.label) << "</span>";
                if (linked && !p.flow()) {
                    // What went along this wire last, while playing (saw()).
                    const auto seen = m_seen.find({ n.id, p.name });
                    rml << "<span class=\"seen" << (seen == m_seen.end() ? " none" : "") << "\" id=\"s" << n.id << "-" << esc(p.name) << "\">"
                        << (seen == m_seen.end() ? std::string() : "= " + esc(seen->second)) << "</span>";
                }
                if (!linked && !p.flow() && !endPin) {
                    const std::string v = esc(shownValue(n, p));
                    const std::string at = " data-pin=\"" + esc(p.name) + "\"";
                    using namespace khy::api_type;
                    if (p.type == Thing) rml << "<span class=\"me\">me</span>";
                    else if (p.type == Sound || p.type == Block)
                        rml << "<button class=\"choice\" data-act=\"cycle\"" << at << ">" << (v.empty() ? "pick" : v) << "</button>";
                    else if (p.type == Bool)
                        rml << "<button data-act=\"toggle\"" << at << ">" << (v == "false" || v == "no" ? "No" : "Yes") << "</button>";
                    else if (p.type == Number)
                        rml << "<button data-act=\"dec\"" << at << ">-</button><input type=\"text\" class=\"text\"" << at << " value=\"" << v
                            << "\"/><button data-act=\"inc\"" << at << ">+</button>";
                    else
                        rml << "<input type=\"text\" class=\"text wide\"" << at << " value=\"" << v << "\"/>";
                }
                rml << "</div>";
            }
            if (n.type == "my:end") rml << "<div class=\"row in\"><button data-act=\"addpin\">+ Out</button></div>";
            for (const khy::PinDef& p : d->outputs) {
                if (p.flow() && p.name == ">") continue;
                bool linked = false;
                for (const khy::GraphLink& l : m_graph->links) linked = linked || (l.fromNode == n.id && l.fromPin == p.name);
                rml << "<div class=\"row out\">";
                if (n.type == "my:start")
                    rml << "<button class=\"pinbtn danger\" data-act=\"delpin\" data-pin=\"" << esc(p.name) << "\">&#215;</button><button class=\"pinbtn\" data-act=\"pintype\" data-pin=\""
                        << esc(p.name) << "\">" << typeName(p.type) << "</button><input type=\"text\" class=\"text pinname\" data-pinlabel=\"" << esc(p.name)
                        << "\" value=\"" << esc(p.label) << "\"/>";
                else
                    rml << "<span class=\"label\">" << esc(p.label) << "</span>";
                rml << "<div class=\"port out " << typeClass(p.type)
                    << (p.flow() ? " flowport" : "") << (linked ? " linked" : "") << "\" data-port=\"" << esc(p.name)
                    << "\" data-side=\"out\"></div></div>";
            }
            if (n.type == "my:start") rml << "<div class=\"row out\"><button data-act=\"addpin\">+ In</button></div>";
        }
        if (n.id == m_selectedNode) rml << "<div class=\"x\" data-act=\"delnode\">&#215;</div>";
        rml << "</div>";
    }
    m_doc.find("nodes").setMarkup(rml.str());
    if (!m_fitsOpen) m_doc.find("overlay").setMarkup("");
    m_doc.find("canvas").setClass("withlua", m_showLua);
    ui::Element lua = m_doc.find("lua");
    lua.setProperty("display", m_showLua ? "block" : "none");
    m_doc.find("luabutton").setMarkup(m_showLua ? "Hide Lua" : "Show Lua");
    // Always there (buttons don't move under a finger), faded with nothing to remove.
    m_doc.find("removebutton").setClass("off", !m_selectedNode && m_selectedLink < 0);
    m_doc.find("backbutton").setProperty("display", m_view ? "inline-block" : "none");
    m_doc.find("toluabutton").setProperty("display", m_allowToLua && !m_view ? "inline-block" : "none");
    ui::Element group = m_doc.find("groupbutton");
    group.setClass("on", m_picking);
    group.setMarkup(!m_picking ? "Group" : m_picked.empty() ? "Cancel" : "Make a block (" + std::to_string(m_picked.size()) + ")");
    if (m_showLua) rebuildLua();
    updateStatus();
}

void GraphEditor::rebuildLua() {
    std::ostringstream rml;
    rml << "<h1>The Lua this graph is (read only)</h1>";
    std::istringstream in(m_lua);
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        ++n;
        const int node = size_t(n) <= m_lineNode.size() ? m_lineNode[size_t(n) - 1] : 0;
        bool bad = node && node == m_errorNode;
        for (const khy::GraphIssue& i : m_issues) bad = bad || (i.error && node && i.node == node);
        char num[16];
        std::snprintf(num, sizeof(num), "%3d  ", n);
        rml << "<p" << (bad ? " class=\"bad\"" : "") << "><span class=\"n\">" << num << "</span>" << esc(line) << "</p>";
    }
    m_doc.find("lua").setMarkup(rml.str());
}

void GraphEditor::updateStatus() {
    int errors = 0;
    const khy::GraphIssue* first = nullptr;
    for (const khy::GraphIssue& i : m_issues) {
        if (!i.error) continue;
        ++errors;
        if (!first) first = &i;
    }
    ui::Element status = m_doc.find("status");
    for (const char* c : { "bad", "empty", "ok" }) status.setClass(c, false);
    if (!m_runtimeError.empty()) {
        status.setClass("bad", true);
        status.setMarkup("It broke while running");
    } else if (errors) {
        status.setClass("bad", true);
        status.setMarkup(errors == 1 ? "1 thing to fix" : std::to_string(errors) + " things to fix");
    } else if (m_view == 0 && m_graph->empty()) {
        status.setClass("empty", true);
        status.setMarkup("Empty: start with a When block");
    } else {
        status.setClass("ok", true);
        status.setMarkup("Working");
    }
    // A problem not on any block (the graph as a whole) shows on top.
    std::string loose = m_notice;
    if (m_picking && loose.empty()) loose = "Tap the blocks to put inside your own block, then Make a block";
    if (!m_runtimeError.empty() && !m_errorNode && loose.empty()) loose = m_runtimeError;
    for (const khy::GraphIssue& i : m_issues)
        if (i.error && !i.node && loose.empty()) loose = i.message;
    ui::Element problem = m_doc.find("problem");
    problem.setProperty("display", loose.empty() ? "none" : "block");
    problem.setMarkup(esc(loose.substr(0, 200)));
}

void GraphEditor::layoutWires() {
    m_wires.clear();
    ui::Element world = m_doc.find("world");
    const glm::vec2 wo = world.box(ui::Area::Border).at();
    const float dp = m_ui->dpRatio();
    // Port centres, in the world's own (unzoomed) pixels.
    auto portAt = [&](int node, const std::string& pin, bool output, glm::vec2& out) {
        ui::Element n = m_doc.find("n" + std::to_string(node));
        if (!n) return false;
        for (ui::Element p : n.findByClass("port")) {
            if (attr(p, "data-port") != pin || (attr(p, "data-side") == "out") != output) continue;
            const glm::vec2 o = p.box(ui::Area::Border).at();
            const glm::vec2 s = p.box(ui::Area::Border).size();
            out = glm::vec2(o.x - wo.x + s.x * 0.5f, o.y - wo.y + s.y * 0.5f);
            return true;
        }
        return false;
    };
    for (size_t i = 0; i < m_graph->links.size(); ++i) {
        const khy::GraphLink& l = m_graph->links[i];
        Wire w{};
        const khy::GraphNode* from = m_graph->find(l.fromNode);
        const khy::NodeDef* d = from ? def(*from) : nullptr;
        const khy::PinDef* p = d ? d->output(l.fromPin) : nullptr;
        const bool ok = portAt(l.fromNode, l.fromPin, true, w.a) && portAt(l.toNode, l.toPin, false, w.b);
        const std::string type = p ? p->type : std::string("any");
        w.color = typeColor(type);
        w.width = (type == "flow" ? 5.0f : 3.5f) * dp;
        bool lit = false;
        for (const Lit& lt : m_lit) lit = lit || lt.node == l.toNode;
        if (lit) w.color = glm::vec4(1.0f, 0.79f, 0.24f, 1.0f);
        if (int(i) == m_selectedLink) {
            w.color = glm::vec4(0.31f, 0.66f, 1.0f, 1.0f);
            w.width += 2.0f * dp;
        }
        if (!ok) w.width = 0.0f; // keeps indices matching links; not drawn
        m_wires.push_back(w);
    }
    // The wire being dragged, to the pointer.
    if (m_drag == Drag::Wire) {
        Wire w{};
        glm::vec2 port;
        if (portAt(m_dragPin.node, m_dragPin.pin, m_dragPin.output, port)) {
            const glm::vec2 mouse = toWorld(m_mousePx) * dp;
            w.a = m_dragPin.output ? port : mouse;
            w.b = m_dragPin.output ? mouse : port;
            w.color = glm::vec4(0.31f, 0.66f, 1.0f, 1.0f);
            w.width = 4.0f * dp;
            m_wires.push_back(w);
        }
    }
    // The selected wire's x, at its middle.
    std::string overlay;
    if (m_selectedLink >= 0 && size_t(m_selectedLink) < m_wires.size() && m_wires[size_t(m_selectedLink)].width > 0.0f && !m_fitsOpen) {
        const Wire& w = m_wires[size_t(m_selectedLink)];
        glm::vec2 c1, c2;
        curve(w.a, w.b, c1, c2);
        const glm::vec2 mid = bezier(w.a, c1, c2, w.b, 0.5f) * m_zoom + m_pan; // canvas pixels
        char style[96];
        std::snprintf(style, sizeof(style), "left: %.0fpx; top: %.0fpx;", double(mid.x - 13.0f * dp), double(mid.y - 13.0f * dp));
        overlay = "<div class=\"x\" data-act=\"dellink\" style=\"" + std::string(style) + "\">&#215;</div>";
    }
    if (!m_fitsOpen) {
        ui::Element o = m_doc.find("overlay");
        if (o.markup() != overlay) o.setMarkup(overlay);
    }
    // Dots over what the canvas shows, in the world's pixels.
    {
        const Box cs = m_doc.find("canvas").box(Area::Padding);
        m_gridStep = 24.0f * dp;
        m_gridMin = -m_pan / m_zoom;
        m_gridMax = (glm::vec2(cs.width, cs.height) - m_pan) / m_zoom;
    }
}

GraphEditor::Result GraphEditor::update(float dt, const glm::vec2& mouse, bool mouseDown) {
    if (!isOpen() || !m_doc) return Result::None;
    m_moved = false;
    const glm::vec2 px = m_ui->toContext(mouse);
    m_mousePx = px;
    const float dp = m_ui->dpRatio();

    // Drags follow the pointer until the button comes up.
    if (m_drag != Drag::None) {
        const glm::vec2 delta = px - m_dragLastPx;
        m_dragLastPx = px;
        if (glm::length(px - m_dragStartPx) > 6.0f * dp) m_dragMoved = true;
        if (m_drag == Drag::Canvas && m_dragMoved) {
            m_pan += delta;
            applyTransform();
        } else if (m_drag == Drag::Node && m_dragMoved) {
            if (khy::GraphNode* n = m_graph->find(m_dragNode)) {
                n->pos = glm::round(m_nodeStart + (px - m_dragStartPx) / (m_zoom * dp));
                if (ui::Element e = m_doc.find("n" + std::to_string(n->id))) {
                    e.setProperty("left", fmt(n->pos.x) + "dp");
                    e.setProperty("top", fmt(n->pos.y) + "dp");
                }
            }
        }
        if (!mouseDown) {
            if (m_drag == Drag::Node && m_dragMoved) m_moved = true;
            if (m_drag == Drag::Node && !m_dragMoved && m_picking) {
                // Picking for a block: a tap picks a block or lets it go.
                auto at = std::find(m_picked.begin(), m_picked.end(), m_dragNode);
                if (at == m_picked.end()) m_picked.push_back(m_dragNode);
                else m_picked.erase(at);
                m_notice.clear();
                m_needRebuild = true;
            }
            if (m_drag == Drag::Canvas && !m_dragMoved && (m_selectedNode || m_selectedLink >= 0)) {
                m_selectedNode = 0; // a tap on empty canvas lets go of the selection
                m_selectedLink = -1;
                m_needRebuild = true;
            }
            if (m_drag == Drag::Wire) {
                PinRef to;
                if (pinFromElement(m_ui->hovered(), to) && to.output != m_dragPin.output) {
                    const khy::GraphLink link = m_dragPin.output ? khy::GraphLink{ m_dragPin.node, m_dragPin.pin, to.node, to.pin }
                                                                 : khy::GraphLink{ to.node, to.pin, m_dragPin.node, m_dragPin.pin };
                    if (m_graph->connect(*m_library, link)) m_changed = true;
                    m_needRebuild = true;
                } else if (m_dragMoved && contains(mouse)) {
                    openFitsMenu(m_dragPin, toWorld(px));
                }
            }
            m_drag = Drag::None;
        }
    }

    // What ran fades out.
    bool litChanged = false;
    for (Lit& l : m_lit) {
        const bool was = l.left > 0.0f;
        l.left -= dt;
        litChanged = litChanged || (was && l.left <= 0.0f);
    }
    if (litChanged) {
        std::erase_if(m_lit, [](const Lit& l) { return l.left <= 0.0f; });
        m_needRebuild = m_needRebuild || m_drag == Drag::None;
    }
    for (const Lit& l : m_lit)
        if (ui::Element e = m_doc.find("n" + std::to_string(l.node))) e.setClass("lit", true);

    // Fitting needs the blocks laid out: never in the frame they're rebuilt.
    bool rebuilt = false;
    if (m_needRebuild && m_drag != Drag::Node) {
        rebuild();
        rebuilt = true;
    }
    const bool nothingHere = std::none_of(m_graph->nodes.begin(), m_graph->nodes.end(), [&](const khy::GraphNode& n) { return visible(n); });
    if (m_fitPending && !rebuilt && !nothingHere) {
        // Everything in view: the blocks' extent, fitted with a margin.
        glm::vec2 mn(1e9f), mx(-1e9f);
        for (const khy::GraphNode& n : m_graph->nodes) {
            if (!visible(n)) continue;
            glm::vec2 size(200.0f, 120.0f);
            if (ui::Element e = m_doc.find("n" + std::to_string(n.id))) {
                const glm::vec2 s = e.box(ui::Area::Border).size();
                size = glm::vec2(s.x, s.y) / dp;
            }
            mn = glm::min(mn, n.pos);
            mx = glm::max(mx, n.pos + size);
        }
        const glm::vec2 cs = m_doc.find("canvas").box(ui::Area::Padding).size();
        const glm::vec2 view = glm::vec2(cs.x, cs.y) / dp;
        const glm::vec2 extent = glm::max(mx - mn, glm::vec2(1.0f)) + glm::vec2(80.0f);
        m_zoom = std::clamp(std::min(view.x / extent.x, view.y / extent.y), 0.3f, 1.2f);
        m_pan = (glm::vec2(cs.x, cs.y) - (mn + mx) * (m_zoom * dp)) * 0.5f;
        applyTransform();
        m_fitPending = false;
    } else if (m_fitPending && nothingHere) {
        m_zoom = 1.0f;
        m_pan = glm::vec2(40.0f * dp);
        applyTransform();
        m_fitPending = false;
    }
    layoutWires();

    if (m_toLuaAsked) {
        m_toLuaAsked = false;
        close();
        return Result::ToLua;
    }
    if (m_closeAsked) {
        m_closeAsked = false;
        close();
        return Result::Closed;
    }
    const bool changed = m_changed;
    m_changed = false;
    return changed ? Result::Changed : m_moved ? Result::Moved : Result::None;
}

} // namespace khy::ui
