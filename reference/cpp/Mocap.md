# khy/Mocap.h

Credit: original (two-bone IK is the law of cosines on two limb lengths; no source needed).

- `enum class BvhChannel : uint8_t`: A channel of a BVH joint: a position or a rotation on an axis.
- `struct BvhJoint`: One joint of a BVH skeleton: its name, parent and offset.
- `struct BvhMotion`: A BVH motion: the joints, frame time and the values of every frame.
- `float rate() const`: The frames per second.
- `float at(size_t frame, size_t channel) const`: The value of a channel at a frame.
- `[[nodiscard]] bool parseBvh(const std::string& text, BvhMotion& out, std::string* error = nullptr)`: False with a reason (and the line) for text that is not a BVH file.
- `struct BvhImportOptions`: How to import a BVH: the units and the bone names.
- `ModelData bvhToModel(const BvhMotion& motion, const BvhImportOptions& options = {})`: The skeleton and the motion: bones with the file's offsets as their rest pose (BVH rest is the zero-rotation pose, usually a T-pose), one clip sampled at the file's frame rate. Joint rotations are applied in the order the channels list them, as BVH defines.
- `ModelData loadBvh(const std::string& path, const BvhImportOptions& options = {})`: Reads and converts a file (through the cooked-asset reader, so a game's packed files work). Throws std::runtime_error with the reason.
- `struct MotionCleanOptions`: How to clean a motion: fix flips, spikes and more.
- `std::vector<TwoBoneChain> footChains(const ModelData& model)`: A person's legs (thigh, calf, foot, left then right) by canonical bone name (Mixamo, UE, Synty, CMU and the other BVH names); the ones it finds.
- `struct MotionCleanReport`: What the clean-up did: frames before and after, spikes fixed and the travel.
- `std::vector<Pose> cleanMotion(const std::vector<Pose>& frames, float sampleRate, const MotionCleanOptions& options, MotionCleanReport* report = nullptr)`: In order: trim, flips, spikes, smoothing, resampling, foot contacts, in place, loop.
- `ModelAnimation cleanAnimation(const ModelAnimation& clip, const MotionCleanOptions& options, MotionCleanReport* report = nullptr)`: A model clip (matrices) cleaned; its rate and duration follow.
