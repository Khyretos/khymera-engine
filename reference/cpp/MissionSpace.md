# khy/MissionSpace.h

A mission in a space (task 213b, docs/DEPENDENCY_GRAPHS.md "Mission in a space"): the second half of Dormans 2010 ("Adventures in Level Design: Generating Missions and Spaces for Action Adventure Games"): the mission graph made by khy/MissionGrammar.h is laid out as rooms on a grid, written anew.

- `struct Room`: One room: where it is on the grid, which mission steps are in it and which locks lie between it and the entrance.
- `struct Door`: A door between two rooms (rooms side by side): locked by a lock node, or open; loop true when it only closes a loop.
- `struct SpaceFinding`: One thing the space is checked for.
- `struct SpaceOptions`: What to make.
- `struct Space`: The space.
- `int roomOf(const std::string& nodeId) const`: Room of a mission node (-1 for a lock, which is a door).
- `std::string ascii() const`: A picture: rooms as numbers on the grid, '-' and '|' for open doors, '=' and '!' for locked ones.
- `nlohmann::json toJson() const`: 
- `Space mapMission(const Mission& mission, const SpaceOptions& options = {})`: Lays a mission (one that passed dep::check) out as rooms. `ok` only when every finding passes.
