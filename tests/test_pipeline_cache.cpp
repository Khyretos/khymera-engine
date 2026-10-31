#include "kke/PipelineCache.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// docs/OPTIMIZATION.md #57: the pipeline cache file. Building pipelines
// needs a GPU; these check the file around the driver's data, which is
// what keeps a damaged or foreign file away from the driver.

namespace {

namespace pc = kke::pipelinecache;

void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

VkPhysicalDeviceProperties gpu() {
    VkPhysicalDeviceProperties p{};
    p.vendorID = 0x1002;
    p.deviceID = 0x7550;
    p.driverVersion = 0x06402008;
    for (uint32_t i = 0; i < VK_UUID_SIZE; ++i) p.pipelineCacheUUID[i] = static_cast<uint8_t>(i * 7 + 1);
    return p;
}

// What a driver hands back: its header for `p`, then its own bytes.
std::vector<uint8_t> driverData(const VkPhysicalDeviceProperties& p, size_t extra) {
    std::vector<uint8_t> d(16 + VK_UUID_SIZE + extra);
    const uint32_t head[4] = { 16 + VK_UUID_SIZE, VK_PIPELINE_CACHE_HEADER_VERSION_ONE, p.vendorID, p.deviceID };
    std::memcpy(d.data(), head, sizeof head);
    std::memcpy(d.data() + 16, p.pipelineCacheUUID, VK_UUID_SIZE);
    for (size_t i = 0; i < extra; ++i) d[16 + VK_UUID_SIZE + i] = static_cast<uint8_t>(i * 31);
    return d;
}

} // namespace

TEST(PipelineCache, TheDriversDataComesBackWhole) {
    const auto p = gpu();
    const auto data = driverData(p, 5000);
    EXPECT_EQ(pc::unwrap(pc::wrap(data), p), data);
}

TEST(PipelineCache, AnotherGpuOrDriverIsAMiss) {
    const auto p = gpu();
    const auto file = pc::wrap(driverData(p, 100));
    auto other = p;
    other.deviceID ^= 1;
    EXPECT_TRUE(pc::unwrap(file, other).empty());
    other = p;
    other.vendorID = 0x10de;
    EXPECT_TRUE(pc::unwrap(file, other).empty());
    other = p;
    other.pipelineCacheUUID[3] ^= 0xff; // a driver update changes it
    EXPECT_TRUE(pc::unwrap(file, other).empty());
}

TEST(PipelineCache, DamagedFilesAreAMiss) {
    const auto p = gpu();
    const auto file = pc::wrap(driverData(p, 300));
    auto flipped = file;
    flipped[flipped.size() - 10] ^= 1;
    EXPECT_TRUE(pc::unwrap(flipped, p).empty());
    EXPECT_TRUE(pc::unwrap(std::vector<uint8_t>(file.begin(), file.end() - 1), p).empty());
    auto longer = file;
    longer.push_back(0);
    EXPECT_TRUE(pc::unwrap(longer, p).empty());
    EXPECT_TRUE(pc::unwrap({}, p).empty());
    EXPECT_TRUE(pc::unwrap(std::vector<uint8_t>(64, 0), p).empty());
    // Not wrapped by us: a driver's raw data is refused too.
    EXPECT_TRUE(pc::unwrap(driverData(p, 300), p).empty());
}

TEST(PipelineCache, EachGpuAndDriverHasItsOwnFile) {
    setEnv("KKE_PIPELINE_CACHE", "/tmp/kke-pso");
    auto p = gpu();
    const std::string a = pc::pathFor(p);
    EXPECT_NE(a.find("kke-pso"), std::string::npos);
    p.driverVersion += 1;
    EXPECT_NE(pc::pathFor(p), a);
    setEnv("KKE_PIPELINE_CACHE", "0");
    EXPECT_TRUE(pc::folder().empty());
    EXPECT_TRUE(pc::pathFor(p).empty());
    setEnv("KKE_PIPELINE_CACHE", "");
}

TEST(PipelineCache, NoDeviceNoCache) {
    EXPECT_EQ(pc::handle(VK_NULL_HANDLE), VK_NULL_HANDLE);
}
