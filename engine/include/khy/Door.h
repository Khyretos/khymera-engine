#pragma once

// Doors you open on purpose (task 210, docs/DUNGEON_RULES.md "Doors"). Kees, 2026-11-15: "the hand
// needs to reach for the door ... you hold the door, and then with the other stick, you open it or
// pull it to open it. And those need to be deliberate actions ... check if a door is locked or not ...
// you need to actually feel out the door, and if the door doesn't budge, you need to understand that
// it's locked ... a little speech bubble that says, oh, door is locked, we probably need a key. And
// some doors should be able to be kicked in ... a rusty door, maybe we can force it ... run towards
// the door and bash it to open it ... if you bash it or break it, the enemies would be alerted".
//
// One door is a hinge, a width and a swing side: it opens away from its push side (the side its yaw
// faces from) and towards you from the other (you pull). The player holds it (interact, held: the
// hand goes to the handle, Feedback::hand) and moves the stick: forward pushes, back pulls. A door
// only moves the way it swings; the wrong way it sits against its frame. A locked door (no key)
// budges a degree or two and rattles, and after a moment of trying says so. A rusty one is stuck the
// same way but says it could be forced: run into it from its push side and it bursts open, loudly
// (Feedback::noise, for khy/Hearing.h). A barred door only opens from the other side (the guard's).
// Pure logic: the game turns the door's model to `angle` and drops its collider when `passable`.

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy::door {

// How a door is locked: not, with a key, rusty or barred.
enum class Lock : unsigned char { None, Key, Rusty, Barred };
// The lock's name.
const char* toString(Lock lock);
// Finds a lock from its name; false when unknown.
[[nodiscard]] bool parseLock(const std::string& name, Lock& out);

// A door: its hinge, size, angle and lock.
struct Door {
    glm::vec3 hinge{ 0.0f };  // the hinge's foot
    float yaw = 0.0f;         // degrees: the closed door's push direction (0 = +z, 90 = +x)
    float width = 1.2f;       // hinge to handle, metres
    float handle = 1.0f;      // the handle's height, metres
    float maxAngle = 100.0f;  // fully open
    Lock lock = Lock::None;
    int level = 0;            // Key: the key level that opens it
    // The state.
    float angle = 0.0f;       // 0 closed .. maxAngle open (away from the push side)
    float speed = 0.0f;       // degrees per second
    bool unlocked = false;    // a key opened its lock (it stays open)
    bool broken = false;      // bashed in
    float trying = 0.0f;      // seconds spent on a door that won't move (locked, rusty, barred)
    float said = 1e9f;        // seconds since its bubble last showed
};

// What the player does to the door: hold, push or pull.
struct Input {
    bool hold = false;            // interact held
    float stick = 0.0f;           // -1 back (pull) .. +1 forward (push), the move stick along the facing
    glm::vec3 player{ 0.0f };     // feet
    glm::vec3 velocity{ 0.0f };   // m/s
    std::vector<int> keys;        // the key levels carried
    bool fromOtherSide = false;   // a guard on the inside (opens a barred door)
};

// What the player's body should do: reach for the handle and where.
struct Feedback {
    bool reach = false;           // in reach and held: the hand goes out to `hand`
    glm::vec3 hand{ 0.0f };       // the handle on the player's side
    bool pushSide = true;         // the player stands on the push side
    bool budge = false;           // it rattles but won't open (locked, rusty, barred)
    std::string say;              // a bubble to show now ("" none)
    float noise = 0.0f;           // dB at 1 m made this step (0 none): a creak, a rattle, a bash
    bool bashed = false;          // burst open this step
    bool unlockedNow = false;     // a key just opened it
    bool passable = false;        // open enough to walk through
};

// How a door moves: reach, swing speed and more.
struct Settings {
    float reach = 1.3f;           // metres from the handle the hand gets there
    float swing = 110.0f;         // degrees a second at full stick
    float bashSpeed = 3.0f;       // m/s running into it bursts a rusty (or plain) door (a run is about 3.6, a walk 1.5)
    float bashReach = 0.9f;       // metres from the door's middle
    float sayAfter = 0.5f;        // seconds of trying before the bubble
    float sayAgain = 4.0f;        // seconds before the same bubble again
    float passableAngle = 60.0f;
};

// The handle's position (closed door, rotated by angle), and the door's middle.
glm::vec3 handleAt(const Door& d);
glm::vec3 middleAt(const Door& d); // halfway along the turned leaf, at handle height
// Which side of the closed door `p` stands on: true = the push side.
bool onPushSide(const Door& d, const glm::vec3& p);

// One step: what the player does to the door this frame.
Feedback step(Door& d, const Input& in, float dt, const Settings& s = {});

// The bubbles (plain words; a game may translate them).
const char* lockedText();  // "Locked. We need a key."
const char* rustyText();   // "Rusty door. Maybe we can force it."
const char* barredText();  // "Barred from the other side."
const char* unlockText();  // "The key fits."

} // namespace khy::door
