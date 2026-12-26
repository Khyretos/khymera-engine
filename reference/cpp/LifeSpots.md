# khy/LifeSpots.h

Where a town's people sit, sleep and work inside, taken from the furniture itself (row 31 step 2): a chair, a bed or a counter carries its spots in its interactions entry (the game's interactions.json, khy/Interactions.h; the editor's Interactions view draws and moves them), so they work wherever it is placed, by the editor, a scene or a prefab, with no code knowing the room.

- `struct LifeThing`: One placed thing: its asset (a pack model "Pack/Name", "prefab:<name>"), its copy's key for own tags ("" none), its world matrix, and the height of its lowest point in its own space (ModelData::boundsMin.y; where its floor is).
- `struct LifeSpot`: A spot a thing gives, and what it is for.
- `enum class Use`: What the spot is for.
- `const char* lifeSpotUseName(LifeSpot::Use use)`: The use's name ("seat", "bed", "post", "browse").
- `std::vector<LifeSpot> lifeSpots(const interact::Table& table, const std::vector<LifeThing>& things)`: Every spot the things carry, in their order (a thing's shapes in its entry's order). Things with no entry give none.
- `struct LifeRoom`: A place's inside, for giveLifeSpots: a box round its middle, turned `yaw` radians about +y (as glm::rotate: its +z goes to (sin yaw, cos yaw)), half sizes along its own x, y, z.
- `int lifeRoomOf(const std::vector<LifeRoom>& rooms, const glm::vec3& at)`: Which room a point is in: the first that holds it, -1 none.
- `int giveLifeSpots(std::vector<LifePlace>& places, const std::vector<LifeRoom>& rooms, const std::vector<LifeSpot>& spots, const std::vector<int>& townIndex)`: Gives each place the spots in its room (rooms[p] is places[p]'s inside; fewer rooms than places: the rest get none): beds to `beds`, seats and browse spots to `seats`, the first post as `post`, and `interior` set on a place that got a bed, a seat or a post. `townIndex[i]` is spots[i]'s index in the town (CrowdTown's spot list) once added there; a spot whose index is below 0 is left out. What the places had before is kept; a spot in no room is given to nobody. Returns how many spots were given.
