#pragma once
// Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a
// visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9);
// the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics
// and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied.

#include "khy/ai/BehaviorTree.h" // ai::Blackboard, ai::BtOp, ai::btCompare

#include "khy/Index.h"
#include <nlohmann/json_fwd.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class Animator;
}

namespace khy::fsm {

// State machines (docs/STATE_MACHINES.md): one data-driven runtime that
// covers every kind games use.
//
//   flat          states side by side under the root: Idle, Walk, Jump
//   hierarchical  states inside states: Combat holds Attack and Defend, and
//                 a transition on Combat ("hp < 30 -> Flee") applies to both
//   pushdown      push(Paused) remembers where the machine was, pop() goes
//                 back there (menus over gameplay, a stagger over an attack)
//   orthogonal    a parallel state runs all its children at once: Legs
//                 (Idle/Walk/Run) and Arms (Empty/Aim/Shoot) side by side,
//                 n + m states instead of n * m. "Layered" machines are
//                 parallel regions at the root.
//   history       a state can resume the child it left (shallow) or the
//                 whole branch below it (deep) instead of its initial one
//
// A machine is a shared, read-only Definition (built in C++ or from JSON,
// the form Lua tables, the node graph and the editor write) and any number
// of StateMachine instances of it: a thousand guards share one Definition
// and each holds only a few small arrays, allocated once when made. Sending
// events and updating allocate nothing.
//
// The same shape the theory pages use (gameprogrammingpatterns.com "State",
// UML statecharts, xstate): enter runs parent first, exit child first; a
// child's transition beats its parent's for the same event; a transition
// leaves up to the nearest common parent of where it starts and where it
// goes and enters down from there. Transitions fire on an event, on a
// guard becoming true, or after a time in the state, never from inside a
// hook directly: a send from a hook is queued and handled right after, so a
// hook never sees the machine change under it (Little Polygon's rule).
// Automatic transitions chain at most kMaxChain times per step, so two
// states that keep sending each other back cannot hang a frame.
//
// HFSM2 (third_party/hfsm2, MIT) is the compile-time alternative for C++ code
// whose machine never changes shape; tests/test_state_machine.cpp runs the
// same machine through both and checks they agree.

using StateId = int16_t;
inline constexpr StateId kNoState = -1;
inline constexpr StateId kRoot = 0;

// What a state is: a leaf, a compound with one active child, or a parallel with all active.
enum class Kind : uint8_t {
    Leaf,     // no children
    Compound, // one child active at a time (its initial one, or its history)
    Parallel, // every child active at once (orthogonal regions)
};
// What a compound state remembers when re-entered: nothing, shallow or deep history.
enum class History : uint8_t { None, Shallow, Deep };

// The kind's name.
const char* kindName(Kind k);
// The history mode's name.
const char* historyName(History h);

class StateMachine;

// When a transition may fire, besides its event. Every part that is set has
// to hold: a blackboard compare, a named condition (Hooks::condition), a C++
// function, and a minimum time in the source state.
struct Guard {
    // Blackboard: key <op> value; with no op, the key's truthiness == expected.
    std::string key;
    bool hasOp = false;
    ai::BtOp op = ai::BtOp::Equal;
    ai::Blackboard::Value value = false;
    bool expected = true;
    // Asked of Hooks::condition with this name (scripts, the node graph).
    std::string condition;
    // The yes/no function itself.
    std::function<bool(const StateMachine&)> fn;
    // Seconds the source state has been active (a timed transition).
    float after = 0.0f;

    // True when there is no guard (always passes).
    bool empty() const { return key.empty() && condition.empty() && !fn && after <= 0.0f; }
};

// What a transition does: change state, push, or pop back.
enum class Op : uint8_t {
    Change, // leave the source branch, enter the target
    Push,   // remember the whole configuration, then Change
    Pop,    // go back to the last pushed configuration (no target)
};

// A transition: from a state to a state, on an event, with a guard and an action.
struct Transition {
    StateId from = kNoState;
    StateId to = kNoState;  // kNoState with Op::Pop
    int event = -1;         // Definition::eventId(); -1 = automatic (guard / time)
    Op op = Op::Change;
    Guard guard;
    // A transition to the source itself or one of its children leaves and
    // re-enters the source (external) unless internal: then only the
    // children change, or nothing at all when it targets nothing below.
    bool internal = false;
};

// The animation layer a state's clips play on (G158), usually set on a parallel region at the root: Legs plays on
// layer 0, Arms on layer 1 masked to the upper body, so a walk and an aim blend as Unity Animator layers do. A state
// without one plays on its nearest parent's (Definition::layerState). Whoever plays the clips (ScriptStateMachine's
// playAnimation: ModelModule's AnimPlayer) sets the layer's mask, weight and additive flag from it.
struct AnimLayerSpec {
    int index = -1;                // the AnimPlayer layer (0 the base); -1 = none set here
    std::vector<std::string> mask; // bone names: these bones and the ones under them move (empty: every bone)
    float weight = 1.0f;           // 0..1, how much of the layer shows over the ones below
    bool additive = false;         // adds its motion (minus each clip's first frame) instead of replacing
    static constexpr int kMaxLayers = 16;
};

// One state: its name, path, parent, children and what runs on entry and exit.
struct State {
    std::string name;       // unique in the machine ("Attack")
    std::string path;       // "Combat.Attack"
    StateId parent = kNoState;
    Kind kind = Kind::Leaf;
    History history = History::None;
    StateId initial = kNoState; // Compound: the child entered by default
    std::vector<StateId> children;
    uint16_t depth = 0;         // root 0
    // Animation for this state (an Animator state or a model clip name):
    // played on enter by whoever listens (AnimatorLink, fsm.* in Lua).
    std::string anim;
    float fade = 0.2f;
    float speed = 1.0f;
    bool loop = true;
    // The animation layer it and the states inside it play on (G158; index -1 = its parent's).
    AnimLayerSpec layer;
    // A behaviour tree that runs while the state is active (G158): the bt.define name. The machine doesn't run it;
    // whoever runs the machine does (ScriptStateMachine: made on enter, ticked every step, dropped on exit).
    std::string behaviour;
    // Free text tags for tools and games ("ui": "menu"). Not used by the machine.
    std::map<std::string, std::string> tags;
    // Indexes into Definition::transitions() that start here, in priority order.
    std::vector<int> transitions;
};

// The shape of a machine. Built once, then shared read-only by instances.
class Definition {
public:
    Definition();

    // ---- Building in C++ (then finalize) ---------------------------------
    // Adds a state under `parent` (kRoot for the top level). A compound's
    // first child is its initial one unless setInitial says otherwise.
    StateId add(const std::string& name, StateId parent = kRoot, Kind kind = Kind::Leaf);
    // The same with the parent given by name or path.
    StateId add(const std::string& name, const std::string& parent, Kind kind = Kind::Leaf);
    // Changes a state's kind (leaf, compound, parallel).
    void setKind(StateId s, Kind k);
    // The child a compound state enters first.
    void setInitial(StateId parent, StateId child);
    // Whether re-entering the state returns to where it was (shallow or deep history).
    void setHistory(StateId s, History h);
    // The animation the state plays while active: crossfade seconds, looping and speed.
    void setAnim(StateId s, const std::string& anim, float fade = 0.2f, bool loop = true, float speed = 1.0f);
    // A state to edit while building.
    State& state(StateId s) { return m_states[size_t(s)]; }

    // from --event--> to. Returns the transition's index (for Hooks::onTransition).
    int on(StateId from, const std::string& event, StateId to, Guard guard = {});
    int on(const std::string& from, const std::string& event, const std::string& to, Guard guard = {});
    // from --(guard / after)--> to, checked every step.
    int when(StateId from, Guard guard, StateId to);
    int push(StateId from, const std::string& event, StateId to, Guard guard = {});
    int pop(StateId from, const std::string& event, Guard guard = {});
    // Adds a transition as given; returns its index.
    int add(Transition t);

    // Checks the shape and works out paths and depths. False with `error`
    // set ("state 'Combat': initial 'Run' is not its child").
    bool finalize(std::string& error);
    // True once finalize() has succeeded.
    bool finalized() const { return m_final; }

    // ---- From data ---------------------------------------------------------
    //   { "name": "guard",
    //     "initial": "Patrol",                         (default: the first state)
    //     "states": [
    //       { "name": "Patrol", "anim": "Walk", "on": { "seePlayer": "Combat" } },
    //       { "name": "Combat", "history": "shallow", "initial": "Attack",
    //         "states": [ { "name": "Attack", "after": 1.5, "go": "Defend" },
    //                     { "name": "Defend" } ],
    //         "always": [ { "to": "Flee", "key": "hp", "op": "<", "value": 30 } ] },
    //       { "name": "Flee", "on": { "safe": { "to": "Patrol", "when": "noEnemyNear" } } },
    //       { "name": "Body", "parallel": true, "states": [ ...regions... ] } ],
    //     "transitions": [ { "from": "*", "event": "pause", "push": "Paused" },
    //                      { "from": "Paused", "event": "resume", "pop": true } ] }
    //
    // A state's "on" maps an event to a target name, to an object
    // {to | push | pop, key/op/value, when (a named condition), after,
    // internal}, or to a list of those (tried in order). "always" lists
    // automatic transitions. "after": seconds, "go": target is the short form
    // of a timed one. "from": "*" in the top-level list means the root, so it
    // works from anywhere. Unknown keys are errors, so a typo is caught.
    static std::shared_ptr<Definition> fromJson(const nlohmann::json& spec, std::string& error);
    // The definition as the JSON fromJson reads.
    nlohmann::json toJson() const;

    // ---- Queries -----------------------------------------------------------
    const std::string& name() const { return m_name; }
    // Names the machine (panels and logs show it).
    void setName(std::string n) { m_name = std::move(n); }
    // How many states there are (the root included).
    size_t stateCount() const { return m_states.size(); }
    // A state by id.
    const State& state(StateId s) const { return m_states[size_t(s)]; }
    // Every state, by id.
    const std::vector<State>& states() const { return m_states; }
    // Every transition, by index.
    const std::vector<Transition>& transitions() const { return m_transitions; }
    // A state by name or dotted path ("Combat.Attack"); kNoState when none.
    StateId find(const std::string& nameOrPath) const;
    // Interns an event name (finalize() does this for every transition).
    int eventId(const std::string& event);
    // An event's id; -1 when no transition uses it.
    int findEvent(const std::string& event) const;
    // An event's name by id.
    const std::string& eventName(int id) const { return m_events[size_t(id)]; }
    // How many events the machine knows.
    size_t eventCount() const { return m_events.size(); }
    // The state whose AnimLayerSpec `s` plays on: itself or its nearest parent with a layer set; kNoState when none has.
    StateId layerState(StateId s) const;
    // True when any state sets a layer: then every clip goes through layers (states with none on layer 0).
    bool layered() const { return m_layered; }
    bool isAncestor(StateId ancestor, StateId s) const; // true when equal too
    // The deepest state that holds both a and b.
    StateId commonAncestor(StateId a, StateId b) const;
    // States deepest first (ties in definition order): the order events are offered in.
    const std::vector<StateId>& deepestFirst() const { return m_deepFirst; }
    // The states that have a transition on `event` (-1: automatic ones),
    // deepest first: all an event has to look at.
    const std::vector<StateId>& statesFor(int event) const { return m_eventStates[toIndex(event + 1)]; }

    static constexpr size_t kMaxStates = 1024;
    static constexpr size_t kMaxTransitions = 4096;
    static constexpr int kMaxDepth = 32;

private:
    std::string m_name;
    std::vector<State> m_states;
    std::vector<Transition> m_transitions;
    std::vector<std::string> m_events;
    std::map<std::string, int> m_eventIds;
    std::map<std::string, StateId> m_byName;
    std::vector<StateId> m_deepFirst;
    std::vector<std::vector<StateId>> m_eventStates; // [event + 1]
    bool m_final = false;
    bool m_layered = false;
};

// What an instance tells the game. Shared by every instance that uses it
// (one per kind of thing, not per thing), so a set of a thousand machines
// holds one copy. Every member may be empty.
struct Hooks {
    std::function<void(StateMachine&, StateId)> onEnter;
    std::function<void(StateMachine&, StateId)> onExit;
    std::function<void(StateMachine&, StateId, float dt)> onUpdate; // active states, parent first
    std::function<void(StateMachine&, int transition)> onTransition; // before its exits
    std::function<bool(const StateMachine&, const std::string& name)> condition;
};

// Everything an instance is, for saves, replays and rollback: copy it out
// with capture(), put it back with restore() (no hooks run).
struct Snapshot {
    bool started = false;
    std::vector<StateId> current;  // per state: its active child (compound) or kNoState
    std::vector<uint8_t> active;
    std::vector<StateId> history;  // per state: the child it last left
    std::vector<float> time;       // per state: seconds active
    std::vector<std::vector<StateId>> stackCurrent;
    std::vector<std::vector<float>> stackTime;
    std::map<std::string, ai::Blackboard::Value> blackboard;
    double totalTime = 0.0;
};

// A running machine: which states are active, and it reacts to events.
class StateMachine {
public:
    // A machine of that shape; call start() to enter its initial states.
    explicit StateMachine(std::shared_ptr<const Definition> def, const Hooks* hooks = nullptr);

    // The machine's definition.
    const Definition& definition() const { return *m_def; }
    // The definition, shared.
    std::shared_ptr<const Definition> definitionPtr() const { return m_def; }
    // Sets the functions it calls on enter, exit and so on.
    void setHooks(const Hooks* hooks) { m_hooks = hooks; }

    // Enters the root and its initial branch (hooks run). Does nothing when started.
    void start();
    // Exits everything (hooks run); start() begins again from the initial states.
    void stop();
    // True between start() and stop().
    [[nodiscard]] bool started() const { return m_started; }

    // Handles `event` now, or right after the hook that sent it. False when
    // the machine has no such event or the queue is full (kMaxQueue).
    bool send(int event);
    // The same by name.
    bool send(const std::string& event);
    // Advances time, runs onUpdate, then the automatic (guard / timed)
    // transitions. Queued events are handled first.
    void update(float dt);

    // Straight to a state, from wherever the machine is (editor, debugging,
    // a script's fsm.go). Push keeps where it was for pop().
    bool go(StateId target);
    // Goes to `target`, keeping where it was for popState().
    bool pushState(StateId target);
    // Goes back to where the last push was; false when nothing was pushed.
    bool popState();
    // How many pushes are waiting for a pop.
    size_t stackDepth() const { return m_stackSize; }

    // True when that state is active.
    bool isActive(StateId s) const { return s >= 0 && size_t(s) < m_active.size() && m_active[size_t(s)] != 0; }
    // True when inside the state with that name or path.
    bool isIn(const std::string& nameOrPath) const;
    // Seconds `s` has been active (0 when it isn't).
    float timeIn(StateId s) const;
    // Seconds since the machine started.
    double totalTime() const { return m_total; }
    // The active leaves, in definition order (one per parallel region).
    std::vector<StateId> activeLeaves() const;
    // "Combat.Attack", or "Body.Legs.Run | Body.Arms.Aim" with parallel regions.
    std::string activePath() const;
    // The indented tree with the active states marked; for logs and panels.
    std::string describe() const;

    // The machine's shared store of values.
    ai::Blackboard& blackboard() { return m_board; }
    // The shared store (read only).
    const ai::Blackboard& blackboard() const { return m_board; }

    // Who this machine belongs to (a thing id, an entity, a player): the
    // engine never reads it; hooks and sets use it to find their owner.
    uint64_t owner = 0;

    // Saves where the machine is, to put back later.
    Snapshot capture() const;
    // False (and nothing changed) when the snapshot is for another shape.
    [[nodiscard]] bool restore(const Snapshot& s);
    // Where the machine is, as JSON (load puts it back).
    nlohmann::json save() const;
    // Puts back what save() wrote; false with `error` for JSON that isn't one.
    [[nodiscard]] bool load(const nlohmann::json& j, std::string& error);

    // Counters for tests and the profiler.
    uint64_t transitionsTaken() const { return m_taken; }
    // Times automatic transitions hit kMaxChain in one step (two states sending each other back).
    uint64_t chainLimitHits() const { return m_chainHits; }
    // The state whose hook is running, or kNoState.
    StateId inHook() const { return m_hookState; }

    static constexpr size_t kMaxQueue = 32;
    static constexpr size_t kMaxStack = 16;
    static constexpr int kMaxChain = 8;

private:
    // What waits in the queue: an event, or a go / push / pop asked for from a hook.
    struct Item {
        // An event to offer, a go to a state, a push of one, or a pop back.
        enum Kind : uint8_t { Event, Go, Push, Pop } kind = Event;
        int value = 0; // the event id, or the target state
    };
    // Queues an item and runs the queue unless a hook is running; false when the queue is full.
    bool enqueue(Item item);
    // Does one queued item: offers the event, or goes, pushes or pops.
    void apply(const Item& item);
    // Runs the queue: automatic transitions until none fires (at most kMaxChain in a row), then the next queued item, and so on.
    void process();
    // Makes `s` active, restarts its time and calls its enter hook.
    void enterState(StateId s);
    // Leaves `s` and its children (children first), calls its exit hook, and notes it as its parent's history.
    void exitState(StateId s);
    // Enters `s`, then its children by default or history (`deep`: history all the way down).
    void enterDefault(StateId s, bool deep);
    // Enters `s`'s children: a compound's remembered or initial child, or every child of a parallel state.
    void enterChildren(StateId s, bool deep);
    // Leaves `s`'s active children (a parallel state's in reverse order).
    void exitChildren(StateId s);
    // Enters the states of `path` from `i` down to the target, then the target's default children.
    void enterPath(const StateId* path, int count, int i);
    // Enters `s` and its children as saved (current children and times), for a pop or a snapshot.
    void enterRestored(StateId s, const StateId* current, const float* time);
    // Moves from what is active to the saved states: what matches stays, the rest is left and entered as saved.
    void reconcile(StateId s, const StateId* current, const float* time);
    // Works out which states are active from the current children (the root, and down from there).
    void rebuildActive();
    // Takes transition `index`: its hook, then the change of state.
    void take(int index);
    // Leaves up to the common parent of `source` and `target` and enters down to `target` (an internal one does not leave `source`).
    void changeTo(StateId source, StateId target, bool internal);
    // True when a transition's guard holds: its time in the state and its blackboard test.
    bool guardHolds(const Transition& t) const;
    bool offer(int event); // true when a transition fired
    // Goes back to the last pushed place; false when nothing was pushed.
    bool doPop();
    // Saves where the machine is for a later pop (the oldest goes when the stack is full).
    void savePush();
    // Calls the enter hook for `s` (with `s` as the hook's state).
    void callEnter(StateId s);
    // Calls the exit hook for `s`.
    void callExit(StateId s);
    // Clears every state's current child, active flag, history and time, the stack and the queue.
    void resetArrays();

    std::shared_ptr<const Definition> m_def;
    const Hooks* m_hooks = nullptr;
    std::vector<StateId> m_current;  // compound: active child
    std::vector<uint8_t> m_active;
    std::vector<StateId> m_history;
    std::vector<float> m_time;
    // offer(): parents a child already answered for, and when each state was
    // last entered (a state entered by this event's own transition doesn't answer it).
    std::vector<uint8_t> m_blocked;
    std::vector<StateId> m_blockedList;
    std::vector<uint64_t> m_entered;
    uint64_t m_serial = 0;
    // Push stack, one flat block allocated with the machine: kMaxStack copies of m_current / m_time.
    std::vector<StateId> m_stackCurrent;
    std::vector<float> m_stackTime;
    size_t m_stackSize = 0;
    std::array<Item, kMaxQueue> m_queue{};
    size_t m_queueHead = 0, m_queueSize = 0;
    ai::Blackboard m_board;
    double m_total = 0.0;
    uint64_t m_taken = 0, m_chainHits = 0;
    StateId m_hookState = kNoState;
    int m_hookDepth = 0;
    bool m_started = false;
    bool m_processing = false;
};

// ---- Many machines at once ------------------------------------------------

// A pool of machines of one Definition for things that come in hundreds:
// crowds, bullets, guards. Handles stay valid until removed (a reused slot
// gets a new generation, so an old handle reads as gone). One update() runs
// them all; counts per state are kept so "how many guards are on alert" is
// one lookup. The owner field links a machine to an entity / thing id.
class MachineSet {
public:
    // A machine in the set: its slot and the slot's generation (an old handle reads as gone).
    struct Handle {
        uint32_t index = 0xffffffffu, generation = 0;
        // True when the handle points at a live machine.
        bool valid() const { return index != 0xffffffffu; }
        bool operator==(const Handle& o) const { return index == o.index && generation == o.generation; }
    };

    explicit MachineSet(std::shared_ptr<const Definition> def, Hooks hooks = {});
    // Its machines point at its hooks: it stays where it was made.
    MachineSet(const MachineSet&) = delete;
    MachineSet& operator=(const MachineSet&) = delete;

    // Makes and starts a machine for `owner`.
    Handle add(uint64_t owner);
    // Stops and removes a machine; false for a handle that is gone.
    bool remove(Handle h);
    // The machine for a handle; null when it is gone.
    StateMachine* get(Handle h);
    // The same, read only.
    const StateMachine* get(Handle h) const;
    // The handle of `owner`'s machine (owners are unique within a set).
    Handle find(uint64_t owner) const;
    // How many machines the set has.
    size_t size() const { return m_owners.size(); }

    // Updates every machine by dt seconds.
    void update(float dt);
    // Sends an event to every machine (an alarm all guards hear).
    void broadcast(const std::string& event);
    // How many machines have `s` active right now.
    size_t countIn(StateId s) const;
    // Calls fn(machine) for each live one.
    void forEach(const std::function<void(StateMachine&)>& fn);

    // The set's definition.
    const Definition& definition() const { return *m_def; }
    // The functions the set calls.
    Hooks& hooks() { return m_hooks; }

private:
    // One place in the set: its machine and how many times it was reused.
    struct Slot {
        std::unique_ptr<StateMachine> machine;
        uint32_t generation = 0;
    };
    std::shared_ptr<const Definition> m_def;
    Hooks m_hooks;     // the set's machines point here
    Hooks m_userHooks; // what the game gave; m_hooks wraps it to keep the counts
    std::vector<Slot> m_slots;
    std::vector<uint32_t> m_free;
    std::map<uint64_t, uint32_t> m_owners;
    std::vector<uint32_t> m_counts; // per state
};

// ---- Animation ------------------------------------------------------------

// Plays each state's animation as the machine enters it: wire its hooks to
// an Animator, a ModelModule instance or anything with "play this, fade over
// that". States without an anim are left alone (a parent's anim keeps
// playing under a child that has none).
struct AnimationTarget {
    // Plays `anim` (a state or clip name), crossfading over `fade` seconds.
    std::function<void(const State& state)> play;
};
// Hooks whose onEnter plays the entered state's anim on `target` and then
// calls `next` (the game's own hooks, may be null).
Hooks animationHooks(AnimationTarget target, Hooks next = {});
// A target that crossfades an Animator (khy/Animator.h) to the Animator
// state named like the state's anim, over the state's fade. The Animator
// must outlive the machines using it.
AnimationTarget animatorTarget(Animator& animator);

} // namespace khy::fsm
