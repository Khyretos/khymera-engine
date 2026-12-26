# khy/DrawGroups.h

Draw groups kept between frames (docs/OPTIMIZATION.md #56). ModelModule draws copies of one model with one texture and overlay setting as one instanced draw. It used to sort every instance into a fresh std::map of groups for the camera and again for every shadow cascade, every frame: 10 ms a frame at 30,000 objects (a shooter map), 28 ms at 100,000 (an MMO zone). The groups only change when an instance is added, removed or re-textured, so they are kept here and each pass only walks them.

- `struct DrawGroupKey`: What makes copies draw together: the model, texture and flags.
- `struct DrawSlot`: Where an object sits: its group and its place in that group's list.
- `class DrawGroups`: Keeps copies grouped between frames so they draw in few calls.
- `struct Group`: One group: its key and its members.
- `void insert(T* item, const DrawGroupKey& key, const glm::vec3& lo, const glm::vec3& hi, uint8_t flags = 0)`: Adds `item` (its address must stay the same until erase) under `key`.
- `void setFlags(T* item, uint8_t flags)`: Sets the flags of an item.
- `void setBounds(T* item, const glm::vec3& lo, const glm::vec3& hi)`: It moved: its new world bounds.
- `void erase(T* item)`: Takes `item` out of its group (nothing when it is in none). The last member takes its place. An emptied group stays, for the next copy.
- `void rekey(T* item, const DrawGroupKey& key)`: Its key changed (a new texture override, the overlay turned off).
- `bool dropEmpty(Drop&& drop)`: Drops the empty groups `drop(group)` picks (a model unloaded: no group may name it any more), renumbering the rest and their members' slots. Groups keep their order. True when any went.
- `void clear()`: Empties all groups.
- `const std::vector<Group>& groups() const`: The groups.
- `void collect(int lods, InBounds&& inBounds, Accept&& accept, LodOf&& lodOf, Emit&& emit, std::vector<std::vector<T*>>& scratch) const`: Every group's members that pass `inBounds(lo, hi, flags)` and that `accept` then takes, split by level of detail (`lodOf`, 0 to lods - 1): emit(key, lod, list) for each list of 2 or more. `scratch` is reused between calls so nothing is allocated once it has grown. Groups come in the order their first member was added.
