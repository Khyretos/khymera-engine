# khy/net/BitStream.h

Learned from, written anew (nothing copied): Fiedler, the `serialize` library (https://github.com/mas-bandwidth/serialize, BSD-3-Clause).

- `constexpr int bitsRequired(uint32_t range)`: How many bits hold any value in [0, range].
- `class WriteStream`: Writes values into bits, the smallest space they fit in.
- `void bits(uint32_t value, int count)`: Writes the lowest `count` bits of a number.
- `void boolean(bool& b)`: Writes one bit.
- `void integer(T& v, int64_t min, int64_t max)`: Writes a whole number known to be between min and max.
- `void real(float& v, float min, float max, float resolution)`: Clamped to [min, max], stored in steps of `resolution`.
- `void vec3(glm::vec3& v, float range, float resolution)`: each axis in [-range, range]
- `void vec3(glm::vec3& v, const glm::vec3& min, const glm::vec3& max, float resolution)`: each axis in its own [min, max]
- `void quat(glm::quat& q)`: "smallest three", 2 + 3 x 11 bits
- `void string(std::string& s, size_t maxLength)`: Writes the length, then up to maxLength characters (longer is cut).
- `void bytes(std::vector<uint8_t>& data, size_t maxLength)`: Writes the length, then up to maxLength bytes (longer is cut).
- `void flush()`: Whole bytes so far (the last one padded). Called by the destructor.
- `size_t bitsWritten() const`: Bits written so far.
- `bool ok() const`: Writing never fails; here so serialize() reads the same for both streams.
- `class ReadStream`: Reads values back from bits, the same calls as WriteStream.
- `uint32_t readBits(int count)`: Reads `count` bits as a number.
- `void bits(uint32_t& value, int count)`: Reads `count` bits into `value`.
- `void boolean(bool& b)`: Reads one bit.
- `void integer(T& v, int64_t min, int64_t max)`: Reads a whole number known to be between min and max.
- `void real(float& v, float min, float max, float resolution)`: Reads a number rounded to a resolution within min and max.
- `void vec3(glm::vec3& v, float range, float resolution)`: Reads a vector with each part within +-range.
- `void vec3(glm::vec3& v, const glm::vec3& min, const glm::vec3& max, float resolution)`: Reads a vector with each part within a box.
- `void quat(glm::quat& q)`: Reads a turn.
- `void string(std::string& s, size_t maxLength)`: Reads text up to a most length.
- `void bytes(std::vector<uint8_t>& data, size_t maxLength)`: Reads bytes up to a most length.
- `void flush()`: Skips to the next byte boundary.
- `bool ok() const`: True while nothing has gone wrong.
- `void fail()`: Marks the stream failed (the data was bad).
- `size_t bitsRead() const`: How many bits have been read.
- `size_t bitsLeft() const`: How many bits are left.
- `void WriteStream::integer(T& v, int64_t min, int64_t max)`: Writes a whole number known to be between min and max.
- `void ReadStream::integer(T& v, int64_t min, int64_t max)`: Reads a whole number known to be between min and max.
