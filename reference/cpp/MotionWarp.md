# khy/MotionWarp.h

Credit: idea only (a product feature, no code taken): Unreal Engine's Motion Warping and its Game Animation Sample (Epic Games). The bend curves' slopes (MotionWarp.cpp monotoneSlopes): Fritsch and Carlson 1980, "Monotone Piecewise Cubic Interpolation", with the harmonic-mean slopes of Fritsch and Butland 1984; learned from, written anew.

- `enum WarpAxis : uint8_t`: Which axes a target pins (the others keep the clip's movement).
- `struct WarpWindow`: One window. `target` names what it ends on: the vault uses "frontLedge" (hands land on the near edge), "backLedge" (the body is past the far edge), "backFloor" (feet land).
- `enum WarpLimb : uint8_t`: A hand or foot holding on to something through part of a clip (the edge, the floor it left, the top it lands on). `offset`: where it is from the body (the clip's frame) when the contact starts.
- `struct WarpContact`: One such hold: which limb (WarpLimb), when, and where from the body.
- `struct WarpTrack`: A clip's path for warping: where the body (the feet, following the pelvis) is through the clip, in the clip's own frame (x right, y up, z forward, metres from frame 0), and its windows. Plain data the editor can load, show on a timeline and save.
- `float duration() const`: How long the track lasts.
- `glm::vec3 at(float time) const`: Linear between samples, clamped.
- `const WarpWindow* window(const std::string& target) const`: the window aimed at `target`, or null
- `const WarpContact* contactAt(uint8_t limb, float time) const`: The first contact of `limb` that holds at `time`, or null.
- `float peak() const`: The highest point of the path (metres above frame 0).
- `[[nodiscard]] bool fromJson(const std::string& json, std::string* error = nullptr)`: {"clip": "SafetyVault", "sampleRate": 30, "obstacleHeight": 1.1, "path": [[x, y, z], ...], "windows": [{"target": "frontLedge", "start": 0, "end": 0.16}, ...], "contacts": [{"limb": "handL", "start": 0, "end": 0.5, "offset": [x, y, z]}, ...]} Missing fields keep their value, unknown ones are errors (a typo shows), windows come out sorted.
- `std::string toJson() const`: the same format back
- `WarpTrack bakeWarpTrack(const AnimationSet& set, const ModelData& model, int clip, int bone)`: The path of `bone` (the pelvis) through `clip` as a WarpTrack with no windows: its travel from frame 0, in the model's frame (modelForward is +z). Read it before a clip's travel is taken out. Empty when the bone or the clip is missing.
- `[[nodiscard]] bool bakeContactPath(WarpTrack& track, const AnimationSet& set, const ModelData& model, int clip, int pelvis, const int limbs[4], float floorY, float topY, float edgeY)`: The body's path from the clip's contacts (what makes a climb sit on the world instead of sinking into it or stepping on air): a hand is on the edge while it stays at `edgeY` (clip height, metres above where the clip starts) and hardly moves up or down; a foot is on the floor while it stays at `floorY`, on the top while it stays at `topY` (after a hand held the edge). While limbs hold on, the body moves so they stay where they took hold; up, the body's origin is the floor under the feet (from where they start to where they end), so only that rise is the body's: take exactly track.at(t).y out of the pelvis (AnimationSet::moveBone) and the played clip's feet stand on the origin at the end. `limbs`: hand_l, hand_r, foot_l, foot_r bones (-1 = none). Replaces track.path (and contacts); read the clip before anything comes out. False when no limb ever holds on (the path is left alone).
- `bool findVaultWindows(WarpTrack& track, const AnimationSet* set = nullptr, const ModelData* model = nullptr, int clip = -1, int handL = -1, int handR = -1)`: Vault windows for a track nobody has set any for, from its own path: frontLedge ends where the body is halfway up, backLedge where it is halfway down again, backFloor where it is back down. With the hands (handL/handR >= 0) also the obstacle height: where the planted hand (the one that moves least) is while the body goes over. False (and `track` unchanged) when the path doesn't rise and fall like a vault.
- `struct WarpTarget`: A named world position for one move, and the axes it pins.
- `class MotionWarp`: The body's path through one warped move.
- `void start(std::shared_ptr<const WarpTrack> track, const glm::vec3& startFeet, float yaw, const std::vector<WarpTarget>& targets, float heightScale = 1.0f, float startTime = 0.0f)`: `startFeet` where the body is, `yaw` the move's direction (degrees, 0 = -Z, khy::Locomotion's convention), `targets` by window name (a window without its target bends nothing). The clip starts at `startTime` (seconds), which is where the body is now.
- `glm::vec3 at(float time) const`: Feet at clip time `time` (world).
- `float startTime() const`: clip seconds it started at
- `float duration() const`: the track's length (s)
- `bool active() const`: started and not stopped
- `void stop()`: ends the move
- `const WarpTrack* track() const`: the track playing, or null
- `float heightScale() const`: real obstacle height / the clip's
