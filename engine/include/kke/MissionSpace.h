#pragma once

// A mission in a space (task 213b, docs/DEPENDENCY_GRAPHS.md "Mission in a space"): the second half of
// Dormans 2010 ("Adventures in Level Design: Generating Missions and Spaces for Action Adventure Games"):
// the mission graph made by kke/MissionGrammar.h is laid out as rooms on a grid, written anew.
//
//   mission::Space s = mission::mapMission(m, {.seed = 7});   // m passed dep::check
//   std::cout << s.ascii();                                    // a picture of the rooms and doors
//
// How it goes, in the order of play (the dep report's order):
//   - a step becomes a room next to the room of the step it follows, in the free cell with the fewest
//     neighbours already used (so the dungeon spreads instead of curling up). Keys, items and the goal
//     sit in the room of the step they follow; a lock is not a room but a door on the way into the room
//     behind it. The start is the entrance.
//   - tight edges (kke/MissionGrammar.h): the child stands behind its parent. A room holding a key behind
//     its test is a dead end nothing else is built from, so the key is never on the way past.
//   - loose steps may go anywhere next to their parent.
//   - then loops are reconnected: two rooms side by side that are not joined yet are joined (a door
//     with no lock) when both lie in the same part of the dungeon (the same locks to cross from the
//     entrance), neither is a sealed dead end, and a coin flip says so (`loops`). So a loop never skips a
//     locked door, and the way back is short.
//   - the space is closed before the boss: the boss room has one door and no loop ever touches it.
// The result is checked in the space itself: every room reachable with the keys picked up on the way
// (a lock opens when its key's room was reached), the boss reachable, the boss room closed, each key
// room a dead end where the mission said tight, every lock's key reachable without crossing that lock.
// When a check fails the next seed is tried. Pure CPU, no GPU, no window.

#include "kke/MissionGrammar.h"

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

namespace kke::dep::mission {

// One room: where it is on the grid, which mission steps are in it and which locks lie between it and the entrance.
struct Room {
    int x = 0, y = 0;
    std::vector<std::string> nodes; // dep node ids (a key, an item or the goal share the room of the step before)
    std::vector<std::string> locks; // lock node ids to cross from the entrance by the way it was built
    bool sealed = false;            // a dead end: nothing joins it but its door in (a key behind its test, the boss)
};

// A door between two rooms (rooms side by side): locked by a lock node, or open; loop true when it only closes a loop.
struct Door {
    int a = 0, b = 0;
    std::string lock;               // the lock node's id, "" for an open door
    bool loop = false;
    bool oneWay = false;            // only from a to b (task 172): a loop door that drops back towards the entrance, never a way forward
};

// One thing the space is checked for.
struct SpaceFinding {
    std::string rule;               // "reachable", "boss-reachable", "boss-closed", "key-dead-end", "key-before-lock"
    bool ok = true;
    std::string why;
};

// What to make.
struct SpaceOptions {
    uint64_t seed = 1;
    float loops = 0.5f;             // chance each possible loop is joined
    int minLoops = 0;               // loops (doors that only close a loop) the space must have: the builder crowds rooms and joins more, and the check asks for them
    float oneWays = 0.0f;           // chance each loop door is one-way, from the deeper room back to the shallower (0-1; the main ways never are)
    int tries = 200;                // seeds tried before giving up
};

// The space.
struct Space {
    bool ok = false;
    std::vector<Room> rooms;        // rooms[0] is the entrance
    std::vector<Door> doors;
    int boss = -1;                  // the room of the goal
    // How straight the dungeon is (task 172, after Metazelda): the rooms on the shortest way from the entrance to the boss divided by all rooms.
    // 1 is a corridor of rooms; low is a maze of side rooms.
    float linearity = 0.0f;
    int shortestWay = 0;            // rooms on that shortest way, entrance and boss included
    std::vector<SpaceFinding> findings;
    int attempts = 0;
    std::string error;

    // Room of a mission node (-1 for a lock, which is a door).
    int roomOf(const std::string& nodeId) const;
    // A picture: rooms as numbers on the grid, '-' and '|' for open doors, '=' and '!' for locked ones.
    std::string ascii() const;
    nlohmann::json toJson() const;
};

// Lays a mission (one that passed dep::check) out as rooms. `ok` only when every finding passes.
Space mapMission(const Mission& mission, const SpaceOptions& options = {});

} // namespace kke::dep::mission
