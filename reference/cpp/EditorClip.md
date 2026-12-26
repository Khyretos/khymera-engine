# khy/EditorClip.h

EditorClip: the editor's clip viewer without the drawing (docs/EDITOR.md "The clip viewer"). Which clips a game uses (its scripts and source name them), a clip's pose as model-space bones, mirrored, and which bone a click is on. No ImGui here: tests/test_editor_clip.cpp.

- `struct ClipUse`: A place a game names a clip: a string in its source that the game's clip lookup (AnimPlayer::findClip: the name, the name after "|", any case, then a part of it) turns into that clip.
- `std::vector<std::vector<ClipUse>> findClipUses(const std::vector<std::string>& clipNames, const std::vector<std::filesystem::path>& files)`: For each clip of `clipNames`, where `files` name it. Only quoted strings count ("Walk_Loop", 'Jump_Start'), and only ones of 3 or more characters.
- `int clipNamed(const std::vector<std::string>& clipNames, const std::string& name)`: Which clip a game asking for `name` gets (as AnimPlayer::findClip), -1 for none.
- `std::vector<std::filesystem::path> gameSourceFiles(const std::vector<std::filesystem::path>& folders, size_t limit = 4000)`: The game's own files to look in: scripts (.lua), C++ (.cpp, .h, .hpp) and data (.json) under `folders`, skipping build output and hidden folders; at most `limit` files, each under 2 MB.
- `std::vector<glm::mat4> modelSpaceBones(const ModelData& rig, const std::vector<glm::mat4>& locals)`: Model-space transform of each bone from its local one (parents first).
- `class PoseMirror`: A pose played on the other side (khy/AnimRig.h mirrorAnimation, one pose at a time).
- `bool valid() const`: True when the mirror is set up.
- `void apply(const ModelData& rig, std::vector<glm::mat4>& locals) const`: `locals` (each bone's local transform) mirrored in place.
- `int nearestJoint(const std::vector<glm::vec2>& joints, glm::vec2 at, float radius)`: The joint nearest `at` among `joints` (screen positions; NaN = not on screen) within `radius` pixels, else -1.
- `struct BoneLine`: Bone rotation (Kees 2026-11-28: one tool for any skeleton, any bone): each bone drawn as a line from its joint to its tip, grabbed at its middle (turn it about its joint) or at its tip (drag the tip: it turns about its joint to point there). The tip is the child joint that carries on the way the bone points (the spine's next bone, not a shoulder), else, for a bone with no children (a head, a finger's end), a little further the way its parent pointed at rest, turned with the bone itself (so it follows a turn).
- `std::vector<BoneLine> boneLines(const ModelData& rig, const std::vector<glm::mat4>& bones)`: One line per bone of `rig` from `bones` (each bone's transform, in any one space), bones with no length left out.
- `bool boneLineOf(const ModelData& rig, const std::vector<glm::mat4>& bones, int bone, BoneLine& out)`: The one for `bone`; false when it has none.
- `struct BoneHandleHit`: Which handle is nearest `at` within `radius` pixels: index into `lines` and whether it is the tip (else the middle). `mids`/`tips` are the lines' screen positions (NaN = not on screen). -1 for none.
- `BoneHandleHit nearestBoneHandle(const std::vector<glm::vec2>& mids, const std::vector<glm::vec2>& tips, glm::vec2 at, float radius)`: The nearest handle to `at`, as above.
- `glm::quat shortestTurn(const glm::vec3& from, const glm::vec3& to)`: The shortest turn taking the way `from` to the way `to` (identity for no length, or straight back).
- `std::string clipShortName(const std::string& clip)`: "Armature|Walk_Loop" -> "Walk_Loop".
