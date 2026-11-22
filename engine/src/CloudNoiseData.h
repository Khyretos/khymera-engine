#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace kke {

// The two volumes with all their mips, back to back, ready to upload: the CPU half
// (about half a second on all cores), so it runs on a worker thread while a level loads.
struct CloudNoiseData {
    std::array<int, 2> sizes{};
    std::array<uint32_t, 2> levels{};
    std::vector<uint8_t> bytes; // shape's mips, then detail's
};
CloudNoiseData makeCloudNoiseData();

} // namespace kke
