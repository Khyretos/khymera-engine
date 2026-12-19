#pragma once
// Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a
// visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9);
// the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics
// and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied.
// ScriptStateMachine: the state machines Lua scripts and node graphs run with fsm.* (docs/STATE_MACHINES.md).
#include "khy/StateMachine.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// fsm.define / fsm.create build a khy::fsm machine from a Lua table (or a
// JSON text) of the same shape as Definition::fromJson, where a state may
// also carry Lua functions:
//
//   fsm.define("guard", {
//       states = {
//           { name = "Patrol", anim = "Walk", on = { see = "Chase" },
//             enter = function(m) print("patrolling") end },
//           { name = "Chase", anim = "Run", on = { lost = "Patrol" },
//             update = function(m, dt) ... end,
//             always = { { to = "Attack", when = function(m) return near(m) end } } },
//           { name = "Attack", after = 1.2, go = "Chase" } } })
//   local m = fsm.create("guard", { thing = me, model = body })
//   fsm.send(m, "see")
//
// enter(m, state) and exit(m, state) run as the machine goes in and out of
// a state, update(m, dt) every step it is active; a `when` function(m)
// returns true to let its transition fire. Machines step on their own
// every frame (auto = false in the options to step one yourself with
// fsm.update). A machine with a model plays each state's anim on it. Every
// change of state runs the StateChanged hook ({machine, state, from,
// thing}), which is how node graphs follow a machine. Machines live as
// long as the script that made them.
class ScriptStateMachine {
public:
    // Adds the fsm table (fsm.new, send, go, update ...) to `vm`.
    void bind(ScriptVM& vm);
    // Frees the machines, definitions and functions `source` made.
    void release(const std::string& source);
    // Steps every auto machine (ScriptModule::update, once per frame), and twice a second looks whether a saved
    // machine's file changed (the editor saved it): its machines then go on with the new one, in the same state.
    void update(float dt);
    // Where fsm.create finds a machine by name that no script defined: <folder>/<name>.fsm.json, the State Machine
    // panel's saves (docs/EDITOR.md "Saved machines"), the first folder that has it. ScriptModule sets the game's
    // animation/ folders (asked each time, so they follow the open project).
    std::function<std::vector<std::filesystem::path>()> machineFolders;

    // How a state's anim reaches the model (ScriptModule wires ModelModule):
    // model instance, the state (anim, loop, speed, fade), and the layer it plays on (G158): null in a machine with no
    // layers (plain clips); else its Definition::layerState's AnimLayerSpec, or layer 0's for a state under none. In
    // a layered machine a leaf with no anim on a layer above 0 is passed too (its layer fades out: Arms "Empty").
    std::function<void(uint64_t model, const fsm::State& state, const fsm::AnimLayerSpec* layer)> playAnimation;
    // How a state's behaviour tree runs (G158, ScriptModule wires ScriptBehavior): start makes a tree of the
    // bt.define'd name (0 with `error`), tick runs it once (false with `error` when a leaf failed), stop frees it.
    std::function<int(const std::string& name, std::string& error)> startBehaviour;
    std::function<bool(int tree, float dt, std::string& error)> tickBehaviour;
    std::function<void(int tree)> stopBehaviour;

    // How many machines there are.
    size_t machineCount() const { return m_machines.size(); }
    // A machine by id, or null.
    fsm::StateMachine* machine(int id);

    // Tools (the editor's State Machine panel): every machine scripts made,
    // by id. `definition` is the fsm.define name ("" for an inline table).
    struct MachineInfo {
        int id = 0;
        std::string source;     // the script that made it
        std::string definition;
        int64_t thing = 0;      // the options' thing (0 = none)
        uint64_t model = 0;     // the options' model instance (0 = none)
        bool autoStep = true;
        const fsm::StateMachine* machine = nullptr;
        // The behaviour trees its active states run now (G158): state, tree id (ScriptBehavior).
        std::vector<std::pair<fsm::StateId, int>> behaviours;
    };
    // A summary of every machine.
    std::vector<MachineInfo> machines() const;
    // From outside Lua (the editor), as fsm.send / fsm.go from a script: the
    // machine's Lua functions run and StateChanged fires. False (with why)
    // when there is no such machine or state, or a Lua function failed;
    // send's `taken` says whether a transition listened.
    bool send(int id, const std::string& event, bool* taken = nullptr, std::string* error = nullptr);
    bool go(int id, const std::string& state, std::string* error = nullptr); // jumps straight to `state`

    static constexpr size_t kMaxMachines = 4096;

private:
    // A definition made from Lua: the fsm::Definition plus the refs of its
    // enter/exit/update and `when` functions, freed with it.
    struct LuaDef {
        LuaDef() = default;
        LuaDef(const LuaDef&) = delete;
        LuaDef& operator=(const LuaDef&) = delete;
        ~LuaDef(); // lets go of its functions
        ScriptVM* vm = nullptr;
        std::shared_ptr<fsm::Definition> def;
        std::string source;
        std::vector<int> enter, exit, update; // per state: a function ref, 0 = none
        std::map<std::string, int> conditions; // "lua#3" -> ref (inline `when` functions)
        std::vector<int> refs;                 // everything to unref
    };
    // One running machine: its definition, state, hooks and what it drives (model, thing, trees).
    struct Machine {
        int id = 0;
        std::string source;
        std::shared_ptr<LuaDef> def;
        std::unique_ptr<fsm::StateMachine> sm;
        fsm::Hooks hooks;
        int64_t thing = 0;
        uint64_t model = 0;
        bool hasModel = false;
        bool autoStep = true;
        bool busy = false;
        std::vector<std::pair<fsm::StateId, int>> trees; // behaviour trees its active states run (G158)
        std::string treeError;                           // the last one that failed (logged once per tree)
    };
    // Who is calling: inside a binding, its Lua state (functions run there;
    // the first error is raised to the caller afterwards); from update(), none
    // (functions run through ScriptVM::callRef).
    struct Caller {
        lua_State* L = nullptr;
        std::string error;
    };

    // A definition from the JSON text or Lua table at `index`; its state
    // functions become refs. Null (with `error`) when it doesn't read.
    std::shared_ptr<LuaDef> build(lua_State* L, int index, const std::string& source, std::string& error);
    // The Lua value at `index` as the JSON Definition::fromJson reads; a
    // function becomes a "lua#N" name whose ref `def` keeps (max 64 deep).
    bool toSpec(lua_State* L, int index, int depth, LuaDef& def, nlohmann::json& out, std::string& error);
    // The machine with that id, or null.
    Machine* find(int id);
    // Sets the machine's hooks: entering a state plays its anim, starts its
    // behaviour tree and calls its enter function; leaving calls exit and stops the trees.
    void makeHooks(Machine& m);
    // Calls the function `ref` with what `push` pushes: inside a binding on the
    // caller's Lua state (first error kept), else through ScriptVM::callRef.
    // `result`, when given, gets its answer as a boolean.
    bool callFunction(int ref, const std::string& source, const std::function<int(lua_State*)>& push, bool* result);
    // Runs the StateChanged hook ({machine, state, from, thing}) when the active path is no longer `from`.
    void fireChanged(Machine& m, const std::string& from);
    // Runs `op` on the machine with hooks able to call into Lua, then fires
    // StateChanged when the active states changed. False with `error` set
    // when a Lua function failed.
    bool run(Machine& m, lua_State* L, const std::function<void()>& op, std::string& error);
    // Stops the machine's trees and forgets it.
    void destroy(int id);
    // Stops the behaviour trees the machine's states run (G158).
    void dropTrees(Machine& m);

    ScriptVM* m_vm = nullptr;
    std::map<int, std::unique_ptr<Machine>> m_machines;
    std::map<std::string, std::shared_ptr<LuaDef>> m_defs;         // fsm.define'd, by name
    // Saved machines read from a file (setMachineFolders), by name: the file and when it was written.
    struct FileDef {
        std::filesystem::path path;
        std::filesystem::file_time_type written{};
    };
    std::map<std::string, FileDef> m_files;
    float m_sinceFileCheck = 0.0f;
    // A saved machine's definition read from its file (null with `error` when there is none or it doesn't build).
    std::shared_ptr<LuaDef> fromFile(const std::string& name, std::string& error);
    // Machines of a saved machine whose file changed go on with the new definition.
    void reloadFiles();
    std::map<std::string, std::pair<std::string, int>> m_named;    // fsm.condition: name -> (source, ref)
    Caller* m_caller = nullptr;
    std::vector<int> m_step; // update()'s list, kept to not allocate every frame
    int m_nextId = 1;
    int m_nextFn = 1;
};

} // namespace khy
