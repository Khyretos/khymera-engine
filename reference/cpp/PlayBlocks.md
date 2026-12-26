# khy/PlayBlocks.h

Credit: original (no outside source): the Simple mode palette and the bat, from Kees's play-to-make design (docs/PLAY_TO_MAKE.md); pure logic with no outside technique.

- `enum class PlayBlockKind : uint8_t`: What a block is: a character, a prop, a tool or an animal.
- `struct PlayBlock`: One block of Simple mode: its id, label, kind and the assets it can use.
- `bool playBlocksFromText(const std::string& text, std::vector<PlayBlock>& out, std::string* error = nullptr)`: kind is "character", "prop" (the default), "tool" or "animal"; "random" picks one of the assets each time; "scale" and "species" as above. A single block may also be the whole file (no "blocks" list). False with `error` (and `out` untouched) when anything is wrong: a missing id or label, an unknown kind, no assets, a recipe that isn't a graph.
- `std::string playBlocksToJson(const std::vector<PlayBlock>& blocks)`: The blocks as {"blocks": [...]} JSON, pretty; defaults (scale 1, not random...) left out.
- `void mergePlayBlocks(std::vector<PlayBlock>& into, const std::vector<PlayBlock>& more)`: Adds `more` to `into`: a block with an id already there replaces it (a game's own "ball"), new ones go at the end in their order.
- `const char* playBlockKindName(PlayBlockKind kind)`: "character", "tool", "animal" or "prop"
- `std::vector<PlayBlock> defaultPlayBlocks()`: The Simple palette: a person, a bat, a crate, a barrel, a ball, a cone, a door (tap it: it opens, tap again: it shuts; playBlockRecipe), and farm animals (a sheep, a cow, a pig, a horse: Quaternius' CC0 Farm Animals). Asset names are from the Synty packs the project uses (POLYGON City Characters / Fantasy Characters, POLYGON Prototype); anyone without them simply doesn't see those blocks (see availableAssets).
- `struct DoorSwing`: A door swinging on its hinge (the "door" block, play.open / play.close). The hinge is the vertical edge at one end of the door's width (the wider of its model x and z), in the middle of its thickness, so it works whatever the model's own pivot is. Positive angles open it away from +z (the side the model faces) for a door that is wide along x.
- `[[nodiscard]] bool open() const`: True when the door is open.
- `void setOpen(bool open)`: Opens or closes the door.
- `bool update(float dt)`: Moves toward the target; true while it is moving.
- `glm::mat4 doorHingeTransform(const glm::vec3& boundsMin, const glm::vec3& boundsMax, float angleDegrees)`: The model-space turn about the hinge for `angleDegrees`, given the door's model bounds. Identity at 0.
- `std::vector<std::string> availableAssets(const PlayBlock& block, const std::function<bool(const std::string&)>& exists)`: The block's assets that `exists` says are on disk, in the block's order.
- `std::string chooseAsset(const PlayBlock& block, const std::vector<std::string>& available, uint32_t pick)`: Which asset a block uses this time: the first available one, or (for randomAsset blocks) available[pick % size]. Empty if none is available.
- `float yawToFace(const glm::vec3& position, const glm::vec3& viewer)`: Yaw (degrees, about +Y, the engine's placement convention: a model's +Z ends up pointing at (sin yaw, 0, cos yaw)) that turns something at `position` to face `viewer`. 0 if they're on top of each other.
- `struct LongAxis`: A long, thin model (a bat) described along its length: `axis` is a unit vector in model space from the handle to the thick end, `handle` the handle's end point. Found from the vertices: the longest bounds axis, oriented so the end with the wider cross-section is the far one.
- `LongAxis findLongAxis(const std::vector<glm::vec3>& points)`: Finds the long axis of a set of points.
- `struct PadPointerSettings`: A controller as a pointer (Simple mode on a gamepad): the left stick moves a cursor, so every drag-and-click in the palette and the world works the same as with a mouse or a finger.
- `glm::vec2 padPointerStep(const glm::vec2& stick, float dt, float screenHeight, const PadPointerSettings& settings = {})`: How far the cursor moves this frame for a stick deflection (-1..1 per axis). `screenHeight` scales the speed so it takes the same time to cross any screen.
- `int stepPaletteCell(const std::vector<glm::vec2>& centers, const glm::vec2& cursor, int direction)`: The palette cell to jump to from `cursor` with the shoulder buttons: `direction` +1 = the next cell to the right, -1 = to the left, wrapping around. `centers` in left-to-right order. -1 if there are none.
- `struct SwingSettings`: A horizontal bat swing, right-handed: the bat sweeps from the swinger's left, through straight ahead, to the right, around `pivot` (the swinger's shoulder). Angle 0 = straight ahead along `forward`.
- `class BatSwing`: A bat swing: where to stand, how the swing turns, and what it hits.
- `glm::vec3 pivotFor(const glm::vec3& target, const glm::vec3& forward) const`: Where to stand so the sweet spot (80% of the reach, angle 0) passes through `target`, swinging toward `forward` (only its XZ part counts).
- `[[nodiscard]] bool start(const glm::vec3& pivot, const glm::vec3& forward)`: Starts a swing; false (and nothing changes) if one is still going.
- `bool update(float dt)`: Advances time. Returns true while the bat is out (swing + hold).
- `bool active() const`: True while swinging.
- `bool hitting() const`: True during the part of the swing that can hit.
- `float angleDegrees() const`: The swing's angle, in degrees.
- `const glm::vec3& pivot() const`: The point the bat turns around.
- `glm::vec3 direction(float degrees) const`: Unit, horizontal: from the pivot along the bat, at `degrees`.
- `glm::vec3 direction() const`: at the bat's angle now
- `struct Hit`: What the bat hit between the previous update and this one: its path (the segment from the hands to the tip, swept through the angles in between) against a box. `push` is the velocity to give what was hit: along the swing, a little away from the swinger, and up.
- `Hit sweep(const glm::vec3& boxMin, const glm::vec3& boxMax) const`: Checks the bat against a box; returns what it hit.
- `const SwingSettings& settings() const`: The swing settings.
