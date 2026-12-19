#pragma once

#include "khy/Animator.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Credit: keys are dropped with Ramer-Douglas-Peucker (Ramer 1972, "An iterative procedure for the
// polygonal approximation of plane curves", Computer Graphics and Image Processing 1; Douglas and
// Peucker 1973, Cartographica 10(2)), here over time per bone track. Rotations are stored as the
// "smallest three" components of the unit quaternion, as described by Glenn Fiedler (Gaffer On Games,
// "Snapshot Compression", 2015). Ideas only, nothing copied; the tolerances and the 16-bit layout are ours.
// Animation compression (ENG-F63, docs/PROCEDURAL_ANIMATION.md "Compression").
//
// A baked clip is a 4x4 matrix per bone per frame: 64 bytes x 60 bones x 30
// frames a second is 115 KB for every second of animation. Most of it is
// redundant: a bone's rotation moves along smooth curves, and a finger that
// doesn't move is the same value 30 times a second. Packing a clip
//
//   1. splits it into translation, rotation and scale tracks per bone,
//   2. keeps only the frames a track needs: a key is dropped when the curve
//      through its neighbours stays within a tolerance of it (Ramer-Douglas-
//      Peucker over time; rotations measured as the angle between them),
//      and a track that never moves is one key,
//   3. stores the keys as 16-bit numbers: translations and scales over the
//      track's own range, rotations as the three smaller components of the
//      unit quaternion (the "smallest three" scheme).
//
// Sampling gives back the same poses AnimationSet::sample gave, within the
// tolerance, and a packed clip serializes to a compact file (cooked art).
// Unit-tested in tests/test_anim_compress.cpp.

// How much error compression may make: in position and in rotation.
struct AnimCompressionOptions {
    float positionTolerance = 0.0005f;        // metres: 0.5 mm
    float rotationToleranceDegrees = 0.05f;
    float scaleTolerance = 0.0005f;
    bool quantize = true;                     // false keeps 32-bit floats (about twice the size)
};

// How much smaller the clip became.
struct AnimCompressionStats {
    size_t rawBytes = 0;          // the clip as 4x4 matrices per bone per frame
    size_t packedBytes = 0;       // what it serializes to
    size_t rawKeys = 0;           // frames x bones x 3 channels
    size_t keys = 0;
    float maxPositionError = 0.0f;          // against the original frames, over every frame
    float maxRotationErrorDegrees = 0.0f;
    float maxScaleError = 0.0f;
    // The size ratio of raw to packed.
    float ratio() const { return packedBytes ? static_cast<float>(rawBytes) / static_cast<float>(packedBytes) : 0.0f; }
    AnimCompressionStats& operator+=(const AnimCompressionStats& o);
};

// A clip stored in a small form.
class PackedClip {
public:
    std::string name;
    float duration = 0.0f;
    float sampleRate = 30.0f;

    // How many bones.
    size_t boneCount() const { return m_bones.size(); }
    // How many frames.
    size_t frameCount() const { return m_frames; }
    // True when it has no data.
    bool empty() const { return m_frames == 0; }
    // True when the values are stored in fewer bits.
    bool quantized() const { return m_quantized; }

    // The pose at a whole frame, as the curves give it.
    void frame(size_t f, Pose& out) const;
    // The pose at `time` seconds, the way AnimationSet::sample plays a clip:
    // the two frames around it blended (wrapping to the first when looping).
    void sample(float time, bool loop, Pose& out) const;
    // Every frame (to edit a clip again).
    std::vector<Pose> unpack() const;

    // How many keys it holds.
    size_t keyCount() const;
    size_t byteSize() const; // what serialize() writes
    std::vector<uint8_t> serialize() const; // the clip as bytes, for a file (deserialize reads them)
    // False with a reason for bytes that are not a packed clip (nothing is
    // trusted: sizes, orders and ranges are all checked).
    [[nodiscard]] static bool deserialize(const std::vector<uint8_t>& bytes, PackedClip& out, std::string* error = nullptr);

    static constexpr size_t kMaxFrames = 65535; // key frames are 16 bits

private:
    friend bool packFrames(const std::vector<Pose>&, const std::string&, float, float, const AnimCompressionOptions&, PackedClip&,
                           AnimCompressionStats*, std::string*);
    // One bone's position, rotation or scale keys.
    struct Channel {
        std::vector<uint16_t> frames;  // frames holding a key, ascending, the first is 0
        std::vector<float> raw;        // 3 per key (a rotation: x, y, z, w x 4) when not quantized
        std::vector<uint16_t> quant;   // 3 per key when quantized
        std::vector<uint8_t> largest;  // rotations: the component left out (0-3)
        float lo[3] = { 0, 0, 0 };     // translations and scales: value = lo + quant * step
        float step[3] = { 0, 0, 0 };
        size_t keys() const { return frames.size(); } // how many keys it holds
    };
    // One bone's three channels.
    struct Track {
        Channel pos, rot, scl;
    };
    glm::vec3 vec3At(const Channel& c, size_t key) const;  // a position or scale key, unpacked
    glm::quat quatAt(const Channel& c, size_t key) const;  // a rotation key, unpacked (its left-out component rebuilt)
    // The channel at `frame`: its key there, else `mix` of the keys either side (the last key past the end).
    template <typename T, typename Get, typename Mix>
    T evaluate(const Channel& c, size_t frame, Get get, Mix mix) const;

    std::vector<Track> m_bones;
    size_t m_frames = 0;
    bool m_quantized = true;
};

// Packs TRS frames (frames[f][bone]). False with a reason for an empty clip
// or one over kMaxFrames. `stats` gets the sizes and the largest error
// against the original frames.
bool packFrames(const std::vector<Pose>& frames, const std::string& name, float duration, float sampleRate, const AnimCompressionOptions& options,
                PackedClip& out, AnimCompressionStats* stats = nullptr, std::string* error = nullptr);

// A model clip (matrices) packed.
bool packAnimation(const ModelAnimation& clip, const AnimCompressionOptions& options, PackedClip& out, AnimCompressionStats* stats = nullptr,
                   std::string* error = nullptr);

} // namespace khy
