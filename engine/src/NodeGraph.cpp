#include "kke/NodeGraph.h"
#include "kke/Bytes.h"
#include "kke/Log.h"
#include "kke/PlayBlocks.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <functional>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace kke {

// ---------------------------------------------------------------- library

const PinDef* NodeDef::input(const std::string& name) const {
    for (const PinDef& p : inputs)
        if (p.name == name) return &p;
    return nullptr;
}

const PinDef* NodeDef::output(const std::string& name) const {
    for (const PinDef& p : outputs)
        if (p.name == name) return &p;
    return nullptr;
}

namespace {

PinDef flowPin(std::string name = ">", std::string label = "") { return PinDef{ std::move(name), "flow", std::move(label), {} }; }
PinDef pin(const ApiParam& p) { return PinDef{ p.name, p.type, p.label.empty() ? p.name : p.label, p.fallback }; }
PinDef pin(std::string name, std::string type, std::string label, std::string fallback = {}) {
    return PinDef{ std::move(name), std::move(type), std::move(label), std::move(fallback) };
}

// Built-in nodes: flow and a few calculations. They compile to plain Lua
// (hook, timer, if, for, math), which is why they aren't bindings.
std::vector<NodeDef> builtinNodes() {
    using K = NodeDef::Kind;
    using namespace api_type;
    std::vector<NodeDef> n;
    auto def = [&](std::string type, std::string title, std::string category, K kind, std::string doc) -> NodeDef& {
        NodeDef d;
        d.type = std::move(type);
        d.title = std::move(title);
        d.category = std::move(category);
        d.kind = kind;
        d.doc = std::move(doc);
        n.push_back(std::move(d));
        return n.back();
    };
    {
        NodeDef& d = def("flow:start", "When the game starts", "When", K::Event, "Runs once when the game starts (and again when you change this graph)");
        d.outputs = { flowPin() };
    }
    {
        NodeDef& d = def("flow:every", "Every few seconds", "When", K::Event, "Runs again and again, this many seconds apart");
        d.inputs = { pin("seconds", Number, "Seconds", "2") };
        d.outputs = { flowPin() };
    }
    {
        NodeDef& d = def("flow:wait", "Wait", "Then", K::Action, "Waits this many seconds, then goes on");
        d.inputs = { flowPin(), pin("seconds", Number, "Seconds", "1") };
        d.outputs = { flowPin() };
    }
    {
        NodeDef& d = def("flow:if", "If", "Then", K::Flow, "Goes one way if the answer is yes, the other way if not");
        d.inputs = { flowPin(), pin("yes", Bool, "Is it so?", "true") };
        d.outputs = { flowPin("then", "Yes"), flowPin("else", "No") };
    }
    {
        NodeDef& d = def("flow:repeat", "Do it again", "Then", K::Flow, "Does the Each way this many times, then goes on Done");
        d.inputs = { flowPin(), pin("times", Number, "Times", "3") };
        d.outputs = { flowPin("each", "Each"), pin("count", Number, "Count"), flowPin("done", "Done") };
    }
    {
        NodeDef& d = def("flow:each", "For each", "Then", K::Flow, "Does the Each way once for every item of a list, with Item as that one, then goes on Done");
        d.inputs = { flowPin(), pin("list", "list", "List") };
        d.outputs = { flowPin("each", "Each"), pin("item", "any", "Item"), flowPin("done", "Done") };
    }
    {
        NodeDef& d = def("value:me", "Me", "Values", K::Value, "The thing this graph belongs to");
        d.outputs = { pin("me", Thing, "Me") };
    }
    {
        NodeDef& d = def("value:random", "Random number", "Values", K::Value, "A whole number from Low to High");
        d.inputs = { pin("low", Number, "Low", "1"), pin("high", Number, "High", "6") };
        d.outputs = { pin("value", Number, "Number") };
    }
    {
        NodeDef& d = def("value:place", "Place", "Values", K::Value, "A place: across, up, along");
        d.inputs = { pin("x", Number, "Across", "0"), pin("y", Number, "Up", "0"), pin("z", Number, "Along", "0") };
        d.outputs = { pin("pos", Vec, "Place") };
    }
    {
        NodeDef& d = def("value:add", "Add", "Values", K::Value, "Adds two numbers, or moves a place by another");
        d.inputs = { pin("a", "any", "A", "0"), pin("b", "any", "B", "0") };
        d.outputs = { pin("sum", "any", "Sum") };
    }
    {
        NodeDef& d = def("value:same", "Is the same", "Values", K::Value, "Yes if A and B are the same");
        d.inputs = { pin("a", "any", "A", "nil"), pin("b", "any", "B", "nil") };
        d.outputs = { pin("yes", Bool, "Same?") };
    }
    {
        NodeDef& d = def("value:more", "Is more than", "Values", K::Value, "Yes if A is bigger than B");
        d.inputs = { pin("a", Number, "A", "0"), pin("b", Number, "B", "0") };
        d.outputs = { pin("yes", Bool, "More?") };
    }
    // More blocks (ENG-F51): the rest of the sums, yes/no logic, words,
    // distance and chance, and remembering things between events.
    {
        NodeDef& d = def("value:less", "Is less than", "Values", K::Value, "Yes if A is smaller than B");
        d.inputs = { pin("a", Number, "A", "0"), pin("b", Number, "B", "0") };
        d.outputs = { pin("yes", Bool, "Less?") };
    }
    {
        NodeDef& d = def("value:subtract", "Take away", "Values", K::Value, "A take away B, or the way from one place to another");
        d.inputs = { pin("a", "any", "A", "0"), pin("b", "any", "B", "0") };
        d.outputs = { pin("result", "any", "Left") };
    }
    {
        NodeDef& d = def("value:multiply", "Times", "Values", K::Value, "A times B (a place times a number makes it longer)");
        d.inputs = { pin("a", "any", "A", "1"), pin("b", Number, "B", "2") };
        d.outputs = { pin("result", "any", "Result") };
    }
    {
        NodeDef& d = def("value:divide", "Divide", "Values", K::Value, "A shared out into B parts");
        d.inputs = { pin("a", "any", "A", "1"), pin("b", Number, "B", "2") };
        d.outputs = { pin("result", "any", "Each") };
    }
    {
        NodeDef& d = def("value:and", "Both", "Values", K::Value, "Yes if A and B are both yes");
        d.inputs = { pin("a", Bool, "A", "true"), pin("b", Bool, "B", "true") };
        d.outputs = { pin("yes", Bool, "Both?") };
    }
    {
        NodeDef& d = def("value:or", "Either", "Values", K::Value, "Yes if A or B (or both) is yes");
        d.inputs = { pin("a", Bool, "A", "false"), pin("b", Bool, "B", "false") };
        d.outputs = { pin("yes", Bool, "Either?") };
    }
    {
        NodeDef& d = def("value:not", "Not", "Values", K::Value, "Yes becomes no, no becomes yes");
        d.inputs = { pin("a", Bool, "Is it so?", "true") };
        d.outputs = { pin("yes", Bool, "Not so?") };
    }
    {
        NodeDef& d = def("value:join", "Join words", "Values", K::Value, "Puts B's words after A's: \"Score: \" and 3 make \"Score: 3\"");
        d.inputs = { pin("a", Text, "A", "\"\""), pin("b", Text, "B", "\"\"") };
        d.outputs = { pin("text", Text, "Words") };
    }
    {
        NodeDef& d = def("value:distance", "How far", "Values", K::Value, "How many metres from one place to another");
        d.inputs = { pin("a", Vec, "From", "Vec(0, 0, 0)"), pin("b", Vec, "To", "Vec(0, 0, 0)") };
        d.outputs = { pin("metres", Number, "Metres") };
    }
    {
        NodeDef& d = def("value:chance", "Chance", "Values", K::Value, "Yes this many times in a hundred");
        d.inputs = { pin("percent", Number, "In 100", "50") };
        d.outputs = { pin("yes", Bool, "Yes?") };
    }
    {
        NodeDef& d = def("value:recall", "Remembered", "Remember", K::Value,
                         "What was remembered under this name (for this thing), or Else when nothing was");
        d.inputs = { pin("name", Text, "Name", "\"count\""), pin("otherwise", "any", "Else", "0") };
        d.outputs = { pin("value", "any", "Value") };
    }
    {
        NodeDef& d = def("flow:remember", "Remember", "Remember", K::Action,
                         "Keeps a value under a name until it changes (for each thing on its own)");
        d.inputs = { flowPin(), pin("name", Text, "Name", "\"count\""), pin("value", "any", "Value", "0") };
        d.outputs = { flowPin() };
    }
    {
        NodeDef& d = def("flow:once", "Only the first time", "Then", K::Flow, "Goes First the first time (for each thing), Later after that");
        d.inputs = { flowPin() };
        d.outputs = { flowPin("first", "First"), flowPin("later", "Later") };
    }
    {
        NodeDef& d = def("flow:sequence", "One after another", "Then", K::Flow, "Does 1, then 2, then 3");
        d.inputs = { flowPin() };
        d.outputs = { flowPin("first", "1"), flowPin("second", "2"), flowPin("third", "3") };
    }
    return n;
}

} // namespace

NodeLibrary NodeLibrary::fromNodes(std::vector<NodeDef> nodes) {
    NodeLibrary lib;
    lib.m_nodes = std::move(nodes);
    return lib;
}

NodeLibrary NodeLibrary::fromApi(const std::vector<ApiFunction>& functions, const std::vector<ApiEvent>& events) {
    NodeLibrary lib;
    std::vector<NodeDef> builtins = builtinNodes();
    // "When" first: events are where every graph starts.
    for (NodeDef& d : builtins)
        if (d.kind == NodeDef::Kind::Event) lib.m_nodes.push_back(d);
    for (const ApiEvent& e : events) {
        NodeDef d;
        d.type = "event:" + e.name;
        d.title = e.label.empty() ? e.name : e.label;
        d.category = "When";
        d.doc = e.doc;
        d.kind = NodeDef::Kind::Event;
        d.event = e.name;
        d.subject = e.subject;
        d.outputs.push_back(flowPin());
        for (const ApiParam& f : e.fields) d.outputs.push_back(pin(f));
        lib.m_nodes.push_back(std::move(d));
    }
    for (NodeDef& d : builtins)
        if (d.kind != NodeDef::Kind::Event) lib.m_nodes.push_back(d);
    for (const ApiFunction& f : functions) {
        if (f.label.empty()) continue; // documented for Lua, no node (lists, ...)
        NodeDef d;
        d.type = "call:" + f.qualifiedName();
        d.title = f.label;
        d.category = f.category.empty() ? "More" : f.category;
        d.doc = f.doc;
        d.function = f.qualifiedName();
        d.kind = f.pure ? NodeDef::Kind::Value : NodeDef::Kind::Action;
        if (!f.pure) d.inputs.push_back(flowPin());
        for (const ApiParam& p : f.params) d.inputs.push_back(pin(p));
        if (!f.pure) d.outputs.push_back(flowPin());
        if (!f.result.type.empty()) d.outputs.push_back(pin(f.result.name.empty() ? std::string("result") : f.result.name, f.result.type,
                                                             f.result.label.empty() ? f.result.name : f.result.label));
        lib.m_nodes.push_back(std::move(d));
    }
    return lib;
}

const NodeDef* NodeLibrary::find(const std::string& type) const {
    for (const NodeDef& d : m_nodes)
        if (d.type == type) return &d;
    return nullptr;
}

std::vector<std::string> NodeLibrary::categories() const {
    std::vector<std::string> out;
    for (const NodeDef& d : m_nodes)
        if (std::find(out.begin(), out.end(), d.category) == out.end()) out.push_back(d.category);
    return out;
}

bool NodeLibrary::compatible(const std::string& from, const std::string& to) {
    if (from == "flow" || to == "flow") return from == to;
    if (from == to || from == "any" || to == "any") return true;
    // Words are words: a block id or a sound name is text too.
    auto word = [](const std::string& t) { return t == api_type::Text || t == api_type::Block || t == api_type::Sound; };
    if (word(from) && word(to)) return true;
    // Anything can be said.
    return to == api_type::Text;
}

// ---------------------------------------------------------------- graph

GraphNode* NodeGraph::find(int id) {
    for (GraphNode& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

const GraphNode* NodeGraph::find(int id) const {
    for (const GraphNode& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

int NodeGraph::add(const std::string& type, glm::vec2 pos) {
    GraphNode n;
    n.id = nextId++;
    n.type = type;
    n.pos = pos;
    nodes.push_back(std::move(n));
    return nodes.back().id;
}

GraphBlock* NodeGraph::block(int id) {
    for (GraphBlock& b : blocks)
        if (b.id == id) return &b;
    return nullptr;
}

const GraphBlock* NodeGraph::block(int id) const {
    for (const GraphBlock& b : blocks)
        if (b.id == id) return &b;
    return nullptr;
}

namespace {

const char* const kBlockStart = "my:start";
const char* const kBlockEnd = "my:end";
const char* const kMyCategory = "My blocks";

bool isMine(const std::string& type) { return type.rfind("my:", 0) == 0; }

// The block id in "my:12", 0 when it isn't one.
int useOf(const std::string& type) {
    if (!isMine(type) || type == kBlockStart || type == kBlockEnd) return 0;
    int id = 0;
    auto r = std::from_chars(type.data() + 3, type.data() + type.size(), id);
    return r.ec == std::errc() && r.ptr == type.data() + type.size() && id > 0 ? id : 0;
}

NodeDef useDef(const GraphBlock& b) {
    NodeDef d;
    d.type = "my:" + std::to_string(b.id);
    d.title = b.title.empty() ? "My block" : b.title;
    d.category = kMyCategory;
    d.doc = "Your own block: Open it to see or change what it does";
    d.kind = NodeDef::Kind::Action;
    d.inputs.push_back(flowPin());
    d.inputs.insert(d.inputs.end(), b.inputs.begin(), b.inputs.end());
    d.outputs.push_back(flowPin());
    d.outputs.insert(d.outputs.end(), b.outputs.begin(), b.outputs.end());
    return d;
}

const char* const kVarGet = "var:get:";
const char* const kVarSet = "var:set:";
const char* const kVarCategory = "Variables";

// The variable a "var:get:<name>" / "var:set:<name>" block is about ("" if neither).
std::string varOf(const std::string& type, bool* set = nullptr) {
    for (const char* prefix : { kVarGet, kVarSet })
        if (type.rfind(prefix, 0) == 0) {
            if (set) *set = prefix == kVarSet;
            return type.substr(std::char_traits<char>::length(prefix));
        }
    return {};
}

bool variableType(const std::string& t) {
    using namespace api_type;
    for (const char* k : { Number, Bool, Text, Vec, Thing, Block, Sound, "model", "instance", "list" })
        if (t == k) return true;
    return false;
}

// The Lua a variable starts as.
std::string variableStartLua(const GraphVariable& v) {
    using namespace api_type;
    std::string lua;
    if (!v.start.empty() && v.type != Thing && valueToLua(v.type, v.start, lua)) return lua;
    if (v.type == Number) return "0";
    if (v.type == Bool) return "false";
    if (v.type == Vec) return "Vec(0, 0, 0)";
    if (v.type == Thing || v.type == "model" || v.type == "instance") return "nil";
    if (v.type == "list") return "{}";
    return "\"\"";
}

NodeDef variableGetDef(const GraphVariable& v) {
    NodeDef d;
    d.type = kVarGet + v.name;
    d.title = v.name;
    d.category = kVarCategory;
    d.doc = v.shared ? "The graph's " + v.name + " (one for everything)" : "This thing's " + v.name + " (each thing has its own)";
    d.kind = NodeDef::Kind::Value;
    d.outputs = { pin("value", v.type, v.name) };
    return d;
}

NodeDef variableSetDef(const GraphVariable& v) {
    NodeDef d;
    d.type = kVarSet + v.name;
    d.title = "Set " + v.name;
    d.category = kVarCategory;
    d.doc = "Makes " + v.name + " this" + (v.shared ? "" : " (for this thing)");
    d.kind = NodeDef::Kind::Action;
    d.inputs = { flowPin(), pin("value", v.type, v.name, variableStartLua(v)) };
    d.outputs = { flowPin() };
    return d;
}

bool goodVariableName(const std::string& name, std::string* error) {
    auto fail = [&](std::string why) {
        if (error) *error = std::move(why);
        return false;
    };
    if (name.empty() || name.size() > 32) return fail("A variable's name is 1 to 32 letters long");
    if (name.front() == ' ' || name.back() == ' ') return fail("A variable's name can't start or end with a space");
    for (unsigned char c : kke::bytes(name))
        if (!(std::isalnum(c) || c == ' ' || c == '_')) return fail("A variable's name is letters, numbers, spaces and _");
    return true;
}

bool goodVariableValue(const GraphVariable& v, std::string* error) {
    if (!variableType(v.type)) {
        if (error) *error = "\"" + v.type + "\" isn't a kind of value a variable can hold";
        return false;
    }
    std::string lua;
    if (!v.start.empty() && (v.type == api_type::Thing || !valueToLua(v.type, v.start, lua))) {
        if (error) *error = "\"" + v.start + "\" can't start a " + v.type + " variable";
        return false;
    }
    return true;
}

} // namespace

const GraphVariable* NodeGraph::variable(const std::string& variableName) const {
    for (const GraphVariable& v : variables)
        if (v.name == variableName) return &v;
    return nullptr;
}

bool NodeGraph::addVariable(const GraphVariable& v, std::string* error) {
    if (!goodVariableName(v.name, error) || !goodVariableValue(v, error)) return false;
    if (variable(v.name)) {
        if (error) *error = "There already is a variable called \"" + v.name + "\"";
        return false;
    }
    variables.push_back(v);
    return true;
}

bool NodeGraph::renameVariable(const std::string& from, const std::string& to, std::string* error) {
    if (!variable(from)) {
        if (error) *error = "There is no variable called \"" + from + "\"";
        return false;
    }
    if (from == to) return true;
    if (!goodVariableName(to, error)) return false;
    if (variable(to)) {
        if (error) *error = "There already is a variable called \"" + to + "\"";
        return false;
    }
    for (GraphVariable& v : variables)
        if (v.name == from) v.name = to;
    for (GraphNode& n : nodes) {
        bool set = false;
        if (varOf(n.type, &set) == from) n.type = (set ? kVarSet : kVarGet) + to;
    }
    return true;
}

bool NodeGraph::changeVariable(const std::string& variableName, const GraphVariable& v, std::string* error) {
    GraphVariable* mine = nullptr;
    for (GraphVariable& x : variables)
        if (x.name == variableName) mine = &x;
    if (!mine) {
        if (error) *error = "There is no variable called \"" + variableName + "\"";
        return false;
    }
    GraphVariable next = v;
    next.name = variableName;
    if (!goodVariableValue(next, error)) return false;
    const bool retyped = next.type != mine->type;
    *mine = std::move(next);
    if (retyped) {
        // Wires into Set and out of Get were made for the old type.
        std::erase_if(links, [&](const GraphLink& l) {
            const GraphNode* a = find(l.fromNode);
            const GraphNode* b = find(l.toNode);
            return (a && varOf(a->type) == variableName && l.fromPin == "value") || (b && varOf(b->type) == variableName && l.toPin == "value");
        });
    }
    return true;
}

void NodeGraph::removeVariable(const std::string& variableName) {
    std::vector<int> gone;
    for (const GraphNode& n : nodes)
        if (varOf(n.type) == variableName) gone.push_back(n.id);
    for (int id : gone) remove(id);
    std::erase_if(variables, [&](const GraphVariable& v) { return v.name == variableName; });
}

std::vector<NodeDef> NodeGraph::variableDefs() const {
    std::vector<NodeDef> out;
    for (const GraphVariable& v : variables) {
        out.push_back(variableGetDef(v));
        out.push_back(variableSetDef(v));
    }
    return out;
}

int NodeGraph::newBlock(const std::string& title) {
    GraphBlock b;
    b.id = nextId++;
    b.title = title.empty() ? "My block " + std::to_string(blocks.size() + 1) : title.substr(0, 40);
    blocks.push_back(b);
    const int start = add(kBlockStart, glm::vec2(0.0f, 0.0f));
    const int end = add(kBlockEnd, glm::vec2(700.0f, 0.0f));
    find(start)->inside = b.id;
    find(end)->inside = b.id;
    links.push_back({ start, ">", end, ">" });
    return b.id;
}

std::string NodeGraph::addBlockPin(int id, bool input, const std::string& type, const std::string& label) {
    GraphBlock* b = block(id);
    if (!b || (type != "any" && !variableType(type))) return {};
    std::vector<PinDef>& list = input ? b->inputs : b->outputs;
    const std::string stem = input ? "in" : "out";
    std::string pinName;
    for (int i = 1;; ++i) {
        pinName = stem + std::to_string(i);
        bool taken = false;
        for (const PinDef& p : list) taken = taken || p.name == pinName;
        if (!taken) break;
    }
    list.push_back({ pinName, type, label.empty() ? (input ? "In " : "Out ") + pinName.substr(stem.size()) : label.substr(0, 32), {} });
    return pinName;
}

bool NodeGraph::removeBlockPin(int id, bool input, const std::string& pinName) {
    GraphBlock* b = block(id);
    if (!b) return false;
    std::vector<PinDef>& list = input ? b->inputs : b->outputs;
    const size_t before = list.size();
    std::erase_if(list, [&](const PinDef& p) { return p.name == pinName; });
    if (list.size() == before) return false;
    const std::string use = "my:" + std::to_string(id);
    std::erase_if(links, [&](const GraphLink& l) {
        const GraphNode* from = find(l.fromNode);
        const GraphNode* to = find(l.toNode);
        if (input) // into its uses, out of its Start
            return (to && to->type == use && l.toPin == pinName) || (from && from->type == kBlockStart && from->inside == id && l.fromPin == pinName);
        return (from && from->type == use && l.fromPin == pinName) || (to && to->type == kBlockEnd && to->inside == id && l.toPin == pinName);
    });
    for (GraphNode& n : nodes)
        if ((input && n.type == use) || (!input && n.type == kBlockEnd && n.inside == id)) n.values.erase(pinName);
    return true;
}

bool NodeGraph::setBlockPin(int id, bool input, const std::string& pinName, const std::string& type, const std::string& label) {
    GraphBlock* b = block(id);
    if (!b || (type != "any" && !variableType(type))) return false;
    PinDef* pin = nullptr;
    for (PinDef& p : input ? b->inputs : b->outputs)
        if (p.name == pinName) pin = &p;
    if (!pin) return false;
    if (!label.empty()) pin->label = label.substr(0, 32);
    if (pin->type == type) return true;
    pin->type = type;
    // Its wires were made for the old type: they come off (as a variable's do).
    const std::string use = "my:" + std::to_string(id);
    std::erase_if(links, [&](const GraphLink& l) {
        const GraphNode* from = find(l.fromNode);
        const GraphNode* to = find(l.toNode);
        if (input) return (to && to->type == use && l.toPin == pinName) || (from && from->type == kBlockStart && from->inside == id && l.fromPin == pinName);
        return (from && from->type == use && l.fromPin == pinName) || (to && to->type == kBlockEnd && to->inside == id && l.toPin == pinName);
    });
    return true;
}

const NodeDef* NodeGraph::nodeDef(const NodeLibrary& library, const GraphNode& node) const {
    bool set = false;
    if (const std::string var = varOf(node.type, &set); !var.empty()) {
        const GraphVariable* v = variable(var);
        if (!v) return nullptr;
        NodeDef& slot = m_blockDefs[node.type];
        slot = set ? variableSetDef(*v) : variableGetDef(*v);
        return &slot;
    }
    if (!isMine(node.type)) return library.find(node.type);
    NodeDef d;
    std::string key;
    if (node.type == kBlockStart || node.type == kBlockEnd) {
        const GraphBlock* b = block(node.inside);
        if (!b) return nullptr;
        const bool start = node.type == kBlockStart;
        d.type = node.type;
        d.title = start ? "Start" : "End";
        d.category = kMyCategory;
        d.doc = start ? "Where " + b->title + " starts: what was wired into it comes out here"
                      : "Where " + b->title + " ends: what goes in here comes out of it";
        d.kind = start ? NodeDef::Kind::Event : NodeDef::Kind::Action;
        if (start) {
            d.outputs.push_back(flowPin());
            d.outputs.insert(d.outputs.end(), b->inputs.begin(), b->inputs.end());
        } else {
            d.inputs.push_back(flowPin());
            d.inputs.insert(d.inputs.end(), b->outputs.begin(), b->outputs.end());
        }
        key = node.type + "#" + std::to_string(b->id);
    } else {
        const GraphBlock* b = block(useOf(node.type));
        if (!b) return nullptr;
        d = useDef(*b);
        key = d.type;
    }
    NodeDef& slot = m_blockDefs[key]; // kept in place: earlier answers stay valid
    slot = std::move(d);
    return &slot;
}

std::vector<NodeDef> NodeGraph::blockDefs() const {
    std::vector<NodeDef> out;
    out.reserve(blocks.size());
    for (const GraphBlock& b : blocks) out.push_back(useDef(b));
    return out;
}

NodeGraph::MadeBlock NodeGraph::makeBlock(const NodeLibrary& library, const std::vector<int>& nodeIds, const std::string& title) {
    MadeBlock r;
    std::set<int> picked(nodeIds.begin(), nodeIds.end());
    if (picked.empty()) {
        r.error = "Pick the blocks to put inside it first";
        return r;
    }
    int level = -1;
    bool doesSomething = false;
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (int id : picked) {
        const GraphNode* n = find(id);
        if (!n) {
            r.error = "A picked block isn't there any more";
            return r;
        }
        const NodeDef* d = nodeDef(library, *n);
        if (!d) {
            r.error = "\"" + n->type + "\" isn't a block this version knows";
            return r;
        }
        if (d->kind == NodeDef::Kind::Event || n->type == kBlockStart || n->type == kBlockEnd) {
            r.error = "\"" + d->title + "\" can't go inside a block: a block starts when it is used";
            return r;
        }
        if (level >= 0 && n->inside != level) {
            r.error = "The picked blocks are in different places";
            return r;
        }
        level = n->inside;
        doesSomething = doesSomething || d->kind != NodeDef::Kind::Value;
        lo = glm::min(lo, n->pos);
        hi = glm::max(hi, n->pos);
    }
    if (!doesSomething) {
        r.error = "Pick at least one block that does something (values alone are worked out where they're used)";
        return r;
    }
    // The pin of a link's far end, to name and type what crosses the edge.
    auto outPin = [&](int node, const std::string& pin) -> const PinDef* {
        const GraphNode* n = find(node);
        const NodeDef* d = n ? nodeDef(library, *n) : nullptr;
        return d ? d->output(pin) : nullptr;
    };
    auto inPin = [&](int node, const std::string& pin) -> const PinDef* {
        const GraphNode* n = find(node);
        const NodeDef* d = n ? nodeDef(library, *n) : nullptr;
        return d ? d->input(pin) : nullptr;
    };
    using End = std::pair<int, std::string>;
    std::vector<End> flowInto, flowOnTo;    // inside ends of arrows in; outside ends of arrows out
    std::vector<End> valuesIn, valuesOut;   // outside sources used inside; inside sources used outside
    for (const GraphLink& l : links) {
        const bool from = picked.count(l.fromNode) > 0, to = picked.count(l.toNode) > 0;
        if (from == to) continue;
        const PinDef* p = to ? inPin(l.toNode, l.toPin) : outPin(l.fromNode, l.fromPin);
        const bool flow = p && p->flow();
        auto add = [](std::vector<End>& list, End e) {
            if (std::find(list.begin(), list.end(), e) == list.end()) list.push_back(std::move(e));
        };
        if (to && flow) add(flowInto, { l.toNode, l.toPin });
        else if (to) add(valuesIn, { l.fromNode, l.fromPin });
        else if (flow) add(flowOnTo, { l.toNode, l.toPin });
        else add(valuesOut, { l.fromNode, l.fromPin });
    }
    if (flowInto.size() > 1) {
        r.error = "A block has one way in: the arrows from outside go into different blocks";
        return r;
    }
    if (flowOnTo.size() > 1) {
        r.error = "A block has one way on: the arrows out of it go to different blocks";
        return r;
    }
    GraphBlock b;
    b.id = nextId++;
    b.title = title.empty() ? "My block " + std::to_string(blocks.size() + 1) : title;
    for (size_t i = 0; i < valuesIn.size(); ++i) {
        // Typed as the first pin it goes into; labelled as where it comes from.
        const PinDef* src = outPin(valuesIn[i].first, valuesIn[i].second);
        std::string type = "any";
        for (const GraphLink& l : links)
            if (l.fromNode == valuesIn[i].first && l.fromPin == valuesIn[i].second && picked.count(l.toNode))
                if (const PinDef* p = inPin(l.toNode, l.toPin)) {
                    type = p->type;
                    break;
                }
        b.inputs.push_back({ "in" + std::to_string(i + 1), type, src ? src->label : "In " + std::to_string(i + 1), {} });
    }
    for (size_t i = 0; i < valuesOut.size(); ++i) {
        const PinDef* src = outPin(valuesOut[i].first, valuesOut[i].second);
        b.outputs.push_back({ "out" + std::to_string(i + 1), src ? src->type : "any", src ? src->label : "Out " + std::to_string(i + 1), {} });
    }
    blocks.push_back(b);
    const int use = add("my:" + std::to_string(b.id), glm::round((lo + hi) * 0.5f));
    find(use)->inside = level;
    const int start = add(kBlockStart, glm::vec2(lo.x - 300.0f, (lo.y + hi.y) * 0.5f));
    const int end = add(kBlockEnd, glm::vec2(hi.x + 300.0f, (lo.y + hi.y) * 0.5f));
    find(start)->inside = b.id;
    find(end)->inside = b.id;
    for (GraphNode& n : nodes)
        if (picked.count(n.id)) n.inside = b.id;
    // Rewire what crossed the edge through the new block's pins.
    std::vector<GraphLink> rewired;
    auto keep = [&](GraphLink l) {
        if (std::find(rewired.begin(), rewired.end(), l) == rewired.end()) rewired.push_back(std::move(l));
    };
    for (const GraphLink& l : links) {
        const bool from = picked.count(l.fromNode) > 0, to = picked.count(l.toNode) > 0;
        if (from == to) {
            keep(l);
            continue;
        }
        const PinDef* p = to ? inPin(l.toNode, l.toPin) : outPin(l.fromNode, l.fromPin);
        const bool flow = p && p->flow();
        if (to && flow) {
            keep({ l.fromNode, l.fromPin, use, ">" });
            keep({ start, ">", l.toNode, l.toPin });
        } else if (to) {
            const auto i = size_t(std::find(valuesIn.begin(), valuesIn.end(), End{ l.fromNode, l.fromPin }) - valuesIn.begin());
            const std::string inName = "in" + std::to_string(i + 1);
            keep({ l.fromNode, l.fromPin, use, inName });
            keep({ start, inName, l.toNode, l.toPin });
        } else if (flow) {
            keep({ l.fromNode, l.fromPin, end, ">" });
            keep({ use, ">", l.toNode, l.toPin });
        } else {
            const auto i = size_t(std::find(valuesOut.begin(), valuesOut.end(), End{ l.fromNode, l.fromPin }) - valuesOut.begin());
            const std::string outName = "out" + std::to_string(i + 1);
            keep({ l.fromNode, l.fromPin, end, outName });
            keep({ use, outName, l.toNode, l.toPin });
        }
    }
    links = std::move(rewired);
    r.block = b.id;
    r.use = use;
    return r;
}

void NodeGraph::remove(int nodeId) {
    std::erase_if(nodes, [&](const GraphNode& n) { return n.id == nodeId; });
    std::erase_if(links, [&](const GraphLink& l) { return l.fromNode == nodeId || l.toNode == nodeId; });
}

const GraphLink* NodeGraph::linkInto(int node, const std::string& pin) const {
    for (const GraphLink& l : links)
        if (l.toNode == node && l.toPin == pin) return &l;
    return nullptr;
}

bool NodeGraph::connect(const NodeLibrary& library, const GraphLink& link) {
    if (link.fromNode == link.toNode) return false;
    const GraphNode* a = find(link.fromNode);
    const GraphNode* b = find(link.toNode);
    if (!a || !b) return false;
    if (a->inside != b->inside) return false; // one inside a block, one outside: never
    const NodeDef* da = nodeDef(library, *a);
    const NodeDef* db = nodeDef(library, *b);
    if (!da || !db) return false;
    const PinDef* out = da->output(link.fromPin);
    const PinDef* in = db->input(link.toPin);
    if (!out || !in || !NodeLibrary::compatible(out->type, in->type)) return false;
    std::erase_if(links, [&](const GraphLink& l) {
        // Several ways may lead into one step (a flow input), but a value
        // input holds one value, and a flow output leads one way.
        return (!in->flow() && l.toNode == link.toNode && l.toPin == link.toPin) ||
               (out->flow() && l.fromNode == link.fromNode && l.fromPin == link.fromPin);
    });
    links.push_back(link);
    return true;
}

void NodeGraph::disconnect(const GraphLink& link) {
    std::erase(links, link);
}

std::string NodeGraph::toJson() const {
    nlohmann::ordered_json j;
    j["name"] = name;
    if (!owner.empty()) j["owner"] = owner;
    j["nodes"] = nlohmann::ordered_json::array();
    for (const GraphNode& n : nodes) {
        nlohmann::ordered_json o;
        o["id"] = n.id;
        o["type"] = n.type;
        o["pos"] = { std::round(n.pos.x), std::round(n.pos.y) };
        if (!n.values.empty()) o["values"] = n.values;
        if (n.inside) o["in"] = n.inside;
        j["nodes"].push_back(std::move(o));
    }
    j["links"] = nlohmann::ordered_json::array();
    for (const GraphLink& l : links) j["links"].push_back({ { "from", { l.fromNode, l.fromPin } }, { "to", { l.toNode, l.toPin } } });
    if (!blocks.empty()) {
        auto pins = [](const std::vector<PinDef>& list) {
            nlohmann::ordered_json a = nlohmann::ordered_json::array();
            for (const PinDef& p : list) a.push_back({ { "name", p.name }, { "type", p.type }, { "label", p.label } });
            return a;
        };
        j["blocks"] = nlohmann::ordered_json::array();
        for (const GraphBlock& b : blocks)
            j["blocks"].push_back({ { "id", b.id }, { "title", b.title }, { "inputs", pins(b.inputs) }, { "outputs", pins(b.outputs) } });
    }
    if (!variables.empty()) {
        j["variables"] = nlohmann::ordered_json::array();
        for (const GraphVariable& v : variables) {
            nlohmann::ordered_json o = { { "name", v.name }, { "type", v.type } };
            if (!v.start.empty()) o["start"] = v.start;
            if (v.shared) o["shared"] = true;
            j["variables"].push_back(std::move(o));
        }
    }
    return j.dump(2);
}

NodeGraph NodeGraph::fromJson(const std::string& text, const std::string& sourceName) {
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(text);
    } catch (const std::exception& e) {
        throw std::runtime_error(sourceName + ": not JSON (" + e.what() + ")");
    }
    if (!j.is_object()) throw std::runtime_error(sourceName + ": a graph is a JSON object");
    NodeGraph g;
    try {
        g.name = j.value("name", std::string());
        g.owner = j.value("owner", std::string());
        std::set<int> ids;
        for (const nlohmann::json& o : j.value("nodes", nlohmann::json::array())) {
            GraphNode n;
            n.id = o.at("id").get<int>();
            n.type = o.at("type").get<std::string>();
            if (n.id <= 0 || !ids.insert(n.id).second) throw std::runtime_error("node id " + std::to_string(n.id) + " is not a new positive number");
            if (auto p = o.find("pos"); p != o.end() && p->is_array() && p->size() == 2) n.pos = glm::vec2((*p)[0].get<float>(), (*p)[1].get<float>());
            if (auto v = o.find("values"); v != o.end() && v->is_object())
                for (auto it = v->begin(); it != v->end(); ++it)
                    if (it->is_string()) n.values[it.key()] = it->get<std::string>();
            n.inside = o.value("in", 0);
            g.nextId = std::max(g.nextId, n.id + 1);
            g.nodes.push_back(std::move(n));
        }
        for (const nlohmann::json& o : j.value("links", nlohmann::json::array())) {
            const nlohmann::json& from = o.at("from");
            const nlohmann::json& to = o.at("to");
            GraphLink l{ from.at(0).get<int>(), from.at(1).get<std::string>(), to.at(0).get<int>(), to.at(1).get<std::string>() };
            if (!ids.count(l.fromNode) || !ids.count(l.toNode)) throw std::runtime_error("a link to a node that isn't there");
            g.links.push_back(std::move(l));
        }
        auto pins = [](const nlohmann::json& a) {
            std::vector<PinDef> out;
            for (const nlohmann::json& p : a) {
                PinDef d{ p.at("name").get<std::string>(), p.value("type", std::string("any")), p.value("label", std::string()), {} };
                if (d.type == "flow") throw std::runtime_error("a block's value pin can't be a flow");
                if (d.label.empty()) d.label = d.name;
                out.push_back(std::move(d));
            }
            return out;
        };
        for (const nlohmann::json& o : j.value("blocks", nlohmann::json::array())) {
            GraphBlock b;
            b.id = o.at("id").get<int>();
            if (b.id <= 0 || !ids.insert(b.id).second) throw std::runtime_error("block id " + std::to_string(b.id) + " is not a new positive number");
            b.title = o.value("title", std::string());
            b.inputs = pins(o.value("inputs", nlohmann::json::array()));
            b.outputs = pins(o.value("outputs", nlohmann::json::array()));
            g.nextId = std::max(g.nextId, b.id + 1);
            g.blocks.push_back(std::move(b));
        }
        for (const nlohmann::json& o : j.value("variables", nlohmann::json::array())) {
            GraphVariable v;
            v.name = o.at("name").get<std::string>();
            v.type = o.value("type", std::string(api_type::Number));
            v.start = o.value("start", std::string());
            v.shared = o.value("shared", false);
            std::string why;
            if (!g.addVariable(v, &why)) throw std::runtime_error("variable \"" + v.name + "\": " + why);
        }
        for (const GraphNode& n : g.nodes)
            if (n.inside && !g.block(n.inside)) throw std::runtime_error("node " + std::to_string(n.id) + " is inside a block that isn't there");
    } catch (const std::runtime_error& e) {
        throw std::runtime_error(sourceName + ": " + e.what());
    } catch (const std::exception& e) {
        throw std::runtime_error(sourceName + ": bad graph (" + e.what() + ")");
    }
    return g;
}

// ---------------------------------------------------------------- values

namespace {

bool parseNumber(const std::string& s, double& out) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    if (a == std::string::npos) return false;
    const char* first = s.data() + a;
    const char* last = s.data() + b + 1;
    if (*first == '+') ++first;
    // A classic-locale stream rather than std::from_chars: the Android
    // NDK's libc++ has no floating-point from_chars yet.
    std::istringstream in(std::string(first, last));
    in.imbue(std::locale::classic());
    in >> out;
    return !in.fail() && in.peek() == std::char_traits<char>::eof() && std::isfinite(out);
}

std::string luaNumber(double v) {
    char buf[32];
    auto r = std::to_chars(buf, buf + sizeof(buf), v);
    std::string s(buf, r.ptr);
    return s;
}

std::string luaString(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : kke::bytes(s)) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 32 || c == 127) {
                char b[8];
                std::snprintf(b, sizeof(b), "\\%03u", unsigned(c));
                out += b;
            } else {
                out += char(c);
            }
        }
    }
    return out + "\"";
}

} // namespace

bool valueToLua(const std::string& type, const std::string& text, std::string& lua) {
    using namespace api_type;
    if (type == Number) {
        double v = 0.0;
        if (!parseNumber(text, v)) return false;
        lua = luaNumber(v);
        return true;
    }
    if (type == Bool) {
        if (text == "true" || text == "yes") lua = "true";
        else if (text == "false" || text == "no") lua = "false";
        else return false;
        return true;
    }
    if (type == Vec) {
        std::string t = text;
        std::replace(t.begin(), t.end(), ',', ' ');
        std::istringstream in(t);
        std::string part;
        std::vector<double> v;
        while (in >> part) {
            double d = 0.0;
            if (!parseNumber(part, d)) return false;
            v.push_back(d);
        }
        if (v.size() != 3) return false;
        lua = "Vec(" + luaNumber(v[0]) + ", " + luaNumber(v[1]) + ", " + luaNumber(v[2]) + ")";
        return true;
    }
    if (type == Thing || type == "model" || type == "instance" || type == "list") return false; // linked, not typed
    if (type == "any") {
        // A number if it reads as one, else words.
        double d = 0.0;
        lua = parseNumber(text, d) ? luaNumber(d) : luaString(text);
        return true;
    }
    lua = luaString(text); // text, block, sound
    return true;
}

// ---------------------------------------------------------------- compiling

namespace {

// One tooltip per graph code (docs/LUA_CHECK.md "Node graphs").
const char* graphTip(const std::string& code) {
    static const std::map<std::string, const char*> tips = {
        {"G001", "This block isn't in this version of the engine."},
        {"G002", "A \"When\" starts a chain; inside a block, Start does that."},
        {"G003", "Not connected to a \"When\" or Start, so it never runs."},
        {"G004", "The typed value isn't the kind this input takes."},
        {"G005", "This input has no default: connect something or type a value."},
        {"G006", "The wire leads to a node that was removed."},
        {"G007", "Wires can't cross a block's edge; pass the value in through an input."},
        {"G008", "The wire carries a different kind of value than this input takes."},
        {"G009", "The values feed each other in a circle, so none can be worked out."},
        {"G010", "This value belongs to another \"When\"; use it in that chain."},
        {"G011", "This value comes from a step that hasn't run yet at this point."},
        {"G012", "The graph can't work out this value."},
        {"G013", "The arrows loop back on themselves, so the chain would never stop."},
        {"G014", "Too many steps inside each other; split it up with a block."},
        {"G015", "This block uses itself, so it would never end."},
        {"G016", "This block lost its Start; add one so it knows where to begin."},
        {"G017", "This node gives a value; it can't be a step in a chain."},
    };
    auto it = tips.find(code);
    return it == tips.end() ? "" : it->second;
}

} // namespace

std::vector<Diagnostic> graphDiagnostics(const CompiledGraph& compiled, const std::string& graphName) {
    std::vector<Diagnostic> out;
    out.reserve(compiled.issues.size());
    for (const GraphIssue& i : compiled.issues) {
        Diagnostic d;
        d.source = "node-graph";
        d.file = graphName;
        d.severity = i.error ? Severity::Error : Severity::Hint;
        d.code = i.code;
        d.message = i.message;
        d.tip = graphTip(i.code);
        if (i.node) d.nodeId = i.node;
        d.pin = i.pin;
        out.push_back(std::move(d));
    }
    return out;
}

bool CompiledGraph::ok() const {
    return std::none_of(issues.begin(), issues.end(), [](const GraphIssue& i) { return i.error; });
}

int CompiledGraph::nodeForError(const std::string& message, const std::string& source) const {
    // Lua reports "source:line: message" (chunk name "@source").
    const std::string key = source + ":";
    for (size_t at = message.find(key); at != std::string::npos; at = message.find(key, at + 1)) {
        size_t p = at + key.size();
        int line = 0;
        auto r = std::from_chars(message.data() + p, message.data() + message.size(), line);
        if (r.ec != std::errc() || r.ptr == message.data() + p) continue;
        if (line >= 1 && size_t(line) <= lineNode.size() && lineNode[size_t(line) - 1]) return lineNode[size_t(line) - 1];
    }
    return 0;
}

namespace {

class Compiler {
public:
    Compiler(const NodeGraph& g, const NodeLibrary& lib, const CompileOptions& opt) : m_g(g), m_lib(lib), m_opt(opt) {}

    CompiledGraph run() {
        line(0, "-- Made from the node graph \"" + sanitize(m_g.name) + "\": change the graph, not this text.");
        if (m_opt.owner) line(0, "local me = " + std::to_string(m_opt.owner));
        else line(0, "local me = nil");
        // Every node must be one the library knows.
        for (const GraphNode& n : m_g.nodes)
            if (!def(n)) issue(n.id, true, "G001", "Unknown block '" + n.type + "' (made with a newer version?)");
        // Remembering (and "Only the first time"): what this graph keeps, per thing.
        bool remembers = false;
        for (const GraphNode& n : m_g.nodes) remembers = remembers || n.type == "value:recall" || n.type == "flow:remember" || n.type == "flow:once";
        if (remembers) {
            line(0, "local remembered = {} -- what this graph remembers, for each thing");
            line(0, "local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end");
            line(0, "local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end");
        }
        if (!m_g.variables.empty()) {
            std::string starts;
            for (const GraphVariable& v : m_g.variables) starts += (starts.empty() ? "" : ", ") + std::string("[") + luaString(v.name) + "] = " + variableStartLua(v);
            line(0, "local vars = {} -- this graph's variables, for each thing (0: shared)");
            line(0, "local varStart = { " + starts + " }");
            line(0, "local function getVar(who, name) local m = vars[who or 0] local v = m and m[name] if v == nil then return varStart[name] end return v end");
            line(0, "local function setVar(who, name, value) local m = vars[who or 0] or {} vars[who or 0] = m m[name] = value end");
        }
        emitBlocks();
        // Events in a stable order: top to bottom on the canvas.
        std::vector<const GraphNode*> events;
        for (const GraphNode& n : m_g.nodes) {
            const NodeDef* d = def(n);
            if (!d || d->kind != NodeDef::Kind::Event || n.type == "my:start") continue;
            if (n.inside) {
                issue(n.id, true, "G002", "A \"When\" can't go inside your own block: the block starts when it is used");
                continue;
            }
            events.push_back(&n);
        }
        std::stable_sort(events.begin(), events.end(), [](const GraphNode* a, const GraphNode* b) { return a->pos.y < b->pos.y; });
        std::vector<std::string> starts;
        for (const GraphNode* e : events) emitEvent(*e, starts);
        if (!starts.empty()) {
            // After every hook is in place, so a start chain that runs one
            // of the graph's own events already finds it.
            for (const std::string& s : starts) line(0, s + "()");
        }
        // Nodes that do something but that no "When" reaches.
        for (const GraphNode& n : m_g.nodes) {
            const NodeDef* d = def(n);
            if (!d || d->kind == NodeDef::Kind::Event || d->kind == NodeDef::Kind::Value) continue;
            if (!m_reached.count(n.id))
                issue(n.id, false, "G003", n.inside ? "Not connected to the block's Start yet, so it never runs" : "Not connected to a \"When\" yet, so it never runs");
        }
        m_out.lua = m_text.str();
        return std::move(m_out);
    }

private:
    struct Scope {
        std::string eventVar;          // "e3": the event's table
        int eventNode = 0;
        std::set<int> done;            // action nodes whose results exist here
        std::map<int, std::string> vars;   // node -> Lua variable holding its result
        std::vector<int> path;         // flow nodes on the way here (loops)
    };

    const NodeDef* def(const GraphNode& n) const { return m_g.nodeDef(m_lib, n); }
    static std::string blockVar(int id) { return "block" + std::to_string(id); }

    // The graph's own blocks, as local functions every event can call:
    // blockN(p, me), with p holding what was wired in; End returns a table
    // of what goes out.
    void emitBlocks() {
        if (m_g.blocks.empty()) return;
        // Blocks that use themselves (directly or through another) never end.
        std::map<int, std::set<int>> uses;
        for (const GraphNode& n : m_g.nodes)
            if (n.inside && useOf(n.type)) uses[n.inside].insert(useOf(n.type));
        for (const GraphBlock& b : m_g.blocks) {
            std::set<int> seen;
            std::vector<int> todo(uses[b.id].begin(), uses[b.id].end());
            bool loops = false;
            while (!todo.empty() && !loops) {
                const int k = todo.back();
                todo.pop_back();
                loops = k == b.id;
                if (seen.insert(k).second) todo.insert(todo.end(), uses[k].begin(), uses[k].end());
            }
            if (loops) m_loopingBlocks.insert(b.id);
        }
        std::string names;
        for (const GraphBlock& b : m_g.blocks) names += (names.empty() ? "" : ", ") + blockVar(b.id);
        line(0, "local " + names);
        for (const GraphBlock& b : m_g.blocks) {
            const GraphNode* start = nullptr;
            for (const GraphNode& n : m_g.nodes)
                if (n.inside == b.id && n.type == "my:start") start = &n;
            line(0, blockVar(b.id) + " = function(p, me) -- " + sanitize(b.title));
            if (start) {
                Scope scope;
                scope.eventNode = start->id;
                scope.eventVar = "p";
                m_reached.insert(start->id);
                if (!tr(start->id).empty()) line(start->id, ind(1) + tr(start->id));
                emitChain(*start, ">", scope, 1);
            }
            line(0, "end");
        }
    }

    static std::string sanitize(const std::string& s) {
        std::string o;
        for (char c : s) o += (c == '\n' || c == '\r') ? ' ' : c;
        return o;
    }

    void line(int node, const std::string& text) {
        m_text << text << "\n";
        m_out.lineNode.push_back(node);
    }
    std::string ind(int depth) const { return std::string(size_t(depth) * 2, ' '); }

    void issue(int node, bool error, const char* code, std::string message, std::string pin = {}) {
        for (const GraphIssue& i : m_out.issues)
            if (i.node == node && i.message == message) return;
        m_out.issues.push_back(GraphIssue{ node, error, std::move(message), code, std::move(pin) });
    }

    const GraphVariable* variableOf(const GraphNode& n) const {
        const std::string name = varOf(n.type);
        return name.empty() ? nullptr : m_g.variable(name);
    }

    // The trace call for a step, with a trailing space ("" when off).
    std::string tr(int node) const { return m_opt.trace.empty() ? std::string() : m_opt.trace + "(" + std::to_string(node) + ") "; }

    std::string hookName(int node) const { return luaString(m_opt.source + "#" + std::to_string(node)); }

    // The Lua expression for input `pin` of node `n` (def `d`).
    std::string input(const GraphNode& n, const PinDef& p, const Scope* scope, int depth = 0) {
        if (const GraphLink* l = m_g.linkInto(n.id, p.name)) return linked(*l, n, p, scope, depth);
        if (auto v = n.values.find(p.name); v != n.values.end() && !v->second.empty()) {
            std::string lua;
            if (valueToLua(p.type, v->second, lua)) return lua;
            issue(n.id, true, "G004", "\"" + v->second + "\" is not a " + (p.type == api_type::Vec ? std::string("place (three numbers)") : p.type) +
                                  " (" + p.label + ")", p.name);
            return "nil";
        }
        // A thing's own graph (or a person's recipe) acts on itself by default.
        if (p.type == api_type::Thing && (m_opt.owner || (!m_opt.block.empty() && !m_opt.toolBlock))) return "me";
        if (!p.fallback.empty()) return p.fallback;
        issue(n.id, true, "G005", p.label + " needs something connected", p.name);
        return "nil";
    }

    std::string linked(const GraphLink& l, const GraphNode& into, const PinDef& p, const Scope* scope, int depth) {
        const GraphNode* src = m_g.find(l.fromNode);
        const NodeDef* sd = src ? def(*src) : nullptr;
        const PinDef* out = sd ? sd->output(l.fromPin) : nullptr;
        if (!src || !sd || !out) {
            issue(into.id, true, "G006", p.label + " is connected to something that isn't there", p.name);
            return "nil";
        }
        if (src->inside != into.inside) {
            issue(into.id, true, "G007", p.label + " is connected to something on the other side of a block's edge", p.name);
            return "nil";
        }
        if (!NodeLibrary::compatible(out->type, p.type)) {
            issue(into.id, true, "G008", p.label + " can't take a " + out->type, p.name);
            return "nil";
        }
        if (depth > 64) {
            issue(into.id, true, "G009", "Values go round in a circle", p.name);
            return "nil";
        }
        std::string expr;
        if (sd->kind == NodeDef::Kind::Value) {
            expr = valueExpr(*src, *sd, scope, depth + 1);
        } else if (sd->kind == NodeDef::Kind::Event) {
            if (!scope || scope->eventNode != src->id) {
                issue(into.id, true, "G010", p.label + " comes from a different \"When\"; connect it inside that one's chain", p.name);
                return "nil";
            }
            expr = scope->eventVar + "." + l.fromPin;
        } else {
            // An action's result, or a loop's count: only once it has run.
            const auto v = scope ? scope->vars.find(src->id) : std::map<int, std::string>::const_iterator{};
            if (!scope || v == scope->vars.end()) {
                issue(into.id, true, "G011", p.label + " uses \"" + sd->title + "\" before it has happened; connect that one earlier in the chain", p.name);
                return "nil";
            }
            expr = v->second;
            if (useOf(src->type)) expr += "." + l.fromPin; // one of your own block's results
        }
        // Watching: the value goes through saw() on its way in, unchanged.
        if (!m_opt.watch.empty()) expr = m_opt.watch + "(" + std::to_string(into.id) + ", " + luaString(p.name) + ", " + expr + ")";
        // Text pins say anything: turn numbers and things into words.
        if (p.type == api_type::Text && out->type != api_type::Text && out->type != api_type::Block && out->type != api_type::Sound)
            expr = "tostring(" + expr + ")";
        return expr;
    }

    // A value node has one result, whichever output it is read from.
    std::string valueExpr(const GraphNode& n, const NodeDef& d, const Scope* scope, int depth) {
        auto in = [&](const char* name) {
            const PinDef* p = d.input(name);
            return p ? input(n, *p, scope, depth) : std::string("nil");
        };
        if (d.type == "value:me") return "me";
        if (d.type == "value:random") return "math.random(math.floor(" + in("low") + "), math.floor(" + in("high") + "))";
        if (d.type == "value:place") return "Vec(" + in("x") + ", " + in("y") + ", " + in("z") + ")";
        if (d.type == "value:add") return "(" + in("a") + " + " + in("b") + ")";
        if (d.type == "value:same") return "(" + in("a") + " == " + in("b") + ")";
        if (d.type == "value:more") return "(" + in("a") + " > " + in("b") + ")";
        if (d.type == "value:less") return "(" + in("a") + " < " + in("b") + ")";
        if (d.type == "value:subtract") return "(" + in("a") + " - " + in("b") + ")";
        if (d.type == "value:multiply") return "(" + in("a") + " * " + in("b") + ")";
        if (d.type == "value:divide") return "(" + in("a") + " / " + in("b") + ")";
        if (d.type == "value:and") return "(" + in("a") + " and " + in("b") + ")";
        if (d.type == "value:or") return "(" + in("a") + " or " + in("b") + ")";
        if (d.type == "value:not") return "(not " + in("a") + ")";
        if (d.type == "value:join") return "(" + in("a") + " .. " + in("b") + ")";
        if (d.type == "value:distance") return "(" + in("b") + " - " + in("a") + "):length()";
        if (d.type == "value:chance") return "(math.random() * 100 < " + in("percent") + ")";
        if (d.type == "value:recall") return "recall(me, " + in("name") + ", " + in("otherwise") + ")";
        if (const GraphVariable* v = variableOf(n)) return "getVar(" + std::string(v->shared ? "0" : "me") + ", " + luaString(v->name) + ")";
        if (!d.function.empty()) {
            return d.function + "(" + args(n, d, scope, depth) + ")";
        }
        issue(n.id, true, "G012", "Can't work out \"" + d.title + "\"");
        return "nil";
    }

    std::string args(const GraphNode& n, const NodeDef& d, const Scope* scope, int depth = 0) {
        std::string a;
        for (const PinDef& p : d.inputs) {
            if (p.flow()) continue;
            if (!a.empty()) a += ", ";
            a += input(n, p, scope, depth);
        }
        return a;
    }

    // What `me` is inside one of this graph's event handlers, and whether
    // the handler returns early for events about something else: the lines
    // that go first in the handler.
    std::vector<std::string> filter(const NodeDef& d, const std::string& ev) const {
        if (!d.subject.empty() && m_opt.owner) return { "if " + ev + "." + d.subject + " ~= me then return end" };
        if (!m_opt.block.empty() && m_opt.toolBlock) {
            for (const PinDef& p : d.outputs)
                if (p.name == "by") return { "if " + ev + ".by ~= " + luaString(m_opt.block) + " then return end" };
            return {};
        }
        if (!m_opt.block.empty() && !d.subject.empty())
            return { "local me = " + ev + "." + d.subject, "if play.blockOf(me) ~= " + luaString(m_opt.block) + " then return end" };
        return {};
    }

    void emitEvent(const GraphNode& n, std::vector<std::string>& starts) {
        const NodeDef& d = *def(n);
        const std::string title = "-- " + d.title;
        Scope scope;
        scope.eventNode = n.id;
        scope.eventVar = "e" + std::to_string(n.id);
        m_reached.insert(n.id);
        // In a block's recipe, "When the game starts" and "Every few
        // seconds" run once for each thing of that block, as `me` (a
        // spawner puts a ball out every 3 seconds, each one on its own).
        const bool forEach = !m_opt.block.empty() && !m_opt.toolBlock && !m_opt.owner;
        const int body = forEach ? 2 : 1;
        // A model's graph: `me` is that model, looked up again each time something runs.
        auto ownerLine = [&] {
            if (!m_g.owner.empty()) line(n.id, ind(1) + "me = node.owned(" + luaString(m_g.owner) + ")");
        };
        if (d.type == "flow:start") {
            const std::string fn = "start" + std::to_string(n.id);
            starts.push_back(fn);
            line(n.id, "local function " + fn + "() " + tr(n.id) + title);
            ownerLine();
            if (forEach) line(n.id, ind(1) + "for _, me in ipairs(play.all(" + luaString(m_opt.block) + ")) do");
            emitChain(n, ">", scope, body);
            if (forEach) line(n.id, ind(1) + "end");
            line(n.id, "end");
        } else if (d.type == "flow:every") {
            const std::string secs = input(n, *d.input("seconds"), &scope);
            line(n.id, "timer.Create(" + hookName(n.id) + ", math.max(0.1, " + secs + "), 0, function() " + tr(n.id) + title);
            ownerLine();
            if (forEach) line(n.id, ind(1) + "for _, me in ipairs(play.all(" + luaString(m_opt.block) + ")) do");
            emitChain(n, ">", scope, body);
            if (forEach) line(n.id, ind(1) + "end");
            line(n.id, "end)");
        } else {
            // Lit up after the filter: only when it's really this graph's event.
            const std::vector<std::string> f = filter(d, scope.eventVar);
            // Think passes the seconds as a plain number, not a table: wrap it so Seconds is a pin like any event's field.
            const bool plainNumber = d.event == "Think";
            line(n.id, "hook.Add(" + luaString(d.event) + ", " + hookName(n.id) + ", function(" + (plainNumber ? std::string("dt") : scope.eventVar) + ") " +
                           (plainNumber ? "local " + scope.eventVar + " = { dt = dt } " : std::string()) +
                           (f.empty() ? tr(n.id) : std::string()) + title);
            for (size_t i = 0; i < f.size(); ++i) line(n.id, ind(1) + f[i] + (i + 1 == f.size() && !tr(n.id).empty() ? " " + tr(n.id) : std::string()));
            ownerLine();
            emitChain(n, ">", scope, 1);
            line(n.id, "end)");
        }
    }

    // Emits what hangs off flow output `pin` of node `from`.
    void emitChain(const GraphNode& from, const std::string& pin, Scope scope, int depth) {
        std::vector<const GraphNode*> next;
        for (const GraphLink& l : m_g.links) {
            if (l.fromNode != from.id || l.fromPin != pin) continue;
            const GraphNode* t = m_g.find(l.toNode);
            const NodeDef* td = t ? def(*t) : nullptr;
            if (!t || !td) continue;
            const PinDef* in = td->input(l.toPin);
            if (in && in->flow()) next.push_back(t);
        }
        std::stable_sort(next.begin(), next.end(), [](const GraphNode* a, const GraphNode* b) { return a->pos.y < b->pos.y; });
        for (const GraphNode* t : next) emitNode(*t, scope, depth);
    }

    void emitNode(const GraphNode& n, Scope& scope, int depth) {
        const NodeDef& d = *def(n);
        if (std::find(scope.path.begin(), scope.path.end(), n.id) != scope.path.end()) {
            issue(n.id, true, "G013", "The arrows go round in a circle here; that would never stop");
            return;
        }
        if (depth > 32) {
            issue(n.id, true, "G014", "Too many steps inside each other");
            return;
        }
        m_reached.insert(n.id);
        scope.path.push_back(n.id);
        const std::string title = " -- " + d.title;
        const std::string lead = ind(depth);
        const std::string pad = lead + tr(n.id); // the step's first line: lights it up
        if (d.type == "flow:wait") {
            line(n.id, pad + "timer.Simple(math.max(0, " + input(n, *d.input("seconds"), &scope) + "), function()" + title);
            emitChain(n, ">", scope, depth + 1);
            line(n.id, lead + "end)");
            return; // what comes after runs later, inside the timer
        }
        if (d.type == "flow:if") {
            line(n.id, pad + "if " + input(n, *d.input("yes"), &scope) + " then" + title);
            emitChain(n, "then", scope, depth + 1);
            line(n.id, lead + "else");
            emitChain(n, "else", scope, depth + 1);
            line(n.id, lead + "end");
            return;
        }
        if (d.type == "flow:repeat") {
            const std::string var = "i" + std::to_string(n.id);
            line(n.id, pad + "for " + var + " = 1, math.min(1000, math.floor(" + input(n, *d.input("times"), &scope) + ")) do" + title);
            Scope inner = scope;
            inner.vars[n.id] = var;
            emitChain(n, "each", inner, depth + 1);
            line(n.id, lead + "end");
            emitChain(n, "done", scope, depth);
            return;
        }
        if (d.type == "flow:each") {
            const std::string var = "it" + std::to_string(n.id);
            line(n.id, pad + "for _, " + var + " in ipairs(" + input(n, *d.input("list"), &scope) + " or {}) do" + title);
            Scope inner = scope;
            inner.vars[n.id] = var;
            emitChain(n, "each", inner, depth + 1);
            line(n.id, lead + "end");
            emitChain(n, "done", scope, depth);
            return;
        }
        if (d.type == "flow:remember") {
            line(n.id, pad + "remember(me, " + input(n, *d.input("name"), &scope) + ", " + input(n, *d.input("value"), &scope) + ")" + title);
            emitChain(n, ">", scope, depth);
            return;
        }
        if (d.type == "flow:once") {
            const std::string key = luaString("#once" + std::to_string(n.id));
            line(n.id, pad + "if not recall(me, " + key + ", false) then" + title);
            line(n.id, lead + "  remember(me, " + key + ", true)");
            emitChain(n, "first", scope, depth + 1);
            line(n.id, lead + "else");
            emitChain(n, "later", scope, depth + 1);
            line(n.id, lead + "end");
            return;
        }
        if (d.type == "flow:sequence") {
            line(n.id, pad + "do" + title);
            for (const char* step : { "first", "second", "third" }) emitChain(n, step, scope, depth + 1);
            line(n.id, lead + "end");
            return;
        }
        if (const GraphVariable* v = variableOf(n)) {
            line(n.id, pad + "setVar(" + (v->shared ? "0" : "me") + ", " + luaString(v->name) + ", " + input(n, *d.input("value"), &scope) + ")" + title);
            emitChain(n, ">", scope, depth);
            return;
        }
        if (d.type == "my:end") {
            std::string results;
            for (const PinDef& p : d.inputs) {
                if (p.flow()) continue;
                results += (results.empty() ? "" : ", ") + p.name + " = " + input(n, p, &scope);
            }
            line(n.id, pad + "do return {" + (results.empty() ? "" : " " + results + " ") + "} end" + title);
            return;
        }
        if (const int used = useOf(n.type)) {
            if (m_loopingBlocks.count(used)) issue(n.id, true, "G015", "\"" + d.title + "\" uses itself, so it would never end");
            bool hasStart = false;
            for (const GraphNode& s : m_g.nodes) hasStart = hasStart || (s.inside == used && s.type == "my:start");
            if (!hasStart) issue(n.id, true, "G016", "\"" + d.title + "\" has lost its Start block");
            std::string in;
            for (const PinDef& p : d.inputs) {
                if (p.flow()) continue;
                in += (in.empty() ? "" : ", ") + p.name + " = " + input(n, p, &scope);
            }
            const std::string call = blockVar(used) + "({" + (in.empty() ? "" : " " + in + " ") + "}, me)";
            bool hasResult = false;
            for (const PinDef& p : d.outputs) hasResult = hasResult || !p.flow();
            if (hasResult) {
                const std::string var = "n" + std::to_string(n.id);
                line(n.id, pad + "local " + var + " = " + call + title);
                scope.vars[n.id] = var;
            } else {
                line(n.id, pad + call + title);
            }
            emitChain(n, ">", scope, depth);
            return;
        }
        if (!d.function.empty()) {
            const std::string call = d.function + "(" + args(n, d, &scope) + ")";
            bool hasResult = false;
            for (const PinDef& p : d.outputs) hasResult = hasResult || !p.flow();
            if (hasResult) {
                const std::string var = "n" + std::to_string(n.id);
                line(n.id, pad + "local " + var + " = " + call + title);
                scope.vars[n.id] = var;
            } else {
                line(n.id, pad + call + title);
            }
            emitChain(n, ">", scope, depth);
            return;
        }
        issue(n.id, true, "G017", "\"" + d.title + "\" can't be used in a chain");
    }

    const NodeGraph& m_g;
    const NodeLibrary& m_lib;
    const CompileOptions& m_opt;
    CompiledGraph m_out;
    std::ostringstream m_text;
    std::set<int> m_reached;
    std::set<int> m_loopingBlocks;
};

} // namespace

CompiledGraph compileGraph(const NodeGraph& graph, const NodeLibrary& library, const CompileOptions& options) {
    return Compiler(graph, library, options).run();
}

// ---------------------------------------------------------------- recipes

NodeGraph playBlockRecipe(const std::string& blockId) {
    NodeGraph g;
    if (blockId == "bat") {
        g.name = "Bat";
        const int hit = g.add("event:Hit", { 0.0f, 0.0f });
        const int knock = g.add("call:play.ragdoll", { 320.0f, 0.0f });
        const int bonk = g.add("call:play.sound", { 640.0f, 0.0f });
        g.find(bonk)->values["name"] = "wood";
        g.links = {
            { hit, ">", knock, ">" },
            { hit, "target", knock, "thing" },
            { hit, "push", knock, "push" },
            { knock, ">", bonk, ">" },
            { hit, "point", bonk, "pos" },
        };
    }
    if (blockId == "door") {
        // When tapped -> If it is open: Shut it, else: Open it.
        g.name = "Door";
        const int tapped = g.add("event:Clicked", { 0.0f, 0.0f });
        const int choose = g.add("flow:if", { 320.0f, 0.0f });
        const int isOpen = g.add("call:play.isOpen", { 0.0f, 220.0f });
        const int shut = g.add("call:play.close", { 640.0f, -60.0f });
        const int open = g.add("call:play.open", { 640.0f, 160.0f });
        g.links = {
            { tapped, ">", choose, ">" },
            { isOpen, "open", choose, "yes" },
            { choose, "then", shut, ">" },
            { choose, "else", open, ">" },
        };
    }
    // An animal is a thing that is that species on the AI core:
    // When put down -> Be a "sheep" (ai.add; its Who is `me`).
    for (const PlayBlock& b : defaultPlayBlocks()) {
        if (b.id != blockId || b.species.empty()) continue;
        g.name = b.label;
        const int placed = g.add("event:Placed", { 0.0f, 0.0f });
        const int be = g.add("call:ai.add", { 320.0f, 0.0f });
        g.find(be)->values["species"] = b.species;
        g.links = { { placed, ">", be, ">" } };
    }
    return g;
}

NodeGraph playBlockRecipe(const PlayBlock& block) {
    if (!block.recipe.empty()) {
        try {
            return NodeGraph::fromJson(block.recipe, block.id);
        } catch (const std::exception& e) {
            // Checked when the block file was read, so this is a block changed since: the built-in recipe, never half one.
            log::get("NodeGraph")->warn("play block '{}': its recipe no longer reads ({}); using the built-in one", block.id, e.what());
        }
    }
    return playBlockRecipe(block.id);
}

} // namespace kke
