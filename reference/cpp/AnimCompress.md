# khy/AnimCompress.h

Credit: keys are dropped with Ramer-Douglas-Peucker (Ramer 1972, "An iterative procedure for the polygonal approximation of plane curves", Computer Graphics and Image Processing 1; Douglas and Peucker 1973, Cartographica 10(2)), here over time per bone track. Rotations are stored as the "smallest three" components of the unit quaternion, as described by Glenn Fiedler (Gaffer On Games, "Snapshot Compression", 2015). Ideas only, nothing copied; the tolerances and the 16-bit layout are ours. Animation compression (ENG-F63, docs/PROCEDURAL_ANIMATION.md "Compression").

- `struct AnimCompressionOptions`: How much error compression may make: in position and in rotation.
- `struct AnimCompressionStats`: How much smaller the clip became.
- `float ratio() const`: The size ratio of raw to packed.
- `class PackedClip`: A clip stored in a small form.
- `size_t boneCount() const`: How many bones.
- `size_t frameCount() const`: How many frames.
- `bool empty() const`: True when it has no data.
- `bool quantized() const`: True when the values are stored in fewer bits.
- `void frame(size_t f, Pose& out) const`: The pose at a whole frame, as the curves give it.
- `void sample(float time, bool loop, Pose& out) const`: The pose at `time` seconds, the way AnimationSet::sample plays a clip: the two frames around it blended (wrapping to the first when looping).
- `std::vector<Pose> unpack() const`: Every frame (to edit a clip again).
- `size_t keyCount() const`: How many keys it holds.
- `size_t byteSize() const`: what serialize() writes
- `std::vector<uint8_t> serialize() const`: the clip as bytes, for a file (deserialize reads them)
- `[[nodiscard]] static bool deserialize(const std::vector<uint8_t>& bytes, PackedClip& out, std::string* error = nullptr)`: False with a reason for bytes that are not a packed clip (nothing is trusted: sizes, orders and ranges are all checked).
- `bool packFrames(const std::vector<Pose>& frames, const std::string& name, float duration, float sampleRate, const AnimCompressionOptions& options, PackedClip& out, AnimCompressionStats* stats = nullptr, std::string* erro`: Packs TRS frames (frames[f][bone]). False with a reason for an empty clip or one over kMaxFrames. `stats` gets the sizes and the largest error against the original frames.
- `bool packAnimation(const ModelAnimation& clip, const AnimCompressionOptions& options, PackedClip& out, AnimCompressionStats* stats = nullptr, std::string* error = nullptr)`: A model clip (matrices) packed.
