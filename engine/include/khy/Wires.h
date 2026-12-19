#pragma once
// Scene wires (task 77, docs/WIRES.md): Hammer's outputs and inputs. A thing in the scene (a trigger zone, a button, a
// door a script made) has **outputs** it fires ("onEnter", "onPress") and **inputs** it answers to ("open", "enable").
// A wire joins one thing's output to another's input, with an optional delay: "when `pad` fires `onEnter`, send
// `door` the input `open`, after 0.5 s". Wires are data (wires.json), drawn as lines in the editor, and mean the same
// as the Lua `wire.on(thing, output, function() wire.send(other, input) end)` that Wires::toLua writes.
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

namespace khy {

// One wire: when `from` fires `output`, `input` is sent to `to` (after `delay`, once if `once`).
struct Wire {
    std::string from, output; // the thing and the output it fires
    std::string to, input;    // the thing and the input it is sent
    std::string arg;          // sent along when the output gives none
    float delay = 0.0f;       // seconds between the output firing and the input being sent
    bool once = false;        // works one time only
};

// The wires of a scene, as saved in wires.json.
struct WireSet {
    std::vector<Wire> wires;
    // The set as wires.json text.
    std::string toJson() const;
    // Reads wires.json text; false (and `error`) when it is not valid.
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);
    [[nodiscard]] bool load(const std::string& file, std::string* error = nullptr); // a missing file is no wires
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const; // written beside it, then moved over
    // The Lua these wires mean (wire.on / wire.send), for reading and for pasting into a script.
    std::string toLua() const;
    bool empty() const { return wires.empty(); } // no wires
};

// What a thing offers to wire up.
struct WireThing {
    std::string name;
    std::string source;                  // the script that made it ("" for the engine's, like a zone)
    glm::vec3 position{ 0.0f };          // where the editor draws the end of its wires
    bool hasPosition = false;
    std::vector<std::string> outputs;    // what it fires
    std::vector<std::string> inputs;     // what it answers to (names only; the code is in `handlers`)
};

// Routes outputs to inputs along the wires, with delays. The owner of the things tells it what exists and
// what to do for an input; update() delivers what has waited long enough.
class WireBus {
public:
    using Handler = std::function<void(const std::string& arg)>;
    // Told of every output a thing fires, before its wires run (the dependency view's token view, task 215).
    std::function<void(const std::string& thing, const std::string& output)> observer;
    // Asked for inputs no thing handles: a script's "Wire" hook, say. Returns whether anything took it.
    std::function<bool(const std::string& to, const std::string& input, const std::string& arg, const std::string& from, const std::string& output)> unhandled;

    // Uses these wires from now on.
    void setWires(WireSet wires);
    // The wires in use.
    const WireSet& wires() const { return m_wires; }
    // Wires the editor edits: the set changes and the bus uses it from the next fire.
    WireSet& edit() { return m_wires; }

    // Things and what they answer to. Registering a name again replaces it.
    void addThing(WireThing thing, std::map<std::string, Handler> handlers = {});
    bool removeThing(const std::string& name); // and its handlers; false: no such thing
    void removeFrom(const std::string& source); // the things a script made
    const WireThing* thing(const std::string& name) const; // nullptr: no such thing
    std::vector<std::string> thingNames() const;           // every thing, by name
    void setPosition(const std::string& name, const glm::vec3& at); // moves a thing's wire end (a zone that moved)

    // A thing fired an output: every wire from it is sent now or after its delay. How many wires it started.
    int fire(const std::string& thing, const std::string& output, const std::string& arg = {});
    // Sends an input to a thing right now (no wire involved). False when nothing took it.
    bool send(const std::string& thing, const std::string& input, const std::string& arg = {}, const std::string& from = {}, const std::string& output = {});
    // Wires that belong to something else (a prefab copy): they work like the scene's but are not in the set the editor
    // edits or saves, and go with `owner` (removeOwned). Returns how many were added.
    void addOwned(const std::string& owner, const std::vector<Wire>& wires);
    void removeOwned(const std::string& owner);            // the owner's wires go
    size_t ownedCount() const { return m_owned.size(); } // owned wires, of every owner
    // Delivers what is due.
    void update(float dt);

    // How many times wire `index` has sent its input (the editor shows it), and when it last did (game seconds).
    uint64_t sent(size_t index) const { return index < m_sent.size() ? m_sent[index] : 0; }
    double lastSent(size_t index) const { return index < m_last.size() ? m_last[index] : -1.0; } // -1: never
    double now() const { return m_time; }              // game seconds of update() so far
    size_t pending() const { return m_queue.size(); } // wires still waiting out their delay

private:
    // A wire's input waiting out its delay.
    struct Due {
        double at = 0.0;
        size_t wire = 0;
        uint64_t owned = 0; // an owned wire's id (0: the scene's wire `wire`)
        std::string arg;
    };
    // A wire that belongs to an owner (addOwned); a `once` wire is spent after it sends.
    struct Owned {
        uint64_t id = 0;
        std::string owner;
        Wire wire;
        bool spent = false;
    };
    // Sends scene wire `wire`'s input now (its own arg if `arg` is empty) and counts it; a spent once-wire does nothing.
    void deliver(size_t wire, const std::string& arg);
    void deliverOwned(uint64_t id, const std::string& arg); // the same for owned wire `id`
    std::vector<Owned> m_owned;
    uint64_t m_ownedNext = 1;
    WireSet m_wires;
    std::map<std::string, WireThing> m_things;
    std::map<std::string, std::map<std::string, Handler>> m_handlers;
    std::vector<Due> m_queue;
    std::vector<uint64_t> m_sent;
    std::vector<double> m_last;
    std::set<size_t> m_spent; // `once` wires that have worked
    double m_time = 0.0;
};

} // namespace khy
