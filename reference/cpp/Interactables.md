# khy/Interactables.h

Things the player can use in the world, and which one they would use now (task 208, docs/INTERACTION.md). One list for every game: a lantern to pick up, a brazier to light, a chair to sit on or carry, a car to drive, a script's start button. Walking up to one picks it (the focus): the game outlines it in white and shows "E Pick up the lantern" low in the middle of the screen; a thing with several actions shows them as a short list the wheel or the d-pad moves through. Pressing the action's button raises an event the thing's owner answers (khy::InteractionModule calls it back).

- `struct InteractAction`: One thing a player can do to an object: its id, label and keys.
- `struct Interactable`: Something to use in the world: its place, size, owner and actions.
- `std::function<void(const Interactable&, const InteractAction&)> onAction`: The owner's answer to a press: (this thing, the action's id).
- `glm::vec3 worldCenter() const`: The middle of it in the world.
- `int enabledActions() const`: How many of its actions are on.
- `std::vector<InteractAction> actionsForTags(const std::vector<std::string>& tags)`: What the actions are for an asset's tags (interactions.json, khy/Interactions.h): sittable -> Sit, pickup / inventory -> Pick up, openable -> Open, climbable -> Climb, lightable -> Light, usable / interactable -> Use, readable -> Read, drivable -> Drive, talkable -> Talk, garbage -> Pick up. In that order, each once; a tag with no verb adds nothing.
- `std::string actionText(const InteractAction& action, const std::string& name)`: "Pick up" + "lantern" -> "Pick up the lantern"; a label of more than the verb ("Light the brazier") or no name stays as it is.
- `class Interactables`: Chooses which thing the player would use now.
- `struct Player`: The player: where they are and which way they face.
- `struct Tuning`: How the choice is weighed: distance, facing and more.
- `int add(Interactable thing)`: Kept things (a script's, a game's fixed ones). Returns the id (never 0).
- `bool remove(int id)`: false: no kept thing with that id (one in focus loses it)
- `std::vector<uint64_t> releaseAll(const std::string& owner)`: their `user` handles, to let go
- `void clear()`: every kept thing and offer, and the focus
- `Interactable* find(int id)`: a kept thing or an offer; nullptr for none (or 0)
- `const Interactable* find(int id) const`: the same, read-only
- `const std::vector<Interactable>& all() const`: the kept things
- `size_t count(const std::string& owner) const`: kept things of that owner
- `int offer(const std::string& key, Interactable thing)`: Offers: things a game finds itself each frame (khy_demo's items on the ground, which move). An offer with the same owner and key replaces the last one; offers older than one frame go (age()).
- `void age()`: once a frame, after the focus: offers made before this frame's are dropped
- `const std::vector<Interactable>& offers() const`: this frame's offers
- `int updateFocus(const Player& player)`: The thing in focus for `player` (0 = none), and the action chosen in its list. Call once a frame.
- `int focus() const`: the id in focus (0: none)
- `const Interactable* focused() const`: the thing in focus, or nullptr
- `int selected() const`: index of the chosen action in its list
- `const InteractAction* chosen() const`: that action, or nullptr when there is none or it is disabled
- `void scroll(int step)`: Move the choice through the enabled actions, wrapping (+1 next, -1 back).
- `void setTuning(const Tuning& t)`: how the focus is chosen from now on
- `const Tuning& tuning() const`: the tuning in use
- `float score(const Interactable& thing, const Player& player) const`: How good a thing is for the player: lower is better; < 0 out of reach. The distance is sideways to the box (0 inside it).
- `std::vector<glm::vec2> outlineHull(const glm::mat4& viewProj, const glm::vec2& viewport, const glm::mat4& world, const glm::vec3& center, const glm::vec3& half, float pad = 0.0f)`: The outline: the box's eight corners through `viewProj` (engineProjection times the view, Vulkan's flipped Y) onto a `viewport` of pixels, and the convex hull round them, in order. Empty when a corner is behind the camera (the thing is around the camera: no outline then).
