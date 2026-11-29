#pragma once

#include "khy/Timeline.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

// The walk out of a lobby into the match (Kees 2026-11-29: "when you start the match, they would just walk out the
// door like into the light and be like 'Yeah, let's go'"; Kreative Destruction: get up, stretch, "let's get back to
// work"). Not a mechanism of its own: it writes an ordinary Timeline (docs/TIMELINE.md) that the game plays, binds
// and can open in the editor's Timeline panel, like any cutscene. Each actor gets, staggered:
//   clips   getUp (if named), stretch (if named), cheer (if named), then walk looping to the end
//   tracks  "<name>.position" (vec3): from its spot along `via` to the door and `beyond` metres out of it
//           "<name>.yaw" (scalar, degrees, 0 = +z): turning to each leg in 0.3 s
//   events  "line" (data = the line) once the first actor has stretched, "light" as the first one reaches
//           the door, "out" at the end
// Nothing in it is game-specific: the door, the way there, the clip names and the line are the game's.
struct WalkOutSpec {
    // One character: its target name in the timeline, where it starts and which way it faces then.
    struct Actor {
        std::string name;
        glm::vec3 from{ 0.0f };
        float yaw = 0.0f; // degrees, 0 = facing +z
    };
    std::vector<Actor> actors;
    std::vector<glm::vec3> via;   // points every actor walks through on the way (round a table, down an aisle)
    glm::vec3 door{ 0.0f };       // the doorway
    bool heights = false;         // true: `via` and `door` keep their own heights (down stairs or a ladder); false: each actor stays at its own height
    glm::vec3 out{ 0.0f, 0.0f, 1.0f }; // which way is out through the door
    std::string getUp, stretch, cheer, walk; // clip names; an empty one is left out (walk: a loop)
    float getUpSeconds = 1.2f, stretchSeconds = 1.6f, cheerSeconds = 1.0f;
    float speed = 1.4f;   // walking, metres a second
    float stagger = 0.5f; // each next actor starts this much later
    float beyond = 3.0f;  // how far out of the door they walk before it ends
    std::string line;     // what they say ("Yeah, let's go!"): the "line" event's data
};

// The walk out as a timeline (plays once). Empty when there are no actors.
Timeline walkOutTimeline(const WalkOutSpec& spec);

} // namespace khy
