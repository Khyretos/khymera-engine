#pragma once
// Bit-for-bit compares for determinism tests. A replay must give the very
// same floats, so `==` is too loose (+0 == -0) and memcmp on a glm vector
// leans on its object layout. These compare each float's bits.
#include <glm/vec3.hpp>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy::test {

inline bool sameBits(float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b); }

inline bool sameBits(const glm::vec3& a, const glm::vec3& b) {
    return sameBits(a.x, b.x) && sameBits(a.y, b.y) && sameBits(a.z, b.z);
}

template <class T> bool sameBits(const std::vector<T>& a, const std::vector<T>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!sameBits(a[i], b[i])) return false;
    return true;
}

} // namespace khy::test
