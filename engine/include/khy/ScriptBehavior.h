#pragma once
// ScriptBehavior: the behaviour trees Lua scripts run with bt.* (docs/AI.md "Behaviour trees").
#include "khy/ai/BehaviorTree.h"

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// bt.create{...} builds a tree from a Lua table whose leaves are Lua
// functions; bt.tick(tree, dt) runs it. The leaf functions are called on
// the calling script's own Lua state (its instruction budget, its errors),
// as function(bb, dt): `bb` reads and writes the tree's blackboard like a
// table (bb.hp = 40; if bb.target then ...).
//
//   local boss = bt.create{ "reactive_selector",
//       { "reactive_sequence", { "check", "hp", "<", 30 }, { "action", function(bb) bb.rage = true return "running" end } },
//       { "sequence", { "condition", function(bb) return bb.playerNear end }, { "action", charge } } }
//   hook.Add("Think", "boss", function() bt.tick(boss, time.delta) end)
//
// A leaf answers "success", "failure" or "running" (true and false work
// too; nothing at all counts as success). Trees live as long as the
// script that made them.
class ScriptBehavior {
public:
    // Adds the bt table (bt.create, define, tick ...) to `vm`.
    void bind(ScriptVM& vm);
    // Frees the trees, the subtree definitions and the Lua functions `source` made.
    void release(const std::string& source);

    // How many trees there are.
    size_t treeCount() const { return m_trees.size(); }
    // A tree by id, or null.
    ai::BehaviorTree* tree(int id);
    // The ids of the trees there are, oldest first (the editor's list).
    std::vector<int> ids() const;
    // The script that made tree `id` ("" when there is none).
    std::string sourceOf(int id) const;
    // The editor's pause: a frozen tree answers bt.tick with its last answer and runs nothing, so a leaf can be looked at;
    // step(id) lets the next bt.tick through once. False when there is no such tree.
    bool setFrozen(int id, bool frozen);
    bool frozen(int id) const; // whether tree `id` is frozen (false when there is none)
    bool step(int id);         // lets one bt.tick through a frozen tree

    // From C++ (a state machine state that runs a behaviour, G158): a new tree of the bt.define'd tree `name`, owned by
    // the script that defined it (freed with it). 0 with `error` when there is no such tree or too many trees.
    int createDefined(const std::string& name, std::string& error);
    // One tick of tree `id` outside any Lua call (its leaves run on the main Lua state); the frozen and stepping rules
    // are bt.tick's. False with `error` when a leaf failed or there is no such tree; `status` gets the answer.
    bool tickTree(int id, float dt, ai::BtStatus* status, std::string& error);
    // Frees a tree made by createDefined (or bt.create). False when there is none or it is ticking.
    bool destroyTree(int id);

    static constexpr size_t kMaxTrees = 512;

private:
    // One tree made by bt.create or createDefined, with its blackboard proxy and the editor's pause.
    struct Tree {
        ai::BehaviorTree tree;
        std::string source;
        int proxyRef = 0; // the bb table scripts see
        bool ticking = false;
        bool frozen = false; // the editor's pause
        int stepsLeft = 0;   // ticks a frozen tree still lets through
    };
    // What a leaf needs while bt.tick runs: the caller's Lua state and the tree.
    struct Ticking {
        lua_State* L = nullptr;
        int id = 0;
        std::string error; // the first leaf error: raised to the caller after the tick
    };

    // A Lua node table as the JSON BtFactory builds from; the functions in
    // it become actions and conditions of `factory`. False with `error`.
    bool convert(lua_State* L, int index, const std::string& path, int depth, ai::BtFactory& factory, nlohmann::json& out,
                 const std::string& source, std::string& error);
    std::string leaf(lua_State* L, int index, bool condition, const std::string& label, ai::BtFactory& factory, const std::string& source,
                     int abortIndex = 0);
    // Runs a Lua leaf as fn(bb, dt) during a tick. A condition answers by
    // truth; an action by nil/true (success), false, or "success" /
    // "failure" / "running". An error fails the leaf and is kept for the caller.
    ai::BtStatus callLeaf(int ref, bool condition, const std::string& label, ai::BtContext& c);
    // Pushes the bb table of tree `id`: reads and writes go to its blackboard.
    void pushProxy(lua_State* L, int id);
    // bb[key]: the blackboard's value, nil when unset.
    static int proxyIndex(lua_State* L);
    // bb[key] = v: sets it (nil erases); a value is a number, boolean, string or Vec.
    static int proxyNewIndex(lua_State* L);
    // The tree with that id, or null.
    Tree* find(int id);

    ScriptVM* m_vm = nullptr;
    std::map<int, std::unique_ptr<Tree>> m_trees;
    ai::BtFactory m_defs;                         // bt.define'd trees (and the functions they use)
    std::map<std::string, std::vector<int>> m_refs;       // Lua function refs, by script
    struct DefName { bool tree; std::string name; }; // a tree (true) or a leaf function bt.define added
    std::map<std::string, std::vector<DefName>> m_defNames; // what bt.define added to m_defs, by script
    Ticking* m_ticking = nullptr;
    int m_nextId = 1;
    int m_nextFn = 1;
};

} // namespace khy
