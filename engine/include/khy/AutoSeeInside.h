#pragma once
// Walls off by themselves while the camera follows someone inside (row 31): a game says each frame whether the camera
// follows someone and whether they are inside a building; this says whether its see-inside (walls, ceilings, roofs off:
// the crowd demo's "Walls off", the editor's cut-away, ScriptModule::setBreakableCut) should be on. It goes on once they
// have been inside for enterSeconds and off once they have been out for leaveSeconds (a step through a doorway
// doesn't flicker the house). What the player chose stays theirs: switched on by hand, the walls stay off after they
// come out (it was not this that turned them off); walls put back by hand while it has them off stay until the one
// followed is out again.
//
//   khy::AutoSeeInside autoWalls;
//   const khy::AutoSeeInside::Change c = autoWalls.update(following, inside, wallsOff, dt);
//   if (c.changed) { wallsOff = c.on; applyWalls(); }
#include <cstdint>

namespace khy {

// Takes a house's walls off by itself while the camera follows someone inside it, and puts them back after.
class AutoSeeInside {
public:
    float enterSeconds = 0.3f; // inside this long: walls off
    float leaveSeconds = 0.8f; // out (or no longer followed) this long: walls back as the player had them
    bool enabled = true;       // false: never changes anything (KHY_OPTION_*=off in a game)

    // What update decided: whether the see-inside should change now, and to what.
    struct Change {
        bool changed = false;
        bool on = false;
    };
    // `following`: the camera follows someone; `inside`: they are inside a building now; `now`: whether the
    // see-inside is on now (the panel's switch, which the player may have flipped). Call once a frame.
    Change update(bool following, bool inside, bool now, float dt);
    // Whether this turned the see-inside on and will turn it back.
    bool active() const { return m_active; }
    // Forgets everything (the camera went elsewhere and the game put the walls back itself).
    void reset();

private:
    float m_in = 0.0f, m_out = 0.0f; // s inside / out, in a row
    bool m_active = false;           // it is on because of us
    bool m_held = false;             // the player undid it while inside: hands off until they are out
};

} // namespace khy
