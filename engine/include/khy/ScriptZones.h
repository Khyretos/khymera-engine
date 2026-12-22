#pragma once
// ScriptZones: the zone.* Lua API over khy::ZoneSet (docs/ZONES.md): trigger areas with onEnter / onLeave / inside
// callbacks and the ZoneEnter / ZoneLeave hooks. The script runtime hands it where the player, the physics bodies and
// the crowd's agents are each frame (update); what happened is told to the scripts right then.
#include "khy/Zones.h"

#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;

// The zone.* Lua functions and the trigger areas the scripts and the editor made (docs/ZONES.md).
class ScriptZones {
public:
    // Adds the zone.* functions to a script.
    void bind(ScriptVM& vm);
    // The project's zone edits (zones.json): zones the editor made are added now, and a script's zone by that name
    // takes its place and size from them.
    void setEdits(ZoneEdits edits);
    const ZoneEdits& edits() const { return m_edits; } // the editor's zones and changes, as zones.json keeps them
    // Things a script reports itself (zone.track): their positions are asked for, by a Lua function, each frame.
    void tracked(ScriptVM& vm, std::vector<ZoneSubject>& out);
    size_t trackedCount() const { return m_tracked.size(); } // how many things zone.track follows
    // One frame: where the things are. Tells the scripts what happened.
    void update(float dt, ScriptVM& vm, std::span<const ZoneSubject> subjects);
    // Told about every Enter and Leave after the scripts were (the wires listen here).
    std::function<void(int zone, const std::string& name, ZoneEvent::Type type, const std::string& kind, uint32_t id)> onEvent;
    // Takes away the zones `source` made.
    void release(const std::string& source);

    // The zones themselves.
    ZoneSet& set() { return m_set; }
    // The zones themselves, read only.
    const ZoneSet& set() const { return m_set; }
    // The script that made zone `id` ("" for one the editor made).
    std::string sourceOf(int id) const;
    // The editor's: a zone made by the editor (it will be saved), and a change to any zone.
    int addEditorZone(ZoneDesc desc);
    // Changes zone `id` (kept in the edits: the editor's own by order, a named one in `changed`); false when there is none.
    bool changeZone(int id, const ZoneDesc& desc);
    // Removes zone `id` and its callbacks (an editor zone leaves the edits too); false when there is none.
    bool removeZone(int id);
    // What the editor can change: its own zones and changes, and where the scripts' zones are. The editor's undo step
    // keeps one from before and one from after (R53).
    struct State {
        ZoneEdits edits;
        std::map<int, ZoneDesc> scripts; // the scripts' zones by id
    };
    State state() const; // as it is now
    // Makes `to` true again, given that `from` is how it is: only what differs between the two is touched, so a zone a
    // script moved since stays where it is.
    void put(const State& to, const State& from);
    // A zone made for something else (a thing's zone part): never saved in zones.json, goes when removeOwnedZone says.
    int addOwnedZone(ZoneDesc desc, const std::string& source);
    bool removeOwnedZone(int id); // removes an addOwnedZone zone; false when there is none
    // What a zone has done: how many times something entered it.
    uint64_t entered(int id) const;

private:
    // A zone's owner script ("" = the editor), its callbacks and how often it was entered.
    struct Entry {
        std::string source;
        int onEnter = 0, onLeave = 0, inside = 0; // Lua function refs (0: none)
        uint64_t entered = 0;
    };
    // One zone.track subject: its kind and id, and the Lua function that gives its position.
    struct Tracked {
        std::string kind;
        uint32_t id = 0;
        std::string source;
        int ref = 0; // a Lua function returning a Vec
    };
    std::vector<Tracked> m_tracked;
    ZoneSet m_set;
    std::map<int, Entry> m_entries;
    ZoneEdits m_edits;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
