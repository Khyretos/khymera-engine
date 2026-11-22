#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kke {

// The 32-bit words of a compiled .spv file, for rhi::Device::createShaderModule (R1h).
// Throws std::runtime_error when the file cannot be opened or its size is not a multiple of 4.
std::vector<uint32_t> loadSpirv(const std::string& path);

} // namespace kke
