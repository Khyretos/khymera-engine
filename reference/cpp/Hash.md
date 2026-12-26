# khy/Hash.h

hash64: a fast 64-bit hash of bytes, the same on every platform the engine runs on (all little-endian). For noticing that data changed (a baked file's source, a state checksum), not for security: PackSeal's BLAKE2b is the one to use against tampering.

- `inline uint64_t hash64(const void* data, size_t size, uint64_t seed = 0)`: A fast 64-bit hash of bytes.
- `inline uint64_t hash64(std::string_view text, uint64_t seed = 0)`: A fast 64-bit hash of text.
