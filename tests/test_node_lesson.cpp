// The node-editor lesson (docs/manual/lesson-n1-3d-base-nodes.md): the graph it builds, made with the real node library, so
// every node name, pin and wire on the page is one the editor really has. With KKE_WRITE_LESSON_DIR set, the test also writes
// what the page quotes (tools/lessons/make_node_lesson_page.py reads it): the graph, the Lua it becomes, the nodes used and the
// messages for the deliberate mistakes.

#include "kke/NodeGraph.h"
#include "kke/PlayScript.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

using namespace kke;

namespace {

NodeLibrary lib() { return NodeLibrary::fromApi(playApiFunctions(), playApiEvents()); }

std::string quote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o + "\"";
}

// A node by the title the editor shows; the test fails when there is none.
int add(NodeGraph& g, const NodeLibrary& l, const std::string& title, float x, float y) {
    for (const NodeDef& d : l.nodes())
        if (d.title == title) return g.add(d.type, { x, y });
    ADD_FAILURE() << "the editor has no node called '" << title << "'";
    return 0;
}

struct Lesson {
    NodeGraph g;
    int start = 0, hello = 0, every = 0, points = 0, say = 0, join = 0, score = 0, branch = 0, more = 0, big = 0;
};

// "The clock": a graph that needs no 3D thing (the mannequin of lesson 1 is not a play thing), so it works in a Blank project.
Lesson build(const NodeLibrary& l) {
    Lesson s;
    NodeGraph& g = s.g;
    g.name = "Clock";
    s.start = add(g, l, "When the game starts", 0, 0);
    s.hello = add(g, l, "Say", 280, 0);
    s.every = add(g, l, "Every few seconds", 0, 220);
    s.points = add(g, l, "Add points", 280, 220);
    s.say = add(g, l, "Say", 560, 220);
    s.join = add(g, l, "Join words", 280, 420);
    s.score = add(g, l, "Score", 40, 480);
    s.branch = add(g, l, "If", 840, 220);
    s.more = add(g, l, "Is more than", 560, 420);
    s.big = add(g, l, "Say", 1120, 220);
    g.find(s.hello)->values["text"] = "The clock is ticking";
    g.find(s.every)->values["seconds"] = "2";
    g.find(s.join)->values["a"] = "Ticks: ";
    g.find(s.more)->values["b"] = "4";
    g.find(s.big)->values["text"] = "More than four ticks!";
    auto w = [&](int a, const char* ap, int b, const char* bp) { EXPECT_TRUE(g.connect(l, { a, ap, b, bp })) << ap << " -> " << bp; };
    w(s.start, ">", s.hello, ">");
    w(s.every, ">", s.points, ">");
    w(s.points, ">", s.say, ">");
    w(s.score, "score", s.join, "b");
    w(s.join, "text", s.say, "text");
    w(s.say, ">", s.branch, ">");
    w(s.score, "score", s.more, "a");
    w(s.more, "yes", s.branch, "yes");
    w(s.branch, "then", s.big, ">");
    return s;
}

CompileOptions level() {
    CompileOptions o;
    o.source = "graph:clock";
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

TEST(NodeLesson, TheClockGraphCompilesCleanAndSaysWhatTheLessonQuotes) {
    const NodeLibrary l = lib();
    Lesson s = build(l);
    const CompiledGraph c = compileGraph(s.g, l, level());
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("play.addScore(1)"), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("play.say("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("timer.Create"), std::string::npos) << c.lua;

    // The mistakes the lesson makes on purpose.
    NodeGraph unwired = s.g; // 1: the wire from "Every few seconds" to Add points is missing
    unwired.disconnect({ s.every, ">", s.points, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, level());
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = s.g; // 2: words typed into a number box
    typed.find(s.points)->values["points"] = "lots";
    const CompiledGraph ct = compileGraph(typed, l, level());
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = s.g; // 3: a yes/no dragged into the Points pin
    const bool wired = refused.connect(l, { s.more, "yes", s.points, "points" });
    EXPECT_FALSE(wired);

    const char* dir = std::getenv("KKE_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "clock.graph.json", s.g.toJson());
    write(dir, "clock.lua", c.lua);
    write(dir, "unwired.txt", issues(cu));
    write(dir, "typed.txt", issues(ct));
    write(dir, "refused.txt", wired ? "connected\n" : "refused\n");
    std::ostringstream nodes; // the nodes the lesson uses, as the editor lists them
    nodes << "[";
    bool first = true;
    for (const GraphNode& n : s.g.nodes) {
        const NodeDef* d = l.find(n.type);
        if (!d) continue;
        nodes << (first ? "" : ",") << "\n {\"id\":" << n.id << ",\"title\":" << quote(d->title) << ",\"category\":" << quote(d->category)
              << ",\"kind\":" << quote(kind(d->kind)) << ",\"doc\":" << quote(d->doc) << ",\"inputs\":[";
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
