#pragma once
// Learned from, written anew (nothing copied): Fiedler, the `serialize` library (https://github.com/mas-bandwidth/serialize, BSD-3-Clause).

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace khy::net {

// Bit-packed serialization, in the style of Glenn Fiedler's `serialize`
// library (BSD-3; docs/NETWORKING.md): each message has ONE function that both
// writes and reads it, templated on the stream, so the two directions can
// never disagree:
//
//     template <typename Stream> bool serialize(Stream& s, Hello& m) {
//         s.integer(m.version, 0, 65535);
//         s.string(m.name, 24);
//         return s.ok();
//     }
//
// Values are packed into exactly the bits their range needs (a 0..8
// player id is 4 bits, a position to the millimetre within +-4 km is 23),
// so a snapshot of 60 bodies fits one ~1200-byte UDP packet.
//
// Reading is hostile-input safe: every read checks the remaining bits and
// the value's range; the first failure sets !ok(), leaves the value at a
// safe default, and every later read is a no-op. Decoders never read out
// of bounds, allocate more than their stated maximums, or loop on
// attacker-chosen counts (fuzzed in tests/test_net.cpp).

// How many bits hold any value in [0, range].
constexpr int bitsRequired(uint32_t range) {
    int n = 0;
    while (n < 32 && (range >> n) != 0) ++n;
    return n;
}

// Writes values into bits, the smallest space they fit in.
class WriteStream {
public:
    static constexpr bool kReading = false;
    static constexpr bool kWriting = true;

    // Appends to `out`; the last partial byte lands on flush().
    explicit WriteStream(std::vector<uint8_t>& out) : m_out(out) {}
    ~WriteStream() { flush(); }

    // Writes the lowest `count` bits of a number.
    void bits(uint32_t value, int count);
    // Writes one bit.
    void boolean(bool& b) { bits(b ? 1u : 0u, 1); }
    // Writes a whole number known to be between min and max.
    template <typename T>
    void integer(T& v, int64_t min, int64_t max);
    // Clamped to [min, max], stored in steps of `resolution`.
    void real(float& v, float min, float max, float resolution);
    void vec3(glm::vec3& v, float range, float resolution); // each axis in [-range, range]
    void vec3(glm::vec3& v, const glm::vec3& min, const glm::vec3& max, float resolution); // each axis in its own [min, max]
    void quat(glm::quat& q);                                 // "smallest three", 2 + 3 x 11 bits
    // Writes the length, then up to maxLength characters (longer is cut).
    void string(std::string& s, size_t maxLength);
    // Writes the length, then up to maxLength bytes (longer is cut).
    void bytes(std::vector<uint8_t>& data, size_t maxLength);
    // Whole bytes so far (the last one padded). Called by the destructor.
    void flush();
    // Bits written so far.
    size_t bitsWritten() const { return m_bitCount; }
    // Writing never fails; here so serialize() reads the same for both streams.
    bool ok() const { return true; }

private:
    std::vector<uint8_t>& m_out;
    uint64_t m_scratch = 0;
    int m_scratchBits = 0;
    size_t m_bitCount = 0;
};

// Reads values back from bits, the same calls as WriteStream.
class ReadStream {
public:
    static constexpr bool kReading = true;
    static constexpr bool kWriting = false;

    ReadStream(const uint8_t* data, size_t size) : m_data(data), m_size(size) {}

    // Reads `count` bits as a number.
    uint32_t readBits(int count);
    // Reads `count` bits into `value`.
    void bits(uint32_t& value, int count) { value = readBits(count); }
    // Reads one bit.
    void boolean(bool& b) { b = readBits(1) != 0; }
    // Reads a whole number known to be between min and max.
    template <typename T>
    void integer(T& v, int64_t min, int64_t max);
    // Reads a number rounded to a resolution within min and max.
    void real(float& v, float min, float max, float resolution);
    // Reads a vector with each part within +-range.
    void vec3(glm::vec3& v, float range, float resolution);
    // Reads a vector with each part within a box.
    void vec3(glm::vec3& v, const glm::vec3& min, const glm::vec3& max, float resolution);
    // Reads a turn.
    void quat(glm::quat& q);
    // Reads text up to a most length.
    void string(std::string& s, size_t maxLength);
    // Reads bytes up to a most length.
    void bytes(std::vector<uint8_t>& data, size_t maxLength);
    // Skips to the next byte boundary.
    void flush() {}

    // True while nothing has gone wrong.
    bool ok() const { return m_ok; }
    // Marks the stream failed (the data was bad).
    void fail() { m_ok = false; }
    // How many bits have been read.
    size_t bitsRead() const { return m_bitPos; }
    // How many bits are left.
    size_t bitsLeft() const { return m_size * 8 - m_bitPos; }

private:
    const uint8_t* m_data;
    size_t m_size;
    size_t m_bitPos = 0;
    bool m_ok = true;
};

// Writes a whole number known to be between min and max.
template <typename T>
void WriteStream::integer(T& v, int64_t min, int64_t max) {
    const int64_t clamped = static_cast<int64_t>(v) < min ? min : (static_cast<int64_t>(v) > max ? max : static_cast<int64_t>(v));
    bits(static_cast<uint32_t>(clamped - min), bitsRequired(static_cast<uint32_t>(max - min)));
}

// Reads a whole number known to be between min and max.
template <typename T>
void ReadStream::integer(T& v, int64_t min, int64_t max) {
    const uint32_t raw = readBits(bitsRequired(static_cast<uint32_t>(max - min)));
    const int64_t value = min + static_cast<int64_t>(raw);
    if (!m_ok || value > max) {
        m_ok = false;
        v = static_cast<T>(min);
        return;
    }
    v = static_cast<T>(value);
}

} // namespace khy::net
