# khy/HoldInHand.h

HoldInHand: how a body holds a thing in one hand as the editor set it for that thing (khy/Interactions.h Entry "still" and "hold_pose", Animation Studio > Hold in hand), the same in every game (Kees 2026-11-30: "can I edit or adjust any animation with this tool in any game we make?").

- `class HoldInHand`: One body's hold of one thing: its still bones, its arm pose and the eased state between frames.
- `void set(const ModelData& rig, const interact::Entry* entry, int side)`: What the thing asks for (an entry without "still" and "hold_pose", or null: nothing). `side`: 0 left, 1 right hand. Keeps the eased state when the same thing is set again.
- `void clear()`: Nothing held any more: the next set() starts afresh.
- `void follow(std::function<const interact::Entry*()> source)`: Where to read the thing's entry again while it is held (the game's interactions table, by its model): the editor saving "still" or "hold_pose" then shows in the running game at once, not after taking the thing again. Read a few times a second in apply(); empty: never (only what set() gave).
- `bool active() const`: Something to do: still bones or a hold pose.
- `const std::vector<std::string>& still() const`: The bones kept in the standing pose while the holder moves.
- `const std::map<std::string, glm::vec3>& pose() const`: The arm pose for the held thing, by bone name.
- `float apply(const ModelData& rig, Pose& pose, float dt, bool moving, bool allowed, const std::function<float(const Pose&)>& inBody = {})`: Laid over `pose` (local, after the game's hold). `moving`: walking or running (the still bones then keep the standing pose). `allowed`: false while the game moves the arm itself (a strike, a lowering, a pinned tool): the still bones let go. `inBody(trial)`: how deep the held thing is in the body for a trial pose (m); null skips the swing out. Returns the still bones' weight now (0..1).
- `float swing() const`: degrees the arm is swung out now
