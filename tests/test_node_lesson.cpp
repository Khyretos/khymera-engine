// The node-editor lessons (docs/manual/lesson-n1-3d-base-nodes.md): the graph they build, made with the real node library by node
// title and pin, so every name on the page is one the editor has. With KKE_WRITE_LESSON_DIR set the test also writes what the page
// quotes (tools/lessons/make_node_lesson_page.py reads it): the graph, the Lua it becomes, the nodes used with their pins, and the
// checker's messages for the deliberate mistakes. tools/lessons/check_node_lessons.py then runs the graph in a real Blank project
// (check_game), so a lesson can not pass on paper and fail in the game.

#include "kke/EditorGraph.h"
#include "kke/NodeGraph.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

using namespace kke;

namespace {

// The library the editor's Node Graph tab uses.
NodeLibrary lib() { return editor::graphLibrary({}, {}); }

std::string quote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o + "\"";
}

struct Lesson {
    NodeGraph g;
    std::map<int, std::string> group; // node id -> the part of the lesson it belongs to
    std::map<int, std::string> role;  // node id -> what this one is for (said on the page when a title is used more than once)
    std::string part = "The world";
    int node(const NodeLibrary& l, const std::string& title, std::map<std::string, std::string> values = {}, const std::string& why = "") {
        for (const NodeDef& d : l.nodes())
            if (d.title == title) {
                const int id = g.add(d.type, { 0, 0 });
                g.find(id)->values = std::move(values);
                group[id] = part;
                role[id] = why;
                return id;
            }
        ADD_FAILURE() << "the editor has no node called '" << title << "'";
        return 0;
    }
    void wire(const NodeLibrary& l, int a, const char* ap, int b, const char* bp) {
        EXPECT_TRUE(g.connect(l, { a, ap, b, bp })) << g.find(a)->type << "." << ap << " -> " << g.find(b)->type << "." << bp;
    }
};

// Lesson n1: from a Blank project, a floor, five steps, the mannequin, walking, the walk and idle animations, a following camera.
// The model is remembered under the name "man" (Remember / Remembered, which the Node Graph tab can make) between the start chain and
// the every-frame chain.
struct Walk : Lesson {
    int start = 0, floor = 0, again = 0, step = 0, load = 0, show = 0, remember = 0;
    int think = 0, man = 0, walk = 0, stepLen = 0, stepVec = 0, where = 0, next = 0, move = 0;
    int len = 0, moving = 0, branch = 0, playWalk = 0, playIdle = 0, follow = 0;
};

Walk build(const NodeLibrary& l) {
    Walk w;
    NodeGraph& g = w.g;
    g.name = "Walk";
    w.part = "The world";
    w.start = w.node(l, "When the game starts");
    w.floor = w.node(l, "Make a box", { { "pos", "0 -0.2 0" }, { "size", "40 0.4 40" }, { "color", "0.35 0.45 0.35" } }, "the floor");
    w.again = w.node(l, "Do it again", { { "times", "5" } });
    // Each step: up = count * 0.1, along = -3 - count * 0.8, height = count * 0.2.
    const int up = w.node(l, "Times", { { "b", "0.1" } }, "step: up");
    const int tall = w.node(l, "Times", { { "b", "0.2" } }, "step: height");
    const int back = w.node(l, "Times", { { "b", "0.8" } }, "step: forward");
    const int along = w.node(l, "Take away", { { "a", "-3" } }, "step: along");
    const int pos = w.node(l, "Place", { { "x", "0" } }, "step: where");
    const int size = w.node(l, "Place", { { "x", "3" }, { "z", "0.8" } }, "step: size");
    w.step = w.node(l, "Make a box", { { "color", "0.8 0.5 0.2" } }, "a step");
    w.load = w.node(l, "Load a model");
    w.show = w.node(l, "Show a model", { { "pos", "0 0 3" } });
    w.remember = w.node(l, "Remember", { { "name", "man" } });
    w.wire(l, w.start, ">", w.floor, ">");
    w.wire(l, w.floor, ">", w.again, ">");
    w.wire(l, w.again, "count", up, "a");
    w.wire(l, w.again, "count", tall, "a");
    w.wire(l, w.again, "count", back, "a");
    w.wire(l, back, "result", along, "b");
    w.wire(l, up, "result", pos, "y");
    w.wire(l, along, "result", pos, "z");
    w.wire(l, tall, "result", size, "y");
    w.wire(l, w.again, "each", w.step, ">");
    w.wire(l, pos, "pos", w.step, "pos");
    w.wire(l, size, "pos", w.step, "size");
    w.wire(l, w.again, "done", w.load, ">");
    w.wire(l, w.load, ">", w.show, ">");
    w.wire(l, w.load, "model", w.show, "model");
    w.wire(l, w.show, ">", w.remember, ">");
    w.wire(l, w.show, "instance", w.remember, "value");

    w.part = "Walking";
    w.think = w.node(l, "Every frame");
    w.man = w.node(l, "Remembered", { { "name", "man" } }, "the model");
    w.walk = w.node(l, "Walk direction (W A S D)");
    w.stepLen = w.node(l, "Times", { { "b", "3" } }, "metres this frame");
    w.stepVec = w.node(l, "Times", {}, "the step to take");
    w.where = w.node(l, "Where is the model");
    w.next = w.node(l, "Add");
    w.move = w.node(l, "Move a model");
    w.wire(l, w.think, "dt", w.stepLen, "a");
    w.wire(l, w.walk, "direction", w.stepVec, "a");
    w.wire(l, w.stepLen, "result", w.stepVec, "b");
    w.wire(l, w.man, "value", w.where, "instance");
    w.wire(l, w.where, "pos", w.next, "a");
    w.wire(l, w.stepVec, "result", w.next, "b");
    w.wire(l, w.think, ">", w.move, ">");
    w.wire(l, w.man, "value", w.move, "instance");
    w.wire(l, w.next, "sum", w.move, "pos");
    w.wire(l, w.walk, "direction", w.move, "facing");

    w.part = "Animation and camera";
    w.len = w.node(l, "Length of a place");
    w.moving = w.node(l, "Is more than", { { "b", "0.1" } });
    w.branch = w.node(l, "If");
    w.playWalk = w.node(l, "Play animation", { { "clip", "Walk_Loop" } }, "walking");
    w.playIdle = w.node(l, "Play animation", { { "clip", "Idle_Loop" } }, "standing");
    w.follow = w.node(l, "Camera follows");
    w.wire(l, w.walk, "direction", w.len, "v");
    w.wire(l, w.len, "length", w.moving, "a");
    w.wire(l, w.move, ">", w.branch, ">");
    w.wire(l, w.moving, "yes", w.branch, "yes");
    w.wire(l, w.branch, "then", w.playWalk, ">");
    w.wire(l, w.branch, "else", w.playIdle, ">");
    w.wire(l, w.man, "value", w.playWalk, "instance");
    w.wire(l, w.man, "value", w.playIdle, "instance");
    w.wire(l, w.playWalk, ">", w.follow, ">");
    w.wire(l, w.playIdle, ">", w.follow, ">");
    w.wire(l, w.man, "value", w.follow, "instance");
    return w;
}

CompileOptions level() {
    CompileOptions o;
    o.source = "graph:Walk";
    return o;
}

std::string issues(const CompiledGraph& c) {
    std::string o;
    for (const GraphIssue& i : c.issues) o += std::string(i.error ? "error " : "hint ") + i.code + ": " + i.message + "\n";
    return o;
}

const char* kind(NodeDef::Kind k) {
    switch (k) {
    case NodeDef::Kind::Event: return "event";
    case NodeDef::Kind::Action: return "step";
    case NodeDef::Kind::Flow: return "flow";
    default: return "value";
    }
}

void write(const std::string& dir, const std::string& name, const std::string& text) { std::ofstream(dir + "/" + name) << text; }

} // namespace

TEST(NodeLesson, TheWalkGraphCompilesCleanAndSaysWhatTheLessonQuotes) {
    const NodeLibrary l = lib();
    Walk w = build(l);
    const CompiledGraph c = compileGraph(w.g, l, level());
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.makeBox("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("hook.Add(\"Think\""), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.cameraBehind("), std::string::npos) << c.lua;

    // The mistakes the lesson makes on purpose.
    NodeGraph unwired = w.g; // 1: the wire from "Every frame" to "Move a model" is missing
    unwired.disconnect({ w.think, ">", w.move, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, level());
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = w.g; // 2: words typed into a number box
    typed.find(w.stepLen)->values["b"] = "fast";
    const CompiledGraph ct = compileGraph(typed, l, level());
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = w.g; // 3: a yes/no dragged into a place pin
    const bool wired = refused.connect(l, { w.moving, "yes", w.move, "pos" });
    EXPECT_FALSE(wired);

    const char* dir = std::getenv("KKE_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "walk.graph.json", w.g.toJson());
    write(dir, "walk.lua", c.lua);
    write(dir, "unwired.txt", issues(cu));
    write(dir, "typed.txt", issues(ct));
    write(dir, "refused.txt", wired ? "connected\n" : "refused\n");
    std::ostringstream nodes; // the nodes the lesson uses, in the order they are made, as the editor lists them
    nodes << "[";
    bool first = true;
    for (const GraphNode& n : w.g.nodes) {
        const NodeDef* d = w.g.nodeDef(l, n);
        if (!d) continue;
        nodes << (first ? "" : ",") << "\n {\"id\":" << n.id << ",\"group\":" << quote(w.group[n.id]) << ",\"role\":" << quote(w.role[n.id]) << ",\"title\":" << quote(d->title)
              << ",\"category\":" << quote(d->category) << ",\"kind\":" << quote(kind(d->kind)) << ",\"doc\":" << quote(d->doc) << ",\"inputs\":[";
        first = false;
        bool f = true;
        for (const PinDef& p : d->inputs) {
            nodes << (f ? "" : ",") << "{\"name\":" << quote(p.name) << ",\"label\":" << quote(p.label) << ",\"type\":" << quote(p.type)
                  << ",\"default\":" << quote(p.fallback) << ",\"typed\":" << quote(n.values.count(p.name) ? n.values.at(p.name) : "") << "}";
            f = false;
        }
        nodes << "],\"outputs\":[";
        f = true;
        for (const PinDef& p : d->outputs) {
            nodes << (f ? "" : ",") << "{\"name\":" << quote(p.name) << ",\"label\":" << quote(p.label) << ",\"type\":" << quote(p.type) << "}";
            f = false;
        }
        nodes << "]}";
    }
    nodes << "\n]\n";
    write(dir, "nodes.json", nodes.str());
}
