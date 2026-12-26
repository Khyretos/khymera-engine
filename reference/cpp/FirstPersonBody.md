# khy/FirstPersonBody.h

Full-body first person (Kees 2026-11-24): the camera sits at the eyes of the drawn body, the way third-person games do their first-person view. Looking down shows your own chest, legs and feet, and a held tool, not only floating arms. Two tricks make it work: The head folds away. The head bone and every bone under it (jaw, eyes, hair) are squeezed into the top of the neck before skinning, so the view is not filled by the inside of your own head. Only the drawn copy changes; physics, hitboxes and the animation itself keep the head. A gimbal for the eyes. The camera follows the head, but its height is smoothed against the bob of each step and its turn comes from the player's look (yaw and pitch), never from the head's own sway, so the view stays steady while the body walks, swings and leans. Looking down, the eyes lean out over the chest (the head does in real life too): little down to about -55 degrees, so the forward foot stays at the view's lower edge, then more, so at -70 to -90 the legs and both feet show past the belly. The camera never ends up inside the body (task 229b, measured on the mannequin: tests/test_first_person_body.cpp).

- `class FirstPersonBody`: The eyes of a drawn body and its folded head, for a full-body first-person camera.
- `struct Settings`: Where the eyes sit and how steady they are.
- `static std::vector<SettingRef> settingRefs(Settings& s, const std::string& prefix = "")`: G876: every field of `s` by name with `prefix` in front ("firstPerson." in a game's player_tuning.json; khy/SettingRefs.h).
- `[[nodiscard]] bool attach(const ModelData& model)`: Finds the head bone: a bone named "head" in any case, also after a prefix ("mixamorig:Head", "DEF-head"), not "headtop" or "head_end". False when the model has none (the camera then stays at the feet plus eye height).
- `[[nodiscard]] bool attached() const`: attach found a head
- `int headBone() const`: the head bone's index (-1: none)
- `const std::vector<int>& foldedBones() const`: Bones folded with the head: the head and everything under it.
- `int neckBone() const`: The neck bone found by attach() (-1: none) and, with Settings::foldNeck, the bones folded into its base.
- `const std::vector<int>& foldedNeckBones() const`: see neckBone
- `void modify(std::vector<glm::mat4>& modelSpaceBones, bool fold)`: In a ModelModule pose modifier, with the frame's model-space bones: remembers where the head is, then, when `fold` is true, squeezes the head and its children into the head joint.
- `glm::vec3 eye(const glm::mat4& model, const glm::vec3& feet, float yawDegrees, float pitchDegrees, float dt)`: The eyes in the world for this frame: `model` is the drawn copy's transform, `feet` the character's feet where they are drawn, yaw and pitch the camera's (degrees, yaw 0 looks along -Z as khy::CameraRig). The head comes from the last modify(), kept relative to the feet so a frame-old head still moves with the body.
- `void reset()`: Forgets the smoothing (after a teleport).
