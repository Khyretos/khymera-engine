# khy/ScriptWires.h

ScriptWires: the wire.* Lua API over khy::WireBus (docs/WIRES.md) and the glue that makes trigger zones things you can wire: a zone named "pad" fires "onEnter" and "onLeave", and answers "enable" and "disable".

- `class ScriptWires`: The wire.* Lua functions and the bus that carries outputs to inputs (docs/WIRES.md).
- `void bind(ScriptVM& vm, ScriptZones& zones)`: Adds the wire.* functions to a script.
- `void setWires(WireSet wires)`: The project's wires (wires.json): the bus uses them from now on.
- `void update(float dt, ScriptVM& vm, ScriptZones& zones)`: Once a frame: delayed wires that are due, and zones that were added, moved or removed as things to wire.
- `void release(const std::string& source)`: A script unloaded: the wires and wire.on listeners it made go.
- `WireBus& bus()`: the bus that carries outputs to inputs
- `const WireBus& bus() const`: the bus (read only)
- `void zoneFired(const std::string& zone, const std::string& output, const std::string& kind, uint32_t id)`: A zone fired: wires from it go (called by ScriptZones' owner).
