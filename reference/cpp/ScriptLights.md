# khy/ScriptLights.h

ScriptLights manages point lights placed by Lua scripts in free engine slots.

- `class ScriptLights`: Manages the point lights scripts place.
- `struct Desc`: A light's description: place, colour and range (and a spot's cone).
- `int add(Lighting& lighting, const std::string& owner, const Desc& desc)`: Adds a new point light to the first available free slot and returns its index, or -1 if none are free. With the 16 key slots full, a light without shadows goes to Lighting::manyLights (slot 16 and up).
- `bool owns(int slot, const std::string& owner) const`: Returns true if the specified slot is owned by the given owner; otherwise false.
- `void remove(Lighting& lighting, int slot)`: Turns off the light in the specified slot and frees it for reuse.
- `void releaseAll(Lighting& lighting, const std::string& owner)`: Removes all lights placed by the specified owner from their slots.
- `void clear(Lighting& lighting)`: Clears every script-placed light from all slots in the engine.
- `size_t count(const std::string& owner) const`: Returns the number of lights currently owned by the specified owner.
- `void setClusterFirst(std::function<bool()> wanted)`: G420 (forward+ lamps): when this says true, a light without shadows goes to the clustered many lights first (Lighting::manyLights, ENG-F08: each pixel walks only the lights its cell lists) and takes a key slot only when those are full, instead of the other way round. Key slots are walked by every lit pixel. Unset or false: key first. ScriptModule sets it from graphics.clusteredLamps (and KHY_CLUSTERED_LAMPS); never on the GL tier (no clusters).
