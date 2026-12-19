#pragma once

#include "khy/Diagnostic.h"
#include "khy/LuaApi.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// The Intermediate door of play-to-make (docs/PLAY_TO_MAKE.md): a node
// graph, "blueprints", where "when this happens" is wired to "do that".
//
// It is not a second engine. The nodes are the documented Lua bindings
// and events (khy/LuaApi.h: NodeLibrary::fromApi builds the library from
// what ScriptVM has bound, so a new binding is a new node), and a graph
// runs by being turned into the Lua it stands for (compileGraph) and
// loaded into the same ScriptVM as hand-written scripts. "Show Lua" is
// that text; errors come back as Lua errors and are mapped to the node
// that made the line.
//
// Pure logic, no UI: tested in tests/test_node_graph.cpp. The editor is
// in the sandbox (games/sandbox/GraphEditor.*), in RmlUi.

// ---------------------------------------------------------------- library

// A pin of a node: its name, type and which way it points.
struct PinDef {
    std::string name;     // "target"; flow pins: ">" (in / out), "then", "else", "each", "done"
    std::string type;     // api_type::..., "any", or "flow"
    std::string label;
    std::string fallback; // Lua source used when nothing is linked and no value was typed; "" = none
    // True for pins that carry the flow of the game, not a value.
    bool flow() const { return type == "flow"; }
};

// What a node type is: its kind (event, action, value), its pins and its label.
struct NodeDef {
    // Event (starts a chain), action (runs in a chain), or value (computes).
    enum class Kind : uint8_t {
        Event,  // starts a chain: a hook, "When the game starts", "Every few seconds"
        Action, // flow in, flow out: a binding call, "Wait"
        Flow,   // flow in, several flow outs: "If", "Do N times"
        Value,  // no flow: a getter or a calculation, worked out where it's used
    };
    std::string type;     // "event:Hit", "call:play.ragdoll", "flow:if", "value:random"
    std::string title;    // "Knock over"
    std::string category; // library section
    std::string doc;
    Kind kind = Kind::Action;
    std::vector<PinDef> inputs, outputs;
    // Event nodes: the hook name and the field naming what it's about.
    std::string event, subject;
    // Binding nodes: "play.ragdoll".
    std::string function;

    // An input pin by name, or null.
    const PinDef* input(const std::string& name) const;
    // An output pin by name, or null.
    const PinDef* output(const std::string& name) const;
};

// All node types a graph can use.
class NodeLibrary {
// Makes the library from the documented Lua functions and events.
public:
    // Every documented binding with a label becomes a node (pure ones as
    // value nodes), every documented event an event node, plus the
    // built-in flow and value nodes (start, every, wait, if, repeat,
    // random, compare, add, place, me).
    static NodeLibrary fromApi(const std::vector<ApiFunction>& functions, const std::vector<ApiEvent>& events);
    // A library of exactly these node types (a material graph's, khy/MaterialGraph.h).
    static NodeLibrary fromNodes(std::vector<NodeDef> nodes);

    // Every node type.
    const std::vector<NodeDef>& nodes() const { return m_nodes; }
    // A node type by name, or null.
    const NodeDef* find(const std::string& type) const;
    // Section names in the order the editor lists them.
    std::vector<std::string> categories() const;

    // Whether a value of type `from` may be linked into a pin of type `to`.
    static bool compatible(const std::string& from, const std::string& to);

private:
    std::vector<NodeDef> m_nodes;
};

// ---------------------------------------------------------------- graph

// One node in a graph: its id, type, position and the values typed into its pins.
struct GraphNode {
    int id = 0;
    std::string type;
    glm::vec2 pos{0.0f};                       // canvas position (editor units)
    std::map<std::string, std::string> values; // typed values of unlinked inputs, as the user wrote them
    int inside = 0;                            // 0: the graph itself; else the id of the GraphBlock it is part of
};

// Your own block ("Make a block" from blocks you picked, ENG-F51): the
// picked blocks move inside it, and one block of type "my:<id>" stands in
// for them where they were. Inside, a "my:start" block hands over what was
// wired in (its outputs are `inputs`) and a "my:end" block takes what was
// wired out (its inputs are `outputs`). Use it as often as you like; open
// it to change it, and every use changes.
struct GraphBlock {
    int id = 0;
    std::string title;                  // "Bonk them"
    std::vector<PinDef> inputs, outputs; // values in and out (one way in and one way on are always there)
};

// A named variable of the graph (Blueprints' "Variables" list): one
// "Get <name>" value block and one "Set <name>" step per variable, typed,
// with a start value. Each placed thing keeps its own value (a crate's
// "hits" is that crate's), unless `shared`: then the whole graph has one
// (a level's "score"). Node types: "var:get:<name>", "var:set:<name>".
struct GraphVariable {
    std::string name;                     // "hits": letters, digits, spaces and _
    std::string type = api_type::Number; // number, bool, text, vec, thing, block, sound
    std::string start;                    // typed as a pin value ("0", "yes", "hello"); "" = the type's empty value
    bool shared = false;
};

// A link from one node's output pin to another's input pin.
struct GraphLink {
    int fromNode = 0;
    std::string fromPin;
    int toNode = 0;
    std::string toPin;
    bool operator==(const GraphLink&) const = default;
};

// A graph: nodes, links and the blocks that group them.
struct NodeGraph {
    std::string name; // shown in the editor: "Bat", "Level", "Person 3"
    // The graph of one model: a part of the name of a model in the game ("UAL1_Standard"). Inside the graph `me` is the first
    // model whose name has that in it (found again at every event, so a model spawned later is found). "" = a level graph.
    std::string owner;
    std::vector<GraphNode> nodes;
    std::vector<GraphLink> links;
    std::vector<GraphBlock> blocks; // your own blocks; their nodes are in `nodes` with `inside` set
    std::vector<GraphVariable> variables;
    int nextId = 1;                 // node and block ids come from the same count

    // ---- variables
    const GraphVariable* variable(const std::string& name) const;
    // Adds one; false and why when the name is empty, taken or has odd
    // characters, the type isn't one, or the start value isn't of that type.
    bool addVariable(const GraphVariable& v, std::string* error = nullptr);
    // Renames it and every Get/Set block of it.
    [[nodiscard]] bool renameVariable(const std::string& from, const std::string& to, std::string* error = nullptr);
    // Changes its type, start value or sharing (the name stays); links that
    // no longer fit are taken off. False and why for a bad type or value.
    bool changeVariable(const std::string& name, const GraphVariable& v, std::string* error = nullptr);
    // Removes it and its Get/Set blocks.
    void removeVariable(const std::string& name);
    // A Get and a Set definition for each variable (the editor's list).
    std::vector<NodeDef> variableDefs() const;

    // ---- your own blocks from nothing (Group makes one from picked blocks)
    // An empty block with its Start and End inside: open it and build.
    // Returns its id. Use it with add("my:<id>", ...).
    int newBlock(const std::string& title);
    // Gives a block one more value in (`input`) or out, named in1/out1...
    // Returns the new pin's name, "" if the block or type isn't there.
    std::string addBlockPin(int block, bool input, const std::string& type, const std::string& label);
    // Takes a pin off a block, with every link to it (on its uses and on
    // its Start/End). False if it isn't there.
    bool removeBlockPin(int block, bool input, const std::string& name);
    // Changes a pin's type and label; wires that no longer fit come off.
    bool setBlockPin(int block, bool input, const std::string& name, const std::string& type, const std::string& label);

    // A block by id, or null.
    GraphBlock* block(int id);
    // A block by id, or null (read only).
    const GraphBlock* block(int id) const;
    // What a node is: the library's block, or one of this graph's own
    // ("my:<id>", "my:start", "my:end"). Null when it is neither.
    const NodeDef* nodeDef(const NodeLibrary& library, const GraphNode& node) const;
    // A "my:<id>" definition for each of this graph's own blocks (the editor's list).
    std::vector<NodeDef> blockDefs() const;

    // Makes the picked nodes (all at the same level, no "When" among them)
    // into a block of their own, and puts one "my:<id>" block where they
    // were, wired the way they were. Values wired in become its inputs,
    // values used outside its outputs. It needs one way in at most (every
    // arrow from outside goes into the same block) and one way on (every
    // arrow out goes to the same block). Returns the block's id, or 0 and why.
    struct MadeBlock { int block = 0, use = 0; std::string error; };
    MadeBlock makeBlock(const NodeLibrary& library, const std::vector<int>& nodeIds, const std::string& title); // block = its id, use = the node put where they were; or error

    // True when the graph has no nodes.
    bool empty() const { return nodes.empty(); }
    // A node by id, or null.
    GraphNode* find(int id);
    // A node by id, or null (read only).
    const GraphNode* find(int id) const;
    int add(const std::string& type, glm::vec2 pos);   // returns the new node's id
    void remove(int nodeId);                           // and its links
    // Links an output to an input. A value input takes one link, and so
    // does a flow output (a new link replaces the old one); a value output
    // feeds any number of inputs, and a flow input can be reached from
    // several places. False if the pins don't exist in `library`,
    // don't fit together, or it would link a node to itself.
    bool connect(const NodeLibrary& library, const GraphLink& link);
    void disconnect(const GraphLink& link); // removes that link (nothing if it isn't there)
    const GraphLink* linkInto(int node, const std::string& pin) const; // the link into that pin, or nullptr

    // khy.graph JSON (also embedded in khy.scene, khy/SceneFile.h):
    //   { "name": "Bat", "nodes": [ { "id": 1, "type": "event:Hit", "pos": [0, 0],
    //       "values": { "name": "wood" } } ],
    //     "links": [ { "from": [1, "target"], "to": [2, "thing"] } ],
    //     "blocks": [ { "id": 9, "title": "Bonk", "inputs": [ { "name": "in1", "type": "thing", "label": "Who" } ],
    //                   "outputs": [] } ],
    //     "variables": [ { "name": "hits", "type": "number", "start": "0", "shared": false } ] }
    // A node inside one of the graph's own blocks has "in": <block id>.
    // Unknown node types are kept (a graph from a newer build loses
    // nothing); compileGraph reports them.
    std::string toJson() const;
    // Throws std::runtime_error naming `sourceName` and the problem.
    static NodeGraph fromJson(const std::string& json, const std::string& sourceName = "graph");

private:
    mutable std::map<std::string, NodeDef> m_blockDefs; // nodeDef's answers for the graph's own blocks
};

// ---------------------------------------------------------------- compiling to Lua

// How to compile: the script name and what the graph is attached to.
struct CompileOptions {
    std::string source;  // the VM script name: hook and timer names start with it
    // Attached to one placed thing: `me` is it, and events about a thing
    // only fire for it.
    uint32_t owner = 0;
    // A palette block's recipe ("Look inside"): events about a thing fire
    // for every thing of this block, with `me` = that thing. For a tool
    // (`toolBlock` true), events carrying "by" fire when the tool did it.
    std::string block;
    bool toolBlock = false;
    // When set ("graph.ran"), every step calls it with its node id as it
    // runs, on the step's own line, so the editor can light up what just
    // happened. Lines are the same with and without it: "Show Lua" shows
    // the version without, errors map with either.
    std::string trace;
    // With `trace`: when set ("graph.saw"), every linked value is passed
    // through it on its way in, as saw(node, "pin", value) (it returns the
    // value), so the editor can show what went along each wire. Same lines.
    std::string watch;
};

// A problem found in a graph: which node and what is wrong, as an error or a hint.
struct GraphIssue {
    int node = 0;         // 0: the graph as a whole
    bool error = true;    // false: a hint (a node not connected yet)
    std::string message;
    std::string code;     // stable id, G001... (docs/LUA_CHECK.md "Node graphs")
    std::string pin;      // the input pin it is about, "" for the node as a whole
};

// The Lua a graph became, with which node each line came from and the issues found.
struct CompiledGraph {
    std::string lua;
    std::vector<int> lineNode;       // per line (index = line - 1): the node that line came from, 0 = none
    std::vector<GraphIssue> issues;
    bool ok() const;                 // no errors (hints allowed)
    // The node behind a Lua error message from this script ("source:12: ..."), 0 if none.
    int nodeForError(const std::string& message, const std::string& source) const;
};

// Turns a graph into Lua.
CompiledGraph compileGraph(const NodeGraph& graph, const NodeLibrary& library, const CompileOptions& options);

// The graph's problems as the editor shows them (khy/Diagnostic.h): source
// "node-graph", file `graphName`, with nodeId and pin set, line 0. A hint
// (not connected yet) is Severity::Hint. With Lua on, LuaChecker can add the
// checker's findings in the generated Lua, mapped back to nodes
// (khy/LuaCheck.h checkCompiledGraph).
std::vector<Diagnostic> graphDiagnostics(const CompiledGraph& compiled, const std::string& graphName);

// A typed value as Lua source ("3" -> 3, "hi" -> "hi", "1 2 3" -> Vec(1, 2, 3)).
// False when `text` isn't a value of `type` (a number that isn't one).
bool valueToLua(const std::string& type, const std::string& text, std::string& lua);

// ---------------------------------------------------------------- recipes

// The graph a Simple palette block is made of ("Look inside"): the bat is
// "when it hits someone -> knock them over, play a wooden bonk"; an animal
// is "when put down -> be a sheep" (ai.add, so the graph needs the ai.*
// nodes: khy::ai::bindAi before NodeLibrary::fromApi). Empty for
// blocks with no behaviour of their own yet (people, props): their recipe
// starts empty and whatever is added applies to every one of them.
NodeGraph playBlockRecipe(const std::string& blockId);
// A block's recipe: its own (from its block file) when it has one, else
// the built-in one for its id.
struct PlayBlock;
// Makes the graph a play-to-make block stands for.
NodeGraph playBlockRecipe(const PlayBlock& block);

} // namespace khy
