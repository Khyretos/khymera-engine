# khy/Door.h

Doors you open on purpose (task 210, docs/DUNGEON_RULES.md "Doors"). Kees, 2026-11-15: "the hand needs to reach for the door ... you hold the door, and then with the other stick, you open it or pull it to open it. And those need to be deliberate actions ... check if a door is locked or not ... you need to actually feel out the door, and if the door doesn't budge, you need to understand that it's locked ... a little speech bubble that says, oh, door is locked, we probably need a key. And some doors should be able to be kicked in ... a rusty door, maybe we can force it ... run towards the door and bash it to open it ... if you bash it or break it, the enemies would be alerted".

- `enum class Lock : unsigned char`: How a door is locked: not, with a key, rusty or barred.
- `const char* toString(Lock lock)`: The lock's name.
- `[[nodiscard]] bool parseLock(const std::string& name, Lock& out)`: Finds a lock from its name; false when unknown.
- `struct Door`: A door: its hinge, size, angle and lock.
- `struct Input`: What the player does to the door: hold, push or pull.
- `struct Feedback`: What the player's body should do: reach for the handle and where.
- `struct Settings`: How a door moves: reach, swing speed and more.
- `glm::vec3 handleAt(const Door& d)`: The handle's position (closed door, rotated by angle), and the door's middle.
- `glm::vec3 middleAt(const Door& d)`: halfway along the turned leaf, at handle height
- `bool onPushSide(const Door& d, const glm::vec3& p)`: Which side of the closed door `p` stands on: true = the push side.
- `Feedback step(Door& d, const Input& in, float dt, const Settings& s = {})`: One step: what the player does to the door this frame.
- `const char* lockedText()`: The bubbles (plain words; a game may translate them). "Locked. We need a key."
- `const char* rustyText()`: "Rusty door. Maybe we can force it."
- `const char* barredText()`: "Barred from the other side."
- `const char* unlockText()`: "The key fits."
