#pragma once
// ScriptWires: the wire.* Lua API over khy::WireBus (docs/WIRES.md) and the glue that makes trigger zones things you can
// wire: a zone named "pad" fires "onEnter" and "onLeave", and answers "enable" and "disable".
#include "khy/Wires.h"

#include <map>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class ScriptVM;
class ScriptZones;

// The wire.* Lua functions and the bus that carries outputs to inputs (docs/WIRES.md).
class ScriptWires {
public:
    // Adds the wire.* functions to a script.
    void bind(ScriptVM& vm, ScriptZones& zones);
    // The project's wires (wires.json): the bus uses them from now on.
    void setWires(WireSet wires);
    // Once a frame: delayed wires that are due, and zones that were added, moved or removed as things to wire.
    void update(float dt, ScriptVM& vm, ScriptZones& zones);
    // A script unloaded: the wires and wire.on listeners it made go.
    void release(const std::string& source);
    WireBus& bus() { return m_bus; }             // the bus that carries outputs to inputs
    const WireBus& bus() const { return m_bus; } // the bus (read only)
    // A zone fired: wires from it go (called by ScriptZones' owner).
    void zoneFired(const std::string& zone, const std::string& output, const std::string& kind, uint32_t id);

private:
    // One wire.on: the thing's output it hears, its function and whether it fires once.
    struct Listener {
        std::string thing, output, source;
        int ref = 0;
        bool once = false, spent = false;
    };
    WireBus m_bus;
    std::vector<Listener> m_listeners;
    std::map<int, std::string> m_zoneThings; // zone id -> the name it was registered under
    ScriptVM* m_vm = nullptr;
    ScriptZones* m_zones = nullptr;
};

} // namespace khy
